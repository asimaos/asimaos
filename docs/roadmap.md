# Roadmap

What comes next and what is still open. What works today and every test result are in
[status.md](status.md); what each version changed is in the
[changelog](../CHANGELOG.md).

**Updated 31 December 2026.**

## Current state

| Work | State |
| --- | --- |
| Asima OS (KDE) | **`2027.01.02`** migration build: built cleanly, non-VM suites passed, real-hardware update confirmed; VM suites skipped for this build. Source prepared for **`2027.01.03`** (not built yet). |
| Asima OS Cosmic | **`2027.01.02`** migration build: built cleanly, non-VM suites passed, real-hardware update confirmed; VM suites skipped for this build. Source prepared for **`2027.01.03`** (not built yet): canonical id `asimaos-cosmic`; testing update (04 fixes, 05 public). |
| Products and apps | Two separate product repositories, each with its own builder and test tree (D90); all Cosmic OS apps are Rust in `apps-rust/` (D87); the KDE apps stay Qt 6 + QML. D78 Updater/Rescue, D79 native-only tools, D80 device drivers, D81 version/name/online rules, D82 Hub move, D85 three-part/Cosmic-id transition, D86 kernel user-session disk guard and D87 device layers are in source. |
| Release storage | Flat senior-folder layout on SourceForge and Internet Archive item `asimaos`: `os/latest/{kde,cosmic}/`, `os/testing/{kde,cosmic}/`, flat `os/outdated/`, `applications/asimaoshub/`. The `2027.01.02` migration files are in `os/outdated/`. |
| Public Hub and website | The website carries Important Updates for `2027.01.02` and an Upcoming section for both flavours and Asima Hub; the signed release feed still carries historical 2026.12.20.1 entries until the next regular release; Asima Hub 1.12.2 is on GitHub Releases; its SourceForge mirror is pending. |

## Next work

1. Build and test **`2027.01.03`** (both flavours) after the implementation is complete: three-part
   versions everywhere, Cosmic `asimaos-cosmic`, `MIN_FROM`
   `2027.01.02`, kernel user-session disk guard, then publish the regular release and update the
   feed/website.
2. Complete the **real-hardware matrix** for the latest images: hybrid graphics, VFIO, biometrics,
   displays, controllers, Secure Boot and TPM/PCR behaviour, key rotation and tamper resistance,
   Rescue and USB repair. The installed Cosmic `2027.01.02` laptop base use (Secure Boot, TPM
   presence, LUKS, dm-verity, `/dev/kvm`, Wi-Fi, COSMIC, development use) is recorded in
   [status.md](status.md).
3. Run a **whole-system V2/V3 update chain** and forced-fault replay for both flavours.
4. Build and test the **signed device-support extension catalogue** (D87) in both products.
5. Work through the remaining items under "Decisions still open".

## Decisions still open

- whether and when to accept update files signed by another builder;
- two-factor authentication before adding organisation members;
- any further additions to the read-only system image;
- whether Asima Hub stays (it may be retired in favour of the website; left unchanged for now);
- a device policy for system services beyond the user-session layer (D86);
- the remaining real-hardware failures listed in the bug ledger.

## Later work

- FIDO2 or other hardware security keys for sign-in, once there is a key to test with;
- a stronger disk-guard policy for system services themselves, beyond the user-session kernel
  layer, mounted-device restriction and userspace command guard;
- repeatable-build comparison and broader fault injection for update files;
- a release pipeline that promotes a tested snapshot to stable only after the VM and hardware
  gates.
