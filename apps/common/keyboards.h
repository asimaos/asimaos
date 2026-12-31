#pragma once

#include <QVariantList>

// The keyboards the disk passphrase can be typed with at every start (D59): every layout that is
// printed on a physical keyboard, from XKB's own list (/usr/share/X11/xkb/rules/base.lst).
// Layouts are national keyboards as they are printed and sold; their physical variants (Dvorak,
// Colemak, BÉPO, AFNOR, Neo, InScript/Bolnagri, Probhat, OADG 109A, kr104, regional QWERTY/QWERTZ,
// Macintosh and Windows keyboards, layouts without dead keys, …) are printed keyboards too.
// Typing aids that are not a physical keyboard (phonetic transliteration layouts, OLPC, Braille,
// Buckwalter, one-handed Braille, sign language, Esperanto, the custom entry) are left out.
// Returns [{ id ("layout" or "layout:variant"), title }], English (US) first, then by title.
QVariantList physicalKeyboards();
