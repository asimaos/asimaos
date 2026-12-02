#include "managerengine.h"
#include "batterycare.h"
#include "devicereadings.h"
#include "devicestate.h"
#include "powerprofiles.h"
#include "processuse.h"
#include "serviceclient.h"
#include "sysinfo.h"
#include "util.h"

#include <QClipboard>
#include <QDBusArgument>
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
    // Battery care works through KDE's helper, with or without Asima Manager's service.
    m_care = new BatteryCare(this);
    readBatteryCare();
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

// Battery care as KDE's charge-limit helper sees it (Stable 1.12: the same limit System Settings
// sets, so the two always agree).
void ManagerEngine::readBatteryCare()
{
    m_care->read([this](const QVariantMap &care) {
        const bool supported = care.value("supported").toBool();
        const int value = care.value("value", 100).toInt();
        m_careState.insert("limitSupported", supported);
        m_careState.insert("limitEnabled", supported && value < 100);
        m_careState.insert("limitFixed", care.value("fixed").toBool());
        // While charging to 100 % once, the limit shown is the one that comes back.
        const int back = m_careState.value("fullOnce").toInt();
        m_careState.insert("chargeLimit", !supported ? 100 : back > 0 ? back : value);
        for (auto it = m_careState.cbegin(); it != m_careState.cend(); ++it)
            m_battery.insert(it.key(), it.value());
        emit changed();
    });
}

void ManagerEngine::onServiceChanged(const QString &area)
{
    m_service->call(QStringLiteral("Status"), {}, [this](const QDBusMessage &r) { applyServiceStatus(ServiceClient::json(r)); });
    if (area == QLatin1String("power"))
        readBatteryCare();
}

void ManagerEngine::applyServiceStatus(const QJsonObject &s)
{
    // Shield (D55): the zone for other networks, each network in use with its zone, the ones it
    // remembers, the VPN in use and the connection attempts it stopped since the start.
    m_shield = s.value("shield").toObject().toVariantMap();
    m_shield.insert("managed", true);
    // Battery care comes from KDE's helper (readBatteryCare); the service only says whether the
    // battery charges to 100 % once, and the limit that comes back after.
    const int back = s.value("device").toObject().value("chargeLimit").toObject().value("fullOnce").toInt();
    m_careState.insert("fullOnce", back);
    m_battery.insert("fullOnce", back);
    const QJsonObject bio = s.value("biometrics").toObject();
    if (!bio.isEmpty()) {
        m_biometrics.insert("useLogin", bio.value("useLogin").toBool(true));
        m_biometrics.insert("useAfterRestart", bio.value("useAfterRestart").toBool(true));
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
    } else if (area == QLatin1String("biometrics") || (area == QLatin1String("power") && key == QLatin1String("fullOnce"))) {
        set(area, key, value.toBool());
    }
}

void ManagerEngine::needsService(const QString &what)
{
    emit toast(tr("%1 needs the Asima Manager service (asimaos-managerd), which isn't available on this computer.").arg(what), QStringLiteral("info"));
}

// ───────────────────────────────────────────────────────────────────────── demo device

void ManagerEngine::loadDemo()
{
    const DeviceState::Demo d = DeviceState::demo(QStringLiteral("handheld"));
    m_device = d.device;
    m_battery = d.battery;
    m_thermals = d.thermals;
    m_power = d.power;
    m_display = item({{"rgbLights", 2}, {"kbdAvailable", false}, {"kbdLevel", 0}, {"kbdMax", 3},
                      {"monitors", QVariantList{item({{"name", "display0"}, {"label", "Built-in Screen"}, {"internal", true}, {"brightness", 70}, {"max", 100}}),
                                                item({{"name", "display1"}, {"label", "DELL U2723QE"}, {"internal", false}, {"brightness", 45}, {"max", 100}})}}});
    m_biometrics = item({{"useLogin", true}, {"useUnlock", true}, {"useWebcam", false}, {"useAfterRestart", true}});
    m_extras = DeviceReadings::demo(QStringLiteral("handheld"));
    m_shield = item({{"managed", true}, {"zone", "home"}, {"killSwitch", false}, {"available", true},
                     {"networks", QVariantList{item({{"uuid", "8c1f0a52-demo"}, {"name", "Home Wi-Fi"}, {"kind", "wifi"},
                                                      {"device", "wlan0"}, {"zone", "home"}, {"own", true}})}},
                     {"remembered", QVariantList{item({{"uuid", "51d2e9b0-demo"}, {"name", "Café Lumen"}, {"zone", "public"}}),
                                                 item({{"uuid", "e07a4c13-demo"}, {"name", "Office"}, {"zone", "developer"}})}},
                     {"vpn", QVariantList{}}, {"stopped", 37},
                     {"since", double(QDateTime::currentSecsSinceEpoch() - 2 * 3600)}});
}

