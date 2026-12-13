// The desktop's look, Plasma only. Asima UI's looks (asimaos-official, 11 December 2026: Setup Asima →
// Design; one global theme from the KDE Store each, and Apply "installs and applies UI stuff, not
// only the global theme"): General, Pro and Gamer. Apply installs the theme the way System Settings'
// "Get New Global Themes" does (kpackagetool6, whose KNewStuff handler brings in the parts it names:
// its colours, Plasma style, window decoration, icons, cursors and wallpaper) and applies it with its
// wallpaper, then Asima UI's own parts of the look: its panels (a Plasma script), Breeze's widgets in
// the theme's colours, and its window settings. And
// "Reinvent Asima OS UI", a look Asima Hub applied in Asima OS 1.12 (since D69 the Hub applies none).
// Undo puts every setting and the panels back as they were before the first look, and takes a Hub
// look's parts out again; a theme from the store stays installed, as KDE leaves them.

#include "appcenterengine.h"
#include "util.h"

#include <QCryptographicHash>
#include <QUrl>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPair>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>
#include <memory>

using Util::item;

namespace {

const QRegularExpression kIdRx(QStringLiteral("^[A-Za-z0-9._-]{1,100}$"));
const QRegularExpression kShaRx(QStringLiteral("^[0-9a-f]{64}$"));
const QRegularExpression kPathRx(QStringLiteral("^[A-Za-z0-9._+-]+(/[A-Za-z0-9._+-]+)*$"));
const QRegularExpression kLineRx(QStringLiteral("^[^\\n\\r\\[\\]=]{1,200}$"));

// The parts a look may have, and the settings files it may change.
const QStringList kPartKinds{QStringLiteral("global-theme"), QStringLiteral("plasma-style"), QStringLiteral("color-scheme"),
                             QStringLiteral("window-decoration"), QStringLiteral("icons"), QStringLiteral("cursors"),
                             QStringLiteral("kwin-script")};
const QStringList kSettingsFiles{QStringLiteral("kdeglobals"), QStringLiteral("kwinrc"), QStringLiteral("plasmarc"),
                                 QStringLiteral("kcminputrc"), QStringLiteral("ksplashrc"), QStringLiteral("breezerc")};

struct Key {
    QString file, group, key;
};
// What every look may change, kept for Undo.
const QList<Key> kLookKeys{
    {QStringLiteral("kdeglobals"), QStringLiteral("KDE"), QStringLiteral("LookAndFeelPackage")},
    {QStringLiteral("kdeglobals"), QStringLiteral("General"), QStringLiteral("ColorScheme")},
    {QStringLiteral("kdeglobals"), QStringLiteral("Icons"), QStringLiteral("Theme")},
    {QStringLiteral("kcminputrc"), QStringLiteral("Mouse"), QStringLiteral("cursorTheme")},
    {QStringLiteral("plasmarc"), QStringLiteral("Theme"), QStringLiteral("name")},
    {QStringLiteral("kwinrc"), QStringLiteral("org.kde.kdecoration2"), QStringLiteral("library")},
    {QStringLiteral("kwinrc"), QStringLiteral("org.kde.kdecoration2"), QStringLiteral("theme")},
    {QStringLiteral("kdeglobals"), QStringLiteral("General"), QStringLiteral("AccentColor")},
    {QStringLiteral("kdeglobals"), QStringLiteral("General"), QStringLiteral("accentColorFromWallpaper")},
    {QStringLiteral("kdeglobals"), QStringLiteral("KDE"), QStringLiteral("widgetStyle")},
    {QStringLiteral("kdeglobals"), QStringLiteral("KDE"), QStringLiteral("AnimationDurationFactor")},
    {QStringLiteral("kwinrc"), QStringLiteral("Desktops"), QStringLiteral("Number")},
    {QStringLiteral("kwinrc"), QStringLiteral("Desktops"), QStringLiteral("Rows")},
    {QStringLiteral("kwinrc"), QStringLiteral("Plugins"), QStringLiteral("wobblywindowsEnabled")},
};

// Asima UI's looks: one global theme each from the KDE Store (store.kde.org, "Global Themes
// (Plasma 6)"), chosen for being well kept, much used and a style of their own (not another
// system's look). `store` is its entry there, `package` the global theme's id once installed.
struct AsimaLook {
    const char *id, *title, *summary, *store, *package, *credit, *accent, *panel;
    bool dark;
    // Asima UI's own parts: the window settings ({file, group, key} = value; empty: KDE's default).
    QList<QPair<Key, QString>> settings;
};

// The panels of each look, a Plasma script (org.kde.PlasmaShell.evaluateScript): the ones before
// go (Undo puts them back from the copy kept first).
QString panelScript(const QString &kind)
{
    QString s = QStringLiteral("panels().forEach(function (p) { p.remove() })\nvar panel = new Panel\npanel.location = \"bottom\"\n");
    if (kind == QLatin1String("bar")) {
        // A slim full-width bar: the menu, the four desktops, the windows with their titles, the
        // tray and a clock with the date.
        s += QStringLiteral("panel.height = 2 * Math.floor(gridUnit * 1.8 / 2)\npanel.floating = false\n"
                            "panel.addWidget(\"org.kde.plasma.kickoff\")\npanel.addWidget(\"org.kde.plasma.pager\")\n"
                            "panel.addWidget(\"org.kde.plasma.taskmanager\")\npanel.addWidget(\"org.kde.plasma.marginsseparator\")\n"
                            "panel.addWidget(\"org.kde.plasma.systemtray\")\nvar clock = panel.addWidget(\"org.kde.plasma.digitalclock\")\n"
                            "clock.currentConfigGroup = [\"Appearance\"]\nclock.writeConfig(\"showDate\", \"true\")\n"
                            "panel.addWidget(\"org.kde.plasma.showdesktop\")\n");
    } else if (kind == QLatin1String("dock")) {
        // A floating dock in the middle that steps aside for windows.
        s += QStringLiteral("panel.height = 2 * Math.floor(gridUnit * 3 / 2)\npanel.floating = true\npanel.alignment = \"center\"\n"
                            "panel.lengthMode = \"fit\"\npanel.hiding = \"dodgewindows\"\n"
                            "panel.addWidget(\"org.kde.plasma.kickoff\")\npanel.addWidget(\"org.kde.plasma.icontasks\")\n"
                            "panel.addWidget(\"org.kde.plasma.marginsseparator\")\npanel.addWidget(\"org.kde.plasma.systemtray\")\n"
                            "panel.addWidget(\"org.kde.plasma.digitalclock\")\n");
    } else {
        // Plasma's own panel, floating at the bottom.
        s += QStringLiteral("panel.height = 2 * Math.floor(gridUnit * 2.5 / 2)\npanel.floating = true\n"
                            "panel.addWidget(\"org.kde.plasma.kickoff\")\npanel.addWidget(\"org.kde.plasma.icontasks\")\n"
                            "panel.addWidget(\"org.kde.plasma.marginsseparator\")\npanel.addWidget(\"org.kde.plasma.systemtray\")\n"
                            "panel.addWidget(\"org.kde.plasma.digitalclock\")\npanel.addWidget(\"org.kde.plasma.showdesktop\")\n");
    }
    return s;
}
const QList<AsimaLook> &asimaLookList()
{
    static const QList<AsimaLook> looks{
        {"general", QT_TRANSLATE_NOOP("AppCenterEngine", "Asima UI General"),
         QT_TRANSLATE_NOOP("AppCenterEngine", "Calm and clear: soft colours, rounded corners, easy on the eyes all day."),
         "1325243", "com.github.vinceliuice.Layan", "Layan by vinceliuice", "#5294E2", "floating", false,
         {{{QStringLiteral("kdeglobals"), QStringLiteral("KDE"), QStringLiteral("widgetStyle")}, QStringLiteral("Breeze")}, {{QStringLiteral("kdeglobals"), QStringLiteral("KDE"), QStringLiteral("AnimationDurationFactor")}, QString()}, {{QStringLiteral("kwinrc"), QStringLiteral("Plugins"), QStringLiteral("wobblywindowsEnabled")}, QStringLiteral("false")}}},
        {"pro", QT_TRANSLATE_NOOP("AppCenterEngine", "Asima UI Pro"),
         QT_TRANSLATE_NOOP("AppCenterEngine", "For work: dark, quiet Nordic colours that keep the focus on what you do."),
         "1327093", "Nordic", "Nordic by EliverLara", "#88C0D0", "bar", true,
         {{{QStringLiteral("kdeglobals"), QStringLiteral("KDE"), QStringLiteral("widgetStyle")}, QStringLiteral("Breeze")}, {{QStringLiteral("kdeglobals"), QStringLiteral("KDE"), QStringLiteral("AnimationDurationFactor")}, QStringLiteral("0.5")}, {{QStringLiteral("kwinrc"), QStringLiteral("Plugins"), QStringLiteral("wobblywindowsEnabled")}, QStringLiteral("false")}, {{QStringLiteral("kwinrc"), QStringLiteral("Desktops"), QStringLiteral("Number")}, QStringLiteral("4")}, {{QStringLiteral("kwinrc"), QStringLiteral("Desktops"), QStringLiteral("Rows")}, QStringLiteral("2")}}},
        {"gamer", QT_TRANSLATE_NOOP("AppCenterEngine", "Asima UI Gamer"),
         QT_TRANSLATE_NOOP("AppCenterEngine", "Dark with vivid neon colours, made for games and long nights."),
         "1294729", "Sweet", "Sweet by EliverLara", "#C50ED2", "dock", true,
         {{{QStringLiteral("kdeglobals"), QStringLiteral("KDE"), QStringLiteral("widgetStyle")}, QStringLiteral("Breeze")}, {{QStringLiteral("kdeglobals"), QStringLiteral("KDE"), QStringLiteral("AnimationDurationFactor")}, QStringLiteral("0.75")}, {{QStringLiteral("kwinrc"), QStringLiteral("Plugins"), QStringLiteral("wobblywindowsEnabled")}, QStringLiteral("true")}}},
    };
    return looks;
}

// The panels and the desktop's widgets: kept before the first look, put back by Undo.
const QStringList kLayoutFiles{QStringLiteral("plasma-org.kde.plasma.desktop-appletsrc"), QStringLiteral("plasmashellrc")};

QString dataHome()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
}
QString workDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/asimaos-appcenter/look");
}
// The applied look and what Undo puts back: { id, title, undo: [{ file, group, key, value }],
// added: [{ kind, id }] } (only the parts that weren't in the home before).
QString stateFile()
{
    return dataHome() + QStringLiteral("/asimaos-appcenter/look.json");
}

