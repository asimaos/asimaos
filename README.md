# Asima OS (KDE)

*Walk together to the Penguin Era..*

**Asima OS Linux** is an image-based operating system for **development, gaming and everyday use**.
Every update is a complete, verified system, and a version that doesn't start goes back to the one
before it by itself after five failed starts.

This repository is **Asima OS (KDE)**, the KDE Plasma product of Asima OS: a free, open-source,
immutable Linux distribution built from Arch Linux packages pinned to a tested snapshot. Asima OS
Cosmic (COSMIC desktop, the same kernel and base, built Rust-first) is a separate product with its
own repository, [`asimaos/asimaos-cosmic`](https://github.com/asimaos/asimaos-cosmic). Each has its
own apps, services, builder and test tree; they share the immutable system design, signed offline
updates, automatic fallback, encryption, Secure Boot, Rescue and the Secure Boot, TPM and feed keys,
while each signs its updates with its own release key.

> **Asima OS `2027.01.02` migration build is out**: the latest image uses the public three-part
> `YYYY.MM.N` version (boot/update identity `2027.01.02.1` only in the update file and boot
> entries). It built cleanly, passed the non-VM checks, and asimaos-official confirmed the
> real-hardware update. Read [what works today](docs/status.md) for the evidence and limits, and
> download from the [website](https://asimaos.pages.dev/download/) or Asima Hub.

| | |
| --- | --- |
| **Status** | `2027.01.02` migration build: non-VM suites passed, real-hardware update confirmed; earlier `2026.12.20.1` passed the full 20–21 December 2026 VM round ([status](docs/status.md), [changes](CHANGELOG.md)) |
| **Base** | Pinned Arch Linux snapshot 2026/11/14: systemd 262.2, Arch `linux` 7.3.4, KDE Plasma 6.8, KDE Gear 26.08 |
| **Hardware** | x86_64 PCs with UEFI; laptops, desktops and handhelds; AMD, Intel and NVIDIA graphics |
| **Desktop** | KDE Plasma 6.8 (Wayland) |
| **System** | Read-only `/usr` (EROFS + dm-verity), two versions in the start menu, encrypted Btrfs pool |
| **Updates** | One signed file with the whole OS (`.aosupd`) |

## Highlights

- **Built to keep working.** The OS is one verified, read-only image. The start menu keeps the current
  version and the one before it, for example **"Asima OS 2027.01.02 (current)"**; a new version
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
  to another drive are Pika Backup's, one click away in Asima Setup.
- **Every kind of app.** Asima App Center has Flatpak, Snap and AppImage apps, Android apps
  (Waydroid), Windows programs (Proton, in Faugus Launcher), containers, and developer tools from
  Nix, Homebrew, PyPI, npm, crates.io, Go and Conda, in one search; Discover is there too. Asima
  Setup lists well-known apps by kind. Only what must run natively is in the system itself.
- **Ready for developers and gamers.** Podman, Distrobox and virtual machines with disk limits, Nix,
  NTSYNC, controllers of every kind, handhelds, and game mode in gamescope, switched on for
  everyone.
- **Asima OS apps, one for each area.** Asima OS Manager (the system and this computer), Asima
  Setup (everything that comes in from outside), Asima App Center, Asima Gaming and Asima Updater,
  plus the installer and Asima Rescue: Qt 6 apps, with Rust system services where they need root.
  The `asimaos` command does the same jobs in a terminal. Asima Hub, optional and the same on every
  computer, downloads Asima OS, writes the USB stick and fetches updates.
- **Plain KDE.** The desktop keeps its standard KDE Plasma look, everything you can change in its
  own settings included. Asima OS's own design is only where nothing needs changing: the start-up
  screen, which asks for the disk passphrase in your keyboard layout, and the Asima apps.
- **Your finger or face, when you choose.** The lock screen shows a Face and a Fingerprint button
  for what you set up, and the Asima OS password dialog approves admin tasks with them; never right
  after a restart, when the password comes first. A normal webcam can be used once you switch it on,
  with a blink check.

## Why

- **The name.** *Asima* (असीम) is Sanskrit for limitless, without bounds: infinite.
- **A desktop you can shape.** KDE Plasma is the choice for people who like to set everything up
  their own way. COSMIC, for people who prefer a desktop designed as one whole, is its own product:
  [Asima OS Cosmic](https://github.com/asimaos/asimaos-cosmic).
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
| ![Asima Setup: every area](docs/screenshots/asimaos-setup-asima-start-light.png) | ![Asima Gaming: controllers](docs/screenshots/asimaos-gaming-controllers-dark.png) |
| ![Asima App Center: every kind of app](docs/screenshots/asimaos-appcenter-store-light.png) | ![Asima Rescue](docs/screenshots/asimaos-rescue-home-dark.png) |
| ![The Asima OS password dialog, with fingerprint and face](docs/screenshots/asimaos-polkit-agent-dialog-light.png) | ![Asima Setup: three looks for the desktop](docs/screenshots/asimaos-setup-asima-design-dark.png) |

Every screen, in light and dark: `./builder/apps-build.sh screenshots`.

## Download and releases

- **Website:** [asimaos.pages.dev/download](https://asimaos.pages.dev/download/)
- **Asima Hub:** [GitHub Releases](https://github.com/asimaos/asimaos-hub/releases/latest)
- **Release files:** [SourceForge](https://sourceforge.net/projects/asima-os/files/) under
  `os/latest/kde/`, `os/latest/cosmic/`, `os/testing/kde/`, `os/testing/cosmic/` and flat
  `os/outdated/`; mirrored in the Internet Archive item
  [`asimaos`](https://archive.org/details/asimaos). The `2027.01.02` migration files are under
  `os/outdated/`.
- **Documentation on the release hosts:** the project README at the root, this product README at
  `os/kde/README.md`, the Cosmic product README at `os/cosmic/README.md` and the Asima Hub product
  README at `applications/asimaoshub/README.md`.

## Build and try it

Needs Linux with rootless Podman, QEMU with OVMF and KVM; no sudo. Run from the repository root.
Details: [docs/building.md](docs/building.md), [builder/BUILDING.md](builder/BUILDING.md) and
[testbed/TESTING.md](testbed/TESTING.md).

```bash
./build.sh                            # image, disk image, live ISO, update file → build/out
./build.sh 50 55 60                   # or only some stages
./build.sh --list                     # the stages
./test.sh services                    # the services and the apps against them
./test.sh vm                          # the disk image in a virtual machine
python3 testbed/boot-test.py --iso    # install from the ISO in QEMU
```

This product's settings are in `builder/asimaos.conf` and `builder/desktop.sh`. Build output and
build-time key copies stay in `build/`, which is never committed.

Each build makes its own signing keys in `build/keys` (updates and Secure Boot). A PC installed
from that build accepts updates only from it, so keep the folder safe, backed up and out of every
repository. Projects using the maintained infrastructure use the shared vault keys through the
build environment; no key ever enters Git.

## Repository layout

```text
asimaos-kde/
├── README.md              this product README
├── build.sh, test.sh      the front doors: build the OS, run the test suites
├── builder/               the builder: asimaos.conf, desktop.sh, stages 10–80, Containerfiles,
│                          apps-build.sh, migrations/ (MIGRATIONS.md), rootfs/, repart.d/;
│                          see builder/BUILDING.md
├── services/              Rust system services, asimaos-svc, asimaos-update, asimaos-engine
├── apps/                  the Asima OS apps (Qt 6 + QML), ui/, i18n/, DESIGN.md
├── engines/               asimaos-install, asimaos-repair and asimaos-rescue-engine starters
├── system/rootfs/         files added to the image: early mount, health, reset, disk guard, units
├── docs/                  decisions, architecture, status, building, roadmap, guides, screenshots
├── testbed/               the test tree: boot-test.py, run-qemu.sh, services/; see its TESTING.md
└── build/                 build output, caches and keys (git-ignored)
```

Asima OS Cosmic lives in its own repository, `asimaos/asimaos-cosmic`: COSMIC desktop, the same
kernel (`linux`, `nvidia-open`) and base, and all its OS apps in Rust. See
[`asimaos/asimaos-cosmic`](https://github.com/asimaos/asimaos-cosmic).

## Documentation

| Document | Contents |
| --- | --- |
| [Goals and decisions](docs/decisions.md) | The project's goals and decisions. **Wins** wherever documents disagree |
| [Architecture](docs/architecture.md) | How it works: layers, disk and subvolumes, early boot, boot chain, keys, updates and going back, reset, Rescue, what goes into `/usr`, self-maintenance, hardware |
| [Asima OS apps](apps/DESIGN.md) | Every app: its job, its screens, its service's contract, and the Asima UI design system |
| [What works today](docs/status.md) | Each capability and test with its result, and the limits by design |
| [Building and testing](docs/building.md) | Requirements, keys, stages, tests, trying it in a VM |
| [Builder guide](builder/BUILDING.md) | The builder: stages, container and long runs |
| [Test guide](testbed/TESTING.md) | The tests: VM suites, services, keys and rules |
| [Roadmap](docs/roadmap.md) | What comes next, open questions and planned parts |
| [Guides](https://asimaos.pages.dev/guides/) | For people who use it: installing, the key approval, the recovery key, updates, Rescue, testing updates. Their source and order are in [docs/guides/guides.json](docs/guides/guides.json) |
| [Changelog](CHANGELOG.md) | What each version changed |
| [Contributing](CONTRIBUTING.md) | How to build, test and send changes |
| [Credits](CREDITS.md) | The projects Asima OS is built from, and the help it had |
| [How it is run](GOVERNANCE.md) | Who decides, how changes get in, how a version is released |
| [Code of conduct](CODE_OF_CONDUCT.md) | How we treat each other here |
| [Security](SECURITY.md) | How to report a security problem privately |

## Out of scope

- PCs other than 64-bit x86 with UEFI: no ARM, no 32-bit, no old BIOS start-up.
- Sharing a disk with Windows or another system. Asima OS uses a whole disk; other systems stay on
  other disks.
- A Microsoft-signed shim of its own: Fedora's, which Microsoft signs, starts it with Secure Boot.
- Installing system packages one by one. The system is one image updated as a whole; apps come
  through Asima App Center.

## Related

- [Asima OS Cosmic](https://github.com/asimaos/asimaos-cosmic): the COSMIC product, built Rust-first
  on the same base and kernel.
- [Asima Hub](https://github.com/asimaos/asimaos-hub): news, downloads, the USB stick and the OS's
  updates; a separate app for Linux and Windows, never part of the system.
- [The website](https://asimaos.pages.dev/) ([source](https://github.com/asimaos/asimaos-website)):
  guides, downloads and news.
- [Asima OS Discord community](https://discord.gg/CC78snXd7w): chat with other users and
  contributors.

## The name

"Asima OS" and its mark stand for this project's own builds. You are welcome to fork it under the
GPL; please give a changed version a name of its own.

## License

[GPL-3.0-or-later](LICENSE).
