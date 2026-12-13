# Face and fingerprint

A fingerprint reader or a camera can unlock the screen and approve administrator tasks for you.
Set them up in **Asima OS Manager → Sign-in & Biometrics**. They stay on this computer: your face
and fingers are kept as numbers only it can read, never as pictures, and a factory reset deletes
them.

## Setting them up

- **A finger**: touch the reader again and again until the ring is full. More fingers can be added.
- **Your face**: an **infrared camera** (the kind for Windows Hello) is used when the computer has
  one. The set-up guides you: look straight at the camera, turn your head each way, nod, and blink.
- **A normal webcam** can be used too, after you switch it on and read the warning: a webcam sees
  only a flat picture, so it asks for two blinks each time, and it never signs you in at the login
  screen.

## Where they work

| | Fingerprint | Face (infrared) | Face (webcam) |
| --- | --- | --- | --- |
| The lock screen | Yes | Yes | Yes, with two blinks |
| Administrator tasks | Yes, with its button | Yes, with its button | Yes, with two blinks |
| The login screen | No | After the first sign-in | No |

**After every restart, the password comes first.** Until you have signed in once with your password
since the computer started, neither your face nor a finger opens anything. So someone who takes
the computer can't start it and look at a camera; it also unlocks your wallet of saved passwords.

You choose where they are used in Asima OS Manager → Sign-in & Biometrics.

## On the lock screen

- **Asima OS (KDE Plasma)**: the lock screen shows a **Face** and a **Fingerprint** button for what
  you set up.
- **Asima OS Cosmic LTS**: the lock screen asks "Password, or press Enter for your face or
  fingerprint". Type your password as usual, or press Enter and look at the camera or touch the
  reader.

## Approving administrator tasks

On Asima OS, the password dialog that approves administrator tasks has a **Fingerprint** and a
**Face** button next to the password. On Asima OS Cosmic LTS this dialog is COSMIC's own and takes
the password only.

## When it doesn't recognise you

After three failed tries, the face is paused for five minutes and the password is asked. Good
light helps a webcam; an infrared camera works in the dark. If your face changed (glasses, a beard),
add it again in Sign-in & Biometrics.
