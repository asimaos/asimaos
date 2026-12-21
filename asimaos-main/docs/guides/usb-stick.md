# Make a USB stick

The ISO becomes a USB stick that starts the live system: try Asima OS there, then install it. Any
stick of 8 GB or more will do. **Everything on the stick is erased.**

The ISO is a whole-disk image: it is written to the stick as it is, not copied onto it as a file.

## With Asima Hub (Linux, and Windows 10/11 builds)

Asima Hub downloads the ISO, writes it and checks the stick afterwards, so you know it is good.

1. **Download**: choose the edition, see what Asima OS will do on this computer, then
   **Download the ISO**. Already have an ISO? Skip to the next step.
2. **USB stick**: choose the ISO. One from the website or a mirror can be chosen with **Choose an
   ISO file…**; Asima Hub checks it against the release list first and writes only a genuine one.
3. Choose the stick, then **Write to the stick** and type `ERASE`. It asks for your password,
   writes the ISO, then reads the whole stick back and compares it. Only then is the stick ready.

## With other tools

| Tool | Runs on | How |
| --- | --- | --- |
| Fedora Media Writer | Windows, macOS, Linux | Choose "Select .iso file", the ISO, the stick, then Write |
| balenaEtcher | Windows, macOS, Linux | Flash from file, the ISO, the stick, then Flash |
| Rufus | Windows | Choose the ISO; when it asks, choose **DD Image mode** |
| GNOME Disks | Linux | Select the stick, then the menu → "Restore Disk Image…" and the ISO |
| `dd` | Linux | Below |

With `dd`, find the stick's name first (`lsblk`; the stick is the one of its size, for example
`/dev/sdb`) and make sure it is the stick: `dd` erases whatever disk it is given.

```bash
sudo dd if=asimaos-VERSION-x86_64.iso of=/dev/sdX bs=4M conv=fsync oflag=direct status=progress
```

[Check the download](check-a-download.md) before you write it: a damaged ISO makes a stick that
fails in strange ways.

## Starting a computer from the stick

Plug the stick in, switch the computer on and press the key for its start menu at once. It is
often **F12**, **F11**, **F8** or **Esc**; the firmware's first screen usually says which. Choose
the stick (its name, or "UEFI: …"). Then see [Install Asima OS](install.md).

If the computer starts its old system instead, the firmware may start from the internal disk
first, or the stick may not be allowed: look in the firmware settings (often **F2** or **Del** at
the start) for the boot order and for UEFI start-up.
