// Stable 1.12, Asima Maintenance: the disks over time, the last start, the self-maintenance and its
// window, what keeps the processor busy ("why is the fan loud"), Asima Rescue on a USB stick and
// restoring single files from a snapshot.

#include "devicestate.h"
#include "maintenanceengine.h"
#include "processuse.h"
#include "serviceclient.h"
#include "util.h"

#include <QDBusMessage>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QThread>
#include <QTimer>

#include <tuple>

using Util::item;

namespace {

const QString kState = QStringLiteral("/var/lib/asimaos/maintenance/");

QJsonObject readJson(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

// systemd's time spans: "1min 2.345s", "345ms", "7.1s" → seconds.
double seconds(const QString &span)
{
    static const QRegularExpression part(QStringLiteral("([\\d.]+)(h|min|ms|s|us)"));
    double total = 0;
    for (auto it = part.globalMatch(span); it.hasNext();) {
        const auto m = it.next();
        const double v = m.captured(1).toDouble();
        const QString u = m.captured(2);
        total += u == QLatin1String("h") ? v * 3600 : u == QLatin1String("min") ? v * 60 : u == QLatin1String("ms") ? v / 1000
               : u == QLatin1String("us") ? v / 1e6 : v;
    }
    return total;
}

QString shortDate(qint64 secs)
{
    return secs > 0 ? QLocale().toString(QDateTime::fromSecsSinceEpoch(secs), QLocale::ShortFormat) : QString();
}

// Copies a file or a folder (with everything in it); false when something couldn't be copied.
bool copyTree(const QString &from, const QString &to)
{
    const QFileInfo info(from);
    if (!info.isDir())
        return QFile::copy(from, to);
    bool ok = QDir().mkpath(to);
    QDirIterator it(from, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot | QDir::System, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString src = it.next();
        const QString dst = to + src.mid(from.size());
        if (it.fileInfo().isSymLink())
            ok &= QFile::link(it.fileInfo().symLinkTarget(), dst);
        else if (it.fileInfo().isDir())
            ok &= QDir().mkpath(dst);
        else
            ok &= QFile::copy(src, dst);
    }
    return ok;
}

} // namespace

// ───────────────────────────────────────────────────────────────────────── demo

void MaintenanceEngine::loadDemoExtras()
{
    const double now = double(QDateTime::currentSecsSinceEpoch());
    QVariantList wear;
    for (int week = 0; week <= 60; week += 4)
        wear << item({{"t", now - (60 - week) * 7.0 * 86400}, {"v", 2.0 + week / 30.0}});
    m_disks = {item({{"device", "/dev/nvme0n1"}, {"model", "Samsung SSD 990 PRO 1TB"}, {"kind", "ssd"}, {"used", 4}, {"written", 12.4e12},
                     {"errors", 0}, {"newErrors", 0}, {"since", tr("1 Oct 2025")}, {"passed", true}, {"wear", wear}, {"yearsLeft", 58}})};
    m_startTime = item({{"total", 21.4},
                        {"phases", QVariantList{item({{"id", "firmware"}, {"seconds", 6.2}}), item({{"id", "loader"}, {"seconds", 1.1}}),
                                                item({{"id", "kernel"}, {"seconds", 1.4}}), item({{"id", "initrd"}, {"seconds", 5.9}}),
                                                item({{"id", "userspace"}, {"seconds", 6.8}})}},
                        {"slowest", QVariantList{item({{"name", "NetworkManager-wait-online.service"}, {"seconds", 3.9}}),
                                                 item({{"name", "asimaos-quirks.service"}, {"seconds", 1.2}}),
                                                 item({{"name", "systemd-udev-settle.service"}, {"seconds", 0.9}}),
                                                 item({{"name", "plasmalogin.service"}, {"seconds", 0.6}})}}});
    m_timers = {
        item({{"id", "snapshot"}, {"title", tr("Snapshot of your files")}, {"every", tr("Every day")}, {"last", tr("Today, 03:12")}, {"next", tr("Tomorrow, 03:05")}}),
        item({{"id", "backup"}, {"title", tr("Backup")}, {"every", tr("Every day")}, {"last", tr("Yesterday, 21:04")}, {"next", tr("Today, 21:00")}}),
        item({{"id", "scrub"}, {"title", tr("Disk check (scrub)")}, {"every", tr("Every week")}, {"last", tr("Monday, 02:00 · no errors")}, {"next", tr("Next Monday")}}),
        item({{"id", "balance"}, {"title", tr("Free-space balance")}, {"every", tr("Every month")}, {"last", tr("1 Nov")}, {"next", tr("1 Dec")}}),
        item({{"id", "ssd-audit"}, {"title", tr("Disk health log")}, {"every", tr("Every week")}, {"last", tr("Monday, 02:40")}, {"next", tr("Next Monday")}}),
        item({{"id", "fstrim"}, {"title", tr("TRIM for SSDs")}, {"every", tr("Every week")}, {"last", tr("Monday, 00:10")}, {"next", tr("Next Monday")}}),
    };
    m_window = item({{"window", "night"}, {"pluggedIn", true}});
    m_rescueStick = item({{"available", true}, {"sticks", QVariantList{item({{"path", "/dev/sdb"}, {"name", "SanDisk Ultra"}, {"size", 32.0e9}, {"mounted", false}})}}});
}

// ───────────────────────────────────────────────────────────────────────── Health page readings

void MaintenanceEngine::readHealthExtras()
{
    if (m_demo)
        return emit healthExtrasChanged();

    // The disks: the weekly log's newest state and the history of each.
    const QJsonObject ssd = readJson(kState + QStringLiteral("ssd.json"));
    QHash<QString, QVariantList> wear;
    QFile log(kState + QStringLiteral("disk-history"));
    if (log.open(QIODevice::ReadOnly))
        for (const QByteArray &line : log.readAll().split('\n')) {
            const QList<QByteArray> f = line.split(' ');   // DATE DEVICE USED ERRORS
            const QDate day = QDate::fromString(QString::fromLatin1(f.value(0)), Qt::ISODate);
            if (f.size() >= 4 && day.isValid())
                wear[QString::fromUtf8(f.at(1))] << item({{"t", double(day.startOfDay().toSecsSinceEpoch())}, {"v", f.at(2).toDouble()}});
        }
    m_disks.clear();
    for (const QJsonValue &v : ssd.value("disks").toArray()) {
        const QJsonObject d = v.toObject();
        const QString dev = d.value("device").toString();
        const QVariantList points = wear.value(dev);
        // At this pace: the wear per year from the first to the newest line (two months at least).
        double yearsLeft = -1;
        if (points.size() >= 2) {
            const QVariantMap first = points.first().toMap(), last = points.last().toMap();
            const double years = (last.value("t").toDouble() - first.value("t").toDouble()) / (365.25 * 86400);
            const double rate = years > 0 ? (last.value("v").toDouble() - first.value("v").toDouble()) / years : 0;
            if (years >= 60.0 / 365 && rate > 0)
                yearsLeft = qMax(0.0, (100 - last.value("v").toDouble()) / rate);
        }
        const QDate since = QDate::fromString(d.value("since").toString(), Qt::ISODate);
        m_disks << item({{"device", dev}, {"model", d.value("model").toString()}, {"kind", d.value("kind").toString("ssd")},
                         {"used", d.value("percentageUsed").toInt()}, {"written", d.value("bytesWritten").toDouble()},
                         {"errors", d.value("errors").toInt()}, {"newErrors", qMax(0, d.value("errors").toInt() - d.value("errorsFirst").toInt())},
                         {"since", QLocale().toString(since, QLocale::ShortFormat)}, {"passed", d.value("passed").toVariant()},
                         {"wear", points}, {"yearsLeft", yearsLeft}});
    }
    readStartTime();
    readTimers();
    emit healthExtrasChanged();
}

// systemd-analyze: the phases of the last start, and the services that took longest.
void MaintenanceEngine::readStartTime()
{
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p] {
        // "Startup finished in 6.2s (firmware) + 1.1s (loader) + … = 21.4s"
        const QString out = QString::fromUtf8(p->readAllStandardOutput());
        p->deleteLater();
        static const QRegularExpression phase(QStringLiteral("([\\d.]+(?:h|min|ms|s|us)(?: [\\d.]+(?:h|min|ms|s|us))*) \\((\\w+)\\)"));
        QVariantList phases;
        double total = 0;
        for (auto it = phase.globalMatch(out.section(QLatin1Char('\n'), 0, 0)); it.hasNext();) {
            const auto m = it.next();
            phases << item({{"id", m.captured(2)}, {"seconds", seconds(m.captured(1))}});
            total += seconds(m.captured(1));
        }
        auto *blame = new QProcess(this);
        connect(blame, &QProcess::finished, this, [this, blame, phases, total] {
            QVariantList slowest;
            for (const QString &line : QString::fromUtf8(blame->readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const QString l = line.trimmed();
                const QString unit = l.section(QLatin1Char(' '), -1);
                slowest << item({{"name", unit}, {"seconds", seconds(l.section(QLatin1Char(' '), 0, -2))}});
                if (slowest.size() == 6)
                    break;
            }
            blame->deleteLater();
            m_startTime = item({{"total", total}, {"phases", phases}, {"slowest", slowest}});
            emit healthExtrasChanged();
        });
        blame->start(QStringLiteral("systemd-analyze"), {QStringLiteral("blame"), QStringLiteral("--no-pager")});
    });
    p->start(QStringLiteral("systemd-analyze"), {QStringLiteral("time"), QStringLiteral("--no-pager")});
}

