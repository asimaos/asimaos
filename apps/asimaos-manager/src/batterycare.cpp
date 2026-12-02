#include "batterycare.h"

#include <KAuth/Action>
#include <KAuth/ExecuteJob>

namespace {

const QString kHelper = QStringLiteral("org.kde.powerdevil.chargethresholdhelper");

// Runs one of the helper's actions and hands its reply to `done(ok, data, error)`.
void run(QObject *context, const QString &name, const QVariantMap &args,
         std::function<void(bool, const QVariantMap &, const QString &)> done)
{
    KAuth::Action action(kHelper + u'.' + name);
    action.setHelperId(kHelper);
    action.setArguments(args);
    KAuth::ExecuteJob *job = action.execute();
    QObject::connect(job, &KJob::result, context, [job, done] {
        done(job->error() == 0, job->data(), job->errorString());
    });
    job->start();
}

} // namespace

BatteryCare::BatteryCare(QObject *parent)
    : QObject(parent)
{
}

void BatteryCare::read(std::function<void(const QVariantMap &)> done)
{
    run(this, QStringLiteral("getthreshold"), {}, [this, done](bool ok, const QVariantMap &data, const QString &) {
        if (ok && data.value(QStringLiteral("chargeStopThreshold"), -1).toInt() > 0) {
            const int stop = data.value(QStringLiteral("chargeStopThreshold")).toInt();
            m_fixed = false;
            m_hasStart = data.value(QStringLiteral("chargeStartThreshold"), -1).toInt() >= 0;
            done({{"supported", true}, {"value", stop}, {"fixed", false}});
            return;
        }
        // No thresholds: Lenovo's conservation mode, on or off.
        run(this, QStringLiteral("getconservationmode"), {}, [this, done](bool ok, const QVariantMap &data, const QString &) {
            if (!ok) {
                done({{"supported", false}});
                return;
            }
            m_fixed = true;
            const bool on = data.value(QStringLiteral("batteryConservationModeEnabled")).toBool();
            done({{"supported", true}, {"value", on ? 80 : 100}, {"fixed", true}});
        });
    });
}

void BatteryCare::set(int percent, std::function<void(bool, const QString &)> done)
{
    const bool on = percent < 100;
    if (m_fixed) {
        run(this, QStringLiteral("setconservationmode"), {{QStringLiteral("batteryConservationModeEnabled"), on}},
            [done](bool ok, const QVariantMap &, const QString &error) { done(ok, error); });
        return;
    }
    // Off: back to charging fully (KDE's helper then sets the standard charge type). On: stop at
    // `percent`, and where the battery has a start threshold, start again 5 % below it.
    QVariantMap args{{QStringLiteral("chargeStopThreshold"), on ? percent : 100}};
    if (m_hasStart)
        args.insert(QStringLiteral("chargeStartThreshold"), on ? qMax(0, percent - 5) : 0);
    run(this, QStringLiteral("setthreshold"), args,
        [done](bool ok, const QVariantMap &, const QString &error) { done(ok, error); });
}
