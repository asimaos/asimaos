#include "background.h"
#include "appcenterengine.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickWindow>
#include <QTimer>

const QString Background::service = QStringLiteral("io.github.asimaos.AppCenter");
const QString Background::path = QStringLiteral("/io/github/asimaos/AppCenter");

namespace {

const QString kJobServer = QStringLiteral("org.kde.JobViewServer");
const QString kJobView = QStringLiteral("org.kde.JobViewV3");
const QString kDesktopEntry = QStringLiteral("io.github.asimaos.AppCenter");

// The engine's job as KDE's job view shows it: the change, what it does now, how far it is, and
// how many wait after it.
QVariantMap viewState(const QVariantMap &job)
{
    QVariantMap state{{QStringLiteral("title"), job.value(QStringLiteral("title"))},
                      {QStringLiteral("infoMessage"), job.value(QStringLiteral("detail"))}};
    const int percent = job.value(QStringLiteral("percent")).toInt();
    if (percent >= 0)
        state.insert(QStringLiteral("percent"), uint(percent));
    const int waiting = job.value(QStringLiteral("waiting")).toInt();
    if (waiting > 0) {
        state.insert(QStringLiteral("descriptionLabel1"), QCoreApplication::translate("Background", "After it"));
        state.insert(QStringLiteral("descriptionValue1"), QCoreApplication::translate("Background", "%n more change(s)", "", waiting));
    }
    return state;
}

void callView(const QString &path, const QString &method, const QVariantList &args)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kJobServer, path, kJobView, method);
    m.setArguments(args);
    QDBusConnection::sessionBus().send(m);
}

void endViewAt(const QString &path)
{
    // Finished, no error; "transient" in the request keeps Plasma from saying so a second time.
    callView(path, QStringLiteral("terminate"), {uint(0), QString(), QVariantMap()});
}

} // namespace

Background::Background(AppCenterEngine *engine, QQuickWindow *window, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_window(window)
{
    // Closing the window doesn't end the app while changes still run (windowShown decides).
    qGuiApp->setQuitOnLastWindowClosed(false);
    connect(window, &QWindow::visibleChanged, this, &Background::windowShown);
    connect(engine, &AppCenterEngine::jobChanged, this, &Background::jobChanged);
    connect(engine, &AppCenterEngine::jobFinished, this, &Background::jobFinished);
    // With the window closed, a warning (a set-up's download not found…) becomes a notification.
    connect(engine, &AppCenterEngine::toast, this, [this](const QString &message, const QString &tone) {
        if (m_background && tone == QLatin1String("warn"))
            notify(message, QString(), QStringLiteral("dialog-warning"));
    });
}

void Background::SetUp(const QString &kind)
{
    m_engine->setUp(kind);
    if (m_window && !m_window->isVisible() && !m_background)
        startHidden();
}

void Background::startHidden()
{
    m_hidden = true;
    m_background = true;
    if (m_engine->job().value(QStringLiteral("busy")).toBool())
        requestView();
    // A set-up may first look up its download; if nothing was queued after two minutes, end.
    QTimer::singleShot(120 * 1000, this, [this] {
        if (m_background && !m_engine->job().value(QStringLiteral("busy")).toBool())
            QCoreApplication::quit();
    });
}

void Background::Open(const QString &page, const QString &file, bool updateAll, const QString &search, const QString &token)
{
    QString show = page;
    if (!search.isEmpty()) {
        m_engine->search(search);
        show = QStringLiteral("store");
    }
    if (!file.isEmpty()) {
        m_engine->openFile(file);
        show = QStringLiteral("file");
    }
    if (updateAll)
        m_engine->updateAll();
    if (m_window && !show.isEmpty())
        m_window->setProperty("page", show);
    present(token);
}

void Background::present(const QString &token)
{
    if (!m_window)
        return;
    // Qt's Wayland platform hands this token to the compositor on the next activation.
    if (!token.isEmpty())
        qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
    m_window->show();
    m_window->raise();
    m_window->requestActivate();
}

void Background::Install(const QStringList &apps, const QString &token)
{
    present(token);
    m_engine->requestInstall(apps);
}

void Background::ApplyLook(const QString &look, const QString &token)
{
    present(token);
    m_engine->requestLook(look);
}

void Background::UndoLook(const QString &token)
{
    present(token);
    m_engine->requestUndoLook();
}

QString Background::Look()
{
    const QVariantMap look = m_engine->look();
    return look.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(look)).toJson(QJsonDocument::Compact));
}

void Background::windowShown(bool visible)
{
    if (visible) {
        // Back on screen: the window shows the progress itself again.
        m_background = m_hidden = false;
        endView();
        return;
    }
    if (!m_engine->job().value(QStringLiteral("busy")).toBool())
        return QCoreApplication::quit();
    m_background = true;
    requestView();
}

void Background::jobChanged()
{
    if (!m_background)
        return;
    const QVariantMap job = m_engine->job();
    if (!job.value(QStringLiteral("busy")).toBool())
        return quitWhenIdle();
    if (job.value(QStringLiteral("title")).toString() != m_viewTitle)
        return requestView();   // the next change, after the one that ended
    if (!m_viewPath.isEmpty())
        callView(m_viewPath, QStringLiteral("update"), {viewState(job)});
}

void Background::jobFinished(const QString &, const QString &message, bool ok)
{
    if (!m_background)
        return;
    endView();
    notify(message, QString(), ok ? kDesktopEntry : QStringLiteral("dialog-error"));
}

void Background::requestView()
{
    endView();
    const QVariantMap job = m_engine->job();
    if (!job.value(QStringLiteral("busy")).toBool())
        return;
    m_viewTitle = job.value(QStringLiteral("title")).toString();
    const int id = ++m_viewId;
    QVariantMap hints = viewState(job);
    hints.insert(QStringLiteral("immediate"), true);
    hints.insert(QStringLiteral("transient"), true);
    QDBusMessage m = QDBusMessage::createMethodCall(kJobServer, QStringLiteral("/JobViewServer"), QStringLiteral("org.kde.JobViewServerV2"),
                                                    QStringLiteral("requestView"));
    m << kDesktopEntry << 0 << hints;   // capabilities 0: it can't be paused or cancelled from there
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, id] {
        const QDBusPendingReply<QDBusObjectPath> r = *w;
        w->deleteLater();
        if (r.isError())
            return;   // no Plasma notification area: the notification at the end still comes
        const QString view = r.value().path();
        if (id != m_viewId || !m_background)
            return endViewAt(view);
        m_viewPath = view;
        callView(m_viewPath, QStringLiteral("update"), {viewState(m_engine->job())});
    });
}

void Background::endView()
{
    ++m_viewId;
    m_viewTitle.clear();
    if (!m_viewPath.isEmpty())
        endViewAt(m_viewPath);
    m_viewPath.clear();
}

void Background::notify(const QString &summary, const QString &body, const QString &icon)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"),
                                                    QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
    m << QStringLiteral("Asima App Center") << uint(0) << icon << summary << body << QStringList()
      << QVariantMap{{QStringLiteral("desktop-entry"), kDesktopEntry}} << int(-1);
    // Waited for, so it is sent before the app ends.
    QDBusConnection::sessionBus().call(m, QDBus::Block, 3000);
}

void Background::quitWhenIdle()
{
    // A moment for the last view to close; a window opened again meanwhile keeps the app.
    QTimer::singleShot(500, this, [this] {
        if (m_background && !m_engine->job().value(QStringLiteral("busy")).toBool())
            QCoreApplication::quit();
    });
}
