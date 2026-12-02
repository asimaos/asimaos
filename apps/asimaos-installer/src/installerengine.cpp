#include "installerengine.h"
#include "sysinfo.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QThread>

#include <algorithm>
#include <unistd.h>

namespace {

constexpr qint64 kMinDiskBytes = 48LL * 1024 * 1024 * 1024;   // two versions side by side plus an update

QVariantMap item(std::initializer_list<std::pair<QString, QVariant>> values)
{
    QVariantMap m;
    for (const auto &[k, v] : values)
        m.insert(k, v);
    return m;
}

QString readTrimmed(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

QString runCommand(const QString &program, const QStringList &args)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(5000))
        return {};
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}

QString memoryText(double bytes)
{
    return QStringLiteral("%1 GB").arg(qRound(bytes / (1024.0 * 1024 * 1024)));
}

} // namespace

InstallerEngine::InstallerEngine(bool demo, bool dryRun, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
    , m_dryRun(dryRun)
{
    m_demoTimer.setInterval(110);
    connect(&m_demoTimer, &QTimer::timeout, this, &InstallerEngine::demoTick);
    if (m_demo)
        loadDemoSystem();
    else
        loadSystem();
    resetInstall();
}

// ───────────────────────────────────────────────────────────────────────── this computer

void InstallerEngine::loadDemoSystem()
{
    m_system = item({{"version", "2026.11.15.1"}, {"uefi", true}, {"secureBoot", true}, {"tpm", true},
                     {"memory", 34359738368.0}, {"hasBattery", true}, {"onBattery", false},
                     {"gpu", "NVIDIA GeForce RTX 4060"}, {"threads", 16}, {"deviceType", "laptop"}});
    m_disks = {
        item({{"path", "/dev/nvme0n1"}, {"model", "Samsung SSD 990 PRO 1TB"}, {"size", 1000204886016.0},
              {"transport", "nvme"}, {"transportLabel", tr("NVMe SSD")}, {"serial", "S6Z2NJ0W817K2Q"},
              {"contents", tr("Windows · 4 partitions")}, {"usable", true}}),
        item({{"path", "/dev/sda"}, {"model", "WD Blue SA510 2TB"}, {"size", 2000398934016.0},
              {"transport", "sata"}, {"transportLabel", tr("SATA SSD")}, {"serial", "23045L801234"},
              {"contents", tr("Empty")}, {"usable", true}}),
        item({{"path", "/dev/sdb"}, {"model", "SanDisk Ultra Fit"}, {"size", 32015679488.0},
              {"transport", "usb"}, {"transportLabel", tr("USB")}, {"serial", "4C530001190805"},
              {"contents", tr("Asima OS installer")}, {"usable", false}, {"label", tr("Live USB")},
              {"reason", tr("Asima OS is running from this USB stick.")}}),
    };
    m_defaults = item({{"disk", "/dev/nvme0n1"}});
}

void InstallerEngine::loadSystem()
{
    QString version = readTrimmed(QStringLiteral("/run/initramfs/live/asimaos/VERSION"));
    if (version.isEmpty() && qEnvironmentVariableIsSet("ASIMAOS_INSTALL_SOURCE"))
        version = readTrimmed(qEnvironmentVariable("ASIMAOS_INSTALL_SOURCE") + QStringLiteral("/VERSION"));
    if (version.isEmpty())
        version = tr("unknown version");

    QFile sb(QStringLiteral("/sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c"));
    const bool secureBoot = sb.open(QIODevice::ReadOnly) && sb.readAll().right(1) == QByteArray(1, '\x01');
    const bool tpm = readTrimmed(QStringLiteral("/sys/class/tpm/tpm0/tpm_version_major")) == QLatin1String("2");

    double memory = 0;
    for (const QString &line : readTrimmed(QStringLiteral("/proc/meminfo")).split(QLatin1Char('\n')))
        if (line.startsWith(QLatin1String("MemTotal:")))
            memory = line.section(QLatin1Char(' '), -2, -2).toDouble() * 1024.0;

    bool hasBattery = false, onBattery = false;
    const QDir power(QStringLiteral("/sys/class/power_supply"));
    for (const QString &supply : power.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (readTrimmed(power.filePath(supply + QStringLiteral("/type"))) != QLatin1String("Battery"))
            continue;
        hasBattery = true;
        onBattery |= readTrimmed(power.filePath(supply + QStringLiteral("/status"))) == QLatin1String("Discharging");
    }

    QStringList gpus;
    const QDir drm(QStringLiteral("/sys/class/drm"));
    for (const QString &card : drm.entryList({QStringLiteral("card?"), QStringLiteral("card??")}, QDir::Dirs | QDir::System)) {
        const QString vendor = readTrimmed(drm.filePath(card + QStringLiteral("/device/vendor")));
        const QString device = readTrimmed(drm.filePath(card + QStringLiteral("/device/device")));
        if (vendor.isEmpty())
            continue;
        const QString name = SysInfo::gpuName(vendor, device);
        if (!name.isEmpty() && !gpus.contains(name))
            gpus.append(name);
    }
    const int threads = QThread::idealThreadCount();

    m_system = item({{"version", version}, {"uefi", QFileInfo::exists(QStringLiteral("/sys/firmware/efi"))},
                     {"secureBoot", secureBoot}, {"tpm", tpm}, {"memory", memory}, {"hasBattery", hasBattery},
                     {"onBattery", onBattery}, {"gpu", gpus.value(0)}, {"threads", threads},
                     {"deviceType", SysInfo::deviceType().value("type")}});

    refreshDisks();
}

void InstallerEngine::refreshDisks()
{
    if (m_demo) {
        emit toast(tr("Disks refreshed."), QStringLiteral("ok"));
        return;
    }
    const QString liveSource = runCommand(QStringLiteral("findmnt"), {QStringLiteral("-no"), QStringLiteral("SOURCE"),
                                                                       QStringLiteral("/run/initramfs/live")});
    const QJsonObject root = QJsonDocument::fromJson(runCommand(QStringLiteral("lsblk"),
        {QStringLiteral("-J"), QStringLiteral("-b"), QStringLiteral("-o"),
         QStringLiteral("NAME,PATH,TYPE,SIZE,MODEL,SERIAL,TRAN,RO,MOUNTPOINTS,FSTYPE,LABEL,PARTLABEL")}).toUtf8()).object();

    QVariantList disks;
    for (const QJsonValue &value : root.value(QStringLiteral("blockdevices")).toArray()) {
        const QJsonObject d = value.toObject();
        if (d.value(QStringLiteral("type")).toString() != QLatin1String("disk"))
            continue;
        const QString path = d.value(QStringLiteral("path")).toString();
        const QString name = d.value(QStringLiteral("name")).toString();
        const QString tran = d.value(QStringLiteral("tran")).toString();
        const double size = d.value(QStringLiteral("size")).toDouble();

        bool mounted = false, live = path == liveSource;
        QStringList kinds;
        const auto inspect = [&](const QJsonObject &o) {
            for (const QJsonValue &mp : o.value(QStringLiteral("mountpoints")).toArray())
                mounted |= !mp.isNull();
            const QString fs = o.value(QStringLiteral("fstype")).toString();
            const QString label = o.value(QStringLiteral("label")).toString();
            const QString partlabel = o.value(QStringLiteral("partlabel")).toString();
            live |= o.value(QStringLiteral("path")).toString() == liveSource || label == QLatin1String("ASIMAOS_LIVE");
            QString kind;
            if (partlabel == QLatin1String("crypt_pool")) kind = tr("Asima OS");
            else if (fs == QLatin1String("ntfs") || partlabel.contains(QLatin1String("Microsoft"))) kind = tr("Windows");
            else if (fs == QLatin1String("crypto_LUKS")) kind = tr("Encrypted data");
            else if (fs == QLatin1String("iso9660")) kind = tr("Installer or disc image");
            else if (QStringList{"ext4", "btrfs", "xfs", "f2fs"}.contains(fs)) kind = tr("Linux");
            if (!kind.isEmpty() && !kinds.contains(kind))
                kinds.append(kind);
        };
        inspect(d);
        const QJsonArray children = d.value(QStringLiteral("children")).toArray();
        for (const QJsonValue &c : children)
            inspect(c.toObject());

        QString contents = kinds.join(QStringLiteral(" · "));
        if (!children.isEmpty())
            contents += (contents.isEmpty() ? QString() : QStringLiteral(" · ")) + tr("%n partition(s)", nullptr, int(children.size()));
        if (contents.isEmpty())
            contents = tr("Empty");

        QString transportLabel = tran == QLatin1String("nvme") ? tr("NVMe SSD")
                               : tran == QLatin1String("sata") ? tr("SATA")
                               : tran == QLatin1String("usb") ? tr("USB")
                               : tran == QLatin1String("mmc") ? tr("SD / eMMC")
                               : name.startsWith(QLatin1String("vd")) ? tr("Virtual disk") : QString();
        QString model = d.value(QStringLiteral("model")).toString().trimmed();
        if (model.isEmpty())
            model = name.startsWith(QLatin1String("vd")) ? tr("Virtual disk") : tr("Disk %1").arg(name);

        QString label, reason;
        if (live) { label = tr("Live USB"); reason = tr("Asima OS is running from this USB stick."); }
        else if (d.value(QStringLiteral("ro")).toBool()) { label = tr("Read-only"); reason = tr("This disk can't be written to."); }
        else if (mounted) { label = tr("In use"); reason = tr("Something on this disk is open. Close it, then refresh."); }
        else if (size < kMinDiskBytes) { label = tr("Too small"); reason = tr("Asima OS needs at least 48 GB."); }

        disks.append(item({{"path", path}, {"model", model}, {"size", size}, {"transport", tran},
                           {"transportLabel", transportLabel}, {"serial", d.value(QStringLiteral("serial")).toString().trimmed()},
                           {"contents", contents}, {"usable", label.isEmpty()}, {"label", label}, {"reason", reason}}));
    }
    m_disks = disks;
    if (!m_defaults.contains("disk"))
        for (const QVariant &disk : m_disks)
            if (disk.toMap().value("usable").toBool()) { m_defaults.insert("disk", disk.toMap().value("path")); break; }
    emit disksChanged();
}

QVariantList InstallerEngine::requirements() const
{
    const bool uefi = m_system.value("uefi").toBool();
    const bool sb = m_system.value("secureBoot").toBool();
    const bool tpm = m_system.value("tpm").toBool();
    const double memory = m_system.value("memory").toDouble();
    int usable = 0;
    for (const QVariant &d : m_disks)
        usable += d.toMap().value("usable").toBool() ? 1 : 0;

    QVariantList list;
    list << item({{"icon", "computer"}, {"title", tr("Starts in UEFI mode")}, {"value", uefi ? tr("UEFI") : tr("Legacy BIOS")},
                  {"tone", uefi ? "ok" : "error"},
                  {"detail", uefi ? tr("Required by Asima OS") : tr("Turn off legacy (CSM) mode in the firmware settings, then start again.")}});
    list << item({{"icon", "view-certificate"}, {"title", tr("Secure Boot")}, {"value", sb ? tr("On") : tr("Off")},
                  {"tone", sb ? "ok" : "info"},
                  {"detail", sb ? tr("Only signed boot files can start this computer") : tr("Works without it; you can turn it on later")}});
    list << item({{"icon", "object-locked"}, {"title", tr("Security chip (TPM 2.0)")}, {"value", tpm ? tr("Found") : tr("Not found")},
                  {"tone", tpm ? "ok" : "info"},
                  {"detail", tpm ? tr("Can unlock your disk automatically") : tr("You'll type your disk passphrase at every start")}});
    list << item({{"icon", "speedometer"}, {"title", tr("Memory")}, {"value", memoryText(memory)},
                  {"tone", memory >= 3.8 * 1024 * 1024 * 1024 ? "ok" : "warn"}, {"detail", tr("4 GB or more recommended")}});
    list << item({{"icon", "drive-harddisk"}, {"title", tr("A disk for Asima OS")},
                  {"value", usable > 0 ? tr("%n suitable", nullptr, usable) : tr("None")}, {"tone", usable > 0 ? "ok" : "error"},
                  {"detail", usable > 0 ? tr("48 GB or more, not in use") : tr("Connect a disk with at least 48 GB")}});
    if (m_system.value("hasBattery").toBool()) {
        const bool battery = m_system.value("onBattery").toBool();
        list << item({{"icon", "battery-100"}, {"title", tr("Power")}, {"value", battery ? tr("On battery") : tr("Plugged in")},
                      {"tone", battery ? "warn" : "ok"},
                      {"detail", battery ? tr("Plug in the charger before you start") : tr("Keep it plugged in until the end")}});
    }
    return list;
}

// ───────────────────────────────────────────────────────────────────────── installing

void InstallerEngine::resetInstall(bool encrypt)
{
    m_encrypt = encrypt;
    QVariantList steps;
    const std::pair<const char *, QString> ids[] = {
        {"check", tr("Check the disk")},
        {"prepare", tr("Prepare Asima OS and your account")},
        {"write", encrypt ? tr("Partition, encrypt and copy Asima OS") : tr("Partition and copy Asima OS")},
        {"recovery", tr("Create your recovery key")},
        {"finish", tr("Finish")},
    };
    for (const auto &[id, title] : ids) {
        if (!encrypt && qstrcmp(id, "recovery") == 0)
            continue;   // no recovery key without encryption
        steps.append(item({{"id", id}, {"title", title}, {"detail", QString()}, {"state", "pending"}}));
    }
    m_install = item({{"state", "idle"}, {"progress", 0.0}, {"detail", QString()}, {"steps", steps},
                      {"recoveryKey", QString()}, {"error", QString()}, {"dryRun", m_dryRun}});
    m_log.clear();
}

void InstallerEngine::setStep(const QString &id, const QString &state)
{
    QVariantList steps = m_install.value("steps").toList();
    for (QVariant &s : steps) {
        QVariantMap m = s.toMap();
        if (m.value("id").toString() == id) {
            m.insert("state", state);
            if (state == QLatin1String("done") && id != QLatin1String("write"))
                m.insert("detail", QString());
            s = m;
        }
    }
    m_install.insert("steps", steps);
}

void InstallerEngine::fail(const QString &message)
{
    QVariantList steps = m_install.value("steps").toList();
    for (QVariant &s : steps) {
        QVariantMap m = s.toMap();
        if (m.value("state").toString() == QLatin1String("active"))
            m.insert("state", "failed");
        s = m;
    }
    m_install.insert("steps", steps);
    m_install.insert("state", "error");
    m_install.insert("error", message);
    emit installChanged();
}

void InstallerEngine::handleEvent(const QByteArray &line)
{
    const QJsonObject e = QJsonDocument::fromJson(line).object();
    const QString event = e.value(QStringLiteral("event")).toString();
    if (event == QLatin1String("step")) {
        setStep(e.value(QStringLiteral("id")).toString(), e.value(QStringLiteral("state")).toString());
    } else if (event == QLatin1String("progress")) {
        m_install.insert("progress", e.value(QStringLiteral("value")).toDouble());
        const QString detail = e.value(QStringLiteral("detail")).toString();
        if (!detail.isEmpty()) {
            m_install.insert("detail", detail);
            QVariantList steps = m_install.value("steps").toList();
            for (QVariant &s : steps) {
                QVariantMap m = s.toMap();
                if (m.value("state").toString() == QLatin1String("active"))
                    m.insert("detail", detail);
                s = m;
            }
            m_install.insert("steps", steps);
        }
    } else if (event == QLatin1String("recovery-key")) {
        m_install.insert("recoveryKey", e.value(QStringLiteral("key")).toString());
    } else if (event == QLatin1String("log")) {
        m_log << e.value(QStringLiteral("message")).toString();
        return;
    } else if (event == QLatin1String("error")) {
        fail(e.value(QStringLiteral("message")).toString());
        return;
    } else if (event == QLatin1String("done")) {
        m_install.insert("state", "done");
        m_install.insert("progress", 1.0);
    } else {
        return;
    }
    emit installChanged();
}

QString InstallerEngine::findEngine() const
{
    const QStringList candidates{
        qEnvironmentVariable("ASIMAOS_INSTALL_ENGINE"),
        QStringLiteral("/run/initramfs/live/asimaos/asimaos-install"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/asimaos-install"),
    };
    for (const QString &c : candidates)
        if (!c.isEmpty() && QFileInfo(c).isExecutable())
            return c;
    return {};
}

QVariantList InstallerEngine::passphraseKeyboards() const
{
    // XKB's layouts (base.lst, "! layout"): each is a national keyboard as it is printed and sold.
    // Its variants (typing aids such as phonetic layouts, Dvorak and the like) are left out, and so
    // are entries that aren't a keyboard (custom, Braille, Esperanto).
    static const QStringList notKeyboards{QStringLiteral("custom"), QStringLiteral("brai"), QStringLiteral("epo")};
    QVariantList out{item({{"id", "us"}, {"title", tr("English (US)")}})};
    QVariantList rest;
    bool inLayouts = false;
    for (const QString &line : readTrimmed(QStringLiteral("/usr/share/X11/xkb/rules/base.lst")).split(QLatin1Char('\n'))) {
        if (line.startsWith(QLatin1Char('!'))) {
            inLayouts = line.trimmed() == QLatin1String("! layout");
            continue;
        }
        const QString id = line.simplified().section(QLatin1Char(' '), 0, 0);
        const QString title = line.simplified().section(QLatin1Char(' '), 1);
        if (inLayouts && !id.isEmpty() && !title.isEmpty() && id != QLatin1String("us") && !id.contains(QLatin1Char('/')) && !notKeyboards.contains(id))
            rest.append(item({{"id", id}, {"title", title}}));
    }
    std::sort(rest.begin(), rest.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("title").toString().localeAwareCompare(b.toMap().value("title").toString()) < 0;
    });
    return out + rest;
}

void InstallerEngine::setTypingLayout(const QString &layout)
{
    static const QRegularExpression valid(QStringLiteral("^[a-z]{2,8}$"));
    if (m_demo || !valid.match(layout).hasMatch())
        return;
    // The live session's keyboard (Plasma's own setting), then KWin reads it again.
    for (const auto &[key, value] : {std::pair{QStringLiteral("LayoutList"), layout}, std::pair{QStringLiteral("VariantList"), QString()},
                                     std::pair{QStringLiteral("Use"), QStringLiteral("true")}})
        QProcess::execute(QStringLiteral("kwriteconfig6"), {QStringLiteral("--file"), QStringLiteral("kxkbrc"), QStringLiteral("--group"),
                                                            QStringLiteral("Layout"), QStringLiteral("--key"), key, value});
    QDBusConnection::sessionBus().send(QDBusMessage::createSignal(QStringLiteral("/Layouts"), QStringLiteral("org.kde.keyboard"),
                                                                  QStringLiteral("reloadConfig")));
}

void InstallerEngine::startInstall(const QVariantMap &options)
{
    const bool encrypt = options.value("encrypt", true).toBool();
    resetInstall(encrypt);
    m_install.insert("state", "running");
    emit installChanged();

    if (m_demo) {
        m_demoProgress = 0.0;
        m_demoTimer.start();
        return;
    }

    const QString engine = findEngine();
    if (engine.isEmpty()) {
        fail(tr("The installer engine (asimaos-install) was not found. Start the installer from the Asima OS USB stick."));
        return;
    }
    // No account, language or the rest: the set-up asks for them at the first start (D59).
    QStringList args{options.value("disk").toString(), QStringLiteral("--yes"), QStringLiteral("--json"),
                     QStringLiteral("--encrypt"), encrypt ? QStringLiteral("yes") : QStringLiteral("no"),
                     QStringLiteral("--keymap"), options.value("keyboard", QStringLiteral("us")).toString()};
    if (encrypt)
        args << QStringLiteral("--passphrase-stdin");
    if (const QString source = qEnvironmentVariable("ASIMAOS_INSTALL_SOURCE"); !source.isEmpty())
        args << QStringLiteral("--source") << source;
    if (m_dryRun)
        args << QStringLiteral("--dry-run");

    QString program = engine;
    if (::geteuid() != 0 && !m_dryRun) {
        args.prepend(engine);
        program = QStringLiteral("pkexec");
    }

    m_buffer.clear();
    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        m_buffer += m_process->readAllStandardOutput();
        for (int nl = m_buffer.indexOf('\n'); nl >= 0; nl = m_buffer.indexOf('\n')) {
            const QByteArray line = m_buffer.left(nl).trimmed();
            m_buffer.remove(0, nl + 1);
            if (!line.isEmpty())
                handleEvent(line);
        }
    });
    connect(m_process, &QProcess::readyReadStandardError, this, [this] {
        m_log << QString::fromUtf8(m_process->readAllStandardError()).trimmed();
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            fail(tr("The installer engine could not be started: %1").arg(m_process->errorString()));
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (m_install.value("state") == QLatin1String("running"))
            fail(status == QProcess::NormalExit && code == 126
                     ? tr("Permission to install was not given.")
                     : tr("The installer stopped unexpectedly (code %1).").arg(code));
        m_process->deleteLater();
    });
    m_process->start(program, args);
    // The disk passphrase goes through a pipe, never on the command line or in the environment.
    if (encrypt)
        m_process->write(options.value("passphrase").toString().toUtf8() + '\n');
    m_process->closeWriteChannel();
}

