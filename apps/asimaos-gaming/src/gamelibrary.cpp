#include "gamelibrary.h"
#include "util.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QStorageInfo>

#include <algorithm>
#include <cmath>

using Util::item;

namespace {

QString home(const QString &rel)
{
    return QDir::homePath() + QLatin1Char('/') + rel;
}

QString profileDir()
{
    return home(QStringLiteral(".config/asimaos-gaming/profiles"));
}

QString readText(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

// Valve's key-value files: every "key" "value" pair at any depth (enough for manifests).
QHash<QString, QString> vdf(const QString &text)
{
    static const QRegularExpression pair(QStringLiteral("\"([^\"]+)\"\\s+\"((?:[^\"\\\\]|\\\\.)*)\""));
    QHash<QString, QString> out;
    for (auto it = pair.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        if (!out.contains(m.captured(1)))
            out.insert(m.captured(1), m.captured(2).replace(QStringLiteral("\\\\"), QStringLiteral("\\")));
    }
    return out;
}

// Steam's folders: Flatpak Steam first, then a native one.
QStringList steamRoots()
{
    QStringList roots;
    QSet<QString> seen;
    for (const QString &rel : {QStringLiteral(".var/app/com.valvesoftware.Steam/.local/share/Steam"),
                               QStringLiteral(".var/app/com.valvesoftware.Steam/data/Steam"),
                               QStringLiteral(".local/share/Steam"), QStringLiteral(".steam/steam")}) {
        const QString real = QFileInfo(home(rel)).canonicalFilePath();
        if (!real.isEmpty() && QFileInfo::exists(real + QStringLiteral("/steamapps")) && !seen.contains(real)) {
            seen.insert(real);
            roots << real;
        }
    }
    return roots;
}

QString controllerName(const QString &file)
{
    static const QList<QPair<const char *, const char *>> names{
        {"neptune", QT_TRANSLATE_NOOP("QObject", "Steam Deck")}, {"ps5", "DualSense"}, {"ps4", "DualShock 4"},
        {"xboxelite", QT_TRANSLATE_NOOP("QObject", "Xbox Elite")}, {"xboxone", "Xbox"}, {"xbox360", "Xbox 360"},
        {"switch_pro", QT_TRANSLATE_NOOP("QObject", "Switch Pro")}, {"steamcontroller", QT_TRANSLATE_NOOP("QObject", "Steam Controller")},
    };
    for (const auto &[key, name] : names)
        if (file.contains(QLatin1String(key)))
            return QObject::tr(name);
    return QObject::tr("Other controllers");
}

QVariantMap profile(const QString &id)
{
    QVariantMap p;
    for (const QString &line : readText(profileDir() + QLatin1Char('/') + id + QStringLiteral(".conf")).split(QLatin1Char('\n'))) {
        const QString key = line.section(QLatin1Char('='), 0, 0).trimmed(), value = line.section(QLatin1Char('='), 1).trimmed();
        if (key == QLatin1String("POWER"))
            p.insert("power", value);
        else if (key == QLatin1String("SCHEDULER"))
            p.insert("scheduler", value);
        else if (key == QLatin1String("FPS"))
            p.insert("fps", value.toInt());
    }
    return p;
}

// Heroic's sizes: bytes, or text such as "12.4 GiB".
double size(const QJsonValue &v)
{
    if (v.isDouble())
        return v.toDouble();
    static const QRegularExpression text(QStringLiteral("([\\d.]+)\\s*([KMGT]?)i?B"), QRegularExpression::CaseInsensitiveOption);
    const auto m = text.match(v.toString());
    if (!m.hasMatch())
        return -1;
    const int power = QStringLiteral(" KMGT").indexOf(m.captured(2).toUpper());
    return m.captured(1).toDouble() * std::pow(1024.0, qMax(0, power));
}

} // namespace

namespace GameLibrary {

QVariantMap read()
{
    QVariantList games;
    QHash<QString, QVariantMap> libraries;   // path → { path, store, size, games }
    auto addToLibrary = [&](const QString &path, const QString &store, double bytes) {
        QVariantMap lib = libraries.value(path, item({{"path", path}, {"store", store}, {"size", 0.0}, {"games", 0}}));
        lib.insert("size", lib.value("size").toDouble() + qMax(0.0, bytes));
        lib.insert("games", lib.value("games").toInt() + 1);
        libraries.insert(path, lib);
    };

    // Your own Steam Input layouts, by game: Steam Controller Configs/ACCOUNT/config/APPID/*.vdf.
    QHash<QString, QStringList> layouts;
    const QStringList roots = steamRoots();
    for (const QString &root : roots) {
        QDirIterator it(root + QStringLiteral("/steamapps/common/Steam Controller Configs"), {QStringLiteral("controller_*.vdf")},
                        QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QFileInfo f(it.next());
            const QString app = f.dir().dirName();
            const QString name = controllerName(f.fileName());
            if (!layouts[app].contains(name))
                layouts[app] << name;
        }
    }

    // Steam: every library in libraryfolders.vdf, every game's manifest in it.
    static const QRegularExpression libPath(QStringLiteral("\"path\"\\s+\"([^\"]+)\""));
    static const QRegularExpression tool(QStringLiteral("^(Proton|Steam Linux Runtime|Steamworks Common|SteamVR)"));
    QSet<QString> seenApps;
    for (const QString &root : roots) {
        QStringList libs{root};
        for (auto it = libPath.globalMatch(readText(root + QStringLiteral("/steamapps/libraryfolders.vdf"))); it.hasNext();)
            libs << it.next().captured(1).replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
        libs.removeDuplicates();
        for (const QString &lib : libs) {
            const QDir apps(lib + QStringLiteral("/steamapps"));
            for (const QString &acf : apps.entryList({QStringLiteral("appmanifest_*.acf")}, QDir::Files)) {
                const QHash<QString, QString> m = vdf(readText(apps.filePath(acf)));
                const QString id = m.value(QStringLiteral("appid"));
                if (id.isEmpty() || seenApps.contains(id))
                    continue;
                seenApps.insert(id);
                const QString name = m.value(QStringLiteral("name"), id);
                const double bytes = m.value(QStringLiteral("SizeOnDisk")).toDouble();
                addToLibrary(QFileInfo(lib).canonicalFilePath(), QStringLiteral("steam"), bytes);
                games << item({{"id", id}, {"name", name}, {"store", "steam"}, {"kind", tool.match(name).hasMatch() ? "tool" : "game"},
                               {"size", bytes}, {"library", QFileInfo(lib).canonicalFilePath()}, {"profile", profile(id)},
                               {"layouts", layouts.value(id)}});
            }
        }
    }

    // Heroic (Flatpak): Epic games through Legendary, and GOG games.
    const QString heroic = home(QStringLiteral(".var/app/com.heroicgameslauncher.hgl/config/heroic"));
    const QJsonObject epic = QJsonDocument::fromJson(readText(heroic + QStringLiteral("/legendaryConfig/legendary/installed.json")).toUtf8()).object();
    for (auto it = epic.begin(); it != epic.end(); ++it) {
        const QJsonObject g = it.value().toObject();
        const QString path = g.value("install_path").toString();
        const double bytes = size(g.value("install_size"));
        addToLibrary(QFileInfo(path).absolutePath(), QStringLiteral("epic"), bytes);
        games << item({{"id", it.key()}, {"name", g.value("title").toString(it.key())}, {"store", "epic"}, {"kind", "game"},
                       {"size", bytes}, {"library", QFileInfo(path).absolutePath()}});
    }
    const QJsonArray gog = QJsonDocument::fromJson(readText(heroic + QStringLiteral("/gog_store/installed.json")).toUtf8())
                               .object().value("installed").toArray();
    for (const QJsonValue &v : gog) {
        const QJsonObject g = v.toObject();
        const QString path = g.value("install_path").toString();
        const double bytes = size(g.value("install_size"));
        addToLibrary(QFileInfo(path).absolutePath(), QStringLiteral("gog"), bytes);
        games << item({{"id", g.value("appName").toString()}, {"name", QFileInfo(path).fileName()}, {"store", "gog"}, {"kind", "game"},
                       {"size", bytes}, {"library", QFileInfo(path).absolutePath()}});
    }

    std::sort(games.begin(), games.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("size").toDouble() > b.toMap().value("size").toDouble();
    });
    QVariantList libs;
    for (QVariantMap lib : libraries) {
        const QStorageInfo disk(lib.value("path").toString());
        lib.insert("free", double(disk.bytesAvailable()));
        lib.insert("total", double(disk.bytesTotal()));
        libs << lib;
    }
    return item({{"games", games}, {"libraries", libs}});
}

bool saveProfile(const QString &id, const QString &name, const QString &power, const QString &scheduler, int fps)
{
    static const QRegularExpression safe(QStringLiteral("^[0-9]+$"));
    if (!safe.match(id).hasMatch())
        return false;
    const QString path = profileDir() + QLatin1Char('/') + id + QStringLiteral(".conf");
    if (power.isEmpty() && scheduler.isEmpty() && fps <= 0)
        return QFile::remove(path) || !QFileInfo::exists(path);
    QDir().mkpath(profileDir());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.write(QStringLiteral("# Asima Gaming: this game's profile, applied while it runs (asimaos-game-profiles).\n"
                           "NAME=%1\nPOWER=%2\nSCHEDULER=%3\nFPS=%4\n")
                .arg(QString(name).remove(QLatin1Char('\n')), power, scheduler)
                .arg(qMax(0, fps))
                .toUtf8());
    return true;
}

QString launchOptions(int fps)
{
    return fps > 0 ? QStringLiteral("DXVK_FRAME_RATE=%1 VKD3D_FRAME_RATE=%1 %command%").arg(fps) : QString();
}

QVariantMap demo()
{
    auto game = [](const char *id, const char *name, double gb, const char *lib, const QVariantMap &profile, const QStringList &layouts) {
        return item({{"id", id}, {"name", name}, {"store", "steam"}, {"kind", "game"}, {"size", gb * 1e9}, {"library", lib},
                     {"profile", profile}, {"layouts", layouts}});
    };
    const char *home = "/home/asha/.var/app/com.valvesoftware.Steam/.local/share/Steam";
    const char *games = "/run/media/asha/Games/SteamLibrary";
    return item({
        {"games", QVariantList{
            game("1091500", "Cyberpunk 2077", 71.3, games, item({{"power", "performance"}, {"scheduler", "lavd"}, {"fps", 60}}), {"DualSense"}),
            game("1245620", "ELDEN RING", 49.6, games, item({{"power", "performance"}, {"scheduler", ""}, {"fps", 0}}), {"DualSense", "Xbox"}),
            game("1086940", "Baldur's Gate 3", 128.2, home, {}, {}),
            game("413150", "Stardew Valley", 0.6, home, item({{"power", "power-saver"}, {"scheduler", ""}, {"fps", 30}}), {}),
            item({{"id", "Fortnite"}, {"name", "Fortnite"}, {"store", "epic"}, {"kind", "game"}, {"size", 33.4e9}, {"library", "/home/asha/Games/Heroic"}}),
            item({{"id", "1493710"}, {"name", "Proton Experimental"}, {"store", "steam"}, {"kind", "tool"}, {"size", 1.2e9}, {"library", home}}),
        }},
        {"libraries", QVariantList{
            item({{"path", home}, {"store", "steam"}, {"size", 130.0e9}, {"games", 3}, {"free", 412e9}, {"total", 1000e9}}),
            item({{"path", games}, {"store", "steam"}, {"size", 120.9e9}, {"games", 2}, {"free", 820e9}, {"total", 2000e9}}),
            item({{"path", "/home/asha/Games/Heroic"}, {"store", "epic"}, {"size", 33.4e9}, {"games", 1}, {"free", 412e9}, {"total", 1000e9}}),
        }},
    });
}

} // namespace GameLibrary
