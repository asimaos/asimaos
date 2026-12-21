# Asima OS

**Asima OS Linux** is an image-based operating system for **development, gaming and everyday use**,
built to be installed once and keep working: every update is a complete, verified system, and a
version that doesn't start goes back to the one before it by itself after five failed starts.

Two editions share one codebase, one builder and one tester:

- **Asima OS (Main)** — Arch Linux with KDE Plasma and the newest kernel, for advanced users:
  [`asimaos-main/`](asimaos-main/README.md)
  ([what works today](asimaos-main/docs/status.md), [changes](asimaos-main/CHANGELOG.md)).
- **Asima OS Cosmic LTS** — Arch Linux with COSMIC and the long-term kernel `linux-lts`, out of
  the box and long-term: [`asimaos-lts/`](asimaos-lts/README.md)
  ([status](asimaos-lts/docs/status.md)).

## Layout

| Path | What it is |
| --- | --- |
| `asimaos-main/` | Main's edition-specific builder settings, desktop and system files, docs and tests |
| `asimaos-lts/` | Cosmic LTS's edition-specific files, docs and tests |
| `asimaos-shared/` | Everything both editions share: the apps, services, engines, system files, builder stages and container files |
| `asimaos-builder/` | The unified builder profiles; the entry points are `asimaos-main/build.sh` and `asimaos-lts/build.sh` |
| `asimaos-testbed/` | The shared VM and service test tree |
| `build.sh`, `test.sh` | The front doors: pick an edition (1. Cosmic LTS, 2. Main) and run the build or the tests |

## Release and test status

The current release is **2026.12.20.1**: Stable 1.12 for Main and Stable 1.12.1 for Cosmic LTS.
Both editions passed the full 20–21 December 2026 virtual-machine round. Each edition's status
document says what is verified and what still needs real hardware; a VM pass is never a hardware
pass. Downloads and the signed update feed are on the website (the release files are on the
Internet Archive, with a SourceForge mirror to follow), with Asima Hub as the optional online
companion.

## Taking part

- [Contributing](CONTRIBUTING.md) — how to build, test and send changes
- [Credits](CREDITS.md) — the projects Asima OS is built from, and the help it had
- [How it is run](GOVERNANCE.md) — who decides, how changes get in, how a version is released
- [Code of conduct](CODE_OF_CONDUCT.md)
- [Security](SECURITY.md)

Licence: [GPL-3.0-or-later](LICENSE).
