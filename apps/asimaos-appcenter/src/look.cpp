// Asima Hub's requests to App Center (Stable 1.12, the owner's answers of 2 Dec): the app groups'
// Flatpaks the person ticked in the Hub, and "Reinvent Asima OS UI", a look from the Hub's signed
// feed (a KDE global theme and its parts, KWin scripts, a few settings) put into the person's home
// with KDE's own tools, and taken out again with Undo. The Hub's sandbox reaches only App Center's
// session service, and App Center asks the person before it changes anything. The addresses come
// from the Hub each time (checked against the feed's SHA-256); none is built in.

#include "appcenterengine.h"
#include "util.h"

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
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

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
};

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

// ───────────────────────────────────────────────────────────────────────── app groups

void AppCenterEngine::requestInstall(const QStringList &apps)
{
    QVariantList items;
    for (const QString &a : apps.mid(0, 40)) {
        const QString kind = a.section(QLatin1Char(':'), 0, 0), id = a.section(QLatin1Char(':'), 1, 1);
        const QString name = a.section(QLatin1Char(':'), 2).trimmed().left(80);
        if (kind == QLatin1String("flatpak") && kIdRx.match(id).hasMatch())
            items << item({{"kind", kind}, {"id", id}, {"name", name.isEmpty() ? id : name}});
    }
    if (!items.isEmpty())
        emit installRequested(items);
}

void AppCenterEngine::installAll(const QVariantList &items)
{
    for (const QVariant &it : items)
        install(it.toMap());
}

// ───────────────────────────────────────────────────────────────────────── the look

QVariantMap AppCenterEngine::look() const
{
    const QJsonObject state = readState();
    if (state.value("id").toString().isEmpty())
        return {};
    return item({{"id", state.value("id").toString()}, {"title", state.value("title").toString()}});
}

void AppCenterEngine::requestLook(const QString &json)
{
    const QVariantMap look = checkedLook(QJsonDocument::fromJson(json.toUtf8()).object());
    if (look.isEmpty())
        return emit toast(tr("Asima Hub sent a look that can't be used."), QStringLiteral("warn"));
    emit lookRequested(look);
}

void AppCenterEngine::requestUndoLook()
{
    if (!look().isEmpty())
        emit undoLookRequested();
}

