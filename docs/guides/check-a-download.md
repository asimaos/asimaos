# Check a download

A check takes a minute and tells you two things: that the file is complete, and that it really
comes from the Asima OS project. Asima Hub does both for you when it downloads; for a file from the
website or a mirror, check it yourself before you write it to a USB stick.

Next to every release's ISO and update file are:

| File | What it is |
| --- | --- |
| `SHA256SUMS` | The checksum of each file of the release |
| `SHA256SUMS.sig` | A signature over `SHA256SUMS`, made with the release key |
| `asimaos-release-key.txt` and `.pem` | The release key, with its fingerprint (Asima OS Cosmic: `asimaos-cosmic-release-key.…`, its own key) |

## 1. Check that the key is the project's

The release key's fingerprint is published on the website's Download page, in the release notes
and in the source code's repository. Compare it with the `Fingerprint` line in
`asimaos-release-key.txt`. They must be the same, character for character.

## 2. Check that the checksums are genuine

With OpenSSL (Linux and macOS have it; on Windows it comes with Git for Windows):

```bash
openssl pkeyutl -verify -pubin -inkey asimaos-release-key.pem -rawin \
    -in SHA256SUMS -sigfile SHA256SUMS.sig
```

It prints `Signature Verified Successfully`. On Asima OS, this does the same:

```bash
aosupd verify-file --key /usr/share/asimaos/keys/release.pub SHA256SUMS
```

## 3. Check the file

On Linux:

```bash
sha256sum --check --ignore-missing SHA256SUMS
```

It prints `OK` after the file's name. On macOS, `shasum -a 256 FILE`; on Windows, in PowerShell,
`Get-FileHash FILE`. Then compare the result with the file's line in `SHA256SUMS`.

If anything doesn't match, don't use the file: download it again, from another mirror if you can.

## Update files need no check on Asima OS

Asima Updater checks an update file's signature itself, and refuses any file that isn't a genuine
update for the flavour installed.
