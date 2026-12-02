// Stable 1.12, Asima Gaming: a benchmark to compare this computer with itself (after a change, a
// driver or an update) and virtual surround for headphones. Offline, with the tools in the image:
// zstd's built-in benchmark (the processor, every core), dd (the disk, past the caches) and vkmark
// (Vulkan graphics).

#include "gamingengine.h"
#include "util.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

using Util::item;

namespace {

QString resultsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/asimaos-gaming/benchmark.json");
}

QString surroundLink()
{
    return QDir::homePath() + QStringLiteral("/.config/pipewire/pipewire.conf.d/asimaos-virtual-surround.conf");
}

const QString kSurround = QStringLiteral("/usr/share/asimaos/pipewire/virtual-surround.conf");

// "…, 401.4 MB/s, 2180.3 MB/s" (zstd -b) or "…, 1.2 s, 894 MB/s" / "1.1 GB/s" (dd): the last speed.
double speed(const QString &text)
{
    static const QRegularExpression rate(QStringLiteral("([\\d.]+) ([KMG])B/s"));
    double last = -1;
    for (auto it = rate.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        const double scale = m.captured(2) == QLatin1String("G") ? 1000 : m.captured(2) == QLatin1String("K") ? 0.001 : 1;
        last = m.captured(1).toDouble() * scale;
    }
    return last;
}

} // namespace

void GamingEngine::runBenchmark(const QString &what)
{
    if (!m_benchmark.value("running").toString().isEmpty())
        return;
    if (m_benchmark.value("now").toMap().isEmpty() && !m_demo) {
        QFile f(resultsFile());
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
            m_benchmark.insert("now", o.value("now").toVariant());
            m_benchmark.insert("before", o.value("before").toVariant());
        }
    }
    // The previous run becomes "before" for what is measured again.
    m_benchmark.insert("before", m_benchmark.value("now"));
    const QStringList steps = what == QLatin1String("gpu") ? QStringList{QStringLiteral("gpu")}
                                                           : QStringList{QStringLiteral("cpu"), QStringLiteral("disk")};
    benchmarkStep(steps);
}

