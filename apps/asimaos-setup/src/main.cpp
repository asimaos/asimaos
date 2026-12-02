// The Asima OS set-up (D59): the first start after an installation or a factory reset, in its
// own session (asimaos-setup-session): language, keyboard, time zone, computer name and account.
// It can't be skipped or closed; it ends with asimaos-setup-done.service.

#include "asimaosui.h"
#include "setupengine.h"

#include <QCommandLineParser>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(Asima_UiPlugin)

int main(int argc, char *argv[])
{
    AsimaUi::preApplicationSetup();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("asimaos-setup"));
    app.setApplicationDisplayName(QStringLiteral("Asima OS"));
    app.setApplicationVersion(QStringLiteral(ASIMAOS_APPS_VERSION));
    app.setOrganizationDomain(QStringLiteral("asimaos.github.io"));
    app.setDesktopFileName(QStringLiteral("io.github.asimaos.Setup"));
    AsimaUi::applicationSetup();

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Asima OS set-up"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption demoOpt(QStringLiteral("demo"), QStringLiteral("Show the pages without changing anything."));
    const QCommandLineOption themeOpt(QStringLiteral("theme"), QStringLiteral("system, light or dark."), QStringLiteral("mode"), QStringLiteral("system"));
    const QCommandLineOption pageOpt(QStringLiteral("page"), QStringLiteral("Page to open: language, keyboard, time, account, done."),
                                     QStringLiteral("page"), QStringLiteral("language"));
    const QCommandLineOption sizeOpt(QStringLiteral("size"), QStringLiteral("Window size WxH (else the whole screen)."), QStringLiteral("size"));
    const QCommandLineOption delayOpt(QStringLiteral("delay"), QStringLiteral("Screenshot delay in ms."), QStringLiteral("ms"), QStringLiteral("1800"));
    const QCommandLineOption shotOpt(QStringLiteral("screenshot"), QStringLiteral("Render the window to a PNG and quit."), QStringLiteral("file"));
    parser.addOptions({demoOpt, themeOpt, pageOpt, sizeOpt, shotOpt, delayOpt});
    parser.process(app);

    // Only the set-up account changes the system; anyone else (a developer) sees the demo.
    const bool demo = parser.isSet(demoOpt) || qEnvironmentVariable("USER") != QLatin1String("asimaos-setup");
    SetupEngine backend(demo);

    QQmlApplicationEngine engine;
    AsimaUi::install(&engine);
    SetupEngine::instance = &backend;
    engine.setInitialProperties({
        {QStringLiteral("startPage"), parser.value(pageOpt)},
        {QStringLiteral("themeMode"), parser.value(themeOpt)},
        {QStringLiteral("wholeScreen"), !parser.isSet(sizeOpt) && !parser.isSet(shotOpt)},
    });
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("AsimaSetup", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    AsimaUi::finishWindow(&engine, parser.value(sizeOpt), parser.value(shotOpt), parser.value(delayOpt).toInt());
    return app.exec();
}
