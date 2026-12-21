# Asima OS

**Asima OS Linux** is an image-based operating system for **development, gaming and everyday use**,
built to be installed once and keep working: every update is a complete, verified system, and a
version that doesn't start goes back to the one before it by itself after five failed starts.

> **Asima OS 2026.12.20.1 is out**: Stable 1.12 (Main) and Stable 1.12.1 (Cosmic LTS) passed the
> full VM round of 20–21 December 2026. Read [what works today](docs/status.md) for the evidence and
> limits, and download from the [website](https://asimaos.pages.dev/download/) or Asima Hub.

| | |
| --- | --- |
| **Status** | 2026.12.20.1, Stable 1.12 (Main) and Stable 1.12.1 (Cosmic LTS), passed the full 20–21 December 2026 VM round ([what works today](docs/status.md), [changes](CHANGELOG.md)) |
| **Base** | Pinned Arch Linux snapshot 2026/11/14: systemd 262.2, Arch `linux` 7.3.4, KDE Plasma 6.8, KDE Gear 26.08 |
| **Hardware** | x86_64 PCs with UEFI; laptops, desktops and handhelds; AMD, Intel and NVIDIA graphics |
| **Desktop** | KDE Plasma 6.8 (Wayland) with KDE's standard look and a standard set of KDE apps |
| **System** | Read-only `/usr` (EROFS + dm-verity), two versions in the start menu, encrypted Btrfs pool |
| **Updates** | One signed file with the whole OS (`.aosupd`) |

## Highlights

- **Built to keep working.** The OS is one verified, read-only image. The start menu keeps the current
  version and the one before it, for example **"Asima OS 2026.12.20.1 (current)"**; a new version
  that fails to start five times goes back to the backup by itself.
- **Install once.** OS versions are files inside the disk's pool, not fixed partitions, so the
  system can grow without repartitioning. Your files, settings, apps, containers and virtual
  machines live apart from the OS; updates and going back never touch them.
- **Updates are a file.** One signed `.aosupd` file carries the whole OS. It is checked before
  anything is written, picks up where it stopped after an interruption (even a power cut), and
  any version can jump straight to the newest.
- **Secure Boot and TPM.** Microsoft's shim (signed with both the 2011 and the 2023 certificate)
  and the build's own key, approved once; from then on the kernel is locked down, with the NVIDIA
  drivers signed. The TPM unlocks the disk only for genuine Asima OS boot images.
- **Repair without reinstalling.** Asima Rescue starts from the start menu and runs in RAM;
  "Repair this computer" on the USB stick rebuilds the start menu and the boot images.
- **Your data is safe.** Snapshots of your files and settings (daily, weekly or monthly, and before
  every update), a recovery key made at install, and a disk guard: the running system never changes
  its own disk, its start-up or its sign-in (Asima Rescue and the USB stick do the repairs, and disk
  keys change at the next start), and Asima OS's own updates and apps are never in its way. Backups
  to another drive are Pika Backup's, one click away in Setup Asima.
- **Every kind of app.** Asima App Center has Flatpak, Snap and AppImage apps, Android apps
  (Waydroid), Windows programs (Proton, in Faugus Launcher), containers, and developer tools from
  Nix, Homebrew, PyPI, npm, crates.io, Go and Conda, in one search; Discover is there too. Setup
  Asima lists well-known apps by kind. Only what must run natively is in the system itself.
- **Ready for developers and gamers.** Podman, Distrobox and virtual machines with disk limits, Nix,
  NTSYNC, controllers of every kind, handhelds, and game mode in gamescope, switched on for
  everyone.
- **Asima OS apps, one for each area.** Asima OS Manager (the system and this computer), Setup
  Asima (everything that comes in from outside), Asima App Center, Asima Gaming and Asima Updater,
  plus the installer and Asima Rescue: Qt 6 apps, with Rust system services where they need root.
  The `asimaos` command does the same jobs in a terminal. Asima Hub, optional and the same on every
  computer, downloads Asima OS, writes the USB stick and fetches updates.
- **Two editions.** Asima OS (this one: KDE Plasma and the newest kernel) and Asima OS Cosmic LTS
  (COSMIC and Linux's long-term kernel, with a slower, tested update channel), built from the same
  sources by the same builder ([`../asimaos-lts`](../asimaos-lts)).
- **Plain KDE.** The desktop is KDE Plasma with its standard look, everything you can change in
  System Settings included. Asima OS's own design is only where nothing needs changing: the
  start-up screen, which asks for the disk passphrase in your keyboard layout, and the Asima apps.
- **Your finger or face, when you choose.** The lock screen shows a Face and a Fingerprint button
  for what you set up, and the Asima OS password dialog approves admin tasks with them; never right
  after a restart, when the password comes first. A normal webcam can be used once you switch it on,
  with a blink check.

## Why

- **The name.** *Asima* (असीम) is Sanskrit for limitless, without bounds: infinite.
- **Two desktops, KDE Plasma and COSMIC.** Each supported desktop is work for the project's whole
  life, so two are kept and done well: KDE Plasma for people who like to set everything up their
  own way, and COSMIC (Asima OS Cosmic LTS), independent and designed as one whole, configured
  from the start. GNOME and the other desktops are fine choices; their apps run here from Flathub.
- **No preinstalled Flatpak or Snap apps.** Flatpak, Snap and the rest work from the first start,
  but apps in the ISO would make every download and update bigger: people choose their own.
- **Updates work fully offline.** One signed file with the whole system: anyone can build and sign
  a flavour of their own, nothing depends on one server, and the same file repairs a computer from
  Asima Rescue or the USB stick.
- **The disk guard.** A read-only image protects the system's files; the guard makes the system
  properly immutable, so the running system never changes its own disk, start-up or sign-in.
- **Asima Rescue.** A repair system in the start menu, in memory, that also installs any signed
  build, yours included: the freedom of Android's custom recoveries and custom ROMs, on a PC.

More on the website: [What and why](https://asimaos.pages.dev/why/) and
[how Asima OS compares](https://asimaos.pages.dev/compare/).

## Screenshots

| | |
| --- | --- |
| ![The installer's welcome page](docs/screenshots/asimaos-installer-welcome-dark.png) | ![Asima Updater with an update file checked](docs/screenshots/asimaos-updater-updates-ready-light.png) |
| ![Asima OS Manager: the system at a glance](docs/screenshots/asimaos-manager-overview-dark.png) | ![Asima OS Manager on a handheld](docs/screenshots/asimaos-manager-home-light.png) |
| ![Setup Asima: every area](docs/screenshots/asimaos-setup-asima-start-light.png) | ![Asima Gaming: controllers](docs/screenshots/asimaos-gaming-controllers-dark.png) |
| ![Asima App Center: every kind of app](docs/screenshots/asimaos-appcenter-store-light.png) | ![Asima Rescue](docs/screenshots/asimaos-rescue-home-dark.png) |
| ![The Asima OS password dialog, with fingerprint and face](docs/screenshots/asimaos-polkit-agent-dialog-light.png) | ![Setup Asima: three looks for the desktop](docs/screenshots/asimaos-setup-asima-design-dark.png) |

Every screen, in light and dark: `../asimaos-shared/apps/build.sh screenshots`.

## Build and try it

Needs Linux with rootless Podman, QEMU with OVMF and KVM; no sudo. Details:
[docs/building.md](docs/building.md).

```bash
../asimaos-shared/apps/build.sh dist                # the Asima OS apps and system services
./build.sh                                          # the OS: image, disk image, live ISO, update file → build/out
python3 ../asimaos-testbed/main/boot-test.py --iso  # install from the ISO in QEMU and check the installed system
../asimaos-testbed/main/run-qemu.sh build/out/asimaos-*-x86_64.iso   # try it yourself
```

Each build makes its own signing keys in `build/keys` (updates and Secure Boot). A PC installed
from that build accepts updates only from it, so keep the folder safe, backed up and out of every
repository.

## Repository layout

```text
asimaos/
├── asimaos-main/        this folder: what is Asima OS's own (Arch, KDE Plasma)
│   ├── build.sh         builds the OS in a rootless Arch container (stages in builder/stages)
│   ├── builder/         asimaos.conf (version, snapshot pin, packages, TEST-ONLY passwords), the
│   │                    build container, stages 10–80, migrations/, rootfs/ (files only this
│   │                    edition adds: KDE's sign-in, the first start's set-up, game mode's session,
│   │                    mkinitcpio)
│   ├── docs/            the documentation (below), guides/ and screenshots/
│   └── build/           build output, caches and the build's keys (git-ignored)
├── asimaos-shared/      the code the editions of Asima OS share
│   ├── services/        Rust system services, one per app (updaterd, maintenanced, managerd,
│   │                    gamingd, faced), asimaos-svc (shared), asimaos-update (the .aosupd format
│   │                    and aosupd), asimaos-engine (installing, repairing and Rescue in one
│   │                    program), a PAM module, D-Bus / systemd / polkit / udev files
│   ├── apps/            the Asima OS apps (Qt 6 + QML), each in its folder; ui/ (Asima UI, the
│   │                    design system), i18n/, DESIGN.md; build.sh builds them and the services
│   ├── engines/         the starters asimaos-install (the installer), asimaos-repair (USB stick)
│   │                    and asimaos-rescue-engine (Rescue), which run asimaos-engine
│   ├── system/rootfs/   files added to the image: early mount, health checks, reset, the asimaos
│   │                    command, disk guard, units and device rules
│   └── builder/         repart.d/ (the disk layout), check-sbat
└── asimaos-testbed/     main/boot-test.py (QEMU: disk, Secure Boot, TPM, installs, updates, power
                         cuts, Rescue, repair, reset), main/run-qemu.sh, main/services/ (end to end)
```

## Documentation

| Document | Contents |
| --- | --- |
| [Goals and decisions](docs/decisions.md) | The project's goals and decisions. **Wins** wherever documents disagree |
| [Architecture](docs/architecture.md) | How it works: layers, disk and subvolumes, early boot, boot chain, keys, updates and going back, reset, Rescue, what goes into `/usr`, self-maintenance, hardware |
| [Asima OS apps](../asimaos-shared/apps/DESIGN.md) | Every app: its job, its screens, its service's contract, and the Asima UI design system |
| [What works today](docs/status.md) | Each capability and test with its result, and the limits by design |
| [Building and testing](docs/building.md) | Requirements, keys, stages, tests, trying it in a VM |
| [Roadmap](docs/roadmap.md) | What comes next, open questions and planned parts |
| [Guides](docs/guides/README.md) | For people who use it: installing, the key approval, the recovery key, updates, Rescue, testing updates |
| [Changelog](CHANGELOG.md) | What each version changed |
| [Contributing](../CONTRIBUTING.md) | How to build, test and send changes |
| [Credits](../CREDITS.md) | The projects Asima OS is built from, and the help it had |
| [How it is run](../GOVERNANCE.md) | Who decides, how changes get in, how a version is released |
| [Code of conduct](../CODE_OF_CONDUCT.md) | How we treat each other here |

## Out of scope

- PCs other than 64-bit x86 with UEFI: no ARM, no 32-bit, no old BIOS start-up.
- Sharing a disk with Windows or another system. Asima OS uses a whole disk; other systems stay on
  other disks.
- A Microsoft-signed shim of its own: Fedora's, which Microsoft signs, starts it with Secure Boot.
- Installing system packages one by one. The system is one image updated as a whole; apps come
  through Asima App Center.

## Related

- [Asima Hub](https://github.com/asimaos/asimaos-hub): news, downloads, the USB stick and the OS's
  updates; a Flatpak, never part of the system.
- [The website](https://asimaos.pages.dev/) ([source](https://github.com/asimaos/asimaos-website)): guides,
  downloads and news.

## The name

"Asima OS" and its mark stand for this project's own builds. You are welcome to fork it under the
GPL; please give a changed version a name of its own.

## License

[GPL-3.0-or-later](../LICENSE).