// A thin-and-light laptop: infrared camera, fingerprint in the power button, keyboard backlight.
// "ideapad": a laptop whose battery care is on or off at a level it sets itself (Lenovo).
void ManagerEngine::setDemoDevice(const QString &kind)
{
    if (!m_demo || (kind != QLatin1String("laptop") && kind != QLatin1String("ideapad")))
        return;
    const DeviceState::Demo d = DeviceState::demo(QStringLiteral("laptop"));
    m_device = d.device;
    m_battery = d.battery;
    m_thermals = d.thermals;
    m_power = d.power;
    m_display = item({{"rgbLights", 0}, {"kbdAvailable", true}, {"kbdLevel", 1}, {"kbdMax", 2},
                      {"monitors", QVariantList{item({{"name", "display0"}, {"label", "Built-in Screen"}, {"internal", true}, {"brightness", 60}, {"max", 100}})}}});
    m_extras = DeviceReadings::demo(QStringLiteral("laptop"));
    if (kind == QLatin1String("ideapad")) {
        m_device.insert("model", QStringLiteral("Lenovo IdeaPad Gaming 3"));
        m_battery.insert("limitFixed", true);
    }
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
    // RGB lights are Asima Gaming's; the Display page only points there when there are some.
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

    m_biometrics = item({{"useLogin", true}, {"useUnlock", true}, {"useWebcam", false}, {"useAfterRestart", true}});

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
    const bool wasCharging = m_battery.value("status").toString() != QLatin1String("Discharging");
    m_battery = DeviceState::battery();
    for (auto it = m_careState.cbegin(); it != m_careState.cend(); ++it)
        m_battery.insert(it.key(), it.value());
    // Charging to 100 % once ends when the charger comes out (the service does it): read it again.
    if (m_service && wasCharging && m_careState.value("fullOnce").toInt() > 0
        && m_battery.value("status").toString() == QLatin1String("Discharging"))
        QTimer::singleShot(2000, this, [this] { onServiceChanged(QStringLiteral("power")); });
    m_thermals = DeviceState::thermals();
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
                        : area == QLatin1String("biometrics") ? &m_biometrics
                        : area == QLatin1String("power") ? &m_battery : nullptr;
    if (!target)
        return;

    if (area == QLatin1String("power") && key == QLatin1String("fullOnce")) {
        // Charge to 100 % once (the service lifts the limit until the charger comes out).
        if (!m_demo && !m_service)
            return needsService(tr("Charging to 100 % once"));
        if (!m_demo)
            applySetting(area, key, value);
        const int back = value.toBool() ? m_battery.value("chargeLimit").toInt() : 0;
        m_careState.insert("fullOnce", back);
        m_battery.insert("fullOnce", back);
        emit toast(back > 0 ? tr("The battery charges to 100 % this time. Battery care comes back when you unplug the charger.")
                            : tr("Battery care is back on."), QStringLiteral("ok"));
        emit changed();
        return;
    }
    if (!m_demo && area == QLatin1String("power")
        && (key == QLatin1String("chargeLimit") || key == QLatin1String("limitEnabled"))) {
        // Through KDE's charge-limit helper (it asks for the administrator's password); the service
        // then remembers the limit so the next start puts it back on laptops that forget it.
        const int limit = m_battery.value("chargeLimit").toInt();
        const int percent = key == QLatin1String("chargeLimit") ? value.toInt()
                          : value.toBool() ? (limit > 0 && limit < 100 ? limit : 80) : 100;
        m_care->set(percent, [this, percent](bool ok, const QString &error) {
            if (ok) {
                if (m_service)
                    m_service->call(QStringLiteral("Set"), {QStringLiteral("power"), QStringLiteral("chargeLimit"),
                                                            QVariant::fromValue(QDBusVariant(percent))});
                emit toast(percent < 100 ? tr("Battery care is on.") : tr("Battery care is off: the battery charges fully."),
                           QStringLiteral("ok"));
            } else if (!error.isEmpty()) {
                emit toast(tr("Battery care couldn't be changed: %1").arg(error), QStringLiteral("warn"));
            }
            readBatteryCare();
        });
    } else if (!m_demo) {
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
// the built-in one, and external monitors over the cable (DDC/CI, D55) where they allow it.
QVariantList ManagerEngine::readMonitors() const
{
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
    // Flag 1: no on-screen indicator; the slider shows the level.
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.ScreenBrightness"), QStringLiteral("/org/kde/ScreenBrightness/") + name,
                                                    QStringLiteral("org.kde.ScreenBrightness.Display"), QStringLiteral("SetBrightness"));
    m << value << uint(1);
    QDBusConnection::sessionBus().asyncCall(m);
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

// ───────────────────────────────────────────────────────────────────────── what's using the battery

void ManagerEngine::measureBatteryUse()
{
    if (m_measuring)
        return;
    if (m_demo) {
        m_batteryUse = {
            item({{"name", "Firefox"}, {"icon", "firefox"}, {"share", 0.46}, {"core", 38}}),
            item({{"name", "Steam"}, {"icon", "steam"}, {"share", 0.27}, {"core", 22}}),
            item({{"name", "Plasma"}, {"icon", "plasma"}, {"share", 0.12}, {"core", 10}}),
            item({{"name", "Visual Studio Code"}, {"icon", "com.visualstudio.code"}, {"share", 0.09}, {"core", 7}}),
        };
        return emit batteryUseChanged();
    }
    m_measuring = true;
    emit batteryUseChanged();
    ProcessUse::measure(this, ProcessUse::Whose::Mine, 4, 6, [this](const QVariantList &users, double) {
        m_batteryUse = users;
        m_measuring = false;
        emit batteryUseChanged();
    });
}

// ───────────────────────────────────────────────────────────────────────── the battery over time

void ManagerEngine::readBatteryHistory()
{
    QVariantList health, level;
    const double now = double(QDateTime::currentSecsSinceEpoch());
    if (m_demo) {
        // A year of slow wear, and a day of use: charged to the limit overnight, used in the day.
        for (int month = 0; month <= 12; ++month)
            health << item({{"t", now - (12 - month) * 30.0 * 86400}, {"v", 100.0 - month * 0.32 - (month > 7 ? (month - 7) * 0.25 : 0)},
                            {"cycles", 11 * month}});
        double v = 41;
        for (int i = 0; i <= 96; ++i) {
            const int hour = (i / 4 + 9) % 24;
            v = hour < 7 ? qMin(80.0, v + 6) : hour < 9 ? v : qMax(12.0, v - (hour > 18 ? 2.5 : 1.4));
            level << item({{"t", now - (96 - i) * 900.0}, {"v", v}});
        }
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
        // UPower keeps the charge level: the last day, at most one point every ten minutes.
        const QString name = m_battery.value("name").toString();
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UPower"),
                                                        QStringLiteral("/org/freedesktop/UPower/devices/battery_") + name,
                                                        QStringLiteral("org.freedesktop.UPower.Device"), QStringLiteral("GetHistory"));
        m << QStringLiteral("charge") << uint(86400) << uint(144);
        const QDBusMessage r = name.isEmpty() ? QDBusMessage() : QDBusConnection::systemBus().call(m, QDBus::Block, 2000);
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) {
            const QDBusArgument arg = r.arguments().first().value<QDBusArgument>();
            arg.beginArray();
            while (!arg.atEnd()) {
                uint t = 0, state = 0;
                double v = 0;
                arg.beginStructure();
                arg >> t >> v >> state;
                arg.endStructure();
                if (v > 0)
                    level << item({{"t", double(t)}, {"v", v}});
            }
            arg.endArray();
            std::sort(level.begin(), level.end(), [](const QVariant &a, const QVariant &b) {
                return a.toMap().value("t").toDouble() < b.toMap().value("t").toDouble();
            });
        }
    }
    m_batteryHistory = item({{"health", health}, {"level", level}});
    emit batteryHistoryChanged();
}

