# Asima OS shared test tree

One test tree for both Asima OS editions. Since D71 both are built on Arch by one builder, so the same
suites test both: `asimaos/test.sh lts|main SUITE` builds the edition's apps and services (with its
identity) and runs them against that edition (the VM tests: `boot-test.py` with `ASIMAOS_EDITION`).
Shared helpers belong under `common/`.

```text
asimaos/asimaos-testbed/
├── README.md
├── common/
│   └── keys-check.sh     checks that a product's real key files are there (never reads them)
└── main/                 the tests (both editions; the folder keeps its first name)
    ├── README.md
    ├── boot-test.py      QEMU: disk image, Secure Boot, TPM, installs, updates, Rescue, repair, reset
    ├── run-qemu.sh       manual QEMU runner
    └── services/         each service end to end, and each app against its service
```

Asima Hub's feed and product-gate tests are in the Hub's own repository (`asimaos-hub/tests/`).

Rules:

- Keep one helper implementation in `common/`, not a copy per product.
- Product-only tests stay product-only.
- Never put signing keys or secrets in this tree.
- A test that requires real keys must check for the required key names with `common/keys-check.sh`
  first. Missing real keys must stop the test; generated test keys are used only where a test says so.
- Main and LTS use separate release, Secure Boot and TPM keys. Shared tests validate identity and
  separation; they never share private keys.