QJsonObject readState()
{
    QFile f(stateFile());
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

bool writeState(const QJsonObject &state)
{
    QDir().mkpath(QFileInfo(stateFile()).absolutePath());
    QFile f(stateFile());
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(QJsonDocument(state).toJson()) > 0;
}

QString readKey(const Key &k)
{
    return Util::run(QStringLiteral("kreadconfig6"), {QStringLiteral("--file"), k.file, QStringLiteral("--group"), k.group,
                                                      QStringLiteral("--key"), k.key}).trimmed();
}

// An empty value takes the key out again (KDE's default).
bool writeKey(const Key &k, const QString &value)
{
    QStringList args{QStringLiteral("--file"), k.file, QStringLiteral("--group"), k.group, QStringLiteral("--key"), k.key};
    args << (value.isEmpty() ? QStringLiteral("--delete") : value);
    return QProcess::execute(QStringLiteral("kwriteconfig6"), args) == 0;
}

// Where a part lives in the home once installed.
QString homePath(const QString &kind, const QString &id)
{
    if (kind == QLatin1String("global-theme"))
        return dataHome() + QStringLiteral("/plasma/look-and-feel/") + id;
    if (kind == QLatin1String("plasma-style"))
        return dataHome() + QStringLiteral("/plasma/desktoptheme/") + id;
    if (kind == QLatin1String("kwin-script"))
        return dataHome() + QStringLiteral("/kwin/scripts/") + id;
    if (kind == QLatin1String("window-decoration"))
        return dataHome() + QStringLiteral("/aurorae/themes/") + id;
    if (kind == QLatin1String("color-scheme"))
        return dataHome() + QStringLiteral("/color-schemes/") + id + QStringLiteral(".colors");
    return dataHome() + QStringLiteral("/icons/") + id;   // icons, cursors
}

// KDE's package tool installs these kinds; the others are copied.
QString packageType(const QString &kind)
{
    if (kind == QLatin1String("global-theme"))
        return QStringLiteral("Plasma/LookAndFeel");
    if (kind == QLatin1String("plasma-style"))
        return QStringLiteral("Plasma/Theme");
    if (kind == QLatin1String("kwin-script"))
        return QStringLiteral("KWin/Script");
    return {};
}

bool copyTree(const QString &from, const QString &to)
{
    const QFileInfo src(from);
    if (src.isFile()) {
        QDir().mkpath(QFileInfo(to).absolutePath());
        QFile::remove(to);
        return QFile::copy(from, to);
    }
    if (!src.isDir())
        return false;
    QDir(to).removeRecursively();
    QDirIterator it(from, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    QDir().mkpath(to);
    while (it.hasNext()) {
        const QString path = it.next();
        if (it.fileInfo().isSymLink())
            continue;   // nothing that points outside the package
        const QString target = to + path.mid(from.size());
        const bool ok = it.fileInfo().isDir() ? QDir().mkpath(target)
                                              : QDir().mkpath(QFileInfo(target).absolutePath()) && QFile::copy(path, target);
        if (!ok)
            return false;
    }
    return true;
}

bool installPart(const QString &kind, const QString &id, const QString &from)
{
    const QString type = packageType(kind);
    if (type.isEmpty())
        return copyTree(from, homePath(kind, id));
    const bool there = QFileInfo::exists(homePath(kind, id));
    return QProcess::execute(QStringLiteral("kpackagetool6"),
                             {QStringLiteral("--type"), type, there ? QStringLiteral("--upgrade") : QStringLiteral("--install"), from}) == 0;
}

void removePart(const QString &kind, const QString &id)
{
    const QString type = packageType(kind);
    if (!type.isEmpty() && QProcess::execute(QStringLiteral("kpackagetool6"), {QStringLiteral("--type"), type, QStringLiteral("--remove"), id}) == 0)
        return;
    const QFileInfo f(homePath(kind, id));
    f.isDir() ? void(QDir(f.filePath()).removeRecursively()) : void(QFile::remove(f.filePath()));
}

void reconfigureKWin()
{
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")));
}

// The look as the Hub sent it, checked; empty when anything in it isn't safe.
QVariantMap checkedLook(const QJsonObject &o)
{
    const QString id = o.value("id").toString(), title = o.value("title").toString().trimmed();
    if (!kIdRx.match(id).hasMatch() || title.isEmpty() || title.size() > 80)
        return {};
    QVariantList files, parts, settings;
    QStringList names;
    for (const QJsonValue &v : o.value("files").toArray()) {
        const QJsonObject f = v.toObject();
        const QUrl url(f.value("url").toString());
        const QString name = f.value("name").toString(), sha = f.value("sha256").toString();
        if (!kIdRx.match(name).hasMatch() || !kShaRx.match(sha).hasMatch() || url.scheme() != QLatin1String("https") || url.host().isEmpty())
            return {};
        names << name;
        files << item({{"name", name}, {"url", url.toString()}, {"sha256", sha}});
    }
    for (const QJsonValue &v : o.value("parts").toArray()) {
        const QJsonObject p = v.toObject();
        const QString kind = p.value("kind").toString(), pid = p.value("id").toString(), path = p.value("path").toString();
        const QString name = p.value("name").toString().trimmed();
        if (!kPartKinds.contains(kind) || !kIdRx.match(pid).hasMatch() || !names.contains(p.value("file").toString())
            || !kPathRx.match(path).hasMatch() || path.split(QLatin1Char('/')).contains(QStringLiteral("..")) || name.isEmpty() || name.size() > 80)
            return {};
        parts << item({{"kind", kind}, {"id", pid}, {"file", p.value("file").toString()}, {"path", path}, {"name", name}});
    }
    for (const QJsonValue &v : o.value("settings").toArray()) {
        const QJsonObject s = v.toObject();
        const QString file = s.value("file").toString(), group = s.value("group").toString(), key = s.value("key").toString();
        const QString value = s.value("value").toString();
        if (!kSettingsFiles.contains(file) || !kLineRx.match(group).hasMatch() || !kLineRx.match(key).hasMatch()
            || !kLineRx.match(value).hasMatch())
            return {};
        settings << item({{"file", file}, {"group", group}, {"key", key}, {"value", value}, {"title", s.value("title").toString().left(120)}});
    }
    if (files.isEmpty() || files.size() > 10 || parts.isEmpty() || parts.size() > 20 || settings.size() > 30)
        return {};
    return item({{"id", id}, {"title", title}, {"summary", o.value("summary").toString().left(300)},
                 {"files", files}, {"parts", parts}, {"settings", settings}});
}

// The command that makes a part the one in use, if it has one.
QStringList applyCommand(const QString &kind, const QString &id)
{
    if (kind == QLatin1String("global-theme"))
        return {QStringLiteral("plasma-apply-lookandfeel"), QStringLiteral("--apply"), id};
    if (kind == QLatin1String("plasma-style"))
        return {QStringLiteral("plasma-apply-desktoptheme"), id};
    if (kind == QLatin1String("color-scheme"))
        return {QStringLiteral("plasma-apply-colorscheme"), id};
    if (kind == QLatin1String("cursors"))
        return {QStringLiteral("plasma-apply-cursortheme"), id};
    if (kind == QLatin1String("icons"))
        return {QStringLiteral("/usr/lib/plasma-changeicons"), id};
    return {};
}

} // namespace

// ───────────────────────────────────────────────────────────────────────── the look

QVariantMap AppCenterEngine::look() const
{
    const QJsonObject state = readState();
    if (state.value("id").toString().isEmpty())
        return {};
    return item({{"id", state.value("id").toString()}, {"title", state.value("title").toString()}});
}

void AppCenterEngine::undoLook()
{
    const QJsonObject state = readState();
    if (m_demo || state.isEmpty())
        return;
    QHash<QString, QString> before;
    for (const QJsonValue &u : state.value("undo").toArray())
        before.insert(u.toObject().value("group").toString() + QLatin1Char('/') + u.toObject().value("key").toString(),
                      u.toObject().value("value").toString());
    const auto was = [&](const QString &groupKey, const QString &fallback) {
        const QString v = before.value(groupKey);
        return v.isEmpty() ? fallback : v;
    };
    Job job;
    job.kind = QStringLiteral("look");
    job.title = tr("Putting your earlier look back");
    job.done = tr("Your earlier look is back.");
    job.failed = tr("Your earlier look could not be put back completely.");
    auto run = [&](const QStringList &command) {
        Step s;
        s.title = job.title;
        s.program = command.first();
        s.args = command.mid(1);
        job.steps << s;
    };
    // KDE's own tools first (the look before, or Breeze, KDE's default), then every setting
    // exactly as it was.
    run({QStringLiteral("plasma-apply-lookandfeel"), QStringLiteral("--apply"), was(QStringLiteral("KDE/LookAndFeelPackage"), QStringLiteral("org.kde.breeze.desktop"))});
    run({QStringLiteral("plasma-apply-colorscheme"), was(QStringLiteral("General/ColorScheme"), QStringLiteral("BreezeLight"))});
    run({QStringLiteral("plasma-apply-desktoptheme"), was(QStringLiteral("Theme/name"), QStringLiteral("default"))});
    run({QStringLiteral("plasma-apply-cursortheme"), was(QStringLiteral("Mouse/cursorTheme"), QStringLiteral("breeze_cursors"))});
    run({QStringLiteral("/usr/lib/plasma-changeicons"), was(QStringLiteral("Icons/Theme"), QStringLiteral("breeze"))});
    Step last;
    last.title = job.title;
    last.action = [state, this] {
        bool ok = true;
        for (const QJsonValue &v : state.value("undo").toArray()) {
            const QJsonObject u = v.toObject();
            ok &= writeKey({u.value("file").toString(), u.value("group").toString(), u.value("key").toString()}, u.value("value").toString());
        }
        for (const QJsonValue &v : state.value("added").toArray())
            removePart(v.toObject().value("kind").toString(), v.toObject().value("id").toString());
        // An Asima UI look changed the panels: the ones from before come back.
        const QString saved = state.value("layout").toString();
        if (!saved.isEmpty()) {
            const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
            for (const QString &f : kLayoutFiles) {
                QFile::remove(config + QLatin1Char('/') + f);
                if (QFileInfo::exists(saved + QLatin1Char('/') + f))
                    ok &= QFile::copy(saved + QLatin1Char('/') + f, config + QLatin1Char('/') + f);
            }
            QDir(saved).removeRecursively();
            QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("restart"), QStringLiteral("plasma-plasmashell.service")});
        }
        reconfigureKWin();
        QFile::remove(stateFile());
        emit lookChanged();
        return ok;
    };
    job.steps << last;
    enqueue(job);
}

