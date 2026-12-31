# Asima OS (KDE) test tree

The tests of Asima OS (KDE): `./test.sh` builds the product's apps and services with
`builder/apps-build.sh` and runs their suites; the VM suites boot the built images in QEMU with
`testbed/boot-test.py`.

```text
testbed/
├── TESTING.md
├── boot-test.py      QEMU: disk image, Secure Boot, TPM, installs, updates, Rescue, repair, reset
├── run-qemu.sh       manual QEMU runner
├── keys-check.sh     checks that the product's real key files are there (never reads them)
└── services/         service and GUI end-to-end tests
```

Examples:

```bash
./test.sh --list
./test.sh services
./test.sh vm-secureboot
python3 testbed/boot-test.py --iso
testbed/run-qemu.sh build/out/asimaos-<version>-x86_64.iso
```

Rules:

- Never put signing keys or secrets in this tree.
- A test that requires real keys must check for the required key names with `testbed/keys-check.sh`
  first. Missing real keys must stop the test; generated test keys are used only where a test says so.
- Asima Hub's feed and product-gate tests are in the Hub's own repository (`asimaos-hub/tests/`).