// ───────────────────────────────────────────────────────────────────────── readings for single pages

namespace {

QVariant readOne(const QString &what)
{
    if (what == QLatin1String("nightLight"))
        return DeviceReadings::nightLight();
    if (what == QLatin1String("buttons"))
        return DeviceReadings::buttons();
    if (what == QLatin1String("radios"))
        return DeviceReadings::radios();
    if (what == QLatin1String("privacy"))
        return DeviceReadings::privacy();
    if (what == QLatin1String("printers"))
        return DeviceReadings::printers();
    if (what == QLatin1String("sensors"))
        return DeviceReadings::sensors();
    if (what == QLatin1String("mice"))
        return DeviceReadings::mice();
    if (what == QLatin1String("wired"))
        return DeviceReadings::wired();
    if (what == QLatin1String("fanControl"))
        return DeviceReadings::fanControl();
    return {};
}

} // namespace

// Each reading runs on its own thread (some ask programs or services that take a moment) and
// lands on the page when it's there.
void ManagerEngine::readExtras(const QStringList &which)
{
    if (m_demo)
        return;
    for (const QString &what : which) {
        if (what == QLatin1String("sensors")) {   // quick, and read every few seconds while shown
            m_extras.insert(what, DeviceReadings::sensors());
            emit extrasChanged();
            continue;
        }
        if (what == QLatin1String("printers")) {
            // A scanning app: Skanpage, as a system app or a Flatpak.
            const bool flatpak = QFileInfo::exists(QStringLiteral("/var/lib/flatpak/exports/share/applications/org.kde.skanpage.desktop"))
                              || QFileInfo::exists(QDir::homePath() + QStringLiteral("/.local/share/flatpak/exports/share/applications/org.kde.skanpage.desktop"));
            m_extras.insert("scanApp", Util::has(QStringLiteral("skanpage")) ? QStringLiteral("skanpage")
                                       : flatpak ? QStringLiteral("flatpak run org.kde.skanpage") : QString());
        }
        QThread *thread = QThread::create([this, what] {
            const QVariant value = readOne(what);
            QMetaObject::invokeMethod(this, [this, what, value] {
                m_extras.insert(what, value);
                emit extrasChanged();
            }, Qt::QueuedConnection);
        });
        connect(thread, &QThread::finished, thread, &QObject::deleteLater);
        thread->start();
    }
}

