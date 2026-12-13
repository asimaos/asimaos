#pragma once

// Where the Asima OS apps find the tools Asima App Center installs in the home folder (D56), so the
// apps agree on one list. Setup Asima's Developer tools page sets up the development-only ones
// (Stable 1.12: Python, Node.js, Rust, Go, Conda); App Center lists their programs and does the
// work in its queue.

#include <QString>
#include <QStringList>

namespace DevTools {

// The development-only kinds, set up from Setup Asima.
QStringList devKinds();
// ~/.local/share/asimaos: Node.js, Go, pipx's own environment.
QString toolsDir();
// Each kind's program, where Asima App Center puts it or else on the PATH; empty when missing.
// Kinds: homebrew, python (pipx), node (npm), rust (cargo), go, conda, nix, containers (distrobox).
QString program(const QString &kind);

} // namespace DevTools
