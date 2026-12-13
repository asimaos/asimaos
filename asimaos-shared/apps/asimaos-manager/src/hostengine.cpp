#include "hostengine.h"
#include "serviceclient.h"
#include "util.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <algorithm>

using Util::item;

HostEngine::HostEngine(bool demo, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
{
    if (!m_demo) {
        readPassthrough();
        readStorage();
        return;
    }
    const auto gb = [](double n) { return n * 1e9; };
    m_storage = item({{"available", true}, {"counted", true},
        {"areas", QVariantList{
            item({{"id", "containers:asha"}, {"person", "asha"}, {"separate", true}, {"used", gb(14.2)}, {"limit", gb(40)}}),
            item({{"id", "vm:asha"}, {"person", "asha"}, {"separate", true}, {"used", gb(48.3)}, {"limit", gb(120)}}),
            item({{"id", "nix"}, {"person", QVariant()}, {"separate", true}, {"used", gb(6.4)}, {"limit", QVariant()}}),
            item({{"id", "containers"}, {"person", QVariant()}, {"separate", true}, {"used", gb(0.2)}, {"limit", QVariant()}}),
            item({{"id", "vm"}, {"person", QVariant()}, {"separate", true}, {"used", gb(0.0)}, {"limit", QVariant()}})}}});
    m_passthrough = item({{"iommu", true}, {"kept", QString()},
        {"gpus", QVariantList{
            item({{"address", "0000:06:00.0"}, {"slot", "0000:06:00"}, {"name", "AMD Radeon 780M"}, {"screen", true}, {"driver", "amdgpu"},
                  {"kept", false}, {"ready", false}, {"shared", QStringList{}}}),
            item({{"address", "0000:01:00.0"}, {"slot", "0000:01:00"}, {"name", "NVIDIA GeForce RTX 4060"}, {"screen", false},
                  {"driver", "nvidia"}, {"kept", false}, {"ready", false}, {"shared", QStringList{}}})}}});
}

void HostEngine::openUrl(const QString &url)
{
    if (m_demo || !QDesktopServices::openUrl(QUrl(url)))
        emit toast(tr("Opens %1.").arg(url), QStringLiteral("info"));
}

void HostEngine::freeUpSpace()
{
    if (m_demo)
        return emit toast(tr("Unused container images removed."), QStringLiteral("ok"));
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        const int images = int(QString::fromUtf8(p->readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts).size());
        p->deleteLater();
        if (status != QProcess::NormalExit || code != 0)
            return emit toast(tr("Unused container images could not be removed."), QStringLiteral("warn"));
        emit toast(images ? tr("%n unused container image(s) removed.", "", images) : tr("No unused container images."), QStringLiteral("ok"));
        readStorage();
    });
    p->start(QStringLiteral("podman"), {QStringLiteral("image"), QStringLiteral("prune"), QStringLiteral("--all"), QStringLiteral("--force")});
}

// ───────────────────────────────────────────────────────────────────────── system units

// Starts a system unit through systemd; polkit asks for the administrator's password first.
void HostEngine::startUnit(const QString &unit, const QString &started)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"),
                                                    QStringLiteral("org.freedesktop.systemd1.Manager"), QStringLiteral("StartUnit"));
    m << unit << QStringLiteral("replace");
    m.setInteractiveAuthorizationAllowed(true);
    // The password dialog may stay open a while.
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 10 * 60 * 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, started] {
        const QDBusPendingReply<QDBusObjectPath> r = *w;
        w->deleteLater();
        if (r.isError()) {
            const bool refused = r.error().type() == QDBusError::AccessDenied
                              || r.error().name() == QLatin1String("org.freedesktop.DBus.Error.InteractiveAuthorizationRequired");
            emit toast(refused ? tr("Not allowed: the administrator's password is needed.") : r.error().message(), QStringLiteral("warn"));
        } else {
            emit toast(started, QStringLiteral("info"));
        }
        // The unit needs a moment to switch to "activating".
        QTimer::singleShot(800, this, [this] { readPassthrough(); emit changed(); });
    });
}

// ───────────────────────────────────────────────────────────────────────── GPU passthrough

