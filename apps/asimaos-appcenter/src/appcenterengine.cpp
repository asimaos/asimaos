#include "appcenterengine.h"
#include "serviceclient.h"
#include "snapd.h"
#include "devtools.h"
#include "desktop.h"
#include "util.h"

#include <QCryptographicHash>

#include <csignal>
#include <sys/types.h>
#include <unistd.h>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>


#include <algorithm>
#include <memory>

#include <unistd.h>

using Util::item;

namespace {

// Every online address App Center uses (Stable 1.12). These ship with the version and change only
// with an update (a reset brings them back); the person may add another address for any of them,
// tried when the shipped one doesn't answer (Sources page).
struct Catalogue {
    const char *id, *title, *url;
};
const Catalogue kCatalogues[] = {
    {"flathub", QT_TRANSLATE_NOOP("AppCenterEngine", "Flathub's catalogue"), "https://flathub.org/api/v2"},
    {"appimage", QT_TRANSLATE_NOOP("AppCenterEngine", "AppImage catalogue (AppImageHub)"), "https://appimage.github.io"},
    {"github", QT_TRANSLATE_NOOP("AppCenterEngine", "GitHub (AppImage releases and their updates)"), "https://api.github.com"},
    {"fdroid", QT_TRANSLATE_NOOP("AppCenterEngine", "F-Droid (Android apps)"), "https://f-droid.org"},
    {"fdroid-search", QT_TRANSLATE_NOOP("AppCenterEngine", "F-Droid's search"), "https://search.f-droid.org"},
    {"ratings", QT_TRANSLATE_NOOP("AppCenterEngine", "App ratings (ODRS)"), "https://odrs.gnome.org"},
    {"pypi", QT_TRANSLATE_NOOP("AppCenterEngine", "Python packages (PyPI)"), "https://pypi.org"},
    {"npm", QT_TRANSLATE_NOOP("AppCenterEngine", "Node packages (npm)"), "https://registry.npmjs.org"},
    {"crates", QT_TRANSLATE_NOOP("AppCenterEngine", "Rust packages (crates.io)"), "https://crates.io"},
    {"anaconda", QT_TRANSLATE_NOOP("AppCenterEngine", "Conda packages (Anaconda)"), "https://api.anaconda.org"},
    {"homebrew", QT_TRANSLATE_NOOP("AppCenterEngine", "Homebrew formulae"), "https://formulae.brew.sh"},
    {"homebrew-git", QT_TRANSLATE_NOOP("AppCenterEngine", "Homebrew itself (its Git repository)"), "https://github.com/Homebrew/brew"},
    {"rust", QT_TRANSLATE_NOOP("AppCenterEngine", "Rust's installer (rustup)"), "https://static.rust-lang.org"},
    {"nodejs", QT_TRANSLATE_NOOP("AppCenterEngine", "Node.js downloads"), "https://nodejs.org"},
    {"go", QT_TRANSLATE_NOOP("AppCenterEngine", "Go downloads"), "https://go.dev"},
    {"miniforge", QT_TRANSLATE_NOOP("AppCenterEngine", "Miniforge (Conda)"), "https://github.com/conda-forge/miniforge"},
    {"junest", QT_TRANSLATE_NOOP("AppCenterEngine", "JuNest"), "https://github.com/fsquillace/junest.git"},
    // Asima Hub, the online app, is never preinstalled: Asima Setup owns the "Get Asima Hub"
    // offer and downloads it through this engine's Asima Hub source, whose address can change.
    {"asimahub", QT_TRANSLATE_NOOP("AppCenterEngine", "Asima Hub's download"),
     "https://github.com/asimaos/asimaos-hub/releases/latest/download/AsimaHub-x86_64.flatpak"},
};

// The address this version ships.
QString src(const char *id)
{
    return AppCenterEngine::catalogue(QString::fromLatin1(id));
}

// The other address for the catalogue `url` belongs to, with the rest of `url` kept: the person's
// added one after this version's, or this version's after the person's when they put theirs first
// (Sources: "Use mine first"); "" when there is no other.
QString alternative(const QString &url)
{
    for (const Catalogue &c : kCatalogues) {
        const QString shipped = QString::fromLatin1(c.url);
        const QString added = QSettings().value(QStringLiteral("Catalogues/") + QLatin1String(c.id)).toString();
        if (added.isEmpty())
            continue;
        if (url.startsWith(added))
            return QSettings().value(QStringLiteral("CataloguesFirst/") + QLatin1String(c.id)).toBool() ? shipped + url.mid(added.size()) : QString();
        if (url.startsWith(shipped))
            return added + url.mid(shipped.size());
    }
    return {};
}
// Windows programs and games run in Faugus Launcher (Flathub: Proton through UMU; D69, instead of
// Bottles). It is set up in Asima Setup; App Center runs a program file in it and lists its games.
const QString kFaugus = QStringLiteral("io.github.Faugus.faugus-launcher");
const QString kWaydroidConfig = QStringLiteral("/var/lib/waydroid/waydroid.cfg");
const QString kBrew = QStringLiteral("/home/linuxbrew/.linuxbrew/bin/brew");

QString home() { return QDir::homePath(); }
QString share() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation); }
QString tools() { return DevTools::toolsDir(); }
QString appsDir() { return home() + QStringLiteral("/Applications"); }
QString menuDir() { return share() + QStringLiteral("/applications"); }

// Each kind's program (apps/common/devtools.h: one list for App Center and Asima Setup).
QString program(const QString &kind) { return DevTools::program(kind); }

// The environment for the tools installed in the home folder (PATH; Node's global folder).
QProcessEnvironment toolEnv()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QStringList dirs{home() + QStringLiteral("/.local/bin"), home() + QStringLiteral("/.cargo/bin"),
                           tools() + QStringLiteral("/go/bin"), home() + QStringLiteral("/go/bin"),
                           tools() + QStringLiteral("/node/bin"), QStringLiteral("/home/linuxbrew/.linuxbrew/bin"),
                           home() + QStringLiteral("/miniforge3/bin")};
    env.insert(QStringLiteral("PATH"), dirs.join(QLatin1Char(':')) + QLatin1Char(':') + env.value(QStringLiteral("PATH")));
    env.insert(QStringLiteral("HOMEBREW_NO_ANALYTICS"), QStringLiteral("1"));
    return env;
}

// Runs a program as you and hands its output over when it ends (`ok`: exit code 0).
void runAsync(QObject *ctx, const QString &prog, const QStringList &args, std::function<void(const QString &, bool)> done)
{
    if (prog.isEmpty())
        return done(QString(), false);
    auto *p = new QProcess(ctx);
    p->setProcessEnvironment(toolEnv());
    QObject::connect(p, &QProcess::finished, ctx, [p, done](int code, QProcess::ExitStatus status) {
        done(QString::fromUtf8(p->readAllStandardOutput()), status == QProcess::NormalExit && code == 0);
        p->deleteLater();
    });
    QObject::connect(p, &QProcess::errorOccurred, ctx, [p, done](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            done(QString(), false);
            p->deleteLater();
        }
    });
    p->start(prog, args);
}

QVariantMap appItem(const QString &kind, const QString &id, const QString &name, const QString &summary,
                    const QString &icon = QString(), const QString &version = QString())
{
    return item({{"kind", kind}, {"id", id}, {"name", name.isEmpty() ? id : name}, {"summary", summary},
                 {"icon", icon}, {"version", version}, {"installed", false}});
}

// A name for files and menu entries: small letters, digits and dashes.
QString slug(const QString &name)
{
    QString s = name.toLower();
    s.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("-"));
    return s.mid(0, 60).remove(QRegularExpression(QStringLiteral("^-+|-+$")));
}

bool validName(const QString &n)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9@][A-Za-z0-9._+/@-]{0,199}$"));
    return re.match(n).hasMatch() && !n.contains(QLatin1String(".."));
}

// An AppImage's menu entry that Asima App Center wrote: its keys.
QHash<QString, QString> desktopKeys(const QString &file)
{
    QHash<QString, QString> keys;
    QFile f(file);
    if (f.open(QIODevice::ReadOnly))
        for (const QString &line : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n')))
            if (const qsizetype eq = line.indexOf(QLatin1Char('=')); eq > 0 && !keys.contains(line.left(eq)))
                keys.insert(line.left(eq), line.mid(eq + 1));
    return keys;
}

// The update information an AppImage carries in its ELF section `.upd_info` (AppImage type 2),
// as GearLever reads it: "gh-releases-zsync|USER|REPO|latest|PATTERN.zsync" or "zsync|URL". Read
// here without other tools; empty when there is none.
QString appImageUpdateInfo(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QByteArray h = f.read(64);
    if (h.size() < 64 || !h.startsWith("\x7f" "ELF") || h.at(4) != 2 || h.at(5) != 1)   // 64-bit, little-endian
        return {};
    const auto le = [](const QByteArray &b, qsizetype at, int bytes) {
        quint64 v = 0;
        for (int i = bytes - 1; i >= 0; --i)
            v = v << 8 | uchar(b.at(at + i));
        return v;
    };
    const quint64 shoff = le(h, 0x28, 8);
    const int entry = int(le(h, 0x3A, 2)), count = int(le(h, 0x3C, 2)), names = int(le(h, 0x3E, 2));
    if (entry != 64 || count == 0 || count > 512 || names >= count || !f.seek(qint64(shoff)))
        return {};
    const QByteArray sh = f.read(qint64(count) * 64);
    if (sh.size() != qsizetype(count) * 64)
        return {};
    const quint64 strOff = le(sh, names * 64 + 0x18, 8), strSize = le(sh, names * 64 + 0x20, 8);
    if (strSize == 0 || strSize > 65536 || !f.seek(qint64(strOff)))
        return {};
    const QByteArray table = f.read(qint64(strSize));
    for (int i = 0; i < count; ++i) {
        const quint64 name = le(sh, i * 64, 4);
        if (name >= quint64(table.size()) || qstrcmp(table.constData() + name, ".upd_info") != 0)
            continue;
        const quint64 off = le(sh, i * 64 + 0x18, 8), size = le(sh, i * 64 + 0x20, 8);
        if (size == 0 || size > 4096 || !f.seek(qint64(off)))
            return {};
        return QString::fromUtf8(f.read(qint64(size))).section(QChar(0), 0, 0).trimmed();
    }
    return {};
}

} // namespace

// ───────────────────────────────────────────────────────────────────────── kinds and tabs

QVariantList AppCenterEngine::purposes() const
{
    return {
        item({{"id", "all"}, {"title", tr("Explore")}, {"icon", "starred"}}),
        item({{"id", "games"}, {"title", tr("Games")}, {"icon", "applications-games-symbolic"}}),
        item({{"id", "graphics"}, {"title", tr("Graphics & photos")}, {"icon", "applications-graphics-symbolic"}}),
        item({{"id", "media"}, {"title", tr("Audio & video")}, {"icon", "applications-multimedia-symbolic"}}),
        item({{"id", "office"}, {"title", tr("Office")}, {"icon", "applications-office-symbolic"}}),
        item({{"id", "internet"}, {"title", tr("Internet & chat")}, {"icon", "applications-internet-symbolic"}}),
        item({{"id", "development"}, {"title", tr("Development")}, {"icon", "applications-development-symbolic"}}),
        item({{"id", "education"}, {"title", tr("Education & science")}, {"icon", "applications-education-symbolic"}}),
        item({{"id", "system"}, {"title", tr("System & tools")}, {"icon", "applications-utilities-symbolic"}}),
    };
}

static const QStringList kAllKinds{QStringLiteral("flatpak"), QStringLiteral("snap"), QStringLiteral("appimage"),
                                   QStringLiteral("android"), QStringLiteral("windows"), QStringLiteral("containers"),
                                   QStringLiteral("nix"), QStringLiteral("homebrew"), QStringLiteral("python"),
                                   QStringLiteral("node"), QStringLiteral("rust"), QStringLiteral("go"), QStringLiteral("conda")};

// Whether this edition can have the kind at all: Android apps need Waydroid in the system image
// (both editions have it in the system image).
static bool available(const QString &kind)
{
    return kind != QLatin1String("android") || Util::has(QStringLiteral("waydroid"));
}

QVariantMap AppCenterEngine::rowFor(const QString &kind) const
{
    static const QHash<QString, QPair<const char *, const char *>> info{
        {QStringLiteral("flatpak"), {QT_TR_NOOP("Flatpak"), QT_TR_NOOP("Sandboxed apps from Flathub, for everyone on this computer")}},
        {QStringLiteral("snap"), {QT_TR_NOOP("Snap"), QT_TR_NOOP("Apps from the Snap Store")}},
        {QStringLiteral("appimage"), {QT_TR_NOOP("AppImage"), QT_TR_NOOP("One file per app, kept in your Applications folder")}},
        {QStringLiteral("android"), {QT_TR_NOOP("Android"), QT_TR_NOOP("Free Android apps from F-Droid, in Waydroid")}},
        {QStringLiteral("windows"), {QT_TR_NOOP("Windows"), QT_TR_NOOP("Windows programs and games in Faugus Launcher (Proton)")}},
        {QStringLiteral("containers"), {QT_TR_NOOP("Containers"), QT_TR_NOOP("Other Linux systems' programs, in Distrobox, Toolbx or JuNest")}},
        {QStringLiteral("nix"), {QT_TR_NOOP("Nix"), QT_TR_NOOP("Programs from Nixpkgs, in your own Nix profile")}},
        {QStringLiteral("homebrew"), {QT_TR_NOOP("Homebrew"), QT_TR_NOOP("Command-line programs from Homebrew")}},
        {QStringLiteral("python"), {QT_TR_NOOP("Python"), QT_TR_NOOP("Python tools from PyPI, each in its own environment (pipx)")}},
        {QStringLiteral("node"), {QT_TR_NOOP("Node.js"), QT_TR_NOOP("Command-line tools from npm")}},
        {QStringLiteral("rust"), {QT_TR_NOOP("Rust"), QT_TR_NOOP("Programs from crates.io, built with cargo")}},
        {QStringLiteral("go"), {QT_TR_NOOP("Go"), QT_TR_NOOP("Go programs, installed with go install")}},
        {QStringLiteral("conda"), {QT_TR_NOOP("Conda"), QT_TR_NOOP("Environments from conda-forge, for data science")}},
    };
    static const QHash<QString, QString> icons{
        {QStringLiteral("flatpak"), QStringLiteral("application-vnd.flatpak.ref")}, {QStringLiteral("snap"), QStringLiteral("application-vnd.snap")},
        {QStringLiteral("appimage"), QStringLiteral("application-x-iso9660-appimage")}, {QStringLiteral("android"), QStringLiteral("smartphone")},
        {QStringLiteral("windows"), QStringLiteral("wine-symbolic")}, {QStringLiteral("containers"), QStringLiteral("virtual-desktops")},
        {QStringLiteral("nix"), QStringLiteral("package")}, {QStringLiteral("homebrew"), QStringLiteral("package-x-generic")},
        {QStringLiteral("python"), QStringLiteral("text-x-python")}, {QStringLiteral("node"), QStringLiteral("application-javascript")},
        {QStringLiteral("rust"), QStringLiteral("text-x-rust")}, {QStringLiteral("go"), QStringLiteral("text-x-go")},
        {QStringLiteral("conda"), QStringLiteral("office-chart-line")},
    };
    const auto i = info.value(kind);
    return item({{"kind", kind}, {"title", tr(i.first)}, {"subtitle", tr(i.second)}, {"icon", icons.value(kind)},
                 {"state", "loading"}, {"message", QString()}, {"items", QVariantList{}}});
}

QVariantList AppCenterEngine::kinds() const
{
    QVariantList out;
    for (const QString &k : kAllKinds) {
        const QVariantMap r = rowFor(k);
        const bool here = m_demo || available(k);
        out << item({{"id", k}, {"title", r.value("title")}, {"icon", r.value("icon")}, {"ready", ready(k)}, {"available", here},
                     {"needsSetup", here && k != QLatin1String("snap") && !ready(k)}});
    }
    return out;
}

QStringList AppCenterEngine::kindsFor(const QString &purpose) const
{
    const QStringList stores{QStringLiteral("flatpak"), QStringLiteral("snap"), QStringLiteral("appimage")};
    if (purpose == QLatin1String("all"))
        return kAllKinds;
    if (purpose == QLatin1String("games"))
        return stores + QStringList{QStringLiteral("windows"), QStringLiteral("android")};
    if (purpose == QLatin1String("development"))
        return stores + QStringList{QStringLiteral("containers"), QStringLiteral("nix"), QStringLiteral("homebrew"), QStringLiteral("python"),
                                    QStringLiteral("node"), QStringLiteral("rust"), QStringLiteral("go"), QStringLiteral("conda")};
    if (purpose == QLatin1String("system"))
        return stores + QStringList{QStringLiteral("containers")};
    return stores;
}

// ───────────────────────────────────────────────────────────────────────── sources

static QStringList hiddenSources()
{
    return QSettings().value(QStringLiteral("hiddenSources")).toStringList();
}

QStringList AppCenterEngine::shown(const QStringList &kinds) const
{
    const QStringList hidden = hiddenSources();
    QStringList out;
    for (const QString &k : kinds)
        if (!hidden.contains(k) && (m_demo || available(k)))
            out << k;
    return out;
}

