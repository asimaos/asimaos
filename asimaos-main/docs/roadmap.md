# Roadmap

What comes next and what is still open. What works today and every test result are in
[status.md](status.md); what each version changed is in the
[changelog](../CHANGELOG.md).

**Updated 21 December 2026.**

## Current state

| Work | State |
| --- | --- |
| Asima OS (Main) | **2026.12.20.1 is out** (Stable 1.12), built and tested in the full 20–21 December VM round. |
| Asima OS Cosmic LTS | **2026.12.20.1 is out** (Stable 1.12.1), built and tested in the same VM round; real-hardware validation remains open. |
| Shared applications and services | The D69 application set and the D70 Rescue ownership proof passed the full 20–21 December round for both editions. |
| Public Hub and website | The signed feed and website carry 2026.12.20.1 for both editions; Asima Hub 1.12.2 is released separately on GitHub Releases; the SourceForge mirror is pending. |

## Next work

1. Complete the **real-hardware matrix** that cannot be established in a VM on `2026.12.20.1`:
   hybrid graphics, VFIO, biometrics, displays, controllers, Secure Boot and TPM/PCR behaviour, key
   rotation and tamper resistance, Rescue and USB repair.
2. Run a **whole-system V2/V3 update chain** and forced-fault replay on `2026.12.20.1` for both
   editions.
3. Work through the remaining items under "Decisions still open".

## Decisions still open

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
