#pragma once

#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

// Data and actions behind the Asima OS Installer.
//
// System mode: reads this computer (disks via lsblk, firmware, TPM, memory, GPU) and drives the
// installer engine `asimaos-install --json` (as root, or through pkexec).
// Demo mode: realistic sample data (design work, screenshots, running outside the live ISO).
class InstallerEngine : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Backend)
    QML_SINGLETON
    Q_PROPERTY(bool demo READ demo CONSTANT)
    Q_PROPERTY(QVariantMap system READ system CONSTANT)
    Q_PROPERTY(QVariantList requirements READ requirements NOTIFY disksChanged)
    Q_PROPERTY(QVariantList disks READ disks NOTIFY disksChanged)
    Q_PROPERTY(QVariantMap defaults READ defaults CONSTANT)
    // The keyboards the disk passphrase can be typed with at every start (D59): every layout that
    // is printed on real keyboards (XKB's own list), US first; [{ id, title }].
    Q_PROPERTY(QVariantList passphraseKeyboards READ passphraseKeyboards CONSTANT)
    Q_PROPERTY(QVariantMap install READ install NOTIFY installChanged)
    Q_PROPERTY(QVariantMap repair READ repair NOTIFY repairChanged)

public:
    // The one instance main() makes; QML gets it as the Backend singleton (known at build time,
    // so qmllint and the QML compiler see its properties).
    static inline InstallerEngine *instance = nullptr;
    static InstallerEngine *create(QQmlEngine *, QJSEngine *)
    {
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        return instance;
    }

    InstallerEngine(bool demo, bool dryRun, QObject *parent = nullptr);

    bool demo() const { return m_demo; }
    QVariantMap system() const { return m_system; }
    QVariantList requirements() const;
    QVariantList disks() const { return m_disks; }
    QVariantMap defaults() const { return m_defaults; }
    QVariantList passphraseKeyboards() const;
    QVariantMap install() const { return m_install; }
    QVariantMap repair() const { return m_repair; }

    Q_INVOKABLE void refreshDisks();
    Q_INVOKABLE void startInstall(const QVariantMap &options);
    // The live session types with this keyboard now (the passphrase is made with it, D59).
    Q_INVOKABLE void setTypingLayout(const QString &layout);
    Q_INVOKABLE void copyText(const QString &text);
    Q_INVOKABLE bool saveText(const QUrl &file, const QString &text);
    Q_INVOKABLE void restart();
    Q_INVOKABLE void quit();
    // "Repair this computer" (D55), with screens, through the repair engine (asimaos-repair
    // --json, installerrepair.cpp): the disks with Asima OS on them; what one holds, once its
    // passphrase opened it (nothing changes); then the repair. `repair` has the phase ("disks",
    // "probe", "run"), its state ("working", "ok", "error"), and what each phase found.
    Q_INVOKABLE void findRepairDisks();
    Q_INVOKABLE void probeRepair(const QString &disk, const QString &passphrase);
    // options: disk, passphrase, installStick (this USB stick's version), restoreAccount (the
    // settings and accounts from the newest snapshot).
    Q_INVOKABLE void startRepair(const QVariantMap &options);

    // Demo states for screenshots: installing, error, done; "-plain" installs without encryption;
    // repair-disks, repair-probed, repair-running, repair-done, repair-error.
    void setDemoState(const QString &state);

signals:
    void disksChanged();
    void installChanged();
    void repairChanged();
    void toast(const QString &message, const QString &tone);

private:
    void loadSystem();
    void loadDemoSystem();
    void resetInstall(bool encrypt = true);
    void setStep(const QString &id, const QString &state);
    void handleEvent(const QByteArray &line);
    void fail(const QString &message);
    void demoTick();
    QString findEngine() const;
    void runRepair(const QString &phase, const QStringList &args, const QString &secret);
    void repairEvent(const QByteArray &line);
    void repairFailed(const QString &message);
    void demoRepair(const QString &phase, const QVariantMap &options);
    void demoRepairState(const QString &what);
    QVariantList repairSteps(bool encrypted, bool stick, bool account) const;

    bool m_demo;
    bool m_dryRun;
    QVariantMap m_system, m_defaults, m_install;
    QVariantList m_disks;
    QPointer<QProcess> m_process;
    QByteArray m_buffer;
    QStringList m_log;
    QTimer m_demoTimer;
    double m_demoProgress = 0.0;
    bool m_encrypt = true;
    QVariantMap m_repair;
    QPointer<QProcess> m_repairProcess;
    QByteArray m_repairBuffer;
};