QVariantList AppCenterEngine::sources() const
{
    static const QHash<QString, const char *> catalogue{
        {QStringLiteral("flatpak"), QT_TR_NOOP("Flathub")}, {QStringLiteral("snap"), QT_TR_NOOP("Snap Store")},
        {QStringLiteral("appimage"), QT_TR_NOOP("AppImageHub")}, {QStringLiteral("android"), QT_TR_NOOP("F-Droid")},
        {QStringLiteral("windows"), QT_TR_NOOP("Your own Windows programs, in Faugus Launcher")},
        {QStringLiteral("containers"), QT_TR_NOOP("Distrobox, Toolbx and JuNest")}, {QStringLiteral("nix"), QT_TR_NOOP("Nixpkgs")},
        {QStringLiteral("homebrew"), QT_TR_NOOP("Homebrew's formulae")}, {QStringLiteral("python"), QT_TR_NOOP("PyPI")},
        {QStringLiteral("node"), QT_TR_NOOP("npm")}, {QStringLiteral("rust"), QT_TR_NOOP("crates.io")},
        {QStringLiteral("go"), QT_TR_NOOP("Go modules")}, {QStringLiteral("conda"), QT_TR_NOOP("conda-forge")},
    };
    const QStringList hidden = hiddenSources();
    QVariantList out;
    for (const QString &k : kAllKinds) {
        if (!m_demo && !available(k))
            continue;
        const QVariantMap r = rowFor(k);
        out << item({{"kind", k}, {"title", r.value("title")}, {"icon", r.value("icon")}, {"source", tr(catalogue.value(k))},
                     {"detail", r.value("subtitle")}, {"enabled", !hidden.contains(k)}, {"ready", ready(k)},
                     {"needsSetup", k != QLatin1String("snap") && !ready(k)}});
    }
    return out;
}

void AppCenterEngine::setSourceEnabled(const QString &kind, bool on)
{
    QStringList hidden = hiddenSources();
    hidden.removeAll(kind);
    if (!on)
        hidden << kind;
    QSettings().setValue(QStringLiteral("hiddenSources"), hidden);
    emit sourcesChanged();
    loadRows();
}

// The address tried first: this version's, or the person's own when they put it first.
QString AppCenterEngine::catalogue(const QString &id)
{
    for (const Catalogue &c : kCatalogues)
        if (id == QLatin1String(c.id)) {
            const QSettings settings;
            const QString added = settings.value(QStringLiteral("Catalogues/") + id).toString();
            if (!added.isEmpty() && settings.value(QStringLiteral("CataloguesFirst/") + id).toBool())
                return added;
            return QString::fromLatin1(c.url);
        }
    return {};
}

QVariantList AppCenterEngine::catalogues() const
{
    QVariantList out;
    for (const Catalogue &c : kCatalogues) {
        out << item({{"id", c.id}, {"title", tr(c.title)}, {"url", c.url},
                     {"added", QSettings().value(QStringLiteral("Catalogues/") + QLatin1String(c.id)).toString()},
                     {"first", QSettings().value(QStringLiteral("CataloguesFirst/") + QLatin1String(c.id)).toBool()}});
    }
    return out;
}

void AppCenterEngine::setCatalogue(const QString &id, const QString &url)
{
    const QString clean = url.trimmed();
    QSettings settings;
    if (clean.isEmpty()) {
        settings.remove(QStringLiteral("Catalogues/") + id);
        settings.remove(QStringLiteral("CataloguesFirst/") + id);
    } else {
        if (!clean.startsWith(QLatin1String("https://")) || clean.contains(QLatin1Char(' ')))
            return emit toast(tr("An address must start with https://."), QStringLiteral("warn"));
        settings.setValue(QStringLiteral("Catalogues/") + id, clean.endsWith(QLatin1Char('/')) ? clean.chopped(1) : clean);
    }
    emit sourcesChanged();
    emit toast(clean.isEmpty() ? tr("Your address is removed; this version's stays.")
                               : tr("Saved: App Center tries it when this version's address doesn't answer."),
               QStringLiteral("ok"));
}

// The person's own address tried before this version's (or after it again).
void AppCenterEngine::setCatalogueFirst(const QString &id, bool first)
{
    QSettings settings;
    if (settings.value(QStringLiteral("Catalogues/") + id).toString().isEmpty())
        return;
    settings.setValue(QStringLiteral("CataloguesFirst/") + id, first);
    emit sourcesChanged();
    emit toast(first ? tr("Your address is tried first; this version's when yours doesn't answer.")
                     : tr("This version's address is tried first again; yours when it doesn't answer."),
               QStringLiteral("ok"));
}

void AppCenterEngine::refreshSources()
{
    m_remotes.clear();
    if (m_demo) {
        m_remotes << item({{"name", "flathub"}, {"title", "Flathub"}, {"url", "https://dl.flathub.org/repo/"}, {"installation", "system"}, {"enabled", true}})
                  << item({{"name", "flathub-beta"}, {"title", "Flathub beta"}, {"url", "https://dl.flathub.org/beta-repo/"}, {"installation", "user"}, {"enabled", false}});
    } else if (Util::has(QStringLiteral("flatpak"))) {
        // NAME TITLE URL OPTIONS, tab-separated; OPTIONS names the installation and "disabled".
        const QString out = Util::run(QStringLiteral("flatpak"), {QStringLiteral("remotes"), QStringLiteral("--show-disabled"),
                                                                  QStringLiteral("--columns=name,title,url,options")});
        for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = line.split(QLatin1Char('\t'));
            if (f.size() < 4)
                continue;
            const QString options = f.at(3);
            m_remotes << item({{"name", f.at(0).trimmed()}, {"title", f.at(1).trimmed().isEmpty() ? f.at(0).trimmed() : f.at(1).trimmed()},
                               {"url", f.at(2).trimmed()}, {"installation", options.contains(QLatin1String("user")) ? "user" : "system"},
                               {"enabled", !options.contains(QLatin1String("disabled"))}});
        }
    }
    emit sourcesChanged();
}

static bool validRemote(const QString &name)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.-]{0,63}$"));
    return re.match(name).hasMatch();
}

void AppCenterEngine::addRemote(const QString &name, const QString &url)
{
    const QUrl u(url.trimmed());
    if (!validRemote(name) || u.scheme() != QLatin1String("https") || u.host().isEmpty())
        return emit toast(tr("A source needs a short name (letters, digits, - and .) and an https:// address."), QStringLiteral("warn"));
    if (m_demo)
        return emit toast(tr("%1 is added.").arg(name), QStringLiteral("ok"));
    // A .flatpakrepo file describes the repository (its key included); else the address is the repository.
    QStringList args{QStringLiteral("remote-add"), QStringLiteral("--if-not-exists"), QStringLiteral("--system")};
    if (u.path().endsWith(QLatin1String(".flatpakrepo")))
        args << QStringLiteral("--from");
    args << name << u.toString();
    Step s;
    s.title = tr("Adding %1").arg(name);
    s.program = QStringLiteral("flatpak");
    s.args = args;
    enqueue(Job{QStringLiteral("flatpak"), tr("Adding the source %1").arg(name), tr("%1 is added: its apps appear in Flatpak's rows.").arg(name),
                tr("%1 could not be added.").arg(name), {s}});
}

void AppCenterEngine::removeRemote(const QString &name, const QString &installation)
{
    if (!validRemote(name))
        return;
    // Flathub comes with Asima OS: only an update changes it (Stable 1.12).
    if (name == QLatin1String("flathub") && installation == QLatin1String("system"))
        return;
    if (m_demo)
        return emit toast(tr("%1 is removed.").arg(name), QStringLiteral("ok"));
    Step s;
    s.title = tr("Removing %1").arg(name);
    s.program = QStringLiteral("flatpak");
    s.args = {QStringLiteral("remote-delete"), installation == QLatin1String("user") ? QStringLiteral("--user") : QStringLiteral("--system"), name};
    enqueue(Job{QStringLiteral("flatpak"), tr("Removing the source %1").arg(name), tr("%1 is removed.").arg(name),
                tr("%1 could not be removed (apps installed from it must be removed first).").arg(name), {s}});
}

void AppCenterEngine::setRemoteEnabled(const QString &name, const QString &installation, bool on)
{
    if (!validRemote(name))
        return;
    // Flathub comes with Asima OS: only an update changes it (Stable 1.12).
    if (name == QLatin1String("flathub") && installation == QLatin1String("system"))
        return;
    if (m_demo)
        return;
    Step s;
    s.title = on ? tr("Switching %1 on").arg(name) : tr("Switching %1 off").arg(name);
    s.program = QStringLiteral("flatpak");
    s.args = {QStringLiteral("remote-modify"), installation == QLatin1String("user") ? QStringLiteral("--user") : QStringLiteral("--system"),
              on ? QStringLiteral("--enable") : QStringLiteral("--disable"), name};
    enqueue(Job{QStringLiteral("flatpak"), s.title, on ? tr("%1 is on.").arg(name) : tr("%1 is off: no apps or updates come from it.").arg(name),
                tr("%1 could not be changed.").arg(name), {s}});
}

bool AppCenterEngine::ready(const QString &kind) const
{
    if (m_demo)
        return kind != QLatin1String("conda") && kind != QLatin1String("homebrew");
    if (kind == QLatin1String("flatpak"))
        return Util::has(QStringLiteral("flatpak"));
    if (kind == QLatin1String("snap"))
        return SnapdClient::available();
    if (kind == QLatin1String("appimage"))
        return true;
    if (kind == QLatin1String("android"))
        return QFileInfo::exists(kWaydroidConfig);
    if (kind == QLatin1String("windows"))
        return QDir(QStringLiteral("/var/lib/flatpak/app/") + kFaugus).exists()
               || QDir(share() + QStringLiteral("/flatpak/app/") + kFaugus).exists();
    return !program(kind).isEmpty();
}

