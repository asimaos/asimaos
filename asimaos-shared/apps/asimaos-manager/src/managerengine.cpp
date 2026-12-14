#include "managerengine.h"
#include "desktop.h"
#include "devicestate.h"
#include "powerprofiles.h"
#include "serviceclient.h"
#include "sysinfo.h"
#include "util.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDate>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <algorithm>

using Util::item;

ManagerEngine::ManagerEngine(bool demo, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
{
    m_liveTimer.setInterval(3000);
    connect(&m_liveTimer, &QTimer::timeout, this, [this] { readLive(); emit changed(); });
    if (m_demo) {
        loadDemo();
        return;
    }
    loadSystem();
    auto *service = new ServiceClient(QStringLiteral("Manager1"), this);
    if (!service->available()) {
        delete service;
        return;
    }
    m_service = service;
    connect(m_service, &ServiceClient::failed, this, [this](const QString &message) { emit toast(message, QStringLiteral("warn")); });
    m_service->connectSignal(QStringLiteral("Changed"), this, SLOT(onServiceChanged(QString)));
    onServiceChanged(QString());
}

// ───────────────────────────────────────────────────────────────────────── asimaos-managerd

void ManagerEngine::onServiceChanged(const QString &area)
{
    Q_UNUSED(area)
    m_service->call(QStringLiteral("Status"), {}, [this](const QDBusMessage &r) { applyServiceStatus(ServiceClient::json(r)); });
}

void ManagerEngine::applyServiceStatus(const QJsonObject &s)
{
    // Shield (D55): the zone for other networks, each network in use with its zone, the ones it
    // remembers, the VPN in use and the connection attempts it stopped since the start.
    m_shield = s.value("shield").toObject().toVariantMap();
    m_shield.insert("managed", true);
    const QJsonObject bio = s.value("biometrics").toObject();
    if (!bio.isEmpty()) {
        m_biometrics.insert("useLogin", bio.value("useLogin").toBool(true));
        m_biometrics.insert("useUnlock", bio.value("useUnlock").toBool(true));
        m_biometrics.insert("useWebcam", bio.value("useWebcam").toBool(false));
    }
    emit changed();
}

// Translates a page's setting into the service's vocabulary.
void ManagerEngine::applySetting(const QString &area, const QString &key, const QVariant &value)
{
    auto set = [this](const QString &a, const QString &k, const QVariant &v) {
        m_service->call(QStringLiteral("Set"), {a, k, QVariant::fromValue(QDBusVariant(v))});
    };
    if (area == QLatin1String("shield")) {
        m_service->call(QStringLiteral("SetShield"), {key, QVariant::fromValue(QDBusVariant(value))});
    } else if (area == QLatin1String("biometrics")) {
        set(area, key, value.toBool());
    }
}

void ManagerEngine::needsService(const QString &what)
{
    emit toast(tr("%1 needs the Asima OS Manager service (asimaos-managerd), which isn't available on this computer.").arg(what), QStringLiteral("info"));
}

// ───────────────────────────────────────────────────────────────────────── demo device

void ManagerEngine::loadDemo()
{
    const DeviceState::Demo d = DeviceState::demo(QStringLiteral("handheld"));
    m_device = d.device;
    m_battery = d.battery;
    m_power = d.power;
    m_display = item({{"rgbLights", 2}, {"kbdAvailable", false}, {"kbdLevel", 0}, {"kbdMax", 3},
                      {"monitors", QVariantList{item({{"name", "display0"}, {"label", "Built-in Screen"}, {"internal", true}, {"brightness", 70}, {"max", 100}}),
                                                item({{"name", "display1"}, {"label", "DELL U2723QE"}, {"internal", false}, {"brightness", 45}, {"max", 100}})}}});
    m_biometrics = item({{"useLogin", true}, {"useUnlock", true}, {"useWebcam", false}});
    m_extras = item({{"fanControl", item({{"installed", true}, {"running", false}})}});
    m_shield = item({{"managed", true}, {"zone", "home"}, {"killSwitch", false}, {"available", true},
                     {"networks", QVariantList{item({{"uuid", "8c1f0a52-demo"}, {"name", "Home Wi-Fi"}, {"kind", "wifi"},
                                                      {"device", "wlan0"}, {"zone", "home"}, {"own", true}})}},
                     {"remembered", QVariantList{item({{"uuid", "51d2e9b0-demo"}, {"name", "Café Lumen"}, {"zone", "public"}}),
                                                 item({{"uuid", "e07a4c13-demo"}, {"name", "Office"}, {"zone", "developer"}})}},
                     {"vpn", QVariantList{}}, {"stopped", 37},
                     {"since", double(QDateTime::currentSecsSinceEpoch() - 2 * 3600)}});
}

// A thin-and-light laptop: infrared camera, fingerprint in the power button, keyboard backlight.
void ManagerEngine::setDemoDevice(const QString &kind)
{
    if (!m_demo || kind != QLatin1String("laptop"))
        return;
    const DeviceState::Demo d = DeviceState::demo(QStringLiteral("laptop"));
    m_device = d.device;
    m_battery = d.battery;
    m_power = d.power;
    m_display = item({{"rgbLights", 0}, {"kbdAvailable", true}, {"kbdLevel", 1}, {"kbdMax", 2},
                      {"monitors", QVariantList{item({{"name", "display0"}, {"label", "Built-in Screen"}, {"internal", true}, {"brightness", 60}, {"max", 100}})}}});
    m_extras = item({{"fanControl", item({{"installed", true}, {"running", false}})}});
    emit changed();
}

// ───────────────────────────────────────────────────────────────────────── this computer

void ManagerEngine::loadSystem()
{
    m_device = DeviceState::device();

    // Keyboard backlight through UPower: works without root.
    QDBusInterface kbd(QStringLiteral("org.freedesktop.UPower"), QStringLiteral("/org/freedesktop/UPower/KbdBacklight"),
                       QStringLiteral("org.freedesktop.UPower.KbdBacklight"), QDBusConnection::systemBus());
    const QDBusReply<int> kbdMax = kbd.call(QStringLiteral("GetMaxBrightness"));
    const QDBusReply<int> kbdNow = kbd.call(QStringLiteral("GetBrightness"));
    // RGB lights are set up in Setup Asima; the Display page only points there when there are some.
    int rgbLights = 0;
    const QDir leds(QStringLiteral("/sys/class/leds"));
    for (const QString &led : leds.entryList(QDir::Dirs | QDir::System | QDir::NoDotAndDotDot)) {
        const QStringList channels = SysInfo::readTrimmed(leds.filePath(led + QStringLiteral("/multi_index"))).split(QLatin1Char(' '));
        if (channels.contains(QLatin1String("red")) && channels.contains(QLatin1String("green")) && channels.contains(QLatin1String("blue")))
            ++rgbLights;
    }
    m_display = item({{"rgbLights", rgbLights}, {"kbdAvailable", kbdMax.isValid() && kbdMax.value() > 0},
                      {"kbdLevel", kbdNow.isValid() ? kbdNow.value() : 0}, {"kbdMax", kbdMax.isValid() ? kbdMax.value() : 0},
                      {"monitors", readMonitors()}});

    m_biometrics = item({{"useLogin", true}, {"useUnlock", true}, {"useWebcam", false}});

    QString zone = QStringLiteral("home");
    for (const QString &line : SysInfo::readTrimmed(QStringLiteral("/etc/asimaos/shield.conf")).split(QLatin1Char('\n')))
        if (line.startsWith(QLatin1String("ZONE=")))
            zone = line.mid(5);
    m_shield = item({{"managed", false}, {"zone", zone}, {"killSwitch", false}, {"networks", QVariantList{}}});

    readLive();
    m_power = PowerProfiles::read();
    m_liveTimer.start();
}

void ManagerEngine::readLive()
{
    if (m_demo)
        return;
    m_battery = DeviceState::battery();
    m_display.insert("monitors", readMonitors());
    // Installed for the person or for everyone, Flatpak exports the desktop file to XDG_DATA_DIRS.
    m_hubInstalled = !QStandardPaths::locate(QStandardPaths::ApplicationsLocation, QStringLiteral("io.github.asimaos.Hub.desktop")).isEmpty();
}

// ───────────────────────────────────────────────────────────────────────── actions

void ManagerEngine::setPowerProfile(const QString &profile)
{
    if (m_demo) {
        m_power.insert("profile", profile);
        emit changed();
        return;
    }
    const QString error = PowerProfiles::set(m_power, profile);
    if (!error.isEmpty())
        emit toast(error, QStringLiteral("warn"));
    m_power = PowerProfiles::read();
    emit changed();
}

void ManagerEngine::set(const QString &area, const QString &key, const QVariant &value)
{
    QVariantMap *target = area == QLatin1String("shield") ? &m_shield
                        : area == QLatin1String("biometrics") ? &m_biometrics : nullptr;
    if (!target)
        return;

    if (!m_demo) {
        if (m_service) {
            applySetting(area, key, value);   // the page updates now; Status() corrects it if refused
        } else {
            needsService(tr("Changing this setting"));
            return;
        }
    }
    if (area == QLatin1String("shield") && (key == QLatin1String("networkZone") || key == QLatin1String("forget"))) {
        // The page shows the change at once; the service's Status() follows.
        const QString uuid = value.toString().section(QLatin1Char(' '), 0, 0);
        QVariantList nets = m_shield.value("networks").toList();
        for (QVariant &n : nets) {
            QVariantMap m = n.toMap();
            if (m.value("uuid").toString() == uuid) {
                m.insert("zone", key == QLatin1String("forget") ? m_shield.value("zone") : QVariant(value.toString().section(QLatin1Char(' '), 1)));
                m.insert("own", key != QLatin1String("forget"));
                n = m;
            }
        }
        m_shield.insert("networks", nets);
        QVariantList remembered = m_shield.value("remembered").toList();
        if (key == QLatin1String("forget"))
            remembered.erase(std::remove_if(remembered.begin(), remembered.end(),
                                            [&](const QVariant &r) { return r.toMap().value("uuid").toString() == uuid; }),
                             remembered.end());
        m_shield.insert("remembered", remembered);
        emit changed();
        return;
    }
    target->insert(key, value);
    emit changed();
}

// Every screen's brightness through Plasma's power service (PowerDevil's org.kde.ScreenBrightness):
// the built-in one, and external monitors over the cable (DDC/CI, D55) where they allow it. Other
// desktops (COSMIC): the built-in screen's backlight, read from the kernel and set through logind,
// which lets the person at the computer change it without a password, and the external monitors
// that ddcutil found (refreshMonitors).
QVariantList ManagerEngine::readMonitors() const
{
    if (!Desktop::isKde())
        return readBacklights() + m_ddc;
    QVariantList monitors;
    auto get = [](const QString &path, const QString &iface, const QString &name) {
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.ScreenBrightness"), path,
                                                        QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
        m << iface << name;
        const QDBusMessage r = QDBusConnection::sessionBus().call(m, QDBus::Block, 1000);
        return r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()
                   ? r.arguments().first().value<QDBusVariant>().variant() : QVariant();
    };
    const QString display = QStringLiteral("org.kde.ScreenBrightness.Display");
    for (const QString &name : get(QStringLiteral("/org/kde/ScreenBrightness"), QStringLiteral("org.kde.ScreenBrightness"),
                                   QStringLiteral("DisplaysDBusNames")).toStringList()) {
        const QString path = QStringLiteral("/org/kde/ScreenBrightness/") + name;
        const int max = get(path, display, QStringLiteral("MaxBrightness")).toInt();
        if (max <= 0)
            continue;
        monitors << item({{"name", name}, {"label", get(path, display, QStringLiteral("Label")).toString()},
                          {"internal", get(path, display, QStringLiteral("IsInternal")).toBool()},
                          {"brightness", get(path, display, QStringLiteral("Brightness")).toInt()}, {"max", max}});
    }
    return monitors;
}

QVariantList ManagerEngine::readBacklights()
{
    QVariantList monitors;
    const QDir dir(QStringLiteral("/sys/class/backlight"));
    const auto number = [](const QString &path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).trimmed().toInt() : -1;
    };
    for (const QString &name : dir.entryList(QDir::Dirs | QDir::System | QDir::NoDotAndDotDot)) {
        const int max = number(dir.filePath(name) + QStringLiteral("/max_brightness"));
        if (max <= 0)
            continue;
        monitors << item({{"name", QStringLiteral("backlight:") + name}, {"label", tr("Built-in screen")}, {"internal", true},
                          {"brightness", number(dir.filePath(name) + QStringLiteral("/brightness"))}, {"max", max}});
        break;   // one built-in screen: the first backlight is the panel's
    }
    return monitors;
}

