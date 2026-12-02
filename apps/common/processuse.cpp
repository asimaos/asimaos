#include "processuse.h"
#include "util.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>
#include <memory>
#include <unistd.h>

using Util::item;

namespace {

// Processor time (clock ticks) by who used it. Keys: "app:ID", the systemd unit Plasma started the
// app in (app-ID-N.scope, app-ID@N.service; Flatpak apps app-flatpak-ID-N.scope); "unit:NAME", a
// system service; "kernel", the kernel's own threads; else "prog:NAME", the program's own name.
QHash<QString, qulonglong> ticks(ProcessUse::Whose whose)
{
    static const QRegularExpression app(QStringLiteral("app-(?:flatpak-)?(.+?)(?:@[^/]*?)?(?:-\\d+)?\\.(?:scope|service)$"));
    static const QRegularExpression unit(QStringLiteral("/system\\.slice/(?:.*/)?([^/]+)\\.service$"));
    QHash<QString, qulonglong> out;
    const uint me = getuid();
    for (const QString &pid : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool number = false;
        pid.toUInt(&number);
        if (!number || (whose == ProcessUse::Whose::Mine && QFileInfo(QStringLiteral("/proc/") + pid).ownerId() != me))
            continue;
        QFile stat(QStringLiteral("/proc/%1/stat").arg(pid));
        if (!stat.open(QIODevice::ReadOnly))
            continue;
        const QByteArray line = stat.readAll();
        const qsizetype open = line.indexOf('('), close = line.lastIndexOf(')');
        if (open < 0 || close < open)
            continue;
        const QList<QByteArray> f = line.mid(close + 2).split(' ');   // from field 3 (state) on
        if (f.size() < 13)
            continue;
        QString key = QStringLiteral("prog:") + QString::fromUtf8(line.mid(open + 1, close - open - 1));
        if (pid == QLatin1String("2") || f.at(1) == "2") {
            key = QStringLiteral("kernel");   // kthreadd and its threads
        } else {
            QFile cgroup(QStringLiteral("/proc/%1/cgroup").arg(pid));
            if (cgroup.open(QIODevice::ReadOnly)) {
                const QString path = QString::fromUtf8(cgroup.readAll()).trimmed();
                if (const auto m = app.match(path); m.hasMatch())
                    key = QStringLiteral("app:") + m.captured(1);
                else if (const auto u = unit.match(path); u.hasMatch())
                    key = QStringLiteral("unit:") + u.captured(1);
            }
        }
        out[key] += f.at(11).toULongLong() + f.at(12).toULongLong();   // utime + stime
    }
    return out;
}

// The whole processor: busy and total ticks since the start (/proc/stat's first line).
QPair<qulonglong, qulonglong> processorTicks()
{
    QFile f(QStringLiteral("/proc/stat"));
    if (!f.open(QIODevice::ReadOnly))
        return {0, 0};
    const QList<QByteArray> v = f.readLine().simplified().split(' ');
    qulonglong total = 0, idle = 0;
    for (int i = 1; i < v.size() && i <= 8; ++i) {
        total += v.at(i).toULongLong();
        if (i == 4 || i == 5)   // idle, iowait
            idle += v.at(i).toULongLong();
    }
    return {total - idle, total};
}

QVariantMap looks(const QString &key)
{
    if (key == QLatin1String("kernel"))
        return item({{"name", QObject::tr("The Linux kernel")}, {"icon", "preferences-system-linux"}, {"kind", "kernel"}});
    if (key.startsWith(QLatin1String("unit:")))
        return item({{"name", key.mid(5)}, {"icon", "preferences-system-services"}, {"kind", "service"}});
    const QString id = key.section(QLatin1Char(':'), 1);
    const bool isApp = key.startsWith(QLatin1String("app:"))
                    || !QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id + QStringLiteral(".desktop")).isEmpty();
    const auto [name, icon] = ProcessUse::appLooks(id);
    return item({{"name", isApp ? name : id}, {"icon", icon}, {"kind", isApp ? "app" : "program"}});
}

} // namespace

namespace ProcessUse {

QPair<QString, QString> appLooks(const QString &id)
{
    const QString file = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id + QStringLiteral(".desktop"));
    QString name, icon;
    QFile f(file);
    if (!file.isEmpty() && f.open(QIODevice::ReadOnly))
        for (const QString &l : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
            if (name.isEmpty() && l.startsWith(QLatin1String("Name=")))
                name = l.mid(5);
            else if (icon.isEmpty() && l.startsWith(QLatin1String("Icon=")))
                icon = l.mid(5);
        }
    return {name.isEmpty() ? id.section(QLatin1Char('.'), -1) : name, icon.isEmpty() ? QStringLiteral("application-x-executable") : icon};
}

void measure(QObject *context, Whose whose, int seconds, int top, std::function<void(const QVariantList &, double)> done)
{
    const auto before = std::make_shared<QHash<QString, qulonglong>>(ticks(whose));
    const auto cpuBefore = processorTicks();
    QTimer::singleShot(seconds * 1000, context, [=] {
        const QHash<QString, qulonglong> after = ticks(whose);
        const auto cpuAfter = processorTicks();
        QList<QPair<qulonglong, QString>> used;
        qulonglong total = 0;
        for (auto it = after.begin(); it != after.end(); ++it) {
            const qulonglong was = before->value(it.key());
            const qulonglong d = it.value() > was ? it.value() - was : 0;
            if (d > 0) {
                used << qMakePair(d, it.key());
                total += d;
            }
        }
        std::sort(used.begin(), used.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        const double hz = double(sysconf(_SC_CLK_TCK));
        QVariantList users;
        for (const auto &[d, key] : used.mid(0, top)) {
            QVariantMap u = looks(key);
            u.insert("share", total ? double(d) / double(total) : 0.0);
            u.insert("core", int(100.0 * double(d) / (hz * seconds)));
            users << u;
        }
        const double all = double(cpuAfter.second - cpuBefore.second);
        done(users, all > 0 ? double(cpuAfter.first - cpuBefore.first) / all : 0.0);
    });
}

} // namespace ProcessUse
