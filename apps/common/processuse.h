#pragma once

#include <QObject>
#include <QPair>
#include <QString>
#include <QVariantList>

#include <functional>

// What's using the processor (Stable 1.12): the apps and programs that used the most processor
// time over a few seconds. Asima Manager's "What's using the battery" counts the person's own apps;
// Asima Maintenance's "Why is the fan loud" counts everything on the computer, system services and
// the kernel included.
namespace ProcessUse {

enum class Whose { Mine, Everyone };

// Measures for `seconds` and hands back the `top` users, [{ name, icon, kind (app, service,
// program or kernel), share (of what was used, 0–1), core (% of one processor core) }], and how
// busy the whole processor was (0–1, all cores).
void measure(QObject *context, Whose whose, int seconds, int top,
             std::function<void(const QVariantList &users, double busy)> done);

// An app's name and icon from its desktop file, when the id is one.
QPair<QString, QString> appLooks(const QString &id);

} // namespace ProcessUse
