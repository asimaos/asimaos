// Stable 1.12, Asima App Center: an app's details page (Flathub's description, screenshots, sizes
// and permissions; ODRS's ratings, the ones KDE Discover shows) and the history of App Center's
// own changes. Permissions are changed in KDE's Flatpak settings (plain KDE, D51).

#include "appcenterengine.h"
#include "desktop.h"
#include "util.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QStandardPaths>
#include <QTextDocumentFragment>

using Util::item;

namespace {


QString historyFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/asimaos-appcenter/history.jsonl");
}

// The screenshot nearest 1248 pixels wide: Flathub gives "sizes" as { "WxH": url } or [{ src, width }].
QString screenshot(const QJsonObject &shot)
{
    const QJsonValue sizes = shot.value("sizes");
    QString best;
    int bestGap = 1 << 30;
    auto consider = [&](int width, const QString &url) {
        if (!url.isEmpty() && qAbs(width - 1248) < bestGap) {
            bestGap = qAbs(width - 1248);
            best = url;
        }
    };
    if (sizes.isObject()) {
        const QJsonObject o = sizes.toObject();
        for (auto it = o.begin(); it != o.end(); ++it)
            consider(it.key().section(QLatin1Char('x'), 0, 0).toInt(), it.value().toString());
    } else {
        for (const QJsonValue &v : sizes.toArray())
            consider(v.toObject().value("width").toInt(), v.toObject().value("src").toString());
    }
    return best.isEmpty() ? shot.value("src").toString() : best;
}

} // namespace

void AppCenterEngine::showDetails(const QVariantMap &item)
{
    const QString kind = item.value("kind").toString();
    const QString id = item.value("id").toString();
    m_details = Util::item({{"id", id}, {"kind", kind}, {"item", item}, {"name", item.value("name")}, {"icon", item.value("icon")},
                            {"summary", item.value("summary")}, {"version", item.value("version")}, {"loading", kind == QLatin1String("flatpak")}});
    emit detailsChanged();
    if (kind != QLatin1String("flatpak") || id.isEmpty())
        return;
    if (m_demo) {
        m_details.insert("developer", QStringLiteral("KDE"));
        m_details.insert("description", QStringList{
            tr("A sample app's description, as Flathub has it: what it does, in a few paragraphs."),
            tr("Each paragraph stands on its own, and lists become lines."),
        });
        m_details.insert("license", QStringLiteral("GPL-3.0-or-later"));
        m_details.insert("homepage", QStringLiteral("https://kde.org"));
        m_details.insert("downloadSize", 98.0e6);
        m_details.insert("installedSize", 312.0e6);
        m_details.insert("rating", Util::item({{"average", 4.4}, {"total", 812}}));
        m_details.insert("screenshots", QStringList{});
        applyPermissions(QJsonObject{{"shared", QJsonArray{"network", "ipc"}}, {"sockets", QJsonArray{"wayland", "fallback-x11", "pulseaudio"}},
                                     {"devices", QJsonArray{"dri"}}, {"filesystems", QJsonArray{"xdg-documents", "xdg-pictures"}}});
        m_details.insert("loading", false);
        return emit detailsChanged();
    }
    // Flathub's AppStream data: description, screenshots, licence, developer, homepage.
    getJson(AppCenterEngine::catalogue(QStringLiteral("flathub")) + QStringLiteral("/appstream/") + id, 24, [this, id](const QJsonDocument &d, bool) {
        if (m_details.value("id").toString() != id)
            return;
        const QJsonObject a = d.object();
        QStringList paragraphs;
        for (const QString &p : QTextDocumentFragment::fromHtml(a.value("description").toString()).toPlainText().split(QLatin1Char('\n')))
            if (!p.trimmed().isEmpty())
                paragraphs << p.trimmed();
        QStringList shots;
        for (const QJsonValue &v : a.value("screenshots").toArray())
            if (const QString url = screenshot(v.toObject()); !url.isEmpty())
                shots << url;
        m_details.insert("description", paragraphs);
        m_details.insert("screenshots", shots.mid(0, 8));
        m_details.insert("license", a.value("project_license").toString());
        m_details.insert("developer", a.value("developer_name").toString(a.value("developer").toObject().value("name").toString()));
        m_details.insert("homepage", a.value("urls").toObject().value("homepage").toString());
        if (!a.value("summary").toString().isEmpty())
            m_details.insert("summary", a.value("summary").toString());
        const QJsonArray releases = a.value("releases").toArray();
        if (!releases.isEmpty() && m_details.value("version").toString().isEmpty())
            m_details.insert("version", releases.first().toObject().value("version").toString());
        m_details.insert("loading", false);
        emit detailsChanged();
    });
    // Sizes and permissions: Flathub's summary of the app's newest build.
    getJson(AppCenterEngine::catalogue(QStringLiteral("flathub")) + QStringLiteral("/summary/") + id, 24, [this, id](const QJsonDocument &d, bool) {
        if (m_details.value("id").toString() != id)
            return;
        const QJsonObject s = d.object();
        m_details.insert("downloadSize", s.value("download_size").toDouble(-1));
        m_details.insert("installedSize", s.value("installed_size").toDouble(-1));
        applyPermissions(s.value("metadata").toObject().value("permissions").toObject());
        emit detailsChanged();
    });
    // Ratings (ODRS): the number of 1- to 5-star ratings.
    getJson(AppCenterEngine::catalogue(QStringLiteral("ratings")) + QStringLiteral("/1.0/reviews/api/ratings/") + id, 24, [this, id](const QJsonDocument &d, bool) {
        if (m_details.value("id").toString() != id)
            return;
        const QJsonObject r = d.object();
        double sum = 0, count = 0;
        for (int star = 1; star <= 5; ++star) {
            const double n = r.value(QStringLiteral("star%1").arg(star)).toDouble();
            sum += star * n;
            count += n;
        }
        m_details.insert("rating", Util::item({{"average", count > 0 ? sum / count : 0.0}, {"total", int(count)}}));
        emit detailsChanged();
    });
}

