#pragma once

// The desktop the apps run in: KDE Plasma (Asima OS) or COSMIC (Asima OS Cosmic). One build of
// the apps serves both editions, so what differs between the desktops is asked here, chosen when
// the app starts (XDG_CURRENT_DESKTOP), never when it is built.

#include <QString>
#include <QStringList>

namespace Desktop {

enum class Kind { Kde, Cosmic, Other };

Kind kind();
inline bool isCosmic() { return kind() == Kind::Cosmic; }
inline bool isKde() { return kind() == Kind::Kde; }
// "kde", "cosmic" or "other", for the pages.
QString id();

// A terminal window running ARGS (Konsole, COSMIC Terminal, or the first terminal found);
// keepOpen: it stays after the program ends. False when none could be started.
bool openTerminal(const QStringList &args, bool keepOpen = false);

// One of the desktop's own settings pages: appearance (themes, colours, icons), displays,
// nightlight, users, power, sound, network, bluetooth, keyboard, mouse, touchpad, flatpak (the apps'
// permissions: KDE's page, or Flatseal where the desktop has none; false when it isn't installed),
// about, or "" for the start page. A KDE module's name (kcm_…) works too: on COSMIC its page there.
// False when nothing opened.
bool openSettings(const QString &area = QString());

// This session's keyboard layout (an XKB layout such as "de", or "layout:variant" such as
// "bd:probhat"), at once: KDE's own setting, which KWin reads again, or COSMIC's (cosmic-comp's
// xkb_config, which it watches). False when it couldn't be set.
bool setKeyboardLayout(const QString &keyboard);

// Signs the person out of this desktop session (KDE's own logout, else logind's). False when it
// couldn't be asked.
bool logout();

} // namespace Desktop
