#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

class AppCenterEngine;
class QQuickWindow;

// Asima App Center keeps working after its window is closed (asimaos-official's Stable 1.12 list): the
// changes still waiting run to their end, their progress shows in Plasma's notification area (KDE's
// job view, org.kde.JobViewServer, as Dolphin's copies do), and a notification says how each one
// ended. Only one App Center runs at a time: opening it again, or an app file, hands that to the
// running one (D-Bus name io.github.asimaos.AppCenter), which shows its window again.
class Background : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.asimaos.AppCenter")

public:
    static const QString service;
    static const QString path;

    Background(AppCenterEngine *engine, QQuickWindow *window, QObject *parent = nullptr);

public slots:
    // From another start of Asima App Center: page (store, installed, updates, file; empty keeps
    // the one shown), an app file, whether every update is to be installed, a search (the
    // terminal's "command not found" offers one), and the launcher's activation token (Wayland),
    // so the window comes to the front.
    Q_SCRIPTABLE void Open(const QString &page, const QString &file, bool updateAll, const QString &search, const QString &token);
    // From asimaos-appcenter --set-up KIND (Asima Hub's download; any other set-up goes to Setup Asima): in the
    // queue; without a window when none is open.
    Q_SCRIPTABLE void SetUp(const QString &kind);

public:
    // Started only to work (--set-up): no window; the app ends after its last change.
    void startHidden();

private:
    void present(const QString &token);   // the window, in front
    void windowShown(bool visible);
    void jobChanged();
    void jobFinished(const QString &title, const QString &message, bool ok);
    void requestView();
    void endView();
    void notify(const QString &summary, const QString &body, const QString &icon);
    void quitWhenIdle();

    AppCenterEngine *m_engine;
    QPointer<QQuickWindow> m_window;
    bool m_background = false;   // the window is closed and changes still run
    QString m_viewPath;          // KDE's job view for the change running now
    QString m_viewTitle;         // the change it was asked for
    int m_viewId = 0;            // a view that arrives after its change ended is closed at once
    bool m_hidden = false;       // started without a window (--set-up)
};