void ManagerEngine::setMonitorBrightness(const QString &name, int value)
{
    QVariantList monitors = m_display.value("monitors").toList();
    for (QVariant &m : monitors) {
        QVariantMap mm = m.toMap();
        if (mm.value("name").toString() != name)
            continue;
        value = qBound(0, value, mm.value("max").toInt());
        mm.insert("brightness", value);
        m = mm;
    }
    m_display.insert("monitors", monitors);
    emit changed();
    if (m_demo)
        return;
    if (name.startsWith(QLatin1String("ddc:"))) {
        for (QVariant &d : m_ddc) {   // so that the next reading keeps it
            QVariantMap dm = d.toMap();
            if (dm.value("name").toString() == name) {
                dm.insert("brightness", value);
                d = dm;
            }
        }
        m_ddcPending.insert(name.mid(4).toInt(), value);   // only the newest value of a slider counts
        nextDdcSet();
        return;
    }
    if (name.startsWith(QLatin1String("backlight:"))) {
        // logind: the person at the computer sets their screen's backlight, no password.
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1/session/auto"),
                                                        QStringLiteral("org.freedesktop.login1.Session"), QStringLiteral("SetBrightness"));
        m << QStringLiteral("backlight") << name.mid(10) << uint(value);
        QDBusConnection::systemBus().asyncCall(m);
        return;
    }
    // Flag 1: no on-screen indicator; the slider shows the level.
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.ScreenBrightness"), QStringLiteral("/org/kde/ScreenBrightness/") + name,
                                                    QStringLiteral("org.kde.ScreenBrightness.Display"), QStringLiteral("SetBrightness"));
    m << value << uint(1);
    QDBusConnection::sessionBus().asyncCall(m);
}

