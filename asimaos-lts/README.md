# Asima OS Cosmic LTS

An image-based Linux operating system for people who want it to work out of the box and keep working for years:
**COSMIC** on **Arch Linux** with Arch's long-term kernel (`linux-lts`), built like Asima OS by the same builder
(decision D71, 9 December 2026). "LTS" is Asima OS's own promise: the long-term kernel, a new base every six months
that has run on Asima OS first, urgent security fixes at once, and the image's automatic fallback and
rollback.

It is not released yet. See [docs/status.md](docs/status.md) for what is built and what is still to be checked.

## Build

Requirements: x86_64 Linux, rootless Podman, about 60 GB free space, and network access. Run one Asima build
container at a time.

```bash
ASIMAOS_EDITION=lts ../asimaos-shared/apps/build.sh dist   # the apps and services, with this edition's identity
./build.sh                                                  # every stage: signed UKI → disk image, ISO and .aosupd
./build.sh 40 50 60                                         # only some stages
../build.sh lts                                             # or the front door for both editions
```

Build output and private keys stay in `build/`, which is never committed. Cosmic LTS's release, Secure Boot and
TPM PCR keys are its own, separate from Asima OS's.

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
- `docs/`: architecture and status.

## Licence

GPL-3.0-or-later, like the other Asima OS components.
