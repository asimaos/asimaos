#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

// The running system, for every app's About page (QML singleton "OsInfo"): read once from
// os-release. `release` is the release name in VERSION's brackets ("Stable 1.12"), `build` the
// image version (2026.12.01.1), `appsVersion` the version every Asima OS app carries (set by the
// build from builder/asimaos.conf).
class OsInfo : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString build READ build CONSTANT)
    Q_PROPERTY(QString release READ release CONSTANT)
    Q_PROPERTY(QString appsVersion READ appsVersion CONSTANT)

public:
    explicit OsInfo(QObject *parent = nullptr);

    QString name() const { return m_name; }
    QString build() const { return m_build; }
    QString release() const { return m_release; }
    QString appsVersion() const;

private:
    QString m_name;
    QString m_build;
    QString m_release;
};
