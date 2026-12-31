#pragma once

#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

#include <QHash>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class QNetworkReply;
class SnapdClient;
class ServiceClient;

// Data and actions behind Asima App Center (D56): software of every platform that runs on Linux,
// in one place. Each kind of software is a row of the model (shown as cards in two columns, each
// naming its kind); the purposes are the categories in the side panel.
//
//   flatpak    Flathub (its API for the catalogue; `flatpak` installs for everyone)
//   snap       the Snap Store, through snapd's own API (polkit asks for the password)
//   appimage   AppImageHub's list; the file goes to ~/Applications with a menu entry
//   android    F-Droid's apps in Waydroid (Android itself is set up in Asima Setup, D69)
//   windows    Windows programs in Faugus Launcher (Proton), from Flathub
//   containers Distrobox containers and the programs exported from them; Toolbx and JuNest too
//   nix        your Nix profile
//   homebrew   Homebrew on Linux (/home/linuxbrew)
//   python     Python tools with pipx
//   node       Node tools with npm (Node.js in your home folder)
//   rust       Rust tools with cargo (rustup in your home folder)
//   go         Go tools with `go install` (Go in your home folder)
//   conda      Conda environments (Miniforge in your home folder)
//
// Everything runs as you, except what needs the administrator: Flatpak and Snap ask through
// polkit themselves, Homebrew's folder and Android are set up by system units, and Flatpak repair
// for everyone goes through Asima OS Manager's service. Changes run one at a time (the jobs),
// with their progress, also after the window is closed (background.h).
// The app goes online for the catalogues and downloads (D56); OS updates stay with Asima Hub.
// Demo mode: sample rows, no network.
class AppCenterEngine : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Backend)
    QML_SINGLETON
    Q_PROPERTY(bool demo READ demo CONSTANT)
    // [{ id, title, icon }]: the tabs.
    Q_PROPERTY(QVariantList purposes READ purposes CONSTANT)
    Q_PROPERTY(QString purpose READ purpose NOTIFY rowsChanged)
    Q_PROPERTY(QString query READ query NOTIFY rowsChanged)
    // The rows of the tab or the search: [{ kind, title, subtitle, icon, state (loading | ready |
    // setup | empty | error), message, items: [{ kind, id, name, summary, icon, version, installed }] }].
    Q_PROPERTY(QVariantList rows READ rows NOTIFY rowsChanged)
    // What is installed, one row per kind that has something: [{ kind, title, icon, items, tools: [{ id, title }] }].
    Q_PROPERTY(QVariantList installed READ installed NOTIFY installedChanged)
    // { checking, total, kinds: [{ kind, title, count, names }] }
    Q_PROPERTY(QVariantMap updates READ updates NOTIFY updatesChanged)
    // { busy, title, detail, percent (0–100, -1 while unknown), waiting, cancelling, queue: [{ index,
    // key, kind, setUp, title, action (install, remove, update, other), running }] }
    Q_PROPERTY(QVariantMap job READ job NOTIFY jobChanged)
    // The apps asked for and not finished yet: { "kind:id": "install" | "remove" }, so a second tap
    // waits for the first and the buttons say what is happening.
    Q_PROPERTY(QVariantMap pending READ pending NOTIFY jobChanged)
    // An app file opened with Asima App Center: { path, name, kind, title, detail, size, ok, problem }.
    Q_PROPERTY(QVariantMap file READ file NOTIFY fileChanged)
    // Each kind: [{ id, title, icon, ready, needsSetup (set up in Asima Setup) }].
    Q_PROPERTY(QVariantList kinds READ kinds NOTIFY installedChanged)
    // Flatpak apps' caches in memory (D55): on or off, for this person.
    Q_PROPERTY(bool cachesInMemory READ cachesInMemory NOTIFY installedChanged)
    // Where software comes from (Sources page): [{ kind, title, icon, source, detail, enabled, ready, needsSetup }];
    // a source switched off leaves the Apps pages and the search (Installed keeps showing its apps).
    Q_PROPERTY(QVariantList sources READ sources NOTIFY sourcesChanged)
    // Flatpak's remotes: [{ name, title, url, installation (system | user), enabled }].
    Q_PROPERTY(QVariantList remotes READ remotes NOTIFY sourcesChanged)
    // Every online address App Center uses (Stable 1.12): [{ id, title, url (this version's),
    // added (the person's own, tried when this version's doesn't answer) }]. Shipped addresses
    // change only with an update.
    Q_PROPERTY(QVariantList catalogues READ catalogues NOTIFY sourcesChanged)
    // AppImages: keep the previous file (in ~/Applications/.previous) when one is updated.
    Q_PROPERTY(bool keepPreviousAppImages READ keepPreviousAppImages WRITE setKeepPreviousAppImages NOTIFY installedChanged)
    // The app on the details page (Stable 1.12): { id, kind, item (as in the rows), name, icon,
    // summary, developer, description: [paragraphs], screenshots: [url], license, homepage, version,
    // downloadSize, installedSize, permissions: [{ icon, title, risky }], rating: { average (1–5),
    // total }, loading }; empty when no details page is open.
    Q_PROPERTY(QVariantMap details READ details NOTIFY detailsChanged)
    // What App Center installed, updated and removed, newest first (Stable 1.12): [{ when, title,
    // message, ok }].
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
    // The look Asima Hub applied ("Reinvent Asima OS UI", look.cpp): { id, title }; empty when
    // none is (or it was undone).
    Q_PROPERTY(QVariantMap look READ look NOTIFY lookChanged)
    // Asima UI's looks, Plasma only (Asima Setup → Design, asimaos-official, 11 December 2026): General, Pro
    // and Gamer, one global theme each from the KDE Store: [{ id, title, summary, credit, accent,
    // dark, panel (floating | bar | dock), preview (the store's picture, when known), applied }].
    Q_PROPERTY(QVariantList asimaLooks READ asimaLooks NOTIFY lookChanged)

