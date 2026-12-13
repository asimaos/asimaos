# Disk encryption and the TPM chip

When the disk is encrypted (the installer's default), everything on it is unreadable without its
key: a lost or stolen computer gives away nothing. Three things can open it:

| | What it is | When it is used |
| --- | --- | --- |
| **The passphrase** | The one you chose when installing | At every start, unless the TPM chip opens the disk |
| **The TPM chip** | A security chip in most computers of recent years | At every start, by itself or after a short PIN, only for a genuine Asima OS |
| **The recovery key** | Eight groups of eight letters, made when installing | When the others can't: [the recovery key](recovery-key.md) |

## Letting the TPM chip open the disk

Asima OS Manager → **Security** → **Automatic unlock**. Choose one of:

- **By itself** (recommended): the computer starts without asking. The chip opens the disk only for
  an Asima OS start-up signed by its builders, with Secure Boot as it was: started another way, or
  from another system, the chip refuses, and the passphrase is asked.
- **With a PIN**: you type a short PIN instead of the passphrase. After too many wrong PINs, the
  chip waits before it lets you try again; the passphrase and the recovery key still work.

Asima Rescue never gets the disk from the chip: it always asks for the passphrase or the recovery
key.

## Changes happen at the next start

The running system never changes its own disk's keys. When you set up the TPM chip, change the
passphrase or make a new recovery key, Asima OS Manager checks everything it can now, and the
change itself happens at the **next start**, before the system is unlocked. Until then the old keys
keep working, and the change can still be called off. After the start, Asima OS Manager says what
was done.

- **Change the passphrase**: Security → Change the disk passphrase. The new one replaces the old.
- **A new recovery key**: Security → Recovery key. It is shown once, when you make it; write it
  down. The old one works until the next start, then stops.
- **Turn automatic unlock off**: Security; the passphrase is asked again from the next start.

## When the chip refuses

The chip refuses when the start-up changed in a way it can't vouch for: Secure Boot switched off,
the firmware's security settings or keys changed, or the chip was cleared. Type the passphrase (or
the recovery key), then set up automatic unlock again in Asima OS Manager → Security.

Asima OS updates keep automatic unlock working: every version is signed by the same builders, and
the chip's rules are brought up to date with each update.

## Without encryption

An unencrypted disk starts without asking, but anyone with the computer can read it. Encryption is
chosen when installing; turning it on later means installing again.
