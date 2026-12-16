# Roadmap

What comes next and what is still open. What works today and every test result are in
[status.md](status.md); what each version changed is in the
[changelog](../CHANGELOG.md).

**Updated 16 December 2026.**

## Current state

| Work | State |
| --- | --- |
| Asima OS (Main) | **No complete release is published.** The `2026.12.15.1` files were built and locally tested, then removed locally and from the Internet Archive on 16 December at asimaos-official's request. SourceForge still has the small release files but not the ISO or update file, and the feed is empty. |
| Asima OS Cosmic LTS | **No release is published.** The first Arch build, `2026.12.10.1`, passed the full VM round as Beta 1.12. The later `2026.12.15.1` artifacts were removed locally and from the Internet Archive on 16 December. |
| Shared applications and services | The D69 application set and the D70 Rescue ownership proof are in source and passed the December source checks. |
| Public Hub and website | The signed source feed is empty because no release is currently published. Website deployment and public-repository publication remain separate asimaos-official-approved steps. |

## Next release work

1. **Make a new release decision.** The removed `2026.12.15.1` artifacts must not be resurrected under
   the same version; a fresh version and a fresh release upload are needed.
2. **Build and test that release** for both editions, including services, formatting, lint, QML
   checks, screenshots, installation, Secure Boot, TPM/PIN, reset, own keys, Rescue, USB repair,
   updates and Flathub/Distrobox.
3. Complete the **real-hardware matrix** that cannot be established in a VM: hybrid graphics,
   VFIO, biometrics, displays, controllers, Secure Boot and TPM/PCR behaviour, key rotation and
   tamper resistance, Rescue and USB repair.
4. Publish only after the release is built, tested and approved: upload the large files, verify
   both hosts, publish the signed feed, then the website. Public repository publication is a
   separate asimaos-official-approved step.

## Owner decisions still open

- the public repository layout now that Main and Cosmic LTS share source;
- whether and when to accept update files signed by another builder;
- two-factor authentication before adding organisation members;
- any further additions to the read-only system image;
- keeping the encrypted signing-key archive off this PC;
- the remaining real-hardware failures listed in the bug ledger.

## Later work

- FIDO2 or other hardware security keys for sign-in, once there is a key to test with;
- a stronger kernel-only disk-guard policy, beyond the current mounted-device restriction and
  userspace command guard;
- repeatable-build comparison and broader fault injection for update files;
- a release pipeline that promotes a tested snapshot to stable only after the VM and hardware
  gates.
