#include "faceunlock.h"
#include "sysinfo.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QDir>

#include <cstring>
#include <sys/socket.h>
#include <unistd.h>

namespace {
const QString kService = QStringLiteral("io.github.asimaos.Face1");
const QString kPath = QStringLiteral("/io/github/asimaos/Face1");
const QString kIface = QStringLiteral("io.github.asimaos.Face1");

// Tests run the service on a private session bus (ASIMAOS_SERVICES_BUS=session).
QDBusConnection faceBus()
{
    return qEnvironmentVariable("ASIMAOS_SERVICES_BUS") == QLatin1String("session") ? QDBusConnection::sessionBus()
                                                                                   : QDBusConnection::systemBus();
}
} // namespace

FaceUnlock::FaceUnlock(bool demo, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
{
    // Demo scan: a steady sweep through the steps of a real, guided scan (D47).
    m_demoTimer.setInterval(110);
    connect(&m_demoTimer, &QTimer::timeout, this, [this] {
        const double next = qMin(1.0, m_progress + 0.018);
        if (next >= 1.0) {
            m_demoTimer.stop();
            onDone(true, QString());
            return;
        }
        static const char *steps[] = {"straight", "turn-left", "turn-right", "nod-up", "nod-down", "blink"};
        onProgress(next, QString::fromLatin1(steps[qMin(5, int(next * 6))]));
    });

    if (!m_demo) {
        QDBusConnection bus = faceBus();
        bus.connect(kService, kPath, kIface, QStringLiteral("EnrollProgress"), this, SLOT(onProgress(double,QString)));
        bus.connect(kService, kPath, kIface, QStringLiteral("EnrollDone"), this, SLOT(onDone(bool,QString)));
    }
    refresh();
}

// Infrared cameras announce themselves in their V4L2 name ("Integrated IR Camera", "… Infrared …").
QString FaceUnlock::findInfraredCamera()
{
    const QDir dir(QStringLiteral("/sys/class/video4linux"));
    for (const QString &node : dir.entryList(QDir::Dirs | QDir::System | QDir::NoDotAndDotDot)) {
        const QString name = SysInfo::readTrimmed(dir.filePath(node) + QStringLiteral("/name"));
        if (name.contains(QLatin1String("IR"), Qt::CaseSensitive) || name.contains(QLatin1String("Infrared"), Qt::CaseInsensitive))
            return name;
    }
    return {};
}

QString FaceUnlock::message() const
{
    if (m_hint == QLatin1String("look") || m_hint == QLatin1String("straight"))
        return tr("Look straight at the screen");
    if (m_hint == QLatin1String("turn-left"))
        return tr("Slowly turn your head to the left");
    if (m_hint == QLatin1String("turn-right"))
        return tr("Slowly turn your head to the right");
    if (m_hint == QLatin1String("nod-up"))
        return tr("Tilt your head up a little");
    if (m_hint == QLatin1String("nod-down"))
        return tr("Tilt your head down a little");
    if (m_hint == QLatin1String("blink"))
        return tr("Look at the screen and blink three times");
    if (m_hint == QLatin1String("closer"))
        return tr("Move a little closer");
    if (m_hint == QLatin1String("farther"))
        return tr("Move back a little");
    if (m_hint == QLatin1String("hold"))
        return tr("Hold still…");
    return {};
}

void FaceUnlock::refresh()
{
    if (m_demo) {
        emit changed();
        return;
    }
    QDBusConnectionInterface *bus = faceBus().interface();
    m_service = bus && (bus->isServiceRegistered(kService).value() || bus->activatableServiceNames().value().contains(kService));
    m_faces.clear();
    m_camera.clear();
    m_kind.clear();
    m_webcam.clear();
    if (m_service) {
        QDBusInterface face(kService, kPath, kIface, faceBus());
        m_camera = face.property("Camera").toString();
        m_kind = face.property("CameraKind").toString();
        m_webcam = face.property("Webcam").toString();
        const QDBusReply<QStringList> faces = face.call(QStringLiteral("ListFaces"));
        if (faces.isValid())
            m_faces = faces.value();
    }
    if (m_camera.isEmpty() && !m_service) {
        m_camera = findInfraredCamera();
        m_kind = m_camera.isEmpty() ? QString() : QStringLiteral("infrared");
    }
    emit changed();
}

void FaceUnlock::setDemo(const QString &camera, const QString &state)
{
    m_camera = camera == QLatin1String("infrared") ? tr("Integrated IR camera") : QString();
    m_kind = m_camera.isEmpty() ? QString() : camera;
    m_webcam = camera == QLatin1String("webcam") ? QStringLiteral("HD Webcam C615") : QString();
    m_service = true;
    if (!m_camera.isEmpty() && state == QLatin1String("enrolling")) {
        m_enrolling = true;
        m_progress = 0.58;
        m_hint = QStringLiteral("nod-up");
    }
    emit changed();
}

void FaceUnlock::enroll()
{
    if (m_enrolling || !hasCamera())
        return;
    if (!m_service) {
        emit finished(false, tr("Face sign-in needs the Asima OS face service (asimaos-faced), which isn't available on this computer."));
        return;
    }
    m_enrolling = true;
    m_progress = 0.0;
    m_hint = QStringLiteral("look");
    emit changed();
    const QString label = m_faces.isEmpty() ? tr("Your face") : tr("Alternative look");
    if (m_demo) {
        m_demoTimer.start();
        return;
    }
    // With the live view (D1): the service writes small grey pictures to a socket of ours.
    int serviceEnd = -1;
    openPreview(&serviceEnd);
    QDBusInterface face(kService, kPath, kIface, faceBus());
    const QDBusMessage reply = serviceEnd >= 0
        ? face.call(QStringLiteral("EnrollWithPreview"), label, QVariant::fromValue(QDBusUnixFileDescriptor(serviceEnd)))
        : face.call(QStringLiteral("Enroll"), label);
    if (serviceEnd >= 0)
        ::close(serviceEnd);   // the service has its own copy now
    if (reply.type() == QDBusMessage::ErrorMessage)
        onDone(false, reply.errorMessage());
}

void FaceUnlock::openPreview(int *serviceEnd)
{
    closePreview();
    int sv[2];
    if (::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, sv) != 0)
        return;
    m_previewSocket = sv[0];
    *serviceEnd = sv[1];
    m_previewNotifier = new QSocketNotifier(m_previewSocket, QSocketNotifier::Read, this);
    connect(m_previewNotifier, &QSocketNotifier::activated, this, &FaceUnlock::readPreview);
}

