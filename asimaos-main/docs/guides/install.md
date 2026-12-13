# Install Asima OS

You need the USB stick ([how to make it](usb-stick.md)) and a computer that meets
[what Asima OS needs](requirements.md).

**Asima OS uses the whole disk you choose, and erases it.** Copy what you want to keep to another
drive first. Other systems stay on other disks; Asima OS never shares a disk with Windows.

## 1. Start the live system

Start the computer from the USB stick. The live system starts with the desktop: you can look
around, try the Wi-Fi, the sound and the screen, and nothing is written to the computer's disks.

## 2. Open "Install Asima OS"

The installer asks only what can't change later:

1. **The disk.** Every disk is listed with its size. Choose the one for Asima OS. A computer
   with one disk and Windows on it: install on a second disk, or Windows goes.
2. **Encryption.** On, unless you switch it off. Choose the disk's **passphrase**: you type it at
   every start (until the TPM chip does it for you) with the keyboard layout shown here.
3. **Install.** The installer writes the system, then shows the **recovery key**.

## 3. Keep the recovery key

The recovery key opens the disk when the passphrase doesn't: forgotten, a keyboard that types
something else, or a TPM chip that refuses. **Write it down, or save it on your phone or another
device, before you continue.** It is shown once. See [The recovery key](recovery-key.md).

## 4. Restart

Restart and remove the stick. With Secure Boot on, a **blue screen** appears at the first start and
asks once to approve the Asima OS key: see [the blue screen](approve-the-key.md). Then the disk's
passphrase, and the first start's set-up.

## 5. The first start

The set-up asks for your language, keyboard, time zone, the computer's name and your account, which
becomes the computer's administrator. Then you sign in, and **Setup Asima** offers apps, a look and
more: see [The first start and Setup Asima](first-start.md).

After that, Asima OS Manager → Status shows that everything is in order.

## Installing next to Windows

Asima OS needs a disk of its own, so install it on a second disk. The computer's start menu (F12,
F11, F8 or Esc at the start) then chooses between them, and the firmware's settings choose which
starts by itself. Neither system can break the other.

## Repairing instead of installing

The installer also repairs an installed Asima OS: **Repair an installed Asima OS** puts back the
start-up, can install the stick's version, and keeps your files. See [Asima Rescue](rescue.md).
