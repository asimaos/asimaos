// Setup Asima (D69): every set-up that brings something in from outside, after sign-in.
//
//   asimaos-setup-asima                  the window
//   asimaos-setup-asima --page PAGE      on a page: start; the apps: gaming, development, ai,
//                                        office, kids; tools, containers, machines; windows,
//                                        android; design (Plasma), maintenance (look and more:
//                                        their earlier names)
//   asimaos-setup-asima --set-up KIND    sets a kind of software up (asked by Asima App Center:
//                                        android, windows, python, node, rust, go, conda,
//                                        homebrew, containers), on its page
//   asimaos-setup-asima --autostart      at sign-in (/etc/xdg/autostart), until "Don't show this
//                                        again"; not on the live USB, in the first start's set-up
//                                        or in game mode
//
// One Setup Asima runs at a time; a set-up keeps going with the window closed, and says in a
// notification when it is done.
#include "appcenterengine.h"
#include "asimaosui.h"
#include "setupengine.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(Asima_UiPlugin)

namespace {

const QString kService = QStringLiteral("io.github.asimaos.SetupAsima");
const QString kPath = QStringLiteral("/io/github/asimaos/SetupAsima");

// The running Setup Asima, for a second start: it comes to the front on the page asked for.
class SetupService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.asimaos.SetupAsima")
public:
    SetupService(QQmlApplicationEngine *engine, AppCenterEngine *software)
        : m_engine(engine)
        , m_software(software)
    {
    }
public slots:
    Q_SCRIPTABLE void Open(const QString &page, const QString &setUpKind)
    {
        auto *win = qobject_cast<QQuickWindow *>(m_engine->rootObjects().value(0));
        if (!win)
            return;
        if (!page.isEmpty())
            QMetaObject::invokeMethod(win, "openPage", Q_ARG(QVariant, page));
        if (!setUpKind.isEmpty())
            m_software->setUp(setUpKind);
        win->show();
        win->raise();
        win->requestActivate();
    }

private:
    QQmlApplicationEngine *m_engine;
    AppCenterEngine *m_software;
};

QString pageFor(const QString &kind)
{
    if (kind == QLatin1String("android") || kind == QLatin1String("windows") || kind == QLatin1String("containers"))
        return kind;
    return QStringLiteral("tools");
}

} // namespace

int main(int argc, char *argv[])
{
    // At sign-in: nothing at all in sessions it isn't for (checked before any window).
    for (int i = 1; i < argc; ++i)
        if (qstrcmp(argv[i], "--autostart") == 0 && !SetupEngine::welcomeHere())
            return 0;

    AsimaUi::preApplicationSetup();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("asimaos-setup-asima"));
    app.setApplicationDisplayName(QStringLiteral("Setup Asima"));
    app.setApplicationVersion(QStringLiteral(ASIMAOS_APPS_VERSION));
    app.setOrganizationDomain(QStringLiteral("asimaos.github.io"));
    app.setDesktopFileName(QStringLiteral("io.github.asimaos.SetupAsima"));
    AsimaUi::applicationSetup();

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Setup Asima"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption demoOpt(QStringLiteral("demo"), QStringLiteral("Show sample states instead of this computer's."));
    const QCommandLineOption themeOpt(QStringLiteral("theme"), QStringLiteral("system, light or dark."), QStringLiteral("mode"), QStringLiteral("system"));
    const QCommandLineOption pageOpt(QStringLiteral("page"), QStringLiteral("Page to open."), QStringLiteral("page"), QStringLiteral("start"));
    const QCommandLineOption setUpOpt(QStringLiteral("set-up"), QStringLiteral("Set up a kind of software, on its page."), QStringLiteral("kind"));
    const QCommandLineOption autostartOpt(QStringLiteral("autostart"), QStringLiteral("Started at sign-in."));
    const QCommandLineOption sizeOpt(QStringLiteral("size"), QStringLiteral("Window size WxH."), QStringLiteral("size"));
    const QCommandLineOption delayOpt(QStringLiteral("delay"), QStringLiteral("Screenshot delay in ms."), QStringLiteral("ms"), QStringLiteral("1800"));
    const QCommandLineOption shotOpt(QStringLiteral("screenshot"), QStringLiteral("Render the window to a PNG and quit."), QStringLiteral("file"));
    parser.addOptions({demoOpt, themeOpt, pageOpt, setUpOpt, autostartOpt, sizeOpt, shotOpt, delayOpt});
    parser.process(app);
    const bool demo = parser.isSet(demoOpt) || !QFileInfo::exists(QStringLiteral("/run/initramfs/slots"));
    const QString setUp = parser.value(setUpOpt);
    QString page = parser.value(pageOpt);
    if (!setUp.isEmpty())
        page = pageFor(setUp);

    // Already running: that one comes to the front.
    QDBusConnection bus = QDBusConnection::sessionBus();
    const bool single = !demo && !parser.isSet(shotOpt) && bus.isConnected();
    if (single && !bus.registerService(kService)) {
        if (parser.isSet(autostartOpt))
            return 0;
        QDBusMessage open = QDBusMessage::createMethodCall(kService, kPath, kService, QStringLiteral("Open"));
        open << (parser.isSet(pageOpt) || !setUp.isEmpty() ? page : QString()) << setUp;
        if (bus.call(open, QDBus::Block, 10000).type() == QDBusMessage::ReplyMessage)
            return 0;
    }

    // App Center's engine, without its catalogues, running the set-ups here (D69).
    AppCenterEngine software(demo, false);
    software.setSetUpHere(true);
    SetupEngine setup(demo, &software);

    QQmlApplicationEngine engine;
    AsimaUi::install(&engine);
    AppCenterEngine::instance = &software;
    SetupEngine::instance = &setup;
    engine.setInitialProperties({
        {QStringLiteral("startPage"), page},
        {QStringLiteral("themeMode"), parser.value(themeOpt)},
    });
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("AsimaSetupAsima", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    SetupService service(&engine, &software);
    if (single)
        bus.registerObject(kPath, &service, QDBusConnection::ExportScriptableSlots);
    // A set-up keeps going with the window closed (Main.qml hides it); the app ends after it.
    app.setQuitOnLastWindowClosed(parser.isSet(shotOpt));
    if (!setUp.isEmpty())
        software.setUp(setUp);

    AsimaUi::finishWindow(&engine, parser.value(sizeOpt), parser.value(shotOpt), parser.value(delayOpt).toInt());
    return app.exec();
}

#include "main.moc"
