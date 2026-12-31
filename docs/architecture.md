# Architecture

How Asima OS works. asimaos-official's decisions are in [decisions](decisions.md), the apps and their
services in [`apps/DESIGN.md`](../apps/DESIGN.md), building and testing in [building](building.md),
what works today in [status](status.md), and what comes next in the [roadmap](roadmap.md).

## 1. Layers

```text
Layer 6  Apps          KDE apps (in base) · everything else via Flatpak, AppImage, Snap, Nix, Android apps (Waydroid)
Layer 5  Desktop       KDE Plasma 6 (Wayland), KDE's standard look · the Asima OS apps
Layer 4  Plumbing      drivers, firmware, dev toolchains, containers, KVM, gaming plumbing
Layer 3  Runtime FS    /  = RAM (tmpfs) · /usr = EROFS + dm-verity · /etc = overlay · /var = disk
Layer 2  Storage       LUKS2 (Argon2id) → Btrfs pool with 11 subvolumes
Layer 1  Boot          7 GB ESP: (shim) → systemd-boot → signed UKIs · Asima Rescue
```

## 2. Base system and kernel

- **Pinned base:** packages come from a dated Arch Linux Archive snapshot (`builder/asimaos.conf`),
  so builds are repeatable. Version format: `YYYY.MM.N` (year, month, build number in that month) from 2027, for example `2027.01.03`; earlier `YYYY.MM.DD.N` builds sort before it in the same numeric order. From `2027.01.03` every version is three-part everywhere (apps, boot entries, manifest, file names); the `2027.01.02` migration build was the last with a four-part boot/update identity (`2027.01.02.1`) for the installed 2026.12.20.1 updater (D81, D85). The snapshot moves forward on purpose,
  with a release.
- **systemd 262** (systemd-pcrlock for TPM unlock, `ukify` and `systemd-cryptenroll`).
- **No package manager at runtime:** pacman is removed from the image.
- **Factory configuration:** `/etc` is copied to `/usr/share/factory/etc` at build time, with a
  checksum list (`/usr/share/factory/etc.sha256`); `/usr/lib/os-release` carries
  `IMAGE_ID=asimaos` and `IMAGE_VERSION`.
- **A standard kernel, never one built by Asima OS (D23):** Arch's default `linux`. Asima OS needs
  NTSYNC and uinput (modules), Android binder (built in: the Rust binder, so Waydroid works),
  sched-ext, the EROFS, dm-verity, Btrfs and overlay drivers, and the virtual machine drivers.
- **Lockdown and signed drivers** are not kernel options: on the command line they would stop
  NVIDIA's driver on every PC where the build's key isn't approved. `asimaos-early-mount` writes
  `integrity` to `/sys/kernel/security/lockdown` at start-up when Secure Boot is on and the build's
  key is in the approved MOK list the kernel trusts for drivers (`MokListTrustedRT`); then only
  signed drivers load. Elsewhere lockdown stays off and the journal says why.
- **NVIDIA:** Arch ships `nvidia-open` prebuilt for its `linux`. A distribution kernel only trusts
  its own throwaway key, so stage 15 signs NVIDIA's modules with the build's Secure Boot key after
  Arch's strip (decompress, append a PKCS#7 signature in `sign-file`'s format, `zstd -19`; signing
  before stripping breaks the signature). Turing (GTX 16xx / RTX 20xx) and newer; older cards use
  nouveau and NVK. Stage 15 checks that Flathub has the matching
  `org.freedesktop.Platform.GL.nvidia-<version with dashes>` extension (a beta only warns, a release
  stops), so Flatpak apps keep GPU acceleration. After an update brings a new driver,
  `asimaos-nvidia-flatpak.service` runs `flatpak update` at the start (once per driver version, again
  at the next start when offline or before Flathub has it), which installs the matching extension.
- **Security modules:** `lsm=landlock,lockdown,yama,integrity,apparmor,bpf`. Swap is zram only (no
  hibernation).

## 3. Disk layout (write-once)

| Partition | GPT label | Size | Content |
| --- | --- | --- | --- |
| 1 | `ESP` | 7 GB, FAT32 | systemd-boot (plus shim for the MOK path), UKIs, Asima Rescue. **Never mounted for the desktop:** only the services that need it (updates, "mark as good", Asima OS Manager) mount it at `/boot` in their own private mount namespace, and they end after five quiet minutes, so it is closed again |
| 2 | `crypt_pool` | rest of the disk | LUKS2 (Argon2id, TRIM allowed) → Btrfs (zstd:3, metadata DUP, noatime). Without encryption (D9): Btrfs directly, label `asimaos_pool` |

Asima OS claims the **whole disk** and never resizes or moves these partitions; other operating
systems stay on other disks (D31). **The ESP comes first and is 7 GB on purpose:** firmware that
starts through old BIOS-style storage drivers reaches only the first 2.2 TB of a disk, so an ESP at
the end of a large disk might never be found, and ESP-first is the layout firmware makers test. At
the start it can never grow, so it is big enough for good (about 0.5 GB is used). The definitions are `builder/repart.d/`, shared by the image
build and the installer.

### The disk guard

The running system changes only its read-write areas: people's files, the `/etc` overlay's upper
folder, and the other writable data areas. It does not repartition, reformat, erase or change the
encryption keys of its own disk, replace its OS images, or alter its start-up and sign-in files.
Those changes happen only through Asima OS's updater, the start-up image at the next start, or
Asima Rescue and the USB-stick repair (D73).

The protection has four implemented parts:

1. **The kernel and mounts.** `bdev_allow_write_mounted=0` refuses writes to mounted block devices.
   The desktop does not have the system partitions or OS images mounted read-write. The updater
   opens only the narrow private mount namespace it needs.
2. **The kernel user-session policy (D86).** `user-.slice.d/20-asimaos-disk-guard.conf` applies a
   systemd cgroup device policy (`DevicePolicy=closed`) to every user slice: desktop apps,
   terminals, their `sudo`/`pkexec` children and `systemd --user` units may read block devices
   (`DeviceAllow=block-* r`) but cannot open them for writing. Character devices stay available
   for graphics, input, audio, cameras, USB, KVM, FUSE and containers. The live ISO overrides the
   policy for its RAM session so the installer can write the chosen disk; Asima Rescue runs
   outside the installed system. `check-kernel` requires the kernel's `CONFIG_CGROUP_BPF` and
   `CONFIG_CGROUP_DEVICE` options, and the boot test checks that `/usr/bin/dd` cannot open the
   boot partition for writing from a user session while reading stays allowed.
3. **The command guard.** `/usr/local/bin` links the destructive disk, filesystem, encryption and
   account tools to `asimaos-guard`. There is no environment-variable or configuration-file off
   switch. The guard identifies the running system's disk by device numbers, including aliases,
   loop and device-mapper devices and NVMe or SCSI pass-through nodes. It refuses destructive use
   of that disk, the account and login files, the last administrator and the units needed to
   start. A recursive deletion of a whole system-data folder or a person's home asks for the word
   `ERASE` at the keyboard. Every decision is logged under the `asimaos-guard` journal tag.
4. **The deliberate privileged path.** Asima OS's own updater, services and app helpers do not go
   through the userspace command guard. System services use `PATH=/usr/bin`, scripts set their own
   path, and privileged helpers use `pkexec`. The updater stages its work in writable areas and
   the start-up image applies the system changes at the next start. This is an intentional exception,
   not an off switch.