void AppCenterEngine::applyLook(const QVariantMap &look)
{
    if (m_demo)
        return emit toast(tr("%1 is applied.").arg(look.value("title").toString()), QStringLiteral("ok"));
    const QString title = look.value("title").toString();
    const QString dir = workDir();
    Job job;
    job.kind = QStringLiteral("look");
    job.title = tr("Applying %1").arg(title);
    job.done = tr("%1 is applied. Asima Hub or Installed here can undo it.").arg(title);
    job.failed = tr("%1 could not be applied completely. Undo puts your earlier look back.").arg(title);
    auto action = [&](const QString &stepTitle, std::function<bool()> f) {
        Step s;
        s.title = stepTitle;
        s.action = std::move(f);
        job.steps << s;
    };
    auto run = [&](const QString &stepTitle, const QStringList &command) {
        Step s;
        s.title = stepTitle;
        s.program = command.first();
        s.args = command.mid(1);
        job.steps << s;
    };
    action(tr("Getting ready"), [dir] {
        QDir(dir).removeRecursively();
        return QDir().mkpath(dir + QStringLiteral("/x"));
    });
    for (const QVariant &v : look.value("files").toList()) {
        const QVariantMap f = v.toMap();
        Step s;
        s.title = tr("Downloading %1").arg(title);
        s.url = f.value("url").toString();
        s.path = dir + QLatin1Char('/') + f.value("name").toString();
        s.sha256 = f.value("sha256").toString();
        job.steps << s;
        const QString into = dir + QStringLiteral("/x/") + f.value("name").toString();
        action(tr("Unpacking %1").arg(title), [into] { return QDir().mkpath(into); });
        run(tr("Unpacking %1").arg(title), {QStringLiteral("bsdtar"), QStringLiteral("-xf"), s.path, QStringLiteral("-C"), into});
    }
    // What Undo puts back, kept before anything changes; a second look keeps the first one's
    // record, so Undo always goes back to the look before Asima Hub's.
    const QVariantList parts = look.value("parts").toList(), settings = look.value("settings").toList();
    action(tr("Keeping your current look for Undo"), [look, parts, settings] {
        QJsonObject state = readState();
        QJsonArray undo = state.value("undo").toArray(), added = state.value("added").toArray();
        QSet<QString> kept;
        for (const QJsonValue &u : undo)
            kept << u.toObject().value("file").toString() + QLatin1Char('|') + u.toObject().value("group").toString() + QLatin1Char('|') + u.toObject().value("key").toString();
        QList<Key> keys = kLookKeys;
        for (const QVariant &p : parts)
            if (p.toMap().value("kind").toString() == QLatin1String("kwin-script"))
                keys << Key{QStringLiteral("kwinrc"), QStringLiteral("Plugins"), p.toMap().value("id").toString() + QStringLiteral("Enabled")};
        for (const QVariant &s : settings)
            keys << Key{s.toMap().value("file").toString(), s.toMap().value("group").toString(), s.toMap().value("key").toString()};
        for (const Key &k : keys)
            if (!kept.contains(k.file + QLatin1Char('|') + k.group + QLatin1Char('|') + k.key)) {
                kept << k.file + QLatin1Char('|') + k.group + QLatin1Char('|') + k.key;
                undo << QJsonObject{{"file", k.file}, {"group", k.group}, {"key", k.key}, {"value", readKey(k)}};
            }
        for (const QVariant &p : parts) {
            const QString kind = p.toMap().value("kind").toString(), id = p.toMap().value("id").toString();
            if (!QFileInfo::exists(homePath(kind, id)))
                added << QJsonObject{{"kind", kind}, {"id", id}};
        }
        state.insert("id", look.value("id").toString());
        state.insert("title", look.value("title").toString());
        state.insert("undo", undo);
        state.insert("added", added);
        return writeState(state);
    });
    for (const QVariant &v : parts) {
        const QVariantMap p = v.toMap();
        const QString from = dir + QStringLiteral("/x/") + p.value("file").toString() + QLatin1Char('/') + p.value("path").toString();
        action(tr("Installing %1").arg(p.value("name").toString()),
               [kind = p.value("kind").toString(), id = p.value("id").toString(), from] { return installPart(kind, id, from); });
    }
    // The global theme first (it brings its own colours, icons and so on), then each part.
    for (const bool global : {true, false})
        for (const QVariant &v : parts) {
            const QVariantMap p = v.toMap();
            const QString kind = p.value("kind").toString();
            if ((kind == QLatin1String("global-theme")) != global)
                continue;
            const QStringList command = applyCommand(kind, p.value("id").toString());
            if (!command.isEmpty())
                run(tr("Applying %1").arg(p.value("name").toString()), command);
        }
    action(tr("Applying %1").arg(title), [parts, settings, this] {
        bool ok = true;
        for (const QVariant &v : parts) {
            const QVariantMap p = v.toMap();
            const QString kind = p.value("kind").toString(), id = p.value("id").toString();
            if (kind == QLatin1String("window-decoration")) {
                ok &= writeKey({QStringLiteral("kwinrc"), QStringLiteral("org.kde.kdecoration2"), QStringLiteral("library")},
                               QStringLiteral("org.kde.kwin.aurorae"));
                ok &= writeKey({QStringLiteral("kwinrc"), QStringLiteral("org.kde.kdecoration2"), QStringLiteral("theme")},
                               QStringLiteral("__aurorae__svg__") + id);
            } else if (kind == QLatin1String("kwin-script")) {
                ok &= writeKey({QStringLiteral("kwinrc"), QStringLiteral("Plugins"), id + QStringLiteral("Enabled")}, QStringLiteral("true"));
            }
        }
        for (const QVariant &v : settings) {
            const QVariantMap s = v.toMap();
            ok &= writeKey({s.value("file").toString(), s.value("group").toString(), s.value("key").toString()}, s.value("value").toString());
        }
        reconfigureKWin();
        QDir(workDir()).removeRecursively();
        emit lookChanged();
        return ok;
    });
    enqueue(job);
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
        reconfigureKWin();
        QFile::remove(stateFile());
        emit lookChanged();
        return ok;
    };
    job.steps << last;
    enqueue(job);
}
