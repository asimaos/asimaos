# Asima OS status

Asima OS has two editions: **Asima OS (Main)** with KDE Plasma, and **Asima OS Cosmic LTS** with
COSMIC and a long-term kernel. They share the same apps, services, installer, Rescue system and
update format, but have separate product identities, signing keys and update channels.

**Updated 16 December 2026.**

## Releases

| Edition | Published release | Latest validated image | Current source state |
| --- | --- | --- | --- |
| Asima OS (Main) | **None complete** | `2026.12.10.1` | The `2026.12.15.1` files were built, tested in a VM locally, then removed locally and from the Internet Archive on 16 December at asimaos-official's request; the feed is empty and SourceForge lacks the large files |
| Asima OS Cosmic LTS | **None** | `2026.12.10.1`, validated as Beta 1.12 | The `2026.12.15.1` files were built, partly exercised in a VM locally, then removed locally and from the Internet Archive on 16 December at asimaos-official's request; the feed is empty |

The 11–13 December round passed for both editions: shared services and source checks, the OS
build, installed-disk checks, enforced Secure Boot, TPM unlock and PIN, settings and factory reset,
own Secure Boot keys, Asima Rescue, USB repair, encrypted and plain installation, Flathub and
Distrobox. These were VM results, not real-hardware results. Local rebuilds on 16 December were
used for checks, but their artifacts were removed and are not release candidates.

## What works

| Area | Status | Evidence |
| --- | --- | --- |
| Whole-system signed updates, Current/Backup fallback and manual rollback | Partly verified in VM | Signed installation and fallback are covered; the current release's V2/V3 update chain and forced-fault replay remain open |
| Read-only system image and verified system files | Verified in VM | Passed on both editions |
| Encrypted installation, TPM unlock and optional PIN | Verified in VM; partly verified on hardware | QEMU passed for both; asimaos-official's AMD laptop has opened the disk on an earlier build |
| Secure Boot through shim, and own Secure Boot keys | Verified in VM; shim path also verified on asimaos-official's laptop | Both editions passed the VM suites; own-key firmware enrolment still needs real AMD and Intel checks |
| Settings reset, factory reset and Asima Rescue | Verified in VM | Both editions passed; real firmware and physical rescue-media checks remain |
| Repair from a USB stick | Verified in VM | Both editions passed; a physical-stick run remains |
| Setup Asima, App Center, Gaming, Updater, OS Manager and Rescue | Implemented and checked in the shared source round | The apps and services passed the December source checks |
| Flathub and Distrobox | Verified in VM | Both editions passed |
| Cosmic LTS on real hardware | Open | The VM round is not hardware evidence |

## Hardware evidence

| Area | Current result |
| --- | --- |
| QEMU/KVM | Verified for both editions in the December round |
| VirtualBox, VMware and Hyper-V | Open |
| AMD + NVIDIA laptop | Partly verified on earlier Main builds; the current release and Cosmic LTS are open |
| Hybrid graphics and VFIO with a second GPU | Open |
| Face and fingerprint sign-in | Partly verified; asimaos-official's webcam passed the live-camera set-up, but physical fingerprint and threshold checks remain |
| Internal and external displays, HDR and VRR | Partly verified; external-monitor DDC/CI and multi-monitor checks remain open |
| Controllers | Partly verified; the wired EvoFox Elite X2 is detected but still needs a working-driver check |
| Secure Boot, TPM/PCR tiers, rotation and tamper refusal | Partly verified in VM; current real-hardware checks remain open |
| Updates, forced faults and rollback on the next release images | Open |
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
- **Setup Asima** — optional software and outside set-ups, including developer tools, containers,
  virtual machines, Windows programs, Android apps and maintenance suggestions.
- **Asima App Center** — installing and removing software from its supported catalogues.
- **Asima Gaming** — game settings, controllers and handheld controls.
- **Asima Updater** — choosing and installing an update file.
- **Asima Rescue** — recovery from the boot partition or a USB stick.
- **Asima Hub** — the separate optional online app for downloads, USB media, updates and news.

Release builds, the release VM round, real-hardware sign-off, publication and any public repository
push are separate steps. A configured release name is not evidence that a release was built or
published.