void InstallerEngine::demoTick()
{
    m_demoProgress = qMin(1.0, m_demoProgress + 0.0085);
    const double p = m_demoProgress;
    const auto st = [p](double from, double to) {
        return p >= to ? QStringLiteral("done") : p >= from ? QStringLiteral("active") : QStringLiteral("pending");
    };
    setStep(QStringLiteral("check"), st(0.0, 0.03));
    setStep(QStringLiteral("prepare"), st(0.03, 0.08));
    setStep(QStringLiteral("write"), st(0.08, 0.90));
    if (m_encrypt)
        setStep(QStringLiteral("recovery"), st(0.90, 0.97));
    setStep(QStringLiteral("finish"), st(m_encrypt ? 0.97 : 0.90, 1.0));
    const double written = qBound(0.0, (p - 0.08) / 0.82, 1.0) * 5.0;
    if (p >= 0.08 && p < 0.90) {
        const QString detail = tr("Copying Asima OS · %1 of 5.0 GB").arg(written, 0, 'f', 1);
        m_install.insert("detail", detail);
        QVariantList steps = m_install.value("steps").toList();
        for (QVariant &s : steps) {
            QVariantMap m = s.toMap();
            if (m.value("id").toString() == QLatin1String("write"))
                m.insert("detail", detail);
            s = m;
        }
        m_install.insert("steps", steps);
    }
    if (p >= 0.95 && m_encrypt)
        m_install.insert("recoveryKey", "fkcrtjbg-ndhvhjrl-bucdbhit-tirlukce-hkjgrdlg-kbtnbilh-djvbrkfu-ihfcehcn");
    m_install.insert("progress", p);
    if (p >= 1.0) {
        m_demoTimer.stop();
        m_install.insert("state", "done");
    }
    emit installChanged();
}

