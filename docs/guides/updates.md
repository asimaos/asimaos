# Updates

Every Asima OS update is **the whole system in one signed file** (`.aosupd`, about 3 GB). It installs
next to the version you are using, never touches your files, apps or settings, and the version you
had stays in the start menu as the backup.

Apps update separately, in Asima App Center ([apps](apps.md)).

## Getting a new version

1. **Get the update file.** Asima Hub tells you when a new version is out and downloads it (get
   it once from Asima Setup → Start → Get Asima Hub). You can also download the file from the
   website, bring it on a USB stick, or get it from another Asima OS computer on your network
   ([without internet](offline-updates.md)).
2. **Open it.** Double-click the file, or open Asima Updater and choose it. **Asima Updater**
   checks the file's structure and every part (and its key, when it has one), shows what it is,
   and asks you to confirm before installing; a downgrade or a switch to the other flavour is
   allowed. It checks that there is room, then installs it in the background while you keep
   working.
3. **Restart.** The new version starts; the one before it is now the backup.

Before writing anything, Asima Updater takes a **snapshot** of your files and settings (the last
two updates' are kept). An update that is cut off, even by a power cut, leaves nothing half-done:
the version you had keeps starting.

## How far back an update reaches

Any version updates straight to the newest, however old: there is no need to install the versions
in between. Each update carries every step the versions before it needed.

## The start menu

The start menu has three entries: **Asima OS (current)**, **Asima OS (backup)** and **Asima Rescue**.
It stays hidden and starts the current version straight away; **hold Space while the computer
starts** to see it. Asima OS Manager → Versions can show it at every start instead, and change the
order of the entries.

## Going back

- **You just prefer the old version**: Asima OS Manager → Versions → **Make it the current
  version**. Or **Start it once**, to compare first.
- **The new version doesn't start**: after five failed starts, the computer starts the backup by
  itself. Asima OS Manager → Versions then says what happened and offers **Try it again** or
  **Keep this one**. Switching the computer off while it asks for the disk passphrase doesn't
  count as a failed start.
- **The desktop keeps failing** after you sign in: Asima OS Manager opens by itself on its
  Versions page and offers to go back.

More in [When Asima OS doesn't start](wont-start.md).

## Tips

- Updates need about 10 GB free; Asima OS Manager → Status shows the space.
- Asima Updater also says when a laptop's battery is low, or a game or a virtual machine is
  running, before it starts.
- **Test versions** come before stable ones: switch them on in Asima Hub → Updates if you want to
  help find problems ([testing updates](test-updates.md)).
- Reinstalling the version you have, from its own file, is in Asima Updater too: it is a fresh copy
  of the system, and keeps your files.
