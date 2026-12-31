# When Asima OS doesn't start

Asima OS keeps a way back from almost everything, and most of it works by itself. Go down this page
from the top: each step changes more than the one before.

## It goes back by itself

A new version counts as good only once it has started properly: the system's health checks pass
and the login screen stays up. Until then, it is on trial:

- **A new version that fails five starts in a row** is replaced by the backup, which starts by
  itself. Asima OS Manager → Versions then says what happened, and offers **Try it again** or
  **Keep this one**.
- **A start that hangs** restarts after 15 minutes, and counts as a failed try.
- **The desktop keeps failing after you sign in**: Asima OS Manager opens on its Versions page and
  offers to go back to the backup.

Switching the computer off while it asks for the disk's passphrase doesn't count as a failed start.

## Choose another version in the start menu

The start menu is hidden. **Hold Space while the computer starts** to see it:

| Entry | What it starts |
| --- | --- |
| Asima OS (current) | The version in use |
| Asima OS (backup) | The version before it: your files, apps and settings are the same |
| Asima Rescue | The repair system ([Asima Rescue](rescue.md)) |

Starting the backup from here is for this one start. To keep it, choose Asima OS Manager →
Versions → **Make it the current version**.

## Messages you may see

| Message | What it means | What to do |
| --- | --- | --- |
| A blue screen, "Perform MOK management" | Secure Boot asks you to approve the Asima OS key | [The blue screen](approve-the-key.md) |
| "Security violation" or "Verification failed" | Secure Boot doesn't trust the key yet | [The blue screen](approve-the-key.md), "If Secure Boot refuses" |
| The passphrase is asked although the TPM chip used to open the disk | The chip refused: Secure Boot or the firmware's keys changed | Type the passphrase or the recovery key; set automatic unlock up again ([encryption](encryption.md)) |
| The computer starts another system, or says "No bootable device" | The firmware lost the start-up entry (often after a firmware update) | The firmware's start menu (F12, F11, F8 or Esc) → the disk with Asima OS; or the USB stick's repair, below |

## Asima Rescue

When neither version starts, **Asima Rescue** (in the start menu) repairs Asima OS without starting
it: it checks the disk, restores files from a snapshot, brings back the settings, reinstalls the
system, all keeping your files. See [Asima Rescue](rescue.md).

## The USB stick

When even the start menu doesn't appear, start the Asima OS USB stick, open **Install Asima OS** and
choose **Repair an installed Asima OS**. It puts back the start-up and keeps your files.

## Asking for help

If none of this works, see [Getting help and reporting a problem](report-a-problem.md): the
problem report says what went wrong, and people can help.