// External monitors on desktops whose brightness controls don't reach them (COSMIC): ddcutil over
// the monitors' cables (DDC/CI, D55; the person at the computer may use those buses:
// 70-asimaos-ddc.rules). Slow, a second or more a monitor, so it runs in the background.
void ManagerEngine::refreshMonitors()
{
    if (m_demo || Desktop::isKde() || m_ddcBusy || QStandardPaths::findExecutable(QStringLiteral("ddcutil")).isEmpty())
        return;
    m_display.insert("searching", true);
    emit changed();
    runDdc({QStringLiteral("detect"), QStringLiteral("--terse")}, [this](int, const QString &out) {
        // "Display 1" / "Invalid display" blocks: "I2C bus: /dev/i2c-6", "Monitor: MAKER:MODEL:SERIAL".
        QList<std::pair<int, QString>> found;
        int bus = -1;
        QString label;
        bool valid = false;
        const auto keep = [&] {
            if (valid && bus >= 0)
                found.append({bus, label});
            bus = -1;
            label.clear();
            valid = false;
        };
        for (const QString &raw : out.split(QLatin1Char('\n'))) {
            const QString line = raw.trimmed();
            if (line.startsWith(QLatin1String("Display "))) {
                keep();
                valid = true;
            } else if (line.startsWith(QLatin1String("Invalid display"))) {
                keep();
            } else if (line.startsWith(QLatin1String("I2C bus:"))) {
                bool ok = false;
                const int n = line.section(QStringLiteral("/dev/i2c-"), 1).trimmed().toInt(&ok);
                bus = ok ? n : -1;
            } else if (line.startsWith(QLatin1String("Monitor:"))) {
                const QStringList parts = line.mid(8).trimmed().split(QLatin1Char(':'));
                label = parts.value(1).trimmed().isEmpty() ? parts.value(0).trimmed() : parts.value(1).trimmed();
            }
        }
        keep();
        readDdcLevels(found, {});
    });
}

