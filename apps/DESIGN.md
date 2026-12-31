# Asima OS apps

What each Asima OS app does, how the apps are built, how they look and behave, and the contracts
with their services. All code here is original Asima OS code. Other image-based distributions were
studied for lessons only (see [Lessons](#lessons-from-the-reference-distributions)); nothing is
copied or forked.

## The apps

**Similar jobs together in one app (D57, D69).** Each app looks after one area, and a new feature
goes into the app that already does similar work. Asima OS Manager combines this computer and its
installed system; Asima Setup owns every outside set-up. The privileged system services remain
separate behind the app, so a change to one service never touches another.

| App | Where | Job |
| --- | --- | --- |
| [Asima Updater](#asima-updater) (`asimaos-updater`, `asimaos-updaterd`) | `/usr` | Update files: install and reinstall. It never looks for updates online (D2) |
| [Asima OS Manager](#asima-os-manager) (`asimaos-manager`; services `asimaos-maintenanced`, `asimaos-managerd`, `asimaos-faced`) | `/usr` | This computer and its installed system: status, health, versions, security, sign-in, snapshots, power, display, hardware, disk use, protection, ports and reset (D69) |
| [Asima Setup](#asima-setup) (`asimaos-setup-asima`) | `/usr` | Every set-up that brings something in from outside: apps, developer tools, containers, virtual machines, Windows and Android programs, the desktop look and maintenance suggestions (D69, D74) |
| [Asima App Center](#asima-app-center) (`asimaos-appcenter`) | `/usr` | Installing and removing software from its supported catalogues; set-ups belong to Asima Setup (D69) |
| [Asima Gaming](#asima-gaming) (`asimaos-gaming`, `asimaos-gamingd`) | `/usr` | Game settings and profiles, controllers and a handheld's own controls (D69) |
| [Asima Rescue](#asima-rescue) (`EFI/Asima/asimaos-rescue.efi`) | The ESP | The repair system, entirely in RAM; a reset or erase asks for proof of ownership (D70) |
| [Asima Hub](#asima-hub) (`io.github.asimaos.Hub`) | Its own repository; Windows and Linux; **never preinstalled** (D3) | The same on every PC (D75): either edition's ISO with a PC check, the USB stick, update files and the news |
| [Asima OS Installer](#asima-os-installer) (`asimaos-installer`) | The ISO only | Whole-disk installation: only what can't change later (D59) |
| [Initial Setup](#initial-setup-asimaos-setup-d59) (`asimaos-setup`) | `/usr` | The first start after an installation or factory reset: language, keyboard, time zone, computer name, account (D59) |
| [The password dialog](#the-asima-os-password-dialog-asimaos-polkit-agent-d37) (`asimaos-polkit-agent`) | `/usr` | Approving admin tasks, with fingerprint and face buttons (D37) |

## Stack

| Layer | Choice | Why |
| --- | --- | --- |
| UI | **Qt 6 + QML** (Qt Quick, Controls "Basic" as the neutral base) | Plasma is built on Qt 6, so the apps add almost nothing to the image and integrate with the desktop (file dialogs, icons, colour scheme). |
| Design system | **Asima UI** (`ui/`, QML module `Asima.Ui`) | One look for every Asima OS app: modern, calm, readable; independent of the Plasma theme, but follows its light/dark setting. |
| App logic | C++ (`<app>/src/`), shared plumbing in `common/` (service client, power modes, device readings and the sample devices) and `sysinfo/` (hardware facts) | Small glue: exposes data and actions to QML. |
| Privileged work | **Separate services behind the current apps** (Rust, zbus, polkit; `services/`): `asimaos-updaterd`, `asimaos-maintenanced`, `asimaos-managerd`, `asimaos-gamingd`, plus `asimaos-faced` for face sign-in. They share `asimaos-svc` (polkit checks, system paths, snapshots, ending after five quiet minutes) and `asimaos-update` (the update format and the start menu) | Built and tested on a private D-Bus bus. GUIs never run as root; every privileged action is a D-Bus call authorised by polkit for the caller. Status comes back as one JSON string, so the GUIs read it straight into QML. The D69 app re-cut kept the system services split, so a change to one service never touches another. |
| Build | `builder/apps-build.sh` (rootless container, pinned snapshot) | Same toolchain as the OS image; no sudo. |

The desktop keeps KDE's standard look (D48). Asima UI is the apps' own design system: Asima blue
(D17), following Plasma's light/dark setting.

## Design principles

1. **Plain words first.** "Go back to this version", not "Set default boot entry". Technical detail goes in subtitles and tooltips.
2. **One owner per setting.** Every setting has exactly one owner: a daemon or Plasma. An Asima OS app changes it only through that owner's own interface (the power mode through power-profiles-daemon, just like Plasma's battery applet; the keyboard light through UPower), never by keeping a copy. Where Plasma has the full settings page (display layout, network, sleep timers), the app links there.
3. **Similar jobs together in one app (D57, D69).** Each app looks after one area (updates, this computer and its system, set-ups, gaming or software); a new feature goes into the app that already does similar work, and a new app comes only for a new kind of job.
4. **Calm by default.** A healthy system looks healthy: green status, little text. Colour is reserved for state (ok, warning, error) and for the one primary action on a screen.
5. **Every action gives feedback.** Progress for anything slower than ~100 ms, a toast when done, a clear error with a next step when not.
6. **Destructive means deliberate.** Destructive actions use the danger colour, explain exactly what is lost, and need a typed confirmation (factory reset: type `RESET`).
7. **No password just to look.** Reading status never asks for a password. Authorisation is requested only when the user starts a privileged action.
8. **Honest about limits.** If something can't be known or done (e.g. the service isn't installed), say so instead of showing fake data. Demo data is labelled "Demo data".
9. **Keyboard and screen readers.** Visible focus ring on every control, `Accessible` names, contrast ≥ 4.5:1 for text (the Asima Blue accent `#0A6CD6` is 5.1:1 with white).

## Asima UI

### Tokens (`ui/Theme.qml`)

| Group | Values |
| --- | --- |
| Brand "Asima Blue" (D17) | accent `#0A6CD6` (hover `#085DBA`, pressed `#064E9C`); fill gradient sky `#38BDF8` → `#2F80ED` → `#1E3FAE`; hero gradient `#0A8FD9 → #2563EB → #1E3A8A` (deeper in dark mode) |
| Surfaces (light / dark) | window `#F3F4F7` / `#0E1015` · surface `#FFFFFF` / `#171B22` · border `#E4E7EC` / `#262C37` |
| Text (light / dark) | `#12151B` / `#EDF0F5` · muted `#5B6371` / `#A5ADBB` |
| Status | ok (green) · warn (yellow) · error (red) · info (indigo, so it never looks like the blue accent), each with a soft background tint; separate palettes for light and dark. Nothing orange. |
| Type | Noto Sans (Asima OS system font): 32 display · 26 title · 20 subtitle · 16 heading · 14 body · 13 small · 12 caption/overline |
| Spacing | 4 px grid (4, 8, 12, 16, 20, 24, 32) |
| Shape | radius 8 / 10 (controls) / 16 (cards) / 22 (heroes, dialogs) |
| Motion | 120 ms (hover), 200 ms (state), 360 ms (enter); ease-out cubic |

Light/dark follows Plasma's colour scheme automatically (`Theme.mode = "system"`).

**App icons** (`ui/assets/make-app-icons.py`): every Asima OS app has a white symbol on the Asima Blue tile of the Asima OS mark: Updater (an update arriving), Asima OS Manager (settings sliders), Asima Setup (a wrench and setup symbol), App Center (software shelves), Gaming (a game controller) and Rescue (a recovery shield). The installer and update files keep the mark itself, which is also the OS logo (`LOGO=asimaos`).

### Components

| Component | Use |
| --- | --- |
| `Sidebar`, `NavItem` | App navigation with the app's icon and name, optional sections ("Danger zone") and a footer slot |
| `DPage` | Scrollable page: title, subtitle, header actions, centred content (max 1140 px) |
| `Card`, `StatTile` | Grouped content; metric tiles. Cards can be clickable |
| `ListRow` | Row with icon, title, subtitle, value or status pill, trailing actions |
| `StatusPill`, `StatusGlyph`, `StatusRing` | State at a glance: pill, vector ✓ ! ✕ i glyphs, circular progress |
| `DButton` | primary · secondary · soft · ghost · danger · onAccent; optional icon and busy spinner |
| `InfoBanner` | Inline info / warning / error / success message with optional action |
| `StepList`, `DProgressBar`, `Spinner` | Multi-step progress (updates, installs) |
| `DropZone` | Dashed drop target for files (update files) |
| `WizardRail`, `WizardPage` | Guided full-window flows (installer, Rescue) |
| `SelectCard`, `OptionList`, `ChoiceChips`, `DComboBox` | Choices: large cards, searchable lists, compact chips, drop-downs |
| `SegmentedTabs`, `DSwitch`, `DSlider`, `DCheckBox`, `DTextField`, `PasswordField` | Inputs |
| `QuickToggle` | Quick-settings tile: icon, title, current value; filled in the accent colour when on |
| `DiffView` | Unified diff with added/removed/hunk lines coloured |
| `LineChart` | A small line over time with its value axis and first and last time (the battery's charge and health, a disk's wear) |
| `ConfirmDialog`, `Toast` | Modal confirmation (optional typed word) and short feedback |
| `Icon`, `IconTile`, `AsimaMark` | Breeze icons tinted to the palette (`image://dicon/<name>/<rrggbb>`); the Asima OS mark, or an app's icon (`icon: "updater"`) |

Icons: only monochrome Breeze icons (actions/places/devices) are used, so tinting never loses detail. Status symbols are drawn as vectors (`StatusGlyph`).

Plurals: source strings mark regular English plurals as `%n file(s)`. Asima UI installs a fallback translator that renders them as "1 file" / "2 files"; real translations loaded later take precedence.

## Asima Updater

Choosing an update file and installing it, nothing else, so it can stay unchanged while the other apps grow (Stable 1.12: release notes and what changed are Asima Hub's). The versions in the
start menu moved to [Asima OS Manager](#asima-os-manager) in Stable 1.12 (D58).

| Page | Shows | Actions (all through `asimaos-updaterd`) |
| --- | --- | --- |
| Updates | Installed version; drop zone; a chosen file's checks, shown only when one needs attention (signature or none, another builder's key, newer/older/another flavour, free space, power, a game or VM running); step-by-step progress; restart. The Updater only installs; what's new is in Asima Hub | Verify file, confirm, install (upgrade, downgrade or flavour switch), reinstall this version, restart; "Versions" opens Asima OS Manager's Versions page |

No page checks for updates online (decision D2): updates come from files (from Asima Hub, the separate online app, a USB stick, or another Asima OS PC on the local network through Asima OS Manager). The sidebar footer names the version that starts next, or the backup.

### Service contract: `io.github.asimaos.Updater1` (system bus, `asimaos-updaterd`)

| Member | Kind | Polkit action |
| --- | --- | --- |
| `Status() → s` (JSON: version, versions with boot counters and the one that didn't finish starting (`unfinished`, D58), read-only, free space, Rescue, and the newest job: id, progress, detail, done, ok, message, which the `asimaos` command follows) | method | none (read-only) |
| `VerifyUpdate(h fd) → s` (JSON report, see below) | method | none (verification only, file passed as fd: the service never opens files in your home) |
| `ApplyUpdate(h fd) → s job` (a snapshot first; the new version becomes "current" in the start menu, the running one its backup) | method | `io.github.asimaos.updater.update` |
| `ReinstallVersion(h fd) → s job` (a fresh copy of the running version from its own file, D21) | method | `io.github.asimaos.updater.update` |
| `JobProgress(s job, d progress, s step, s detail)` / `JobFinished(s job, b ok, s message)` | signals | — |

`asimaos-updaterd --finish-update` (after a start marked good, `asimaos-finish-update.service`) and `--run-migrations` (`asimaos-migrate.service`, at every start: the steps newer than the settings' version, D52) finish an update: the boot loader, the shim (with its MokManager, only on PCs that start through shim) and Rescue from the update are installed then. Each version's boot image is also kept in `@slots/boot` for "Repair this computer". The service opens the ESP (never mounted for the desktop) at `/boot` in its own mount namespace.

**Update files (`.aosupd`, D18)** carry the whole OS in one file: header, manifest, an Ed25519 signature over both (a file with no keys part or no signer is unsigned), then the parts (zstd-compressed where that helps). The format is specified in [`services/asimaos-update/src/lib.rs`](../services/asimaos-update/src/lib.rs); `aosupd` makes (`keygen`, `pack`), checks (`inspect`, `verify`) and installs them (`install`, used by Asima Rescue). The release key is `/usr/share/asimaos/keys/release.pub`. A part of a kind the installed updater doesn't know (`aosupd pack --part KIND=FILE`) is checked like the others and kept in `@slots/staged/<v>/parts/<kind>/` for the new version's own code (since Beta 7, D31), so new kinds of parts never need a stepping-stone update. **Every update carries every part the ISO provides** (Stable 1.12): the system and boot images, the boot loader, the shim with its MokManager, Asima Rescue, the Secure Boot certificate next to the shim (`secureboot-cert`, put in place after the first good start) and the migration steps; each PC applies each one and skips one whose bytes it already has; a build without one of them stops (stage 80). The MIME type `application/x-asimaos-update` opens them in Asima Updater (`asimaos-updater FILE` goes straight to the check).

`VerifyUpdate` checks, in this order: the file's header and manifest (a file with no keys part is accepted as unsigned; a damaged file or broken keys part is `refused: damaged`; an unknown format is `newer-format`); then the rules (`failed`: `arch`, `same` for the same version without reinstall, `space`); then, only when all of those pass, every part's checksum (`partsChecked`; a mismatch is `refused: damaged`). Both flavours' product ids and other builders' keys are accepted; older versions are allowed (upgrade or downgrade) and `MIN_FROM` is no longer a lock. The report: `ok`, `signature`, `signed`, `trust` (`release`, `chain`, `foreign` or `unsigned`), `signer`, `foreign`, `unsigned`, `downgrade`, `flavourChange`, `product`, `productId`, `installedProduct`, `installedProductId`, `partsChecked`, `refused`, `failed` and `problems` (one sentence each, same order), `version`, `current`, `unpackedSize`, `freeBytes`, `needBytes`, `notes`, `reinstall` and `sameVersion` (the running version's own file, offered as "Reinstall this version", D21). Asima Updater shows one row per check, the error title from `refused`, and every problem; it asks for confirmation before installing.

`ApplyUpdate` verifies again, takes the snapshot set of the files and settings (`@snapshots/update/<v>`, the last two kept), then decompresses each part to `.<name>.partial`, hashing as it writes, and renames it into place only when the content checksum matches: the slot images (made writable only inside the service's private mount namespace), then the staged boot loader, Rescue, migration steps and parts of new kinds (`@slots/staged/<v>`), and the start menu last: the UKI goes to `EFI/Asima/asimaos_<v>.efi` and the new version becomes current with five tries (`loader/entries/asimaos-current+5-0.conf`, D58), the running one its backup (`services/asimaos-update/src/boot.rs`), with the new flavour's product name when it changes flavour. It keeps those two versions and removes older ones. A damaged file leaves nothing behind. For a flavour switch, it schedules a settings reset at the next start (changed `/etc` restored; every person's desktop settings moved aside; files and accounts stay) and marks the new version to remove the old versions after its first good start. After the new version has started fine, `asimaos-finish-update.service` installs the staged boot loader and Rescue; `asimaos-migrate.service` runs the migration steps once at the first start.

Without the service (or outside Asima OS), Asima Updater shows read-only facts or the demo and says that changes need the service.

## Asima OS Manager

One app for this computer and its installed system (D69). The system pages use
`asimaos-maintenanced`; the device and sign-in pages use `asimaos-managerd` and `asimaos-faced`.
Those service identifiers remain valid technical names.

### The installed system

| Page | Shows | Actions (all through `asimaos-maintenanced`) |
| --- | --- | --- |
| Overview | Status hero, storage, security, snapshots, Flatpak apps and recent activity | Run a health check, open Asima App Center or Asima Updater (no fixed web address in this app; Asima Hub is got and opened in Asima Setup) |
| Health | Score ring, checks; each disk over time (Stable 1.12: an SSD's wear with a chart and the years left at this pace, errors since Asima OS began watching, the disk's own verdict); the last start (systemd-analyze: each step, the slowest services); the automatic maintenance with its last and next runs; failed starts and crashes, each marked "fixed since" once a later start worked | Run full check; "Clear old results"; choose when maintenance runs (any time, at night 01:00–04:00, or in the evening 19:00–22:00) |
| Versions (from Asima Updater, Stable 1.12) | The start menu's current, backup and failed versions with their boot status; a version that didn't finish starting (D58) with what happened; the settings rollback planned for the next start | Make current (go back or forward), start once, "Try it again" and "Keep this one" (D58); the start menu at every start or only while a key is held (Stable 1.12, the default: systemd-boot's `timeout menu-hidden`); the order of Asima OS's own entries, Current, Backup and Asima Rescue, with Up and Down (2026-12-02: the one on top starts by itself; an update's new version goes first until it has started once; nothing about other systems, whose order is the firmware's, D64); updates on this network (Stable 1.12, D62: share an update file for an hour, the user unit `asimaos-update-share` with Avahi `_asimaos-update._tcp` and HTTP on port 47215, open in Shield's home and developer zones; or find one another PC shares, download it and hand it to Asima Updater; the files are signed, so the network needs no trust); Asima Rescue on a USB stick (Stable 1.12: the stick is erased, gets the boot loader and Rescue's signed image, and starts Rescue at once; Rescue then finds the computer's own disk by its partitions); opened by the sign-in safety net with `--trouble VERSION` |
| Security | Secure Boot with the Asima OS key, own Secure Boot keys in the firmware (prepare, Setup Mode, write; the saved certificates to keep or leave out), other approved keys (earlier builds', another system's), disk encryption, automatic unlock (TPM), recovery key, system protection (dm-verity, lockdown, security modules, the firmware's revocation list through Discover's firmware updates) | Set up Secure Boot (one-time code for the blue MOK screen, D16), retire chosen old keys (removed and blocked in MOKX, one code for both questions on the blue screen), restart to firmware settings, set up automatic unlock (D10), or unlock with a PIN instead (D49: the optional way; change the PIN, switch between the two, turn off), change the disk passphrase, make a new recovery key (shown once; the old one stops working, because keys are never stored) |
| Snapshots | Daily and pre-update snapshots, and the files or folders they contain | Open snapshots in the file manager, restore a file or folder, take a snapshot now, or delete snapshots while keeping the newest set (asked first) |
| System changes | **Reset settings** for everyone: the system's settings and the person's desktop and preinstalled apps' settings back to this version's defaults; then every `/etc` file that differs from factory (changed/added/removed) with a diff | Reset settings: confirmed, then the computer restarts; the initramfs restores `/etc` (kept: the accounts, the computer's name, language, keyboard and time zone, networks, SSH host keys, added certificates, backups, VMs and the card kept for them, the snaps' mounts) and `asimaos-reset-settings.service` moves the person's KDE and app settings and the add-ons installed since (themes, colour schemes, icons and cursors, wallpapers, widgets, KWin scripts, service menus), so the desktop is plain KDE again (D48) (`~/.config/*rc` and the like, but the language, keyboard layouts, input methods, Plasma Vaults and KDE Wallet settings) to `~/.local/share/asimaos/old-settings/<date>/` before the login screen. A copy of `/etc`'s changes goes to `@data/old-settings/`; the newest three of each are kept. Flatpak apps (`~/.var/app`) and other installed apps are never touched. One file: restored at the next start, never under a running system |
| Reset | One reset (D13): back to a fresh installation of the current version, as if just installed; exactly what is deleted (everything) and kept (the current OS) | D70 proof first: on an encrypted disk, the current passphrase or recovery key; on a plain disk, an installed administrator's password. Then the fresh system's passphrase and recovery key, and typed `RESET`. Runs in the initramfs at the next start (D12, fast) |

### Service contract: `io.github.asimaos.Maintenance1` (system bus, `asimaos-maintenanced`)

| Member | Kind | Polkit action |
| --- | --- | --- |
| `Status() → s` (JSON: version, storage, security, snapshots, the snapshot schedule, failed starts and kernel crashes (each with `resolved`: a later start worked), Rescue, reset, scheduled `/etc` restores, a scheduled settings reset; `versions`, `unfinished` and `settingsRollback`: the start menu, as Asima Updater's Status lists it) | method | none (read-only) |
| `SetDefaultVersion(s version, b once)` (moved from Asima Updater, Stable 1.12) | method | `io.github.asimaos.maintenance.versions` (auth_admin_keep): once = `bootctl set-oneshot` on its start menu entry; otherwise it becomes "current": the backup swaps with the current; a version that didn't finish starting, or a failed update, gets five new tries ("Try it again", which also calls off a settings rollback planned for it); the backup while the current didn't finish starting becomes current and the other the failed update ("Keep this one", D58). Refused while an update is being written (the shared lock `/run/lock/asimaos-start-menu.lock`) |
| `ClearHealthHistory() → u` | method | `io.github.asimaos.maintenance.health` (auth_admin_keep): forgets the recorded failed starts and kernel crashes; returns how many |
| `RunHealthCheck() → s` (JSON checks: system-files, boot, space, filesystem, services, secure-boot, reserve, and scrub / ssd / disks once those timers have run; `disks` fails when a disk says it is failing or its errors grew since Asima OS began watching it) | method | none |
| `SnapshotNow() → s name` | method | `io.github.asimaos.maintenance.backup` |
| `DeleteSnapshot(s id)` | method (`home/<stamp>` or `update/<version>`; the set from before the newest update stays) | `io.github.asimaos.maintenance.backup` |
| `CleanUpSnapshots() → u count` | method (all but the newest `/home` snapshot and the newest update's set) | `io.github.asimaos.maintenance.backup` |
| `SetMaintenanceWindow(s any\|night\|evening)` (Stable 1.12) | method | `io.github.asimaos.maintenance.backup`: drop-ins for the self-maintenance timers in `/etc/systemd/system/<timer>.d/asimaos-window.conf`; the disk check and free-space balance always wait for the charger. `Status().window` |
| `RescueSticks() → s` (no password) / `MakeRescueStick(s device)` (Stable 1.12) | method | `io.github.asimaos.maintenance.rescue-stick` (auth_admin): whole USB disks, writable, 1 GB–2 TB, not the computer's own; one that is open is refused. The stick gets one EFI partition named `ASIMA-RESCUE`. `Status().rescueStick`: `{device, state: writing\|done\|failed, error}` |
| `SetStartMenuShown(b shown)` (Stable 1.12) | method | `io.github.asimaos.maintenance.versions`: `loader.conf` with `timeout 3` (marked as the person's choice) or `timeout menu-hidden`; updates keep the choice. `Status().menuShown` |
| `SetStartOrder(as order)` (2026-12-02) | method | `io.github.asimaos.maintenance.versions`: "current", "backup" and "rescue", each once; noted in `loader.conf` (`# Order (chosen in Asima OS Manager): …`, so a factory reset forgets it) and given to the entries as `sort-key asimaos-1…3` (a failed update `asimaos-9`; a current version on trial `asimaos-0`, back in the order after its first good start, `asimaos-finish-update.service`); waits while an update writes the start menu. `Status().startOrder` |
| `SetSnapshotSchedule(s daily\|weekly\|monthly\|off)` | method | `io.github.asimaos.maintenance.backup`: how often snapshots of `/home` and of the settings and accounts are taken (`/etc/asimaos/snapshots.conf`; the newest 14 are kept) |
| `ProblemReport() → s` | method | `io.github.asimaos.maintenance.report` (auth_admin_keep): plain text (versions, health check, failed starts, crash logs, failed services, recent errors, hardware) for the person to read, edit, save or copy; never secrets |
| `ApproveAsimaosKey() → s code` / `CancelKeyApproval()` | method | `io.github.asimaos.maintenance.secureboot` (auth_admin_keep): `mokutil --import` of the Asima OS key with a one-time numeric code |
| `PrepareOwnKeys()` / `EnrollOwnKeys(as drop)` | method | `io.github.asimaos.maintenance.secureboot` (auth_admin_keep): save db, KEK, dbx and make this computer's Platform Key and KEK; in Setup Mode write dbx, db, KEK and PK (leaving out the certificates whose SHA-256 is in `drop`); `Status().security.ownKeys` = { setupMode, prepared, own, certificates } |
| `RetireKeys(as fingerprints) → s code` / `CancelRetireKeys()` | method | `io.github.asimaos.maintenance.secureboot` (auth_admin_keep): the chosen approved keys (SHA-256 fingerprints from `Status().security.otherKeys`, where each certificate is listed once with `count`, how often it was approved, and `builtin` when the shim carries it itself, which can't be removed and is refused; never this version's own) to `mokutil --delete` and `mokutil --mokx --import`, one one-time code |
| `EnrollTpm(s passphrase)` / `EnrollTpmPin(s passphrase, s pin)` / `RemoveTpm()` | method | `io.github.asimaos.maintenance.secrets` (auth_admin). **Staged for the next start** (D73: the running system never writes its own disk's key slots): what can be checked now is (the chip, Secure Boot, the tier D60, the PIN's rules and the chip's lockout, the passphrase opening the disk), `asimaos-pcrlock refresh --init` brings the TPM's policy up to date now; the start-up image then adds the slot (`systemd-cryptenroll`, PCR 4 + 7 + 11, 4 + 7 or 7 + 11), tries it in the start-up phase (every tier can be tried there), and only then removes the old TPM slots. RemoveTpm wipes them at the next start. |
| `ChangePassphrase(s current, s new)` | method | `io.github.asimaos.maintenance.secrets` (auth_admin): staged; at the next start the new passphrase is added and every other password slot goes (the recovery key and TPM unlock stay) |
| `NewRecoveryKey(s current) → s` | method | `io.github.asimaos.maintenance.secrets` (auth_admin, no keep): makes the key now (256 random bits, systemd's modhex groups) and returns it once to be written down; at the next start it is added as systemd-cryptenroll adds one (PBKDF2, the `systemd-recovery` token) and the old ones go. Until then the old key works |
| `CancelKeyChanges()` | method | `io.github.asimaos.maintenance.secrets` (auth_admin): drops what waits (its secrets written over) |
| `KeysResultSeen()` | method | none: Asima OS Manager stops showing what the last start did (`/var/lib/asimaos/keys-result.json`) |
| `RestoreEtc(s path)` (applied at the next start, never while /etc is mounted; account files are protected) | method | `io.github.asimaos.maintenance.etc` (auth_admin) |
| `Storage() → s` (no password) / `SetStorageLimit(s area, t bytes)` (0: none) | method | the areas' use and limits (D55: containers, VMs, Nix, Flatpak, `/home`, `/var`; `containers:NAME`, `vm:NAME` for a person's); limits: `io.github.asimaos.maintenance.storage` (auth_admin_keep), simple quotas switched on first when they are off |
| `RepairFlatpak() → s` | method | `io.github.asimaos.maintenance.flatpak` (auth_admin_keep): `flatpak repair --system`, its report (D55; Asima App Center's Flatpak tools) |
| `ResetSettings() → u` ("Reset settings" for the caller, a person's account: schedules it, restarts; returns how many `/etc` entries are reset) | method | `io.github.asimaos.maintenance.etc` (auth_admin) |
| `PrepareFactoryReset(s json fresh) → s` / `CancelFactoryReset()` / `ScheduleFactoryReset()` | method | `io.github.asimaos.maintenance.reset` (auth_admin, no keep): stages the new disk secrets (`{passphrase, current}` on an encrypted disk; `{}` otherwise) and turns the fresh system's set-up on (D59; an account in `fresh` is still made, for scripts), then the initramfs wipes and rebuilds |

`asimaos-maintenanced --snapshot-daily` (`asimaos-snapshot.timer`, when the schedule says a snapshot is due) does the scheduled snapshot work. Failed starts come from `asimaos-health` (`/var/lib/asimaos/failed-starts`), kernel crashes from systemd-pstore (`/var/lib/systemd/pstore`, `efi_pstore` is on).

### This computer and sign-in

The settings of this computer. The page list and the home page adapt to the device (`SysInfo::deviceType()`: DMI chassis type plus known handheld names).

| Page | Shows | Acts through |
| --- | --- | --- |
| Home | Device hero (drawn device, battery ring, chips), 4–6 quick settings and protection | the pages below |
| Power & Battery | Charge, time left, draw, health, cycles; the health over the months (Stable 1.12: `/var/lib/asimaos/battery-history`, noted daily by `asimaos-battery-log.timer`; the charge over the day is KDE Info Center's, which the card opens); battery care opens System Settings → Power Management, which owns the charge limit; sleep, the lid and the power button: a link to Plasma's page; power mode; wake sources. What KDE already keeps is opened there, never shown a second time (2026-12-02) | sysfs; UPower; power-profiles-daemon |
| Display | Every screen's brightness, external monitors' over the cable (DDC/CI, D55); links to the desktop's screen pages (night light among them); the keyboard light where there is one; a pointer to Asima Setup's OpenRGB suggestion on devices with RGB lights (D69) | Plasma's `org.kde.ScreenBrightness` (PowerDevil with libddcutil; the image loads `i2c-dev` and `70-asimaos-ddc.rules` gives the person at the computer the graphics cards' I2C buses); UPower (keyboard light) |
| Sign-in & Biometrics | Fingerprint enrolment (ring + stages; a reader plugged in later shows up), face enrolment (scan view), switching a normal webcam on after a warning (D37), guided face set-up (straight, turn both ways, nod both ways, three blinks: D47), where they are used, how admin tasks use them (the buttons in the password dialog) | fprintd; `asimaos-faced`; `asimaos-managerd` (where face sign-in may be used) |
| Hardware | Processor, graphics, memory, storage, screen, wireless, model, firmware, system; temperatures ("All sensors" opens System Monitor); "Copy system report"; fan curves and water coolers through CoolerControl (Stable 1.12). Radios, Wake-on-LAN, gaming mice, printers, scanners, the camera and the microphone are KDE's and their own apps' (2026-12-02) | sysfs, procfs, DMI; CoolerControl's service (`coolercontrold`, switched on through systemd) and its page at `http://localhost:11987` |
| Shield | Each network keeps its own zone (D55), chosen while it is in use (a NetworkManager connection: Wi-Fi, cable or VPN); the others get the zone for other networks, and remembered networks can be forgotten. The zones, with what each allows: **Public** (nothing can connect in), **Home** (the default: + KDE Connect, finding printers and phones, game streaming), **Developer** (+ local dev servers on ports 3000–9000 and everything from VM and container bridges) and **Not secure** (stops nothing; confirmed first); VMs, containers and Android apps get their addresses and names over their own bridges in every zone; the VPN in use; a VPN kill-switch (nothing leaves except through WireGuard, Tailscale or another tunnel); the connection attempts Shield stopped since the start | `asimaos-managerd` (nftables: one chain per zone, each interface sent to its network's zone; the `stopped` counter carried over each new ruleset; `nmcli` for the networks in use; NetworkManager's dispatcher, `90-asimaos-shield`, applies the rules again as networks come and go) |

Security choices (D37, D47, D72): fingerprint and face approve admin tasks only through their buttons in the Asima OS password dialog; a webcam face unlocks the screen and approves admin tasks after two blinks, and never signs in at the login screen. After a restart the password is needed once, at the login screen, before the face or the fingerprint opens anything (so KWallet unlocks too); the lock screen's Face and Fingerprint buttons show only for what the person set up. Biometric templates stay on the device; a factory reset deletes them.

Asima OS Manager holds no web address and never goes online itself (D2; 2026-12-03: addresses
change, a version may be used for years). Asima Hub, the separate online app (D39, D3), is got and
opened in **Asima Setup** (D82): its Start page has Get Asima Hub, which downloads and installs it
through the built-in App Center engine (its sources can change), in Asima Setup's own queue.

Demo mode (`--demo`, or automatically outside Asima OS) shows a gaming handheld; `--state laptop` shows a laptop with an infrared camera. Screenshot states: `enrolling` (fingerprint), `face` (face scan), combinable as `laptop-face`.

### Service contract: `io.github.asimaos.Manager1` (system bus, `asimaos-managerd`)

| Member | Kind | Polkit action |
| --- | --- | --- |
| `Status() → s` (JSON: shield, where face sign-in is used) | method | none (read-only) |
| `Set(s area, s key, v value)`: `biometrics/useLogin`, `biometrics/useUnlock`, `biometrics/useWebcam` (`/etc/asimaos/face.conf`: `LOGIN`, `UNLOCK`, `WEBCAM`; the lock screen's Face and Fingerprint buttons follow `UNLOCK` per person: `asimaos-lock-screen-buttons`) | method | `io.github.asimaos.manager.device` (allow_active: yes) |
| `SetShield(s key, v value)`: `zone` (public, home, developer), `killSwitch` | method | `io.github.asimaos.manager.shield` (auth_admin_keep); the nftables ruleset is replaced in one transaction, saved in `/etc/asimaos/shield.conf` and applied at every start by `asimaos-shield.service` (`asimaos-managerd --apply-shield`) before the network |
| `Changed(s area)` | signal | — |

Fan and power modes stay with power-profiles-daemon (one owner per setting). RGB lighting belongs to
OpenRGB through Asima Setup, and Android programs are set up by Asima Setup (D69).

### Service contract: `io.github.asimaos.Face1` (system bus, `asimaos-faced`)

The service owns the camera (frames through `v4l2-ctl`) and the faceprints (`/var/lib/asimaos-face/<uid>.json`, root only); apps never see a camera frame. It finds faces with **YuNet** and compares them with **SFace** (open models from OpenCV Zoo, MIT and Apache-2.0, fetched at build time with pinned SHA-256 into `/usr/share/asimaos/face`), run by tract in pure Rust. A face aligned to SFace's five reference landmarks gives a 128-number faceprint; sign-in needs a cosine similarity of at least 0.45 on two frames in a row (SFace's own threshold is 0.363). An infrared camera is used when there is one. A normal webcam only after the person switched it on in Asima OS Manager (`WEBCAM=yes` in `/etc/asimaos/face.conf`, D37), and then with stricter rules: 0.55 on two frames, plus two blinks while the same person looks at it (D47), within eight seconds; a photo can't blink. A blink is the eyes looking clearly less open for one to ten frames: the openness is the vertical contrast of a patch around each eye (YuNet gives the eyes' centres, not the lids) against its usual value, a heuristic to tune on real cameras. Webcam faces unlock the screen and approve admin tasks, never the login screen. Setting a face up is guided (`EnrollGuide`): straight (and the usual nose height), a turn of at least 0.22 eye-distances to one side and then the other, a nod of 0.12 one way and the other, three blinks; faceprints from every pose are kept (up to 24). A still test picture gives straight looks only. After three failed tries, faces are paused for five minutes and the password is asked. The service ends after five quiet minutes.

| Member | Kind | Polkit action |
| --- | --- | --- |
| `Camera` → s, `CameraKind` → s (infrared, webcam, ""), `Webcam` → s (a normal webcam's name, used or not) | properties | none |
| `ListFaces() → as` (the calling user's looks) | method | none |
| `Enroll(s label)` / `Cancel()` / `DeleteAll()` | method | `io.github.asimaos.face.enroll` (allow_active: yes, own user only) |
| `EnrollWithPreview(s label, h socket)` (Stable 1.12) | method | as Enroll; while it runs, the camera's picture goes to the caller's socket (AF_UNIX, SOCK_SEQPACKET): one message each, width and height (u16, little-endian) then one grey byte per pixel, at most 160 wide, left out when the app isn't ready. Never on the bus; Asima OS Manager shows it, mirrored, inside the progress circle |
| `VerifyFor(s user, s use) → b` (use: login, unlock; looks for up to 4 s, 6 s with a webcam; error `io.github.asimaos.Face1.NoFace` when it can't be used: nothing set up, a webcam at the login screen, paused after failed tries). `VerifyUser(s user)` is `VerifyFor(user, "unlock")` | method | only root (login manager) or that same user (lock screen) |
| `AdminMethods(s user) → as` ("fingerprint" with a reader and a finger enrolled, "face" with a face and a camera) | method | none |
| `AdminToken(s kind, s user) → s` (kind: fingerprint through fprintd as root, face; a one-time token valid for a minute) | method | only `/usr/lib/asimaos/asimaos-polkit-agent` (checked by the caller's executable), polkit `io.github.asimaos.face.admin` (allow_active: yes) |
| `ConsumeToken(s user, s token) → b` (used up either way) | method | only root (`pam_asimaos_face.so`) |
| `EnrollProgress(d progress, s hint)` (hint: look, turn, closer, farther, hold) / `EnrollDone(b ok, s message)` | signals | — |

**Disk keys at the next start (D73).** The staged changes are a root-only file in @reserve (`/run/initramfs/reserve/.keys-plan.json`: mounted for the service alone, in no snapshot and no backup), with the current secret that proved them; `Status` reports `keysPending` (passphrase, recovery-key, tpm, tpm-pin, remove-tpm) and `keysResult` ({done, failed}). The early mount runs `asimaos-maintenanced --apply-keys` in `/sysroot` (with `/dev`, `/proc`, `/sys` and `/run` bound in, the boot image's TPM key and signature from `/.extra`): TPM first, then the new recovery key is added, then the new passphrase replaces the old ones, and only then do the old recovery keys go, so the secret that proved the changes works until the end. Nothing there stops the start. The two-step TPM rotation of earlier versions finishes there too (no `asimaos-tpm-rotation.service` any more).

**`pam_asimaos_face.so`** (`services/pam/`) asks `VerifyFor`: `auth sufficient pam_asimaos_face.so use=login` (login manager) and `use=unlock` in Plasma's `kde-face` service, the lock screen's Face method next to the password: `asimaos-faced` copies `/usr/share/asimaos/pam/kde-face` to `/etc/pam.d/kde-face` while someone has a face set up and removes it when nobody has, so the button shows only then (D47); the camera looks each time it is chosen. Plasma's lock screen (6.8) offers the Face and Fingerprint buttons only when `kscreenlockerrc [Authenticators]` has `Face=true` / `Fingerprint=true`: the image ships both off in `/etc/xdg/kscreenlockerrc`, and `asimaos-lock-screen-buttons` (a user unit at every sign-in, and Asima OS Manager after a face, a finger or "Unlocking the screen" changed) writes the person's own: on only for what they set up (asimaos-faced's `ListFaces`, fprintd's `ListEnrolledFingers`) while `UNLOCK` isn't `no` (D72). The fingerprint's own service, `kde-fingerprint`, has `use=fingerprint` before `pam_fprintd`: a gate that opens only after a sign-in since the start and while `UNLOCK` is on. COSMIC's lock screen (Cosmic) asks at once and has no buttons; it uses Arch's `login` service, where `use=choice` asks the password question itself ("Password, or press Enter for your face or fingerprint", only for what `AdminMethods` says the person set up): a typed password goes on to `pam_unix` (`try_first_pass`), Enter alone looks at the camera, then the gate and `pam_fprintd` (one try, 15 s), then the password. At a text console (root) both step aside. `use=admin` sits first in `/etc/pam.d/polkit-1`: it reads the password answer, hands a token back to `ConsumeToken`, and leaves any other answer to `pam_unix` as the password (D37). A token is good once, for a minute, for its account and **only from the dialog process it was given to**: the module passes the process at the other end of polkit's helper socket (`SO_PEERCRED`; the helper's parent with an older setuid helper) and `ConsumeToken(user, token, agent)` compares it. `AdminToken` answers only the Asima OS dialog (`/usr/lib/asimaos/asimaos-polkit-agent`) and only an untampered one: not traced (`TracerPid: 0`), non-dumpable (it calls `prctl(PR_SET_DUMPABLE, 0)` at its start, so no program of the session can attach to it or read its memory; its `/proc` files then belong to root), and started without code-loading variables (`LD_PRELOAD`, `LD_AUDIT`, `LD_LIBRARY_PATH`, Qt plugin and QML import paths, `GCONV_PATH`). Never right after a start (D72): the module's session part (`-session optional pam_asimaos_face.so` in the login screen's service) notes a sign-in that was checked (its `pam_sm_authenticate` ran in the same conversation, so not game mode's or the set-up's automatic one) in `/run/asimaos/signed-in/UID`; until then the face steps aside and the fingerprint's gate stays shut, so the first sign-in uses the password (and KDE Wallet unlocks). Without a face set up, it steps aside. To verify on real hardware: many infrared cameras need their emitter switched on (`linux-enable-ir-emitter`, used when installed), and the threshold may need tuning on real infrared pictures.

### The Asima OS password dialog (`asimaos-polkit-agent`, D37)

The session's polkit agent, in place of KDE's (a drop-in on `plasma-polkit-agent.service`; when
polkit refuses its registration it starts KDE's agent instead, and when it keeps failing systemd
starts KDE's agent through `asimaos-polkit-agent-fallback.service`). It shows the app's message, the
account that approves (a choice when there are several administrators), the password box, and a
**Fingerprint** and a **Face** button when `AdminMethods` lists them. A button asks `AdminToken`;
the token goes to polkit's helper in place of the password. Wrong answers start a fresh try. Built
with polkit-qt6; screenshot states: `dialog`, `dialog:fingerprint`, `dialog:error`.

## Asima Gaming

| Page | Shows | Acts through |
| --- | --- | --- |
| Gaming | Power mode, CPU scheduler (sched-ext `scx_lavd` / `scx_bpfland`, D44), GameMode, ntsync, shader cache, GPUs; game mode's helpers (Stable 1.12: USB drives and SD cards open by themselves, the power button opens Steam's power menu); game mode (D46, D55), only when Steam is installed (Flathub, for everyone or for this person): "Switch to game mode" (`gaming/switchToGameMode`: `asimaos-gamingd` writes `/etc/plasmalogin.conf.d/91-asimaos-game-mode-now.conf`, `[Autologin] User=<the caller> Session=asimaos-game-mode Relogin=true`, then the app signs out through Plasma's `org.kde.Shutdown.logout`; the session removes that file as it starts, `gaming/gameModeStarted`, so it happens once) and, on handhelds, "Start in game mode" (`gaming/gameMode`, polkit `io.github.asimaos.gaming.gamemode`, auth_admin_keep: `/etc/plasmalogin.conf.d/90-asimaos-game-mode.conf`, `Relogin=false`) after a warning that anyone who turns the device on gets into Steam. The session (`/usr/share/asimaos/login-sessions/wayland-sessions/asimaos-game-mode.desktop`: that folder is in the login manager's `XDG_DATA_DIRS` only, so the login screen never offers it, nor the set-up's session) runs in gamescope (D55): `gamescope --steam --fullscreen -- asimaos-game-steam gamescope`, which runs Flatpak Steam with `-gamepadui -steamos3` (frame limit and FSR in Steam's quick-access menu; Discover on Steam's page if Steam has been removed since) and lends it `steamos-session-select` ("Switch to Desktop" ends Steam) and `steamos-update` (nothing to update) from `/usr/lib/asimaos/game-mode`; where gamescope stops within seconds, the session runs on `kwin_wayland --xwayland --no-lockscreen` instead; when Steam ends, the login screen comes back | power-profiles-daemon; Flatpak override for FSR (an overlay or a frame limit is GOverlay's, from Flathub: what a Flatpak can do isn't Asima Gaming's, 2026-12-02); `asimaos-gamingd` for the scheduler (`scx_loader`; `scx_lavd` in gaming mode from the start, the choice kept in `/etc/scx_loader/config.toml`) |
| Game profiles | Each Steam game's power mode and CPU scheduler while it runs; Steam and Heroic keep ownership of their libraries and game lists | The launchers' files (`libraryfolders.vdf`, `appmanifest_*.acf`, Heroic's `installed.json`); profiles in `~/.config/asimaos-gaming/profiles/<appid>.conf`, applied by the user unit `asimaos-game-profiles` (Steam starts each game through its `reaper` with `AppId=`; `gaming/schedulerNow` doesn't save) |
| Controllers | Every gamepad, XInput and DirectInput, with how it is connected (cable or receiver, Bluetooth, the Xbox Wireless Adapter), the driver that took it, and its battery; a USB controller no driver took, with its ID (D7); live test (sticks, triggers, every button) on a drawn controller; gamepad as mouse on the desktop; rumble strength for every controller; supported families; an Xbox Wireless Adapter without firmware: its download from Microsoft (`controllers/dongleFirmware`, D55) | evdev (`/dev/input`, readable through the uaccess rules for game devices); the user service `asimaos-controller-mouse` (`asimaos-gamingd --controller-mouse`: right stick moves the pointer, the triggers click, the left stick scrolls, A is Enter, B is Esc, the D-pad gives the arrow keys, through uinput; it pauses while Steam or a GameMode game runs) |
| Handheld (handhelds only) | Power limit presets and watts; refresh rate of the built-in screen; FSR for Steam games; fan at full speed or automatic (where the driver allows it); a link to Plasma's screen rotation (with a rotation sensor). The built-in controls (where InputPlumber manages them, D55): "appear as" a Steam Deck controller (Steam Input: back buttons, quick-access button, gyro), an Xbox Elite controller or a DualSense Edge (`handheld/controller`) | `asimaos-gamingd` (power limit, fan: hwmon `pwm1_enable` of `asus` or `thinkpad`, 0 full speed, 2 automatic); KScreen (`kscreen-doctor -j`, `output.NAME.mode.ID` at the same resolution); Proton's `WINE_FULLSCREEN_FSR=1` as a Flatpak override; InputPlumber (`org.shadowblip.Input.CompositeDevice.SetTargetDevices`, and a copy of its file for the handheld in `/etc/inputplumber/devices.d` with the chosen `target_devices`) |
### Service contract: `io.github.asimaos.Gaming1` (system bus, `asimaos-gamingd`)

| Member | Kind | Polkit action |
| --- | --- | --- |
| `Status() → s` (JSON: the power limit's range and value) | method | none (read-only) |
| `Set(s area, s key, v value)`: `handheld/tdp` (W; ASUS firmware attributes or the AMD power cap), `handheld/fan` ("auto", "max"), `controllers/rumble` (0–100 %: `RUMBLE=` in `/etc/asimaos/gaming.conf`, FF_GAIN on every controller now and, through `70-asimaos-gaming.rules` running `asimaos-gamingd --rumble-gain`, on each as it connects), `gaming/scheduler` (lavd, bpfland, default via scx_loader), `gaming/schedulerNow` (the same, not saved: per-game profiles), `gaming/switchToGameMode` and `gaming/gameModeStarted` (true: game mode once for the caller, and its removal when the session starts), `gaming/gameMode` (true or false: start in game mode; polkit `io.github.asimaos.gaming.gamemode`) | method | `io.github.asimaos.gaming.device` (allow_active: yes) |
| `Changed(s area)` | signal | — |

## Asima Setup

Everything that comes in from outside Asima OS, after sign-in (D69; its areas asimaos-official's of 11 December
2026, D74). It runs as you; the set-ups of the kinds of software run in Asima App Center's engine,
built in as `Backend` (its queue, progress and Cancel), and the apps come from Flathub for everyone on
the computer. Opens at sign-in until "Don't show this again" (not in the live session, the first
start's set-up or game mode).

| Area | Shows | Acts through |
| --- | --- | --- |
| Start | Every area with what's set up already (apps installed of how many, set or not, the look in use); Asima Hub, the separate online app, with Get or Open | Opens the area; Get Asima Hub downloads and installs it through the built-in App Center engine, in the queue shown here; Open starts it once installed |
| Apps: Gaming, Development, AI, Office, Kids | Each kind's apps from Flathub (Steam, Heroic, Lutris, ProtonUp-Qt, Discord, OBS, Prism Launcher, RetroArch; VS Code, VSCodium, Zed, the JetBrains editors, Android Studio, GitHub Desktop, Meld, DBeaver, Postman, Podman Desktop; Alpaca, GPT4All, Newelle, Speech Note, Upscayl; LibreOffice, ONLYOFFICE, Thunderbird, Okular, Obsidian, Joplin, Xournal++, Zotero, calibre; GCompris, Tux Paint, Kolibri, KTuberling, SuperTuxKart, Luanti), installed or not; Gaming links Windows programs, Development its set-ups | Get: App Center's queue (`flatpak install` for the system); Open |
| Development set-ups: Developer tools, Containers, Virtual machines | The set-ups introduced with Asima Dev in Stable 1.12: the languages in your home folder (pipx, Node.js, Rust, Go, Conda, Homebrew); ready-made Distrobox containers (Arch Linux with one kind of work's tools) and DistroShelf; Virtual Machine Manager | App Center's set-ups; `distrobox create` (its reason shown when one fails); virt-manager from Flathub |
| Other systems' apps: Windows programs, Android apps | Faugus Launcher (Proton); Android in Waydroid with F-Droid | App Center's set-ups |
| Design (Plasma only; COSMIC's look is designed already) | Asima UI General, Pro and Gamer, with the KDE Store's picture of each theme; the look in use; Undo | Apply: the theme's current file from the KDE Store (`api.kde-look.org`, its MD5 checked), `kpackagetool6 --install` (KNewStuff's handler brings in the parts it names), `plasma-apply-lookandfeel`, its wallpaper, then Asima UI's own panels (a Plasma script through `org.kde.PlasmaShell.evaluateScript`: a floating panel, a slim bar with window titles, the four desktops and the date, or a centred dock), Breeze's widgets in the theme's colours and the look's window settings. Undo puts every setting and the panels back as they were before the first look (`look.cpp`) |
| Maintenance | Suggested for this computer, with the reason (Cameractrls when it has a camera; OpenRGB when RGB-lit devices are connected or a desktop board can light them); for every computer (Pika Backup, Mission Center, Warehouse, Flatseal, Filelight or Disk Usage Analyzer, Firmware, CPU-X); Asima OS Manager for the system's own care | Get and Open, as the apps |

## Asima App Center

Every kind of software for Linux in one window (D56), next to KDE Discover. Since Stable 1.12,
after Ubuntu's App Center: **the search sits in the middle of a bar at the top that never scrolls
away**, and looks through every kind at once; **the side panel** has Explore, the categories
(Games, Graphics & photos, Audio & video, Office, Internet & chat, Development, Education & science,
System & tools), then Installed, Updates, **Sources** and About; the apps of a category or a search
are **cards in two columns scrolling down**, each naming its kind of software (Flatpak, Snap…), and
the kinds not set up yet are listed after them. The app groups and looks belong to Asima Setup
(D69, D74), not to Asima Hub. **Sources** switches each kind's catalogue on or off (a switched-off
kind leaves Explore, the categories and the search; its installed apps stay), lists every online
address App Center uses (Stable 1.12: Flathub, AppImageHub, GitHub, F-Droid, the ratings, PyPI,
npm, crates.io, Anaconda, Homebrew and Homebrew itself, the tools' downloads and Asima Hub's
download), each with room for another address of the person's own, tried when this version's
doesn't answer, or first when they choose "Use mine first" (the shipped addresses change only
with an update, so a reset brings them back). It is the one read-only app with online addresses
(2026-12-02: addresses change, a version may be used for years): Asima Setup offers "Get Asima
Hub" through its built-in engine (`--set-up asimahub` still works). It also manages Flatpak's
remotes: added from a `.flatpakrepo` file's address or a repository's (`flatpak remote-add --system`),
removed, switched off and on (`remote-modify --disable/--enable`); Flathub, which comes with Asima
OS, stays (an update changes it). **A kind is set up before its
first app** (an APK sets up Android, a Windows program Bottles, a Homebrew formula Homebrew), in the
same queue and with its progress. **The development-only kinds** (Python with pipx, Node.js, Rust,
Go, Conda) are set up from Asima Setup's Developer tools page, which asks App Center to do it
(`asimaos-appcenter --set-up KIND`, without a window); App Center keeps listing their programs and
its Install button says "Set up in Asima Setup" until the tool is there. Where each tool lives is in
one place for both apps (`apps/common/devtools.h`). **Installed** lists
what is there, kind by kind, with each kind's tools; **Updates** counts what can be updated and
installs it all with one click; an **app file** opened with it (`.flatpakref`, `.flatpak`, `.snap`,
`.AppImage`, `.apk`, `.exe`, `.msi`: it is their default app) says what it is before installing.
Changes run one after another; the sidebar shows the one running, how far it is (Flatpak's and
snapd's own progress, downloads by their size, a job of several steps by its steps; a moving bar
while a tool doesn't say) and how many wait, always in view (the sidebar's list scrolls). The
queue itself shows at the top of Installed (installs and removals) and of Updates (updates); an
app asked for once waits for that (a second tap only says so), and its button says "Installing…"
or "Removing…" until it is done (`pending`, `job.queue`). **Closing the window doesn't stop them:** App Center
keeps running until the last one ends, shows each one's progress in Plasma's notification area
(KDE's job view, `org.kde.JobViewServer`) and says in a notification how it ended. Only one App
Center runs at a time (the session bus name `io.github.asimaos.AppCenter`): opening it again, from
the menu, an app file or the update notification, shows the running one's window
(`Open(page, file, updateAll, activation token)`).

Since Stable 1.12, each app has a **details page** ("Details" on its card): for a Flatpak app,
Flathub's description, screenshots, licence, sizes and permissions in words (risky ones marked),
and its ratings from ODRS (the ratings KDE Discover shows; Flathub has none of its own). The
permissions are changed in KDE's own Flatpak settings (plain KDE, D51), which "Change" opens. The
Installed page keeps a **history** of App Center's changes (`~/.local/share/asimaos-appcenter/history.jsonl`).

| Kind | Catalogue (online) | Installs with | Set up |
| --- | --- | --- | --- |
| Flatpak | Flathub's API v2 (popular, categories, search) | `flatpak install --system flathub ID` (Flatpak's own polkit) | In the image |
| Snap | snapd's `/v2/find` (sections, search) | snapd's REST API with `X-Allow-Interaction` (polkit) | In the image (D28) |
| AppImage | AppImageHub's `feed.json` (GitHub-hosted ones) | The newest GitHub release's AppImage into `~/Applications`, a menu entry `asimaos-appimage-*.desktop` (source and version in it); "Clean up the menu" removes entries whose file is gone | In the image |
| Android | F-Droid's search and `api/v1/packages` | F-Droid's suggested APK, `waydroid app install` | `asimaos-android-setup.service` (downloads Android) |
| Windows | — | An `.exe` or `.msi` run in the "Windows apps" bottle (`bottles-cli`, Flatpak file forwarding) | Bottles from Flathub, and the bottle |
| Containers | — (a program's name) | Into the first Distrobox container (one from Arch Linux when there is none) with its own package manager, then `distrobox-export`; Toolbx is in the image too | JuNest in the home folder (`junest setup`) |
| Nix | `nix search nixpkgs` | `nix profile install nixpkgs#NAME`; "Free up space" (`nix-collect-garbage --delete-older-than 30d`) | In the image (D28) |
| Homebrew | formulae.brew.sh | `brew install` | `asimaos-homebrew-setup@NAME.service` (`/home/linuxbrew`, the administrator's password), then Homebrew itself from the address on the Sources page (`git clone`, as the person) |
| Python | PyPI (an exact name) | `pipx install` | pipx in a Python environment of its own (`~/.local/share/asimaos/pipx-venv`) |
| Node.js | npm's registry search | `npm install -g` | The newest LTS from nodejs.org (checked against `SHASUMS256.txt`) in `~/.local/share/asimaos/node` |
| Rust | crates.io | `cargo install` | rustup from static.rust-lang.org (checked against its `.sha256`) |
| Go | — (a module path) | `go install PATH@latest` | The newest release from go.dev (its SHA-256) in `~/.local/share/asimaos/go` |
| Conda | anaconda.org (conda-forge) | `conda create -n NAME -c conda-forge NAME` | Miniforge from GitHub (its `.sha256`) in `~/miniforge3` |

Catalogue answers are kept in `~/.cache/asimaos-appcenter` (a few hours; also when offline). Every
program it installs in the home folder is found in the whole session through the user environment
generator `60-asimaos-tools`. **Updates:** `asimaos-appcenter --check-updates` (the user timer
`asimaos-appcenter-updates.timer`: ten minutes after signing in, then every six hours) counts
Flatpak, Snap, AppImage, Homebrew and npm updates and, when there are some, shows a notification
with "Open" and "Update all". Flatpak clean-up and repair are part of the system's own care;
Android and Nix set-ups belong to Asima Setup (D69). Asima OS's
own updates stay with Asima Updater and Asima Hub (D2). **Caches in memory** (Installed, a switch,
D55): each Flatpak app's cache goes to `/run/asimaos/appcache/UID/APP` (a tmpfs with its own limit)
through the person's own Flatpak override (`XDG_CACHE_HOME` and that folder, `:create`), also for
apps installed later; game launchers and Bottles keep theirs on the disk.

Demo mode (`--demo`, or automatically outside Asima OS) shows sample rows; screenshot states:
`search`, `busy` (a change running), `file` (an AppImage opened with it).

## Asima OS Installer

Full-window guided flow (`WizardRail` + `WizardPage`), shipped only on the live ISO next to the engine. Rail footnote: "Nothing on your disks changes until you press Install."

| Step | What the user does | Safety / honesty |
| --- | --- | --- |
| Welcome | Reads what Asima OS is; sees an automatic check of this computer (UEFI, Secure Boot, TPM 2.0, memory, a usable disk, power) | Can't continue without UEFI or a usable disk; "Try Asima OS first" closes the installer |
| Disk | Picks a whole disk from cards (size, type, serial ending, what it contains) | The live USB stick, read-only disks, disks in use and disks under 48 GB are shown but can't be chosen, with the reason |
| Encryption | Keeps "Encrypt this disk" on (default) or switches it off (D9); sets the disk passphrase (strength meter, repeat) | "Your keyboard": every layout printed on real keyboards (XKB's layouts, no typing-aid variants), US first; choosing one switches the live session to it (`kxkbrc`, then KWin's `reloadConfig`), and it stays the start-up layout (`--keymap`, `STARTUP_KEYBOARD` in `install.conf`, D59) whatever the desktop's keyboard later; announces the recovery key; switched off: says plainly that encryption can't be added later. TPM unlock is offered later in Asima OS Manager |
| Summary | Reviews the disk and encryption; says the set-up asks for the rest at the first start | "Erase and install" (danger) asks to type the **last four characters of the disk's serial number** |
| Install | Watches real progress and steps; reads rotating tips | Progress comes from the disk's own write counters; on failure: what happened + "Try again" |
| Done | Copies or saves the **recovery key** (encrypted installs), confirms it is saved, restarts | The key is shown once and never stored; "Restart now" stays disabled until confirmed |

The installer asks only what can't change later (D59); the first start's set-up asks for the language, keyboard, time zone, computer name and account. Automatic unlock with the TPM and Secure Boot live in Asima OS Manager → Security.

## Initial Setup (`asimaos-setup`, D59)

The first start after an installation or a factory reset, before anyone can sign in: a full-screen
guided flow (`WizardRail` + `WizardPage`) in a session of its own, as the set-up account
`asimaos-setup` (signed in by itself through `/etc/plasmalogin.conf.d/80-asimaos-setup.conf`). It
can't be closed or skipped; if it stops, the login manager starts it again.

| Step | What the person does | Through |
| --- | --- | --- |
| Language | The language (every one Linux has, in native names, searchable), the keyboard (every XKB layout, with a test field) and the time zone (searchable by city or country, with the local time) | Keyboard and time zone follow the language until changed (its country's layout and main time zone, or a table where that isn't right) |
| Account | Their name; the username and computer name follow it (editable); a password | Names checked against the system's own accounts; password at least 4 characters; this account is the administrator |
| Finish | Reviews the choices; "Start using Asima OS" | `locale1.SetLocale`, `SetX11Keyboard` (the console follows; the start-up passphrase keeps the layout chosen in the installer), `timedate1.SetTimezone`, `hostname1.SetStaticHostname`, AccountsService `CreateUser` (administrator) and `SetPassword` (SHA-512, made here), then `asimaos-setup-done.service` (removes the sign-in, locks the set-up account); polkit lets only the set-up account at this computer do these (`50-asimaos-setup.rules`). The login screen follows |

**Repair this computer** (D55: Welcome → "Repair an installed Asima OS") has its own three steps in the same window; the rail's footnote says "Nobody's files are touched."

| Step | What the user does | Safety / honesty |
| --- | --- | --- |
| Disk | Picks the disk with Asima OS (`asimaos-repair --json` lists them); types its passphrase or recovery key when it is encrypted | `asimaos-repair DISK --probe` opens it and only reports what is there; a wrong passphrase is said here, before anything changes |
| What to do | Sees the versions on the disk, the version the settings come from (D52) and the newest snapshot of the settings and accounts; the start-up is always put back; chooses whether to install this USB stick's version and whether to bring back the settings and accounts | Says whether the stick's version is newer, the same or older than the disk's (going back: settings a newer version changed may need Reset settings); when no version can start, installing the stick's version is needed; bringing back the settings keeps the current ones aside on the disk |
| Repair | Watches the engine's steps; restarts | On failure: what happened, the engine's details and "Try again" (the passphrase is asked again) |

### Engine contract: `asimaos-install`

`asimaos-install`, `asimaos-repair` and `asimaos-rescue-engine` (`engines/`) are three-line starters for one Rust program, `asimaos-engine` (`services/asimaos-engine`): `asimaos-engine install|repair|rescue …` with the options and events below. It lies next to them, on the USB stick (never in the installed `/usr`) and inside Asima Rescue; `ASIMAOS_ENGINE` points the starters at another copy (the end-to-end test).

The GUI runs `asimaos-install DISK --yes --json --encrypt yes|no [--passphrase-stdin]` as root (through `pkexec` in the live session); without `--user` the engine turns the first start's set-up on (D59). `--user NAME --fullname TEXT --password-stdin --hostname NAME --locale … --keymap … --timezone …` still make an account and settings for scripted installs. Secrets go through stdin, one per line (the disk passphrase when encrypting, then the account password), never on the command line or in the environment. Progress comes back as one JSON object per line:

| Event | Fields |
| --- | --- |
| `step` | `id` (check, prepare, write, recovery (encrypted only), finish), `state` (active, done) |
| `progress` | `value` 0–1, `detail` (e.g. "Copying Asima OS · 2.9 of 5.0 GB") |
| `recovery-key` | `key` (shown once, never stored) |
| `log` / `error` / `done` | `message` / `message` / `version` |

The engine writes the language, keyboard (desktop layout plus a console keymap), time zone and computer name (the shipped ones unless given), the account when one is given (factory `passwd`/`group`/`shadow`/`gshadow` plus the user in `wheel`, `subuid`/`subgid` for rootless containers, a private home from `/etc/skel`) or else the set-up's sign-in, into the new system's `/etc` overlay (`@data`) and `@home`, and `/etc/asimaos/install.conf` (version, encrypted, `STARTUP_KEYBOARD=us`). Without encryption the pool is plain Btrfs with the partition label `asimaos_pool`. When the ISO carries `shim/shimx64.efi`, `shim/mmx64.efi` and `shim/asimaos.der`, the ESP gets shim → systemd-boot (as `grubx64.efi`) plus the Asima OS key certificate (D16). `--dry-run` runs every check and simulates the writes (a plain file can stand in for a disk), which lets the GUI be tested end to end without touching a disk.

## Asima Rescue

The repair system on the ESP: a signed UKI that runs entirely in RAM and never mounts the installed `/usr`. Full screen, dark by default, **keyboard-first** (Tab or arrow keys between tools, Enter opens one, Esc goes back), so it works with any keyboard and no mouse. It opens with why it started (e.g. five failed starts) and a grid of tools ordered from gentle to drastic:

| Tool | Does | Needs the pool unlocked |
| --- | --- | --- |
| Start Asima OS again | Restart | no |
| Start the previous version | Boot the other slot once | no |
| Check and repair the disk | File system, both OS versions (signatures, dm-verity), boot files, free space; repair; release the emergency reserve | yes |
| Restore my files | Home folder back to a snapshot; today's files saved as a snapshot first; each person's containers and virtual machine disks (subvolumes of their own) move over untouched | yes |
| Bring back the settings and accounts (D73) | /etc's changes (the overlay's upper folder in @data) back to a snapshot's, with a fresh work folder; today's files and settings saved as a snapshot first; the start-up flags stay | yes |
| Reinstall Asima OS | From a `.aosupd` file on a USB stick (`aosupd install` checks the structure, keys when present and every part before it writes). Signed, unsigned and other builders' keys are accepted after the person confirms (a damaged file or broken key is refused); any version and either flavour, older ones too after a warning (D35); a flavour switch resets settings and removes the old version after the first good start while files stay. Free space like Asima Updater (1.5 × the unpacked size, at least 10 GB; half for the same version) | yes |
| Secure Boot and unlock | Approve the Asima OS key again (one-time code for the blue MOK screen); turn off automatic unlock | only for the TPM part |
| Factory reset | D70: first prove this computer is yours. On an encrypted disk, unlock it in this Rescue session with its passphrase or recovery key; on a plain disk, sign in as an administrator of the installed system so the engine can check that account's password in RAM. Then reset to the current version (D7, D12); the fresh account is chosen here (D10); a new recovery key is shown once | yes for an encrypted disk |
| Erase the whole disk | D70: the same ownership proof first. Then D14: destroy the encryption keys, erase every block (the SSD's own erase command where possible), and type the disk's serial-number ending to confirm the target | only for the ownership proof on a plain disk |

Rescue's boot image is never in the TPM's unlock policy (D43), so the TPM never unlocks the disk here: the passphrase or recovery key always does.

### Engine contract: `asimaos-rescue-engine`

Runs as root inside the rescue system. `status --json` prints one object (product and productId, versions, reason, disk, encrypted/unlocked, Secure Boot, TPM, free space, reserve, `snapshots`, `updateFiles` found on USB sticks, each with its version, unpacked size, `older`, `foreign`, `unsigned`, `flavourChange` and `product`). Every action prints the installer's JSON event lines (`step`, `progress`, `log`, `error`, `done`) plus `code` (key approval) and `recovery-key` (factory reset):

```text
asimaos-rescue-engine unlock --json --secret-stdin
asimaos-rescue-engine check|repair|free-space|start-previous|approve-key|remove-tpm --json
asimaos-rescue-engine restore SNAPSHOT --json
asimaos-rescue-engine restore-settings SNAPSHOT --json     @snapshots/data/STAMP or @snapshots/update/VERSION/data
asimaos-rescue-engine reinstall FILE --json [--foreign FINGERPRINT] [--admin NAME --secrets-stdin]
#   The ownership proof applies on a plain disk (its password is the first stdin line); an
#   encrypted disk is unlocked first. Any version, either flavour, other keys or no keys: the
#   person confirms in the app; damaged files and broken keys are refused.
asimaos-rescue-engine factory-reset --json [--admin NAME] --user NAME --fullname TEXT --secrets-stdin
#   --admin is the ownership proof on a plain disk; its password is the first stdin line.
#   On an encrypted disk, unlock the pool first; then the new account password and disk passphrase follow.
asimaos-rescue-engine wipe --json --serial-tail XXXX [--admin NAME --secrets-stdin]
#   --admin is the ownership proof on a plain disk; its password is the first stdin line.
```

Built in beta 3: the GUI (`apps/asimaos-rescue`) and the engine (`asimaos-rescue-engine`, that is `asimaos-engine rescue`; its factory reset reuses `asimaos-reset`) run inside the Rescue UKI (`builder/stages/55-rescue.sh`), which runs a small system from RAM and draws on the firmware framebuffer (Qt `linuxfb`, software rendering). The QEMU tests start it, also with Secure Boot, and check that the engine finds the disk and its version; since Beta 5, `testbed/boot-test.py --rescue` also unlocks the disk inside it and installs/reinstalls from an update file on a USB drive. The engine reads the start menu with `aosupd boot list --plain`.

**Ownership proof (D70).** The factory reset and whole-disk erase call the same proof before anything
is changed. An encrypted disk must already be unlocked in this Rescue session with its passphrase or
recovery key. A plain disk uses the installed system's own `/etc`: the engine reads the `wheel`
administrators and the selected account's hash from its shadow file, checks the supplied password
with libcrypt, and keeps the password only in RAM. A wrong guess pauses before failing. A system
whose first-start set-up never made an account has no installed administrator to impersonate and
therefore has nothing of asimaos-official's to protect. The serial-number ending remains an additional
target check for an erase; it is not a substitute for the ownership proof.

## Asima Hub

Asima OS's online app, app ID `io.github.asimaos.Hub`, lives in its own repository,
[asimaos/asimaos-hub](https://github.com/asimaos/asimaos-hub), and is **never part of the system image** (D3): it
ships as a Linux AppImage and a Windows installer (D89), so the system apps never go on the
internet (D2). It uses Asima UI (`apps/ui`, copied into its repository). It is the same on every computer (D75): Download (either edition's ISO, after
a PC check), USB stick (a downloaded ISO, or one from elsewhere once its SHA-256 matches the signed
feed), Updates (either edition's update file), What's new and Sources; on Asima OS it opens on
Updates with its own edition. On a computer running the edition shown, it hands a downloaded update
to Asima Updater, which opens the file through the desktop portal and checks it like any other
(Stable 1.12); for another computer the file goes there on a USB stick. It changes nothing on the
computer but the stick it writes (since D69 the app groups and looks are Asima Setup's, so it no
longer talks to Asima App Center). Asima Setup gets it through its built-in App Center engine
(Get Asima Hub on its Start page), never from a fixed address held by the system apps.

## Building and screenshots

```bash
builder/apps-build.sh                                   # build all apps into build/apps/
builder/apps-build.sh screenshots                       # also render every screen, light + dark, into apps/screenshots/ (not in git)
builder/apps-build.sh screenshots asimaos-gaming         # render only one app
build/apps/asimaos-updater/asimaos-updater --demo # any app with sample data (needs a display)
build/apps/asimaos-manager/asimaos-manager --demo --state laptop   # Asima OS Manager on a sample laptop
build/apps/asimaos-rescue/asimaos-rescue --demo   # Asima Rescue on a computer whose start failed
builder/apps-build.sh e2e           # installer end to end (GUI → engine → GUI), dry run, checks the set-up is turned on
builder/apps-build.sh services-test # services: unit tests, then end to end on a private D-Bus bus with a scratch
                            # system tree (signed updates, firewall, face sign-in with sample photos), and
                            # each app running against its service
```

Every screen is checked from rendered screenshots in both colour schemes before it counts as done.

## Lessons from the reference distributions

Studied, not copied:

- **A GUI is a thin client over an engine with a stable, read-only status contract**; privileged actions go through polkit (Shani Cassini over shani-deploy).
- **One owner per setting**; other places report and link (Cassini's read-only pages).
- **Ask for a password only when an action starts**; reading status never needs one.
- **Warn before actions that break other things**, e.g. firmware updates changing TPM measurements.
- **Safety invariants for system tools:** write boot entries to a temp file and rename atomically; verify before replacing; fail closed when verification fails (shani-deploy).
- **Installers ask about TPM and Secure Boot as their own steps** (GNOME os-installer as used by Shani OS).
- **Boot blessing can wait for a full desktop session** (KDE Linux) or only for a healthy login screen (Asima OS's choice, so unattended reboots get blessed).
- **Boot counting on hard failures (proven):** shani-deploy notes that `+3-0` boot counting may not fall back automatically on a hard failure with systemd 261 (systemd issue 40405). Asima OS relies on that fallback, and the VM tests proved it with two slots: a broken login screen, a kernel crash and a total freeze all fell back.