void GamingEngine::benchmarkStep(const QStringList &steps)
{
    if (steps.isEmpty()) {
        m_benchmark.insert("running", QString());
        QVariantMap now = m_benchmark.value("now").toMap();
        now.insert("when", QLocale().toString(QDateTime::currentDateTime(), QLocale::ShortFormat));
        m_benchmark.insert("now", now);
        saveBenchmark();
        return emit benchmarkChanged();
    }
    const QString step = steps.first();
    m_benchmark.insert("running", step);
    emit benchmarkChanged();
    auto record = [this](const QString &key, double value) {
        QVariantMap now = m_benchmark.value("now").toMap();
        now.insert(key, value);
        m_benchmark.insert("now", now);
    };
    if (m_demo) {
        QTimer::singleShot(900, this, [this, steps, step, record] {
            if (step == QLatin1String("cpu"))
                record(QStringLiteral("cpu"), 2140);
            else if (step == QLatin1String("disk")) {
                record(QStringLiteral("write"), 2950);
                record(QStringLiteral("read"), 3410);
            } else
                record(QStringLiteral("gpu"), 6812);
            benchmarkStep(steps.mid(1));
        });
        return;
    }
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    const QString file = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/benchmark.bin");
    if (step == QLatin1String("cpu")) {
        // zstd's own benchmark on its sample data, level 3, every core, five rounds.
        connect(p, &QProcess::finished, this, [this, p, steps, record] {
            const QString out = QString::fromUtf8(p->readAll());
            // Each round prints its line (ended by \r); the last one is the final result.
            static const QRegularExpression compress(QStringLiteral("\\(x[\\d.]+\\),\\s*([\\d.]+) MB/s"));
            double cpu = -1;
            for (auto it = compress.globalMatch(out); it.hasNext();)
                cpu = it.next().captured(1).toDouble();
            record(QStringLiteral("cpu"), cpu);
            p->deleteLater();
            benchmarkStep(steps.mid(1));
        });
        p->start(QStringLiteral("zstd"), {QStringLiteral("-b3"), QStringLiteral("-T0"), QStringLiteral("-i5")});
        return;
    }
    if (step == QLatin1String("disk")) {
        // 1 GiB written and read past the caches, in the home folder's disk; not compressed (Btrfs
        // would compress the zeros), then deleted.
        QDir().mkpath(QFileInfo(file).absolutePath());
        QFile::remove(file);
        if (QFile empty(file); !empty.open(QIODevice::WriteOnly)) {
            record(QStringLiteral("write"), -1);
            record(QStringLiteral("read"), -1);
            p->deleteLater();
            return benchmarkStep(steps.mid(1));
        }
        QProcess::execute(QStringLiteral("chattr"), {QStringLiteral("+m"), file});
        connect(p, &QProcess::finished, this, [this, p, steps, record, file] {
            record(QStringLiteral("write"), speed(QString::fromUtf8(p->readAll())));
            p->deleteLater();
            auto *r = new QProcess(this);
            r->setProcessChannelMode(QProcess::MergedChannels);
            connect(r, &QProcess::finished, this, [this, r, steps, record, file] {
                record(QStringLiteral("read"), speed(QString::fromUtf8(r->readAll())));
                r->deleteLater();
                QFile::remove(file);
                benchmarkStep(steps.mid(1));
            });
            r->start(QStringLiteral("dd"), {QStringLiteral("if=") + file, QStringLiteral("of=/dev/null"), QStringLiteral("bs=4M"),
                                            QStringLiteral("iflag=direct")});
        });
        p->start(QStringLiteral("dd"), {QStringLiteral("if=/dev/zero"), QStringLiteral("of=") + file, QStringLiteral("bs=4M"),
                                        QStringLiteral("count=256"), QStringLiteral("oflag=direct"), QStringLiteral("conv=fsync")});
        return;
    }
    // vkmark's scenes in a window; its last line is "vkmark Score: N".
    connect(p, &QProcess::finished, this, [this, p, steps, record] {
        static const QRegularExpression score(QStringLiteral("Score:\\s*(\\d+)"));
        const auto m = score.match(QString::fromUtf8(p->readAll()));
        record(QStringLiteral("gpu"), m.hasMatch() ? m.captured(1).toDouble() : -1);
        p->deleteLater();
        benchmarkStep(steps.mid(1));
    });
    p->start(QStringLiteral("vkmark"), {QStringLiteral("--size"), QStringLiteral("1280x720")});
}

void GamingEngine::saveBenchmark()
{
    if (m_demo)
        return;
    QDir().mkpath(QFileInfo(resultsFile()).absolutePath());
    QFile f(resultsFile());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QJsonDocument(QJsonObject{{"now", QJsonObject::fromVariantMap(m_benchmark.value("now").toMap())},
                                          {"before", QJsonObject::fromVariantMap(m_benchmark.value("before").toMap())}})
                    .toJson());
}

// ───────────────────────────────────────────────────────────────────────── virtual surround

bool GamingEngine::virtualSurround() const
{
    return m_demo ? m_demoSurround : QFileInfo(surroundLink()).isSymLink();
}

// The surround output is PipeWire's: a link to Asima OS's file in the person's PipeWire settings,
// then PipeWire starts again (sound stops for a second).
void GamingEngine::setVirtualSurround(bool on)
{
    if (m_demo) {
        m_demoSurround = on;
        return emit changed();
    }
    QFile::remove(surroundLink());
    if (on) {
        QDir().mkpath(QFileInfo(surroundLink()).absolutePath());
        QFile::link(kSurround, surroundLink());
    }
    QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("restart"), QStringLiteral("pipewire.service"),
                                                          QStringLiteral("pipewire-pulse.service"), QStringLiteral("wireplumber.service")});
    emit changed();
    emit toast(on ? tr("“Virtual surround (headphones)” is now a sound output: choose it in the panel's volume menu while a game runs.")
                  : tr("Virtual surround is off."),
               QStringLiteral("ok"));
}
