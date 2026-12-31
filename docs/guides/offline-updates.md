# Updating without internet

An update is one file, so a computer that can't go online updates just as well: the file comes to
it. Asima Updater checks the file's signature before installing, so it doesn't matter where the
file has been.

## On a USB stick

On any computer with internet, Asima OS or not:

1. Open **Asima Hub** → **Updates** and choose the flavour of the computer you want to update
   (Asima OS or Cosmic).
2. **Download**, then **Show the file**. (Or download the `.aosupd` file from the website.)
3. Copy the file to a USB stick (any file system; it needs about 3 GB free).

On the Asima OS computer:

4. Plug the stick in and open the file. Asima Updater checks it and installs it.
5. Restart.

## From another Asima OS computer on the same network

With several computers, one download is enough. On the computer that has the update file:

1. Asima OS Manager → **Versions** → **Updates on this network** → **Share an update file**,
   and choose it. It is offered for the next hour.

On each of the others:

2. Asima OS Manager → **Versions** → **Updates on this network** → **Look on this network**
   finds the shared file. Download it; Asima Updater checks it and installs it.

The file is signed, so the network needs no trust: a changed file is refused like any other.
Sharing works on networks in Asima Shield's Home or Developer zone, not on Public ones
([Shield](shield.md)).

## Which file?

An update installs only on its own flavour: Asima OS (KDE)'s files are named `asimaos-…aosupd`,
Asima OS Cosmic's `asimaos-cosmic-…aosupd`. Any version normally updates straight to the newest, so
take the newest; users on builds before `2027.01.02` must update to `2027.01.02` first; `2027.01.03` supports `2027.01.02` and later.