AppCenterEngine::AppCenterEngine(bool demo, bool window, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
{
    m_updates = item({{"checking", false}, {"total", 0}, {"kinds", QVariantList{}}});
    if (m_demo) {
        loadRows();   // the open tab's sample rows; loadDemo() fills the rest with them
        refreshSources();
        return;
    }
    m_snapd = new SnapdClient(this);
    refreshInstalled();
    if (!window)
        return;   // the background check counts the updates itself
    loadRows();
    refreshSources();
    checkUpdates();
}

void AppCenterEngine::setPurpose(const QString &purpose)
{
    m_purpose = purpose;
    m_query.clear();
    loadRows();
}

void AppCenterEngine::search(const QString &text)
{
    m_query = text.trimmed();
    loadRows();
}

void AppCenterEngine::loadRows()
{
    ++m_generation;
    m_rows.clear();
    const QStringList kinds = shown(m_query.isEmpty() ? kindsFor(m_purpose) : kAllKinds);
    for (const QString &k : kinds)
        m_rows << rowFor(k);
    emit rowsChanged();
    if (m_demo) {
        loadDemo();
        return;
    }
    for (const QString &k : kinds) {
        // A kind that isn't set up says so; the development-only ones still list their apps from
        // their catalogues (set up in Asima Setup when one is installed).
        if (!ready(k) && !DevTools::devKinds().contains(k)) {
            setRow(k, {}, QStringLiteral("setup"));
            continue;
        }
        if (m_query.isEmpty())
            browse(k, m_purpose);
        else
            searchKind(k, m_query);
    }
}

void AppCenterEngine::setRow(const QString &kind, const QVariantList &items, const QString &state, const QString &message)
{
    for (QVariant &r : m_rows) {
        QVariantMap m = r.toMap();
        if (m.value("kind").toString() != kind)
            continue;
        QVariantList list = items;
        markInstalled(list);
        m.insert("items", list);
        m.insert("state", state == QLatin1String("ready") && list.isEmpty() ? QStringLiteral("empty") : state);
        m.insert("message", message);
        r = m;
    }
    emit rowsChanged();
}

void AppCenterEngine::markInstalled(QVariantList &items) const
{
    QHash<QString, bool> needsSetup;   // a kind not set up yet: set up in Asima Setup (D69)
    for (QVariant &v : items) {
        QVariantMap m = v.toMap();
        const QString kind = m.value("kind").toString();
        m.insert("installed", m_installedIds.value(kind).contains(m.value("id").toString()));
        if (!needsSetup.contains(kind))
            needsSetup.insert(kind, !m_demo && kind != QLatin1String("snap") && !ready(kind));
        m.insert("needsSetup", needsSetup.value(kind));
        v = m;
    }
}

// ───────────────────────────────────────────────────────────────────────── the catalogues

void AppCenterEngine::browse(const QString &kind, const QString &purpose)
{
    const int gen = m_generation;
    auto landed = [this, gen, kind](const QVariantList &items, const QString &state = QStringLiteral("ready"), const QString &msg = QString()) {
        if (gen == m_generation)
            setRow(kind, items, state, msg);
    };
    static const QHash<QString, QString> flathub{
        {QStringLiteral("games"), QStringLiteral("Game")},           {QStringLiteral("graphics"), QStringLiteral("Graphics")},
        {QStringLiteral("media"), QStringLiteral("AudioVideo")},     {QStringLiteral("office"), QStringLiteral("Office")},
        {QStringLiteral("internet"), QStringLiteral("Network")},     {QStringLiteral("development"), QStringLiteral("Development")},
        {QStringLiteral("education"), QStringLiteral("Education")},  {QStringLiteral("system"), QStringLiteral("Utility")},
    };
    static const QHash<QString, QString> snapSections{
        {QStringLiteral("all"), QStringLiteral("featured")},         {QStringLiteral("games"), QStringLiteral("games")},
        {QStringLiteral("graphics"), QStringLiteral("art-and-design")}, {QStringLiteral("media"), QStringLiteral("photo-and-video")},
        {QStringLiteral("office"), QStringLiteral("productivity")},  {QStringLiteral("internet"), QStringLiteral("social")},
        {QStringLiteral("development"), QStringLiteral("development")}, {QStringLiteral("education"), QStringLiteral("education")},
        {QStringLiteral("system"), QStringLiteral("utilities")},
    };
    if (kind == QLatin1String("flatpak")) {
        const QString url = purpose == QLatin1String("all")
            ? src("flathub") + QStringLiteral("/collection/popular?page=1&per_page=30")
            : src("flathub") + QStringLiteral("/collection/category/") + flathub.value(purpose) + QStringLiteral("?page=1&per_page=30");
        getJson(url, 12, [landed](const QJsonDocument &d, bool ok) {
            QVariantList items;
            for (const QJsonValue &h : d.object().value(QStringLiteral("hits")).toArray()) {
                const QJsonObject o = h.toObject();
                items << appItem(QStringLiteral("flatpak"), o.value(QStringLiteral("app_id")).toString(), o.value(QStringLiteral("name")).toString(),
                                 o.value(QStringLiteral("summary")).toString(), o.value(QStringLiteral("icon")).toString());
            }
            ok || !items.isEmpty() ? landed(items) : landed({}, QStringLiteral("error"), QObject::tr("Flathub can't be reached right now."));
        });
    } else if (kind == QLatin1String("snap")) {
        m_snapd->request(QStringLiteral("GET"), QStringLiteral("/v2/find?section=") + snapSections.value(purpose), {}, [landed](const QJsonObject &r) {
            QVariantList items;
            for (const QJsonValue &v : r.value(QStringLiteral("result")).toArray()) {
                const QJsonObject o = v.toObject();
                QString icon;
                for (const QJsonValue &m : o.value(QStringLiteral("media")).toArray())
                    if (m.toObject().value(QStringLiteral("type")).toString() == QLatin1String("icon"))
                        icon = m.toObject().value(QStringLiteral("url")).toString();
                QVariantMap it = appItem(QStringLiteral("snap"), o.value(QStringLiteral("name")).toString(), o.value(QStringLiteral("title")).toString(),
                                         o.value(QStringLiteral("summary")).toString(), icon, o.value(QStringLiteral("version")).toString());
                it.insert("classic", o.value(QStringLiteral("confinement")).toString() == QLatin1String("classic"));
                items << it;
            }
            r.isEmpty() ? landed({}, QStringLiteral("error"), QObject::tr("The Snap Store can't be reached right now.")) : landed(items.mid(0, 30));
        });
    } else if (kind == QLatin1String("appimage")) {
        static const QHash<QString, QString> cats{
            {QStringLiteral("games"), QStringLiteral("Game")},          {QStringLiteral("graphics"), QStringLiteral("Graphics")},
            {QStringLiteral("media"), QStringLiteral("AudioVideo")},    {QStringLiteral("office"), QStringLiteral("Office")},
            {QStringLiteral("internet"), QStringLiteral("Network")},    {QStringLiteral("development"), QStringLiteral("Development")},
            {QStringLiteral("education"), QStringLiteral("Education")}, {QStringLiteral("system"), QStringLiteral("Utility")},
        };
        const QString cat = cats.value(purpose);
        getJson(src("appimage") + QStringLiteral("/feed.json"), 24, [landed, cat](const QJsonDocument &d, bool) {
            QVariantList items;
            for (const QJsonValue &v : d.object().value(QStringLiteral("items")).toArray()) {
                const QJsonObject o = v.toObject();
                QString repo;
                for (const QJsonValue &l : o.value(QStringLiteral("links")).toArray())
                    if (l.toObject().value(QStringLiteral("type")).toString() == QLatin1String("GitHub"))
                        repo = l.toObject().value(QStringLiteral("url")).toString();
                // Only those whose file Asima App Center can fetch (from GitHub Releases).
                if (repo.isEmpty() || (!cat.isEmpty() && !o.value(QStringLiteral("categories")).toVariant().toStringList().contains(cat)))
                    continue;
                const QJsonArray icons = o.value(QStringLiteral("icons")).toArray();
                const QString icon = icons.isEmpty() ? QString() : icons.first().toString();
                QVariantMap it = appItem(QStringLiteral("appimage"), o.value(QStringLiteral("name")).toString(), o.value(QStringLiteral("name")).toString(),
                                         o.value(QStringLiteral("description")).toString().section(QLatin1Char('.'), 0, 0),
                                         icon.isEmpty() ? QString() : src("appimage") + QStringLiteral("/database/") + icon);
                it.insert("repo", repo);
                it.insert("categories", o.value(QStringLiteral("categories")).toVariant());
                items << it;
                if (items.size() >= 30)
                    break;
            }
            items.isEmpty() ? landed({}, QStringLiteral("error"), QObject::tr("AppImageHub can't be reached right now.")) : landed(items);
        });
    } else if (kind == QLatin1String("windows") && purpose == QLatin1String("games")) {
        // Game stores that run in Faugus Launcher or are on Flathub themselves.
        landed(installedItems(kind));
    } else {
        // Kinds without a catalogue to browse: what you have, and the search above for more.
        landed(installedItems(kind));
    }
}

void AppCenterEngine::searchKind(const QString &kind, const QString &text)
{
    const int gen = m_generation;
    auto landed = [this, gen, kind](const QVariantList &items, const QString &state = QStringLiteral("ready"), const QString &msg = QString()) {
        if (gen == m_generation)
            setRow(kind, items, state, msg);
    };
    const QString q = QString::fromUtf8(QUrl::toPercentEncoding(text));
    // Kinds that install by exact name: one card to install what was typed.
    auto byName = [&](const QString &summary) {
        return validName(text) ? QVariantList{appItem(kind, text, text, summary)} : QVariantList{};
    };
    if (kind == QLatin1String("flatpak")) {
        getJson(src("flathub") + QStringLiteral("/search"), 1, [landed](const QJsonDocument &d, bool) {
            QVariantList items;
            for (const QJsonValue &h : d.object().value(QStringLiteral("hits")).toArray()) {
                const QJsonObject o = h.toObject();
                items << appItem(QStringLiteral("flatpak"), o.value(QStringLiteral("app_id")).toString(), o.value(QStringLiteral("name")).toString(),
                                 o.value(QStringLiteral("summary")).toString(), o.value(QStringLiteral("icon")).toString());
            }
            landed(items.mid(0, 30));
        }, QJsonDocument(QJsonObject{{QStringLiteral("query"), text}, {QStringLiteral("filters"), QJsonArray()}}).toJson(QJsonDocument::Compact));
    } else if (kind == QLatin1String("snap")) {
        m_snapd->request(QStringLiteral("GET"), QStringLiteral("/v2/find?q=") + q, {}, [landed](const QJsonObject &r) {
            QVariantList items;
            for (const QJsonValue &v : r.value(QStringLiteral("result")).toArray()) {
                const QJsonObject o = v.toObject();
                QVariantMap it = appItem(QStringLiteral("snap"), o.value(QStringLiteral("name")).toString(), o.value(QStringLiteral("title")).toString(),
                                         o.value(QStringLiteral("summary")).toString(), QString(), o.value(QStringLiteral("version")).toString());
                for (const QJsonValue &m : o.value(QStringLiteral("media")).toArray())
                    if (m.toObject().value(QStringLiteral("type")).toString() == QLatin1String("icon"))
                        it.insert("icon", m.toObject().value(QStringLiteral("url")).toString());
                it.insert("classic", o.value(QStringLiteral("confinement")).toString() == QLatin1String("classic"));
                items << it;
            }
            landed(items.mid(0, 30));
        });
    } else if (kind == QLatin1String("appimage")) {
        getJson(src("appimage") + QStringLiteral("/feed.json"), 24, [landed, text](const QJsonDocument &d, bool) {
            QVariantList items;
            for (const QJsonValue &v : d.object().value(QStringLiteral("items")).toArray()) {
                const QJsonObject o = v.toObject();
                const QString name = o.value(QStringLiteral("name")).toString();
                const QString desc = o.value(QStringLiteral("description")).toString();
                QString repo;
                for (const QJsonValue &l : o.value(QStringLiteral("links")).toArray())
                    if (l.toObject().value(QStringLiteral("type")).toString() == QLatin1String("GitHub"))
                        repo = l.toObject().value(QStringLiteral("url")).toString();
                if (repo.isEmpty() || (!name.contains(text, Qt::CaseInsensitive) && !desc.contains(text, Qt::CaseInsensitive)))
                    continue;
                const QJsonArray icons = o.value(QStringLiteral("icons")).toArray();
                const QString icon = icons.isEmpty() ? QString() : icons.first().toString();
                QVariantMap it = appItem(QStringLiteral("appimage"), name, name, desc.section(QLatin1Char('.'), 0, 0),
                                         icon.isEmpty() ? QString() : src("appimage") + QStringLiteral("/database/") + icon);
                it.insert("repo", repo);
                items << it;
                if (items.size() >= 30)
                    break;
            }
            landed(items);
        });
    } else if (kind == QLatin1String("android")) {
        getJson(src("fdroid-search") + QStringLiteral("/api/search_apps?lang=en&q=") + q, 6, [landed](const QJsonDocument &d, bool) {
            QVariantList items;
            for (const QJsonValue &v : d.object().value(QStringLiteral("apps")).toArray()) {
                const QJsonObject o = v.toObject();
                const QString pkg = o.value(QStringLiteral("url")).toString().section(QLatin1Char('/'), -1);
                items << appItem(QStringLiteral("android"), pkg, o.value(QStringLiteral("name")).toString(),
                                 o.value(QStringLiteral("summary")).toString(), o.value(QStringLiteral("icon")).toString());
            }
            landed(items.mid(0, 30));
        });
    } else if (kind == QLatin1String("node")) {
        getJson(src("npm") + QStringLiteral("/-/v1/search?size=20&text=") + q, 6, [landed](const QJsonDocument &d, bool) {
            QVariantList items;
            for (const QJsonValue &v : d.object().value(QStringLiteral("objects")).toArray()) {
                const QJsonObject p = v.toObject().value(QStringLiteral("package")).toObject();
                items << appItem(QStringLiteral("node"), p.value(QStringLiteral("name")).toString(), p.value(QStringLiteral("name")).toString(),
                                 p.value(QStringLiteral("description")).toString(), QString(), p.value(QStringLiteral("version")).toString());
            }
            landed(items);
        });
    } else if (kind == QLatin1String("rust")) {
        getJson(src("crates") + QStringLiteral("/api/v1/crates?per_page=20&q=") + q, 6, [landed](const QJsonDocument &d, bool) {
            QVariantList items;
            for (const QJsonValue &v : d.object().value(QStringLiteral("crates")).toArray()) {
                const QJsonObject c = v.toObject();
                items << appItem(QStringLiteral("rust"), c.value(QStringLiteral("name")).toString(), c.value(QStringLiteral("name")).toString(),
                                 c.value(QStringLiteral("description")).toString(), QString(), c.value(QStringLiteral("max_version")).toString());
            }
            landed(items);
        });
    } else if (kind == QLatin1String("python")) {
        // PyPI has no search to ask: the tool of that exact name, when PyPI knows it.
        getJson(src("pypi") + QStringLiteral("/pypi/") + q + QStringLiteral("/json"), 6, [landed](const QJsonDocument &d, bool ok) {
            const QJsonObject i = d.object().value(QStringLiteral("info")).toObject();
            ok && !i.isEmpty() ? landed({appItem(QStringLiteral("python"), i.value(QStringLiteral("name")).toString(), i.value(QStringLiteral("name")).toString(),
                                                 i.value(QStringLiteral("summary")).toString(), QString(), i.value(QStringLiteral("version")).toString())})
                               : landed({});
        });
    } else if (kind == QLatin1String("conda")) {
        getJson(src("anaconda") + QStringLiteral("/search?type=conda&name=") + q, 6, [landed](const QJsonDocument &d, bool) {
            QVariantList items;
            QSet<QString> seen;
            for (const QJsonValue &v : d.array()) {
                const QJsonObject p = v.toObject();
                const QString name = p.value(QStringLiteral("name")).toString();
                if (p.value(QStringLiteral("owner")).toString() != QLatin1String("conda-forge") || seen.contains(name))
                    continue;
                seen.insert(name);
                items << appItem(QStringLiteral("conda"), name, name, p.value(QStringLiteral("summary")).toString());
            }
            landed(items.mid(0, 20));
        });
    } else if (kind == QLatin1String("homebrew")) {
        getJson(src("homebrew") + QStringLiteral("/api/formula/") + q + QStringLiteral(".json"), 6, [landed](const QJsonDocument &d, bool ok) {
            const QJsonObject f = d.object();
            ok && !f.isEmpty() ? landed({appItem(QStringLiteral("homebrew"), f.value(QStringLiteral("name")).toString(), f.value(QStringLiteral("name")).toString(),
                                                 f.value(QStringLiteral("desc")).toString(), QString(),
                                                 f.value(QStringLiteral("versions")).toObject().value(QStringLiteral("stable")).toString())})
                               : landed({});
        });
    } else if (kind == QLatin1String("nix")) {
        runAsync(this, program(kind), {QStringLiteral("search"), QStringLiteral("nixpkgs"), text, QStringLiteral("--json")},
                 [landed](const QString &out, bool) {
            QVariantList items;
            const QJsonObject all = QJsonDocument::fromJson(out.toUtf8()).object();
            for (auto it = all.begin(); it != all.end() && items.size() < 30; ++it) {
                const QJsonObject o = it.value().toObject();
                const QString attr = it.key().section(QLatin1Char('.'), 2);   // legacyPackages.x86_64-linux.NAME
                items << appItem(QStringLiteral("nix"), attr, o.value(QStringLiteral("pname")).toString(),
                                 o.value(QStringLiteral("description")).toString(), QString(), o.value(QStringLiteral("version")).toString());
            }
            landed(items);
        });
        setRow(kind, {}, QStringLiteral("loading"), tr("The first search downloads the list of Nixpkgs."));
    } else if (kind == QLatin1String("go")) {
        landed(text.contains(QLatin1Char('/')) ? byName(tr("Go module: installed with go install …@latest")) : QVariantList{}, QStringLiteral("ready"),
               tr("Type a module path, for example golang.org/x/tools/gopls."));
    } else if (kind == QLatin1String("containers")) {
        landed(byName(tr("Installed from the container's own packages, and added to your menu or terminal")));
    } else {
        landed({});
    }
}

// ───────────────────────────────────────────────────────────────────────── what is installed

QVariantList AppCenterEngine::installedItems(const QString &kind) const
{
    for (const QVariant &r : m_installed)
        if (r.toMap().value("kind").toString() == kind)
            return r.toMap().value("items").toList();
    return {};
}

void AppCenterEngine::refreshInstalled()
{
    if (m_demo)
        return;
    // Each kind answers on its own; the page fills in as they do.
    auto put = [this](const QString &kind, const QVariantList &items) {
        QSet<QString> ids;
        for (const QVariant &v : items)
            ids.insert(v.toMap().value("id").toString());
        m_installedIds.insert(kind, ids);
        QVariantMap row = rowFor(kind);
        row.insert("items", items);
        row.insert("ready", ready(kind));
        QVariantList tools;
        if (kind == QLatin1String("flatpak"))
            tools << item({{"id", "unused"}, {"title", tr("Remove unused runtimes")}}) << item({{"id", "repair"}, {"title", tr("Repair")}});
        else if (kind == QLatin1String("appimage"))
            tools << item({{"id", "cleanup"}, {"title", tr("Clean up the menu")}});
        else if (kind == QLatin1String("nix"))
            tools << item({{"id", "garbage"}, {"title", tr("Free up space")}});
        else if (kind == QLatin1String("android") && ready(kind))
            tools << item({{"id", "launch"}, {"title", tr("Open Android")}}) << item({{"id", "stop"}, {"title", tr("Stop Android")}})
                  << item({{"id", "fdroid"}, {"title", tr("Get the F-Droid app")}}) << item({{"id", "removeandroid"}, {"title", tr("Remove Android")}});
        else if (kind == QLatin1String("windows") && ready(kind))
            tools << item({{"id", "faugus"}, {"title", tr("Open Faugus Launcher")}});
        row.insert("tools", tools);
        bool found = false;
        for (QVariant &r : m_installed)
            if (r.toMap().value("kind").toString() == kind) {
                r = row;
                found = true;
            }
        if (!found)
            m_installed << row;
        std::sort(m_installed.begin(), m_installed.end(), [](const QVariant &a, const QVariant &b) {
            return kAllKinds.indexOf(a.toMap().value("kind").toString()) < kAllKinds.indexOf(b.toMap().value("kind").toString());
        });
        // Rows already shown learn what is installed now.
        for (QVariant &r : m_rows) {
            QVariantMap m = r.toMap();
            if (m.value("kind").toString() != kind)
                continue;
            QVariantList list = m.value("items").toList();
            markInstalled(list);
            m.insert("items", list);
            r = m;
        }
        emit installedChanged();
        emit rowsChanged();
    };

    if (ready(QStringLiteral("flatpak")))
        runAsync(this, QStringLiteral("flatpak"), {QStringLiteral("list"), QStringLiteral("--app"), QStringLiteral("--columns=application,name,version,installation")},
                 [this, put](const QString &out, bool) {
            QVariantList items;
            for (const QString &l : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const QStringList f = l.split(QLatin1Char('\t'));
                QVariantMap it = appItem(QStringLiteral("flatpak"), f.value(0), f.value(1), QString(), QString(), f.value(2));
                it.insert("installation", f.value(3));
                it.insert("installed", true);
                items << it;
            }
            put(QStringLiteral("flatpak"), items);
            // Apps installed since (here or with Discover) get their cache in memory too.
            if (cachesInMemory())
                applyCaches(items, true);
        });
    if (ready(QStringLiteral("snap")))
        m_snapd->request(QStringLiteral("GET"), QStringLiteral("/v2/snaps"), {}, [put](const QJsonObject &r) {
            QVariantList items;
            for (const QJsonValue &v : r.value(QStringLiteral("result")).toArray()) {
                const QJsonObject o = v.toObject();
                if (o.value(QStringLiteral("type")).toString() != QLatin1String("app"))
                    continue;   // bases, snapd itself, kernels
                QVariantMap it = appItem(QStringLiteral("snap"), o.value(QStringLiteral("name")).toString(), o.value(QStringLiteral("title")).toString(),
                                         o.value(QStringLiteral("summary")).toString(), QString(), o.value(QStringLiteral("version")).toString());
                it.insert("installed", true);
                items << it;
            }
            put(QStringLiteral("snap"), items);
        });
    {   // AppImages: the menu entries Asima App Center wrote, and files in ~/Applications without one.
        QVariantList items;
        QSet<QString> known;
        for (const QFileInfo &f : QDir(menuDir()).entryInfoList({QStringLiteral("asimaos-appimage-*.desktop")}, QDir::Files)) {
            const auto k = desktopKeys(f.absoluteFilePath());
            QVariantMap it = appItem(QStringLiteral("appimage"), k.value(QStringLiteral("X-AsimaOS-Name"), k.value(QStringLiteral("Name"))),
                                     k.value(QStringLiteral("Name")), k.value(QStringLiteral("Comment")),
                                     QUrl::fromLocalFile(k.value(QStringLiteral("Icon"))).toString(), k.value(QStringLiteral("X-AsimaOS-Version")));
            it.insert("file", k.value(QStringLiteral("X-AsimaOS-AppImage")));
            it.insert("entry", f.absoluteFilePath());
            it.insert("repo", k.value(QStringLiteral("X-AsimaOS-Source")));
            it.insert("updateInfo", k.value(QStringLiteral("X-AsimaOS-UpdateInfo")));
            it.insert("command", k.value(QStringLiteral("X-AsimaOS-Command")));
            it.insert("missing", !QFileInfo::exists(k.value(QStringLiteral("X-AsimaOS-AppImage"))));
            it.insert("installed", true);
            known.insert(k.value(QStringLiteral("X-AsimaOS-AppImage")));
            items << it;
        }
        for (const QFileInfo &f : QDir(appsDir()).entryInfoList({QStringLiteral("*.AppImage"), QStringLiteral("*.appimage")}, QDir::Files)) {
            if (known.contains(f.absoluteFilePath()))
                continue;
            QVariantMap it = appItem(QStringLiteral("appimage"), f.completeBaseName(), f.completeBaseName(), tr("Not in the app menu yet"));
            it.insert("file", f.absoluteFilePath());
            it.insert("installed", true);
            items << it;
        }
        put(QStringLiteral("appimage"), items);
    }
    if (ready(QStringLiteral("android")))
        runAsync(this, QStringLiteral("waydroid"), {QStringLiteral("app"), QStringLiteral("list")}, [put](const QString &out, bool) {
            QVariantList items;
            QString name;
            for (const QString &l : out.split(QLatin1Char('\n'))) {
                if (l.startsWith(QLatin1String("Name:")))
                    name = l.mid(5).trimmed();
                else if (l.startsWith(QLatin1String("packageName:"))) {
                    QVariantMap it = appItem(QStringLiteral("android"), l.mid(12).trimmed(), name, QString());
                    it.insert("installed", true);
                    items << it;
                }
            }
            put(QStringLiteral("android"), items);
        });
    else
        put(QStringLiteral("android"), {});
    if (ready(QStringLiteral("windows"))) {
        // The games and programs added in Faugus Launcher (its games.json; started from Faugus).
        QVariantList items;
        QFile games(home() + QStringLiteral("/.var/app/") + kFaugus + QStringLiteral("/config/faugus-launcher/games.json"));
        if (games.open(QIODevice::ReadOnly)) {
            const QJsonDocument d = QJsonDocument::fromJson(games.readAll());
            for (const QJsonValue &v : d.isArray() ? d.array() : QJsonArray()) {
                const QJsonObject g = v.toObject();
                const QString title = g.value(QStringLiteral("title")).toString();
                if (title.isEmpty())
                    continue;
                QVariantMap it = appItem(QStringLiteral("windows"), g.value(QStringLiteral("gameid")).toString(title), title,
                                         g.value(QStringLiteral("path")).toString());
                it.insert("installed", true);
                items << it;
            }
        }
        put(QStringLiteral("windows"), items);
    } else {
        put(QStringLiteral("windows"), {});
    }
    if (ready(QStringLiteral("containers")))
        runAsync(this, program(QStringLiteral("containers")), {QStringLiteral("list"), QStringLiteral("--no-color")}, [this, put](const QString &out, bool) {
            QVariantList items;
            for (const QString &l : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts).mid(1)) {
                const QStringList f = l.split(QLatin1Char('|'));
                if (f.size() < 4)
                    continue;
                QVariantMap it = appItem(QStringLiteral("containers"), f.value(1).trimmed(), f.value(1).trimmed(),
                                         tr("Distrobox · %1").arg(f.value(3).trimmed()), QStringLiteral("virtual-desktops"), f.value(2).trimmed());
                it.insert("installed", true);
                it.insert("container", true);
                items << it;
            }
            if (QDir(home() + QStringLiteral("/.junest")).exists()) {
                QVariantMap it = appItem(QStringLiteral("containers"), QStringLiteral("junest"), QStringLiteral("JuNest"),
                                         tr("Arch Linux in your home folder, without root"), QStringLiteral("virtual-desktops"));
                it.insert("installed", true);
                it.insert("container", true);
                items << it;
            }
            put(QStringLiteral("containers"), items);
        });
    if (ready(QStringLiteral("nix")))
        runAsync(this, program(QStringLiteral("nix")), {QStringLiteral("profile"), QStringLiteral("list"), QStringLiteral("--json")}, [put](const QString &out, bool) {
            QVariantList items;
            const QJsonObject e = QJsonDocument::fromJson(out.toUtf8()).object().value(QStringLiteral("elements")).toObject();
            for (auto it = e.begin(); it != e.end(); ++it) {
                QVariantMap m = appItem(QStringLiteral("nix"), it.key(), it.key(), it.value().toObject().value(QStringLiteral("attrPath")).toString());
                m.insert("installed", true);
                items << m;
            }
            put(QStringLiteral("nix"), items);
        });
    auto lines = [this, put](const QString &kind, const QStringList &args, std::function<QVariantMap(const QString &)> parse) {
        if (!ready(kind))
            return put(kind, {});
        runAsync(this, program(kind), args, [put, kind, parse](const QString &out, bool) {
            QVariantList items;
            for (const QString &l : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                QVariantMap it = parse(l);
                if (it.isEmpty())
                    continue;
                it.insert("installed", true);
                items << it;
            }
            put(kind, items);
        });
    };
    lines(QStringLiteral("homebrew"), {QStringLiteral("list"), QStringLiteral("--formula"), QStringLiteral("--versions")}, [](const QString &l) {
        return appItem(QStringLiteral("homebrew"), l.section(QLatin1Char(' '), 0, 0), l.section(QLatin1Char(' '), 0, 0), QString(), QString(),
                       l.section(QLatin1Char(' '), 1, 1));
    });
    lines(QStringLiteral("rust"), {QStringLiteral("install"), QStringLiteral("--list")}, [](const QString &l) {
        if (l.startsWith(QLatin1Char(' ')))
            return QVariantMap();
        return appItem(QStringLiteral("rust"), l.section(QLatin1Char(' '), 0, 0), l.section(QLatin1Char(' '), 0, 0), QString(), QString(),
                       l.section(QLatin1Char(' '), 1, 1).remove(QLatin1Char('v')).remove(QLatin1Char(':')));
    });
    if (ready(QStringLiteral("python")))
        runAsync(this, program(QStringLiteral("python")), {QStringLiteral("list"), QStringLiteral("--json")}, [put](const QString &out, bool) {
            QVariantList items;
            const QJsonObject venvs = QJsonDocument::fromJson(out.toUtf8()).object().value(QStringLiteral("venvs")).toObject();
            for (auto it = venvs.begin(); it != venvs.end(); ++it) {
                const QJsonObject main = it.value().toObject().value(QStringLiteral("metadata")).toObject().value(QStringLiteral("main_package")).toObject();
                QVariantMap m = appItem(QStringLiteral("python"), it.key(), it.key(), QString(), QString(), main.value(QStringLiteral("package_version")).toString());
                m.insert("installed", true);
                items << m;
            }
            put(QStringLiteral("python"), items);
        });
    else
        put(QStringLiteral("python"), {});
    if (ready(QStringLiteral("node")))
        runAsync(this, program(QStringLiteral("node")), {QStringLiteral("ls"), QStringLiteral("-g"), QStringLiteral("--depth=0"), QStringLiteral("--json")},
                 [put](const QString &out, bool) {
            QVariantList items;
            const QJsonObject deps = QJsonDocument::fromJson(out.toUtf8()).object().value(QStringLiteral("dependencies")).toObject();
            for (auto it = deps.begin(); it != deps.end(); ++it) {
                if (it.key() == QLatin1String("npm") || it.key() == QLatin1String("corepack"))
                    continue;
                QVariantMap m = appItem(QStringLiteral("node"), it.key(), it.key(), QString(), QString(),
                                        it.value().toObject().value(QStringLiteral("version")).toString());
                m.insert("installed", true);
                items << m;
            }
            put(QStringLiteral("node"), items);
        });
    else
        put(QStringLiteral("node"), {});
    {   // Go: the programs in ~/go/bin.
        QVariantList items;
        if (ready(QStringLiteral("go")))
            for (const QFileInfo &f : QDir(home() + QStringLiteral("/go/bin")).entryInfoList(QDir::Files | QDir::Executable)) {
                QVariantMap m = appItem(QStringLiteral("go"), f.fileName(), f.fileName(), QString());
                m.insert("installed", true);
                items << m;
            }
        put(QStringLiteral("go"), items);
    }
    if (ready(QStringLiteral("conda")))
        runAsync(this, program(QStringLiteral("conda")), {QStringLiteral("env"), QStringLiteral("list"), QStringLiteral("--json")}, [put](const QString &out, bool) {
            QVariantList items;
            const QJsonArray envs = QJsonDocument::fromJson(out.toUtf8()).object().value(QStringLiteral("envs")).toArray();
            for (const QJsonValue &v : envs) {
                const QString name = QFileInfo(v.toString()).fileName();
                if (name == QLatin1String("miniforge3"))
                    continue;   // the base environment
                QVariantMap m = appItem(QStringLiteral("conda"), name, name, v.toString());
                m.insert("installed", true);
                items << m;
            }
            put(QStringLiteral("conda"), items);
        });
    else
        put(QStringLiteral("conda"), {});
}

