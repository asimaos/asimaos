# Asima OS: the code both editions share

Asima OS comes as two editions with one vision: **Asima OS** (`../asimaos-main`, Arch and KDE
Plasma, for advanced users) and **Asima OS Cosmic LTS** (`../asimaos-lts`, Arch with COSMIC and the
long-term kernel, for people who want it to work out of the box for many years). Since D71 both are
built on Arch by one builder. Everything they have in common lives here, once; each edition's folder
keeps only its settings, its desktop and its own few files.

| Folder | What it is | How each edition uses it |
| --- | --- | --- |
| `services/` | The Rust system services, the update format (`aosupd`), the installer engine, the PAM module, and their D-Bus, polkit, systemd, udev and MIME files | Both build the same sources; the edition is chosen at build time (`ASIMAOS_PRODUCT=lts`, otherwise Asima OS) |
| `apps/` | The Qt 6 / QML apps and Asima UI, their design and contracts (`DESIGN.md`), translations | Both build the same sources: `apps/build.sh` builds them and the services for the edition `ASIMAOS_EDITION` names (main or lts), in its Arch container |
| `engines/` | The starters of the installer, "Repair this computer" and Rescue's engine | Both copy them onto the ISO |
| `system/rootfs/` | System files added to the image: early boot and its mkinitcpio hook, health checks, factory reset, the disk guard, the `asimaos` command, game mode, units, device rules, settings | Both install all of them, then their own files on top |
| `builder/` | The builder: its Arch image (`Containerfile`, `pacman.conf.in`), `build-edition.sh`, the stages (`stages/`), what both install (`shared.conf`), the helpers (`common.sh`, `lib.sh`), the disk layout (`repart.d/`), the shim, kernel and SBAT checks, `make-sysext` | Each edition's `build.sh` starts `build-edition.sh` with the edition's settings |

**Each edition's own part** stays in its folder: its settings (`builder/asimaos.conf`: its name, its
Arch snapshot, its kernel and its desktop's packages), its desktop's part of the build
(`builder/desktop.sh`), the desktop's sign-in and session files and its own settings reset
(`builder/rootfs`), its keys and its update channel. A shared script that needs one detail of an edition reads it from
a small file of that edition (for example `asimaos-early-mount-product`: its Secure Boot
certificate's name and how its live session signs in), so the script itself stays one copy.

Nothing is built here: everything made from this folder goes into the edition's own `build/`.
