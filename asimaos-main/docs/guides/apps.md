# Installing apps

On Asima OS, apps are added **next to** the system, never into it: the system itself is a read-only
image ([why](how-it-works.md)). That keeps every app easy to remove, and no app can break the
system. **Asima App Center** finds and installs software of every kind in one window.

## Asima App Center

Search at the top looks through every kind of software at once. The side panel has Explore, the
categories (Games, Graphics & photos, Audio & video, Office, Internet & chat, Development,
Education & science, System & tools), and then:

- **Installed**: everything installed, kind by kind, with a history of App Center's changes.
- **Updates**: what can be updated, and **Update all**. App Center also looks a few minutes after
  you sign in and then every six hours, and says so in a notification.
- **Sources**: each kind's catalogue on or off, and the online addresses App Center uses.

Each app's card names its kind (Flatpak, Snap…). **Details** shows its description, screenshots,
licence, size, ratings and, for a Flatpak app, its permissions in plain words. Installs and
removals run one after another; closing the window doesn't stop them.

## The kinds of software

| Kind | Where it comes from | Good for |
| --- | --- | --- |
| **Flatpak** | Flathub | Most desktop apps: the first choice |
| **Snap** | The Snap Store | Apps published only there |
| **AppImage** | AppImageHub and the apps' own GitHub releases | Single-file apps; they go to `~/Applications` |
| **Android** | F-Droid, in Waydroid | Android apps (set up once in Setup Asima) |
| **Windows** | An `.exe` or `.msi` you have | Windows programs, run with Proton in Faugus Launcher (set up once in Setup Asima) |
| **Nix** | Nixpkgs | Command-line tools, in your home folder |
| **Homebrew** | Homebrew | Command-line tools |
| **Containers** | Any distribution, in Distrobox | Programs packaged only for another distribution |
| **Python, Node.js, Rust, Go, Conda** | PyPI, npm, crates.io, Go modules, conda-forge | Developer tools (set up once in Setup Asima → Developer tools) |

A kind that needs setting up is set up the first time you install one of its apps, in the same
queue. A file of any kind (`.flatpakref`, `.snap`, `.AppImage`, `.apk`, `.exe`…) opens in App
Center, which says what it is before installing it.

## Setup Asima's app areas

Not sure where to start? Setup Asima lists well-known apps by kind (Gaming, Development, AI, Office,
Kids), and its Maintenance area apps that keep the computer in shape. See
[The first start and Setup Asima](first-start.md).

## The desktop's own store

KDE Discover (Asima OS) and COSMIC Store (Asima OS Cosmic LTS) are there too. They install Flatpak
apps from Flathub, as Asima App Center does, so use whichever you like; Discover also brings the
computer's firmware updates.

## Already there

Each edition comes with its desktop's everyday apps: on Asima OS, KDE's file manager (Dolphin),
terminal (Konsole), text editor (Kate), document viewer (Okular), image viewer (Gwenview) and
screenshot tool (Spectacle); on Asima OS Cosmic LTS, COSMIC's file manager, terminal, text editor,
media player and image viewer.

**Asima OS doesn't come with a web browser**, so you choose your own: search for it in Asima App
Center (Firefox, Chromium, Brave, Vivaldi and others are on Flathub).

## Why there's no `pacman` or `apt`

Asima OS is built from Arch Linux packages, but the system can't change while it runs, so there is
no package manager to install into it. Everything a package manager gives is still available: a
Distrobox container (Arch Linux, Ubuntu, Fedora…) has its distribution's own package manager, and
its programs can appear in your app menu; Nix and Homebrew bring command-line tools. See
[Development](development.md).

## Removing an app

Asima App Center → Installed → the app → **Remove**. It goes completely; the system doesn't change.
