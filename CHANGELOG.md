# Changelog

Versions are `YYYY.MM.N` (year, month, build number in the month) from 2027 (D81). The migration build after `2026.12.20.1` is `2027.01.02`: the public three-part version for apps and release labels, with a four-part boot/update identity (`2027.01.02.1`) only in the update file and boot entries so the installed updater accepts it. From `2027.01.03` every version is three-part everywhere (D85). What works today and every test result: [docs/status.md](docs/status.md).

## 2027.01.03 (in source; not built yet)

- **Three-part versions everywhere (D85):** apps, boot entries, slots, update manifest and file
  names use `YYYY.MM.N`; the earlier `2027.01.02.1` four-part compatibility identity is dropped.
  `MIN_FROM` is `2027.01.02` (older builds update to `2027.01.02` first, or use Rescue/USB repair).
- **Cosmic identity:** Cosmic's canonical product id becomes `asimaos-cosmic` (file names,
  os-release, release facts, feed and website) with the manifest name **Asima OS Cosmic**. The
  `2027.01.03` signed manifest carries the canonical `PRODUCT_ID=asimaos-cosmic` (D88); the new
  Updater and Rescue normalise the earlier `asimaos-lts` id as the same flavour. `2027.01.03` is a
  testing update, `2027.01.04` fixes bugs if any, and `2027.01.05` is the public release.
- **Disk guard kernel layer (D86):** user sessions (desktop, terminal, `sudo`/`pkexec` children,
  `systemd --user` units) can read block devices but cannot open them for writing, enforced by a
  systemd cgroup device policy on user slices; the live installer overrides it for its RAM session.
  `check-kernel` checks `CONFIG_CGROUP_BPF` and `CONFIG_CGROUP_DEVICE`; the boot test checks the
  write refusal.
- **Scope (D85/D87):** Main stays KDE/Qt; Cosmic's Rust port is staged; Asima Hub is left at
  `1.12.2`; the base keeps its current driver set and the signed device-support extension catalogue
  is next work.

## 2026.12.20.1 (Stable 1.12 for Asima OS; Stable 1.12.1 for Cosmic LTS)

- **Fewer apps, each doing more (D69).** Asima Maintenance and Asima Manager are one app, **Asima
  OS Manager**: status, health, versions, snapshots, system changes, power and battery, display,
  hardware, disk use, security, sign-in, Shield, ports and reset. **Asima Setup** replaces Asima Dev
  and opens after sign-in: apps by kind (gaming, development, AI, office, kids; Steam among them),
  developer tools, ready-made containers and virtual machines, Windows programs (Faugus Launcher,
  with Proton) and Android apps, three looks for the desktop (Asima UI General, Pro and Gamer, each
  undone in one step, D74), and maintenance apps suggested for this computer. Asima App Center only
  installs and removes, with Cancel, and lists its apps by kind under slim bars. The system's own
  backup is gone: Pika Backup does it, from Asima Setup.
- **The disk guard (D73).** The running system never changes its own disk, its start-up or its
  sign-in: commands that would are refused, with where to do it instead; erasing another disk asks
  for a typed `ERASE`. There is no off switch, and Asima OS's own updates and apps are never in its
  way. Disk keys (TPM, passphrase, recovery key) now change at the next start, in the start-up
  image, and Asima OS Manager says what was done.
- **Face and fingerprint (D72).** Never right after a restart: the password comes first, once. The
  lock screen's Face and Fingerprint buttons show only for what the person set up.
- **Asima Rescue.** "Bring back the settings and accounts" from a snapshot; the factory reset and
  erasing the disk ask for proof first (D70); passphrases with spaces, the start-up keyboard
  layout, the factory reset and restoring files with nested folders work.
- **Asima Hub is the same on every computer (D75):** Download (either edition), USB stick (also an
  ISO from elsewhere, once it matches the signed list) and Updates (for this computer or another
  one), released separately as 1.12.1.
- **Asima OS Cosmic LTS**, the second edition (D71): COSMIC and Linux's long-term kernel, built on
  Arch by the same builder; Stable 1.12.1.
- **The shim is pinned** to Fedora's 16.1-7, signed with both Microsoft certificates (2011 and
  2023); a newer one is a decision. The face service's ONNX library is tract 0.23.
