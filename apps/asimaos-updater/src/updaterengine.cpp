#include "updaterengine.h"
#include "serviceclient.h"
#include "sysinfo.h"
#include "util.h"

#include <QDBusMessage>
#include <QDBusInterface>
#include <QDBusConnection>
#include <QDBusUnixFileDescriptor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QProcess>
#include <QSysInfo>

#include <algorithm>

using Util::item;

UpdaterEngine::UpdaterEngine(bool demo, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
{
    m_installTimer.setInterval(90);
    connect(&m_installTimer, &QTimer::timeout, this, &UpdaterEngine::installTick);
    if (m_demo) {
        loadDemo();
        return;
    }
    loadSystem();
    auto *service = new ServiceClient(QStringLiteral("Updater1"), this);
    if (!service->available()) {
        delete service;
        return;
    }
    m_service = service;
    connect(m_service, &ServiceClient::failed, this, [this](const QString &message) { emit toast(message, QStringLiteral("warn")); });
    m_service->connectSignal(QStringLiteral("JobProgress"), this, SLOT(onJobProgress(QString,double,QString,QString)));
    m_service->connectSignal(QStringLiteral("JobFinished"), this, SLOT(onJobFinished(QString,bool,QString)));
    refreshFromService();
}

// ───────────────────────────────────────────────────────────────────────── asimaos-updaterd

void UpdaterEngine::refresh()
{
    if (m_service)
        refreshFromService();
}

void UpdaterEngine::refreshFromService()
{
    m_service->call(QStringLiteral("Status"), {}, [this](const QDBusMessage &r) { applyServiceStatus(ServiceClient::json(r)); });
}

void UpdaterEngine::applyServiceStatus(const QJsonObject &s)
{
    // The start menu (docs/architecture.md §8), for the sidebar: the version that starts next
    // after an update, or the backup to go back to. Asima OS Manager shows and changes the
    // versions (Stable 1.12).
    const QString running = Util::displayVersion(s.value("version").toString());
    QString previous, pending;
    for (const QJsonValue &v : s.value("versions").toArray()) {
        const QJsonObject o = v.toObject();
        const QString menu = o.value("role").toString();
        const bool didntFinish = !o.value("blessed").toBool() && o.value("triesLeft").toInt(-1) == 0;
        if (o.value("running").toBool() || menu == QLatin1String("failed") || didntFinish)
            continue;
        if (menu == QLatin1String("current"))
            pending = Util::displayVersion(o.value("version").toString());
        else if (menu == QLatin1String("backup"))
            previous = Util::displayVersion(o.value("version").toString());
    }
    m_system.insert("version", running);
    m_system.insert("previousVersion", previous);
    m_system.insert("pendingVersion", pending);
    m_system.insert("managed", true);
    emit systemChanged();
}

void UpdaterEngine::onJobProgress(const QString &job, double progress, const QString &step, const QString &detail)
{
    if (job != m_job)
        return;
    const auto st = [progress](double from, double to) {
        return progress >= to ? QStringLiteral("done") : progress >= from ? QStringLiteral("active") : QStringLiteral("pending");
    };
    const bool switchFlavour = m_update.value("flavourChange").toBool();
    m_update.insert("state", "installing");
    m_update.insert("progress", progress);
    m_update.insert("steps", QVariantList{
        QVariantMap{{"title", tr("Check update file")}, {"detail", tr("Every part matches its checksum")}, {"state", "done"}},
        QVariantMap{{"title", tr("Write Asima OS")}, {"detail", step == QLatin1String("write") ? detail : QString()}, {"state", st(0.05, 0.9)}},
        QVariantMap{{"title", switchFlavour ? tr("Remove the old version") : tr("Keep two versions")},
                    {"detail", switchFlavour ? tr("Settings are reset; your files stay") : tr("Your current version stays as the fallback")},
                    {"state", st(0.9, 1.0)}},
    });
    emit pendingUpdateChanged();
}

void UpdaterEngine::onJobFinished(const QString &job, bool ok, const QString &message)
{
    if (job != m_job)
        return;
    if (ok)
        onJobProgress(job, 1.0, QStringLiteral("finish"), QString());
    m_job.clear();
    if (ok) {
        m_update.insert("state", "done");
        emit toast(message, QStringLiteral("ok"));
    } else {
        m_update.insert("state", "error");
        m_update.insert("errorTitle", tr("The update was not installed"));
        m_update.insert("errorText", message + QLatin1Char(' ') + tr("Nothing was changed."));
    }
    emit pendingUpdateChanged();
    refreshFromService();
}

// ───────────────────────────────────────────────────────────────────────── demo data

void UpdaterEngine::loadDemo()
{
    m_system = item({
        {"name", "Asima OS"}, {"version", "2026.11.15.1"}, {"previousVersion", "2026.11.01.2"},
        {"kernel", "Linux 7.3.4-arch1-1"}, {"hostname", "asimaos"}, {"managed", true},
    });
    m_update = item({{"state", "idle"}});
}

void UpdaterEngine::setDemoState(const QString &state)
{
    if (state == QLatin1String("update-ready") || state == QLatin1String("update-error")) {
        setUpdateState(QStringLiteral("ready"));
        if (state == QLatin1String("update-error")) {
            m_update.insert("state", "error");
            m_update.insert("errorTitle", tr("This update can't be installed"));
            m_update.insert("errorText", tr("The file is damaged or its keys are broken, so nothing was changed. "
                                             "Download the update again."));
            emit pendingUpdateChanged();
        }
    } else if (state == QLatin1String("update-installing")) {
        setUpdateState(QStringLiteral("ready"));
        m_progress = 0.62;
        setUpdateState(QStringLiteral("installing"));
    } else if (state == QLatin1String("update-done")) {
        setUpdateState(QStringLiteral("ready"));
        m_progress = 1.0;
        setUpdateState(QStringLiteral("done"));
    }
}

// ───────────────────────────────────────────────────────────────────────── system data

void UpdaterEngine::loadSystem()
{
    const QVariantMap os = Util::osRelease();
    const QString coreVersion = os.value("IMAGE_VERSION", os.value("VERSION_ID", tr("unknown"))).toString();
    const QString version = os.value("DISPLAY_VERSION", Util::displayVersion(coreVersion)).toString();

    // Without the service: the newest other image in @slots (mounted read-only at
    // /run/initramfs/slots) is the one to go back to.
    QString previous;
    const QStringList images = QDir(QStringLiteral("/run/initramfs/slots"))
        .entryList({QStringLiteral("usr_*.erofs")}, QDir::Files, QDir::Name | QDir::Reversed);
    for (const QString &image : images) {
        const QString v = image.mid(4, image.size() - 4 - 6);
        if (v != coreVersion) {
            previous = Util::displayVersion(v);
            break;
        }
    }
    m_system = item({
        {"name", os.value("NAME", "Asima OS")}, {"version", version}, {"previousVersion", previous},
        {"kernel", QStringLiteral("Linux ") + QSysInfo::kernelVersion()}, {"hostname", QSysInfo::machineHostName()},
        {"managed", false},
    });
    m_update = item({{"state", "idle"}});
}

// ───────────────────────────────────────────────────────────────────────── actions

void UpdaterEngine::needsService(const QString &action)
{
    emit toast(tr("%1 needs the Asima Updater service, which isn't available on this computer.").arg(action), QStringLiteral("info"));
}

void UpdaterEngine::setUpdateState(const QString &state)
{
    if (state == QLatin1String("ready")) {
        bool blocked = false;
        m_update = item({
            {"state", "ready"},
            {"fileName", "asimaos-2026.11.29.1-x86_64.aosupd"},
            {"fileSize", 1.93e9},
            {"version", "2026.11.29.1"},
            {"unpackedSize", 5.1e9},
            {"checks", QVariantList{
                item({{"title", tr("Signed by Asima OS")}, {"detail", tr("Release key")}, {"tone", "ok"}, {"value", tr("Valid")}}),
                item({{"title", tr("Complete and undamaged")}, {"detail", tr("Every part matches its signed checksum")}, {"tone", "ok"}, {"value", tr("Intact")}}),
                item({{"title", tr("Newer than this system")}, {"detail", "2026.11.15.1 → 2026.11.29.1"}, {"tone", "ok"}, {"value", tr("Newer")}}),
                item({{"title", tr("Release still valid")}, {"detail", tr("Until %1").arg("2027-02-28")}, {"tone", "ok"}, {"value", tr("Valid")}}),
                item({{"title", tr("Enough free space")}, {"detail", tr("Needs %1 · %2 free").arg(Util::bytesText(10e9), Util::bytesText(687e9))}, {"tone", "ok"}, {"value", tr("OK")}}),
            } + beforeInstalling(&blocked)},
            {"blocked", blocked},
        });
        emit pendingUpdateChanged();
        return;
    }

    if (state == QLatin1String("installing") || state == QLatin1String("done")) {
        const double p = state == QLatin1String("done") ? 1.0 : m_progress;
        auto st = [p](double from, double to) {
            return p >= to ? QStringLiteral("done") : p >= from ? QStringLiteral("active") : QStringLiteral("pending");
        };
        const double written = qBound(0.0, (p - 0.14) / 0.68, 1.0) * 5.1;
        m_update.insert("state", state);
        m_update.insert("progress", p);
        m_update.insert("steps", QVariantList{
            item({{"title", tr("Check update file")}, {"detail", tr("Every part matches its checksum")}, {"state", st(0.0, 0.08)}}),
            item({{"title", tr("Check free space")}, {"detail", tr("687 GB free")}, {"state", st(0.08, 0.14)}}),
            item({{"title", tr("Write system image")},
                  {"detail", st(0.14, 0.82) == QLatin1String("pending") ? QString()
                                                                      : tr("%1 GB of 5.1 GB").arg(written, 0, 'f', 1)},
                  {"state", st(0.14, 0.82)}}),
            item({{"title", tr("Write integrity data")}, {"detail", QString()}, {"state", st(0.82, 0.95)}}),
            item({{"title", tr("Add boot entry")}, {"detail", tr("Your current version stays as the fallback")}, {"state", st(0.95, 1.0)}}),
        });
        emit pendingUpdateChanged();
    }
}

void UpdaterEngine::selectUpdateFile(const QUrl &file)
{
    if (m_demo) {
        setUpdateState(QStringLiteral("ready"));
        return;
    }
    if (!m_service)
        return needsService(tr("Checking an update file"));
    QFile f(file.toLocalFile());
    if (!f.open(QIODevice::ReadOnly)) {
        emit toast(tr("That file can't be opened."), QStringLiteral("warn"));
        return;
    }
    m_updatePath = f.fileName();
    const QString name = QFileInfo(f).fileName();
    const double size = double(f.size());
    // The service reads the file through this descriptor: it never needs access to your home.
    m_service->call(QStringLiteral("VerifyUpdate"), {QVariant::fromValue(QDBusUnixFileDescriptor(f.handle()))},
                    [this, name, size](const QDBusMessage &r) {
        const QJsonObject v = ServiceClient::json(r);
        QStringList problems, failed;
        for (const QJsonValue &p : v.value("problems").toArray())
            problems << Util::sentence(p.toString());
        for (const QJsonValue &f : v.value("failed").toArray())
            failed << f.toString();
        // The service's sentence for a failed check, by its code.
        auto why = [&](const QString &code) {
            const qsizetype i = failed.indexOf(code);
            return i >= 0 && i < problems.size() ? problems.at(i) : QString();
        };
        auto check = [](const QString &title, const QString &detail, const QString &tone, const QString &value) {
            return QVariantMap{{"title", title}, {"detail", detail}, {"tone", tone}, {"value", value}};
        };
        const bool signedFile = v.value("signed").toBool(v.value("signature").toBool());
        const QString trust = v.value("trust").toString(signedFile ? QStringLiteral("release") : QStringLiteral("unsigned"));
        const QString signer = v.value("signer").toString();
        const bool foreign = v.value("foreign").toBool(trust == QLatin1String("foreign"));
        const bool unsignedFile = v.value("unsigned").toBool(!signedFile);
        const bool downgrade = v.value("downgrade").toBool();
        const bool flavourChange = v.value("flavourChange").toBool();
        const QString product = v.value("product").toString();
        const QString refused = v.value("refused").toString();
        const QString ver = Util::displayVersion(v.value("version").toString()),
                      cur = Util::displayVersion(v.value("current").toString());
        // The running version's own file: not an update, but it can write a fresh copy of this
        // version (D21: after a power cut, or damaged system files). A fresh copy replaces one
        // file at a time, so it needs half the space of an update (the service checks it again).
        // A same-number file for the other flavour is a flavour switch, not a reinstall.
        const bool sameVersion = v.value("sameVersion").toBool()
                                 && std::all_of(failed.cbegin(), failed.cend(), [](const QString &c) {
                                        return c == QLatin1String("same") || c == QLatin1String("space");
                                    });
        const bool sameFile = sameVersion && !flavourChange;
        const double needBytes = v.value("needBytes").toDouble() / (sameFile ? 2 : 1);
        const bool space = sameFile ? v.value("freeBytes").toDouble() >= needBytes : !failed.contains(QLatin1String("space"));
        const bool reinstall = sameFile && space;
        QVariantList checks;
        if (trust == QLatin1String("release") || trust == QLatin1String("chain"))
            checks << check(tr("Signed by Asima OS"), tr("Release key"), QStringLiteral("ok"), tr("Valid"));
        else if (trust == QLatin1String("foreign"))
            checks << check(tr("Signed by someone else"), tr("Key %1").arg(signer), QStringLiteral("warn"), tr("Foreign key"));
        else if (trust == QLatin1String("unsigned"))
            checks << check(tr("No signature"), tr("No key is included; install it only if you trust this file"), QStringLiteral("warn"), tr("Unsigned"));
        if (refused == QLatin1String("damaged"))
            checks << check(tr("Complete and undamaged"), why(QStringLiteral("damaged")).isEmpty() ? problems.value(0) : why(QStringLiteral("damaged")),
                            QStringLiteral("error"), tr("Damaged"));
        else if (v.value("partsChecked").toBool())
            checks << check(tr("Complete and undamaged"), tr("Every part matches its checksum"), QStringLiteral("ok"), tr("Intact"));
        if (!ver.isEmpty()) {
            if (failed.contains(QLatin1String("arch")))
                checks << check(tr("Made for this computer"), why(QStringLiteral("arch")), QStringLiteral("error"), tr("Wrong type"));
            if (flavourChange)
                checks << check(tr("Changes the flavour"),
                                tr("Your settings are reset and the old version is removed; your files stay"),
                                QStringLiteral("warn"), tr("Switch"));
            else if (sameVersion)
                checks << check(tr("The version running now"), tr("Writes a fresh copy of %1").arg(ver),
                                QStringLiteral("ok"), tr("Same"));
            else if (downgrade)
                checks << check(tr("Older than this system"), QStringLiteral("%1 → %2").arg(cur, ver),
                                QStringLiteral("warn"), tr("Older"));
            else
                checks << check(tr("Newer than this system"), QStringLiteral("%1 → %2").arg(cur, ver),
                                QStringLiteral("ok"), tr("Newer"));
            checks << check(tr("Enough free space"),
                            tr("Needs %1 · %2 free").arg(Util::bytesText(needBytes), Util::bytesText(v.value("freeBytes").toDouble())),
                            space ? QStringLiteral("ok") : QStringLiteral("error"), space ? tr("OK") : tr("Too little"));
        }
        bool blocked = false;
        checks << beforeInstalling(&blocked);
        const bool ok = v.value("ok").toBool() || reinstall;
        m_update = QVariantMap{
            {"state", ok ? "ready" : "error"}, {"reinstall", reinstall},
            {"fileName", name}, {"fileSize", size}, {"version", ver},
            {"unpackedSize", v.value("unpackedSize").toDouble()},
            {"trust", trust}, {"signer", signer}, {"foreign", foreign}, {"unsigned", unsignedFile},
            {"downgrade", downgrade}, {"flavourChange", flavourChange},
            {"product", product}, {"installedProduct", v.value("installedProduct").toString()},
            {"checks", checks}, {"blocked", blocked},
        };
        if (!ok) {
            m_update.insert("errorTitle", refused == QLatin1String("damaged")      ? tr("This file is damaged or incomplete")
                                          : refused == QLatin1String("newer-format") ? tr("This update is too new for this version")
                                                                                     : tr("This update can't be installed"));
            m_update.insert("errorText", problems.join(QLatin1Char('\n')));
        }
        emit pendingUpdateChanged();
    });
}

void UpdaterEngine::clearUpdate()
{
    m_installTimer.stop();
    m_update = item({{"state", "idle"}});
    emit pendingUpdateChanged();
}

// This computer, just before an update (Stable 1.12, after Shani OS): power (a battery that runs
// out half-way only costs a restart, but better not), and nothing big running that the restart
// would close (a game, a virtual machine). Only a nearly empty battery stops the install.
QVariantList UpdaterEngine::beforeInstalling(bool *blocked) const
{
    const auto row = [](const QString &title, const QString &detail, const QString &tone, const QString &value) {
        return QVariant(item({{"title", title}, {"detail", detail}, {"tone", tone}, {"value", value}}));
    };
    QVariantList out;
    int battery = -1;
    bool mains = false, charging = false;
    if (m_demo) {
        battery = 64;
        mains = true;
    } else {
        for (const QFileInfo &d : QDir(QStringLiteral("/sys/class/power_supply")).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString type = SysInfo::readTrimmed(d.absoluteFilePath() + QStringLiteral("/type"));
            if (type == QLatin1String("Mains") || type == QLatin1String("USB"))
                mains = mains || SysInfo::readTrimmed(d.absoluteFilePath() + QStringLiteral("/online")) == QLatin1String("1");
            else if (type == QLatin1String("Battery") && SysInfo::readTrimmed(d.absoluteFilePath() + QStringLiteral("/scope")) != QLatin1String("Device")) {
                battery = SysInfo::readTrimmed(d.absoluteFilePath() + QStringLiteral("/capacity")).toInt();
                charging = charging || SysInfo::readTrimmed(d.absoluteFilePath() + QStringLiteral("/status")) == QLatin1String("Charging");
            }
        }
    }
    if (battery < 0 || mains || charging)
        out << row(tr("Power"), battery < 0 ? tr("On mains power") : tr("Charger plugged in · battery %1 %").arg(battery), QStringLiteral("ok"), tr("OK"));
    else if (battery < 20) {
        *blocked = true;
        out << row(tr("Power"), tr("Battery %1 %: plug the charger in first").arg(battery), QStringLiteral("error"), tr("Too low"));
    } else
        out << row(tr("Power"), tr("On battery, %1 %: the charger is better plugged in").arg(battery), battery < 40 ? QStringLiteral("warn") : QStringLiteral("ok"),
                   battery < 40 ? tr("Low") : tr("OK"));
    // A game (GameMode) or a virtual machine: the restart afterwards closes them.
    QStringList running;
    if (!m_demo) {
        QDBusInterface gamemode(QStringLiteral("com.feralinteractive.GameMode"), QStringLiteral("/com/feralinteractive/GameMode"),
                                QStringLiteral("com.feralinteractive.GameMode"), QDBusConnection::sessionBus());
        if (gamemode.isValid() && gamemode.property("ClientCount").toInt() > 0)
            running << tr("a game");
        if (!Util::run(QStringLiteral("virsh"), {QStringLiteral("-c"), QStringLiteral("qemu:///session"), QStringLiteral("list"), QStringLiteral("--name")}, 3000)
                 .trimmed().isEmpty())
            running << tr("a virtual machine");
    }
    out << (running.isEmpty() ? row(tr("Nothing big running"), tr("No game or virtual machine that the restart would close"), QStringLiteral("ok"), tr("OK"))
                              : row(tr("Still running"), tr("%1: finish first, the restart afterwards closes it").arg(running.join(tr(" and "))),
                                    QStringLiteral("warn"), tr("Running")));
    return out;
}

void UpdaterEngine::installUpdate()
{
    bool blocked = false;
    beforeInstalling(&blocked);
    if (blocked)
        return emit toast(tr("The battery is nearly empty: plug the charger in, then install."), QStringLiteral("warn"));
    if (!m_demo) {
        if (!m_service)
            return needsService(tr("Installing an update"));
        QFile f(m_updatePath);
        if (!f.open(QIODevice::ReadOnly)) {
            emit toast(tr("The update file is gone. Choose it again."), QStringLiteral("warn"));
            return;
        }
        const bool reinstall = m_update.value("reinstall").toBool();
        m_service->call(reinstall ? QStringLiteral("ReinstallVersion") : QStringLiteral("ApplyUpdate"),
                        {QVariant::fromValue(QDBusUnixFileDescriptor(f.handle()))},
                        [this](const QDBusMessage &r) {
            m_job = r.arguments().value(0).toString();
            onJobProgress(m_job, 0.02, QStringLiteral("write"), tr("Starting…"));
        });
        return;
    }
    m_progress = 0.0;
    setUpdateState(QStringLiteral("installing"));
    m_installTimer.start();
}

void UpdaterEngine::installTick()
{
    m_progress = qMin(1.0, m_progress + 0.011);
    if (m_progress >= 1.0) {
        m_installTimer.stop();
        setUpdateState(QStringLiteral("done"));
        emit toast(tr("Asima OS 2026.11.29.1 is ready. Restart to start using it."), QStringLiteral("ok"));
        return;
    }
    setUpdateState(QStringLiteral("installing"));
}

void UpdaterEngine::restartNow()
{
    if (m_demo)
        emit toast(tr("Demo mode: the computer would restart into the new version now."), QStringLiteral("info"));
    else if (!QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("reboot")}))
        emit toast(tr("The computer couldn't be restarted. Use the power menu."), QStringLiteral("warn"));
}

void UpdaterEngine::openVersions()
{
    // The versions moved to Asima OS Manager (Stable 1.12).
    if (m_demo || !QProcess::startDetached(QStringLiteral("asimaos-manager"), {QStringLiteral("--page"), QStringLiteral("versions")}))
        emit toast(tr("Opens the versions in Asima OS Manager."), QStringLiteral("info"));
}

