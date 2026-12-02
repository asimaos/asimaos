#include "devtools.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QStandardPaths>

namespace DevTools {

QStringList devKinds()
{
    return {QStringLiteral("python"), QStringLiteral("node"), QStringLiteral("rust"), QStringLiteral("go"), QStringLiteral("conda")};
}

QString toolsDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/asimaos");
}

QString program(const QString &kind)
{
    const QString home = QDir::homePath();
    const QHash<QString, QString> local{
        {QStringLiteral("homebrew"), QStringLiteral("/home/linuxbrew/.linuxbrew/bin/brew")},
        {QStringLiteral("python"), home + QStringLiteral("/.local/bin/pipx")},
        {QStringLiteral("node"), toolsDir() + QStringLiteral("/node/bin/npm")},
        {QStringLiteral("rust"), home + QStringLiteral("/.cargo/bin/cargo")},
        {QStringLiteral("go"), toolsDir() + QStringLiteral("/go/bin/go")},
        {QStringLiteral("conda"), home + QStringLiteral("/miniforge3/bin/conda")},
    };
    const QHash<QString, QString> names{
        {QStringLiteral("homebrew"), QStringLiteral("brew")}, {QStringLiteral("python"), QStringLiteral("pipx")},
        {QStringLiteral("node"), QStringLiteral("npm")},      {QStringLiteral("rust"), QStringLiteral("cargo")},
        {QStringLiteral("go"), QStringLiteral("go")},         {QStringLiteral("conda"), QStringLiteral("conda")},
        {QStringLiteral("nix"), QStringLiteral("nix")},       {QStringLiteral("containers"), QStringLiteral("distrobox")},
    };
    if (QFileInfo(local.value(kind)).isExecutable())
        return local.value(kind);
    return QStandardPaths::findExecutable(names.value(kind));
}

} // namespace DevTools
