#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

// The running system, for every app's About page (QML singleton "OsInfo"): read once from
// os-release. `release` is the release name in VERSION's brackets ("Stable 1.12"), `build` the
// image version (2026.12.01.1), `appsVersion` the version every Asima OS app carries (set by the
// build from builder/asimaos.conf). The desktop it runs in (Asima OS: KDE Plasma; Asima OS Cosmic
// LTS: COSMIC, from XDG_CURRENT_DESKTOP), so the pages name the right settings app, file manager and software centre.
class OsInfo : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString build READ build CONSTANT)
    Q_PROPERTY(QString release READ release CONSTANT)
    Q_PROPERTY(QString appsVersion READ appsVersion CONSTANT)
    Q_PROPERTY(QString desktop READ desktop CONSTANT)            // kde | cosmic | other
    Q_PROPERTY(QString desktopName READ desktopName CONSTANT)    // KDE Plasma | COSMIC
    Q_PROPERTY(QString settingsName READ settingsName CONSTANT)  // System Settings | COSMIC Settings
    Q_PROPERTY(QString fileManagerName READ fileManagerName CONSTANT)   // Dolphin | COSMIC Files
    Q_PROPERTY(QString storeName READ storeName CONSTANT)        // Discover | COSMIC Store (firmware updates)

public:
    explicit OsInfo(QObject *parent = nullptr);

    QString name() const { return m_name; }
    QString build() const { return m_build; }
    QString release() const { return m_release; }
    QString appsVersion() const;
    QString desktop() const;
    QString desktopName() const;
    QString settingsName() const;
    QString fileManagerName() const;
    QString storeName() const;

private:
    QString m_name;
    QString m_build;
    QString m_release;
};