QVariantList AppCenterEngine::asimaLooks() const
{
    const QString current = readState().value("id").toString();
    QVariantList out;
    for (const AsimaLook &l : asimaLookList()) {
        const QString id = QString::fromLatin1(l.id);
        out << item({{"id", id}, {"title", tr(l.title)}, {"summary", tr(l.summary)}, {"credit", QString::fromLatin1(l.credit)},
                     {"accent", QString::fromLatin1(l.accent)}, {"dark", l.dark}, {"panel", QString::fromLatin1(l.panel)},
                     {"preview", m_lookPreviews.value(id)}, {"applied", current == QStringLiteral("asima-") + id}});
    }
    return out;
}

// The store's own pictures of the three themes (cached for a day): the Design page shows them.
void AppCenterEngine::loadAsimaLookPreviews()
{
    if (m_demo)
        return;
    for (const AsimaLook &l : asimaLookList()) {
        const QString id = QString::fromLatin1(l.id);
        getJson(QStringLiteral("https://api.kde-look.org/ocs/v1/content/data/%1?format=json").arg(QLatin1String(l.store)), 24,
                [this, id](const QJsonDocument &d, bool) {
                    const QJsonObject e = d.object().value("data").toArray().first().toObject();
                    const QString pic = e.value("previewpic1").toString();
                    if (QUrl(pic).scheme() == QLatin1String("https") && m_lookPreviews.value(id) != pic) {
                        m_lookPreviews.insert(id, pic);
                        emit lookChanged();
                    }
                });
    }
}

