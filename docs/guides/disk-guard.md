# The disk guard

**The running Asima OS never changes its own disk.** Your files, settings and apps change freely;
the disk's partitions, file systems, encryption keys, the system's images and the start-up don't.
They change only when the system isn't running from them: in Asima Rescue, from the USB stick, or
in the start-up phase at the next start.

So a command that would change them, typed by you or run by a program, is refused, with a message
like this:

```text
  ── Asima OS disk guard: refused ──
  wipefs would erase the signatures on /dev/nvme0n1p2, part of this computer's Asima OS disk.
  The running system never changes its own disk, its start-up or its sign-in.
  Use Asima Rescue (in the start menu: hold Space while the computer starts) or the Asima OS USB stick.
  Nothing was changed.
```

## What it refuses

| Area | For example |
| --- | --- |
| The Asima OS disk | Partitioning, formatting, wiping or writing over it (`fdisk`, `mkfs`, `wipefs`, `dd`, `nvme format`, `hdparm` erase, `badblocks -w`) |
| Its encryption keys | `cryptsetup` and `systemd-cryptenroll` changes; keys are changed in Asima OS Manager → Security, at the next start |
| Its file systems and the system's areas | Deleting or moving the system's own folders, `btrfs` changes to the system's areas, unmounting them |
| The start-up | Changing the boot partition (`bootctl`), the start menu's fallback, Secure Boot's keys (`mokutil`), the services the computer starts with |
| Signing in | Removing, locking or demoting the last administrator; changing who may read the files signing in depends on |

Read-only uses of the same tools are fine: `fdisk -l`, `cryptsetup status`, `btrfs filesystem
usage` and the like never ask.

## Other disks

A USB stick or a second disk can be partitioned, formatted and written as usual. Before a command
erases a whole disk, the guard says which disk it is and asks you to type `ERASE`; anything else
stops it, and nothing changes.

## What it never stands in the way of

Asima OS's own updates and apps: Asima Updater, Asima OS Manager, Asima App Center and the rest do
their work through the system's own services, which the guard leaves alone.

The kernel also applies a device policy to every person's session (desktop apps, terminals and
their administrator commands): the system disk can be read, never opened for writing. This holds
even when a program calls `/usr/bin` directly instead of the guard's front, and for Asima OS's own
services and the live installer the policy is deliberately lifted only where they need to write.

## Doing disk work anyway

- **Encryption keys, the TPM, the passphrase, the recovery key**: Asima OS Manager → Security; the
  change happens at the next start ([how](encryption.md)).
- **Checking and repairing the disk, reinstalling, resetting, erasing**: Asima Rescue
  ([how](rescue.md)).
- **Anything else on the disk**: start the Asima OS USB stick; its live system can change the
  disk, because Asima OS isn't running from it there.

There is no switch to turn the guard off: a protection that a program can switch off protects
nothing. Every refusal is written to the system's journal. The limits are documented in the
architecture: Asima OS's own system services and a deliberately started system service stay inside
the trusted root/system boundary, and privileged character-device pass-through nodes are not
restricted by the user-session policy.
