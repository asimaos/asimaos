#pragma once

#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

#include <QHash>
#include <QObject>
#include <QSet>
#include <QVariantList>
#include <QVariantMap>

class AppCenterEngine;

// Asima Setup (D69): every set-up that brings something in from outside, after sign-in, in one
// place. The set-ups of the kinds of software run in Asima App Center's engine, built into this
// app as `Backend` (setSetUpHere): Windows programs (Faugus Launcher), Android, the developer
// tools, JuNest; with its queue, progress and Cancel. This part adds:
//   - apps from Flathub (asimaos-official, 11 December 2026): five kinds (gaming, development, AI, office,
//     kids); the maintenance tools, suggested by this computer's hardware where it matters (a
//     camera, RGB lights); and the apps for its set-ups (DistroShelf, virt-manager, Faugus Launcher)
//   - the ready-made containers (Distrobox, Arch Linux with the tools for one kind of work),
//     with the reason when one can't be made
//   - opening by itself after sign-in, until "Don't show this again" (an XDG autostart file in
//     /etc/xdg/autostart, hidden by the person's own copy in ~/.config/autostart)
class SetupEngine : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Setup)
    QML_SINGLETON
    Q_PROPERTY(bool demo READ demo CONSTANT)
    // "kde" or "cosmic": the desktop's own settings and terminal (common/desktop.h).
    Q_PROPERTY(QString desktop READ desktop CONSTANT)
    // [{ id, name, summary, icon, page, installed, needs, reason }]: reason says why a maintenance tool
    // suits this computer's hardware (empty when it doesn't, or when it suits every computer)
    Q_PROPERTY(QVariantList apps READ apps NOTIFY changed)
    // [{ id, title, detail, icon, containers: [names made from it], making (a name, or ""), error }]
    Q_PROPERTY(QVariantList templates READ templates NOTIFY changed)
    // Distrobox and Podman are there (the image has both; false only in a broken system).
    Q_PROPERTY(bool containersReady READ containersReady CONSTANT)
    // Device-support packs (D87): the signed system extensions in this system's catalogue, each
    // with whether a matching device is connected and whether the pack is added:
    // [{ id, title, summary, size, detected, device, installed, available }]
    Q_PROPERTY(QVariantList devicePacks READ devicePacks NOTIFY changed)
    // Asima Hub, the separate online app: installed already, or to get here.
    Q_PROPERTY(bool hubInstalled READ hubInstalled NOTIFY changed)
    Q_PROPERTY(bool showAtSignIn READ showAtSignIn WRITE setShowAtSignIn NOTIFY changed)

public:
    static inline SetupEngine *instance = nullptr;
    static SetupEngine *create(QQmlEngine *, QJSEngine *)
    {
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        return instance;
    }

    SetupEngine(bool demo, AppCenterEngine *software, QObject *parent = nullptr);

    bool demo() const { return m_demo; }
    QString desktop() const;
    QVariantList apps() const;
    QVariantList templates() const;
    QVariantList devicePacks() const { return m_devicePacks; }
    bool containersReady() const;
    bool hubInstalled() const;
    bool showAtSignIn() const;
    void setShowAtSignIn(bool on);

    // An app from Flathub, through the software queue (for everyone, like App Center's installs).
    Q_INVOKABLE void getApp(const QString &id);
    Q_INVOKABLE void openApp(const QString &id);
    // A ready-made container from its template: a free name (python-data, python-data-2, …).
    Q_INVOKABLE void createContainer(const QString &templateId);
    // A terminal inside the container (distrobox enter).
    Q_INVOKABLE void openContainer(const QString &name);
    // The desktop's own settings (appearance, …) and the other Asima OS apps.
    Q_INVOKABLE void openSettings(const QString &area);
    Q_INVOKABLE void openManager(const QString &page);
    Q_INVOKABLE void openAppCenter(const QString &page);
    // Asima Hub, the online companion: Get it (downloaded and installed through the built-in
    // App Center engine, in the queue shown in this window) or Open it once installed.
    Q_INVOKABLE void getHub();
    Q_INVOKABLE void openHub();
    Q_INVOKABLE void refresh();
    // Device-support packs (D87): add or remove one through asimaos-maintenanced (polkit asks).
    Q_INVOKABLE void installDevicePack(const QString &id);
    Q_INVOKABLE void removeDevicePack(const QString &id);
    // A set-up ended while the window was closed: the notification says how.
    Q_INVOKABLE void notify(const QString &title, const QString &message, bool ok);

    // Started at sign-in (--autostart): whether this session is one to open in (not the live USB,
    // the first start's set-up, game mode or a system account).
    static bool welcomeHere();

signals:
    void changed();
    void toast(const QString &message, const QString &tone);

private:
    bool installed(const QString &flatpakId) const;
    void readContainers();
    void readDevicePacks();
    QString devicePackTitle(const QString &id) const;
    QString freeName(const QString &base) const;

    bool m_demo;
    AppCenterEngine *m_software;
    QStringList m_containers;                 // every container's name
    QHash<QString, QString> m_making;         // template → the name being made
    QHash<QString, QString> m_errors;         // template → why the last one couldn't be made
    QSet<QString> m_demoInstalled;
    QVariantList m_devicePacks;
    bool m_demoShow = true;
};