// Flatpak's permissions in words, the ones that matter for privacy first.
void AppCenterEngine::applyPermissions(const QJsonObject &p)
{
    auto list = [&p](const char *key) {
        QStringList out;
        for (const QJsonValue &v : p.value(QLatin1String(key)).toArray())
            out << v.toString();
        return out;
    };
    const QStringList shared = list("shared"), sockets = list("sockets"), devices = list("devices"), files = list("filesystems");
    const QStringList talks = list("session-bus-talk") + list("system-bus-talk") + list("session-bus") + list("system-bus");
    QVariantList rows;
    auto add = [&rows](const char *icon, const QString &title, bool risky) { rows << item({{"icon", icon}, {"title", title}, {"risky", risky}}); };
    if (files.contains(QLatin1String("host")) || files.contains(QLatin1String("host-os")) || files.contains(QLatin1String("host-etc")))
        add("folder-red", tr("All files on this computer, the system's included"), true);
    else if (files.contains(QLatin1String("home")) || files.contains(QLatin1String("~")))
        add("user-home", tr("Your whole home folder"), true);
    for (const QString &f : files) {
        static const QHash<QString, const char *> folders{
            {"xdg-documents", QT_TR_NOOP("Your Documents folder")}, {"xdg-download", QT_TR_NOOP("Your Downloads folder")},
            {"xdg-pictures", QT_TR_NOOP("Your Pictures folder")}, {"xdg-music", QT_TR_NOOP("Your Music folder")},
            {"xdg-videos", QT_TR_NOOP("Your Videos folder")}, {"xdg-desktop", QT_TR_NOOP("Your Desktop folder")}};
        const QString base = f.section(QLatin1Char(':'), 0, 0).section(QLatin1Char('/'), 0, 0);
        if (folders.contains(base))
            add("folder", tr(folders.value(base)) + (f.endsWith(QLatin1String(":ro")) ? tr(" (read only)") : QString()), false);
    }
    if (talks.contains(QLatin1String("org.freedesktop.Flatpak")))
        add("dialog-warning", tr("Can start programs outside its sandbox"), true);
    if (devices.contains(QLatin1String("all")))
        add("camera-web", tr("Every device: cameras, controllers, USB"), true);
    if (sockets.contains(QLatin1String("x11")) && !sockets.contains(QLatin1String("wayland")))
        add("video-display", tr("The older X11 display: it can see other X11 apps' windows"), true);
    if (shared.contains(QLatin1String("network")))
        add("network-wired", tr("The internet and your network"), false);
    if (sockets.contains(QLatin1String("pulseaudio")))
        add("audio-input-microphone", tr("Sound, and the microphone"), false);
    if (sockets.contains(QLatin1String("ssh-auth")))
        add("dialog-password", tr("Your SSH keys"), true);
    if (list("allow").contains(QLatin1String("bluetooth")))
        add("preferences-system-bluetooth", tr("Bluetooth"), false);
    if (rows.isEmpty() && !p.isEmpty())
        add("security-high", tr("Nothing beyond its own window: fully sandboxed"), false);
    m_details.insert("permissions", rows);
}