void ManagerEngine::readDdcLevels(QList<std::pair<int, QString>> left, QVariantList found)
{
    if (left.isEmpty()) {
        m_ddc = found;
        m_display.insert("searching", false);
        m_display.insert("monitors", readMonitors());
        emit changed();
        nextDdcSet();   // a slider moved meanwhile
        return;
    }
    const std::pair<int, QString> next = left.takeFirst();
    const int bus = next.first;
    const QString label = next.second;
    runDdc({QStringLiteral("--bus"), QString::number(bus), QStringLiteral("getvcp"), QStringLiteral("10"), QStringLiteral("--terse")},
           [this, left, found, bus, label](int code, const QString &out) mutable {
               // Brightness is VCP feature 10: "VCP 10 C NOW MAX".
               static const QRegularExpression level(QStringLiteral("^VCP 10 C (\\d+) (\\d+)"), QRegularExpression::MultilineOption);
               const QRegularExpressionMatch m = level.match(out);
               if (code == 0 && m.hasMatch() && m.captured(2).toInt() > 0)
                   found << item({{"name", QStringLiteral("ddc:%1").arg(bus)}, {"label", label}, {"internal", false},
                                  {"brightness", m.captured(1).toInt()}, {"max", m.captured(2).toInt()}});
               readDdcLevels(left, found);
           });
}