void HostEngine::readPassthrough()
{
    const QDir pci(QStringLiteral("/sys/bus/pci/devices"));
    const auto text = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).trimmed() : QString(); };
    // "lspci -mm": quoted fields; the vendor and the device name are the third and fourth.
    const auto nameOf = [](const QString &address) {
        const QString line = Util::run(QStringLiteral("lspci"), {QStringLiteral("-mm"), QStringLiteral("-s"), address}).trimmed();
        const QStringList q = line.split(QLatin1Char('"'));
        return q.size() >= 8 ? (q.at(3) + QLatin1Char(' ') + q.at(5)).replace(QStringLiteral(" Corporation"), QString()).trimmed() : address;
    };
    QString kept;
    for (const QString &line : text(QStringLiteral("/etc/asimaos/passthrough.conf")).split(QLatin1Char('\n')))
        if (line.startsWith(QLatin1String("GPU=")))
            kept = line.mid(4);
    QVariantList gpus;
    for (const QString &address : pci.entryList(QDir::Dirs | QDir::System | QDir::NoDotAndDotDot)) {
        const QString dev = pci.filePath(address);
        if (!text(dev + QStringLiteral("/class")).startsWith(QLatin1String("0x03")))
            continue;
        const QString slot = address.section(QLatin1Char('.'), 0, 0);
        const QString driver = QFileInfo(QFileInfo(dev + QStringLiteral("/driver")).symLinkTarget()).fileName();
        // Other devices in its IOMMU group (not its own functions, not bridges) would go with it.
        QStringList shared;
        const QDir group(dev + QStringLiteral("/iommu_group/devices"));
        for (const QString &other : group.entryList(QDir::Dirs | QDir::System | QDir::NoDotAndDotDot)) {
            if (other.startsWith(slot) || text(pci.filePath(other) + QStringLiteral("/class")).startsWith(QLatin1String("0x0604")))
                continue;
            shared << nameOf(other);
        }
        gpus.append(item({{"address", address}, {"slot", slot}, {"name", nameOf(address)},
                          {"screen", text(dev + QStringLiteral("/boot_vga")) == QLatin1String("1")}, {"driver", driver},
                          {"kept", slot == kept}, {"ready", driver == QLatin1String("vfio-pci")}, {"shared", shared}}));
    }
    m_passthrough = item({{"iommu", !QDir(QStringLiteral("/sys/kernel/iommu_groups")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty()},
                          {"kept", kept}, {"gpus", gpus}});
}

void HostEngine::keepGpu(const QString &address)
{
    if (m_demo) {
        QVariantList gpus = m_passthrough.value("gpus").toList();
        for (QVariant &g : gpus) {
            QVariantMap m = g.toMap();
            m.insert("kept", m.value("address") == address);
            g = m;
        }
        m_passthrough.insert("gpus", gpus);
        m_passthrough.insert("kept", address.section(QLatin1Char('.'), 0, 0));
        emit changed();
        emit toast(tr("The graphics card is kept for virtual machines from the next start."), QStringLiteral("ok"));
        return;
    }
    startUnit(QStringLiteral("asimaos-passthrough-on@%1.service").arg(address),
              tr("The graphics card is kept for virtual machines from the next start. Restart when you're ready."));
    QTimer::singleShot(3000, this, [this] { readPassthrough(); emit changed(); });
}

void HostEngine::releaseGpu()
{
    if (m_demo) {
        QVariantList gpus = m_passthrough.value("gpus").toList();
        for (QVariant &g : gpus) {
            QVariantMap m = g.toMap();
            m.insert("kept", false);
            g = m;
        }
        m_passthrough.insert("gpus", gpus);
        m_passthrough.insert("kept", QString());
        emit changed();
        emit toast(tr("The graphics card goes back to Asima OS at the next start."), QStringLiteral("ok"));
        return;
    }
    startUnit(QStringLiteral("asimaos-passthrough-off.service"), tr("The graphics card goes back to Asima OS at the next start."));
    QTimer::singleShot(3000, this, [this] { readPassthrough(); emit changed(); });
}

void HostEngine::setDemoGpuReady()
{
    QVariantList gpus = m_passthrough.value("gpus").toList();
    for (QVariant &g : gpus) {
        QVariantMap m = g.toMap();
        const bool second = !m.value("screen").toBool();
        m.insert("kept", second);
        m.insert("ready", second);
        if (second)
            m.insert("driver", QStringLiteral("vfio-pci"));
        g = m;
    }
    m_passthrough.insert("gpus", gpus);
    m_passthrough.insert("kept", QStringLiteral("0000:01:00"));
    emit changed();
}

// ───────────────────────────────────────────────────────────────────────── disk use and limits

void HostEngine::readStorage()
{
    if (m_demo)
        return;
    if (!m_maintenance) {
        m_maintenance = new ServiceClient(QStringLiteral("Maintenance1"), this);
        connect(m_maintenance, &ServiceClient::failed, this, [this](const QString &message) { emit toast(message, QStringLiteral("error")); });
    }
    if (!m_maintenance->available()) {
        m_storage = item({{"available", false}});
        emit changed();
        return;
    }
    m_maintenance->call(QStringLiteral("Storage"), {}, [this](const QDBusMessage &reply) {
        const QJsonObject s = ServiceClient::json(reply);
        const QString me = qEnvironmentVariable("USER");
        QVariantList areas;
        for (const QJsonValue &v : s.value(QStringLiteral("areas")).toArray()) {
            const QJsonObject a = v.toObject();
            const QString kind = a.value(QStringLiteral("id")).toString().section(QLatin1Char(':'), 0, 0);
            const QString person = a.value(QStringLiteral("person")).toString();
            // Containers, virtual machines and Nix: the system's, and this person's own.
            if (!QStringList{QStringLiteral("containers"), QStringLiteral("vm"), QStringLiteral("nix")}.contains(kind)
                || (!person.isEmpty() && person != me))
                continue;
            areas << a.toVariantMap();
        }
        // Yours first.
        std::stable_sort(areas.begin(), areas.end(), [](const QVariant &x, const QVariant &y) {
            return !x.toMap().value("person").toString().isEmpty() && y.toMap().value("person").toString().isEmpty();
        });
        m_storage = item({{"available", true}, {"counted", s.value(QStringLiteral("counted")).toBool()}, {"areas", areas}});
        emit changed();
    });
}

