# Asima OS (KDE) status

Asima OS (KDE) is the KDE Plasma product of Asima OS, built on Arch Linux from a pinned snapshot
with its own builder and test tree (`asimaos/asimaos-kde`). Asima OS Cosmic is its own product with
its own repository (`asimaos/asimaos-cosmic`); both use the same kernel and base and share the
Secure Boot, TPM and feed keys, while each signs its updates with its own release key.

**Updated 31 December 2026.**

## Releases

| Product | Latest built image | Latest validated image | Current source state |
| --- | --- | --- | --- |
| Asima OS (KDE) | **`2027.01.02`** migration build (public three-part version; boot/update `2027.01.02.1`) | Non-VM suites passed; real-hardware update confirmed; VM suites skipped for this build | Source prepared for **`2027.01.03`** (not built yet): three-part versions everywhere, `MIN_FROM=2027.01.02`, kernel user-session disk guard; migration files in `os/outdated/` on SourceForge and Internet Archive item `asimaos` |

The `2027.01.02` migration build carried the separate product trees, the new Updater and Rescue,
native-only base tools and device drivers, and the version, naming and setup changes. Apps and
release labels use `YYYY.MM.N`; only the update file and boot entries carry `2027.01.02.1` so the
installed 2026.12.20.1 updater installs it in place. Asima OS (KDE) built cleanly and passed
services, lint, qmllint, screenshots and e2e checks on 27 December 2026; VM suites were skipped for
this build at the maintainer's instruction, and the real-hardware update was confirmed on the
maintainer's laptop.

The next source version is **`2027.01.03`** (not built yet): versions three-part everywhere,
`MIN_FROM` `2027.01.02`, and the kernel user-session disk guard. The KDE apps stay Qt 6 + QML;
Cosmic's OS apps are all Rust in its own repository (D87). `2027.01.03` is asimaos-official's
testing update; bug fixes go to `2027.01.04`, the public release is `2027.01.05`.

The historical `2026.12.20.1` release passed the full 20–21 December 2026 VM round: services and
source checks, the OS build, installed-disk checks, enforced Secure Boot, TPM unlock and PIN,
settings and factory reset, own Secure Boot keys, Asima Rescue, USB repair, encrypted and plain
installation, Flathub and Distrobox. Asima OS (KDE) passed `vm-disk` 61/61, `vm-secureboot`
18/18, `vm-trust` 20/20, `vm-reset` 8/8, `vm-own-keys` 4/4, `vm-rescue` 23/23, `vm-repair` 4/4,
`vm-iso` 75/75, `vm-iso-plain` 75/75 and `vm-flathub` 4/4 checks. That VM round is historical
evidence, not real-hardware evidence. The earlier 11–13 December round on `2026.12.10.1` also
passed; the 15 December `2026.12.15.1` files were removed on 16 December and are not reused. The
old Internet Archive items are now empty and dark; release files live under the flat layout
(`os/latest/{kde,cosmic}/`, `os/testing/{kde,cosmic}/`, flat `os/outdated/` with versioned names
for older releases, `applications/asimaoshub/`). The website feed still carries the old
`2026.12.20.1` data and will be updated with the next regular release.

## What works

| Area | Status | Evidence |
| --- | --- | --- |
| Whole-system signed updates, Current/Backup fallback and manual rollback | Partly verified in VM | Signed installation and fallback are covered; the current release's V2/V3 update chain and forced-fault replay remain open |
| Read-only system image and verified system files | Verified in VM | Passed |
| Encrypted installation, TPM unlock and optional PIN | Verified in VM; partly verified on hardware | QEMU passed; asimaos-official's AMD laptop has opened the disk on an earlier build |
| Secure Boot through shim, and own Secure Boot keys | Verified in VM; shim path also verified on asimaos-official's laptop | Passed the VM suites; own-key firmware enrolment still needs real AMD and Intel checks |
| Settings reset, factory reset and Asima Rescue | Verified in VM | Passed; real firmware and physical rescue-media checks remain |
| Repair from a USB stick | Verified in VM | Passed; a physical-stick run remains |
| Asima Setup, App Center, Gaming, Updater, OS Manager and Rescue | Verified in VM | The services and app checks passed in the 20–21 December round |
| Flathub and Distrobox | Verified in VM | Passed |

## Hardware evidence

| Area | Current result |
| --- | --- |
| QEMU/KVM | Verified in the December round; `/dev/kvm` present on the installed `2027.01.02` laptop |
| VirtualBox, VMware and Hyper-V | Open |
| AMD + NVIDIA laptop | Partly verified (project-wide evidence from the installed Cosmic `2027.01.02` laptop: Secure Boot on, TPM present, LUKS, dm-verity, `/dev/kvm`, Wi-Fi); hybrid graphics/VFIO and the full matrix open |
| Hybrid graphics and VFIO with a second GPU | Open |
| Face and fingerprint sign-in | Partly verified; asimaos-official's webcam passed the live-camera set-up, but physical fingerprint and threshold checks remain |
| Internal and external displays, HDR and VRR | Partly verified; external-monitor DDC/CI and multi-monitor checks remain open |
| Controllers | Partly verified; the wired EvoFox Elite X2 is detected but still needs a working-driver check |
| Secure Boot, TPM/PCR tiers, rotation and tamper refusal | Partly verified in VM; current real-hardware checks remain open |
| Updates, forced faults and rollback on the current release images | Open |
| Asima Rescue and USB repair on physical firmware | Open |

A VM pass is never reported as a hardware pass. The detailed matrix and evidence boundaries are in
the project's private test ledger.

## Deliberate limits

- The installer takes the whole disk; there is no dual boot on that disk.
- Updates replace the complete system and never expire. A person may skip many versions.
- Automatic fallback covers failures up to the sign-in screen. After sign-in, Asima OS offers the
  previous version rather than changing it silently.
- The system's settings are read-only; people and approved services change only their own data
  areas. Asima OS's updater and Rescue are the deliberate exceptions for system changes.
- A factory reset keeps no personal data. Back up first.
- The base image contains only what needs to be there. Optional software comes from Flatpak, Snap,
  AppImage, Nix, containers or another supported source.
- The system does not install unsigned drivers or packages directly into `/usr`.
- Automatic TPM unlock is not the only key: the passphrase and recovery key remain available.
- x86_64 is the supported architecture. Some games with Linux-blocking anti-cheat do not run.

## Current applications

- **Asima OS Manager** — this computer and its system: status, health, versions, security, sign-in,
  snapshots, power, display, hardware, disk use, protection, ports and reset.
- **Asima Setup** — optional software and outside set-ups, including developer tools, containers,
  virtual machines, Windows programs, Android apps and maintenance suggestions.
- **Asima App Center** — installing and removing software from its supported catalogues.
- **Asima Gaming** — game settings, controllers and handheld controls.
- **Asima Updater** — choosing and installing an update file.
- **Asima Rescue** — recovery from the boot partition or a USB stick.
- **Asima Hub** — the separate optional online app for downloads, USB media, updates and news.

Release builds, the release VM round, real-hardware sign-off, publication and any public repository
push are separate steps. The 20–21 December round is historical VM evidence; the `2027.01.02`
migration build's VM suites were skipped and its real-hardware use on the maintainer's laptop is
separate from the full hardware matrix, which remains open.
