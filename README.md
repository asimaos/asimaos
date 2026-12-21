# Asima OS

**Asima OS Linux** is an image-based operating system for **development, gaming and everyday use**,
built to be installed once and keep working: every update is a complete, verified system, and a
version that doesn't start goes back to the one before it by itself after five failed starts.

Two editions share one codebase, one builder and one tester:

- **Asima OS (Main)** — Arch Linux with KDE Plasma and the newest kernel, for advanced users:
  [`asimaos-main/`](asimaos-main/README.md)
  ([what works today](asimaos-main/docs/status.md), [changes](asimaos-main/CHANGELOG.md)).
- **Asima OS Cosmic LTS** — Arch Linux with COSMIC and the long-term kernel `linux-lts`, for
  people who want it to work out of the box and keep working for years:
  [`asimaos-lts/`](asimaos-lts/README.md) ([status](asimaos-lts/docs/status.md)).

**Current release:** `2026.12.20.1` — Stable 1.12 (Main) and Stable 1.12.1 (Cosmic LTS). Both
passed the full virtual-machine test round of 20–21 December 2026; real-hardware validation is
still under way.

**Download:** [asimaos.pages.dev/download](https://asimaos.pages.dev/download/) or
[Asima Hub](https://github.com/asimaos/asimaos-hub/releases/latest). Release files are on the
[Internet Archive](https://archive.org/details/@asima_os_official); a SourceForge mirror is
pending.

## Layout

| Path | What it is |
| --- | --- |
| `asimaos-main/` | Main's edition-specific builder settings, desktop and system files, docs and tests |
| `asimaos-lts/` | Cosmic LTS's edition-specific files, docs and tests |
| `asimaos-shared/` | Everything both editions share: the apps, services, engines, system files, builder stages and container files |
| `asimaos-builder/` | The unified builder profiles; the entry points are `asimaos-main/build.sh` and `asimaos-lts/build.sh` |
| `asimaos-testbed/` | The shared VM and service test tree |
| `build.sh`, `test.sh` | The front doors: pick an edition (1. Cosmic LTS, 2. Main) and run the build or the tests |

## Build and test

Requirements: x86_64 Linux, rootless Podman, KVM/QEMU with OVMF for the VM tests, and network
access. From the repository root:

```bash
./build.sh                 # ask which edition, then build it (about an hour)
./test.sh main services    # services and apps against their services
./test.sh main lint        # formatting and Clippy, both edition identities
python3 asimaos-testbed/main/boot-test.py --iso   # install from the ISO in QEMU
```

See [`asimaos-main/docs/building.md`](asimaos-main/docs/building.md) for the full details, keys and
test modes. One build container or VM at a time.

## Taking part

- [Contributing](CONTRIBUTING.md) — how to build, test and send changes
- [Credits](CREDITS.md) — the projects Asima OS is built from, and the help it had
- [How it is run](GOVERNANCE.md) — who decides, how changes get in, how a version is released
- [Code of conduct](CODE_OF_CONDUCT.md)
- [Security](SECURITY.md)
- [Roadmap and status](asimaos-main/docs/roadmap.md)
- [Decisions](asimaos-main/docs/decisions.md)

Website: [asimaos.pages.dev](https://asimaos.pages.dev/) · Website source:
[asimaos/asimaos-website](https://github.com/asimaos/asimaos-website) · Asima Hub:
[asimaos/asimaos-hub](https://github.com/asimaos/asimaos-hub)

Licence: [GPL-3.0-or-later](LICENSE).