// The self-maintenance timers: when each ran last and runs next.
void MaintenanceEngine::readTimers()
{
    static const QList<std::tuple<const char *, const char *, const char *>> known{
        {"snapshot", QT_TR_NOOP("Snapshot of your files"), QT_TR_NOOP("Every day")},
        {"backup", QT_TR_NOOP("Backup"), QT_TR_NOOP("Every day, once one is set up")},
        {"scrub", QT_TR_NOOP("Disk check (scrub)"), QT_TR_NOOP("Every week, on the charger")},
        {"balance", QT_TR_NOOP("Free-space balance"), QT_TR_NOOP("Every month, on the charger")},
        {"ssd-audit", QT_TR_NOOP("Disk health log"), QT_TR_NOOP("Every week")},
    };
    QStringList units;
    for (const auto &[id, title, every] : known)
        units << QStringLiteral("asimaos-%1.timer").arg(QLatin1String(id));
    units << QStringLiteral("fstrim.timer");
    const QJsonArray list = QJsonDocument::fromJson(Util::run(QStringLiteral("systemctl"),
        QStringList{QStringLiteral("list-timers"), QStringLiteral("--all"), QStringLiteral("--json=short"), QStringLiteral("--no-pager")} + units)
        .toUtf8()).array();
    auto find = [&list](const QString &unit) {
        for (const QJsonValue &v : list)
            if (v.toObject().value("unit").toString() == unit)
                return v.toObject();
        return QJsonObject();
    };
    auto when = [](const QJsonValue &usec) { return shortDate(qint64(usec.toDouble() / 1e6)); };
    m_timers.clear();
    for (const auto &[id, title, every] : known) {
        const QJsonObject t = find(QStringLiteral("asimaos-%1.timer").arg(QLatin1String(id)));
        QString last = when(t.value("last"));
        // The disk check's result, from its own record.
        if (QLatin1String(id) == QLatin1String("scrub") && !last.isEmpty()) {
            const QJsonObject s = readJson(kState + QStringLiteral("scrub.json"));
            if (!s.isEmpty())
                last += QStringLiteral(" · ") + (s.value("ok").toBool() ? tr("no errors") : tr("%n error(s) left", "", s.value("uncorrectable").toInt()));
        }
        m_timers << item({{"id", id}, {"title", tr(title)}, {"every", tr(every)}, {"last", last}, {"next", when(t.value("next"))}});
    }
    const QJsonObject trim = find(QStringLiteral("fstrim.timer"));
    m_timers << item({{"id", "fstrim"}, {"title", tr("TRIM for SSDs")}, {"every", tr("Every week")},
                      {"last", when(trim.value("last"))}, {"next", when(trim.value("next"))}});
}

