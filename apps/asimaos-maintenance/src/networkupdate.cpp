// Stable 1.12, Asima Maintenance (Versions): an update from another Asima OS PC on the same network.
// One PC shares an update file for an hour (asimaos-update-share: Avahi announces it, HTTP serves it on
// port 47215, which Shield lets in on home and developer networks); another finds it, downloads
// it to Downloads and hands it to Asima Updater, which checks it like any chosen file. Update files are signed (Ed25519), so the
// network needs no trust: a changed file is refused.

#include "maintenanceengine.h"
#include "util.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>

using Util::item;

namespace {
const QString kUnit = QStringLiteral("asimaos-update-share");
}

void MaintenanceEngine::shareUpdate(const QUrl &file)
{
    if (m_demo) {
        m_network.insert("sharing", QFileInfo(file.toLocalFile()).fileName());
        emit networkChanged();
        return emit toast(tr("Other Asima OS computers on this network can get this update for the next hour."), QStringLiteral("ok"));
    }
    // Only an update file Asima OS signed (header and manifest checked, as Asima Updater does).
    const QString path = file.toLocalFile();
    const QJsonObject info = QJsonDocument::fromJson(Util::run(QStringLiteral("aosupd"),
        {QStringLiteral("inspect"), QStringLiteral("--key"), QStringLiteral("/usr/share/asimaos/keys/release.pub"), path}).toUtf8()).object();
    const QString version = info.value("version").toString();
    if (version.isEmpty())
        return emit toast(tr("That isn't an Asima OS update file."), QStringLiteral("warn"));
    // A user unit that ends by itself after an hour; one shared before makes way for this file.
    QProcess::execute(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("stop"), kUnit});
    const int code = QProcess::execute(QStringLiteral("systemd-run"),
                                       {QStringLiteral("--user"), QStringLiteral("--unit=") + kUnit, QStringLiteral("--collect"),
                                        QStringLiteral("--property=RuntimeMaxSec=3600"), QStringLiteral("/usr/lib/asimaos/asimaos-update-share"),
                                        path, version});
    m_network.insert("sharing", code == 0 ? QFileInfo(path).fileName() : QString());
    emit networkChanged();
    emit toast(code == 0 ? tr("Other Asima OS computers on this network can get Asima OS %1 for the next hour. On public networks Shield keeps it closed.").arg(version)
                         : tr("The update couldn't be shared."),
               code == 0 ? QStringLiteral("ok") : QStringLiteral("warn"));
}

void MaintenanceEngine::stopSharing()
{
    if (!m_demo)
        QProcess::execute(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("stop"), kUnit});
    m_network.insert("sharing", QString());
    emit networkChanged();
}

// Avahi's answers: "=;IFACE;IPv4;NAME;_asimaos-update._tcp;local;HOST;ADDRESS;PORT;"version=…" "file=…"".
void MaintenanceEngine::findOnNetwork()
{
    m_network.insert("looking", true);
    emit networkChanged();
    if (m_demo) {
        QTimer::singleShot(1200, this, [this] {
            m_network.insert("found", QVariantList{item({{"name", "Asima OS 2026.12.15.1 on asha-desktop"}, {"version", "2026.12.15.1"},
                                                         {"url", "http://192.168.1.20:47215/asimaos-2026.12.15.1-x86_64.aosupd"},
                                                         {"file", "asimaos-2026.12.15.1-x86_64.aosupd"}})});
            m_network.insert("looking", false);
            emit networkChanged();
        });
        return;
    }
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p] {
        static const QRegularExpression txt(QStringLiteral("\"(\\w+)=([^\"]*)\""));
        QVariantList found;
        QStringList seen;
        for (const QString &line : QString::fromUtf8(p->readAllStandardOutput()).split(QLatin1Char('\n'))) {
            const QStringList f = line.split(QLatin1Char(';'));
            if (f.size() < 10 || f.at(0) != QLatin1String("=") || f.at(2) != QLatin1String("IPv4"))
                continue;
            QVariantMap info;
            for (auto it = txt.globalMatch(f.mid(9).join(QLatin1Char(';'))); it.hasNext();) {
                const auto m = it.next();
                info.insert(m.captured(1), m.captured(2));
            }
            const QString file = QFileInfo(info.value("file").toString()).fileName();
            const QString url = QStringLiteral("http://%1:%2/%3").arg(f.at(7), f.at(8), file);
            if (file.isEmpty() || !file.endsWith(QLatin1String(".aosupd")) || seen.contains(url))
                continue;
            seen << url;
            // avahi-browse writes spaces in names as \032.
            const QString name = QString(f.at(3)).replace(QStringLiteral("\\032"), QStringLiteral(" "));
            found << item({{"name", name}, {"version", info.value("version")}, {"url", url}, {"file", file}});
        }
        m_network.insert("found", found);
        m_network.insert("looking", false);
        emit networkChanged();
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        m_network.insert("looking", false);
        emit networkChanged();
        p->deleteLater();
    });
    p->start(QStringLiteral("avahi-browse"), {QStringLiteral("-rtpk"), QStringLiteral("_asimaos-update._tcp")});
    QTimer::singleShot(15000, p, [p] { p->kill(); });
}

void MaintenanceEngine::getFromNetwork(const QString &url, const QString &file)
{
    static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9._-]+\\.aosupd$"));
    if (!safe.match(file).hasMatch())
        return;
    if (m_demo) {
        m_network.insert("downloading", -1);
        emit networkChanged();
        return emit toast(tr("Opens Asima Updater with the downloaded file."), QStringLiteral("info"));
    }
    if (!m_net)
        m_net = new QNetworkAccessManager(this);
    const QString target = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + QLatin1Char('/') + file;
    auto *out = new QSaveFile(target, this);
    if (!out->open(QIODevice::WriteOnly)) {
        delete out;
        return emit toast(tr("The Downloads folder can't be written to."), QStringLiteral("warn"));
    }
    QNetworkReply *reply = m_net->get(QNetworkRequest(QUrl(url)));
    m_network.insert("downloading", 0.0);
    emit networkChanged();
    connect(reply, &QNetworkReply::readyRead, this, [reply, out] { out->write(reply->readAll()); });
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        m_network.insert("downloading", total > 0 ? double(got) / double(total) : 0.0);
        emit networkChanged();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, out, target] {
        out->write(reply->readAll());
        const bool ok = reply->error() == QNetworkReply::NoError && out->commit();
        if (!ok)
            out->cancelWriting();
        reply->deleteLater();
        out->deleteLater();
        m_network.insert("downloading", -1);
        emit networkChanged();
        if (!ok)
            return emit toast(tr("The download from the other computer stopped. Try again."), QStringLiteral("warn"));
        // Asima Updater checks it like any update file (signature, every part, newer) and installs it.
        if (!QProcess::startDetached(QStringLiteral("asimaos-updater"), {target}))
            emit toast(tr("Saved in Downloads: open it with Asima Updater."), QStringLiteral("info"));
    });
}