void AppCenterEngine::applyAsimaLook(const QString &id)
{
    const auto &looks = asimaLookList();
    const auto it = std::find_if(looks.begin(), looks.end(), [&](const AsimaLook &l) { return id == QLatin1String(l.id); });
    if (it == looks.end())
        return;
    const AsimaLook look = *it;
    if (m_demo) {
        QJsonObject state{{"id", QStringLiteral("asima-") + id}, {"title", tr(look.title)}};
        writeState(state);
        emit lookChanged();
        return emit toast(tr("%1 is applied.").arg(tr(look.title)), QStringLiteral("ok"));
    }
    emit toast(tr("Getting %1 from the KDE Store…").arg(QString::fromLatin1(look.credit)), QStringLiteral("info"));
    // The theme's current file in the store (its address changes with every new version).
    getJson(QStringLiteral("https://api.kde-look.org/ocs/v1/content/data/%1?format=json").arg(QLatin1String(look.store)), 0,
            [this, look, id](const QJsonDocument &d, bool ok) {
        const QJsonObject e = d.object().value("data").toArray().first().toObject();
        const QString url = e.value("downloadlink1").toString(), name = e.value("downloadname1").toString();
        const QString md5 = e.value("downloadmd5sum1").toString().toLower();
        static const QRegularExpression safeName(QStringLiteral("^[A-Za-z0-9._+-]{1,120}\\.(tar\\.(gz|xz|bz2|zst)|zip)$"));
        if (!ok || QUrl(url).scheme() != QLatin1String("https") || !safeName.match(name).hasMatch())
            return emit toast(tr("The KDE Store didn't answer: %1 can't be applied now. Try again later.").arg(tr(look.title)), QStringLiteral("error"));
        const QString archive = workDir() + QLatin1Char('/') + name;
        const QString package = QString::fromLatin1(look.package);
        Job job;
        job.kind = QStringLiteral("look");
        job.title = tr("Applying %1").arg(tr(look.title));
        job.done = tr("%1 is applied (%2, from the KDE Store). Undo in Setup Asima → Design puts your earlier look back.")
                       .arg(tr(look.title), QString::fromLatin1(look.credit));
        job.failed = tr("%1 could not be applied completely.").arg(tr(look.title));
        // First what Undo needs: every setting as it is now, and the panels. Kept from before the
        // first look only: going from one Asima UI look to another, Undo still goes back to yours.
        Step keep;
        keep.title = job.title;
        keep.action = [this, look, id] {
            QJsonObject state = readState();
            QJsonArray undo = state.value("undo").toArray();
            QSet<QString> known;
            for (const QJsonValue &u : undo)
                known.insert(u.toObject().value("file").toString() + QLatin1Char('/') + u.toObject().value("group").toString()
                             + QLatin1Char('/') + u.toObject().value("key").toString());
            for (const Key &k : kLookKeys) {
                const QString key = k.file + QLatin1Char('/') + k.group + QLatin1Char('/') + k.key;
                if (known.contains(key))
                    continue;
                known.insert(key);
                undo.append(QJsonObject{{"file", k.file}, {"group", k.group}, {"key", k.key}, {"value", readKey(k)}});
            }
            if (state.value("layout").toString().isEmpty()) {
                const QString saved = dataHome() + QStringLiteral("/asimaos-appcenter/look-layout");
                const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
                QDir(saved).removeRecursively();
                QDir().mkpath(saved);
                for (const QString &f : kLayoutFiles)
                    if (QFileInfo::exists(config + QLatin1Char('/') + f) && !QFile::copy(config + QLatin1Char('/') + f, saved + QLatin1Char('/') + f))
                        return false;
                state.insert("layout", saved);
            }
            state.insert("id", QStringLiteral("asima-") + id);
            state.insert("title", tr(look.title));
            state.insert("undo", undo);
            return writeState(state);
        };
        job.steps << keep;
        // The wallpapers there now: the theme's own is the one its install adds.
        auto wallpapersBefore = std::make_shared<QStringList>();
        Step note;
        note.title = job.title;
        note.action = [wallpapersBefore] {
            *wallpapersBefore = QDir(dataHome() + QStringLiteral("/wallpapers")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            return true;
        };
        job.steps << note;
        // The theme from the store, as the store states its file (an MD5 sum: against a broken download).
        Step get;
        get.title = tr("Downloading %1").arg(QString::fromLatin1(look.credit));
        get.url = url;
        get.path = archive;
        job.steps << get;
        Step check;
        check.title = get.title;
        check.action = [archive, md5] {
            if (md5.isEmpty())
                return true;
            QFile f(archive);
            QCryptographicHash h(QCryptographicHash::Md5);
            return f.open(QIODevice::ReadOnly) && h.addData(&f) && QString::fromLatin1(h.result().toHex()) == md5;
        };
        job.steps << check;
        // KDE's own installer: the global theme into this person's home, and through KNewStuff the
        // parts it names; then the theme with its panel layout.
        Step install;
        install.title = tr("Installing %1").arg(QString::fromLatin1(look.credit));
        install.program = QStringLiteral("kpackagetool6");
        install.args = {QStringLiteral("--type"), QStringLiteral("Plasma/LookAndFeel"),
                        QFileInfo::exists(homePath(QStringLiteral("global-theme"), package)) ? QStringLiteral("--upgrade") : QStringLiteral("--install"),
                        archive};
        job.steps << install;
        Step apply;
        apply.title = job.title;
        apply.program = QStringLiteral("plasma-apply-lookandfeel");
        apply.args = {QStringLiteral("--apply"), package};
        job.steps << apply;
        // Asima UI's own parts: the theme's wallpaper, the look's panels, its window settings.
        Step parts;
        parts.title = tr("Applying %1's panels and settings").arg(tr(look.title));
        parts.action = [this, look, archive, wallpapersBefore] {
            QFile::remove(archive);
            const QString walls = dataHome() + QStringLiteral("/wallpapers");
            const QString theme = QString::fromLatin1(look.package).section(QLatin1Char('.'), -1).toLower();
            QString wallpaper;
            for (const QString &w : QDir(walls).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                if (wallpapersBefore->contains(w))
                    continue;
                if (wallpaper.isEmpty() || w.toLower().contains(theme))
                    wallpaper = walls + QLatin1Char('/') + w;
            }
            if (!wallpaper.isEmpty())
                QProcess::execute(QStringLiteral("plasma-apply-wallpaperimage"), {wallpaper});
            QDBusMessage script = QDBusMessage::createMethodCall(QStringLiteral("org.kde.plasmashell"), QStringLiteral("/PlasmaShell"),
                                                                 QStringLiteral("org.kde.PlasmaShell"), QStringLiteral("evaluateScript"));
            script << panelScript(QString::fromLatin1(look.panel));
            const QDBusMessage answer = QDBusConnection::sessionBus().call(script, QDBus::Block, 30000);
            bool ok = answer.type() != QDBusMessage::ErrorMessage;
            for (const auto &s : look.settings)
                ok &= writeKey(s.first, s.second);
            reconfigureKWin();
            emit lookChanged();
            return ok;
        };
        job.steps << parts;
        enqueue(job);
    });
}