public:
    static inline AppCenterEngine *instance = nullptr;
    static AppCenterEngine *create(QQmlEngine *, QJSEngine *)
    {
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        return instance;
    }

    // window: false for the background check (no catalogues).
    explicit AppCenterEngine(bool demo, bool window = true, QObject *parent = nullptr);

    bool demo() const { return m_demo; }
    QVariantList purposes() const;
    QString purpose() const { return m_purpose; }
    QString query() const { return m_query; }
    QVariantList rows() const { return m_rows; }
    QVariantList installed() const { return m_installed; }
    QVariantMap updates() const { return m_updates; }
    QVariantMap pending() const { return m_pending; }
    QVariantMap job() const;
    QVariantMap file() const { return m_file; }
    QVariantList kinds() const;
    bool cachesInMemory() const;
    QVariantList sources() const;
    QVariantList remotes() const { return m_remotes; }

    Q_INVOKABLE void setPurpose(const QString &purpose);
    QVariantMap details() const { return m_details; }
    QVariantList history() const;
    // The details page: a Flatpak app's from Flathub (description, screenshots, sizes,
    // permissions) and its ratings from ODRS (the ones KDE Discover shows); other kinds show what
    // their catalogue gives.
    Q_INVOKABLE void showDetails(const QVariantMap &item);
    Q_INVOKABLE void closeDetails();
    Q_INVOKABLE void clearHistory();
    // KDE's Flatpak permission settings (System Settings → Flatpak Permission Settings).
    Q_INVOKABLE void openFlatpakSettings();
    Q_INVOKABLE void search(const QString &text);
    Q_INVOKABLE void install(const QVariantMap &item);
    // Cancels a change: index 0 is the one running (its program gets Ctrl+C, a download or a Snap
    // change is aborted, a system unit stopped), the others are taken out of the queue. A set-up
    // cancelled before it ran takes the installs waiting for it along.
    Q_INVOKABLE void cancel(int index);
    // The same for an app's change ("kind:id", as in pending): its Cancel button.
    Q_INVOKABLE void cancelPending(const QString &key);
    Q_INVOKABLE void remove(const QVariantMap &item);
    Q_INVOKABLE void open(const QVariantMap &item);
    // Sets a kind up (Android, Homebrew, Node.js, Rust, Go, pipx, Conda, Faugus Launcher, JuNest):
    // in Asima Setup, which runs this engine with setSetUpHere(true) (D69). In App Center it opens
    // Asima Setup at the kind's page instead (openSetup), and so does installing an app of a kind
    // that isn't set up yet.
    Q_INVOKABLE void setUp(const QString &kind);
    Q_INVOKABLE void openSetup(const QString &kind);
    void setSetUpHere(bool on) { m_setUpHere = on; }
    void getAsimaHub();   // Asima Setup's "Get Asima Hub" (also `--set-up asimahub`)
    // Sources: a kind's catalogue on or off; Flatpak remotes added (a .flatpakrepo address, or a
    // repository's address), removed, or switched off and on.
    Q_INVOKABLE void setSourceEnabled(const QString &kind, bool on);
    Q_INVOKABLE void addRemote(const QString &name, const QString &url);
    Q_INVOKABLE void removeRemote(const QString &name, const QString &installation);
    Q_INVOKABLE void setRemoteEnabled(const QString &name, const QString &installation, bool on);
    Q_INVOKABLE void refreshSources();
    QVariantList catalogues() const;
    // The person's own address for one of them ("" removes it); https only.
    Q_INVOKABLE void setCatalogue(const QString &id, const QString &url);
    Q_INVOKABLE void setCatalogueFirst(const QString &id, bool first);
    // The address this version ships for `id`.
    static QString catalogue(const QString &id);
    // tool: cleanup, repair, unused (Flatpak), menu (AppImage), garbage (Nix), stop, remove (Android) …
    Q_INVOKABLE void tool(const QString &kind, const QString &tool);
    // Every kind's leftovers at once: unused Flatpak runtimes, old Nix versions, AppImage leftovers,
    // App Center's downloads.
    Q_INVOKABLE void freeUpSpace();
    Q_INVOKABLE void refreshInstalled();
    Q_INVOKABLE void checkUpdates();
    Q_INVOKABLE void updateKind(const QString &kind);
    Q_INVOKABLE void updateAll();
    // An app file: what it is, then installing it.
    Q_INVOKABLE void openFile(const QString &path);
    // asCommand: an AppImage also becomes a command in the terminal (~/.local/bin).
    Q_INVOKABLE void installFile(bool asCommand = false);
    bool keepPreviousAppImages() const;
    void setKeepPreviousAppImages(bool on);
    // A file dropped on the window, or opened later: what it is, then the App file page.
    Q_INVOKABLE void openDropped(const QUrl &url);
    Q_INVOKABLE void openUrl(const QString &url);
    Q_INVOKABLE void openUpdater();
    // Keeps each Flatpak app's cache in memory (/run/asimaos/appcache), or on the disk again.
    Q_INVOKABLE void setCachesInMemory(bool on);

    // Without a window (the user timer asimaos-appcenter-updates): counts the updates, then
    // tells the person in a notification; `done` runs when that is finished.
    void checkUpdatesQuietly(std::function<void(int)> done);
    void setDemoState(const QString &state);

    // A look Asima Hub applied before D69 ("Reinvent Asima OS UI", look.cpp) is undone in Setup
    // Asima's Look page; the Hub no longer applies any.
    Q_INVOKABLE void undoLook();
    QVariantMap look() const;
    // Installs one of Asima UI's looks from the KDE Store (its global theme and, through KNewStuff,
    // the parts it names) and applies it with its panel layout; Undo puts back the look from before
    // the first one.
    Q_INVOKABLE void applyAsimaLook(const QString &id);
    // The store's pictures of the three, for the Design page.
    Q_INVOKABLE void loadAsimaLookPreviews();
    QVariantList asimaLooks() const;