// ───────────────────────────────────────────────────────────────────────── changes

QList<AppCenterEngine::Step> AppCenterEngine::installSteps(const QVariantMap &it) const
{
    const QString kind = it.value("kind").toString();
    const QString id = it.value("id").toString();
    const QString title = tr("Installing %1").arg(it.value("name").toString());
    auto run = [&](const QString &prog, const QStringList &args) { Step s; s.title = title; s.program = prog; s.args = args; return QList<Step>{s}; };
    if (kind == QLatin1String("flatpak"))
        return run(QStringLiteral("flatpak"), {QStringLiteral("install"), QStringLiteral("--system"), QStringLiteral("-y"),
                                              QStringLiteral("flathub"), id});
    if (kind == QLatin1String("snap")) {
        Step s;
        s.title = title;
        s.snapMethod = QStringLiteral("POST");
        s.snapPath = QStringLiteral("/v2/snaps/") + id;
        QJsonObject body{{QStringLiteral("action"), QStringLiteral("install")}};
        if (it.value("classic").toBool())
            body.insert(QStringLiteral("classic"), true);
        s.snapBody = QJsonDocument(body).toJson(QJsonDocument::Compact);
        return {s};
    }
    if (kind == QLatin1String("nix"))
        return run(program(kind), {QStringLiteral("profile"), QStringLiteral("install"), QStringLiteral("nixpkgs#") + id});
    if (kind == QLatin1String("homebrew"))
        return run(program(kind), {QStringLiteral("install"), id});
    if (kind == QLatin1String("python"))
        return run(program(kind), {QStringLiteral("install"), id});
    if (kind == QLatin1String("node"))
        return run(program(kind), {QStringLiteral("install"), QStringLiteral("-g"), id});
    if (kind == QLatin1String("rust"))
        return run(program(kind), {QStringLiteral("install"), id});
    if (kind == QLatin1String("go"))
        return run(program(kind), {QStringLiteral("install"), id + QStringLiteral("@latest")});
    if (kind == QLatin1String("conda"))
        return run(program(kind), {QStringLiteral("create"), QStringLiteral("-y"), QStringLiteral("-n"), id, QStringLiteral("-c"), QStringLiteral("conda-forge"), id});
    if (kind == QLatin1String("containers")) {
        // Into the first Distrobox container (one from Arch Linux is made when there is none),
        // with whichever package manager it has, then onto the menu or into ~/.local/bin.
        const QVariantList boxes = installedItems(kind);
        QString box;
        for (const QVariant &b : boxes)
            if (b.toMap().value("id").toString() != QLatin1String("junest")) {
                box = b.toMap().value("id").toString();
                break;
            }
        QList<Step> steps;
        if (box.isEmpty()) {
            box = QStringLiteral("arch");
            steps << run(program(kind), {QStringLiteral("create"), QStringLiteral("--yes"), QStringLiteral("--name"), box,
                                         QStringLiteral("--image"), QStringLiteral("docker.io/library/archlinux:latest")});
            steps.last().title = tr("Making a container from Arch Linux");
        }
        const QString pm = QStringLiteral("sudo pacman -S --noconfirm \"$1\" || sudo apt-get install -y \"$1\" || sudo dnf install -y \"$1\" "
                                          "|| sudo zypper -n install \"$1\" || sudo apk add \"$1\"");
        steps << run(program(kind), {QStringLiteral("enter"), box, QStringLiteral("--"), QStringLiteral("sh"), QStringLiteral("-c"), pm, QStringLiteral("sh"), id});
        const QString exp = QStringLiteral("distrobox-export --app \"$1\" || distrobox-export --bin \"$(command -v \"$1\")\" --export-path \"$HOME/.local/bin\"");
        steps << run(program(kind), {QStringLiteral("enter"), box, QStringLiteral("--"), QStringLiteral("sh"), QStringLiteral("-c"), exp, QStringLiteral("sh"), id});
        steps.last().title = tr("Adding %1 to your menu").arg(id);
        return steps;
    }
    return {};
}

QList<AppCenterEngine::Step> AppCenterEngine::removeSteps(const QVariantMap &it) const
{
    const QString kind = it.value("kind").toString();
    const QString id = it.value("id").toString();
    const QString title = tr("Removing %1").arg(it.value("name").toString());
    auto run = [&](const QString &prog, const QStringList &args) { Step s; s.title = title; s.program = prog; s.args = args; return QList<Step>{s}; };
    if (kind == QLatin1String("flatpak"))
        return run(QStringLiteral("flatpak"), {QStringLiteral("uninstall"), it.value("installation").toString() == QLatin1String("user") ? QStringLiteral("--user") : QStringLiteral("--system"),
                                               QStringLiteral("-y"), id});
    if (kind == QLatin1String("snap")) {
        Step s;
        s.title = title;
        s.snapMethod = QStringLiteral("POST");
        s.snapPath = QStringLiteral("/v2/snaps/") + id;
        s.snapBody = R"({"action":"remove"})";
        return {s};
    }
    if (kind == QLatin1String("appimage")) {
        Step s;
        s.title = title;
        const QString file = it.value("file").toString(), entry = it.value("entry").toString(), command = it.value("command").toString();
        const QString icon = QUrl(it.value("icon").toString()).toLocalFile();
        s.action = [file, entry, icon, command] {
            bool ok = file.isEmpty() || !QFileInfo::exists(file) || QFile::remove(file);
            if (!entry.isEmpty())
                QFile::remove(entry);
            if (!command.isEmpty() && QFileInfo(command).isSymLink())
                QFile::remove(command);
            if (icon.startsWith(share()))
                QFile::remove(icon);
            return ok;
        };
        return {s};
    }
    if (kind == QLatin1String("android"))
        return run(QStringLiteral("waydroid"), {QStringLiteral("app"), QStringLiteral("remove"), id});
    if (kind == QLatin1String("containers"))
        return id == QLatin1String("junest") ? run(QStringLiteral("rm"), {QStringLiteral("-rf"), home() + QStringLiteral("/.junest")})
                                              : run(program(kind), {QStringLiteral("rm"), QStringLiteral("--force"), id});
    if (kind == QLatin1String("nix"))
        return run(program(kind), {QStringLiteral("profile"), QStringLiteral("remove"), id});
    if (kind == QLatin1String("homebrew"))
        return run(program(kind), {QStringLiteral("uninstall"), id});
    if (kind == QLatin1String("python"))
        return run(program(kind), {QStringLiteral("uninstall"), id});
    if (kind == QLatin1String("node"))
        return run(program(kind), {QStringLiteral("uninstall"), QStringLiteral("-g"), id});
    if (kind == QLatin1String("rust"))
        return run(program(kind), {QStringLiteral("uninstall"), id});
    if (kind == QLatin1String("go")) {
        Step s;
        s.title = title;
        const QString file = home() + QStringLiteral("/go/bin/") + id;
        s.action = [file] { return QFile::remove(file); };
        return {s};
    }
    if (kind == QLatin1String("conda"))
        return run(program(kind), {QStringLiteral("env"), QStringLiteral("remove"), QStringLiteral("-y"), QStringLiteral("-n"), id});
    return {};
}

QList<AppCenterEngine::Step> AppCenterEngine::updateSteps(const QString &kind) const
{
    const QString title = tr("Updating %1").arg(rowFor(kind).value("title").toString());
    auto run = [&](const QString &prog, const QStringList &args) { Step s; s.title = title; s.program = prog; s.args = args; return QList<Step>{s}; };
    if (!ready(kind))
        return {};
    if (kind == QLatin1String("flatpak"))
        return run(QStringLiteral("flatpak"), {QStringLiteral("update"), QStringLiteral("-y")});
    if (kind == QLatin1String("snap")) {
        Step s;
        s.title = title;
        s.snapMethod = QStringLiteral("POST");
        s.snapPath = QStringLiteral("/v2/snaps");
        s.snapBody = R"({"action":"refresh"})";
        return {s};
    }
    if (kind == QLatin1String("containers"))
        return run(program(kind), {QStringLiteral("upgrade"), QStringLiteral("--all")});
    if (kind == QLatin1String("nix"))
        return run(program(kind), {QStringLiteral("profile"), QStringLiteral("upgrade"), QStringLiteral("--all")});
    if (kind == QLatin1String("homebrew"))
        return run(program(kind), {QStringLiteral("update")}) + run(program(kind), {QStringLiteral("upgrade")});
    if (kind == QLatin1String("python"))
        return run(program(kind), {QStringLiteral("upgrade-all")});
    if (kind == QLatin1String("node"))
        return run(program(kind), {QStringLiteral("update"), QStringLiteral("-g")});
    if (kind == QLatin1String("rust")) {
        // cargo install replaces a program when crates.io has a newer version.
        QList<Step> steps;
        for (const QVariant &v : installedItems(kind))
            steps += run(program(kind), {QStringLiteral("install"), v.toMap().value("id").toString()});
        return steps;
    }
    if (kind == QLatin1String("go")) {
        // Each program again from its module's newest version (`go version -m` names the module).
        QList<Step> steps;
        for (const QVariant &v : installedItems(kind)) {
            const QString bin = home() + QStringLiteral("/go/bin/") + v.toMap().value("id").toString();
            steps += run(QStringLiteral("sh"), {QStringLiteral("-c"), QStringLiteral("p=$(\"$0\" version -m \"$1\" | awk '$1 == \"path\" { print $2 }') && [ -n \"$p\" ] && \"$0\" install \"$p@latest\""),
                                                program(kind), bin});
        }
        return steps;
    }
    if (kind == QLatin1String("conda")) {
        QList<Step> steps;
        for (const QVariant &v : installedItems(kind))
            steps += run(program(kind), {QStringLiteral("update"), QStringLiteral("-y"), QStringLiteral("--all"), QStringLiteral("-n"), v.toMap().value("id").toString()});
        return steps;
    }
    return {};
}

void AppCenterEngine::install(const QVariantMap &it)
{
    const QString kind = it.value("kind").toString();
    const QString id = it.value("id").toString();
    const QString name = it.value("name").toString();
    if (!validName(id) && kind != QLatin1String("appimage"))
        return emit toast(tr("That name can't be installed."), QStringLiteral("warn"));
    // Tapped again while it waits or runs: nothing more is queued.
    const QString key = kind + QLatin1Char(':') + id;
    if (m_pending.contains(key))
        return emit toast(tr("%1 is already in the queue.").arg(name), QStringLiteral("info"));
    if (!m_demo && !ready(kind)) {
        // A kind is set up before its first app, in Asima Setup (D69).
        if (kind != QLatin1String("snap"))
            return openSetup(kind);
        if (kind == QLatin1String("snap"))
            return emit toast(tr("The Snap service starts by itself when it's first used; try again in a moment."), QStringLiteral("info"));
        m_pending.insert(key, QStringLiteral("install"));
        emit jobChanged();
        if (m_setUpQueued.contains(kind))
            return enqueueInstall(it, true);
        const bool first = !m_afterSetUp.contains(kind);
        m_afterSetUp[kind] << it;
        if (first)
            setUpThen(kind, [this, kind] {
                m_setUpQueued.insert(kind);
                for (const QVariantMap &waiting : m_afterSetUp.take(kind))
                    enqueueInstall(waiting, true);
            });
        return;
    }
    if (!m_demo) {
        m_pending.insert(key, QStringLiteral("install"));
        emit jobChanged();
    }
    enqueueInstall(it, false);
}

void AppCenterEngine::dropPending(const QString &key)
{
    if (m_pending.remove(key))
        emit jobChanged();
}

