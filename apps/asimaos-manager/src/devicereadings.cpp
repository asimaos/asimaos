#include "devicereadings.h"
#include "processuse.h"
#include "sysinfo.h"
#include "util.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHash>
#include <QLocale>
#include <QObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QtNumeric>

#include <algorithm>
#include <unistd.h>

using Util::item;

namespace {

QDBusMessage call(const QDBusConnection &bus, const QString &service, const QString &path, const QString &iface,
                  const QString &method, const QVariantList &args = {})
{
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, iface, method);
    m.setArguments(args);
    return bus.call(m, QDBus::Block, 2000);
}

QVariantMap allProperties(const QDBusConnection &bus, const QString &service, const QString &path, const QString &iface)
{
    const QDBusMessage r = call(bus, service, path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"), {iface});
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
        return {};
    return qdbus_cast<QVariantMap>(r.arguments().first());
}

QVariant property(const QDBusConnection &bus, const QString &service, const QString &path, const QString &iface, const QString &name)
{
    const QDBusMessage r = call(bus, service, path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"), {iface, name});
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
        return {};
    return r.arguments().first().value<QDBusVariant>().variant();
}

bool setProperty(const QDBusConnection &bus, const QString &service, const QString &path, const QString &iface,
                 const QString &name, const QVariant &value)
{
    const QDBusMessage r = call(bus, service, path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Set"),
                                {iface, name, QVariant::fromValue(QDBusVariant(value))});
    return r.type() == QDBusMessage::ReplyMessage;
}

// busctl's JSON for a call whose reply Qt would need custom types for: the reply's first value.
QJsonValue busctl(bool system, const QStringList &args)
{
    const QString out = Util::run(QStringLiteral("busctl"), QStringList{system ? QStringLiteral("--system") : QStringLiteral("--user"),
                                                                        QStringLiteral("--json=short"), QStringLiteral("call")} + args);
    return QJsonDocument::fromJson(out.toUtf8()).object().value(QStringLiteral("data")).toArray().at(0);
}

// A value of a KDE configuration file, the person's own first, then the system's.
QString kconfig(const QString &file, const QString &group, const QString &key)
{
    for (const QString &dir : {QDir::homePath() + QStringLiteral("/.config/"), QStringLiteral("/etc/xdg/")}) {
        QFile f(dir + file);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        bool in = false;
        for (const QString &raw : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
            const QString line = raw.trimmed();
            if (line.startsWith(QLatin1Char('[')))
                in = line == group;
            else if (in && line.section(QLatin1Char('='), 0, 0).trimmed() == key)
                return line.section(QLatin1Char('='), 1).trimmed();
        }
    }
    return {};
}

// Plasma's power actions (PowerDevil's PowerButtonAction).
QString actionText(uint action)
{
    switch (action) {
    case 0: return QObject::tr("Nothing");
    case 1: return QObject::tr("Sleep");
    case 2: return QObject::tr("Hibernate");
    case 8: return QObject::tr("Shut down");
    case 16: return QObject::tr("Ask what to do");
    case 32: return QObject::tr("Lock the screen");
    case 64: return QObject::tr("Turn off the screen");
    case 128: return QObject::tr("Turn the screen off or on");
    default: return QObject::tr("Something else");
    }
}

// `lpoptions -p NAME`: key=value pairs, values quoted ('…' or "…") or with escaped spaces.
QVariantMap cupsOptions(const QString &text)
{
    QVariantMap out;
    QString key, value;
    bool inKey = true;
    QChar quote;
    auto finish = [&] {
        if (!key.isEmpty())
            out.insert(key, value);
        key.clear();
        value.clear();
        inKey = true;
    };
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (!quote.isNull()) {
            if (c == quote)
                quote = QChar();
            else
                value += c;
        } else if (c == QLatin1Char('\\') && i + 1 < text.size()) {
            (inKey ? key : value) += text.at(++i);
        } else if (inKey && c == QLatin1Char('=')) {
            inKey = false;
        } else if (!inKey && (c == QLatin1Char('\'') || c == QLatin1Char('"'))) {
            quote = c;
        } else if (c.isSpace()) {
            finish();
        } else {
            (inKey ? key : value) += c;
        }
    }
    finish();
    return out;
}

// A friendly name for a sensor chip (hwmon's name; unknown chips keep it).
QString chipTitle(const QString &chip)
{
    static const QList<QPair<const char *, QStringList>> titles{
        {QT_TRANSLATE_NOOP("QObject", "Processor"), {"k10temp", "zenpower", "coretemp", "cpu_thermal"}},
        {QT_TRANSLATE_NOOP("QObject", "Graphics (AMD)"), {"amdgpu", "radeon"}},
        {QT_TRANSLATE_NOOP("QObject", "Graphics (NVIDIA)"), {"nouveau"}},
        {QT_TRANSLATE_NOOP("QObject", "Graphics (Intel)"), {"i915", "xe"}},
        {QT_TRANSLATE_NOOP("QObject", "SSD"), {"nvme"}},
        {QT_TRANSLATE_NOOP("QObject", "Disk"), {"drivetemp"}},
        {QT_TRANSLATE_NOOP("QObject", "Memory"), {"spd5118", "jc42"}},
        {QT_TRANSLATE_NOOP("QObject", "Motherboard"), {"nct6775", "nct6683", "nct6687", "it87", "asusec", "gigabyte_wmi"}},
        {QT_TRANSLATE_NOOP("QObject", "Motherboard (ACPI)"), {"acpitz"}},
        {QT_TRANSLATE_NOOP("QObject", "Laptop sensors"), {"thinkpad", "asus", "asus_wmi_sensors", "dell_smm", "hp", "msi_ec"}},
    };
    if (chip.startsWith(QLatin1String("BAT")))
        return QObject::tr("Battery");
    if (chip.startsWith(QLatin1String("iwlwifi")) || chip.startsWith(QLatin1String("mt79")) || chip.startsWith(QLatin1String("ath")))
        return QObject::tr("Wi-Fi");
    for (const auto &[title, chips] : titles)
        if (chips.contains(chip))
            return QObject::tr(title);
    return chip;
}

double number(const QString &path)
{
    bool ok = false;
    const double v = SysInfo::readTrimmed(path).toDouble(&ok);
    return ok ? v : qQNaN();
}

} // namespace

