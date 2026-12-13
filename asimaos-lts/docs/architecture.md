# Architecture

Asima OS Cosmic LTS is built like Asima OS, from Arch's packages and by the same builder (D71): the same trust and
storage model, the same apps and services, with COSMIC as the desktop, Arch's long-term kernel, and its own
release, Secure Boot and TPM PCR signing identities.

```text
Arch packages (snapshot) + COSMIC + linux-lts
                    ↓
        immutable EROFS /usr + dm-verity
                    ↓
 mkinitcpio/systemd initramfs → asimaos-early-mount
                    ↓
 /etc overlay + Btrfs @var/@home/@slots and data subvolumes
```

The UKI embeds `linux-lts`, the generic initramfs, the OS version and the dm-verity root hash. Secure Boot uses
Fedora's Microsoft-signed shim (as Asima OS), then LTS-signed systemd-boot and UKIs; NVIDIA's open modules
(`nvidia-open-lts`) and the extra modules of stage 16 are signed with the LTS key. `.aosupd` carries the complete
image and boot components and Asima Rescue, signed with the LTS release key.

The update manifest carries a signed `PRODUCT_ID=asimaos-lts`. It uses the same `.aosupd` file type as Asima OS,
but an installed Asima OS refuses a signed LTS product id and an installed Cosmic LTS refuses Asima OS's.

## What is COSMIC's

- **The login screen** is COSMIC's (greetd). `asimaos-greetd` runs greetd with a copy of COSMIC's configuration
  in /run: its own PAM service, `cosmic-greeter` (face sign-in at the login screen, as at Asima OS's; Arch's
  package otherwise uses the general `login` service), and a one-time sign-in for the first start's set-up (D59),
  "Switch to game mode" and "Start in game mode" (D55), from the same sign-in files as Asima OS's login manager
  reads. The live session signs `live` in the same way.
- **The lock screen** is COSMIC's. It uses the general `login` PAM service, where Asima OS's face module asks
  "Password, or press Enter for your face or fingerprint" (D72): Enter looks for the face, then the finger; a
  typed password works as before. Face and fingerprint are offered only when they are set up and turned on for
  unlocking, and never before the person has signed in with the password since the start. **The password
  dialog** for administrator tasks is COSMIC's (cosmic-osd) and takes the password only.
- **Qt apps** follow COSMIC's dark mode, fonts, icons and colours and use its file dialogs through CuteCosmic, a
  Qt platform theme that loads by itself in a COSMIC session. Arch doesn't ship it: stage 12 builds it from a
  pinned AUR revision (`ASIMAOS_CUTECOSMIC_AUR`), once for each qt6-base version, as it uses Qt's private parts.
  The Asima OS apps keep their own look (Asima UI on Qt Quick's Basic style) and follow COSMIC's dark mode.
- **The first start's set-up** runs in COSMIC's compositor until it is done; the installer is the same graphical
  installer as Asima OS's, and the keyboard follows COSMIC's own setting.
- **Reset settings** puts COSMIC's settings (`~/.config/cosmic`, `~/.local/share/cosmic`) aside and keeps the
  person's keyboard layout.

## A good start

A start of a version on trial counts as good only once the shared health checks pass (`asimaos-health`):
`asimaos-core-health.service` (`/usr` verified by dm-verity, the `/etc` overlay, the Btrfs pool, the security
modules) and `asimaos-desktop-health.service` (COSMIC's login screen up on seat0 for 15 seconds), both before
`boot-complete.target`; a trial start that hasn't completed after 15 minutes restarts. The sign-in safety net
(`asimaos-desktop-check`) watches COSMIC's compositor, panel and session after an update.
