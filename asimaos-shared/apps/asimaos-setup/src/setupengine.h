#pragma once

#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

// Data and actions behind the Asima OS set-up (D59): the first start after every installation and
// factory reset asks for the language, keyboard, time zone, computer name and account, before
// anyone can sign in. It runs in its own session as the set-up account (asimaos-setup) and
// changes the system through systemd's and AccountsService's own services, which polkit lets that
// account use (50-asimaos-setup.rules); asimaos-setup-done.service ends it for good.
// Demo mode: the same pages, nothing changes (design work, screenshots).
class SetupEngine : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Backend)
    QML_SINGLETON
    Q_PROPERTY(bool demo READ demo CONSTANT)
    // [{ id, title, subtitle, english, keyboard, timezone }]: every language Linux has.
    Q_PROPERTY(QVariantList languages READ languages CONSTANT)
    Q_PROPERTY(QVariantList keyboards READ keyboards CONSTANT)
    Q_PROPERTY(QVariantList timezones READ timezones CONSTANT)
    // { language, keyboard, timezone }: what is shown first.
    Q_PROPERTY(QVariantMap defaults READ defaults CONSTANT)
    // { state: idle | working | done | error, step, message }
    Q_PROPERTY(QVariantMap progress READ progress NOTIFY progressChanged)

public:
    static inline SetupEngine *instance = nullptr;
    static SetupEngine *create(QQmlEngine *, QJSEngine *)
    {
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        return instance;
    }

    explicit SetupEngine(bool demo, QObject *parent = nullptr);

    bool demo() const { return m_demo; }
    QVariantList languages() const { return m_languages; }
    QVariantList keyboards() const { return m_keyboards; }
    QVariantList timezones() const { return m_timezones; }
    QVariantMap defaults() const { return m_defaults; }
    QVariantMap progress() const { return m_progress; }

    Q_INVOKABLE QString localTime(const QString &timezone) const;
    Q_INVOKABLE QString usernameProblem(const QString &name) const;    // empty when fine
    Q_INVOKABLE QString hostnameProblem(const QString &name) const;    // empty when fine
    Q_INVOKABLE QString suggestUsername(const QString &fullName) const;
    Q_INVOKABLE QString suggestHostname(const QString &username) const;
    // choices: language, keyboard, timezone, hostname, fullName, username, password. Applied one
    // after another; then the set-up ends and the login screen shows the new account.
    Q_INVOKABLE void finish(const QVariantMap &choices);

signals:
    void progressChanged();

private:
    void loadLists();
    void setProgress(const QString &state, const QString &step, const QString &message = QString());

    bool m_demo;
    QVariantList m_languages, m_keyboards, m_timezones;
    QVariantMap m_defaults, m_system, m_progress;
    QSet<QString> m_systemNames;   // accounts and groups the system already has
    QTimer m_demoTimer;
};
