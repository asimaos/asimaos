# Updates

Every Asima OS update is the whole system in one signed file (`.aosupd`, about 3 GB). Installing it
never touches your files, apps or settings, and the version you had stays as the backup.

## Getting a new version

1. **Asima Hub** tells you when a new version is out and downloads it (get it once from Asima
   Manager → Home → Get Asima Hub). You can also download the file from the Asima OS website,
   or bring it on a USB stick.
2. Open the file (double-click it, or Asima Updater → Choose a file). **Asima Updater** checks the
   signature, that it's newer and that there is room, then installs it in the background.
3. **Restart.** The start menu shows both versions; the new one starts.

## If something goes wrong

- **It doesn't start**: after five failed starts the computer starts the backup by itself. The
  start menu doesn't change: Asima Maintenance → Versions says what happened and offers **Try it
  again** or **Keep this one**. Switching the computer off while it asks for the disk passphrase
  doesn't count as a failed start.
- **The desktop keeps failing** after the login screen: Asima Maintenance opens by itself on its
  Versions page and offers going back to the backup.
- **You just prefer the old one**: Asima Updater → Versions → Make it the current version, or
  "Start it once" to try it first.

## Tips

- Updates need about 10 GB free. Asima Maintenance → Overview shows the space.
- An update file has an end date (about four months). After it, download a current one.
- Updates jump straight to the newest version from any earlier version, however old: no need to
  install every version in between, and a change of the project's key doesn't stop them. Asima
  Rescue (Reinstall Asima OS) and "Repair an installed Asima OS" on the USB stick install a version
  too; both keep your files, apps and settings.