namespace DeviceReadings {

// ───────────────────────────────────────────────────────────────────────── screen and power

QVariantMap nightLight()
{
    const QVariantMap p = allProperties(QDBusConnection::sessionBus(), QStringLiteral("org.kde.KWin"),
                                        QStringLiteral("/org/kde/KWin/NightLight"), QStringLiteral("org.kde.KWin.NightLight"));
    if (p.isEmpty() || !p.value("available").toBool())
        return item({{"available", false}});
    const bool enabled = p.value("enabled").toBool();
    const bool day = p.value("daylight").toBool();
    const qint64 next = p.value("scheduledTransitionDateTime").toLongLong();
    const QString at = next > 0 ? QLocale().toString(QDateTime::fromSecsSinceEpoch(next).time(), QLocale::ShortFormat) : QString();
    QString state;
    if (!enabled)
        state = QObject::tr("Off");
    else if (p.value("inhibited").toBool())
        state = QObject::tr("Paused for now");
    else if (p.value("mode").toInt() == 3)   // KWin's "always on"
        state = QObject::tr("On all the time");
    else if (!at.isEmpty())
        state = day ? QObject::tr("Comes on at %1").arg(at) : QObject::tr("On now, until %1").arg(at);
    else
        state = QObject::tr("On");
    return item({{"available", true}, {"enabled", enabled}, {"active", enabled && p.value("running").toBool()}, {"state", state}});
}

QVariantMap buttons()
{
    // PowerDevil's defaults (Plasma 6.8): the lid sleeps (does nothing in a virtual machine), the
    // power button asks, and the lid is ignored while another screen is connected.
    const QString virt = Util::run(QStringLiteral("systemd-detect-virt"), {}).trimmed();
    const uint lidDefault = !virt.isEmpty() && virt != QLatin1String("none") ? 0 : 1;
    auto value = [](const QString &profile, const QString &key, uint fallback) {
        bool ok = false;
        const uint v = kconfig(QStringLiteral("powerdevilrc"), QStringLiteral("[%1][SuspendAndShutdown]").arg(profile), key).toUInt(&ok);
        return ok ? v : fallback;
    };
    const QDir lids(QStringLiteral("/proc/acpi/button/lid"));
    return item({{"hasLid", lids.exists() && !lids.isEmpty()},
                 {"lidPlugged", actionText(value(QStringLiteral("AC"), QStringLiteral("LidAction"), lidDefault))},
                 {"lidBattery", actionText(value(QStringLiteral("Battery"), QStringLiteral("LidAction"), lidDefault))},
                 {"button", actionText(value(QStringLiteral("AC"), QStringLiteral("PowerButtonAction"), 16))},
                 {"notWithScreen", kconfig(QStringLiteral("powerdevilrc"), QStringLiteral("[AC][SuspendAndShutdown]"),
                                           QStringLiteral("InhibitLidActionWhenExternalMonitorPresent")) != QLatin1String("false")}});
}

// ───────────────────────────────────────────────────────────────────────── radios

QVariantMap radios()
{
    // The kernel's radio switches: a soft block is Plasma's switch, a hard one the laptop's key.
    QHash<QString, QString> blocked;   // type → "", "soft" or "hard"
    const QDir rfkill(QStringLiteral("/sys/class/rfkill"));
    for (const QString &r : rfkill.entryList(QDir::Dirs | QDir::System | QDir::NoDotAndDotDot)) {
        const QString base = rfkill.filePath(r) + QLatin1Char('/');
        const QString type = SysInfo::readTrimmed(base + QStringLiteral("type"));
        const QString state = SysInfo::readTrimmed(base + QStringLiteral("hard")) == QLatin1String("1") ? QStringLiteral("hard")
                            : SysInfo::readTrimmed(base + QStringLiteral("soft")) == QLatin1String("1") ? QStringLiteral("soft")
                                                                                                          : QString();
        if (!blocked.contains(type) || state.isEmpty())
            blocked.insert(type, state);
    }
    const bool wifi = blocked.contains(QStringLiteral("wlan")), bt = blocked.contains(QStringLiteral("bluetooth"));
    const bool airplane = !blocked.isEmpty() && std::all_of(blocked.cbegin(), blocked.cend(), [](const QString &s) { return !s.isEmpty(); });

    // The Wi-Fi network in use (nmcli escapes ":" in names as "\:").
    QString network;
    for (const QString &line : Util::run(QStringLiteral("nmcli"), {QStringLiteral("-t"), QStringLiteral("-f"),
                                                                   QStringLiteral("TYPE,STATE,CONNECTION"), QStringLiteral("device")})
                                   .split(QLatin1Char('\n'))) {
        const QStringList f = QString(line).replace(QStringLiteral("\\:"), QStringLiteral("\x01")).split(QLatin1Char(':'));
        if (f.size() >= 3 && f.at(0) == QLatin1String("wifi") && f.at(1) == QLatin1String("connected"))
            network = QString(f.at(2)).replace(QLatin1Char('\x01'), QLatin1Char(':'));
    }

    // Bluetooth devices connected now, with their battery where they report it.
    QVariantList devices;
    if (bt && blocked.value(QStringLiteral("bluetooth")).isEmpty()) {
        const QJsonObject objects = busctl(true, {QStringLiteral("org.bluez"), QStringLiteral("/"),
                                                  QStringLiteral("org.freedesktop.DBus.ObjectManager"), QStringLiteral("GetManagedObjects")})
                                        .toObject();
        for (const QJsonValue &v : objects) {
            const QJsonObject dev = v.toObject().value(QStringLiteral("org.bluez.Device1")).toObject();
            auto get = [](const QJsonObject &o, const char *key) { return o.value(QLatin1String(key)).toObject().value(QStringLiteral("data")); };
            if (dev.isEmpty() || !get(dev, "Connected").toBool())
                continue;
            const QJsonObject battery = v.toObject().value(QStringLiteral("org.bluez.Battery1")).toObject();
            devices << item({{"name", get(dev, "Alias").toString(get(dev, "Name").toString())},
                             {"icon", get(dev, "Icon").toString(QStringLiteral("preferences-system-bluetooth"))},
                             {"battery", battery.isEmpty() ? -1 : get(battery, "Percentage").toInt(-1)}});
        }
    }
    return item({{"wifi", wifi}, {"wifiBlocked", blocked.value(QStringLiteral("wlan"))}, {"network", network},
                 {"bluetooth", bt}, {"bluetoothBlocked", blocked.value(QStringLiteral("bluetooth"))},
                 {"airplane", airplane}, {"devices", devices}});
}

QVariantList wired()
{
    QVariantList out;
    for (const QString &line : Util::run(QStringLiteral("nmcli"), {QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("UUID,TYPE,DEVICE,NAME"),
                                                                   QStringLiteral("connection"), QStringLiteral("show")})
                                   .split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList f = QString(line).replace(QStringLiteral("\\:"), QStringLiteral("\x01")).split(QLatin1Char(':'));
        if (f.size() < 4 || f.at(1) != QLatin1String("802-3-ethernet"))
            continue;
        const QString uuid = f.at(0), device = f.at(2);
        // "magic", "default" (NetworkManager's: off unless set elsewhere) or a list of ways.
        const QString wake = Util::run(QStringLiteral("nmcli"), {QStringLiteral("-g"), QStringLiteral("802-3-ethernet.wake-on-lan"),
                                                                 QStringLiteral("connection"), QStringLiteral("show"), uuid}).trimmed();
        const QString mac = device.isEmpty() ? QString()
                          : Util::run(QStringLiteral("nmcli"), {QStringLiteral("-g"), QStringLiteral("GENERAL.HWADDR"), QStringLiteral("device"),
                                                                QStringLiteral("show"), device}).trimmed().remove(QLatin1Char('\\'));
        out << item({{"uuid", uuid}, {"name", QString(f.mid(3).join(QLatin1Char(':'))).replace(QLatin1Char('\x01'), QLatin1Char(':'))},
                     {"device", device}, {"mac", mac}, {"wake", wake.contains(QLatin1String("magic"))}});
    }
    return out;
}

// Through NetworkManager (it asks for the password where its rules want one); it applies when the
// connection comes up again.
bool setWakeOnLan(const QString &uuid, bool on)
{
    QProcess p;
    p.start(QStringLiteral("nmcli"), {QStringLiteral("connection"), QStringLiteral("modify"), uuid, QStringLiteral("802-3-ethernet.wake-on-lan"),
                                      on ? QStringLiteral("magic") : QStringLiteral("default")});
    return p.waitForFinished(30000) && p.exitCode() == 0;
}

QVariantMap fanControl()
{
    const bool installed = QFileInfo::exists(QStringLiteral("/usr/lib/systemd/system/coolercontrold.service"));
    const bool running = installed && Util::run(QStringLiteral("systemctl"), {QStringLiteral("is-active"), QStringLiteral("coolercontrold.service")})
                                          .trimmed() == QLatin1String("active");
    return item({{"installed", installed}, {"running", running}});
}

// ───────────────────────────────────────────────────────────────────────── camera and microphone

QVariantMap privacy()
{
    QVariantList recording;
    QSet<QString> seen;
    auto add = [&](const QString &name, const QString &icon, const QString &what) {
        if (name.isEmpty() || seen.contains(what + name))
            return;
        seen.insert(what + name);
        recording << item({{"name", name}, {"icon", icon.isEmpty() ? QStringLiteral("application-x-executable") : icon}, {"what", what}});
    };
    // PipeWire's streams that record now: the microphone, and cameras used through PipeWire.
    const QJsonArray objects = QJsonDocument::fromJson(Util::run(QStringLiteral("pw-dump"), {}).toUtf8()).array();
    for (const QJsonValue &v : objects) {
        const QJsonObject o = v.toObject();
        const QJsonObject info = o.value(QStringLiteral("info")).toObject();
        const QJsonObject props = info.value(QStringLiteral("props")).toObject();
        const QString cls = props.value(QStringLiteral("media.class")).toString();
        if (o.value(QStringLiteral("type")).toString() != QLatin1String("PipeWire:Interface:Node")
            || info.value(QStringLiteral("state")).toString() != QLatin1String("running"))
            continue;
        // Level meters and recordings of what the speakers play aren't the microphone.
        auto yes = [&props](const QString &key) {
            const QJsonValue v = props.value(key);
            return v.toBool() || v.toString() == QLatin1String("true");
        };
        if (yes(QStringLiteral("stream.monitor")) || yes(QStringLiteral("stream.capture.sink")))
            continue;
        const QString binary = props.value(QStringLiteral("application.process.binary")).toString();
        const QString name = props.value(QStringLiteral("application.name")).toString(binary);
        const QString icon = props.value(QStringLiteral("application.icon-name")).toString(ProcessUse::appLooks(binary).second);
        if (cls == QLatin1String("Stream/Input/Audio"))
            add(name, icon, QStringLiteral("microphone"));
        else if (cls == QLatin1String("Stream/Input/Video"))
            add(name, icon, QStringLiteral("camera"));
    }
    // Cameras opened directly (V4L2) by the person's own programs.
    const uint me = getuid();
    for (const QString &pid : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool isPid = false;
        pid.toUInt(&isPid);
        if (!isPid || QFileInfo(QStringLiteral("/proc/") + pid).ownerId() != me)
            continue;
        const QDir fds(QStringLiteral("/proc/%1/fd").arg(pid));
        for (const QFileInfo &fd : fds.entryInfoList(QDir::System | QDir::NoDotAndDotDot)) {
            if (!fd.symLinkTarget().startsWith(QLatin1String("/dev/video")))
                continue;
            const QString program = SysInfo::readTrimmed(QStringLiteral("/proc/%1/comm").arg(pid));
            const auto [name, icon] = ProcessUse::appLooks(program);
            add(name, icon, QStringLiteral("camera"));
            break;
        }
    }

    // The microphone (WirePlumber's default source) and whether it is muted.
    const QString volume = Util::run(QStringLiteral("wpctl"), {QStringLiteral("get-volume"), QStringLiteral("@DEFAULT_AUDIO_SOURCE@")});

    // Flatpak apps' camera permission (the portal's permission store).
    QVariantList cameraApps;
    const QJsonObject table = busctl(false, {QStringLiteral("org.freedesktop.impl.portal.PermissionStore"),
                                             QStringLiteral("/org/freedesktop/impl/portal/PermissionStore"),
                                             QStringLiteral("org.freedesktop.impl.portal.PermissionStore"), QStringLiteral("Lookup"),
                                             QStringLiteral("ss"), QStringLiteral("devices"), QStringLiteral("camera")})
                                  .toObject();
    for (auto it = table.begin(); it != table.end(); ++it) {
        if (it.key().isEmpty())
            continue;
        const auto [name, icon] = ProcessUse::appLooks(it.key());
        cameraApps << item({{"id", it.key()}, {"name", name}, {"icon", icon},
                            {"allowed", it.value().toArray().at(0).toString() == QLatin1String("yes")}});
    }
    return item({{"mic", volume.startsWith(QLatin1String("Volume:"))}, {"micMuted", volume.contains(QLatin1String("[MUTED]"))},
                 {"recording", recording}, {"cameraApps", cameraApps}});
}

void setMicrophoneMuted(bool muted)
{
    Util::run(QStringLiteral("wpctl"), {QStringLiteral("set-mute"), QStringLiteral("@DEFAULT_AUDIO_SOURCE@"),
                                        muted ? QStringLiteral("1") : QStringLiteral("0")});
}

// The app is asked again the next time it wants the camera.
void forgetCameraPermission(const QString &app)
{
    call(QDBusConnection::sessionBus(), QStringLiteral("org.freedesktop.impl.portal.PermissionStore"),
         QStringLiteral("/org/freedesktop/impl/portal/PermissionStore"), QStringLiteral("org.freedesktop.impl.portal.PermissionStore"),
         QStringLiteral("DeletePermission"), {QStringLiteral("devices"), QStringLiteral("camera"), app});
}

// ───────────────────────────────────────────────────────────────────────── printers

QVariantList printers()
{
    const QStringList names = Util::run(QStringLiteral("lpstat"), {QStringLiteral("-e")}).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (names.isEmpty())
        return {};
    const QString def = Util::run(QStringLiteral("lpstat"), {QStringLiteral("-d")}).section(QLatin1Char(':'), 1).trimmed();
    QHash<QString, int> jobs;   // "NAME-ID user size date"
    for (const QString &line : Util::run(QStringLiteral("lpstat"), {QStringLiteral("-o")}).split(QLatin1Char('\n'), Qt::SkipEmptyParts))
        ++jobs[line.section(QLatin1Char(' '), 0, 0).section(QLatin1Char('-'), 0, -2)];
    QVariantList out;
    for (const QString &name : names) {
        const QVariantMap o = cupsOptions(Util::run(QStringLiteral("lpoptions"), {QStringLiteral("-p"), name}));
        const int state = o.value("printer-state").toInt();
        const QStringList inkNames = o.value("marker-names").toString().split(QLatin1Char(','), Qt::SkipEmptyParts);
        const QStringList levels = o.value("marker-levels").toString().split(QLatin1Char(','));
        const QStringList colors = o.value("marker-colors").toString().split(QLatin1Char(','));
        QVariantList ink;
        for (qsizetype i = 0; i < inkNames.size(); ++i) {
            const int level = levels.value(i, QStringLiteral("-1")).toInt();
            const QString color = colors.value(i).trimmed();
            ink << item({{"name", inkNames.at(i)}, {"level", level >= 0 ? qMin(level, 100) : -1},
                         {"color", color.startsWith(QLatin1Char('#')) && color.size() >= 7 ? color.left(7) : QString()}});
        }
        QString reason = o.value("printer-state-reasons").toString();
        if (reason == QLatin1String("none"))
            reason.clear();
        out << item({{"name", name}, {"title", o.value("printer-info", name)}, {"model", o.value("printer-make-and-model")},
                     {"state", state == 4 ? "printing" : state == 5 ? "stopped" : "idle"}, {"reason", reason},
                     {"jobs", jobs.value(name)}, {"isDefault", name == def}, {"ink", ink}});
    }
    return out;
}

// ───────────────────────────────────────────────────────────────────────── sensors

QVariantList sensors()
{
    QVariantList chips;
    const QString root = QStringLiteral("/sys/class/hwmon/");
    QStringList dirs = QDir(root).entryList(QDir::Dirs | QDir::System | QDir::NoDotAndDotDot);
    std::sort(dirs.begin(), dirs.end(), [](const QString &a, const QString &b) { return a.mid(5).toInt() < b.mid(5).toInt(); });
    for (const QString &h : dirs) {
        const QString base = root + h + QLatin1Char('/');
        const QString chip = SysInfo::readTrimmed(base + QStringLiteral("name"));
        QVariantList readings;
        const QDir dir(base);
        auto label = [&](const QString &input, const QString &fallback) {
            const QString l = SysInfo::readTrimmed(base + QString(input).replace(QStringLiteral("_input"), QStringLiteral("_label")));
            return l.isEmpty() ? fallback : l;
        };
        QStringList inputs = dir.entryList({QStringLiteral("temp*_input"), QStringLiteral("fan*_input"), QStringLiteral("in*_input"),
                                            QStringLiteral("power*_average"), QStringLiteral("power*_input")}, QDir::Files | QDir::System);
        std::sort(inputs.begin(), inputs.end(), [](const QString &a, const QString &b) {
            // temperatures, fans, voltages, power; each in its number's order
            static const QStringList order{"temp", "fan", "in", "power"};
            const QString ka = a.section(QRegularExpression(QStringLiteral("\\d")), 0, 0), kb = b.section(QRegularExpression(QStringLiteral("\\d")), 0, 0);
            if (ka != kb)
                return order.indexOf(ka) < order.indexOf(kb);
            return a.mid(ka.size()).section(QLatin1Char('_'), 0, 0).toInt() < b.mid(kb.size()).section(QLatin1Char('_'), 0, 0).toInt();
        });
        for (const QString &input : inputs) {
            const double raw = number(base + input);
            if (qIsNaN(raw))
                continue;
            const QString stem = input.section(QLatin1Char('_'), 0, 0);   // temp1, fan2, in0, power1
            if (input.startsWith(QLatin1String("temp"))) {
                const double c = raw / 1000.0;
                if (c <= 0 || c > 150)
                    continue;
                const double crit = number(base + stem + QStringLiteral("_crit")) / 1000.0;
                const double max = number(base + stem + QStringLiteral("_max")) / 1000.0;
                // Limits a chip reports as 0 or absurd are left out.
                const double hot = max > 30 && max < 130 ? max : crit > 30 && crit < 130 ? crit - 10 : 90;
                const double tooHot = crit > 30 && crit < 130 ? crit : hot + 10;
                readings << item({{"kind", "temp"}, {"label", label(input, QObject::tr("Temperature"))}, {"value", c}, {"unit", "°C"},
                                  {"limit", hot}, {"tone", c >= tooHot ? "error" : c >= hot ? "warn" : "ok"}});
            } else if (input.startsWith(QLatin1String("fan"))) {
                readings << item({{"kind", "fan"}, {"label", label(input, QObject::tr("Fan"))}, {"value", raw}, {"unit", "rpm"}, {"tone", "ok"}});
            } else if (input.startsWith(QLatin1String("in"))) {
                readings << item({{"kind", "volt"}, {"label", label(input, stem)}, {"value", raw / 1000.0}, {"unit", "V"}, {"tone", "ok"}});
            } else {
                readings << item({{"kind", "power"}, {"label", label(input, QObject::tr("Power"))}, {"value", raw / 1e6}, {"unit", "W"}, {"tone", "ok"}});
            }
        }
        if (!readings.isEmpty())
            chips << item({{"chip", chip}, {"title", chipTitle(chip)}, {"readings", readings}});
    }
    return chips;
}

// ───────────────────────────────────────────────────────────────────────── gaming mice

namespace {
const QString kRatbag = QStringLiteral("org.freedesktop.ratbag1");

QVariant ratbag(const QString &path, const QString &iface, const QString &name)
{
    return property(QDBusConnection::systemBus(), kRatbag, path, kRatbag + u'.' + iface, name);
}

bool isArgument(const QVariant &v)
{
    return v.metaType() == QMetaType::fromType<QDBusArgument>();
}

QStringList paths(const QVariant &v)
{
    QStringList out;
    if (isArgument(v)) {
        const QDBusArgument arg = v.value<QDBusArgument>();
        arg.beginArray();
        while (!arg.atEnd()) {
            QDBusObjectPath p;
            arg >> p;
            out << p.path();
        }
        arg.endArray();
    } else {
        for (const QDBusObjectPath &p : v.value<QList<QDBusObjectPath>>())
            out << p.path();
    }
    return out;
}

QVariantList numbers(const QVariant &v)
{
    QVariantList out;
    if (isArgument(v)) {
        const QDBusArgument arg = v.value<QDBusArgument>();
        arg.beginArray();
        while (!arg.atEnd()) {
            uint n = 0;
            arg >> n;
            out << n;
        }
        arg.endArray();
    } else {
        for (const uint n : v.value<QList<uint>>())
            out << n;
    }
    return out;
}

// A resolution is one number, or (x, y) on mice that set them apart: the first is shown.
int dpi(const QVariant &v)
{
    if (isArgument(v)) {
        const QDBusArgument arg = v.value<QDBusArgument>();
        uint x = 0, y = 0;
        arg.beginStructure();
        arg >> x >> y;
        arg.endStructure();
        return int(x);
    }
    return v.toInt();
}

bool commit(const QString &device)
{
    return call(QDBusConnection::systemBus(), kRatbag, device, kRatbag + QStringLiteral(".Device"), QStringLiteral("Commit"))
               .type() == QDBusMessage::ReplyMessage;
}
} // namespace

QVariantList mice()
{
    QVariantList out;
    for (const QString &device : paths(ratbag(QStringLiteral("/org/freedesktop/ratbag1"), QStringLiteral("Manager"), QStringLiteral("Devices")))) {
        QString active;
        for (const QString &profile : paths(ratbag(device, QStringLiteral("Device"), QStringLiteral("Profiles"))))
            if (ratbag(profile, QStringLiteral("Profile"), QStringLiteral("IsActive")).toBool())
                active = profile;
        if (active.isEmpty())
            continue;
        QVariantList levels, dpis;
        for (const QString &res : paths(ratbag(active, QStringLiteral("Profile"), QStringLiteral("Resolutions")))) {
            if (ratbag(res, QStringLiteral("Resolution"), QStringLiteral("IsDisabled")).toBool())
                continue;
            if (dpis.isEmpty())
                dpis = numbers(ratbag(res, QStringLiteral("Resolution"), QStringLiteral("Resolutions")));
            levels << item({{"path", res}, {"dpi", dpi(ratbag(res, QStringLiteral("Resolution"), QStringLiteral("Resolution")))},
                            {"active", ratbag(res, QStringLiteral("Resolution"), QStringLiteral("IsActive")).toBool()}});
        }
        out << item({{"path", device}, {"name", ratbag(device, QStringLiteral("Device"), QStringLiteral("Name"))},
                     {"profile", active}, {"levels", levels}, {"dpis", dpis},
                     {"rate", ratbag(active, QStringLiteral("Profile"), QStringLiteral("ReportRate")).toInt()},
                     {"rates", numbers(ratbag(active, QStringLiteral("Profile"), QStringLiteral("ReportRates")))}});
    }
    return out;
}

bool setMouseLevel(const QString &device, const QString &level)
{
    return call(QDBusConnection::systemBus(), kRatbag, level, kRatbag + QStringLiteral(".Resolution"), QStringLiteral("SetActive"))
               .type() == QDBusMessage::ReplyMessage
        && commit(device);
}

bool setMouseDpi(const QString &device, const QString &level, int value)
{
    // Mice with separate x and y resolutions take both (a structure: set through busctl).
    if (isArgument(ratbag(level, QStringLiteral("Resolution"), QStringLiteral("Resolution")))) {
        QProcess p;
        p.start(QStringLiteral("busctl"), {QStringLiteral("--system"), QStringLiteral("set-property"), kRatbag, level,
                                           kRatbag + QStringLiteral(".Resolution"), QStringLiteral("Resolution"), QStringLiteral("(uu)"),
                                           QString::number(value), QString::number(value)});
        if (!p.waitForFinished(4000) || p.exitCode() != 0)
            return false;
    } else if (!setProperty(QDBusConnection::systemBus(), kRatbag, level, kRatbag + QStringLiteral(".Resolution"),
                            QStringLiteral("Resolution"), uint(value))) {
        return false;
    }
    return commit(device);
}

bool setMouseRate(const QString &device, const QString &profile, int rate)
{
    return setProperty(QDBusConnection::systemBus(), kRatbag, profile, kRatbag + QStringLiteral(".Profile"), QStringLiteral("ReportRate"), uint(rate))
        && commit(device);
}

// ───────────────────────────────────────────────────────────────────────── demo mode

QVariantMap demo(const QString &kind)
{
    const bool laptop = kind != QLatin1String("handheld");
    const qint64 evening = QDateTime(QDate::currentDate(), QTime(19, 42)).toSecsSinceEpoch();
    const QString at = QLocale().toString(QDateTime::fromSecsSinceEpoch(evening).time(), QLocale::ShortFormat);
    auto reading = [](const char *kind, const QString &label, double value, const char *unit, const char *tone, double limit = 0) {
        return item({{"kind", kind}, {"label", label}, {"value", value}, {"unit", unit}, {"tone", tone}, {"limit", limit}});
    };
    return item({
        {"nightLight", item({{"available", true}, {"enabled", true}, {"active", false}, {"state", QObject::tr("Comes on at %1").arg(at)}})},
        {"buttons", item({{"hasLid", laptop}, {"lidPlugged", QObject::tr("Sleep")}, {"lidBattery", QObject::tr("Sleep")},
                          {"button", laptop ? QObject::tr("Ask what to do") : QObject::tr("Sleep")}, {"notWithScreen", true}})},
        {"radios", item({{"wifi", true}, {"wifiBlocked", ""}, {"network", "Home Wi-Fi"}, {"bluetooth", true}, {"bluetoothBlocked", ""},
                         {"airplane", false},
                         {"devices", QVariantList{item({{"name", "WH-1000XM5"}, {"icon", "audio-headphones"}, {"battery", 70}}),
                                                  item({{"name", "MX Master 3S"}, {"icon", "input-mouse"}, {"battery", 45}})}}})},
        {"wired", laptop ? QVariantList{} : QVariantList{item({{"uuid", "3f1e-demo"}, {"name", "Wired connection 1"}, {"device", "enp5s0"},
                                                                {"mac", "D8:5E:D3:12:A4:7C"}, {"wake", true}})}},
        {"fanControl", item({{"installed", true}, {"running", false}})},
        {"privacy", item({{"mic", true}, {"micMuted", false},
                          {"recording", QVariantList{item({{"name", "Firefox"}, {"icon", "firefox"}, {"what", "microphone"}})}},
                          {"cameraApps", QVariantList{item({{"id", "us.zoom.Zoom"}, {"name", "Zoom"}, {"icon", "us.zoom.Zoom"}, {"allowed", true}}),
                                                      item({{"id", "com.obsproject.Studio"}, {"name", "OBS Studio"}, {"icon", "com.obsproject.Studio"}, {"allowed", false}})}}})},
        {"printers", QVariantList{item({{"name", "HP_ENVY_6000"}, {"title", "HP ENVY 6000"}, {"model", "HP ENVY 6000 series, driverless"},
                                        {"state", "idle"}, {"reason", ""}, {"jobs", 0}, {"isDefault", true},
                                        {"ink", QVariantList{item({{"name", QObject::tr("Black")}, {"level", 62}, {"color", "#000000"}}),
                                                             item({{"name", QObject::tr("Colour")}, {"level", 18}, {"color", "#00A0E0"}})}}})}},
        {"scanners", QVariantList{}},
        {"sensors", QVariantList{
            item({{"chip", "k10temp"}, {"title", QObject::tr("Processor")}, {"readings", QVariantList{reading("temp", "Tctl", 61.4, "°C", "ok", 95)}}}),
            item({{"chip", "amdgpu"}, {"title", QObject::tr("Graphics (AMD)")}, {"readings", QVariantList{
                reading("temp", "edge", 58.0, "°C", "ok", 100), reading("volt", "vddgfx", 0.94, "V", "ok"),
                reading("power", "PPT", 14.8, "W", "ok")}}}),
            item({{"chip", "nvme"}, {"title", QObject::tr("SSD")}, {"readings", QVariantList{reading("temp", "Composite", 44.9, "°C", "ok", 82.85),
                                                                                      reading("temp", "Sensor 1", 44.9, "°C", "ok", 65261)}}}),
            item({{"chip", "BAT0"}, {"title", QObject::tr("Battery")}, {"readings", QVariantList{reading("temp", "temp1", 33.0, "°C", "ok", 60),
                                                                                          reading("volt", "in0", 15.62, "V", "ok")}}}),
            item({{"chip", laptop ? "thinkpad" : "asus"}, {"title", QObject::tr("Laptop sensors")},
                  {"readings", laptop ? QVariantList{reading("fan", "fan1", 2400, "rpm", "ok")}
                                      : QVariantList{reading("fan", "cpu_fan", 3150, "rpm", "ok"), reading("fan", "gpu_fan", 3020, "rpm", "ok")}}}),
        }},
        {"mice", QVariantList{item({{"path", "/demo/mouse"}, {"name", "Logitech G502 X"}, {"profile", "/demo/mouse/p0"},
                                    {"levels", QVariantList{item({{"path", "/demo/r0"}, {"dpi", 800}, {"active", false}}),
                                                            item({{"path", "/demo/r1"}, {"dpi", 1600}, {"active", true}}),
                                                            item({{"path", "/demo/r2"}, {"dpi", 3200}, {"active", false}})}},
                                    {"dpis", QVariantList{400, 800, 1200, 1600, 2400, 3200, 6400}}, {"rate", 1000},
                                    {"rates", QVariantList{125, 250, 500, 1000}}})}},
    });
}

} // namespace DeviceReadings
