# Roadmap

What comes next and what is still open. What works today and every test result are in
[status.md](status.md); what each version changed is in the
[changelog](../CHANGELOG.md).

**Updated 15 December 2026.**

## Current state

| Work | State |
| --- | --- |
| Asima OS (Main) | **Stable 1.12** (`2026.12.02.1`) is published. The release rebuild ran on 15 December as `2026.12.15.1`, with the 13 December source changes; it is on asimaos-official's hardware test now. It has not been tested in a VM, published or released. |
| Asima OS Cosmic LTS | The first Arch build, `2026.12.10.1`, passed the full VM round as Beta 1.12. The source is configured as Stable 1.12.1, but that rebuild has not run, and Stable 1.12.1 has not been tested, published or released. |
| Shared applications and services | The D69 application set and the D70 Rescue ownership proof are in source and passed the December source checks. |
| Public Hub and website | The signed source feed and wording are current. Publication remains a separate asimaos-official-approved step. |

## Next release work

1. **Test `2026.12.15.1` on real hardware** (asimaos-official's round), then run the release VM round for it.
2. **Rebuild Cosmic LTS** as Stable 1.12.1, after asimaos-official's approval.
3. Run the **complete release VM round** for each rebuilt edition, including services, formatting,
   lint, QML checks, screenshots, installation, Secure Boot, TPM/PIN, reset, own keys, Rescue,
   USB repair, updates and Flathub/Distrobox.
4. Complete the **real-hardware matrix** that cannot be established in a VM: hybrid graphics,
   VFIO, biometrics, displays, controllers, Secure Boot and TPM/PCR behaviour, key rotation and
   tamper resistance, Rescue and USB repair.
5. Make the release decision separately from the build and test round. Upload, feed publication,
   website deployment and public repository publication are further asimaos-official-approved steps.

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