void ManagerEngine::setWakeOnLan(const QString &uuid, bool on)
{
    QVariantList wired = m_extras.value("wired").toList();
    for (QVariant &w : wired) {
        QVariantMap m = w.toMap();
        if (m.value("uuid").toString() == uuid)
            m.insert("wake", on);
        w = m;
    }
    m_extras.insert("wired", wired);
    emit extrasChanged();
    if (m_demo)
        return;
    QThread *thread = QThread::create([this, uuid, on] {
        const bool ok = DeviceReadings::setWakeOnLan(uuid, on);
        QMetaObject::invokeMethod(this, [this, ok] {
            if (!ok)
                emit toast(tr("Wake-on-LAN couldn't be changed."), QStringLiteral("warn"));
            readExtras({QStringLiteral("wired")});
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

void ManagerEngine::setMicrophoneMuted(bool muted)
{
    QVariantMap privacy = m_extras.value("privacy").toMap();
    privacy.insert("micMuted", muted);
    m_extras.insert("privacy", privacy);
    emit extrasChanged();
    if (!m_demo)
        DeviceReadings::setMicrophoneMuted(muted);
}

void ManagerEngine::forgetCameraPermission(const QString &app)
{
    QVariantMap privacy = m_extras.value("privacy").toMap();
    QVariantList apps = privacy.value("cameraApps").toList();
    apps.erase(std::remove_if(apps.begin(), apps.end(), [&](const QVariant &a) { return a.toMap().value("id").toString() == app; }), apps.end());
    privacy.insert("cameraApps", apps);
    m_extras.insert("privacy", privacy);
    emit extrasChanged();
    if (!m_demo)
        DeviceReadings::forgetCameraPermission(app);
    emit toast(tr("It asks again the next time it wants the camera."), QStringLiteral("ok"));
}

// SANE's scanners (USB and network: some take a few seconds to answer).
void ManagerEngine::findScanners()
{
    if (m_extras.value("scanning").toBool())
        return;
    m_extras.insert("scanning", true);
    emit extrasChanged();
    if (m_demo) {
        QTimer::singleShot(1500, this, [this] {
            m_extras.insert("scanners", QVariantList{item({{"name", "HP ENVY 6000 series flatbed scanner"}, {"device", "escl:demo"}})});
            m_extras.insert("scanning", false);
            emit extrasChanged();
        });
        return;
    }
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p] {
        static const QRegularExpression line(QStringLiteral("^device `(.+)' is an? (.+)$"));
        QVariantList found;
        for (const QString &l : QString::fromUtf8(p->readAllStandardOutput()).split(QLatin1Char('\n')))
            if (const auto m = line.match(l.trimmed()); m.hasMatch())
                found << item({{"device", m.captured(1)}, {"name", m.captured(2)}});
        m_extras.insert("scanners", found);
        m_extras.insert("scanning", false);
        emit extrasChanged();
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        m_extras.insert("scanning", false);
        emit extrasChanged();
        p->deleteLater();
    });
    p->start(QStringLiteral("scanimage"), {QStringLiteral("-L")});
    QTimer::singleShot(30000, p, [p] { p->kill(); });
}

// A gaming mouse's settings through libratbag (ratbagd), saved on the mouse itself.
void ManagerEngine::changeMouse(const QString &device, const std::function<bool()> &change, const std::function<void(QVariantMap &)> &demo)
{
    if (m_demo) {
        QVariantList mice = m_extras.value("mice").toList();
        for (QVariant &m : mice) {
            QVariantMap mm = m.toMap();
            if (mm.value("path").toString() == device)
                demo(mm);
            m = mm;
        }
        m_extras.insert("mice", mice);
        emit extrasChanged();
        return;
    }
    if (!change())
        emit toast(tr("The mouse didn't take the change."), QStringLiteral("warn"));
    readExtras({QStringLiteral("mice")});
}

void ManagerEngine::setMouseLevel(const QString &device, const QString &level)
{
    changeMouse(device, [=] { return DeviceReadings::setMouseLevel(device, level); }, [&](QVariantMap &m) {
        QVariantList levels = m.value("levels").toList();
        for (QVariant &l : levels) {
            QVariantMap lm = l.toMap();
            lm.insert("active", lm.value("path").toString() == level);
            l = lm;
        }
        m.insert("levels", levels);
    });
}

void ManagerEngine::setMouseDpi(const QString &device, const QString &level, int dpi)
{
    changeMouse(device, [=] { return DeviceReadings::setMouseDpi(device, level, dpi); }, [&](QVariantMap &m) {
        QVariantList levels = m.value("levels").toList();
        for (QVariant &l : levels) {
            QVariantMap lm = l.toMap();
            if (lm.value("path").toString() == level)
                lm.insert("dpi", dpi);
            l = lm;
        }
        m.insert("levels", levels);
    });
}

void ManagerEngine::setMouseRate(const QString &device, const QString &profile, int rate)
{
    changeMouse(device, [=] { return DeviceReadings::setMouseRate(device, profile, rate); }, [&](QVariantMap &m) { m.insert("rate", rate); });
}

void ManagerEngine::getHub()
{
    static const QUrl latest(QStringLiteral("https://github.com/asimaos/asimaos-hub/releases/latest/download/AsimaHub-x86_64.flatpak"));
    if (m_demo || !QDesktopServices::openUrl(latest))
        emit toast(tr("Opens the download of Asima Hub in the browser."), QStringLiteral("info"));
    else
        emit toast(tr("The browser downloads Asima Hub. Open the file: Asima App Center installs it."), QStringLiteral("info"));
}

void ManagerEngine::openHub()
{
    if (m_demo || !QProcess::startDetached(QStringLiteral("flatpak"), {QStringLiteral("run"), QStringLiteral("io.github.asimaos.Hub")}))
        emit toast(tr("Opens Asima Hub."), QStringLiteral("info"));
}

void ManagerEngine::openSettings(const QString &module)
{
    if (m_demo || !QProcess::startDetached(QStringLiteral("systemsettings"), {module}))
        emit toast(tr("Opens System Settings (%1).").arg(module), QStringLiteral("info"));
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
