# Asima OS status

Asima OS has two editions: **Asima OS (Main)** with KDE Plasma, and **Asima OS Cosmic LTS** with
COSMIC and a long-term kernel. They share the same apps, services, installer, Rescue system and
update format, but have separate product identities, signing keys and update channels.

**Updated 21 December 2026.**

## Releases

| Edition | Current release | Latest validated image | Current source state |
| --- | --- | --- | --- |
| Asima OS (Main) | **2026.12.20.1**, Stable 1.12 | `2026.12.20.1` | Built and tested in the 20–21 December 2026 VM round; post-release source fixes are in the repository for the next update |
| Asima OS Cosmic LTS | **2026.12.20.1**, Stable 1.12.1 | `2026.12.20.1` | Built and tested in the same 20–21 December 2026 VM round; post-release source fixes are shared in the repository |

The 20–21 December round passed for both editions: shared services and source checks, the OS
build, installed-disk checks, enforced Secure Boot, TPM unlock and PIN, settings and factory reset,
own Secure Boot keys, Asima Rescue, USB repair, encrypted and plain installation, Flathub and
Distrobox. Main passed `vm-disk` 61/61, `vm-secureboot` 18/18, `vm-trust` 20/20, `vm-reset` 8/8,
`vm-own-keys` 4/4, `vm-rescue` 23/23, `vm-repair` 4/4, `vm-iso` 75/75, `vm-iso-plain` 75/75 and
`vm-flathub` 4/4 checks; Cosmic LTS passed the same suites (59/59, 18/18, 20/20, 8/8, 4/4, 23/23,
4/4, 73/73, 73/73, 4/4). These are VM results, not real-hardware results. The earlier 11–13
December round on `2026.12.10.1` also passed; the 15 December `2026.12.15.1` files were removed on
16 December and are not reused. The release files are on the Internet Archive
(`asimaos-main-stable`, `asimaos-lts-stable`); the website carries both editions and the signed
Hub feed, Asima Hub 1.12.2 is on GitHub Releases, and a SourceForge mirror is pending.

After the release, source fixes are in the repository for the next update: bounded timeouts and
parallel probes for the manager's status call, a private runtime working folder for MOK exports,
the user libvirt session for Virtual Machine Manager, XInput interface protocol 03 in the
controller udev rule, and safer feed/uploader cleanup. They have not been built into a new image
or tested as one yet; the released `2026.12.20.1` image is unchanged.

## What works

| Area | Status | Evidence |
| --- | --- | --- |
| Whole-system signed updates, Current/Backup fallback and manual rollback | Partly verified in VM | Signed installation and fallback are covered; the current release's V2/V3 update chain and forced-fault replay remain open |
| Read-only system image and verified system files | Verified in VM | Passed on both editions |
| Encrypted installation, TPM unlock and optional PIN | Verified in VM; partly verified on hardware | QEMU passed for both; asimaos-official's AMD laptop has opened the disk on an earlier build |
| Secure Boot through shim, and own Secure Boot keys | Verified in VM; shim path also verified on asimaos-official's laptop | Both editions passed the VM suites; own-key firmware enrolment still needs real AMD and Intel checks |
| Settings reset, factory reset and Asima Rescue | Verified in VM | Both editions passed; real firmware and physical rescue-media checks remain |
| Repair from a USB stick | Verified in VM | Both editions passed; a physical-stick run remains |
| Setup Asima, App Center, Gaming, Updater, OS Manager and Rescue | Verified in VM | The services and app checks passed for both editions in the 20–21 December round |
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
- **Setup Asima** — optional software and outside set-ups, including developer tools, containers,
  virtual machines, Windows programs, Android apps and maintenance suggestions.
- **Asima App Center** — installing and removing software from its supported catalogues.
- **Asima Gaming** — game settings, controllers and handheld controls.
- **Asima Updater** — choosing and installing an update file.
- **Asima Rescue** — recovery from the boot partition or a USB stick.
- **Asima Hub** — the separate optional online app for downloads, USB media, updates and news.

Release builds, the release VM round, real-hardware sign-off, publication and any public repository
push are separate steps. The 20–21 December round is VM evidence; real-hardware validation of
2026.12.20.1 remains open and is never implied by the VM pass.