void MaintenanceEngine::setMaintenanceWindow(const QString &window, bool pluggedIn)
{
    const auto done = [this, window, pluggedIn] {
        m_window = item({{"window", window}, {"pluggedIn", pluggedIn}});
        emit healthExtrasChanged();
        emit toast(window == QLatin1String("night") ? tr("Maintenance runs at night, between 01:00 and 04:00.")
                   : window == QLatin1String("evening") ? tr("Maintenance runs in the evening, between 19:00 and 22:00.")
                                                        : tr("Maintenance runs at any time, quietly in the background."),
                   QStringLiteral("ok"));
        if (!m_demo)
            QTimer::singleShot(500, this, [this] { readTimers(); emit healthExtrasChanged(); });
    };
    if (m_demo)
        return done();
    if (!m_service)
        return needsService(tr("Choosing when maintenance runs"));
    m_service->call(QStringLiteral("SetMaintenanceWindow"), {window, pluggedIn}, [done](const QDBusMessage &) { done(); });
}

// "Why is the fan loud": what keeps the processor busy, everyone's programs and the system's.
void MaintenanceEngine::measureLoad()
{
    if (m_load.value("measuring").toBool())
        return;
    if (m_demo) {
        m_load = item({{"measuring", false}, {"busy", 0.62},
                       {"users", QVariantList{item({{"name", "Steam"}, {"icon", "steam"}, {"kind", "app"}, {"share", 0.48}, {"core", 310}}),
                                              item({{"name", "baloo_file_extractor"}, {"icon", "application-x-executable"}, {"kind", "program"}, {"share", 0.21}, {"core", 135}}),
                                              item({{"name", "packagekit"}, {"icon", "preferences-system-services"}, {"kind", "service"}, {"share", 0.12}, {"core", 78}}),
                                              item({{"name", tr("The Linux kernel")}, {"icon", "preferences-system-linux"}, {"kind", "kernel"}, {"share", 0.06}, {"core", 40}})}},
                       {"fans", QVariantList{item({{"label", tr("Fan")}, {"rpm", 4100}})}}, {"temps", item({{"cpu", 84}, {"gpu", 71}})}});
        return emit loadChanged();
    }
    m_load.insert("measuring", true);
    emit loadChanged();
    ProcessUse::measure(this, ProcessUse::Whose::Everyone, 4, 8, [this](const QVariantList &users, double busy) {
        const QVariantMap thermals = DeviceState::thermals();
        QVariantMap temps = thermals;
        temps.remove("fans");
        m_load = item({{"measuring", false}, {"busy", busy}, {"users", users}, {"fans", thermals.value("fans")}, {"temps", temps}});
        emit loadChanged();
    });
}