**The honest limit:** the user-session policy blocks raw block-device writes by any process in a
person's session, including root through `sudo` or `pkexec`; the command guard and mounted-device
restriction cover the rest of ordinary use. Asima OS's own system services and an administrator
who deliberately starts a system service or uses privileged character pass-through nodes remain
inside the trusted root/system boundary. A policy for system services themselves is future work
and is not claimed as implemented.

## 4. Btrfs subvolumes

| Subvolume | Mounted at | Purpose |
| --- | --- | --- |
| `@slots` | `/run/initramfs/slots` (read-only mount) | OS images: `usr_<ver>.erofs` + `verity_<ver>.img` (current + previous version), a copy of each version's boot image in `boot/` (for "Repair this computer"), staged parts of an update in `staged/` |
| `@data` | `/run/initramfs/data` | `/etc` overlay (upper/work) and flags read by the initramfs |
| `@reserve` | `/run/initramfs/reserve` | 2 GB emergency ballast file, never snapshotted |
| `@var` | `/var` | Persistent system state; `/var/tmp` stays on disk |
| `@containers` | `/var/lib/containers` | Podman / Distrobox |
| `@vm` | `/var/lib/libvirt` | The system's VM disks and their definitions (D53): `definitions/{qemu,storage,secrets}`, bound over the empty folders in `/etc/libvirt` at every start, so Reset settings leaves them alone |
| `@flatpak` | `/var/lib/flatpak` | System-wide Flatpaks |
| `@home` | `/home` | User files |
| `@root` | `/root` | Admin home |
| `@nix` | `/nix` | Each person's Nix programs (D28); made at the first start of a version that needs it |
| `@snapshots` | `/run/asimaos-snapshots` (root only) and read-only at `/home/.snapshots` | Snapshots: `home/` and `data/` on the schedule set in Asima OS Manager, `update/<version>/` before every update |

- **Disk use per area (D55):** the installer switches Btrfs simple quotas on, so what each subvolume
  writes is counted from the start, and Asima OS Manager can limit containers, virtual machines and Nix
  (`btrfs qgroup limit`, through `asimaos-maintenanced`). Each person's containers and virtual
  machine disks are subvolumes of their own inside `@home` (`asimaos-dev-storage` at the first
  sign-in), so they can be limited and stay out of the snapshots of `/home`; virtual machine disk
  folders are written without copy-on-write (`chattr +C`).
- **`@slots` is a writable subvolume mounted read-only:** deduplication tools skip read-only
  subvolumes, and `FIDEDUPERANGE` fails on immutable files. Slots are written only inside
  `asimaos-updaterd`'s private writable mount namespace. There, right after an update, the new
  version's system image shares every run of blocks (64 KiB or more) it has in common with the
  running version's (D55): blocks are matched by a hash of their 4 KiB content, and the kernel
  compares the bytes itself before it shares anything, so two versions take little more room than
  one.
- **No compression where it hurts:** the early mount marks `@slots` "no compression" (`chattr +m`)
  at every start, so the already compressed images updates write are stored as they are; the
  ballast is allocated with `fallocate`, uncompressed. Defragmentation is off for good (it would
  undo shared extents).
- **An installed `/var` starts empty:** the folders packages put under `/var` are made at every start
  from `/usr/lib/tmpfiles.d/asimaos-var.conf`, which the build writes. What an interrupted job left in
  `/var/tmp` (`asimaos-*`) is removed at every start (`asimaos-tmp.conf`).

## 5. Runtime filesystem and early boot

| Path | Comes from |
| --- | --- |
| `/` | tmpfs: fresh on every boot |
| `/usr` | EROFS image from `@slots`, verified by dm-verity; the root hash is baked into the UKI |
| `/etc` | OverlayFS: lower = `/usr/share/factory/etc`, upper = `@data` |
| `/var` | `@var` |
| `/tmp`, `/var/cache` | RAM (`/var/cache` at most 10 % of the memory); AppArmor's compiled policy is kept on disk (`/var/lib/asimaos/apparmor-cache`) |
| `/var/tmp` | Disk (large container pulls and update staging) |
| `/boot` | Empty: the ESP opens only for the services that need it, each in its own mount namespace; not by hand (the disk guard refuses it, asimaos-official's rule of 10 December 2026) |

All of this is set up inside the initramfs by `asimaos-early-mount` (`system/rootfs/usr/lib/asimaos/`),
which also serves the live ISO (with `/etc` changes and `/var` in RAM). In order:

1. **Find and unlock the pool** on the disk the computer started from (`LoaderDevicePartUUID`), so a
   second Asima OS disk is never picked by mistake. `crypt_pool` is unlocked with `systemd-cryptsetup`
   (TPM, then passphrase, then recovery key, section 6); `asimaos_pool` is mounted directly.
   `/etc/crypttab` stays empty.
2. **Clean up:** half-written `.partial` files of an interrupted update are removed (a resumed update
   writes them again), through a short read-write mount before `@slots` is mounted read-only.
3. **Scheduled work:** a factory reset (section 9), factory versions of single `/etc` files or of
   every setting at once (Asima OS Manager → System changes → Reset settings), and putting settings
   back after a failed update (section 8). After "Reset settings", `asimaos-reset-settings.service`
   resets the person's own desktop and app settings before the login screen, as that person.
4. **`/usr`** with dm-verity, then **`/etc`** as an overlay with
   `index=off,metacopy=off,redirect_dir=off,xino=off`: the lower layer is a different file system
   after every update, and with overlayfs's `index` the mount would fail with `ESTALE`. The upper
   directory's mode becomes `/etc`'s mode, so it is always `root:root 0755`.
5. **The subvolumes**, including new ones a version needs (`@nix`).
6. **Emergency reserve:** the 2 GB `@reserve/.emergency_ballast` is made at the first start with more
   than 6 GiB free, and released when less than 1 GiB of data space or 256 MiB of metadata space is
   left (`.released` tells Asima OS Manager).
7. **Snapshots** are shown read-only at `/home/.snapshots`; root keeps the writable mount at
   `/run/asimaos-snapshots`.

A trial start that fails in early boot restarts after 5 s instead of stopping at an emergency
shell nobody can use (root is locked): the start menu counts the failed try, and after five the
backup starts. A TPM whose driver comes up late is waited for (`tpm2.target`, section 6).

## 6. Boot chain and trust

```text
UEFI firmware (Secure Boot)
 ├─ Default (D16): Microsoft-signed shim + the Asima OS key approved once on the blue MokManager screen
 │                 (the certificate is kept on the ESP: EFI/BOOT/asimaos.der)
 └─ Own keys in the firmware (Asima OS Manager → Security): this computer's Platform Key and KEK,
    db = the firmware's own certificates (Microsoft's, the maker's) + the Asima OS key
        ▼
systemd-boot (signed) → start menu: Asima OS (current) · Asima OS (backup) · Asima Rescue (hidden unless a key is held at start, D61)
        (the first entry with tries left starts by itself)
        ▼
Signed UKI = kernel + initramfs + CPU microcode + command line (with the /usr verity hash)
        ▼
Plymouth: the Asima OS start-up screen; the disk passphrase asked on it (D51)
        ▼
Unlock the pool: TPM2 (systemd-pcrlock policy: PCR 4 + 7; optionally + a PIN, D49) → passphrase → 64-character recovery key
        ▼
asimaos-early-mount → /usr (verified) · /etc · /var → switch root → KDE Plasma
```

- **Shim:** Fedora's Microsoft-signed shim, taken on the build host by `builder/fetch-shim.sh`,
  pinned like the snapshot (`ASIMAOS_SHIM` in `shared.conf`): Fedora's build 16.1-7, from Fedora's build
  system, and the SHA-256 of its `shimx64.efi` and `mmx64.efi` (taken from the Fedora-signed RPM), so a
  newer shim is a decision. 16.1-7 is signed with both Microsoft certificates, 2011 and 2023. ESP layout
  with shim: `EFI/BOOT/BOOTX64.EFI` = shim, `grubx64.efi` = systemd-boot, `mmx64.efi`, `asimaos.der`.
  Without curl (or without bsdtar and rpm2cpio) the build still works and systemd-boot is `BOOTX64.EFI`. **SBAT:** shim starts only programs whose SBAT generations are at or above its
  revocation level; `builder/check-sbat` reads the level from the shim's `.sbatlevel` section and
  stops the build when systemd-boot, the boot images or Rescue's are below its "previous" level (a
  warning below "latest"). Shim's revocations come only with shim; Asima OS can't add its own.
