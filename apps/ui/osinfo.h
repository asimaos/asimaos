#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

// The running system, for every app's About page (QML singleton "OsInfo"): read once from
// os-release. `release` is the release name (the public version, 2027.01.03), `build` the public
// version (DISPLAY_VERSION; the earlier 2027.01.02 migration build's boot/update identity had a
// fourth part), `appsVersion` the version every Asima OS app carries (set by the build from
// builder/asimaos.conf). The desktop it runs in (Asima OS: KDE Plasma; Asima OS Cosmic: COSMIC,
// from XDG_CURRENT_DESKTOP), so the pages name the right settings app, file manager and software
// centre.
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
    // A version as people see it: YYYY.MM.N (2027.01.03); the earlier 2027.01.02 four-part identity
    // shows its first three parts, earlier date-based versions stay as they are (D81).
    Q_INVOKABLE QString displayVersion(const QString &version) const;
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
