// Asima OS Manager (D69): this computer and its system in one app: the pages of Asima Maintenance
// (health, versions, security, snapshots, system changes, reset) and of the earlier Asima Manager
// (power and battery, display, sign-in with face and fingerprint, hardware, Shield), with Asima
// Dev's disk use, ports and graphics card for virtual machines.
//   asimaos-manager [--page PAGE]       home, overview, health, versions, snapshots, changes, power,
//                                       display, hardware, storage, security, biometrics, shield,
//                                       ports, reset
//   asimaos-manager --trouble VERSION   the sign-in safety net (asimaos-desktop-check): the
//                                       versions, for the one whose desktop kept failing
#include "asimaosui.h"
#include "faceunlock.h"
#include "fingerprint.h"
#include "hostengine.h"
#include "maintenanceengine.h"
#include "managerengine.h"

#include <QCommandLineParser>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QTimer>
#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(Asima_UiPlugin)

int main(int argc, char *argv[])
{
    AsimaUi::preApplicationSetup();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("asimaos-manager"));
    app.setApplicationDisplayName(QStringLiteral("Asima OS Manager"));
    app.setApplicationVersion(QStringLiteral(ASIMAOS_APPS_VERSION));
    app.setOrganizationDomain(QStringLiteral("asimaos.github.io"));
    app.setDesktopFileName(QStringLiteral("io.github.asimaos.Manager"));
    AsimaUi::applicationSetup();

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Asima OS Manager"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption demoOpt(QStringLiteral("demo"), QStringLiteral("Show a sample computer instead of this one."));
    const QCommandLineOption themeOpt(QStringLiteral("theme"), QStringLiteral("system, light or dark."), QStringLiteral("mode"), QStringLiteral("system"));
    const QCommandLineOption pageOpt(QStringLiteral("page"), QStringLiteral("Page to open."), QStringLiteral("page"), QStringLiteral("home"));
    const QCommandLineOption stateOpt(QStringLiteral("state"),
        QStringLiteral("Demo state for screenshots: the system's (health-report, security-pin, versions-unfinished, …) or, dash-separated, the "
                       "device's: laptop, webcam (a normal webcam not switched on), enrolling (fingerprint), face (face scan), gpu (a card kept for VMs)."),
        QStringLiteral("state"));
    const QCommandLineOption sizeOpt(QStringLiteral("size"), QStringLiteral("Window size WxH."), QStringLiteral("size"));
    const QCommandLineOption delayOpt(QStringLiteral("delay"), QStringLiteral("Screenshot delay in ms."), QStringLiteral("ms"), QStringLiteral("1800"));
    const QCommandLineOption shotOpt(QStringLiteral("screenshot"), QStringLiteral("Render the window to a PNG and quit."), QStringLiteral("file"));
    // The sign-in safety net (asimaos-desktop-check): the version whose desktop kept failing.
    const QCommandLineOption troubleOpt(QStringLiteral("trouble"), QStringLiteral("Open the versions for VERSION, whose desktop kept failing."),
                                        QStringLiteral("version"));
    parser.addOptions({demoOpt, themeOpt, pageOpt, stateOpt, sizeOpt, shotOpt, delayOpt, troubleOpt});
    parser.process(app);

    // Outside Asima OS the sample computer makes more sense than a half-empty view. Tests that run
    // the services on a private bus (ASIMAOS_SERVICES_BUS=session) count as a real system.
    const bool demo = parser.isSet(demoOpt) || (!QFileInfo::exists(QStringLiteral("/run/initramfs/slots"))
                                                && !qEnvironmentVariableIsSet("ASIMAOS_SERVICES_BUS"));
    ManagerEngine backend(demo);
    MaintenanceEngine maintenance(demo);
    HostEngine host(demo);
    Fingerprint fingerprint(demo);
    FaceUnlock face(demo);
    if (demo && parser.isSet(stateOpt)) {
        const QString full = parser.value(stateOpt);
        const QStringList state = full.split(QLatin1Char('-'), Qt::SkipEmptyParts);
        maintenance.setDemoState(full);
        if (state.contains(QLatin1String("laptop")))
            backend.setDemoDevice(QStringLiteral("laptop"));
        if (state.contains(QLatin1String("enrolling")))
            fingerprint.setDemoState(QStringLiteral("enrolling"));
        if (state.contains(QLatin1String("gpu")))
            host.setDemoGpuReady();
        // The sample handheld has no camera; the sample laptop has an infrared one.
        face.setDemo(state.contains(QLatin1String("laptop")) ? QStringLiteral("infrared")
                     : state.contains(QLatin1String("webcam")) ? QStringLiteral("webcam") : QString(),
                     state.contains(QLatin1String("face")) ? QStringLiteral("enrolling") : QString());
    } else if (demo) {
        face.setDemo(QString(), QString());
    }

    QQmlApplicationEngine engine;
    AsimaUi::install(&engine);
    ManagerEngine::instance = &backend;
    MaintenanceEngine::instance = &maintenance;
    HostEngine::instance = &host;
    Fingerprint::instance = &fingerprint;
    FaceUnlock::instance = &face;

    // The lock screen's Face and Fingerprint buttons show only for what this person set up, while
    // "Unlocking the screen" is on (asimaos-official, 10 December 2026). The session sets them at each
    // sign-in (asimaos-lock-screen-buttons, Asima OS on KDE Plasma); here they follow a change at
    // once: a face or a finger added or removed, or the switch.
    const QString lockScreenButtons = QStringLiteral("/usr/lib/asimaos/asimaos-lock-screen-buttons");
    QTimer buttonsLater;
    int buttonsSeen = -1;
    if (!demo && QFileInfo::exists(lockScreenButtons)) {
        buttonsLater.setSingleShot(true);
        buttonsLater.setInterval(1500);
        QObject::connect(&buttonsLater, &QTimer::timeout, &app,
                         [lockScreenButtons] { QProcess::startDetached(lockScreenButtons, {}); });
        const auto follow = [&] {
            const int now = (face.faces().isEmpty() ? 0 : 1) | (fingerprint.enrolled().isEmpty() ? 0 : 2)
                            | (backend.biometrics().value(QStringLiteral("useUnlock"), true).toBool() ? 4 : 0);
            if (buttonsSeen != -1 && now != buttonsSeen)
                buttonsLater.start();
            buttonsSeen = now;
        };
        QObject::connect(&face, &FaceUnlock::changed, &app, follow);
        QObject::connect(&fingerprint, &Fingerprint::changed, &app, follow);
        QObject::connect(&backend, &ManagerEngine::changed, &app, follow);
        follow();
    }
    engine.addImageProvider(QStringLiteral("facepreview"), new FacePreviewProvider);   // the set-up's live view
    engine.setInitialProperties({
        {QStringLiteral("startPage"), parser.isSet(troubleOpt) ? QStringLiteral("versions") : parser.value(pageOpt)},
        {QStringLiteral("trouble"), parser.value(troubleOpt)},
        {QStringLiteral("themeMode"), parser.value(themeOpt)},
    });
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("AsimaManager", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    AsimaUi::finishWindow(&engine, parser.value(sizeOpt), parser.value(shotOpt), parser.value(delayOpt).toInt());
    return app.exec();
}
