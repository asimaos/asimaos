# Choose a flavour

Asima OS comes in two flavours. Each is its own product and repository, with its own apps,
services, builder and test tree; they share the same base and kernel and differ in the desktop and
in what each is tuned for (D77, D90).

| | Asima OS (KDE) | Asima OS Cosmic |
| --- | --- | --- |
| Desktop | KDE Plasma: full-featured, and you can change nearly everything | COSMIC: calm and simple, designed as one whole |
| Linux kernel | Arch's `linux` with `nvidia-open` | The same kernel as Asima OS (KDE) (`linux`, `nvidia-open`) |
| Code | Its own Qt/QML apps and Rust services ([asimaos-kde](https://github.com/asimaos/asimaos-kde)) | All its OS apps are Rust (`apps-rust/`), its own tree and repository ([asimaos-cosmic](https://github.com/asimaos/asimaos-cosmic)) |
| Good for | People who want the newest features and hardware support, gamers with new hardware | People who want COSMIC and a Rust-first system |
| Where to get it | The website's Download page, with its current version, or Asima Hub | The same |

## What is the same

Both flavours are the same system underneath:

- the read-only system image, updates as whole versions, two versions in the start menu and the
  automatic fallback ([how Asima OS works](how-it-works.md));
- Secure Boot, the encrypted disk, the TPM chip, the recovery key, the disk guard and Asima Shield;
- the Asima OS apps: Asima OS Manager, Asima Setup, Asima App Center, Asima Updater, Asima Gaming,
  Asima Rescue, Initial Setup and the installer;
- every kind of app: Flatpak, Snap, AppImage, Android, Windows programs and developer tools;
- gaming with game mode, controllers and handhelds; containers and virtual machines;
- the shared Secure Boot, TPM and feed keys; each flavour signs its updates with its own release key.

## What differs

| | Asima OS (KDE) | Asima OS Cosmic |
| --- | --- | --- |
| The look | Plasma's standard look; Asima Setup's Design area offers three Asima UI looks | COSMIC's own design, set in COSMIC Settings |
| Unlocking the screen with your face or a finger | Face and Fingerprint buttons on the lock screen | Press Enter at the password question |
| Approving administrator tasks | The Asima OS password dialog, with Face and Fingerprint buttons | COSMIC's password dialog: the password only |
| Software store next to Asima App Center | KDE Discover | COSMIC Store |

## Can I switch later?

An update installs only on its own flavour, so switching means installing the other flavour.
Keep your files on another drive (or in a backup) first: installing erases the disk you choose.
Your apps' settings and data are in your home folder (Flatpak apps keep theirs in `~/.var/app`), so
with the home folder copied over, the apps you install again find their settings.