void HostEngine::setStorageLimit(const QString &area, double gb)
{
    // GB as Asima UI shows sizes (1000-based).
    const qulonglong bytes = gb <= 0 ? 0 : qulonglong(gb * 1e9);
    if (m_demo) {
        QVariantList areas = m_storage.value("areas").toList();
        for (QVariant &a : areas) {
            QVariantMap m = a.toMap();
            if (m.value("id").toString() == area)
                m.insert("limit", bytes ? QVariant(double(bytes)) : QVariant());
            a = m;
        }
        m_storage.insert("areas", areas);
        emit changed();
        return;
    }
    if (!m_maintenance || !m_maintenance->available())
        return emit toast(tr("Disk limits need Asima OS Manager's service, which isn't available here."), QStringLiteral("info"));
    m_maintenance->call(QStringLiteral("SetStorageLimit"), {area, QVariant::fromValue(bytes)}, [this, bytes](const QDBusMessage &) {
        emit toast(bytes ? tr("The limit is set.") : tr("The limit is removed."), QStringLiteral("ok"));
        readStorage();
    });
}

// ───────────────────────────────────────────────────────────────────────── ports

void HostEngine::readPorts()
{
    if (m_demo) {
        m_ports = {
            item({{"port", 5173}, {"protocol", "tcp"}, {"local", true}, {"program", "node"}, {"kind", "yours"}}),
            item({{"port", 8888}, {"protocol", "tcp"}, {"local", true}, {"program", "jupyter-lab"}, {"kind", "yours"}}),
            item({{"port", 5432}, {"protocol", "tcp"}, {"local", false}, {"program", "postgres-dev"}, {"kind", "container"}}),
            item({{"port", 631}, {"protocol", "tcp"}, {"local", true}, {"program", ""}, {"kind", "system"}}),
            item({{"port", 5353}, {"protocol", "udp"}, {"local", false}, {"program", ""}, {"kind", "system"}}),
        };
        return emit portsChanged();
    }
    QVariantList ports;
    // Published ports of your containers (Podman), by container name.
    QHash<QString, QString> published;
    for (const QJsonValue &v : QJsonDocument::fromJson(Util::run(QStringLiteral("podman"), {QStringLiteral("ps"), QStringLiteral("--format"),
                                                                                             QStringLiteral("json")}).toUtf8()).array())
        for (const QJsonValue &p : v.toObject().value("Ports").toArray())
            published.insert(QString::number(p.toObject().value("host_port").toInt()) + QLatin1Char('/') + p.toObject().value("protocol").toString(),
                             v.toObject().value("Names").toArray().at(0).toString());
    // ss: "tcp LISTEN 0 4096 127.0.0.1:631 0.0.0.0:* users:(("cupsd",pid=1,fd=7))"; programs only for your own.
    static const QRegularExpression user(QStringLiteral("users:\\(\\(\"([^\"]+)\""));
    QSet<QString> seen;
    for (const QString &line : Util::run(QStringLiteral("ss"), {QStringLiteral("-Htulnp")}).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList f = line.simplified().split(QLatin1Char(' '));
        if (f.size() < 5)
            continue;
        const QString proto = f.at(0), local = f.at(4);
        const int port = local.section(QLatin1Char(':'), -1).toInt();
        const QString host = local.section(QLatin1Char(':'), 0, -2);
        const bool loopback = host.startsWith(QLatin1String("127.")) || host == QLatin1String("[::1]") || host.startsWith(QLatin1String("[::ffff:127."));
        const QString key = QString::number(port) + QLatin1Char('/') + proto;
        if (port <= 0 || seen.contains(key))
            continue;
        seen.insert(key);
        const QString program = user.match(line).captured(1);
        const QString container = published.value(key);
        ports << item({{"port", port}, {"protocol", proto}, {"local", loopback},
                       {"program", !container.isEmpty() ? container : program},
                       {"kind", !container.isEmpty() ? "container" : !program.isEmpty() ? "yours" : "system"}});
    }
    std::sort(ports.begin(), ports.end(), [](const QVariant &a, const QVariant &b) {
        static const QStringList order{"yours", "container", "system"};
        const QVariantMap x = a.toMap(), y = b.toMap();
        if (x.value("kind") != y.value("kind"))
            return order.indexOf(x.value("kind").toString()) < order.indexOf(y.value("kind").toString());
        return x.value("port").toInt() < y.value("port").toInt();
    });
    m_ports = ports;
    emit portsChanged();
}