// ───────────────────────────────────────────────────────────────────────── Asima Rescue on a stick

void MaintenanceEngine::findRescueSticks()
{
    if (m_demo)
        return emit rescueStickChanged();
    if (!m_service)
        return needsService(tr("Making a Rescue stick"));
    m_rescueStick.insert("looking", true);
    emit rescueStickChanged();
    m_service->call(QStringLiteral("RescueSticks"), {}, [this](const QDBusMessage &r) {
        m_rescueStick.insert("sticks", QJsonDocument::fromJson(r.arguments().value(0).toString().toUtf8()).array().toVariantList());
        m_rescueStick.insert("looking", false);
        emit rescueStickChanged();
    });
}

void MaintenanceEngine::makeRescueStick(const QString &device)
{
    if (m_demo) {
        m_rescueStick.insert("last", item({{"device", device}, {"state", "writing"}}));
        emit rescueStickChanged();
        QTimer::singleShot(3000, this, [this, device] {
            m_rescueStick.insert("last", item({{"device", device}, {"state", "done"}}));
            emit rescueStickChanged();
        });
        return;
    }
    if (!m_service)
        return needsService(tr("Making a Rescue stick"));
    m_service->call(QStringLiteral("MakeRescueStick"), {device}, [this, device](const QDBusMessage &) {
        m_rescueStick.insert("last", item({{"device", device}, {"state", "writing"}}));
        emit rescueStickChanged();
        // The service's status follows the writing; asked again until it ends.
        auto *poll = new QTimer(this);
        poll->setInterval(2000);
        connect(poll, &QTimer::timeout, this, [this, poll] {
            refreshFromService();
            if (m_rescueStick.value("last").toMap().value("state").toString() != QLatin1String("writing"))
                poll->deleteLater();
        });
        poll->start();
    });
}