void AppCenterEngine::enqueueInstall(const QVariantMap &it, bool afterSetUp)
{
    const QString kind = it.value("kind").toString();
    const QString id = it.value("id").toString();
    const QString name = it.value("name").toString();
    if (m_demo) {
        m_installedIds[kind].insert(id);
        for (QVariant &r : m_rows) {
            QVariantMap m = r.toMap();
            QVariantList list = m.value("items").toList();
            markInstalled(list);
            m.insert("items", list);
            r = m;
        }
        emit rowsChanged();
        return emit toast(tr("%1 is installed.").arg(name), QStringLiteral("ok"));
    }
    const QString done = tr("%1 is installed.").arg(name), failed = tr("%1 could not be installed.").arg(name);
    const QString key = kind + QLatin1Char(':') + id;
    if (kind == QLatin1String("appimage")) {
        // The newest release's AppImage on GitHub, then a menu entry with AppImageHub's icon.
        const QString repo = it.value("repo").toString();
        getJson(src("github") + QStringLiteral("/repos/") + repo + QStringLiteral("/releases/latest"), 1,
                [this, it, name, repo, done, failed, key](const QJsonDocument &d, bool ok) {
            QString url, asset;
            for (const QJsonValue &a : d.object().value(QStringLiteral("assets")).toArray()) {
                const QString n = a.toObject().value(QStringLiteral("name")).toString();
                const bool image = n.endsWith(QLatin1String(".AppImage"), Qt::CaseInsensitive);
                const bool otherArch = n.contains(QRegularExpression(QStringLiteral("(arm|aarch64|i386|i686)"), QRegularExpression::CaseInsensitiveOption));
                if (image && !otherArch && (url.isEmpty() || n.contains(QLatin1String("x86_64")) || n.contains(QLatin1String("amd64")))) {
                    url = a.toObject().value(QStringLiteral("browser_download_url")).toString();
                    asset = n;
                }
            }
            if (!ok || url.isEmpty()) {
                dropPending(key);
                return emit toast(tr("%1's release on GitHub has no AppImage for this computer.").arg(name), QStringLiteral("warn"));
            }
            const QString tag = d.object().value(QStringLiteral("tag_name")).toString();
            const QString s = slug(name);
            const QString file = appsDir() + QLatin1Char('/') + s + QStringLiteral(".AppImage");
            const QString icon = share() + QStringLiteral("/icons/hicolor/128x128/apps/asimaos-appimage-") + s + QStringLiteral(".png");
            Job job{QStringLiteral("appimage"), tr("Installing %1").arg(name), done, failed, {}};
            job.action = QStringLiteral("install");
            job.pendingKey = key;
            Step get;
            get.title = tr("Downloading %1").arg(asset);
            get.url = url;
            get.path = file;
            job.steps << get;
            if (const QString iconUrl = it.value("icon").toString(); !iconUrl.isEmpty()) {
                Step ic;
                ic.title = tr("Its icon");
                ic.url = iconUrl;
                ic.path = icon;
                job.steps << ic;
            }
            Step menu;
            menu.title = tr("Adding %1 to the app menu").arg(name);
            const QString comment = it.value("summary").toString();
            const QString cats = it.value("categories").toStringList().join(QLatin1Char(';'));
            menu.action = [file, icon, name, s, repo, tag, comment, cats] {
                QFile::setPermissions(file, QFile::permissions(file) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
                QDir().mkpath(menuDir());
                QFile f(menuDir() + QStringLiteral("/asimaos-appimage-") + s + QStringLiteral(".desktop"));
                if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                    return false;
                f.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=%1\nComment=%2\nExec=\"%3\" %U\nIcon=%4\nCategories=%5;\nTerminal=false\n"
                                       "X-AsimaOS-AppImage=%3\nX-AsimaOS-Name=%1\nX-AsimaOS-Source=%6\nX-AsimaOS-Version=%7\n")
                            .arg(name, comment, file, QFileInfo::exists(icon) ? icon : QStringLiteral("application-x-executable"),
                                 cats.isEmpty() ? QStringLiteral("Utility") : cats, repo, tag)
                            .toUtf8());
                return true;
            };
            job.steps << menu;
            enqueue(job);
        });
        return;
    }
    if (kind == QLatin1String("android")) {
        // F-Droid's suggested version of the app, then Waydroid installs the file.
        getJson(src("fdroid") + QStringLiteral("/api/v1/packages/") + id, 1, [this, id, name, done, failed, key](const QJsonDocument &d, bool ok) {
            const qint64 code = d.object().value(QStringLiteral("suggestedVersionCode")).toVariant().toLongLong();
            if (!ok || code <= 0) {
                dropPending(key);
                return emit toast(tr("F-Droid doesn't know %1.").arg(name), QStringLiteral("warn"));
            }
            const QString apk = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QLatin1Char('/') + id + QStringLiteral(".apk");
            Job job{QStringLiteral("android"), tr("Installing %1").arg(name), done, failed, {}};
            job.action = QStringLiteral("install");
            job.pendingKey = key;
            Step get;
            get.title = tr("Downloading %1 from F-Droid").arg(name);
            get.url = (src("fdroid") + QStringLiteral("/repo/%1_%2.apk")).arg(id).arg(code);
            get.path = apk;
            Step add;
            add.title = tr("Installing %1 in Android").arg(name);
            add.program = QStringLiteral("waydroid");
            add.args = {QStringLiteral("app"), QStringLiteral("install"), apk};
            job.steps << get << add;
            enqueue(job);
        });
        return;
    }
    if (afterSetUp) {
        // Its tool arrives with the set-up before it: the steps are made when the job starts.
        Job job{kind, tr("Installing %1").arg(name), done, failed, {}};
        job.prepare = [this, it] { return installSteps(it); };
        job.action = QStringLiteral("install");
        job.pendingKey = key;
        return enqueue(job);
    }
    const QList<Step> steps = installSteps(it);
    if (steps.isEmpty()) {
        dropPending(key);
        return emit toast(tr("%1 can't be installed from here.").arg(name), QStringLiteral("warn"));
    }
    Job job{kind, tr("Installing %1").arg(name), done, failed, steps};
    job.action = QStringLiteral("install");
    job.pendingKey = key;
    enqueue(job);
}

void AppCenterEngine::remove(const QVariantMap &it)
{
    const QString kind = it.value("kind").toString();
    const QString name = it.value("name").toString();
    if (m_demo) {
        m_installedIds[kind].remove(it.value("id").toString());
        return emit toast(tr("%1 is removed.").arg(name), QStringLiteral("ok"));
    }
    if (kind == QLatin1String("windows"))
        return tool(kind, QStringLiteral("faugus"));   // a game is removed in Faugus Launcher
    const QString key = kind + QLatin1Char(':') + it.value("id").toString();
    if (m_pending.contains(key))
        return emit toast(tr("%1 is already in the queue.").arg(name), QStringLiteral("info"));
    const QList<Step> steps = removeSteps(it);
    if (steps.isEmpty())
        return emit toast(tr("%1 can't be removed from here.").arg(name), QStringLiteral("warn"));
    Job job{kind, tr("Removing %1").arg(name), tr("%1 is removed.").arg(name), tr("%1 could not be removed.").arg(name), steps};
    job.action = QStringLiteral("remove");
    job.pendingKey = key;
    m_pending.insert(key, QStringLiteral("remove"));
    enqueue(job);
}

void AppCenterEngine::open(const QVariantMap &it)
{
    const QString kind = it.value("kind").toString();
    const QString id = it.value("id").toString();
    bool started = false;
    if (m_demo)
        started = false;
    else if (kind == QLatin1String("flatpak"))
        started = QProcess::startDetached(QStringLiteral("flatpak"), {QStringLiteral("run"), id});
    else if (kind == QLatin1String("snap"))
        started = QProcess::startDetached(QStringLiteral("snap"), {QStringLiteral("run"), id});
    else if (kind == QLatin1String("appimage"))
        started = QProcess::startDetached(it.value("file").toString(), {});
    else if (kind == QLatin1String("android"))
        started = QProcess::startDetached(QStringLiteral("waydroid"), {QStringLiteral("app"), QStringLiteral("launch"), id});
    else if (kind == QLatin1String("windows"))
        started = QProcess::startDetached(QStringLiteral("flatpak"), {QStringLiteral("run"), kFaugus});   // started from Faugus Launcher
    else if (kind == QLatin1String("containers"))
        started = id == QLatin1String("junest")
            ? Desktop::openTerminal({home() + QStringLiteral("/.local/share/junest/bin/junest")})
            : Desktop::openTerminal({program(kind), QStringLiteral("enter"), id});
    else
        // Command-line programs open in a terminal.
        started = Desktop::openTerminal({QStringLiteral("sh"), QStringLiteral("-c"), QStringLiteral("echo \"$0 --help\"; \"$0\" --help"), id}, true);
    if (!started)
        emit toast(tr("Opens %1.").arg(it.value("name").toString()), QStringLiteral("info"));
}

// ───────────────────────────────────────────────────────────────────────── setting a kind up

QList<AppCenterEngine::Step> AppCenterEngine::setUpSteps(const QString &kind) const
{
    auto run = [](const QString &title, const QString &prog, const QStringList &args) { Step s; s.title = title; s.program = prog; s.args = args; return s; };
    auto get = [](const QString &title, const QString &url, const QString &path, const QString &sumUrl) {
        Step s; s.title = title; s.url = url; s.path = path; s.sha256Url = sumUrl; return s;
    };
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (kind == QLatin1String("android")) {
        Step s;
        s.title = tr("Downloading Android (about 1 GB)");
        s.unit = QStringLiteral("asimaos-android-setup.service");
        return {s};
    }
    if (kind == QLatin1String("homebrew")) {
        Step s;
        s.title = tr("Making Homebrew's folder (/home/linuxbrew)");
        s.unit = QStringLiteral("asimaos-homebrew-setup@%1.service").arg(qEnvironmentVariable("USER"));
        // Homebrew itself from the address on the Sources page (this version's, or the person's).
        const QString prefix = QStringLiteral("/home/linuxbrew/.linuxbrew");
        const Step clone = run(tr("Getting Homebrew"), QStringLiteral("sh"),
                               {QStringLiteral("-c"),
                                QStringLiteral("test -x \"$1/bin/brew\" || { rm -rf \"$1/Homebrew\" && git clone --depth=1 -q \"$0\" \"$1/Homebrew\" && "
                                               "ln -sf ../Homebrew/bin/brew \"$1/bin/brew\"; }"),
                                src("homebrew-git"), prefix});
        return {s, clone, run(tr("Bringing Homebrew up to date"), kBrew, {QStringLiteral("update"), QStringLiteral("--force"), QStringLiteral("--quiet")})};
    }
    if (kind == QLatin1String("windows"))
        // Faugus Launcher downloads its Proton itself, the first time a program starts.
        return {run(tr("Installing Faugus Launcher from Flathub"), QStringLiteral("flatpak"),
                    {QStringLiteral("install"), QStringLiteral("--system"), QStringLiteral("-y"), QStringLiteral("flathub"), kFaugus})};
    if (kind == QLatin1String("python"))
        // pipx in a Python environment of its own (the system's Python stays as it is, PEP 668).
        return {run(tr("Making pipx's own Python environment"), QStringLiteral("python3"), {QStringLiteral("-m"), QStringLiteral("venv"), tools() + QStringLiteral("/pipx-venv")}),
                run(tr("Installing pipx"), tools() + QStringLiteral("/pipx-venv/bin/pip"), {QStringLiteral("install"), QStringLiteral("--quiet"), QStringLiteral("pipx")}),
                [] {
                    // A new account has no ~/.local/bin yet: made here, so the link can go in.
                    Step s;
                    s.title = AppCenterEngine::tr("Adding pipx to your programs");
                    s.action = [] {
                        const QString bin = home() + QStringLiteral("/.local/bin");
                        QDir().mkpath(bin);
                        QFile::remove(bin + QStringLiteral("/pipx"));
                        return QFile::link(tools() + QStringLiteral("/pipx-venv/bin/pipx"), bin + QStringLiteral("/pipx"));
                    };
                    return s;
                }()};
    if (kind == QLatin1String("rust"))
        return {get(tr("Downloading rustup"), src("rust") + QStringLiteral("/rustup/dist/x86_64-unknown-linux-gnu/rustup-init"),
                    cache + QStringLiteral("/rustup-init"), src("rust") + QStringLiteral("/rustup/dist/x86_64-unknown-linux-gnu/rustup-init.sha256")),
                run(tr("Installing Rust (rustup, cargo)"), QStringLiteral("sh"), {QStringLiteral("-c"), QStringLiteral("chmod +x \"$0\" && \"$0\" -y --no-modify-path"), cache + QStringLiteral("/rustup-init")})};
    // Conda (Miniforge) is set up in setUpThen: its newest release and its checksum come from GitHub's API.
    return {};
}

void AppCenterEngine::setUp(const QString &kind)
{
    if (kind == QLatin1String("asimahub"))
        return getAsimaHub();
    // Every set-up is Asima Setup's (D69): App Center itself only installs and removes.
    if (!m_setUpHere)
        return openSetup(kind);
    setUpThen(kind, {});
}

void AppCenterEngine::openSetup(const QString &kind)
{
    static const QHash<QString, QString> pages{{QStringLiteral("android"), QStringLiteral("android")},
                                               {QStringLiteral("windows"), QStringLiteral("windows")},
                                               {QStringLiteral("containers"), QStringLiteral("containers")}};
    const QString title = rowFor(kind).value("title").toString();
    if (m_demo || !QProcess::startDetached(QStringLiteral("asimaos-setup-asima"), {QStringLiteral("--page"), pages.value(kind, QStringLiteral("tools"))}))
        return emit toast(tr("%1 is set up in Asima Setup.").arg(title.isEmpty() ? tr("This kind of software") : title), QStringLiteral("info"));
    emit toast(tr("%1 is set up in Asima Setup, which opens now.").arg(title.isEmpty() ? tr("This kind of software") : title), QStringLiteral("info"));
}

// Asima Hub from its download (a Flatpak bundle), from the address this version ships or the one
// the person added for it (Sources), installed for everyone like any Flatpak app file.
void AppCenterEngine::getAsimaHub()
{
    if (m_demo)
        return emit toast(tr("Installing Asima Hub…"), QStringLiteral("info"));
    const QString bundle = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/AsimaHub-x86_64.flatpak");
    QDir().mkpath(QFileInfo(bundle).absolutePath());
    Step get;
    get.title = tr("Downloading Asima Hub");
    get.url = src("asimahub");
    get.path = bundle;
    Step install;
    install.title = tr("Installing Asima Hub");
    install.program = QStringLiteral("flatpak");
    install.args = {QStringLiteral("install"), QStringLiteral("--system"), QStringLiteral("-y"), QStringLiteral("--bundle"), bundle};
    Step tidy;
    tidy.title = install.title;
    tidy.action = [bundle] { QFile::remove(bundle); return true; };
    enqueue(Job{QStringLiteral("flatpak"), tr("Getting Asima Hub"), tr("Asima Hub is installed."), tr("Asima Hub could not be installed."),
                {get, install, tidy}});
}

