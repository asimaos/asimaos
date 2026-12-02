#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>
#include <functional>

// Battery care through KDE's own charge-limit helper (PowerDevil's, the one System Settings → Power
// Management uses), so there is one owner for the setting (Stable 1.12; design principle 2). Two
// ways, as KDE has them:
//   - a limit in percent: the battery's charge thresholds (ThinkPad, ASUS, Dell, …);
//   - on or off, at a level the laptop decides: Lenovo's conservation mode.
// Reading needs no password; setting asks for the administrator's (KDE's own rule).
class BatteryCare : public QObject
{
    Q_OBJECT

public:
    explicit BatteryCare(QObject *parent = nullptr);

    // What this battery supports and the current limit:
    // { supported, value (percent, 100 = off), fixed (on/off only) }.
    void read(std::function<void(const QVariantMap &)> done);

    // `percent` below 100 turns battery care on (at that level where the laptop allows one), 100
    // turns it off. `done(ok, message)`; the message says why it failed.
    void set(int percent, std::function<void(bool, const QString &)> done);

private:
    bool m_fixed = false;       // conservation mode: on or off only
    bool m_hasStart = false;    // the battery also takes a start threshold
};