signals:
    void rowsChanged();
    void installedChanged();
    void updatesChanged();
    void jobChanged();
    void fileChanged();
    void sourcesChanged();
    void detailsChanged();
    void historyChanged();
    void lookChanged();
    void toast(const QString &message, const QString &tone);
    // A change has ended (its title, and the sentence that says how): for the notification when
    // the window is closed.
    void jobFinished(const QString &title, const QString &message, bool ok);

private:
    // One step of a change: a program (as you), a download, a call to snapd or a system unit.
    struct Step {
        QString title;
        QString program;
        QStringList args;
        QString url, path, sha256, sha256Url;   // a download, checked when a checksum is given
        QString snapMethod, snapPath;
        QByteArray snapBody;
        QString unit;                           // started through systemd (polkit), waited for
        std::function<bool()> action;           // a small step in this process (files, menus)
    };
    struct Job {
        QString kind, title, done, failed;
        QList<Step> steps;
        bool setUp = false;                       // sets its kind up
        std::function<QList<Step>()> prepare;     // the steps, made when the job starts (after a set-up)
        QString action;                           // install, remove or update (the queue the pages show)
        QString pendingKey;                       // "kind:id" of the app it is for (see m_pending)
    };

    void loadRows();
    void setRow(const QString &kind, const QVariantList &items, const QString &state = QStringLiteral("ready"),
                const QString &message = QString());
    QVariantMap rowFor(const QString &kind) const;
    QStringList kindsFor(const QString &purpose) const;
    void browse(const QString &kind, const QString &purpose);
    void searchKind(const QString &kind, const QString &text);
    bool ready(const QString &kind) const;
    QVariantList installedItems(const QString &kind) const;
    void markInstalled(QVariantList &items) const;
    QList<Step> installSteps(const QVariantMap &item) const;
    QList<Step> removeSteps(const QVariantMap &item) const;
    QList<Step> updateSteps(const QString &kind) const;
    QList<Step> setUpSteps(const QString &kind) const;
    // Queues the kind's set-up, then calls `then` (at once, or after a download's address is found).
    void setUpThen(const QString &kind, std::function<void()> then);
    void enqueueInstall(const QVariantMap &item, bool afterSetUp);
    QStringList shown(const QStringList &kinds) const;   // without the sources switched off
    void countUpdates(const QString &kind, std::function<void(int, QStringList)> done);
    // An AppImage with its own update information: `done(url)` with the newer file's address, or
    // `done({})` when it is the newest or that can't be told.
    void appImageUpdate(const QString &file, const QString &info, std::function<void(const QString &)> done);
    void loadDemo();
    void applyCaches(const QVariantList &apps, bool on);

    QVariantMap m_pending;                    // see the property pending
    void dropPending(const QString &key);
    void enqueue(const Job &job);
    int jobPercent() const;
    void runNext();
    void runStep();
    void stepDone(bool ok, const QString &detail = QString());

    // HTTPS with a small cache (~/.cache/asimaos-appcenter), so the tabs open fast and offline.
    void getJson(const QString &url, int maxAgeHours, std::function<void(const QJsonDocument &, bool)> done,
                 const QByteArray &postJson = QByteArray());
    QString cacheFile(const QString &url) const;

    bool m_demo;
    QString m_purpose = QStringLiteral("all");
    QString m_query;
    QVariantList m_rows, m_installed;
    QVariantMap m_updates, m_file;
    QHash<QString, QSet<QString>> m_installedIds;
    QNetworkAccessManager m_net;
    QHash<QString, QString> m_lookPreviews;   // Asima UI look → the KDE Store's picture of it
    SnapdClient *m_snapd = nullptr;
    ServiceClient *m_maintenance = nullptr;
    QList<Job> m_jobs;
    int m_step = -1;
    int m_percent = -1;   // of the step running now, when its tool says
    QString m_detail;
    QPointer<QProcess> m_process;
    QPointer<QNetworkReply> m_reply;          // the download running now, for Cancel
    QString m_unitRunning;                    // the system unit running now, for Cancel
    bool m_cancelling = false;                // Cancel was asked for the running change
    bool m_setUpHere = false;                 // set-ups run here (Asima Setup), not in App Center
    int m_generation = 0;   // rows of an older tab or search don't land in a newer one
    bool m_demoCaches = false;
    QVariantList m_remotes;
    QHash<QString, QList<QVariantMap>> m_afterSetUp;   // installs waiting for their kind's set-up to be queued
    QSet<QString> m_setUpQueued;                       // kinds whose set-up is in the queue
    QVariantMap m_details;
    void addHistory(const QString &title, const QString &message, bool ok);
    void applyPermissions(const QJsonObject &permissions);
};
