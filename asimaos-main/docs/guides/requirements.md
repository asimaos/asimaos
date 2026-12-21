# What your computer needs

Most 64-bit PCs from the last ten years run Asima OS: laptops, desktops and handhelds. Both
editions need the same.

| | Needed | Better |
| --- | --- | --- |
| Processor | 64-bit x86 (Intel or AMD) | Four cores or more |
| Firmware | UEFI (most PCs since 2012); the old BIOS mode isn't supported | Secure Boot available |
| Memory | 4 GB | 8 GB or more; 16 GB for games and virtual machines |
| Disk | 48 GB, a whole disk for Asima OS | An SSD of 128 GB or more |
| USB stick | 8 GB, for installing | |
| Security chip | | TPM 2.0, so the disk opens without typing the passphrase |

**Asima OS uses the whole disk you install it on.** It never shares a disk with Windows or another
system; they can stay on other disks, and the firmware's start menu picks between them.

## Graphics

- **AMD and Intel** work out of the box with the open drivers, for the desktop and for games.
- **NVIDIA GTX 16xx, RTX 20xx and newer** use NVIDIA's own driver, already in the system and
  signed so it loads with Secure Boot on.
- **Older NVIDIA cards** use the open drivers: fine for the desktop, weak for games.
- Laptops with two graphics chips work; the second one sleeps when it isn't needed.

## Check a computer before you install

**Asima Hub** checks a computer for you, on Linux and Windows 10/11 (the Windows build is new and not
yet code-signed), before you install anything: what
Asima OS will do there, and what it will switch off and why. It never refuses a computer; only
three things stop an installation, because the computer couldn't start or hold Asima OS:

- a processor that isn't 64-bit x86;
- a computer started in the old BIOS mode (the check says how to switch to UEFI);
- no disk of at least 48 GB.

Without a TPM chip the disk asks for its passphrase at every start; with Secure Boot off, unsigned
drivers are not locked out. Both are said, never hidden.

The live system on the USB stick is a good test too: start it and try the Wi-Fi, the sound, the
screen and the keyboard before installing.

## Virtual machines

Asima OS runs in QEMU/KVM (GNOME Boxes, Virtual Machine Manager), VirtualBox, VMware and Hyper-V.
Choose UEFI firmware for the virtual machine, 4 GB of memory or more and a 48 GB disk.