void ManagerEngine::nextDdcSet()
{
    if (m_ddcBusy || m_ddcPending.isEmpty())
        return;
    const int bus = m_ddcPending.firstKey();
    const int value = m_ddcPending.take(bus);
    runDdc({QStringLiteral("--bus"), QString::number(bus), QStringLiteral("setvcp"), QStringLiteral("10"), QString::number(value),
            QStringLiteral("--noverify")},
           [this](int, const QString &) { nextDdcSet(); });
}

void ManagerEngine::runDdc(const QStringList &args, const std::function<void(int, const QString &)> &done)
{
    m_ddcBusy = true;
    auto *p = new QProcess(this);
    p->setStandardErrorFile(QProcess::nullDevice());
    const auto end = [this, p, done](int code) {
        if (p->property("ended").toBool())   // once: finished, or the start failing
            return;
        p->setProperty("ended", true);
        m_ddcBusy = false;
        const QString out = QString::fromUtf8(p->readAllStandardOutput());
        p->deleteLater();
        done(code, out);
    };
    connect(p, &QProcess::finished, this, [end](int code, QProcess::ExitStatus status) { end(status == QProcess::NormalExit ? code : -1); });
    connect(p, &QProcess::errorOccurred, this, [end](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            end(-1);
    });
    QTimer::singleShot(30000, p, [p] { p->kill(); });   // a monitor that never answers
    p->start(QStringLiteral("ddcutil"), args);
}

void ManagerEngine::setKeyboardLight(int level)
{
    if (!m_demo) {
        QDBusInterface kbd(QStringLiteral("org.freedesktop.UPower"), QStringLiteral("/org/freedesktop/UPower/KbdBacklight"),
                           QStringLiteral("org.freedesktop.UPower.KbdBacklight"), QDBusConnection::systemBus());
        kbd.call(QStringLiteral("SetBrightness"), level);
    }
    m_display.insert("kbdLevel", level);
    emit changed();
}

void ManagerEngine::openApp(const QString &command)
{
    const QStringList parts = QProcess::splitCommand(command);
    if (m_demo || parts.isEmpty() || !QProcess::startDetached(parts.first(), parts.mid(1)))
        emit toast(tr("Opens %1.").arg(parts.value(0)), QStringLiteral("info"));
}

// ─────────────────────────────────────────────────────────────── the battery's health over time

void ManagerEngine::readBatteryHistory()
{
    QVariantList health;
    const double now = double(QDateTime::currentSecsSinceEpoch());
    if (m_demo) {
        // A year of slow wear.
        for (int month = 0; month <= 12; ++month)
            health << item({{"t", now - (12 - month) * 30.0 * 86400}, {"v", 100.0 - month * 0.32 - (month > 7 ? (month - 7) * 0.25 : 0)},
                            {"cycles", 11 * month}});
    } else {
        QFile log(QStringLiteral("/var/lib/asimaos/battery-history"));
        if (log.open(QIODevice::ReadOnly))
            for (const QByteArray &line : log.readAll().split('\n')) {
                const QList<QByteArray> f = line.split(' ');
                const QDate day = QDate::fromString(QString::fromLatin1(f.value(0)), Qt::ISODate);
                if (f.size() >= 2 && day.isValid())
                    health << item({{"t", double(day.startOfDay().toSecsSinceEpoch())}, {"v", f.at(1).toDouble()},
                                    {"cycles", f.value(2).toInt()}});
            }
    }
    m_batteryHistory = item({{"health", health}});
    emit batteryHistoryChanged();
}

// ───────────────────────────────────────────────────────────────────────── readings for single pages