void AppCenterEngine::setUpThen(const QString &kind, std::function<void()> then)
{
    const QString title = rowFor(kind).value("title").toString();
    if (m_demo)
        return emit toast(tr("Setting up %1…").arg(title), QStringLiteral("info"));
    const QString done = tr("%1 is set up.").arg(title), failed = tr("%1 could not be set up.").arg(title);
    // Queued as a set-up (its kind's rows load again when it is done), then whatever waits for it.
    const auto queue = [this, then](Job job) {
        job.setUp = true;
        enqueue(job);
        if (then)
            then();
    };
    const auto give_up = [this, kind](const QString &why) {
        for (const QVariantMap &waiting : m_afterSetUp.take(kind))
            dropPending(kind + QLatin1Char(':') + waiting.value("id").toString());
        emit toast(why, QStringLiteral("warn"));
    };
    if (kind == QLatin1String("node") || kind == QLatin1String("go")) {
        // The newest Node.js LTS or Go release, from its own site, checked against its checksum.
        const bool node = kind == QLatin1String("node");
        getJson(node ? src("nodejs") + QStringLiteral("/dist/index.json") : src("go") + QStringLiteral("/dl/?mode=json"), 1,
                [node, title, done, failed, queue, give_up](const QJsonDocument &d, bool ok) {
            QString url, sum, sumUrl;
            if (node) {
                for (const QJsonValue &v : d.array())
                    if (v.toObject().value(QStringLiteral("lts")).isString()) {
                        const QString ver = v.toObject().value(QStringLiteral("version")).toString();
                        url = (src("nodejs") + QStringLiteral("/dist/%1/node-%1-linux-x64.tar.xz")).arg(ver);
                        sumUrl = (src("nodejs") + QStringLiteral("/dist/%1/SHASUMS256.txt")).arg(ver);
                        break;
                    }
            } else {
                const QJsonArray releases = d.array();
                for (const QJsonValue &f : releases.isEmpty() ? QJsonArray() : releases.first().toObject().value(QStringLiteral("files")).toArray()) {
                    const QJsonObject o = f.toObject();
                    if (o.value(QStringLiteral("os")).toString() == QLatin1String("linux") && o.value(QStringLiteral("arch")).toString() == QLatin1String("amd64")
                        && o.value(QStringLiteral("kind")).toString() == QLatin1String("archive")) {
                        url = src("go") + QStringLiteral("/dl/") + o.value(QStringLiteral("filename")).toString();
                        sum = o.value(QStringLiteral("sha256")).toString();
                    }
                }
            }
            if (!ok || url.isEmpty())
                return give_up(tr("%1's download can't be found right now.").arg(title));
            const QString archive = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QLatin1Char('/') + url.section(QLatin1Char('/'), -1);
            const QString dest = tools() + (node ? QStringLiteral("/node") : QStringLiteral("/go"));
            Step get;
            get.title = tr("Downloading %1").arg(url.section(QLatin1Char('/'), -1));
            get.url = url;
            get.path = archive;
            get.sha256 = sum;
            get.sha256Url = sumUrl;
            Step unpack;
            unpack.title = tr("Unpacking %1").arg(title);
            unpack.program = QStringLiteral("sh");
            unpack.args = {QStringLiteral("-c"), QStringLiteral("rm -rf \"$1\" && mkdir -p \"$1\" && tar -xf \"$0\" -C \"$1\" --strip-components=1 && rm -f \"$0\""), archive, dest};
            queue(Job{node ? QStringLiteral("node") : QStringLiteral("go"), tr("Setting up %1").arg(title), done, failed, {get, unpack}});
        });
        return;
    }
    if (kind == QLatin1String("conda")) {
        // Miniforge's newest release, checked against the SHA-256 GitHub keeps of every file of a
        // release (since 26.9 Miniforge publishes its own .sha256 files only under the version's
        // name, so "latest/download/…sh.sha256" is gone); its own .sha256 file where GitHub has none.
        const QString repo = src("miniforge");
        static const QRegularExpression gh(QStringLiteral("^https://github\\.com/([^/]+/[^/]+?)/?$"));
        const QRegularExpressionMatch m = gh.match(repo);
        if (!m.hasMatch())
            return give_up(tr("%1's download can't be found right now.").arg(title));
        getJson(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(m.captured(1)), 1,
                [title, done, failed, queue, give_up](const QJsonDocument &d, bool ok) {
            const QJsonArray assets = d.object().value(QStringLiteral("assets")).toArray();
            const QString tag = QRegularExpression::escape(d.object().value(QStringLiteral("tag_name")).toString());
            // The installer (its plain name, or the version's), and the checksum file of either.
            const QRegularExpression installer(QStringLiteral("^Miniforge3-(%1-)?Linux-x86_64\\.sh$").arg(tag));
            const QRegularExpression checksum(QStringLiteral("^Miniforge3-(%1-)?Linux-x86_64\\.sh\\.sha256$").arg(tag));
            QString url, sum, sumUrl;
            for (const QJsonValue &v : assets) {
                const QJsonObject a = v.toObject();
                const QString n = a.value(QStringLiteral("name")).toString();
                if (url.isEmpty() && installer.match(n).hasMatch()) {
                    url = a.value(QStringLiteral("browser_download_url")).toString();
                    const QString digest = a.value(QStringLiteral("digest")).toString();   // "sha256:…"
                    if (digest.startsWith(QLatin1String("sha256:")))
                        sum = digest.mid(7);
                } else if (sumUrl.isEmpty() && checksum.match(n).hasMatch()) {
                    sumUrl = a.value(QStringLiteral("browser_download_url")).toString();
                }
            }
            if (!sum.isEmpty())
                sumUrl.clear();   // GitHub's own SHA-256 of the file is enough
            if (!ok || url.isEmpty() || (sum.isEmpty() && sumUrl.isEmpty()))
                return give_up(tr("%1's download can't be found right now.").arg(title));
            const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
            Step get;
            get.title = tr("Downloading Miniforge");
            get.url = url;
            get.path = cache + QStringLiteral("/Miniforge3.sh");
            get.sha256 = sum;
            get.sha256Url = sumUrl;
            // -u: a folder left by an earlier try is used again (Miniforge's installer refuses an
            // existing folder otherwise, so one failed try made every later one fail).
            Step install;
            install.title = tr("Installing Conda (Miniforge)");
            install.program = QStringLiteral("bash");
            install.args = {cache + QStringLiteral("/Miniforge3.sh"), QStringLiteral("-b"), QStringLiteral("-u"), QStringLiteral("-p"), home() + QStringLiteral("/miniforge3")};
            queue(Job{QStringLiteral("conda"), tr("Setting up %1").arg(title), done, failed, {get, install}});
        });
        return;
    }
    if (kind == QLatin1String("containers")) {
        // JuNest, next to Distrobox and Toolbx: Arch Linux in the home folder, no root needed.
        Step clone;
        clone.title = tr("Getting JuNest");
        clone.program = QStringLiteral("git");
        clone.args = {QStringLiteral("clone"), QStringLiteral("--depth=1"), src("junest"), home() + QStringLiteral("/.local/share/junest")};
        Step setup;
        setup.title = tr("Setting JuNest up (downloads Arch Linux)");
        setup.program = home() + QStringLiteral("/.local/share/junest/bin/junest");
        setup.args = {QStringLiteral("setup")};
        queue(Job{kind, tr("Setting up JuNest"), tr("JuNest is set up."), tr("JuNest could not be set up."), {clone, setup}});
        return;
    }
    const QList<Step> steps = setUpSteps(kind);
    if (steps.isEmpty())
        return give_up(tr("%1 can't be set up here.").arg(title));
    queue(Job{kind, tr("Setting up %1").arg(title), done, failed, steps});
}

void AppCenterEngine::freeUpSpace()
{
    // Software's leftovers, every kind at once (Stable 1.12, after Bluefin; Maintenance's storage
    // card and Asima Setup link here): runtimes no Flatpak app needs, Nix program versions older than
    // 30 days, AppImage menu entries whose file is gone and the AppImages kept from before an
    // update, and App Center's own downloads (Android apps, set-up archives).
    if (m_demo)
        return emit toast(tr("Space freed: unused runtimes, old program versions and leftovers removed."), QStringLiteral("ok"));
    auto run = [](const QString &title, const QString &prog, const QStringList &args) { Step s; s.title = title; s.program = prog; s.args = args; return s; };
    QList<Step> steps;
    if (ready(QStringLiteral("flatpak")))
        steps << run(tr("Removing Flatpak runtimes no app needs"), QStringLiteral("flatpak"), {QStringLiteral("uninstall"), QStringLiteral("--unused"), QStringLiteral("-y")});
    if (ready(QStringLiteral("nix")))
        steps << run(tr("Removing Nix program versions older than 30 days"), QStringLiteral("nix-collect-garbage"),
                     {QStringLiteral("--delete-older-than"), QStringLiteral("30d")});
    Step leftovers;
    leftovers.title = tr("Removing leftovers of AppImages and downloads");
    const QVariantList appimages = installedItems(QStringLiteral("appimage"));
    leftovers.action = [appimages] {
        for (const QVariant &v : appimages) {
            const QVariantMap m = v.toMap();
            if (!m.value("missing").toBool())
                continue;
            QFile::remove(m.value("entry").toString());
            QFile::remove(QUrl(m.value("icon").toString()).toLocalFile());
        }
        QDir(appsDir() + QStringLiteral("/.previous")).removeRecursively();
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        for (const QFileInfo &f : QDir(cache).entryInfoList({QStringLiteral("*.apk"), QStringLiteral("*.tar.*"), QStringLiteral("*.sh"),
                                                             QStringLiteral("rustup-init"), QStringLiteral("*.part")}, QDir::Files))
            QFile::remove(f.absoluteFilePath());
        return true;
    };
    steps << leftovers;
    enqueue(Job{QStringLiteral("flatpak"), tr("Freeing up space"), tr("Space freed: unused runtimes, old program versions and leftovers are gone."),
                tr("Freeing up space didn't finish."), steps});
}

void AppCenterEngine::tool(const QString &kind, const QString &t)
{
    if (m_demo)
        return emit toast(tr("Done."), QStringLiteral("ok"));
    auto run = [&](const QString &title, const QString &prog, const QStringList &args) { Step s; s.title = title; s.program = prog; s.args = args; return s; };
    if (kind == QLatin1String("flatpak") && t == QLatin1String("unused")) {
        // Moved from Asima OS Manager (D56): runtimes no app needs any more.
        enqueue(Job{kind, tr("Removing unused runtimes"), tr("Unused Flatpak runtimes removed."), tr("Cleaning up Flatpak failed."),
                    {run(tr("Removing unused runtimes"), QStringLiteral("flatpak"), {QStringLiteral("uninstall"), QStringLiteral("--unused"), QStringLiteral("-y")})}});
    } else if (kind == QLatin1String("flatpak") && t == QLatin1String("repair")) {
        // Your own installation as you; the one for everyone through Asima OS Manager's service.
        enqueue(Job{kind, tr("Repairing your Flatpak apps"), tr("Your Flatpak apps are checked and repaired."), tr("Repairing failed."),
                    {run(tr("Checking your own apps"), QStringLiteral("flatpak"), {QStringLiteral("repair"), QStringLiteral("--user")})}});
        if (!m_maintenance) {
            m_maintenance = new ServiceClient(QStringLiteral("Maintenance1"), this);
            connect(m_maintenance, &ServiceClient::failed, this, [this](const QString &m) { emit toast(m, QStringLiteral("error")); });
        }
        if (m_maintenance->available()) {
            emit toast(tr("Repairing the apps installed for everyone… this can take a few minutes."), QStringLiteral("info"));
            m_maintenance->call(QStringLiteral("RepairFlatpak"), {}, [this](const QDBusMessage &) {
                emit toast(tr("The apps installed for everyone are checked and repaired."), QStringLiteral("ok"));
                refreshInstalled();
            });
        }
    } else if (kind == QLatin1String("appimage") && t == QLatin1String("cleanup")) {
        // Menu entries and icons whose AppImage is gone.
        int n = 0;
        for (const QVariant &v : installedItems(kind)) {
            const QVariantMap m = v.toMap();
            if (!m.value("missing").toBool())
                continue;
            QFile::remove(m.value("entry").toString());
            QFile::remove(QUrl(m.value("icon").toString()).toLocalFile());
            ++n;
        }
        emit toast(n ? tr("%n menu entries without their AppImage removed.", "", n) : tr("Nothing to clean up."), QStringLiteral("ok"));
        refreshInstalled();
    } else if (kind == QLatin1String("nix") && t == QLatin1String("garbage")) {
        enqueue(Job{kind, tr("Freeing up space"), tr("Old program versions are removed."), tr("Cleaning up failed."),
                    {run(tr("Removing program versions older than 30 days"), QStringLiteral("nix-collect-garbage"),
                         {QStringLiteral("--delete-older-than"), QStringLiteral("30d")})}});
    } else if (kind == QLatin1String("android") && t == QLatin1String("launch")) {
        QProcess::startDetached(QStringLiteral("waydroid"), {QStringLiteral("show-full-ui")});
    } else if (kind == QLatin1String("android") && t == QLatin1String("stop")) {
        QProcess::startDetached(QStringLiteral("waydroid"), {QStringLiteral("session"), QStringLiteral("stop")});
        emit toast(tr("Android is stopped. It starts again when you open an Android app."), QStringLiteral("ok"));
    } else if (kind == QLatin1String("android") && t == QLatin1String("fdroid")) {
        install(appItem(QStringLiteral("android"), QStringLiteral("org.fdroid.fdroid"), QStringLiteral("F-Droid"), QString()));
    } else if (kind == QLatin1String("android") && t == QLatin1String("removeandroid")) {
        QProcess::execute(QStringLiteral("waydroid"), {QStringLiteral("session"), QStringLiteral("stop")});
        Step s;
        s.title = tr("Removing Android and its apps");
        s.unit = QStringLiteral("asimaos-android-remove.service");
        enqueue(Job{kind, s.title, tr("Android and its apps are removed."), tr("Android could not be removed."), {s}});
    } else if (kind == QLatin1String("windows") && t == QLatin1String("faugus")) {
        QProcess::startDetached(QStringLiteral("flatpak"), {QStringLiteral("run"), kFaugus});
    }
}

// ───────────────────────────────────────────────────────────────────────── updates

void AppCenterEngine::appImageUpdate(const QString &file, const QString &info, std::function<void(const QString &)> done)
{
    // The .zsync file names the newest file's SHA-1 and where it is (relative to itself).
    const auto checkZsync = [this, file, done](const QString &zsyncUrl) {
        QNetworkRequest req{QUrl(zsyncUrl)};
        req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AsimaAppCenter/0.1 (+https://github.com/asimaos/asimaos-kde)"));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(30000);
        auto *reply = m_net.get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, file, zsyncUrl, done] {
            reply->deleteLater();
            QString sha, url;
            for (const QByteArray &line : reply->readAll().split('\n')) {
                if (line.trimmed().isEmpty())
                    break;   // the header ends with an empty line; block checksums follow
                if (line.startsWith("SHA-1: "))
                    sha = QString::fromLatin1(line.mid(7).trimmed()).toLower();
                else if (line.startsWith("URL: "))
                    url = QString::fromUtf8(line.mid(5).trimmed());
            }
            const QUrl target = QUrl(zsyncUrl).resolved(QUrl(url));
            if (reply->error() != QNetworkReply::NoError || sha.isEmpty() || url.isEmpty() || target.scheme() != QLatin1String("https"))
                return done({});
            runAsync(this, QStringLiteral("sha1sum"), {file}, [sha, target, done](const QString &out, bool ok) {
                done(ok && out.section(QLatin1Char(' '), 0, 0).toLower() != sha ? target.toString() : QString());
            });
        });
    };
    const QStringList f = info.split(QLatin1Char('|'));
    if (f.value(0) == QLatin1String("zsync") && f.size() >= 2 && f.mid(1).join(QLatin1Char('|')).startsWith(QLatin1String("https://")))
        return checkZsync(f.mid(1).join(QLatin1Char('|')));
    if (f.value(0) == QLatin1String("gh-releases-zsync") && f.size() >= 5) {
        const QString release = f.at(3) == QLatin1String("latest") ? QStringLiteral("latest") : QStringLiteral("tags/") + f.at(3);
        const QRegularExpression pattern(QRegularExpression::wildcardToRegularExpression(f.at(4)));
        return getJson((src("github") + QStringLiteral("/repos/%1/%2/releases/%3")).arg(f.at(1), f.at(2), release), 6,
                       [pattern, checkZsync, done](const QJsonDocument &d, bool) {
            for (const QJsonValue &a : d.object().value(QStringLiteral("assets")).toArray())
                if (pattern.match(a.toObject().value(QStringLiteral("name")).toString()).hasMatch())
                    return checkZsync(a.toObject().value(QStringLiteral("browser_download_url")).toString());
            done({});
        });
    }
    done({});
}

void AppCenterEngine::countUpdates(const QString &kind, std::function<void(int, QStringList)> done)
{
    if (!ready(kind))
        return done(0, {});
    if (kind == QLatin1String("flatpak")) {
        runAsync(this, QStringLiteral("flatpak"), {QStringLiteral("remote-ls"), QStringLiteral("--updates"), QStringLiteral("--app"), QStringLiteral("--columns=name")},
                 [done](const QString &out, bool) { const QStringList n = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts); done(int(n.size()), n); });
    } else if (kind == QLatin1String("snap")) {
        m_snapd->request(QStringLiteral("GET"), QStringLiteral("/v2/find?select=refresh"), {}, [done](const QJsonObject &r) {
            QStringList n;
            for (const QJsonValue &v : r.value(QStringLiteral("result")).toArray())
                n << v.toObject().value(QStringLiteral("title")).toString();
            done(int(n.size()), n);
        });
    } else if (kind == QLatin1String("homebrew")) {
        runAsync(this, program(kind), {QStringLiteral("outdated"), QStringLiteral("--quiet")},
                 [done](const QString &out, bool) { const QStringList n = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts); done(int(n.size()), n); });
    } else if (kind == QLatin1String("node")) {
        runAsync(this, program(kind), {QStringLiteral("outdated"), QStringLiteral("-g"), QStringLiteral("--json")}, [done](const QString &out, bool) {
            const QStringList n = QJsonDocument::fromJson(out.toUtf8()).object().keys();
            done(int(n.size()), n);
        });
    } else if (kind == QLatin1String("appimage")) {
        // Each AppImage from GitHub against its newest release; one with its own update
        // information against the file its .zsync names (GearLever's way).
        QVariantList tracked;
        for (const QVariant &v : installedItems(kind))
            if (!v.toMap().value("repo").toString().isEmpty() || !v.toMap().value("updateInfo").toString().isEmpty())
                tracked << v;
        if (tracked.isEmpty())
            return done(0, {});
        auto names = std::make_shared<QStringList>();
        auto left = std::make_shared<int>(int(tracked.size()));
        const auto one = [names, left, done](const QString &name, bool newer) {
            if (newer)
                *names << name;
            if (--*left == 0)
                done(int(names->size()), *names);
        };
        for (const QVariant &v : tracked) {
            const QVariantMap m = v.toMap();
            if (m.value("repo").toString().isEmpty()) {
                appImageUpdate(m.value("file").toString(), m.value("updateInfo").toString(),
                               [m, one](const QString &url) { one(m.value("name").toString(), !url.isEmpty()); });
                continue;
            }
            getJson(src("github") + QStringLiteral("/repos/") + m.value("repo").toString() + QStringLiteral("/releases/latest"), 6,
                    [m, one](const QJsonDocument &d, bool ok) {
                const QString tag = d.object().value(QStringLiteral("tag_name")).toString();
                one(m.value("name").toString(), ok && !tag.isEmpty() && tag != m.value("version").toString());
            });
        }
    } else {
        done(0, {});
    }
}

void AppCenterEngine::checkUpdates()
{
    if (m_demo)
        return;
    m_updates = item({{"checking", true}, {"total", 0}, {"kinds", QVariantList{}}});
    emit updatesChanged();
    const QStringList counted{QStringLiteral("flatpak"), QStringLiteral("snap"), QStringLiteral("appimage"), QStringLiteral("homebrew"), QStringLiteral("node")};
    auto left = std::make_shared<int>(int(counted.size()));
    for (const QString &k : counted) {
        countUpdates(k, [this, k, left](int n, const QStringList &names) {
            QVariantList kinds = m_updates.value("kinds").toList();
            if (n > 0)
                kinds << item({{"kind", k}, {"title", rowFor(k).value("title")}, {"count", n}, {"names", names}});
            m_updates.insert("kinds", kinds);
            m_updates.insert("total", m_updates.value("total").toInt() + n);
            if (--*left == 0)
                m_updates.insert("checking", false);
            emit updatesChanged();
        });
    }
}