void FaceUnlock::readPreview()
{
    // Only the newest picture matters: every waiting one is read, the last one shown.
    static thread_local QByteArray buf(4 + 640 * 480 + 1 + 14 * 4, Qt::Uninitialized);
    QImage newest;
    QVariantMap face;
    for (;;) {
        const ssize_t n = ::recv(m_previewSocket, buf.data(), size_t(buf.size()), MSG_DONTWAIT);
        if (n <= 0)
            break;
        const auto *b = reinterpret_cast<const uchar *>(buf.constData());
        const int w = b[0] | b[1] << 8, h = b[2] | b[3] << 8;
        const qint64 pixels = qint64(4) + qint64(w) * h;
        // The picture, then the face found in it: a count and that many floats (0 or 14).
        if (w <= 0 || h <= 0 || n < pixels + 1 || n != pixels + 1 + qint64(b[pixels]) * 4)
            continue;
        QImage image(w, h, QImage::Format_Grayscale8);
        for (int y = 0; y < h; ++y)
            memcpy(image.scanLine(y), b + 4 + qsizetype(y) * w, size_t(w));
        newest = image.flipped(Qt::Horizontal);   // like a mirror, as people expect to see themselves
        face.clear();
        if (b[pixels] == 14) {
            float v[14];
            memcpy(v, b + pixels + 1, sizeof v);
            // Mirrored as the picture is.
            const auto mx = [w](float x) { return double(w) - double(x); };
            QVariantList points;
            for (int i = 0; i < 5; ++i)
                points << QVariant(QVariantList{mx(v[4 + 2 * i]), double(v[5 + 2 * i])});
            face = {{QStringLiteral("width"), w}, {QStringLiteral("height"), h},
                    {QStringLiteral("box"), QVariantList{mx(v[0] + v[2]), double(v[1]), double(v[2]), double(v[3])}},
                    {QStringLiteral("points"), points}};
        }
    }
    if (newest.isNull())
        return;
    m_preview = newest;
    m_previewFace = face;
    ++m_previewFrame;
    emit previewChanged();
}

void FaceUnlock::closePreview()
{
    delete m_previewNotifier;
    m_previewNotifier = nullptr;
    if (m_previewSocket >= 0)
        ::close(m_previewSocket);
    m_previewSocket = -1;
    m_preview = QImage();
    m_previewFace.clear();
    m_previewFrame = 0;
    emit previewChanged();
}

void FaceUnlock::cancel()
{
    if (!m_enrolling)
        return;
    m_demoTimer.stop();
    if (!m_demo)
        QDBusInterface(kService, kPath, kIface, faceBus()).call(QStringLiteral("Cancel"));
    closePreview();
    m_enrolling = false;
    m_progress = 0.0;
    m_hint.clear();
    emit changed();
}

void FaceUnlock::removeAll()
{
    if (!m_demo) {
        const QDBusMessage reply = QDBusInterface(kService, kPath, kIface, faceBus()).call(QStringLiteral("DeleteAll"));
        if (reply.type() == QDBusMessage::ErrorMessage) {
            emit finished(false, reply.errorMessage());
            return;
        }
    }
    m_faces.clear();
    emit changed();
    emit finished(true, tr("Face data removed from this device."));
}

void FaceUnlock::onProgress(double progress, const QString &hint)
{
    if (!m_enrolling)
        return;
    m_progress = qBound(0.0, progress, 1.0);
    m_hint = hint;
    emit changed();
}

void FaceUnlock::onDone(bool ok, const QString &message)
{
    if (!m_enrolling)
        return;
    closePreview();
    m_enrolling = false;
    m_progress = ok ? 1.0 : 0.0;
    m_hint.clear();
    if (ok && m_demo)
        m_faces.append(m_faces.isEmpty() ? tr("Your face") : tr("Alternative look"));
    else if (ok)
        refresh();
    emit changed();
    emit finished(ok, ok ? tr("Face sign-in is ready.") : (message.isEmpty() ? tr("Face setup didn't finish. Try again.") : message));
}