namespace {

// CoolerControl's service (fan curves and water coolers): { installed, running }.
QVariantMap fanControl()
{
    const bool installed = QFileInfo::exists(QStringLiteral("/usr/lib/systemd/system/coolercontrold.service"));
    const bool running = installed && Util::run(QStringLiteral("systemctl"), {QStringLiteral("is-active"), QStringLiteral("coolercontrold.service")})
                                          .trimmed() == QLatin1String("active");
    return Util::item({{"installed", installed}, {"running", running}});
}

} // namespace

// Read when the Hardware page opens, on its own thread (systemctl can take a moment).
void ManagerEngine::readExtras(const QStringList &which)
{
    if (m_demo || !which.contains(QLatin1String("fanControl")))
        return;
    QThread *thread = QThread::create([this] {
        const QVariantMap value = fanControl();
        QMetaObject::invokeMethod(this, [this, value] {
            m_extras.insert(QStringLiteral("fanControl"), value);
            emit extrasChanged();
        }, Qt::QueuedConnection);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

// CoolerControl's service: switched on through systemd, which asks for the administrator's password.
void ManagerEngine::startFanControl()
{
    if (m_demo) {
        m_extras.insert("fanControl", item({{"installed", true}, {"running", true}}));
        return emit extrasChanged();
    }
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code) {
        p->deleteLater();
        readExtras({QStringLiteral("fanControl")});
        if (code == 0)
            QTimer::singleShot(2500, this, [this] { openFanControl(); });
    });
    p->start(QStringLiteral("systemctl"), {QStringLiteral("enable"), QStringLiteral("--now"), QStringLiteral("coolercontrold.service")});
}

// CoolerControl's own page, served by its service on this computer only.
void ManagerEngine::openFanControl()
{
    if (m_demo || !QDesktopServices::openUrl(QUrl(QStringLiteral("http://localhost:11987"))))
        emit toast(tr("Opens CoolerControl in the browser."), QStringLiteral("info"));
}

// Asima App Center gets it: it is the one app whose online addresses can change (its Sources page),
// so no address of ours is fixed in Asima OS Manager.
void ManagerEngine::getHub()
{
    if (m_demo || !QProcess::startDetached(QStringLiteral("asimaos-appcenter"), {QStringLiteral("--set-up"), QStringLiteral("asimahub")}))
        emit toast(tr("Asima App Center installs Asima Hub."), QStringLiteral("info"));
    else
        emit toast(tr("Asima App Center is installing Asima Hub: its progress is in the notification area."), QStringLiteral("info"));
}

void ManagerEngine::openHub()
{
    if (m_demo || !QProcess::startDetached(QStringLiteral("flatpak"), {QStringLiteral("run"), QStringLiteral("io.github.asimaos.Hub")}))
        emit toast(tr("Opens Asima Hub."), QStringLiteral("info"));
}

void ManagerEngine::openSettings(const QString &module)
{
    if (m_demo || !Desktop::openSettings(module))
        emit toast(tr("Opens the desktop's settings (%1).").arg(module), QStringLiteral("info"));
}

void ManagerEngine::copyReport()
{
    QStringList lines{
        QStringLiteral("Device: %1 (%2)").arg(m_device.value("model").toString(), m_device.value("typeLabel").toString()),
        QStringLiteral("System: %1 · %2").arg(m_device.value("os").toString(), m_device.value("kernel").toString()),
        QStringLiteral("Processor: %1 · %2 cores / %3 threads").arg(m_device.value("cpu").toString()).arg(m_device.value("cores").toInt()).arg(m_device.value("threads").toInt()),
        QStringLiteral("Memory: %1 GB").arg(qRound(m_device.value("memory").toDouble() / (1024.0 * 1024 * 1024))),
    };
    for (const QVariant &g : m_device.value("gpus").toList())
        lines << QStringLiteral("Graphics: %1 (%2)").arg(g.toMap().value("name").toString(), g.toMap().value("driver").toString());
    if (m_battery.value("present").toBool())
        lines << QStringLiteral("Battery: %1% · health %2% · %3 cycles").arg(m_battery.value("percent").toInt())
                     .arg(m_battery.value("health").toInt()).arg(m_battery.value("cycles").toInt());
    QGuiApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
    emit toast(tr("System report copied."), QStringLiteral("ok"));
}