void AppCenterEngine::updateKind(const QString &kind)
{
    if (m_demo)
        return emit toast(tr("Up to date."), QStringLiteral("ok"));
    const QString title = rowFor(kind).value("title").toString();
    if (kind == QLatin1String("appimage")) {
        // From GitHub: its newest release installed again. With its own update information: the
        // newer file downloaded over it, the previous one kept aside when the person wants that.
        for (const QVariant &v : installedItems(kind)) {
            const QVariantMap m = v.toMap();
            if (!m.value("repo").toString().isEmpty()) {
                install(m);
                continue;
            }
            if (m.value("updateInfo").toString().isEmpty())
                continue;
            appImageUpdate(m.value("file").toString(), m.value("updateInfo").toString(), [this, m](const QString &url) {
                if (url.isEmpty())
                    return;
                const QString file = m.value("file").toString(), name = m.value("name").toString();
                Job job{QStringLiteral("appimage"), tr("Updating %1").arg(name), tr("%1 is up to date.").arg(name), tr("Updating %1 failed.").arg(name), {}};
                job.action = QStringLiteral("update");
                if (keepPreviousAppImages()) {
                    Step keep;
                    keep.title = tr("Keeping the previous %1").arg(name);
                    keep.action = [file] {
                        const QString dir = appsDir() + QStringLiteral("/.previous");
                        QDir().mkpath(dir);
                        const QString old = dir + QLatin1Char('/') + QFileInfo(file).fileName();
                        QFile::remove(old);
                        return QFile::copy(file, old);
                    };
                    job.steps << keep;
                }
                Step get;
                get.title = tr("Downloading %1").arg(name);
                get.url = url;
                get.path = file;
                Step exec;
                exec.title = tr("Making %1 runnable").arg(name);
                exec.action = [file] { return QFile::setPermissions(file, QFile::permissions(file) | QFileDevice::ExeOwner | QFileDevice::ExeUser); };
                job.steps << get << exec;
                enqueue(job);
            });
        }
        return;
    }
    const QList<Step> steps = updateSteps(kind);
    if (!steps.isEmpty()) {
        Job job{kind, tr("Updating %1").arg(title), tr("%1 is up to date.").arg(title), tr("Updating %1 failed.").arg(title), steps};
        job.action = QStringLiteral("update");
        enqueue(job);
    }
}

void AppCenterEngine::updateAll()
{
    for (const QString &k : kAllKinds)
        if (ready(k) && k != QLatin1String("android") && k != QLatin1String("windows"))
            updateKind(k);
}

void AppCenterEngine::checkUpdatesQuietly(std::function<void(int)> done)
{
    checkUpdates();
    auto conn = std::make_shared<QMetaObject::Connection>();
    *conn = connect(this, &AppCenterEngine::updatesChanged, this, [this, conn, done] {
        if (m_updates.value("checking").toBool())
            return;
        disconnect(*conn);
        done(m_updates.value("total").toInt());
    });
}

// ───────────────────────────────────────────────────────────────────────── app files

void AppCenterEngine::openFile(const QString &path)
{
    const QFileInfo f(QUrl(path).isLocalFile() ? QUrl(path).toLocalFile() : path);
    const QString s = f.suffix().toLower();
    QString kind, what, detail;
    if (s == QLatin1String("flatpakref")) {
        kind = QStringLiteral("flatpak"), what = tr("A Flatpak app from its own site");
        detail = tr("Installs the app this file points to, sandboxed, for everyone on this computer.");
    } else if (s == QLatin1String("flatpak")) {
        kind = QStringLiteral("flatpak"), what = tr("A Flatpak app in one file");
        detail = tr("Installs the app from this file, sandboxed. It updates from its own site, if it names one.");
    } else if (s == QLatin1String("snap")) {
        kind = QStringLiteral("snap"), what = tr("A snap");
        detail = tr("Installed from this file, it isn't checked by the Snap Store and doesn't update by itself. Install only snaps you trust.");
    } else if (s == QLatin1String("appimage")) {
        kind = QStringLiteral("appimage"), what = tr("An AppImage");
        detail = tr("Moves to your Applications folder and appears in the app menu. It runs without a sandbox: only open AppImages you trust.");
    } else if (s == QLatin1String("apk")) {
        kind = QStringLiteral("android"), what = tr("An Android app");
        detail = ready(QStringLiteral("android")) ? tr("Installs it in Android (Waydroid); it then appears in your app menu.")
                                                 : tr("Android needs to be set up first (Installed → Android).");
    } else if (s == QLatin1String("exe") || s == QLatin1String("msi")) {
        kind = QStringLiteral("windows"), what = tr("A Windows program");
        detail = ready(QStringLiteral("windows")) ? tr("Runs it in Faugus Launcher (Proton). Not every Windows program works.")
                                                 : tr("Windows programs need Faugus Launcher: set it up in Asima Setup first.");
    }
    m_file = item({{"path", f.absoluteFilePath()}, {"name", f.fileName()}, {"kind", kind}, {"title", what}, {"detail", detail},
                   {"size", double(f.size())}, {"ok", f.isFile() && !kind.isEmpty()},
                   {"problem", !f.isFile() ? tr("The file can't be found.") : kind.isEmpty() ? tr("This kind of file isn't an app Asima App Center knows.") : QString()}});
    emit fileChanged();
}

bool AppCenterEngine::keepPreviousAppImages() const
{
    return QSettings().value(QStringLiteral("appimageKeepPrevious")).toBool();
}

void AppCenterEngine::setKeepPreviousAppImages(bool on)
{
    QSettings().setValue(QStringLiteral("appimageKeepPrevious"), on);
    emit installedChanged();
}

void AppCenterEngine::openDropped(const QUrl &url)
{
    openFile(url.isLocalFile() ? url.toLocalFile() : url.toString());
}

void AppCenterEngine::installFile(bool asCommand)
{
    const QString path = m_file.value("path").toString(), kind = m_file.value("kind").toString(), name = m_file.value("name").toString();
    if (!m_file.value("ok").toBool())
        return;
    if (m_demo)
        return emit toast(tr("%1 is installed.").arg(name), QStringLiteral("ok"));
    const QString suffix = QFileInfo(path).suffix().toLower();
    auto run = [&](const QString &prog, const QStringList &args) { Step s; s.title = tr("Installing %1").arg(name); s.program = prog; s.args = args; return s; };
    QList<Step> steps;
    if (suffix == QLatin1String("flatpakref"))
        steps << run(QStringLiteral("flatpak"), {QStringLiteral("install"), QStringLiteral("--system"), QStringLiteral("-y"), QStringLiteral("--from"), path});
    else if (suffix == QLatin1String("flatpak"))
        steps << run(QStringLiteral("flatpak"), {QStringLiteral("install"), QStringLiteral("--system"), QStringLiteral("-y"), QStringLiteral("--bundle"), path});
    else if (suffix == QLatin1String("snap"))
        steps << run(QStringLiteral("pkexec"), {QStringLiteral("snap"), QStringLiteral("install"), QStringLiteral("--dangerous"), path});
    else if (suffix == QLatin1String("apk"))
        steps << run(QStringLiteral("waydroid"), {QStringLiteral("app"), QStringLiteral("install"), path});
    else if (kind == QLatin1String("windows"))
        // Faugus Launcher runs a program file it is given (its maintainer's way), in its own prefix.
        steps << run(QStringLiteral("flatpak"), {QStringLiteral("run"), QStringLiteral("--file-forwarding"), kFaugus,
                                                 QStringLiteral("@@"), path, QStringLiteral("@@")});
    else if (kind == QLatin1String("appimage")) {
        const QString s = slug(QFileInfo(path).completeBaseName());
        const QString dest = appsDir() + QLatin1Char('/') + s + QStringLiteral(".AppImage");
        Step move;
        move.title = tr("Adding %1 to your apps").arg(name);
        move.action = [path, dest, s, name, asCommand] {
            QDir().mkpath(appsDir());
            if (path != dest && !QFile::rename(path, dest) && !QFile::copy(path, dest))
                return false;
            QFile::setPermissions(dest, QFile::permissions(dest) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
            // A command-line AppImage as a command in the terminal (~/.local/bin is on the PATH).
            QString command;
            if (asCommand) {
                command = home() + QStringLiteral("/.local/bin/") + s;
                QDir().mkpath(home() + QStringLiteral("/.local/bin"));
                QFile::remove(command);
                if (!QFile::link(dest, command))
                    command.clear();
            }
            QDir().mkpath(menuDir());
            QFile f(menuDir() + QStringLiteral("/asimaos-appimage-") + s + QStringLiteral(".desktop"));
            if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                return false;
            const QString title = QFileInfo(name).completeBaseName();
            // Its own update information, so App Center can update it (GearLever's way).
            const QString update = appImageUpdateInfo(dest);
            f.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=%1\nExec=\"%2\" %U\nIcon=application-x-executable\nCategories=Utility;\nTerminal=false\n"
                                   "X-AsimaOS-AppImage=%2\nX-AsimaOS-Name=%1\n").arg(title, dest).toUtf8());
            if (!update.isEmpty())
                f.write(QStringLiteral("X-AsimaOS-UpdateInfo=%1\n").arg(update).toUtf8());
            if (!command.isEmpty())
                f.write(QStringLiteral("X-AsimaOS-Command=%1\n").arg(command).toUtf8());
            return true;
        };
        steps << move;
    }
    const Job job{kind, tr("Installing %1").arg(name), tr("%1 is installed.").arg(name), tr("%1 could not be installed.").arg(name), steps};
    // Android and Windows programs are set up in Asima Setup first (D69).
    if ((kind == QLatin1String("android") || kind == QLatin1String("windows")) && !ready(kind))
        return openSetup(kind);
    enqueue(job);
}

void AppCenterEngine::openUrl(const QString &url)
{
    QDesktopServices::openUrl(QUrl(url));
}

void AppCenterEngine::openUpdater()
{
    if (m_demo || !QProcess::startDetached(QStringLiteral("asimaos-updater"), {}))
        emit toast(tr("Opens Asima Updater."), QStringLiteral("info"));
}

// ───────────────────────────────────────────────────────────────────────── caches in memory

namespace {
// Game launchers and Wine keep large shader and download caches: they stay on the disk.
const QStringList kCachesOnDisk{QStringLiteral("com.valvesoftware.Steam"), QStringLiteral("com.heroicgameslauncher.hgl"),
                                QStringLiteral("net.lutris.Lutris"), QStringLiteral("io.github.Faugus.faugus-launcher"),
                                QStringLiteral("org.prismlauncher.PrismLauncher")};

QString settingsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/asimaos/appcenter.conf");
}

QString appCache(const QString &id)
{
    return QStringLiteral("/run/asimaos/appcache/%1/%2").arg(::getuid()).arg(id);
}

// Whether this person's Flatpak override for the app already points its cache to memory.
bool cacheOverridden(const QString &id)
{
    QFile f(share() + QStringLiteral("/flatpak/overrides/") + id);
    return f.open(QIODevice::ReadOnly) && f.readAll().contains(("XDG_CACHE_HOME=" + appCache(id)).toUtf8());
}
} // namespace

bool AppCenterEngine::cachesInMemory() const
{
    if (m_demo)
        return m_demoCaches;
    return QSettings(settingsFile(), QSettings::IniFormat).value(QStringLiteral("Flatpak/CachesInMemory"), false).toBool();
}

void AppCenterEngine::setCachesInMemory(bool on)
{
    if (m_demo) {
        m_demoCaches = on;
        emit installedChanged();
        return;
    }
    QSettings(settingsFile(), QSettings::IniFormat).setValue(QStringLiteral("Flatpak/CachesInMemory"), on);
    applyCaches(installedItems(QStringLiteral("flatpak")), on);
    emit installedChanged();
    emit toast(on ? tr("Apps keep their caches in memory from their next start.") : tr("Apps keep their caches on the disk again from their next start."),
               QStringLiteral("ok"));
}

// A Flatpak override per app (this person's own): its XDG_CACHE_HOME in the memory place, which
// the sandbox may use (created when the app starts). Turned off: the override's two entries go.
void AppCenterEngine::applyCaches(const QVariantList &apps, bool on)
{
    if (!QFileInfo(QStringLiteral("/run/asimaos/appcache/%1").arg(::getuid())).isDir() && on)
        return;   // not signed in through systemd: no place in memory
    for (const QVariant &v : apps) {
        const QString id = v.toMap().value("id").toString();
        if (kCachesOnDisk.contains(id) || !validName(id) || (on && cacheOverridden(id)))
            continue;
        const QStringList args = on ? QStringList{QStringLiteral("override"), QStringLiteral("--user"),
                                                  QStringLiteral("--env=XDG_CACHE_HOME=") + appCache(id),
                                                  QStringLiteral("--filesystem=") + appCache(id) + QStringLiteral(":create"), id}
                                    : QStringList{QStringLiteral("override"), QStringLiteral("--user"), QStringLiteral("--unset-env=XDG_CACHE_HOME"),
                                                  QStringLiteral("--nofilesystem=") + appCache(id), id};
        runAsync(this, QStringLiteral("flatpak"), args, [](const QString &, bool) {});
    }
}

// ───────────────────────────────────────────────────────────────────────── the job runner

QVariantMap AppCenterEngine::job() const
{
    const bool busy = !m_jobs.isEmpty();
    QVariantList queue;
    for (qsizetype i = 0; i < m_jobs.size(); ++i)
        queue << item({{"index", int(i)}, {"key", m_jobs.at(i).pendingKey}, {"kind", m_jobs.at(i).kind}, {"setUp", m_jobs.at(i).setUp},
                       {"title", m_jobs.at(i).title},
                       {"action", m_jobs.at(i).action.isEmpty() ? QStringLiteral("other") : m_jobs.at(i).action},
                       {"running", i == 0}});
    return item({{"busy", busy}, {"title", busy ? m_jobs.first().title : QString()}, {"detail", m_detail},
                 {"percent", jobPercent()}, {"waiting", busy ? int(m_jobs.size()) - 1 : 0}, {"cancelling", busy && m_cancelling},
                 {"queue", queue}});
}

// How far the running change is, 0–100, from its steps and what the tool says of the step it is
// on; -1 while that can't be known (one step, and a tool that doesn't say).
int AppCenterEngine::jobPercent() const
{
    if (m_jobs.isEmpty() || m_step < 0)
        return -1;
    const int n = int(m_jobs.first().steps.size());
    if (n <= 0 || (n == 1 && m_percent < 0))
        return -1;
    const double within = m_percent < 0 ? 0.0 : m_percent / 100.0;
    return qBound(0, int(100 * (qMin(m_step, n) + within) / n), 100);
}

// Flatpak's progress line ("Installing 2/3… ▍  45%  1.2 MB/s", in the person's language): the
// words before the bar, and the share done over every part it installs.
static bool flatpakProgress(const QString &line, QString *text, int *percent)
{
    static const QRegularExpression re(QStringLiteral("^(.*?(\\d+)/(\\d+)\\S*)\\s.*?(\\d{1,3})\\s?%"));
    const QRegularExpressionMatch m = re.match(line);
    if (!m.hasMatch())
        return false;
    const int part = m.captured(2).toInt(), parts = m.captured(3).toInt(), p = m.captured(4).toInt();
    if (parts <= 0 || part < 1 || part > parts || p > 100)
        return false;
    *text = m.captured(1).trimmed();
    *percent = int(100 * ((part - 1) + p / 100.0) / parts);
    return true;
}

void AppCenterEngine::enqueue(const Job &job)
{
    m_jobs << job;
    emit jobChanged();
    if (m_jobs.size() == 1)
        runNext();
}

void AppCenterEngine::runNext()
{
    if (m_jobs.isEmpty())
        return;
    m_step = 0;
    Job &job = m_jobs.first();
    if (job.prepare) {
        job.steps = job.prepare();
        if (job.steps.isEmpty())
            return stepDone(false, tr("Its kind of software isn't set up."));
    }
    runStep();
}

