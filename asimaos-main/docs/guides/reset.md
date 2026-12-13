# Reset settings or start fresh

Three ways back, from a small one to a complete one.

| | What goes back | What stays | Where |
| --- | --- | --- | --- |
| **One changed system file** | That file, to the version's default | Everything else | Asima OS Manager → System changes |
| **Reset settings** | The system's settings and your desktop's and apps' settings, to the defaults | Your files, apps, accounts and the essentials below | Asima OS Manager → System changes |
| **Factory reset** | Everything: a fresh installation of the current version | Only the system itself | Asima OS Manager → Reset, or Asima Rescue |

All three happen at the next start, never under a running system.

## System changes

Asima OS Manager → **System changes** lists every system settings file that differs from the
version's defaults, changed, added or removed, with the differences shown line by line. One file
can be put back by itself.

## Reset settings

For a desktop that behaves strangely, or settings you can't find your way back from. After you
confirm, the computer restarts:

- the system's settings go back to the defaults, **keeping** the accounts, the computer's name,
  the language, keyboard and time zone, the networks you joined, added certificates and your
  virtual machines;
- your desktop's and its apps' settings are moved aside to
  `~/.local/share/asimaos/old-settings/` (nothing is deleted), so the desktop starts as new;
  on Asima OS Cosmic LTS, COSMIC's settings, keeping your keyboard layout.

Your files and your Flatpak apps with their data are never touched. A copy of the system's old
settings is kept too: the newest three resets' are kept.

## Factory reset

Asima OS starts fresh, as if just installed, at the current version. **Everything else is deleted:
your files, the accounts, apps, snapshots.** Copy what you want to keep to another drive first.

In Asima OS Manager → **Reset**:

1. On an encrypted disk, choose the fresh system's disk passphrase (your current one approves it).
2. Note the new recovery key: it is shown once.
3. Type `RESET`. The computer restarts, and the reset runs at the start.

At the end, the first start's set-up asks for a language, a keyboard, a time zone, the computer's
name and a new account, as after installing.

From Asima Rescue the factory reset asks for proof that the computer is yours first: the disk's
passphrase or recovery key, or, without encryption, an administrator's password.