// ───────────────────────────────────────────────────────────────────────── single files from a snapshot

void MaintenanceEngine::restoreFromSnapshot(const QList<QUrl> &items)
{
    if (items.isEmpty())
        return;
    if (m_demo)
        return emit toast(tr("%n item(s) copied back to your home folder.", "", int(items.size())), QStringLiteral("ok"));
    // /home/.snapshots/STAMP/NAME/rest → $HOME/rest
    static const QRegularExpression inSnapshot(QStringLiteral("^/home/\\.snapshots/(\\d{4}-\\d{2}-\\d{2})-\\d{4}/[^/]+/(.+)$"));
    QList<QPair<QString, QString>> copies;
    for (const QUrl &url : items) {
        const auto m = inSnapshot.match(QDir::cleanPath(url.toLocalFile()));
        if (!m.hasMatch())
            return emit toast(tr("Pick the files inside a snapshot of your home folder."), QStringLiteral("warn"));
        QString target = QDir::homePath() + QLatin1Char('/') + m.captured(2);
        if (QFileInfo::exists(target)) {
            // What is there now stays; the snapshot's copy goes next to it.
            const QFileInfo info(target);
            const QString from = tr("(from %1)").arg(QLocale().toString(QDate::fromString(m.captured(1), Qt::ISODate), QLocale::ShortFormat))
                                     .replace(QLatin1Char('/'), QLatin1Char('-'));
            const QString suffix = info.isDir() || info.completeSuffix().isEmpty() ? QString() : QLatin1Char('.') + info.completeSuffix();
            const QString base = info.isDir() ? info.fileName() : info.baseName();
            target = info.dir().filePath(base + QLatin1Char(' ') + from + suffix);
        }
        copies << qMakePair(url.toLocalFile(), target);
    }
    QThread *thread = QThread::create([this, copies] {
        int failed = 0;
        for (const auto &[from, to] : copies) {
            QDir().mkpath(QFileInfo(to).absolutePath());
            if (!copyTree(from, to))
                ++failed;
        }
        QMetaObject::invokeMethod(this, [this, failed, n = int(copies.size())] {
            if (failed > 0)
                emit toast(tr("%n item(s) couldn't be copied back completely.", "", failed), QStringLiteral("warn"));
            else
                emit toast(tr("%n item(s) copied back to your home folder. Files there now are kept.", "", n), QStringLiteral("ok"));
        }, Qt::QueuedConnection);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

// ───────────────────────────────────────────────────────────────────────── the start menu

void MaintenanceEngine::setStartMenuShown(bool shown)
{
    const auto done = [this, shown] {
        m_startMenu.insert("shown", shown);
        emit versionsChanged();
        emit toast(shown ? tr("The start menu shows for three seconds at every start.")
                         : tr("The computer starts straight away. Hold Space while it starts to see the start menu."),
                   QStringLiteral("ok"));
    };
    if (m_demo)
        return done();
    if (!m_service)
        return needsService(tr("Changing the start menu"));
    m_service->call(QStringLiteral("SetStartMenuShown"), {shown}, [done](const QDBusMessage &) { done(); });
}
