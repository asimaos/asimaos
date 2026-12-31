#include "desktop.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QHash>
#include <QProcess>
#include <QStandardPaths>

namespace Desktop {

Kind kind()
{
    static const Kind k = [] {
        const QString d = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower();
        if (d.contains(QLatin1String("cosmic")))
            return Kind::Cosmic;
        if (d.contains(QLatin1String("kde")) || d.contains(QLatin1String("plasma")))
            return Kind::Kde;
        return Kind::Other;
    }();
    return k;
}

QString id()
{
    switch (kind()) {
    case Kind::Kde: return QStringLiteral("kde");
    case Kind::Cosmic: return QStringLiteral("cosmic");
    default: return QStringLiteral("other");
    }
}

bool openTerminal(const QStringList &args, bool keepOpen)
{
    // The desktop's own terminal first; both take "-e PROGRAM ARGS…".
    QStringList order = isCosmic() ? QStringList{QStringLiteral("cosmic-term"), QStringLiteral("konsole")}
                                   : QStringList{QStringLiteral("konsole"), QStringLiteral("cosmic-term")};
    order << QStringLiteral("xterm");
    for (const QString &term : std::as_const(order)) {
        if (QStandardPaths::findExecutable(term).isEmpty())
            continue;
        QStringList a;
        if (keepOpen && term == QLatin1String("konsole"))
            a << QStringLiteral("--noclose");
        if (keepOpen && term != QLatin1String("konsole"))
            // COSMIC Terminal and xterm close with the program: a shell waits for a key after it.
            a << QStringLiteral("-e") << QStringLiteral("sh") << QStringLiteral("-c")
              << QStringLiteral("\"$@\"; echo; read -r -p 'Press Enter to close. ' _") << QStringLiteral("sh") << args;
        else
            a << QStringLiteral("-e") << args;
        if (QProcess::startDetached(term, a))
            return true;
    }
    return false;
}

bool openSettings(const QString &asked)
{
    // KDE's module names, as the pages say them, to this layer's areas.
    static const QHash<QString, QString> fromKcm{
        {QStringLiteral("kcm_lookandfeel"), QStringLiteral("appearance")}, {QStringLiteral("kcm_kscreen"), QStringLiteral("displays")},
        {QStringLiteral("kcm_nightlight"), QStringLiteral("nightlight")},  {QStringLiteral("kcm_users"), QStringLiteral("users")},
        {QStringLiteral("kcm_powerdevilprofilesconfig"), QStringLiteral("power")}, {QStringLiteral("kcm_pulseaudio"), QStringLiteral("sound")},
        {QStringLiteral("kcm_networkmanagement"), QStringLiteral("network")}, {QStringLiteral("kcm_bluetooth"), QStringLiteral("bluetooth")},
        {QStringLiteral("kcm_keyboard"), QStringLiteral("keyboard")},     {QStringLiteral("kcm_mouse"), QStringLiteral("mouse")},
        {QStringLiteral("kcm_touchpad"), QStringLiteral("touchpad")},     {QStringLiteral("kcm_about-distro"), QStringLiteral("about")},
        {QStringLiteral("kcm_flatpak"), QStringLiteral("flatpak")},
    };
    if (isKde() && asked.startsWith(QLatin1String("kcm_")))
        return QProcess::startDetached(QStringLiteral("systemsettings"), {asked});
    const QString area = fromKcm.value(asked, asked);
    if (isCosmic()) {
        // COSMIC has no page for the apps' permissions: Flatseal, when it is installed (for the
        // whole computer or for this person), else false so the app can say so.
        if (area == QLatin1String("flatpak")) {
            const QString flatseal = QStringLiteral("com.github.tchx84.Flatseal");
            const bool installed = QFileInfo::exists(QStringLiteral("/var/lib/flatpak/app/") + flatseal)
                || QFileInfo::exists(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/flatpak/app/") + flatseal);
            return installed && QProcess::startDetached(QStringLiteral("flatpak"), {QStringLiteral("run"), flatseal});
        }
        // cosmic-settings' own page names.
        static const QHash<QString, QString> pages{
            {QStringLiteral("appearance"), QStringLiteral("appearance")}, {QStringLiteral("displays"), QStringLiteral("displays")},
            {QStringLiteral("nightlight"), QStringLiteral("displays")},   {QStringLiteral("users"), QStringLiteral("users")},
            {QStringLiteral("power"), QStringLiteral("power")},           {QStringLiteral("sound"), QStringLiteral("sound")},
            {QStringLiteral("network"), QStringLiteral("network")},       {QStringLiteral("bluetooth"), QStringLiteral("bluetooth")},
            {QStringLiteral("keyboard"), QStringLiteral("keyboard")},     {QStringLiteral("about"), QStringLiteral("about")},
            {QStringLiteral("mouse"), QStringLiteral("mouse")},           {QStringLiteral("touchpad"), QStringLiteral("touchpad")},
        };
        const QString page = pages.value(area);
        return QProcess::startDetached(QStringLiteral("cosmic-settings"), page.isEmpty() ? QStringList{} : QStringList{page});
    }
    // KDE System Settings' modules.
    static const QHash<QString, QString> modules{
        {QStringLiteral("appearance"), QStringLiteral("kcm_lookandfeel")}, {QStringLiteral("displays"), QStringLiteral("kcm_kscreen")},
        {QStringLiteral("nightlight"), QStringLiteral("kcm_nightlight")},   {QStringLiteral("users"), QStringLiteral("kcm_users")},
        {QStringLiteral("power"), QStringLiteral("kcm_powerdevilprofilesconfig")}, {QStringLiteral("sound"), QStringLiteral("kcm_pulseaudio")},
        {QStringLiteral("network"), QStringLiteral("kcm_networkmanagement")}, {QStringLiteral("bluetooth"), QStringLiteral("kcm_bluetooth")},
        {QStringLiteral("keyboard"), QStringLiteral("kcm_keyboard")},       {QStringLiteral("about"), QStringLiteral("kcm_about-distro")},
        {QStringLiteral("flatpak"), QStringLiteral("kcm_flatpak")},         {QStringLiteral("mouse"), QStringLiteral("kcm_mouse")},
        {QStringLiteral("touchpad"), QStringLiteral("kcm_touchpad")},
    };
    const QString module = modules.value(area);
    return QProcess::startDetached(QStringLiteral("systemsettings"), module.isEmpty() ? QStringList{} : QStringList{module});
}

bool setKeyboardLayout(const QString &keyboard)
{
    // "layout" or "layout:variant" (D59: the keyboards printed on real hardware, keyboards.h).
    static const QRegularExpression valid(QStringLiteral("^[a-z0-9_-]{2,16}(:[A-Za-z0-9_-]{1,40})?$"));
    if (!valid.match(keyboard).hasMatch())
        return false;
    const QString layout = keyboard.section(QLatin1Char(':'), 0, 0);
    const QString variant = keyboard.section(QLatin1Char(':'), 1, 1);
    if (isKde()) {
        for (const auto &[key, value] : {std::pair{QStringLiteral("LayoutList"), layout}, std::pair{QStringLiteral("VariantList"), variant},
                                         std::pair{QStringLiteral("Use"), QStringLiteral("true")}})
            QProcess::execute(QStringLiteral("kwriteconfig6"), {QStringLiteral("--file"), QStringLiteral("kxkbrc"), QStringLiteral("--group"),
                                                                QStringLiteral("Layout"), QStringLiteral("--key"), key, value});
        return QDBusConnection::sessionBus().send(QDBusMessage::createSignal(QStringLiteral("/Layouts"), QStringLiteral("org.kde.keyboard"),
                                                                             QStringLiteral("reloadConfig")));
    }
    if (!isCosmic())
        return false;
    // cosmic-comp's setting (RON): the layout and its variant change, the rest stays.
    const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                         + QStringLiteral("/cosmic/com.system76.CosmicComp/v1/xkb_config");
    QFile in(path);
    QString ron = in.open(QIODevice::ReadOnly) ? QString::fromUtf8(in.readAll()) : QString();
    static const QRegularExpression layoutKey(QStringLiteral("layout:\\s*\"[^\"]*\"")), variantKey(QStringLiteral("variant:\\s*\"[^\"]*\""));
    if (ron.contains(layoutKey) && ron.contains(variantKey)) {
        ron.replace(layoutKey, QStringLiteral("layout: \"%1\"").arg(layout));
        ron.replace(variantKey, QStringLiteral("variant: \"%1\"").arg(variant));
    } else {
        ron = QStringLiteral("(\n    rules: \"\",\n    model: \"pc104\",\n    layout: \"%1\",\n    variant: \"%2\",\n    options: None,\n"
                             "    repeat_delay: 600,\n    repeat_rate: 25,\n)").arg(layout, variant);
    }
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile out(path);
    return out.open(QIODevice::WriteOnly) && out.write(ron.toUtf8()) >= 0 && out.commit();
}

bool logout()
{
    if (isKde()) {
        const QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.Shutdown"), QStringLiteral("/Shutdown"),
                                                              QStringLiteral("org.kde.Shutdown"), QStringLiteral("logout"));
        if (QDBusConnection::sessionBus().send(m))
            return true;
    }
    // Any other desktop: logind ends this session (the person's own: no password).
    const QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1/session/auto"),
                                                          QStringLiteral("org.freedesktop.login1.Session"), QStringLiteral("Terminate"));
    return QDBusConnection::systemBus().send(m);
}

} // namespace Desktop