- **The guides** are rewritten and grow to 24, in five sections, for both editions.
- **Security: root is locked again.** Up to 2026.12.02.1, the system's settings every installation
  and factory reset start from gave root the builds' test password (`asimaos`), so on a computer
  set up with the installer's first-start set-up, or after a factory reset, anyone at the keyboard,
  or any program run by a signed-in person, could become root with it. The image now ships root
  locked (the administrator is the account made at the first start, as intended), and the next
  update locks root on computers that still have that password or none; a root password someone
  set on purpose is left alone. Until then, `sudo usermod -p '!*' root` locks it by hand.

## 2026.12.02.1 (Stable 1.12)

The first stable release. The builds between Beta 12 and it were internal test builds.

- Hardware: HP, older Canon and Epson printers (HPLIP, Gutenprint); USB scanners for scanning
  apps from Flathub (SANE's device rules); rotation and light sensors; SIM-card laptops and USB
  modems (ModemManager); smart cards and card readers; network shares in Dolphin (NFS, Windows);
  browsing a phone's files with KDE Connect (sshfs); the Wi-Fi follows the rules of the time
  zone's country; device rules for OpenRGB and Solaar (their apps stay on Flathub); AMD processors'
  power readings (zenergy) and the AYN Loki handhelds' fans and lights; GPD, AYANEO and MSI Claw
  handhelds through the kernel's own drivers.
- Settings: the NVIDIA chip of a laptop powers down when unused (Turing too); the sound chip saves
  power only on battery, so no pops on mains power; USB sticks get a small write cache (real copy
  progress, safe to unplug sooner); a shutdown no longer waits 90 s for a service that won't stop
  (Asima OS's own long jobs keep their own time); IPv6 privacy addresses; no PC-speaker beep;
  Framework laptops' battery charge limit.
- Apps: every app has an About page (the app's version, which is the release's number, and this
  computer's Asima OS version); Asima Maintenance lists each extra Secure Boot key once, with how
  often it was approved, and keeps the start-up program's own certificates out of removal; its
  health page marks failed starts and crashes that are fixed since, and can clear the old ones;
  Asima Manager leaves the battery charge limit to System Settings (Power Management) and opens it
  there; game mode starts from "Switch to game mode" in Asima Gaming, shown only when
  Steam is installed, and is no longer on the login screen; Asima App Center shows real progress
  and keeps working after its window is closed, with its progress in the notification area.
- Versions and failed starts: the versions in the start menu moved from Asima Updater to Asima
  Maintenance (Asima Updater keeps only updates). A new version gets five tries instead of three;
  when it doesn't finish starting, the backup starts by itself but the start menu no longer
  reorders itself: Asima Maintenance says what happened and offers "Try it again" or "Keep this
  one". Turning the computer off while the start-up passphrase is asked no longer counts as a
  failed start. Asima Rescue can start the other version once or from now on. Asima Hub opens a
  downloaded update in Asima Updater.
- Asima App Center: the search stays at the top, the categories are in the side panel and the apps
  are cards in two columns, each naming its kind; a Sources page (each kind's catalogue on or off,
  Flatpak sources added and removed); a kind is set up before its first app; AppImages update from
  their own update information, can keep the previous file and can be terminal commands; files can
  be dropped on the window; "Free up space". Asima Dev: a Developer tools page (Python, Node.js,
  Rust, Go, Conda) and "Free up space" for unused container images. Asima Updater: power and running games or virtual machines are checked before an
  update. The terminal says where a missing command can come from.
- First start: after every installation and factory reset Asima OS starts with its set-up, which
  asks for the language, keyboard, time zone, computer name and account. The installer asks only
  for the disk and its encryption; the disk passphrase is made and typed with the keyboard chosen
  for it there (US, or any layout printed on real keyboards), at every start. A factory reset asks
  only for the new disk passphrase and keeps that keyboard. KDE's Welcome Center no longer opens.
  The lock screen shows the Asima OS mark; the face also signs in right after a restart (a switch
  in Asima Manager).
- Face and controllers: the lock screen shows its Face button (and Fingerprint) as Asima Manager's
  "Unlocking the screen" says; setting up a face shows the camera live; wired Xbox One-type
  controllers the usual driver doesn't know get xone's wired driver, and Asima Gaming shows each
  controller's driver.
- Updates: every update file carries every part Asima OS installs from the USB stick (the system,
  the boot loader, the shim, Asima Rescue and the Secure Boot certificate); a part that hasn't
  changed is skipped.
- More in every app. **Asima Manager:** the battery's health over the months; fan curves and water
  coolers with CoolerControl. **Asima Maintenance:** each disk's health over time with a warning
  before it fails; how long the last start took and what slowed it; when maintenance runs (any
  time, at night or in the evening) and backups only on the charger; files or a folder back from a
  snapshot; Asima Rescue on a USB stick; the start menu hidden unless a key is held (or shown at
  every start). **Asima Gaming:** a Games page (Steam and Heroic games by size, on which disk) with
  per-game profiles (power mode and scheduler while the game runs); in game mode, USB drives and SD
  cards open by themselves and the power button opens Steam's power menu. **Asima Dev:** ready-made
  containers (Python and data, web, C and C++, Rust, Go, Java); snapshots of virtual machines; a
  Ports page. **Asima App Center:** an app's details page (description, screenshots, licence,
  sizes, permissions, ratings) and a history of its changes. **Asima Updater** only chooses an
  update file and installs it (what's new is in Asima Hub); Asima Maintenance shares an update with
  other Asima OS computers on the same network, or gets one from them.
- Updates and keys: update files no longer expire; a change of Asima OS's release key never stops
  a computer from updating, however old it is; Asima Rescue installs a version someone else built
  and signed with their own key, once you confirm that key; keys known to be broken are refused.
- Hardware and system: Brother and Samsung/Xerox laser printers (brlaser, splix); a TV remote
  controls the computer over HDMI-CEC where the connection has it; hard disks use the BFQ
  scheduler; TCP BBR for downloads.
- Removed: "Start Asima OS first" in Asima Maintenance: the computer's own start order is the
  firmware's setting.
- After asimaos-official's test of 1.12 (2 December): Asima App Center keeps the running change's progress
  in view, shows the queue on Installed and Updates, waits for an app asked for once, says
  "Installing…" or "Removing…" on its buttons, and can try a source of your own first; the start
  menu's Current, Backup and Asima Rescue go in the order you choose in Asima Maintenance (the one
  on top starts by itself; after an update the new version goes first until it has started once);
  Asima Maintenance and Asima Manager get Asima Hub through App Center (no fixed web address in
  them or on any About page); the set-up and game mode no longer show on the login screen; KDE's
  Welcome Center isn't installed; Asima Gaming calls Feral GameMode "game boost" and leaves
  MangoHud's overlay to GOverlay; the benchmark is gone; what KDE or another app already does is
  opened there instead of shown again (the battery's charge over the day, night light, the lid and
  the power button, the radios, sensors, printers and scanners, the camera and the microphone,
  which program keeps the processor busy, Wake-on-LAN, gaming mice, virtual surround sound, a
  game's frame limit and Steam Input layouts); the face set-up names each direction; Asima Dev
  opens Virtual Machine Manager on the same machines; the Python tools and Conda set up again.
- Snapshots can be cleaned up: in Asima Maintenance → Snapshots & Backup, **Clean up** deletes all
  but the newest snapshot of your files, and each snapshot has **Delete**. The one taken before the
  newest update always stays, because going back after a failed start needs it. In the terminal:
  `asimaos snapshots delete ID` and `asimaos snapshots clean`.
- Asima Rescue lists the snapshots of your files, newest first, and puts one back; today's files
  are kept as an ordinary snapshot first, so Asima Maintenance can bring single files back from it.
- The disk guard covers more: `shred`, `nvme format`/`sanitize`, `hdparm`'s erase commands, `gdisk`
  and the other formatting tools; `rm -r` of a person's whole home folder or of Asima OS's own
  folders; and `chmod -R`, `chown -R`, `chgrp -R` of the system's folders. Each refusal, stop and
  go-ahead is noted in the journal (`journalctl -t asimaos-guard`).
- The `asimaos` command: `asimaos version`, `asimaos status --json` for scripts, the `open` zone
  for `asimaos shield` (asked first), a usage line for each command, and Tab completion.
- Asima App Center does two jobs for Asima Hub, each after asking you: it installs the apps you
  ticked in the Hub's app groups, and it applies the Hub's new look for the desktop ("Reinvent
  Asima OS UI": a KDE global theme and its parts, KWin scripts and a few settings, into your home
  folder only) or puts your earlier look back. Its session service starts when the Hub asks.
  Reset settings also forgets the look Asima Hub applied.
- Fixed: "Set up Secure Boot" in Asima Maintenance answered "unknown method" since the rename.

## 2026.11.25.1 (Beta 12)

The first public release, on SourceForge and the Internet Archive: the image-based system with
two versions in the start menu, updates as one signed file, Secure Boot and TPM unlock, Asima
Rescue, snapshots and backups, and the Asima OS apps (Updater, Maintenance, Manager, Gaming, Dev,
App Center). What it does and how it was tested: [docs/status.md](docs/status.md).
