#pragma once

#include <QString>
#include <QVariantList>
#include <QVariantMap>

// The games on this computer (Stable 1.12), read from the launchers' own files, offline: Steam's
// libraries (Flatpak or native) and Heroic's Epic and GOG games. Each Steam game can have a
// profile, applied by asimaos-game-profiles while it runs.
namespace GameLibrary {

// { games: [{ id, name, store (steam, epic, gog), kind (game, tool), size, library, profile:
//    { power, scheduler } }],
//   libraries: [{ path, store, size, games, free, total }] }
QVariantMap read();

// Saves (or, with nothing chosen, removes) a Steam game's profile; true when written.
bool saveProfile(const QString &id, const QString &name, const QString &power, const QString &scheduler);

QVariantMap demo();

} // namespace GameLibrary
