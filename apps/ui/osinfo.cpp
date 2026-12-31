#include "osinfo.h"

#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QStringList>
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
        m_build = values.value(QStringLiteral("DISPLAY_VERSION"),
                               values.value(QStringLiteral("IMAGE_VERSION"), values.value(QStringLiteral("VERSION_ID"))));
        const QRegularExpressionMatch bracket =
            QRegularExpression(QStringLiteral("\\(([^)]+)\\)")).match(values.value(QStringLiteral("VERSION")));
        m_release = bracket.hasMatch() ? bracket.captured(1) : values.value(QStringLiteral("VERSION"));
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

QString OsInfo::displayVersion(const QString &version) const
{
    const QStringList p = version.split(QLatin1Char('.'));
    if (p.size() != 4)
        return version;
    for (const QString &x : p) {
        bool ok = false;
        x.toInt(&ok);
        if (!ok)
            return version;
    }
    return p[0].toInt() >= 2027 ? p[0] + QLatin1Char('.') + p[1] + QLatin1Char('.') + p[2] : version;
}

QString OsInfo::desktop() const
{
    const QString d = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower();
    return d.contains(QLatin1String("cosmic")) ? QStringLiteral("cosmic")
         : d.contains(QLatin1String("kde")) || d.contains(QLatin1String("plasma")) ? QStringLiteral("kde")
                                                                                     : QStringLiteral("other");
}

QString OsInfo::desktopName() const
{
    const QString d = desktop();
    return d == QLatin1String("cosmic") ? QStringLiteral("COSMIC") : d == QLatin1String("kde") ? QStringLiteral("KDE Plasma") : tr("the desktop");
}

QString OsInfo::settingsName() const
{
    const QString d = desktop();
    return d == QLatin1String("cosmic") ? QStringLiteral("COSMIC Settings") : d == QLatin1String("kde") ? tr("System Settings")
                                                                                                       : tr("the desktop's settings");
}

QString OsInfo::fileManagerName() const
{
    const QString d = desktop();
    return d == QLatin1String("cosmic") ? QStringLiteral("COSMIC Files") : d == QLatin1String("kde") ? QStringLiteral("Dolphin")
                                                                                                    : tr("the file manager");
}

QString OsInfo::storeName() const
{
    const QString d = desktop();
    return d == QLatin1String("cosmic") ? QStringLiteral("COSMIC Store") : d == QLatin1String("kde") ? QStringLiteral("Discover")
                                                                                                    : tr("the software centre");
}
