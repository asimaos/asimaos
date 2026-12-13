# How Asima OS works

Asima OS is a free Linux operating system for everyday use, gaming and development. It looks and
feels like a familiar desktop; underneath, it is built around one idea: **you install it once, and
it keeps working.**

## The system is one image that nothing changes

Many systems are updated package by package, which lets each part change on its own and has served
Linux well for decades. Asima OS takes the other well-known approach, as image-based systems such as
Fedora's Atomic desktops and SteamOS do: it keeps the whole system in **one read-only image**. While it runs, nothing can change it:
not an update, not an app, not a mistake in a terminal. The image is also checked block by block
as it is read, so a damaged or altered system is noticed instead of used.

What does change lives apart from the image:

| What | Where | Changed by |
| --- | --- | --- |
| The system | A read-only image, checked while it runs | Only an update, which brings a whole new image |
| The system's settings | A layer over the image's defaults | You and your apps; Reset settings puts the defaults back |
| Your files, apps and their settings | Your home folder and the apps' own areas | You |

## Updates are a whole new version

An update is **one signed file** with the complete new system. Asima Updater checks the signature
first, then installs the new version **next to** the one you are using. Your files, apps and
settings are not touched, and nothing changes until you restart.

The start menu keeps **two versions**: the new one and the one before it, as the backup. If the new
version can't start, the computer goes back to the backup by itself after five tries. You can also
go back by hand at any time. See [Updates](updates.md).

## Apps are added next to the system

Because the system can't change, apps don't go into it. They are added next to it, each in its own
place, from where they also update: Flatpak apps from Flathub, Snaps, AppImages, Android apps,
Windows programs, and developer tools from Nix, Homebrew, Python, Node.js, Rust, Go and Conda.
**Asima App Center** finds and installs all of them in one window. Removing an app removes all of
it, and no app can break the system. See [Installing apps](apps.md).

## Safe from the first start

- **Secure Boot**: everything that starts the computer is signed, so nothing else can sneak in
  before the system.
- **An encrypted disk**, unless you choose otherwise: without the passphrase, nobody can read it.
  A **TPM chip** can unlock it for you, only when the computer starts a genuine Asima OS.
- **A recovery key**, made when you install, for when the passphrase doesn't work.
- **A disk guard**: the running system never changes its own disk; commands that would are refused.
- **Asima Shield**, the firewall, with a zone for each network you join.

## A way back from anything

| When | What helps |
| --- | --- |
| A new version doesn't start | The backup version starts by itself |
| You don't like a new version | Go back to the previous one in Asima OS Manager |
| You deleted or broke something in your files or settings | Snapshots bring them back |
| Asima OS won't start at all | Asima Rescue, a repair system in the start menu |
| Even the start menu is gone | The USB stick repairs the start-up |

## Two editions

**Asima OS** has KDE Plasma and the newest Linux kernel. **Asima OS Cosmic LTS** has the COSMIC
desktop and Linux's long-term kernel, with fewer, slower changes. Both are the same system
underneath, with the same apps and the same protection. See [Choose an edition](editions.md).

## The Asima OS apps

| App | What it looks after |
| --- | --- |
| Asima OS Manager | The system and this computer: status, health, versions, snapshots, power and battery, display, hardware, disk use, security, sign-in, the firewall, reset |
| Setup Asima | Bringing things in from outside: apps by kind, the look of the desktop, developer set-ups, Windows and Android apps, maintenance tools |
| Asima App Center | Installing and removing software of every kind |
| Asima Updater | Installing an update file |
| Asima Gaming | Games: power and CPU scheduler, game mode, controllers, handhelds |
| Asima Rescue | Repairs, without starting Asima OS |
| Asima Hub | Optional, on any computer: download Asima OS, write the USB stick, download updates |

Asima OS has no telemetry. The system never looks for its own updates online: Asima App Center
goes online for apps (finding them, and checking for their updates every few hours), Setup Asima
when you ask it for an app or a look, and Asima Hub, which you install only if you want it, for new
versions of Asima OS.