void AppCenterEngine::closeDetails()
{
    m_details.clear();
    emit detailsChanged();
}

// ───────────────────────────────────────────────────────────────────────── history

void AppCenterEngine::addHistory(const QString &title, const QString &message, bool ok)
{
    if (m_demo)
        return;
    QDir().mkpath(QFileInfo(historyFile()).absolutePath());
    QFile f(historyFile());
    if (!f.open(QIODevice::Append))
        return;
    f.write(QJsonDocument(QJsonObject{{"at", QDateTime::currentSecsSinceEpoch()}, {"title", title}, {"message", message}, {"ok", ok}})
                .toJson(QJsonDocument::Compact) + '\n');
    f.close();
    // About a thousand changes are kept.
    if (f.size() > 256 * 1024 && f.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> lines = f.readAll().split('\n');
        f.close();
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(lines.mid(qMax(0, int(lines.size()) - 1000)).join('\n'));
    }
    emit historyChanged();
}

QVariantList AppCenterEngine::history() const
{
    if (m_demo) {
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        auto row = [now](qint64 ago, const QString &title, const QString &message, bool ok) {
            return item({{"when", QLocale().toString(QDateTime::fromSecsSinceEpoch(now - ago), QLocale::ShortFormat)},
                         {"title", title}, {"message", message}, {"ok", ok}});
        };
        return {row(3600, tr("Install Krita"), tr("Krita is installed."), true),
                row(86400, tr("Update 4 Flatpak apps"), tr("Everything is up to date."), true),
                row(3 * 86400, tr("Install Faugus Launcher"), tr("Installing Faugus Launcher failed. The download was interrupted."), false),
                row(9 * 86400, tr("Remove GIMP"), tr("GIMP is removed."), true)};
    }
    QFile f(historyFile());
    QVariantList out;
    if (!f.open(QIODevice::ReadOnly))
        return out;
    for (const QByteArray &line : f.readAll().split('\n')) {
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        if (o.isEmpty())
            continue;
        out.prepend(item({{"when", QLocale().toString(QDateTime::fromSecsSinceEpoch(qint64(o.value("at").toDouble())), QLocale::ShortFormat)},
                          {"title", o.value("title").toString()}, {"message", o.value("message").toString()}, {"ok", o.value("ok").toBool()}}));
    }
    return out.mid(0, 200);
}

void AppCenterEngine::clearHistory()
{
    QFile::remove(historyFile());
    emit historyChanged();
}

void AppCenterEngine::openFlatpakSettings()
{
    // KDE has a page for it; COSMIC has none, so Flatseal (from Flathub) does it there.
    if (m_demo)
        emit toast(Desktop::isCosmic() ? tr("Opens Flatseal, where the apps' permissions are set.")
                                       : tr("Opens System Settings → Flatpak Permission Settings."), QStringLiteral("info"));
    else if (!Desktop::openSettings(QStringLiteral("flatpak")))
        emit toast(Desktop::isCosmic() ? tr("Flatseal sets what Flatpak apps may reach. Install it first: search for it here.")
                                       : tr("System Settings couldn't be opened."), QStringLiteral("warn"));
}