void InstallerEngine::setDemoState(const QString &fullState)
{
    const bool plain = fullState.contains(QLatin1String("plain"));
    const QString state = fullState.section(QLatin1Char('-'), 0, 0);
    if (state == QLatin1String("installing") || state == QLatin1String("done")) {
        startInstall({{QStringLiteral("encrypt"), !plain}});
        m_demoTimer.stop();
        m_demoProgress = state == QLatin1String("done") ? 0.999 : 0.57;
        demoTick();
    } else if (state == QLatin1String("error")) {
        resetInstall();
        m_install.insert("state", "running");
        setStep(QStringLiteral("check"), QStringLiteral("done"));
        setStep(QStringLiteral("prepare"), QStringLiteral("done"));
        setStep(QStringLiteral("write"), QStringLiteral("active"));
        m_install.insert("progress", 0.41);
        fail(tr("Writing the disk failed: the disk reported a read/write error. Your other disks were not touched."));
    } else if (state == QLatin1String("repair")) {
        demoRepairState(fullState.section(QLatin1Char('-'), 1));
    }
}

// ───────────────────────────────────────────────────────────────────────── finishing

void InstallerEngine::copyText(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
    emit toast(tr("Copied. Paste it somewhere safe, away from this computer."), QStringLiteral("ok"));
}

bool InstallerEngine::saveText(const QUrl &file, const QString &text)
{
    QFile f(file.toLocalFile());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit toast(tr("Could not save: %1").arg(f.errorString()), QStringLiteral("error"));
        return false;
    }
    f.write(text.toUtf8());
    emit toast(tr("Saved to %1").arg(f.fileName()), QStringLiteral("ok"));
    return true;
}

void InstallerEngine::restart()
{
    if (m_demo || m_dryRun) {
        emit toast(tr("Demo: the computer would restart now."), QStringLiteral("info"));
        return;
    }
    QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("reboot")});
}

void InstallerEngine::quit()
{
    QCoreApplication::quit();
}

