#include "osinfo.h"

#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QSysInfo>

#ifndef ASIMAOS_APPS_VERSION
#define ASIMAOS_APPS_VERSION "dev"
#endif

OsInfo::OsInfo(QObject *parent)
    : QObject(parent)
{
    for (const QString &path : {QStringLiteral("/etc/os-release"), QStringLiteral("/usr/lib/os-release")}) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        QHash<QString, QString> values;
        while (!file.atEnd()) {
            const QString line = QString::fromUtf8(file.readLine()).trimmed();
            const qsizetype eq = line.indexOf(u'=');
            if (eq <= 0 || line.startsWith(u'#'))
                continue;
            QString value = line.mid(eq + 1);
            if (value.size() >= 2 && (value.front() == u'"' || value.front() == u'\'') && value.back() == value.front())
                value = value.mid(1, value.size() - 2);
            values.insert(line.left(eq), value);
        }
        m_name = values.value(QStringLiteral("NAME"));
        m_build = values.value(QStringLiteral("IMAGE_VERSION"), values.value(QStringLiteral("VERSION_ID")));
        const QRegularExpressionMatch bracket =
            QRegularExpression(QStringLiteral("\\(([^)]+)\\)")).match(values.value(QStringLiteral("VERSION")));
        if (bracket.hasMatch())
            m_release = bracket.captured(1);
        break;
    }
    // Asima Hub also runs on Windows and other systems: there, the system's own name.
    if (m_name.isEmpty())
        m_name = QSysInfo::prettyProductName();
}

QString OsInfo::appsVersion() const
{
    return QStringLiteral(ASIMAOS_APPS_VERSION);
}
