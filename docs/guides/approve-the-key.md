# The blue screen: approving the Asima OS key

Secure Boot starts only what the computer trusts. Microsoft's certificate is in almost every
computer, and it trusts the first step of Asima OS's start-up (the shim). Everything after that is
signed with the Asima OS key, so once, you tell the computer that this key is yours to trust. That
happens on a blue screen called **"Perform MOK management"** (MokManager).

## When it appears

- At the first start after installing, if Secure Boot is on.
- After you chose to approve the key in Asima OS Manager → Security, or in Asima Rescue.

## What to do

1. The installer, or Asima OS Manager, shows a **code of digits**. Note it.
2. Restart. The blue screen waits ten seconds: press a key to stay on it.
3. Choose **Enroll MOK**, then **Continue**, then **Yes**.
4. Type the code and press Enter. It is digits only, so any keyboard layout works.
5. Choose **Reboot**.

If you miss the screen and the computer then won't start Asima OS, see the next section.

## If Secure Boot refuses to start Asima OS

The key is also kept on the start-up partition. On the blue screen choose **Enroll key from disk**,
then `EFI/BOOT/asimaos.der`, and confirm. Or switch Secure Boot off in the firmware settings for one
start and approve the key from Asima OS Manager.

## Your own keys instead

Asima OS Manager → Security can also put keys of this computer's own into the firmware, in place of
the blue screen's approval: for people who want only their own keys trusted. It saves the
firmware's current certificates first and asks which to keep.
