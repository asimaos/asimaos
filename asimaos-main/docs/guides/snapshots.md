# Snapshots

A snapshot is a picture of your files and the system's settings at one moment, kept on the disk.
Taking one is instant and costs almost no space at first: only what changes afterwards takes room.

| Snapshot | When | Kept |
| --- | --- | --- |
| Regular | Daily, weekly or monthly, as you choose (or off) | The newest 14 |
| Before each update | Before Asima Updater writes anything | The last two updates' |
| By hand | Asima OS Manager → Snapshots → Snapshot now | Until you delete it |

## Getting a file or a folder back

Asima OS Manager → **Snapshots**: next to the snapshot you want, choose **Files…** or
**Folder…**, then pick what to bring back in the file dialog. It is copied back to where it was.
What is there now stays; the copy's name says the snapshot's date, so nothing is overwritten.

You can also look through a snapshot in the file manager (**Open in…**) and copy what you need.

## Getting everything back

From [Asima Rescue](rescue.md), when Asima OS doesn't start or something went badly wrong:

- **Restore my files**: your home folder back to a snapshot. Today's files are kept in a snapshot
  first, so even this can be undone.
- **Bring back the settings and accounts**: the system's settings and the accounts as they were in
  a snapshot (for a forgotten password change, or settings that broke the start-up). Today's are
  kept aside first.

## Making room

Asima OS Manager → Snapshots → **Clean up…** deletes all but the newest snapshot of your files
and the one from before the newest update, and frees the space they held. A single snapshot can be
deleted too (**Delete**).

## Snapshots are not a backup

Snapshots live on the same disk, so they don't help when the disk itself fails, or the computer is
lost, and a factory reset deletes them. Keep a copy of what matters on another drive or online. **Pika Backup** (Setup Asima →
Maintenance) makes encrypted backups to a drive or a server, on a schedule.
