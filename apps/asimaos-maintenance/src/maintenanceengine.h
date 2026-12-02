#pragma once

#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

class QNetworkAccessManager;
class ServiceClient;

// Data and actions behind Asima Maintenance: the system's health, Secure Boot and the disk's
// secrets, snapshots and backups, changed system files, the versions in the start menu and the
// factory reset.
//
// System mode: talks to asimaos-maintenanced (io.github.asimaos.Maintenance1, see apps/DESIGN.md):
// status as JSON, every change as an asynchronous call that polkit authorises. Without the
// service it shows what an unprivileged app can read, and says that changes need the service.
// Demo mode: realistic sample data (design work, screenshots, running outside Asima OS).
class MaintenanceEngine : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Backend)
    QML_SINGLETON
    Q_PROPERTY(bool demo READ demo CONSTANT)
    Q_PROPERTY(QVariantMap system READ system NOTIFY systemChanged)
    Q_PROPERTY(QVariantMap storage READ storage NOTIFY storageChanged)
    Q_PROPERTY(QVariantList snapshots READ snapshots NOTIFY snapshotsChanged)
    Q_PROPERTY(QVariantMap backup READ backup NOTIFY backupChanged)
    // Secure Boot and the Asima OS key, encryption, TPM unlock, system protection (Security page).
    Q_PROPERTY(QVariantMap protection READ protection NOTIFY protectionChanged)
    // Factory reset preparation: { prepared, recoveryKey } (the key is shown once).
    Q_PROPERTY(QVariantMap reset READ reset NOTIFY resetChanged)
    Q_PROPERTY(QVariantList health READ health NOTIFY healthChanged)
    Q_PROPERTY(QVariantList activity READ activity NOTIFY activityChanged)
    // Other systems in the start menu (Windows…): [{ id, name }], each can start once (Versions).
    Q_PROPERTY(QVariantList otherSystems READ otherSystems NOTIFY otherSystemsChanged)
    // The versions in the start menu (Versions page, moved from Asima Updater in Stable 1.12):
    // [{ version, role (running, next, backup, unfinished, failed, kept), menuTitle, statusText,
    //    tone, detail, installed, size, boot, fresh, startedOnce }].
    Q_PROPERTY(QVariantList versions READ versions NOTIFY versionsChanged)
    // { running, backup, unfinished: { version, tries } (D58), settingsRollback }.
    Q_PROPERTY(QVariantMap startMenu READ startMenu NOTIFY versionsChanged)
    // Files in /etc that differ from the factory version (System changes page).
    Q_PROPERTY(QVariantList changes READ changes NOTIFY changesChanged)
    // Flatpak apps: { apps, size, unused } (bytes; -1 when unknown).
    Q_PROPERTY(QVariantMap flatpak READ flatpak NOTIFY flatpakChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY checkingChanged)
    // Failed starts and kernel crashes (Health page): { kind, title, detail, when, log }.
    Q_PROPERTY(QVariantList crashes READ crashes NOTIFY crashesChanged)
    // The backups that can be restored (after loadBackups()): { id, when, detail }.
    Q_PROPERTY(QVariantList backupList READ backupList NOTIFY backupListChanged)
    // The problem report (after makeReport()), plain text the person edits before saving.
    Q_PROPERTY(QString report READ report NOTIFY reportChanged)
    Q_PROPERTY(bool reporting READ reporting NOTIFY reportChanged)
    Q_PROPERTY(QString uiHint READ uiHint NOTIFY uiHintChanged)
    // Stable 1.12 (Health page). The computer's disks over time, from the weekly health log:
    // [{ device, model, kind (ssd, hdd), used (% of rated wear), written (bytes), errors,
    //    newErrors (since Asima OS began watching), since, passed, wear: [{ t, v }], yearsLeft }].
    Q_PROPERTY(QVariantList disks READ disks NOTIFY healthExtrasChanged)
    // The last start (systemd-analyze): { total, phases: [{ id, seconds }], slowest: [{ name, seconds }] }.
    Q_PROPERTY(QVariantMap startTime READ startTime NOTIFY healthExtrasChanged)
    // The self-maintenance: [{ id, title, every, last, next }], and when it runs:
    // { window (any, night, evening), pluggedIn }.
    Q_PROPERTY(QVariantList timers READ timers NOTIFY healthExtrasChanged)
    Q_PROPERTY(QVariantMap maintenanceWindow READ maintenanceWindow NOTIFY healthExtrasChanged)
    // "Why is the fan loud": { measuring, busy (0–1, all cores), users: [{ name, icon, kind, share,
    // core }], fans: [{ label, rpm }], temps: { cpu, gpu, … } }.
    Q_PROPERTY(QVariantMap load READ load NOTIFY loadChanged)
    // Asima Rescue on a USB stick (Versions page): { available (Rescue is on the ESP), sticks:
    // [{ path, name, size, mounted }], looking, last: { device, state (writing, done, failed), error } }.
    Q_PROPERTY(QVariantMap rescueStick READ rescueStick NOTIFY rescueStickChanged)
    // An update from another Asima OS PC on this network (Versions page, D62): { sharing (the file
    // this PC shares, for an hour), looking, found: [{ name, version, url, file }], downloading
    // (0–1, -1 when not) }. Update files are signed, so a file from another PC is checked like any
    // other; Asima Updater installs it.
    Q_PROPERTY(QVariantMap network READ network NOTIFY networkChanged)