void AppCenterEngine::runStep()
{
    Job &job = m_jobs.first();
    if (m_cancelling)
        return stepDone(false);
    if (m_step >= job.steps.size())
        return stepDone(true);
    const Step &s = job.steps.at(m_step);
    m_detail = s.title;
    m_percent = -1;
    emit jobChanged();
    if (s.action) {
        const bool ok = s.action();
        QTimer::singleShot(0, this, [this, ok] { ok ? (++m_step, runStep()) : stepDone(false); });
        return;
    }
    if (!s.snapMethod.isEmpty()) {
        m_snapd->change(s.snapMethod, s.snapPath, s.snapBody, [this](bool ok, const QString &message) {
            ok ? (++m_step, runStep()) : stepDone(false, message);
        }, [this](int percent) {
            m_percent = percent;
            emit jobChanged();
        });
        return;
    }
    if (!s.unit.isEmpty()) {
        // A system unit: polkit asks for the administrator's password, then it runs to its end.
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"),
                                                        QStringLiteral("org.freedesktop.systemd1.Manager"), QStringLiteral("StartUnit"));
        m << s.unit << QStringLiteral("replace");
        m.setInteractiveAuthorizationAllowed(true);
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 10 * 60 * 1000), this);
        const QString unit = s.unit;
        m_unitRunning = unit;
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, unit] {
            const QDBusPendingReply<QDBusObjectPath> r = *w;
            w->deleteLater();
            if (r.isError())
                return stepDone(false, r.error().message());
            // Waits for the unit to finish (it is a oneshot).
            auto *poll = new QTimer(this);
            poll->setInterval(2000);
            connect(poll, &QTimer::timeout, this, [this, poll, unit] {
                const QString state = Util::run(QStringLiteral("systemctl"), {QStringLiteral("show"), QStringLiteral("-P"), QStringLiteral("ActiveState"), unit}).trimmed();
                if (state == QLatin1String("activating") || state == QLatin1String("deactivating"))
                    return;
                poll->deleteLater();
                state == QLatin1String("failed") ? stepDone(false, tr("%1 failed.").arg(unit)) : (++m_step, runStep());
            });
            poll->start();
        });
        return;
    }
    if (!s.url.isEmpty()) {
        QDir().mkpath(QFileInfo(s.path).absolutePath());
        QNetworkRequest req{QUrl(s.url)};
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AsimaAppCenter/0.1"));
        auto *reply = m_net.get(req);
        m_reply = reply;
        auto file = std::make_shared<QFile>(s.path + QStringLiteral(".part"));
        if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate))
            return stepDone(false, tr("%1 can't be written.").arg(s.path));
        connect(reply, &QNetworkReply::readyRead, this, [reply, file] { file->write(reply->readAll()); });
        connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
            const int percent = total > 0 ? int(100 * got / total) : -1;
            if (percent != m_percent) {
                m_percent = percent;
                emit jobChanged();
            }
        });
        const QString path = s.path, sum = s.sha256, sumUrl = s.sha256Url;
        connect(reply, &QNetworkReply::finished, this, [this, reply, file, path, sum, sumUrl] {
            file->write(reply->readAll());
            file->close();
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                QFile::remove(file->fileName());
                // The address the person added for this download's source, once.
                Step &step = m_jobs.first().steps[m_step];
                if (const QString alt = alternative(step.url); !alt.isEmpty()) {
                    step.url = alt;
                    if (const QString altSum = alternative(step.sha256Url); !altSum.isEmpty())
                        step.sha256Url = altSum;
                    return runStep();
                }
                return stepDone(false, reply->errorString());
            }
            // The checksum, when the download has one (given, or in a checksum file).
            auto finish = [this, file, path](const QString &expected) {
                if (!expected.isEmpty()) {
                    QFile f(file->fileName());
                    QCryptographicHash h(QCryptographicHash::Sha256);
                    if (!f.open(QIODevice::ReadOnly) || !h.addData(&f) || h.result().toHex() != expected.toLatin1().toLower()) {
                        QFile::remove(file->fileName());
                        return stepDone(false, tr("The download doesn't match its checksum."));
                    }
                }
                QFile::remove(path);
                QFile::rename(file->fileName(), path) ? (++m_step, runStep()) : stepDone(false, tr("%1 can't be written.").arg(path));
            };
            if (sumUrl.isEmpty())
                return finish(sum);
            QNetworkRequest sumReq{QUrl(sumUrl)};
            sumReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
            sumReq.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AsimaAppCenter/0.1"));
            auto *sums = m_net.get(sumReq);
            m_reply = sums;
            connect(sums, &QNetworkReply::finished, this, [this, sums, finish, path, file] {
                sums->deleteLater();
                // A checksum file that can't be fetched is said so: never compared with an error page.
                if (sums->error() != QNetworkReply::NoError) {
                    QFile::remove(file->fileName());
                    return stepDone(false, tr("Its checksum couldn't be downloaded (%1).").arg(sums->errorString()));
                }
                // "<hash>  <name>" lines: the one for this file, or the only one; a hash is 64 hex digits.
                static const QRegularExpression sha(QStringLiteral("^[0-9a-fA-F]{64}$"));
                const QString name = QFileInfo(path).fileName();
                QString hash;
                for (const QString &l : QString::fromUtf8(sums->readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                    const QString h = l.section(QLatin1Char(' '), 0, 0).trimmed();
                    if (sha.match(h).hasMatch() && (hash.isEmpty() || l.contains(name)))
                        hash = h;
                }
                if (hash.isEmpty()) {
                    QFile::remove(file->fileName());
                    return stepDone(false, tr("Its checksum file holds no checksum."));
                }
                finish(hash);
            });
        });
        return;
    }
    m_process = new QProcess(this);
    // Its own process group: Cancel sends Ctrl+C to the step and every program it started.
    m_process->setChildProcessModifier([] { ::setpgid(0, 0); });
    m_process->setProcessEnvironment(toolEnv());
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    // Nobody answers a question here: a tool that asks one reads the end of its input and stops.
    m_process->setStandardInputFile(QProcess::nullDevice());
    QProcess *p = m_process;
    const bool flatpak = s.program == QLatin1String("flatpak");
    connect(p, &QProcess::readyRead, this, [this, p, flatpak] {
        const QStringList lines = QString::fromUtf8(p->readAll()).split(QRegularExpression(QStringLiteral("[\r\n]")), Qt::SkipEmptyParts);
        const QString line = lines.isEmpty() ? QString() : lines.last().trimmed();
        if (line.isEmpty())
            return;
        QString text;
        int percent = -1;
        if (flatpak && flatpakProgress(line, &text, &percent)) {
            m_detail = text.left(160);
            m_percent = percent;
        } else {
            m_detail = line.left(160);
        }
        emit jobChanged();
    });
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        status == QProcess::NormalExit && code == 0 ? (++m_step, runStep()) : stepDone(false, m_detail);
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            p->deleteLater();
            stepDone(false, tr("%1 could not be started.").arg(p->program()));
        }
    });
    p->start(s.program, s.args);
}

void AppCenterEngine::stepDone(bool ok, const QString &detail)
{
    if (m_jobs.isEmpty())
        return;
    const Job job = m_jobs.takeFirst();
    if (!job.pendingKey.isEmpty())
        m_pending.remove(job.pendingKey);
    const bool cancelled = m_cancelling;
    m_cancelling = false;
    m_reply = nullptr;
    m_unitRunning.clear();
    m_detail.clear();
    m_percent = -1;
    m_step = -1;
    const QString message = cancelled ? tr("Cancelled: %1").arg(job.title)
                            : ok      ? job.done
                                      : (detail.isEmpty() ? job.failed : job.failed + QLatin1Char(' ') + detail);
    emit toast(message, cancelled ? QStringLiteral("info") : ok ? QStringLiteral("ok") : QStringLiteral("error"));
    emit jobFinished(job.title, message, ok && !cancelled);
    addHistory(job.title, message, ok && !cancelled);
    emit jobChanged();
    if (cancelled && job.setUp) {
        // The installs that waited for this set-up go too.
        for (qsizetype i = m_jobs.size() - 1; i >= 0; --i)
            if (m_jobs.at(i).kind == job.kind && m_jobs.at(i).prepare) {
                dropPending(m_jobs.at(i).pendingKey);
                m_jobs.removeAt(i);
            }
        emit jobChanged();
    }
    if (job.setUp) {
        m_setUpQueued.remove(job.kind);
        if (ok)
            loadRows();   // its rows show apps instead of "set it up"
    }
    if (job.kind == QLatin1String("flatpak"))
        refreshSources();   // a remote added, removed, switched off or on
    refreshInstalled();
    if (ok && job.title.startsWith(tr("Updating")))
        checkUpdates();
    if (!m_jobs.isEmpty())
        runNext();
}

void AppCenterEngine::cancel(int index)
{
    if (index < 0 || index >= m_jobs.size())
        return;
    if (index > 0) {
        const Job job = m_jobs.takeAt(index);
        dropPending(job.pendingKey);
        if (job.setUp) {
            m_setUpQueued.remove(job.kind);
            for (qsizetype i = m_jobs.size() - 1; i >= 1; --i)
                if (m_jobs.at(i).kind == job.kind && m_jobs.at(i).prepare) {
                    dropPending(m_jobs.at(i).pendingKey);
                    m_jobs.removeAt(i);
                }
        }
        const QString message = tr("Cancelled: %1").arg(job.title);
        addHistory(job.title, message, false);
        emit toast(message, QStringLiteral("info"));
        emit jobChanged();
        return;
    }
    if (m_cancelling)
        return;
    m_cancelling = true;
    emit jobChanged();
    if (m_process && m_process->state() != QProcess::NotRunning) {
        // Ctrl+C first, as in a terminal: Flatpak, pipx, npm, cargo, Nix and the scripts stop
        // cleanly; then firmer, if a program doesn't listen.
        const pid_t group = pid_t(m_process->processId());
        ::kill(-group, SIGINT);
        QPointer<QProcess> p = m_process;
        QTimer::singleShot(8000, this, [p, group] {
            if (p && p->state() != QProcess::NotRunning)
                ::kill(-group, SIGTERM);
        });
        QTimer::singleShot(16000, this, [p, group] {
            if (p && p->state() != QProcess::NotRunning)
                ::kill(-group, SIGKILL);
        });
    } else if (m_reply && m_reply->isRunning()) {
        m_reply->abort();
    } else if (!m_unitRunning.isEmpty()) {
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"),
                                                        QStringLiteral("org.freedesktop.systemd1.Manager"), QStringLiteral("StopUnit"));
        m << m_unitRunning << QStringLiteral("replace");
        m.setInteractiveAuthorizationAllowed(true);
        QDBusConnection::systemBus().asyncCall(m);
    } else if (m_snapd) {
        m_snapd->abortRunning();
    }
    // A step inside App Center itself is over in a moment; the next step isn't started (runStep).
}

void AppCenterEngine::cancelPending(const QString &key)
{
    for (qsizetype i = 0; i < m_jobs.size(); ++i)
        if (!key.isEmpty() && m_jobs.at(i).pendingKey == key)
            return cancel(int(i));
}

// ───────────────────────────────────────────────────────────────────────── HTTPS with a cache

QString AppCenterEngine::cacheFile(const QString &url) const
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/http/")
           + QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha1).toHex());
}

void AppCenterEngine::getJson(const QString &url, int maxAgeHours, std::function<void(const QJsonDocument &, bool)> done, const QByteArray &postJson)
{
    const QString file = cacheFile(url + QString::fromUtf8(postJson));
    const QFileInfo cached(file);
    auto fromCache = [file]() {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()) : QJsonDocument();
    };
    if (cached.exists() && cached.lastModified().secsTo(QDateTime::currentDateTime()) < qint64(maxAgeHours) * 3600)
        return done(fromCache(), true);
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AsimaAppCenter/0.1 (+https://github.com/asimaos/asimaos-kde)"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(30000);
    QNetworkReply *reply;
    if (postJson.isEmpty()) {
        reply = m_net.get(req);
    } else {
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        reply = m_net.post(req, postJson);
    }
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, done, fromCache, url, maxAgeHours, postJson] {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        const QJsonDocument d = QJsonDocument::fromJson(body);
        if (reply->error() == QNetworkReply::NoError && !d.isNull()) {
            QDir().mkpath(QFileInfo(file).absolutePath());
            QFile f(file);
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                f.write(body);
            return done(d, true);
        }
        // The shipped address didn't answer: the address the person added for it, if any.
        if (const QString alt = alternative(url); !alt.isEmpty())
            return getJson(alt, maxAgeHours, done, postJson);
        // Offline or refused: the last answer, if there is one.
        const QJsonDocument old = fromCache();
        done(old, false);
    });
}

// ───────────────────────────────────────────────────────────────────────── demo

void AppCenterEngine::loadDemo()
{
    auto demo = [](const QString &kind, const QString &id, const QString &name, const QString &summary, const QString &icon) {
        return appItem(kind, id, name, summary, icon);
    };
    const QHash<QString, QVariantList> sample{
        {QStringLiteral("flatpak"), {demo("flatpak", "org.mozilla.firefox", "Firefox", "Fast, private and safe web browser", "internet-web-browser"),
                                     demo("flatpak", "com.valvesoftware.Steam", "Steam", "Launcher for the Steam software distribution service", "applications-games"),
                                     demo("flatpak", "org.gimp.GIMP", "GIMP", "Create images and edit photographs", "applications-graphics"),
                                     demo("flatpak", "org.libreoffice.LibreOffice", "LibreOffice", "The LibreOffice productivity suite", "applications-office"),
                                     demo("flatpak", "org.kde.kdenlive", "Kdenlive", "Video editing for everyone", "kdenlive"),
                                     demo("flatpak", "org.kde.digikam", "digiKam", "Manage, edit and share your photos", "digikam")}},
        {QStringLiteral("snap"), {demo("snap", "spotify", "Spotify", "Music for everyone", "applications-multimedia"),
                                  demo("snap", "code", "Visual Studio Code", "Code editing. Redefined.", "applications-development"),
                                  demo("snap", "postman", "Postman", "API development environment", "applications-internet")}},
        {QStringLiteral("appimage"), {demo("appimage", "Krita", "Krita", "Digital painting", "applications-graphics"),
                                      demo("appimage", "Kdenlive", "Kdenlive", "Video editor", "kdenlive"),
                                      demo("appimage", "Joplin", "Joplin", "Notes and to-dos", "accessories-text-editor")}},
        {QStringLiteral("android"), {demo("android", "org.fdroid.fdroid", "F-Droid", "The free Android app store", "smartphone"),
                                     demo("android", "org.mozilla.fennec_fdroid", "Fennec", "Browse the web", "internet-web-browser")}},
        {QStringLiteral("windows"), {demo("windows", "Battle.net", "Battle.net", "Blizzard's games, in Faugus Launcher", "applications-games")}},
        {QStringLiteral("containers"), {demo("containers", "ubuntu-dev", "ubuntu-dev", "Distrobox · Ubuntu 24.04", "virtual-desktops")}},
        {QStringLiteral("nix"), {demo("nix", "neovim", "neovim", "Vim-fork focused on extensibility", "utilities-terminal"),
                                 demo("nix", "ripgrep", "ripgrep", "Fast line-oriented search", "utilities-terminal")}},
        {QStringLiteral("python"), {demo("python", "httpie", "httpie", "Command-line HTTP client", "utilities-terminal")}},
        {QStringLiteral("node"), {demo("node", "typescript", "typescript", "TypeScript language", "utilities-terminal")}},
        {QStringLiteral("rust"), {demo("rust", "bat", "bat", "A cat clone with wings", "utilities-terminal")}},
        {QStringLiteral("go"), {demo("go", "gopls", "gopls", "The Go language server", "utilities-terminal")}},
    };
    if (m_installedIds.isEmpty()) {
        m_installedIds.insert(QStringLiteral("flatpak"), {QStringLiteral("org.mozilla.firefox"), QStringLiteral("com.valvesoftware.Steam")});
        m_installedIds.insert(QStringLiteral("android"), {QStringLiteral("org.fdroid.fdroid")});
        m_installedIds.insert(QStringLiteral("containers"), {QStringLiteral("ubuntu-dev")});
        m_installedIds.insert(QStringLiteral("nix"), {QStringLiteral("neovim"), QStringLiteral("ripgrep")});
        m_installedIds.insert(QStringLiteral("python"), {QStringLiteral("httpie")});
        m_installedIds.insert(QStringLiteral("windows"), {QStringLiteral("Battle.net")});
        m_installed.clear();
        for (const QString &k : kAllKinds) {
            QVariantList items;
            for (const QVariant &v : sample.value(k))
                if (m_installedIds.value(k).contains(v.toMap().value("id").toString()))
                    items << v;
            QVariantMap row = rowFor(k);
            QVariantList list = items;
            markInstalled(list);
            row.insert("items", list);
            row.insert("ready", ready(k));
            row.insert("tools", k == QLatin1String("flatpak") ? QVariantList{item({{"id", "unused"}, {"title", tr("Remove unused runtimes")}}),
                                                                           item({{"id", "repair"}, {"title", tr("Repair")}})}
                                                              : QVariantList{});
            m_installed << row;
        }
        m_updates = item({{"checking", false}, {"total", 5},
                          {"kinds", QVariantList{item({{"kind", "flatpak"}, {"title", tr("Flatpak")}, {"count", 4},
                                                       {"names", QStringList{"Firefox", "Steam", "Mesa", "KDE Frameworks"}}}),
                                                 item({{"kind", "snap"}, {"title", tr("Snap")}, {"count", 1}, {"names", QStringList{"Spotify"}}})}}});
    }
    for (QVariant &r : m_rows) {
        QVariantMap m = r.toMap();
        const QString k = m.value("kind").toString();
        QVariantList list;
        for (const QVariant &v : sample.value(k)) {
            const QVariantMap a = v.toMap();
            if (m_query.isEmpty() || a.value("name").toString().contains(m_query, Qt::CaseInsensitive))
                list << a;
        }
        markInstalled(list);
        m.insert("items", list);
        m.insert("state", !ready(k) ? QStringLiteral("setup") : list.isEmpty() ? QStringLiteral("empty") : QStringLiteral("ready"));
        r = m;
    }
    emit rowsChanged();
    emit installedChanged();
    emit updatesChanged();
}

void AppCenterEngine::setDemoState(const QString &state)
{
    if (state == QLatin1String("file")) {
        openFile(QStringLiteral("/home/asha/Downloads/Obsidian-1.9.12.AppImage"));
        m_file.insert(QStringLiteral("size"), 128.4e6);   // a sample: the file isn't really there
        m_file.insert(QStringLiteral("ok"), true);
        m_file.insert(QStringLiteral("problem"), QString());
        emit fileChanged();
    }
    if (state == QLatin1String("search"))
        search(QStringLiteral("o"));
    // A Flatpak app's details page.
    if (state == QLatin1String("details"))
        showDetails(Util::item({{"kind", "flatpak"}, {"kindTitle", tr("Flatpak")}, {"id", "org.kde.krita"}, {"name", "Krita"},
                                {"icon", "krita"}, {"summary", tr("Digital painting, creative freedom")}, {"version", "5.3.1"}}));
    if (state == QLatin1String("busy")) {
        m_jobs << Job{QStringLiteral("flatpak"), tr("Installing GIMP"), QString(), QString(), {Step{}}};
        m_step = 0;
        m_percent = 42;
        m_detail = tr("Installing 2/2…");
        emit jobChanged();
    }
}