- **Own keys** (`asimaos-maintenanced`, `ownkeys.rs`): the firmware's db, KEK and dbx are saved and
  this computer's Platform Key and KEK made (RSA-2048, `/var/lib/asimaos/secureboot`, root-only, never
  leave it); the person puts the firmware into Setup Mode; then dbx (when the firmware lost it), db
  (the kept certificates plus the Asima OS key), KEK (plus this computer's) and the Platform
  Key last are written as authenticated variables (EFI_VARIABLE_AUTHENTICATION_2, PKCS#7 by
  `openssl cms`, db and dbx signed by the KEK, KEK and PK by the Platform Key). Unticked
  certificates are left out: that clears old keys out of the firmware. Shim and MOK keep working
  (Microsoft's certificates stay).
- **Old keys:** Asima OS Manager → Security lists every approved MOK besides this version's key
  (earlier builds', or another system's) and retires the chosen ones: `mokutil --delete` and
  `mokutil --mokx --import`, both with one one-time code, so nothing signed with them starts again.
  The firmware's own revocation list (`dbx`) is updated by fwupd, as a firmware update in Discover;
  Asima Updater checks a new shim against it (above). TPM unlock follows it (D55):
  `asimaos-secureboot-db.path` sees fwupd write `dbx`, `db` or `KEK` and brings the pcrlock policy
  up to date at once (`asimaos-pcrlock refresh`), so the next start, which measures the new
  databases into PCR 7, still unlocks.
- **Signing:** `ukify build --signtool=systemd-sbsign --sign-kernel` signs every UKI (also the live
  and Rescue ones); `systemd-sbsign` signs systemd-boot. The UKIs carry no signed PCR policy: TPM
  unlock uses systemd-pcrlock (D43, below).
- **TPM unlock** (D43) is set up on the installed system in Asima OS Manager → Security (D10),
  never by the installer, and only with Secure Boot on and a TPM that `systemd-pcrlock is-supported`
  accepts (TPM 2.0 revision 1.38 or newer, SHA-256). The disk key is sealed to a **systemd-pcrlock**
  policy kept in the TPM (an NV index): PCR 4 (shim, systemd-boot and the boot image, as the firmware
  measured them) and PCR 7 (the Secure Boot state and the certificates that verified the start).
  `/usr/lib/asimaos/asimaos-pcrlock refresh` writes the allowed variants: the shim and boot loader on
  the ESP and a new one waiting in the slots or on trial, and the boot image of each version in the
  start menu, never Asima Rescue's, so Rescue can't unseal the disk. It then runs `systemd-pcrlock
  make-policy --pcr=4 --pcr=7`; enrolment is `systemd-cryptenroll --tpm2-device=auto
  --tpm2-pcrlock=/var/lib/systemd/pcrlock.json`, **in two steps** when TPM unlock is set up again:
  the new slot is added next to the old one and tried at once (`cryptsetup open --test-passphrase
  --token-only --token-id=N`; when it fails it is removed and nothing changes), and the old one is
  wiped only after the next start, when the new one still opens the disk
  (`asimaos-tpm-rotation.service`, `/var/lib/asimaos/tpm2-rotation.json`). Asima Updater runs the refresh
  after writing an update, after a good start and after "Make it the current version", so updates
  keep TPM unlock working. PCR 0 and 2 (the firmware) are left out, so firmware updates don't break
  it; a Secure Boot database update can ask for the passphrase once. The recovery key is always
  enrolled first (the installer shows it once).
  **Since Stable 1.12 (D60) the strongest binding each PC supports:** PCR 4 + 7 + **11** where the
  boot image measures itself into PCR 11 (systemd-stub; `StubPcrKernelImage` says so): every boot
  image carries its PCR 11 values for the start-up phase only (`ukify --phases=enter-initrd`),
  signed with this build's TPM key (`build/keys/tpm2-pcr.key`), and the slot requires them through
  `--tpm2-public-key=/run/systemd/tpm2-pcr-public-key.pem --tpm2-public-key-pcrs=11` next to the
  pcrlock policy, so later versions keep opening the disk and the running system (root included)
  can no longer take the key out; PCR 4 + 7 as above where PCR 11 isn't measured; PCR 7 + 11 where
  PCR 4 can't be predicted; the passphrase where neither works; never PCR 7 alone (any boot image
  with the Asima OS key would open the disk, Rescue's root shell included). A PCR 11 slot can't be
  tried after the start, so it replaces the old slots at once. The start-up image first tries the
  TPM without asking anything (`headless=true`) and notes how the disk opened
  (`/run/asimaos/disk-unlock`); Asima OS Manager warns when a start needed the passphrase although
  TPM unlock is set up, and offers to set it up again. The tier is noted in `/var/lib/asimaos/tpm2-tier`.
- **With a PIN** (D49, optional; automatic is the default): the same pcrlock policy plus a PIN typed
  at every start (`--tpm2-with-pin=yes`, the PIN in `NEWPIN`, never on a command line). systemd
  hardens it with Argon2id before it reaches the TPM; Asima OS fixes its memory at 512 MiB
  (`--tpm2-argon2id-memory=512M`), because systemd's default sizes it from the computer's RAM and
  every start must find that much free. The new slot is tried at once with the PIN on stdin, and
  since a PIN can't be tried again after the restart without asking for it, the old TPM slots are
  wiped then and there (automatic unlock keeps the two steps). At the start `systemd-cryptsetup`
  asks for it on the start-up screen by itself ("LUKS2 token PIN", as the slot's token says);
  wrong PINs count towards the TPM's own dictionary-attack lockout, after which it falls back to
  the passphrase, and the passphrase and the recovery key always work. While wrong PINs have the
  TPM locked, Asima OS Manager says how long it waits instead of trying a new PIN. systemd-cryptenroll adds no slot when one with the very same policy exists (a PIN's value
  isn't part of the policy), so setting up a PIN again replaces the old slot outright. Computers
  without a usable TPM keep the passphrase.
- **The policy at start-up:** systemd-pcrlock also writes a copy of the policy to the ESP
  (`/loader/credentials/pcrlock.*.cred`); systemd-stub hands it to the initramfs, and
  `asimaos-early-mount` decodes it to `/run/systemd/pcrlock.json` (it isn't secret: the TPM enforces
  the policy itself) before `systemd-cryptsetup` unlocks the pool.
- **Waiting for the TPM:** `asimaos-early-mount` starts after `tpm2.target` and
  `systemd-pcrphase-initrd`; the initramfs carries `systemd-tpm2-generator` and every TPM driver, so
  a firmware TPM that comes up a moment late is waited for before the unlock. When a TPM key slot exists, the unlock waits up to 10 s for `/dev/tpmrm0` and
  asks the TPM explicitly (`tpm2-device=auto`).
- **Out-of-the-box Secure Boot** without the approval screen would need Asima OS's own Microsoft-signed
  shim; skipped (D31).

## 7. Signing keys

Keys belong to each build (D25): the build machine makes them in `build/keys` on first use. They
never go into a repository; they are kept in an encrypted archive (D50).

| Key | Type | Signs |
| --- | --- | --- |
| Secure Boot key (MOK or db) | X.509 RSA-2048 | systemd-boot, every UKI, Asima Rescue, NVIDIA's modules, the IOMMU boot add-on, system extensions (their dm-verity root hash) |
| Release key | Ed25519 (`aosupd keygen`) | Update files (header and manifest) and each build's `SHA256SUMS` |
| Next release key (optional) | Ed25519 | Shipped ahead of a planned change: systems from a build that carries `release-next.pub` accept both |

A lost key never strands a PC: Asima Rescue and "Repair this computer" work without the signing
keys, a new Secure Boot key needs one more approval on the blue screen. A PC whose versions no longer take updates (a new release key) gets the USB stick's
version from "Repair this computer" with `--install-this-version`: written into `@slots` (the
stick's version current, the newest one on the disk its backup, older ones removed for room),
files and settings kept, updates from then on with the stick's key.

## 8. Updates, health checks and automatic rollback

1. **Update file** (`.aosupd`, D18; tool and library: `services/asimaos-update`, command `aosupd`): a
   24-byte header, a text manifest (`PRODUCT`, `PRODUCT_ID`, `VERSION`, `ARCH`, `CHANNEL`, optional
   `MIN_FROM`, `UNPACKED_SIZE`, one `FILE` line per part with its size and two SHA-256 checksums), an
   Ed25519 signature over header and manifest, then the parts at 4 KiB boundaries: `usr_<ver>.erofs`,
   `verity_<ver>.img`, `asimaos_<ver>.efi`, and optionally systemd-boot, shim with MokManager,
   Asima Rescue, migration steps, release notes and parts of new kinds. Parts are zstd-compressed
   with a 128 MiB window when that saves space (the `/usr` image shrinks to about 36 %). The file's
   length must match the manifest exactly and the padding must be zero, so every byte is signed,
   checksummed or known. **Format 1 is fixed (D31):** a part of a kind the installed updater
   doesn't know is checked like every other part and kept in `@slots/staged/<ver>/parts/<kind>/`
   for the new version's own code, so a new kind of part never needs a stepping-stone update.
2. **Asima Updater checks it:** the structure and, when present, the signature (this system's
   release keys and their linked successors; another builder's key; or no key at all — the kind is
   shown and the person confirms; a key in `broken.list` or a damaged keys part is always refused,
   see 9 below), the architecture, and free space ≥ max(10 GiB, 1.5 × `UNPACKED_SIZE`); update
   files have no end date. Both flavours' product ids are accepted, and any version different from
   the running one: an upgrade or a downgrade (`MIN_FROM` is no longer a lock). Then it hashes
   every part before writing anything. A flavour switch is a reset: settings are reset at the next
   start and the old versions are removed after the new one starts well. **`asimaos-updaterd` writes it:** a snapshot of the system
   first, then each part decompressed to a `.partial` file, hashed again while writing and renamed
   only when it matches; the start menu entry comes last, and it keeps two versions.
3. **Resume and reinstall (D21):** applying the same file again keeps every part already in place
   whose size and signed checksum match and writes only what is missing. "Reinstall this version"
   (the running version's own file) writes a fresh copy of every part with half the space of an
   update. Asima Rescue installs with `aosupd install`, the same code; it may also install an older
   version, after a warning (D35).
4. **Boot loader and Rescue wait for a good start:** an update's boot loader, shim and Asima Rescue
   are staged in `@slots/staged/<ver>` and installed by `asimaos-finish-update.service` only after
   `systemd-bless-boot` has marked the new version good. **A changed boot loader or shim starts once
   on trial:** it is copied to `EFI/asimaos/trial/` with a firmware boot entry of its own, and
   `BootNext` starts it at the next start only. If that start reaches Asima OS (systemd-boot's
   `LoaderImageIdentifier` names the trial folder), the trial copy replaces the old one; if not, the
   firmware starts the old boot loader again by itself, Asima OS tries once more, then keeps the
   old one. A boot loader the same as the installed one (most updates) is simply dropped. **A new
   shim is checked first** (`asimaos_svc::authenticode`): with Secure Boot on, it goes on trial only
   when one of its Authenticode signatures chains to a certificate in the firmware's `db` and neither
   its hash nor a signer is in `dbx` (`openssl smime -verify`, expiry dates ignored as firmware does);
   otherwise the installed shim and MokManager stay, and a new boot loader is still tried behind them.
5. **The start menu and boot counting:** systemd-boot shows **"Asima OS 2027.01.03 (current)"** for this release (three-part version; the historical `2027.01.02` migration build showed `2027.01.02.1`),
   the backup below it and **"Asima Rescue"**, in this order unless the person chose another in
   Asima OS Manager (2026-12-02: the order is noted in `loader.conf` and given to the entries as
   their `sort-key`; a failed update comes last). Each is a Boot Loader Specification entry in
   `loader/entries/` (`asimaos-current.conf`, `asimaos-backup.conf`, `asimaos-rescue.conf`, and
   `asimaos-failed.conf` for an update that didn't start) pointing at its UKI in `EFI/Asima/`. An
   update becomes current with five tries (`asimaos-current+5-0.conf`, D58), at the top of the menu
   whatever the order (`sort-key asimaos-0`), and the running version becomes the backup; after the
   new version's first good start the person's order comes back (`asimaos-finish-update.service`).
   `default asimaos-*` starts the first entry that still has tries, so a version that fails five
   times falls back to the next entry by itself (the backup, or Rescue if the person put it above
   the backup or there is no backup). **The menu is never reordered for it (D58):** after the
   backup's good start the new version's entry only says "didn't finish starting", and the backup
   keeps starting by itself until the person
   chooses in Asima OS Manager (or Asima Rescue): "Try it again" (five new tries, in the same
   place) or "Keep this one" (the backup becomes current, the other the failed update, removed with
   the next update). **A power-off while the passphrase is asked doesn't count:** systemd-boot takes
   a try when it starts a version on trial; the start-up image (`asimaos-early-mount`) hands it back
   (renames the entry named in `LoaderBootCountPath` from `+L-D` to `+L+1-D-1` on the ESP) before
   the passphrase is asked and takes it again once the disk is open, so only starts that go wrong
   after the disk opened count. Code: `services/asimaos-update/src/boot.rs`, used by Asima Updater,
   Asima OS Manager, the installer, the build and Rescue.
6. **Health checks before a start counts as good** (`/usr/lib/asimaos/asimaos-health`, results in
   `/run/asimaos/health/`):

   | Piece | Job |
   | --- | --- |
   | `asimaos-core-health.service` | `/usr` verified by dm-verity and the EROFS image, the `/etc` overlay, `/var` and `/home` on Btrfs, the security modules active |
   | `asimaos-desktop-health.service` | The login screen or an automatic sign-in is active on seat0 and stays up for 15 s without the login manager restarting; D-Bus, logind, polkit and journald running. A monitor that is off or unplugged never counts as a failure |
   | `asimaos-boot-timeout.timer` | Restarts a trial start that hasn't reached `boot-complete.target` after 15 minutes |
   | `10-asimaos-watchdog.conf` | `RuntimeWatchdogSec=30s`, `RebootWatchdogSec=2min` |

   Then `boot-complete.target` → `systemd-bless-boot` removes the counter. During a trial start a
   failed check restarts at once, so the five tries pass in minutes; a kernel panic restarts after
   10 s (`panic=10`), a hard freeze through the watchdog.
7. **After the login screen:** the sign-in safety net (`asimaos-desktop-check`, a user service) watches
   the first sessions of a new version. When the desktop shell or the window manager crashes again and
   again, or three sessions in a row end within two minutes, Asima OS Manager opens on its Versions
   page and offers going back to the backup.
8. **Going back by hand** in Asima OS Manager (Versions; moved from Asima Updater in Stable 1.12,
   through `Maintenance1.SetDefaultVersion`): "Make it the current version" swaps current and
   backup; "Start it once" starts the backup at the next start only (`bootctl set-oneshot`); a
   version that didn't finish starting, or a failed update, can be tried again. Asima Rescue starts
   the other version once or from now on. One change of the start menu at a time: an update being
   written and a change in Asima OS Manager share a lock (`/run/lock/asimaos-start-menu.lock`). Going
   back never touches `/home`.
9. **Migration steps, also across skipped versions (D52):** an update carries the one-time steps
   for `/etc`, `/var`, the ESP and the subvolumes since the first public release: every step newer
   than its `MIN_FROM` up to its own version (`builder/migrations/<version>-<name>.sh`). Updates
   have no age limit. A change of the release key doesn't end that either: every file carries the
   links from earlier Asima OS keys (each new key signed by the one before it), so a PC of any age
   still accepts it; keys in `broken.list` are never accepted (Stable 1.12).
   Early in the new version's first start `asimaos-migrate.service` runs the steps newer than the
   version the settings are in (`/var/lib/asimaos/state-version`, noted at the first start of a fresh
   installation or reset, which needs no steps), each once, in version order. They must keep the
   previous version working, because going back reuses the same state. A computer older than
   `MIN_FROM`, or one that missed a change of the release key, updates through Asima Rescue or the
   USB stick's "Repair this computer", which brings the same steps; when its settings are older than
   they reach, Asima OS Manager → System changes suggests Reset settings. **Settings go
   back with a failed update:** when the backup takes over after an update whose migration steps ran,
   `asimaos-finish-update` marks it (`@data/flags/rollback`), and at the next start the early mount
   puts the `/etc` changes and `@var` back from the snapshot taken before the update, keeping the
   journal and crash records of the failed starts. Any failure there only logs; the start continues.
10. **Settings files after an update:** files the person changed whose factory default the update
    changed too are listed (`/var/lib/asimaos/etc-new-defaults`) and marked in Asima OS Manager →
    System changes.
11. **Everything on for everyone (D26):** NTSYNC and uinput load at every start, controllers are open
    to the person at the computer (`70-asimaos-gaming.rules`), no split-lock slow-down, libvirt's
    sockets and Podman's user socket are enabled.

## 9. Factory reset

The reset works like Android's (D7):

- **Result:** a fresh installation of the currently installed version.
- **Deleted:** all user files (`@home`), `@root`, all snapshots, all `/etc` changes (`@data`), `@var`,
  containers, VMs, Flatpaks, the Nix store, and the previous OS version. The language, keyboard,
  time zone and computer name go back to what Asima OS ships (English, the US layout, UTC,
  `asimaos`); the start-up layout is US too (`STARTUP_KEYBOARD=us`, D59), so the new passphrase is
  typed with it.
- **Kept:** only the current OS image, its UKI and the boot files on the ESP.
- **The fresh system's account** is asked by its set-up at the first start after the reset (D59;
  `SETUP=yes` in the reset plan). On encrypted disks the new passphrase and a new recovery key are
  enrolled first; the recovery key is shown once.

**The first start's set-up (D59)** runs after every installation and factory reset, before anyone
can sign in: `plasma-login-manager` signs the set-up account (`asimaos-setup`, uid 61000, made by
`sysusers.d`, never listed) into its own session (`asimaos-setup-session`: KWin with the set-up app
on the whole screen). The app asks for the language, keyboard, time zone, computer name and the
account, and sets them through `org.freedesktop.locale1`, `timedate1`, `hostname1` and AccountsService
(`CreateUser` as an administrator, `SetPassword` with a SHA-512 hash); `50-asimaos-setup.rules` lets
only that account, at this computer, use them without a password. Then it starts
`asimaos-setup-done.service`, which removes the automatic sign-in and locks the account; the login
screen follows with the new account. If the set-up stops before that, the login manager starts it
again.
- **Method (D12):** in the initramfs at the next start, delete and recreate the subvolumes, TRIM all
  free space, and remove every old key slot. Without encryption (D9) the TRIM is what makes old data
  unrecoverable on SSDs.

## 10. Asima Rescue

One signed UKI, `EFI/Asima/asimaos-rescue.efi`, last in the start menu unless the person moves it
up in Asima OS Manager (`builder/stages/55-rescue.sh`). The same kernel; its initramfs is a whole small system that never
switches to the installed one: systemd runs it from RAM, with `cryptsetup`, `veritysetup`,
`btrfs-progs`, `mokutil`, `openssl`, `systemd-cryptenroll`, `bootctl`, `aosupd`, the Rescue engine
(`asimaos-rescue-engine`, which runs `asimaos-engine rescue`) and the Rescue app. The app draws on the firmware framebuffer
(simpledrm, Qt `linuxfb`, software rendering), so no graphics driver is needed; GPU drivers,
networking, firmware, Mesa and LLVM are left out, and so are the drivers a PC's rescue never needs
(sensors, Bluetooth, server storage, network filesystems), the other Qt styles and screen backends,
and the tools that come with its libraries. ICU's data keeps only what an English app that shows
text needs: the build filters it with ICU's own tools (`icupkg`, `genccode`) and links the library
again under its own name, without the other languages, transliteration, character set converters
and character names (31 MB → 7 MB, D55); the line-break dictionaries stay, as ICU's root break
rules need them. A root shell is on
tty2 and the serial console; the disk still needs its passphrase or recovery key. It reads the
start menu with `aosupd boot list --plain`, the same code as Asima Updater. What it can do:
[`apps/DESIGN.md`](../apps/DESIGN.md#asima-rescue).

**On a USB stick** (Stable 1.12, D61): Asima OS Manager erases a stick and gives it one EFI
partition named `ASIMA-RESCUE` with this computer's boot loader (shim, its key manager and
systemd-boot, or systemd-boot alone), Rescue's signed image and a start menu that starts Rescue at
once. Started from the stick, Rescue and the services skip that partition when they look for the
computer's own disk (by its pool partition).

## 11. What goes into `/usr`

| Area | Packages |
| --- | --- |
| Boot, crypto, filesystems | systemd, Arch `linux` (D23), plymouth with the Asima OS start-up theme (D51; Plymouth's two-step module and images), zram-generator, mkinitcpio, btrfs-progs, cryptsetup, erofs-utils, dosfstools, exfatprogs, mokutil, gnupg, tpm2-tss, tpm2-tools, nvme-cli, amd-ucode, intel-ucode (loaded early by the `microcode` initramfs hook), sudo |
| Hardware, audio, security, power | linux-firmware, pipewire (+ pulse, alsa, jack), wireplumber, rtkit, sof-firmware, apparmor, nftables, networkmanager (DNS through systemd-resolved), bluez, fwupd, power-profiles-daemon, upower, ddcutil, i2c-tools, fprintd, v4l-utils, cups + cups-browsed + avahi; printers beyond driverless printing (hplip, gutenprint), SANE's device rules for scanning apps from Flathub, iio-sensor-proxy, modemmanager + usb_modeswitch, smart cards (pcsclite, ccid, opensc), wireless-regdb + iw (the Wi-Fi country), network shares (nfs-utils, cifs-utils, smbclient), sshfs (KDE Connect); the device rules of OpenRGB and Solaar, taken from their Arch packages (stage 15; the apps stay on Flathub) |
| Graphics | mesa, vulkan-radeon, vulkan-intel, intel-media-driver; nvidia-open (prebuilt by Arch), nvidia-utils, nvidia-prime, switcheroo-control; diagnostics and tools: vulkan-tools, mesa-utils, libva-utils, clinfo, wayland-utils |
| Gaming plumbing | ntsync, gamemode (with Asima OS's hook that pauses the controller mouse during a game), scx-scheds + scx-tools (`scx_loader`, `scx_lavd` in gaming mode from the start, D44), Asima OS's uinput and controller rules (`70-asimaos-gaming.rules`, D26), realtime-privileges (realtime scheduling for audio and games), `dualsensectl` and `joyutils`; racing-wheel drivers (`new-lg4ff`, `hid-tmff2`, `hid-fanatecff`) built in stage 16 (D80) |
| Developer plumbing (D28, D79) | gdb, strace, perf, python, git, openssh, curl, wget, rsync, jq, ripgrep, restic, smartmontools, nano, man pages; the running kernel's headers (`linux-headers`), dkms (bringing gcc, make, patch, pahole), bpftrace, openocd, flashrom, dfu-util, picocom. Compilers and IDEs for other work come from Distrobox, Nix or Flathub; Python, Node, Rust, Go and Conda are Asima Setup's set-ups |
| Virtualization and sandboxes | qemu-desktop, libvirt (modular daemons, socket-activated, D26), virt-install, dnsmasq, swtpm, edk2-ovmf, virtiofsd, qemu-user-static with binfmt_misc, podman, podman-docker, podman-compose, passt, distrobox, flatpak (Flathub preconfigured), fuse3, fuse2; snapd (built from its AUR package), nix and waydroid (D28) |
| Guest tools (D22) | spice-vdagent + phodav, qemu-guest-agent, virtualbox-guest-utils, open-vm-tools, hyperv: each starts only inside its own kind of virtual machine |
| Languages, input, accessibility | glibc-locales (every language precompiled), fcitx5 with m17n (Indic), Chinese, Mozc (Japanese) and Hangul, orca + espeak-ng |
| Desktop (D4, "KDE standard") | **Plasma 6.8:** every member of Arch's `plasma-meta` except `kup` and `plasma-firewall`, listed one by one. **Core KDE apps:** dolphin, konsole, ark, filelight, kate, okular, gwenview, spectacle, elisa, haruna, kcalc, kdeconnect, kwalletmanager, khelpcenter. Noto fonts (Bengali, Devanagari, CJK, emoji); Tesseract English data for Spectacle; Baloo indexes file names only. KDE's standard look, nothing changed (D48) |
| Vendor device drivers and control (D80) | ASUS laptops, ROG handhelds and Flow tablets: `asusctl`, `rog-control-center`, `asusd` started by udev; Razer: `openrazer-daemon` and the OpenRazer kernel modules (stage 16); TUXEDO/Clevo drivers (stage 16); System76 `system76-firmware` (only on System76 hardware); Wacom `libwacom`; monitor/TV tools `read-edid`, `libdisplay-info`, `ddcui`, `libcec`; camera stack `libcamera`, `libcamera-ipa`, `pipewire-libcamera` |
| Printers and scanners (D80) | CUPS + `cups-pk-helper` + `bluez-cups`, HPLIP, Gutenprint, brlaser, splix, Epson ESC/P-R (`epson-inkjet-printer-escpr`, AUR), `foomatic-db` + `foomatic-db-engine`, SANE with `sane-airscan` |
| Native tools (D79) | tcpdump, openbsd-netcat, socat, ethtool, wireguard-tools, bind, mtr, traceroute, iperf3, nmap; dmidecode, lm_sensors, bolt, parted, mdadm, ndctl, lvm2, xfsprogs, f2fs-tools, hdparm, ddrescue, efibootmgr; gvfs with its smb, nfs, mtp, gphoto2, afc and dnssd backends, sshfs, gocryptfs; alsa-utils |
| **Not in `/usr`** | Browsers, office suites, Steam and every other GUI app outside the KDE standard set: Flatpak. Downloadable and usable later: Android apps, Node, Python, Conda, Rust, Go and other App Center kinds: Asima App Center, Asima Setup or the person's own install |

**How apps get in:**

| Engine | In `/usr` | State | Out of the box |
| --- | --- | --- | --- |
| Flatpak | `flatpak`, `xdg-desktop-portal-kde` | `@flatpak` | Flathub set up, no apps installed |
| AppImage | `fuse2`, `fuse3` | `@home` | Asima App Center keeps them in `~/Applications` with a menu entry (D56) |
| Snap (D28) | `snapd` (pinned AUR revision, built in stage 12) with AppArmor profiles | `@var` | `snapd.socket` on, starts when first used |
| Nix (D28) | Nix daemon, `@nix` mount | `@nix` | `nix-daemon.socket` on; Asima App Center → Nix (D56) |
| Waydroid (D28) | `waydroid` | `@var` | Android is downloaded when set up in Asima App Center (D56) |

**KDE standard out of the box:** Plasma with System Settings, Discover (Flatpak only) with Flatpak
permission settings, System Monitor, printing, Plasma Vault, remote desktop (KRdp) and the welcome
app; Dolphin, Ark, Filelight, Konsole, Kate, Okular, Gwenview, Spectacle, Elisa, Haruna, KCalc, KDE
Connect, KWallet Manager, Help Center. **Left out on purpose:** KDE Partition Manager (it can
repartition Asima OS's write-once disk), Kup (Asima Setup's Maintenance area suggests backup apps),
plasma-firewall (Asima Shield is the firewall) and the rest of KDE Gear; they are one click away in
Discover. KDE full would
add 2.2 GB and 374 packages to every image and update file (KDE standard: 666 packages, 3.8 GB).

**Signed system extensions (D55):** programs can be added to `/usr` without changing the verified
image, as `systemd-sysext` images, and only signed ones are used. `asimaos-sysext.service` takes
the place of systemd's own units (`systemd-sysext.service` and `systemd-confext.service` are
masked, as they would also merge folders and change `/etc`): before merging it opens every image
in `/etc/extensions`, `/run/extensions`, `/var/lib/extensions` and `/usr/local/lib/extensions`
under the policy `root=signed+absent:usr=signed+absent`, which sets dm-verity up with the image's
signature, checked against the build's Secure Boot certificate (`/usr/lib/verity.d/asimaos.crt`)
or one an administrator added in `/etc/verity.d`. Folders, other files and images that fail are
moved to `/var/lib/asimaos/refused-extensions` with the reason, and Asima OS Manager → Security
lists them. An extension fits every Asima OS of its level (`SYSEXT_LEVEL=1` in os-release);
`builder/make-sysext NAME DIR`, run from the repository root, makes a signed one from a folder with a `usr/` tree.

## 12. Self-maintenance

| Service | Schedule | Job |
| --- | --- | --- |
| `asimaos-scrub.timer` | weekly (on AC power) | `btrfs scrub`: checks all data, repairs metadata from its second copy, lists damaged files so they can be restored from a backup or a snapshot |
| `fstrim.timer` | weekly | TRIM through LUKS to the SSD |
| `asimaos-balance.timer` | monthly (on AC power) | Gives back block groups under 20 % use (`-dusage=20 -musage=20`) |
| `asimaos-ssd-audit.timer` | weekly | Logs SSD wear (SMART `data_units_written`, SATA attribute 241, `percentage_used`) |
| `asimaos-snapshot.timer` | daily | Snapshots of `/home` and of the settings and accounts when one is due (daily, weekly, monthly or off, `/etc/asimaos/snapshots.conf`); the newest 14 kept, only 2 while free space is under 15 % |
| zram + `systemd-oomd` | always | Compressed swap in memory (as big as the memory, at most 8 GiB, zstd); closes the app that keeps memory under heavy pressure (Fedora's defaults) |
| Emergency reserve | every start | Section 5 |

Before every update `asimaos-updaterd` takes read-only snapshots of `@home`, `@data`, `@var` and
`@root` in `@snapshots/update/<version>/` (the last two updates kept). Restoring a backup puts one
person's folder into a new `Restored YYYY-MM-DD` folder in their home; nothing is overwritten. The
scrub, balance and SSD jobs are `/usr/lib/asimaos/asimaos-maintenance` and write
`/var/lib/asimaos/maintenance/*.json` for Asima OS Manager → Health.

## 13. Hardware support and virtual machines

**Extra kernel modules (D55, D80, stage 16):** v4l2loopback (one virtual camera, which video apps see
only while a program such as OBS Studio sends to it; it loads at start-up), vhba with CDEmu
(virtual CD/DVD drives for disc images, for older games; for the person at the computer),
xpadneo, xone's adapter part (below), zenergy (AMD processors' power use), ayn-platform (the AYN
Loki handhelds' fans and lights), **OpenRazer** (Razer mice, keyboards and laptops: `razerkbd`,
`razermouse`, `razerkraken`, `razeraccessory`), **TUXEDO/Clevo** (`tuxedo_keyboard`, `clevo_acpi`/
`wmi`, fans, sensors, backlights, ITE controllers, `tuxi_acpi`, `uniwill_wmi`) and racing wheels
(`new-lg4ff` for Logitech, `hid-tmff2` for Thrustmaster, `hid-fanatecff` for Fanatec). The kernel's
own drivers cover the other families (`check-kernel` warns if one is missing): Steam Deck/Steam
Controller `hid-steam`; ROG Ally/Xbox Ally/Flow `asus-armoury`/`asus-wmi`; Legion Go/Go S/Go 2
`hid-lenovo-go`/`hid-lenovo-go-s`; MSI Claw `hid-msi`/`msi-ec`; GPD `gpd-fan`/`gpd-pocket-fan`;
AYANEO `ayaneo-ec`; OneXPlayer/AOKZOE `hid-oxp`/`oxpec`; Lenovo, Dell, HP, Acer, Gigabyte,
System76, Framework/ChromeOS and Intel Apple platform drivers; Surface aggregator/HID/fan/temp/
battery/charger; Wacom, goodix, Elan and HID multitouch touch devices; UVC and Intel IPU6/IPU7
cameras. The modules are built against the image's own kernel with the same snapshot's
`linux-headers` and signed with the build's Secure Boot key like NVIDIA's, so they load under
lockdown too. The out-of-tree ones aren't promised to build on every new kernel: when one doesn't,
the build goes on without it and lists it in `build/out/modules-missing.txt` (that maker's devices
fall back to the kernel's driver where one exists); v4l2loopback and vhba are Arch's own packages
for that kernel and must build. The DKMS hook cannot leave unsigned copies behind: stage 16
removes any `updates/dkms` before it builds its signed modules.

**Game controllers of every kind (D55):** every wired controller and 2.4 GHz receiver that speaks
XInput, Xbox 360, Xbox One and Series ones included, has the kernel's own `xpad` (XInput devices
it doesn't know by ID are taught to it by `70-asimaos-controllers.rules` from their USB interface,
class ff/5d/01); racing wheels have their own drivers (Logitech `hid-logitech-new`/new-lg4ff,
Thrustmaster `hid-tmff-new`/hid-tmff2 with its `usb-tminit-new` initialiser, Fanatec
`hid-fanatec`) and `joyutils` supplies `evdev-joystick` for their udev rules; `dualsensectl`
controls DualSense LEDs, rumble and adaptive triggers; Microsoft's Xbox Wireless Adapter and what pairs with it has `xone`
(`xone_dongle` and the `xone_gip` drivers; if `xone` ever stops building on a new kernel, only the
adapter is affected); a wired Xbox One-type pad that `xpad` doesn't know (class ff/47/d0, still
without a driver after a few seconds) is given to xone's wired driver, that pad only
(`asimaos-gip-fallback@.service`, `new_id`; the driver is built without a device list, so it never
takes a pad `xpad` drives, D7; the adapter is taken from the Wi-Fi driver `mt76x2u`, which knows its chip, by that rule
alone, so USB Wi-Fi sticks with the chip keep their driver); Xbox controllers over Bluetooth have
`xpadneo`; PlayStation, Nintendo and DirectInput controllers the kernel's `hid-playstation`,
`hid-nintendo` and `hid-generic`. The adapter's firmware
is Microsoft's: Asima Gaming downloads it from Windows Update when the person asks (the files and
SHA-256 sums xone's own install uses) into `/var/lib/asimaos/firmware`, where the kernel also looks
(`firmware_class.path` on the boot image's command line).

**Small hardware settings** (`udev/rules.d/70-asimaos-hardware.rules`, `modprobe.d/asimaos-hardware.conf`):
the Wi-Fi follows the rules of the time zone's country (`asimaos-wifi-country`, at start, when a
Wi-Fi device appears and when the time zone changes); the sound chip saves power only on battery
(`asimaos-audio-power`), so speakers don't pop on mains power; USB drives get a 16 MiB write cache
each, so a copy shows its real progress and the drive is safe to pull out soon after; an NVIDIA
chip powers down when unused (runtime D3, `NVreg_DynamicPowerManagement=0x02`, Turing and newer
laptops); Framework laptops' charge limit through their embedded controller; no PC-speaker beep;
IPv6 privacy addresses (NetworkManager). A service that won't stop is stopped after 10 s instead
of 90 s (`system.conf.d`, `user.conf.d`); Asima OS's own long jobs keep their own time (updates and
the maintenance service 5 minutes, a backup 15, a snapshot 2).

**Per-model device fixes** (`asimaos-quirks.service`, at every start): each file in
`/usr/share/asimaos/quirks/*.quirk` names the models it is for (`match` on the DMI fields, glob
patterns) and what it sets (`sysfs PATH VALUE`, `module NAME`), in one place, coming and going
with the image. A fix is added only once it is checked on that model.

**Device families and their control (D80):** ASUS laptops, ROG handhelds and Flow tablets use
`asusctl`/`rog-control-center` (`asusd` starts from udev when `asus-nb-wmi`, `asus-armoury` or
`asus-wmi` appears); Razer devices use `openrazer-daemon` (D-Bus activated) with its own device
rules and group; TUXEDO NB02 laptops use TUXEDO's modules while other Uniwill laptops keep
mainline `uniwill_laptop` (a conditional modprobe rule); System76's firmware daemon is enabled but
its `ExecCondition` lets it run only on System76 DMI; ThinkPad/IdeaPad, Dell, HP, Acer, MSI,
Gigabyte, Framework (`cros_charge_control` with `probe_with_fwk_charge_control=1`) and Intel Apple
laptops use mainline drivers and sensors; Surface tablets use the mainline surface aggregator,
HID, fan, temperature, battery and charger modules; Wacom tablets use `libwacom` and the kernel's
Wacom drivers. `70-asimaos-gaming.rules` opens hidraw to the seat user for gamepads of Valve, Sony,
Nintendo, 8BitDo, Hori, Microsoft, Logitech, Thrustmaster, Fanatec, Razer, PowerA and PDP.
Printers and scanners run through CUPS, HPLIP, Gutenprint, brlaser/splix, Epson ESC/P-R,
foomatic-db, `cups-pk-helper`, `bluez-cups`, SANE and `sane-airscan`; monitors and TV remotes
through `ddcutil`/`ddcui` (DDC/CI rule), `read-edid`, `libdisplay-info` and the CEC rule with
`libcec`; cameras through UVC and Intel IPU6/IPU7 with `libcamera` and `pipewire-libcamera`.
Two families still need a kernel other than Arch's `linux` (D23): Intel MacBooks with the T2
security chip, and older Surface tablets whose touch/pen uses IPTS.

**"Command not found"** in the terminal (`/usr/lib/asimaos/command-not-found.bash`, read by
`/etc/bash.bashrc`): offline, it says where a program can come from (Asima App Center's search,
`asimaos-appcenter --search NAME`; a container), whether an installed Flatpak app has that name,
and, for another system's package manager (pacman, apt, dnf…), why Asima OS has none.

**Flatpak apps' caches in memory (D55, off unless switched on in Asima App Center):** a tmpfs at
`/run/asimaos/appcache` with its own limit (15 % of the memory), a folder per person made as they
sign in (`user@.service` drop-in), and per app the person's own Flatpak override:
`XDG_CACHE_HOME` there and access to that folder only. Game launchers and Bottles keep their
caches on the disk.

| Hardware | Support |
| --- | --- |
| AMD and Intel GPUs | Mesa, Vulkan and OpenGL |
| NVIDIA GTX 16xx / RTX 20xx and newer | nvidia-open, prebuilt by Arch; a release is blocked until Flathub has the matching driver extension |
| Older NVIDIA | nouveau (OpenGL) and NVK (Vulkan): desktop fine, gaming weak |
| Laptops with two GPUs | switcheroo-control, nvidia-prime |
| Handhelds and consoles | InputPlumber profiles + kernel drivers (Steam Deck, ROG Ally/Xbox Ally/Flow, Legion Go/Go S/Go 2, MSI Claw, GPD, AYANEO, OneXPlayer/AOKZOE, Zotac Zone, AYN, Acer Atlas 8, Konkr, OrangePi); TDP/fan via asus-armoury, amdgpu power cap and hwmon; Asima Gaming's Handheld page |
| Laptops | ASUS (asusctl/asusd), Razer (OpenRazer), TUXEDO/Clevo (stage 16), System76 (firmware daemon on System76 DMI), Lenovo/ThinkPad/IdeaPad, Dell, HP, Acer, MSI, Gigabyte, Framework and Intel Apple via mainline; sensors, fans and power through hwmon, power-profiles-daemon, thermald, CoolerControl |
| Tablets and 2-in-1s | Surface aggregator/HID/fan/temp/battery/charger; Wacom (libwacom + kernel); goodix/Elan/uclogic/hid-multitouch touch; iio-sensor-proxy; Lenovo Yoga/Tablet modules |
| PCs and motherboards | hwmon (nct6775, nct6683, it87, asus-ec/wmi, gigabyte-wmi), lm_sensors, CoolerControl, OpenRGB/Solaar rules, bolt (Thunderbolt) |
| Controllers and wheels | xpad/xpadneo/xone, hid-playstation/hid-nintendo/hid-steam, hid-logitech, racing wheels new-lg4ff/hid-tmff2/hid-fanatecff, dualsensectl, joyutils, InputPlumber, Asima OS's controller rules and uinput |
| Printers and scanners | CUPS, HPLIP, Gutenprint, brlaser, splix, Epson ESC/P-R, foomatic-db, cups-pk-helper, bluez-cups, SANE, sane-airscan |
| Monitors, TV and cameras | ddcutil/ddcui + DDC/CI rule, read-edid, libdisplay-info, libcec + CEC rule; UVC, Intel IPU6/IPU7, libcamera, pipewire-libcamera |
| Not covered by Arch's kernel | Intel MacBooks with T2 (out-of-tree t2linux kernel), older Surface IPTS touch (out-of-tree); D23 keeps Arch's `linux` |
| RGB lights the kernel drives | Asima Setup → Maintenance → OpenRGB (D69) |
| A second GPU for virtual machines | Asima OS Manager; the IOMMU from a signed boot add-on, only on PCs that use it |

**Asima OS in a virtual machine (D22):** QEMU/KVM (virt-manager, GNOME Boxes, Proxmox), VirtualBox,
VMware and Hyper-V. The VM must start in UEFI mode (VirtualBox "Enable EFI", VMware "UEFI", Hyper-V
"Generation 2"); with Secure Boot on, the Asima OS key is approved once on the blue screen (Hyper-V:
the "Microsoft UEFI Certificate Authority" template). At least 4 GB RAM and a 48 GB disk. The
initramfs has no `autodetect`, so the virtual disk drivers (virtio, AHCI, NVMe, VMware PVSCSI,
Hyper-V storvsc) are always there; graphics use virtio-gpu, vmwgfx and hyperv_drm. The guest tools
start only inside their own kind of VM (`ConditionVirtualization=` or their device), and so do the
desktop agents of VirtualBox and VMware (user-unit drop-ins).