public:
    // The one instance main() makes; QML gets it as the Backend singleton (known at build time,
    // so qmllint and the QML compiler see its properties).
    static inline MaintenanceEngine *instance = nullptr;
    static MaintenanceEngine *create(QQmlEngine *, QJSEngine *)
    {
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        return instance;
    }

    explicit MaintenanceEngine(bool demo, QObject *parent = nullptr);

    bool demo() const { return m_demo; }
    QVariantMap system() const { return m_system; }
    QVariantMap storage() const { return m_storage; }
    QVariantList snapshots() const { return m_snapshots; }
    QVariantMap backup() const { return m_backup; }
    QVariantMap protection() const { return m_protection; }
    QVariantMap reset() const { return m_reset; }
    QVariantList health() const { return m_health; }
    QVariantList activity() const { return m_activity; }
    QVariantList changes() const { return m_changes; }
    QVariantList otherSystems() const { return m_otherSystems; }
    QVariantList versions() const { return m_versions; }
    QVariantMap startMenu() const { return m_startMenu; }
    QVariantMap flatpak() const { return m_flatpak; }
    bool checking() const { return m_checking; }
    QVariantList crashes() const { return m_crashes; }
    QVariantList backupList() const { return m_backupList; }
    QString report() const { return m_report; }
    bool reporting() const { return m_reporting; }
    QString uiHint() const { return m_uiHint; }
    QVariantList disks() const { return m_disks; }
    QVariantMap startTime() const { return m_startTime; }
    QVariantList timers() const { return m_timers; }
    QVariantMap maintenanceWindow() const { return m_window; }
    QVariantMap load() const { return m_load; }
    QVariantMap rescueStick() const { return m_rescueStick; }

    // The Health page's readings: the disks, the last start and the self-maintenance timers.
    Q_INVOKABLE void readHealthExtras();
    Q_INVOKABLE void measureLoad();
    Q_INVOKABLE void setMaintenanceWindow(const QString &window, bool pluggedIn);
    Q_INVOKABLE void findRescueSticks();
    Q_INVOKABLE void makeRescueStick(const QString &device);
    // The start menu at every start, or only while a key is held at start (the default).
    Q_INVOKABLE void setStartMenuShown(bool shown);
    QVariantMap network() const { return m_network; }
    Q_INVOKABLE void shareUpdate(const QUrl &file);
    Q_INVOKABLE void stopSharing();
    Q_INVOKABLE void findOnNetwork();
    Q_INVOKABLE void getFromNetwork(const QString &url, const QString &file);
    // Files or folders picked in a home snapshot (/home/.snapshots/STAMP/NAME/…) go back to their
    // place in the home folder; what is there now stays, the copy gets "(from DATE)" in its name.
    Q_INVOKABLE void restoreFromSnapshot(const QList<QUrl> &items);

    Q_INVOKABLE void backupNow();
    Q_INVOKABLE void snapshotNow();
    // A folder (USB drive, mounted share) or a restic address, and the backup's password.
    Q_INVOKABLE void configureBackup(const QString &destination, const QString &password);
    Q_INVOKABLE void openSnapshots();
    // Automatic snapshots: "daily", "weekly", "monthly" or "off".
    Q_INVOKABLE void setSnapshotSchedule(const QString &schedule);
    // Restoring: the list of backups, then one into a new folder in the person's home.
    Q_INVOKABLE void loadBackups();
    Q_INVOKABLE void restoreBackup(const QString &id);
    // The problem report: made on this computer; saved or copied by the person.
    Q_INVOKABLE void makeReport();
    Q_INVOKABLE bool saveReport(const QString &text, const QUrl &file);
    Q_INVOKABLE void copyText(const QString &text);
    // Asima Hub (the online app): opens it, or its download when it isn't installed (D54).
    Q_INVOKABLE void openHub();
    Q_INVOKABLE void runHealthCheck();
    Q_INVOKABLE void clearHealthHistory();      // forgets the recorded failed starts and crashes
    // Security (D10, D16). Secrets are passed straight on to asimaos-maintenanced and never kept.
    Q_INVOKABLE QString approveAsimaKey();          // queues the MOK import; returns the one-time code
    Q_INVOKABLE void cancelKeyApproval();
    // Approved keys besides this version's (protection.otherKeys): removed and blocked (MOKX) at
    // the next start, confirmed with a one-time code (protection.retireCode).
    Q_INVOKABLE void retireKeys(const QStringList &ids);
    // Own Secure Boot keys in the firmware (protection.ownKeys): save the firmware's lists and
    // make this computer's keys; then, in Setup Mode, write them (leaving out `drop`).
    Q_INVOKABLE void prepareOwnKeys();
    Q_INVOKABLE void enrollOwnKeys(const QStringList &drop);
    Q_INVOKABLE void cancelRetireKeys();
    Q_INVOKABLE void restartNow();
    Q_INVOKABLE void restartToFirmware();            // works without the service (logind)
    Q_INVOKABLE void enrollTpm(const QString &passphrase);
    // The optional way (D49): the TPM opens the disk only together with a PIN typed at every start.
    Q_INVOKABLE void enrollTpmPin(const QString &passphrase, const QString &pin);
    Q_INVOKABLE void removeTpm();
    Q_INVOKABLE void changePassphrase(const QString &current, const QString &next);
    Q_INVOKABLE QString newRecoveryKey(const QString &current);
    // Reset to a fresh installation of the current version (D7, D12, D13).
    Q_INVOKABLE void prepareFactoryReset(const QVariantMap &fresh);   // the new disk secrets first (encrypted disks)
    Q_INVOKABLE void cancelFactoryReset();
    Q_INVOKABLE void factoryReset();
    // System changes: the difference to the factory file, and restoring it at the next start.
    Q_INVOKABLE QString diff(const QString &path) const;
    Q_INVOKABLE void revertChange(const QString &path);
    // Puts the entry this start came from first in the firmware's start order.
    // The start menu: a version for the next start only, or "current" from the next start on
    // (going back to the backup; "Try it again" and "Keep this one" after a version that didn't
    // finish starting, D58).
    Q_INVOKABLE void startVersionOnce(const QString &version);
    // Another system in the start menu (Windows…, otherSystems) at the next start only.
    Q_INVOKABLE void startOtherOnce(const QString &id, const QString &name);
    Q_INVOKABLE void makeVersionCurrent(const QString &version);
    // Every setting back to this version's defaults at the next start (restarts the computer).
    Q_INVOKABLE void resetSettings();
    Q_INVOKABLE void openApp(const QString &command);

    // Puts the demo into a state for screenshots: backup-tab, backup-setup, health-checking,
    // security-setup, security-pending, security-plain, reset-key.
    void setDemoState(const QString &state);

    // Reads the service's status again (the window came back: another app may have changed it).
    Q_INVOKABLE void refresh();

