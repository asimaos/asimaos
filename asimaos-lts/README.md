# Asima OS Cosmic LTS

Asima OS Cosmic LTS is the long-term edition of Asima OS: an image-based Linux system built on
Arch Linux with **COSMIC** and Arch's long-term kernel `linux-lts`. It is built by the same shared
builder, apps and services as Asima OS (Main), with its own release, Secure Boot and TPM signing
identities and its own slower update channel (decision D71, 9 December 2026).

“LTS” is Asima OS's support promise: the long-term kernel, a new base snapshot every six months
that has already run on Asima OS, urgent security fixes as soon as they are needed, and the image's
automatic fallback and rollback.

**Current release:** `2026.12.20.1`, Stable 1.12.1. It passed the full virtual-machine round of
20–21 December 2026, including installation (encrypted and plain), Secure Boot, TPM unlock with PIN,
reset, Rescue, USB repair and Flathub/Distrobox. Real-hardware validation remains open — see
[docs/status.md](docs/status.md) for the evidence and limits.

Download from the [website](https://asimaos.pages.dev/download/) or
[Asima Hub](https://github.com/asimaos/asimaos-hub/releases/latest). Release files are on the
[Internet Archive](https://archive.org/details/asimaos-lts-stable); a SourceForge mirror is pending.

## Build

Requirements: x86_64 Linux, rootless Podman, about 60 GB free space, and network access. Run one
Asima build container at a time.

```bash
ASIMAOS_EDITION=lts ../asimaos-shared/apps/build.sh dist   # the apps and services, with this edition's identity
./build.sh                                                  # every stage: signed UKI → disk image, ISO and .aosupd
./build.sh 40 50 60                                         # only some stages
../build.sh lts                                             # or the front door for both editions
```

Build output and private keys stay in `build/`, which is never committed. Cosmic LTS's release,
Secure Boot and TPM PCR keys are its own, separate from Asima OS's.

## Layout

- `build.sh`: starts the shared builder (`../asimaos-shared/builder/build-edition.sh`) for this edition.
- `builder/asimaos.conf`: this edition's settings: its name and ID, version and release, Arch snapshot, kernel
  (`linux-lts`, `nvidia-open-lts`) and desktop packages (COSMIC). What both editions install is in
  `../asimaos-shared/builder/shared.conf`.
- `builder/desktop.sh`: this edition's part of the build: COSMIC's login screen and its defaults.
- `builder/rootfs/`: this edition's own system files: COSMIC's login screen through `asimaos-greetd` (the
  first start's set-up and game mode sign in by themselves), its PAM service with face sign-in, the set-up's
  session, the settings reset and the live session.
- `../asimaos-shared/`: everything else, shared with Asima OS: the builder and its stages, the system files,
  the Rust services (built with `ASIMAOS_PRODUCT=lts`), the Qt/QML apps and the engines.
- `docs/`: [architecture](docs/architecture.md) and [status](docs/status.md).

## Licence

GPL-3.0-or-later, like the other Asima OS components.