signals:
    void otherSystemsChanged();
    void versionsChanged();
    void systemChanged();
    void storageChanged();
    void snapshotsChanged();
    void backupChanged();
    void protectionChanged();
    void resetChanged();
    void healthChanged();
    void activityChanged();
    void changesChanged();
    void flatpakChanged();
    void checkingChanged();
    void uiHintChanged();
    void crashesChanged();
    void backupListChanged();
    void reportChanged();
    void healthExtrasChanged();
    void loadChanged();
    void rescueStickChanged();
    void networkChanged();
    void toast(const QString &message, const QString &tone);
    void recoveryKeyMade(const QString &key);   // system mode: newRecoveryKey() answers later

private:
    void refreshFromService();
    void applyServiceStatus(const QJsonObject &s);
    void applyVersions(const QJsonObject &s);
    void loadDemo();
    void loadSystem();
    void readChanges();
    void readFlatpak();
    void needsService(const QString &action);

    ServiceClient *m_service = nullptr;   // asimaos-maintenanced; none in demo mode or when it's missing
    bool m_demo;
    bool m_checking = false;
    bool m_reporting = false;
    QString m_report;
    QVariantList m_crashes, m_backupList;
    QString m_uiHint;
    QVariantMap m_account;   // the person using the app (their name, for restoring a backup)
    QVariantMap m_system, m_storage, m_backup, m_protection, m_reset, m_flatpak;
    QVariantList m_snapshots, m_health, m_activity, m_changes;
    QVariantList m_otherSystems;
    QVariantList m_versions;
    QVariantList m_disks, m_timers;
    QVariantMap m_startTime, m_window, m_load, m_rescueStick, m_network;
    QNetworkAccessManager *m_net = nullptr;   // downloads from another PC on this network
    void loadDemoExtras();
    void readTimers();
    void readStartTime();
    QVariantMap m_startMenu;
    QStringList m_newDefaults;   // from asimaos-maintenanced
};
