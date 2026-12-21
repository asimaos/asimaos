# Shared tests for both editions

The directory keeps its original `main/` name, but its suites test both Asima OS editions. Each
suite runs against the edition chosen with `ASIMAOS_EDITION` (default `main`); `asimaos/test.sh`
sets it from the edition you pick.

```text
main/
├── README.md
├── boot-test.py       QEMU: disk image, Secure Boot, TPM, installs, updates, Rescue, repair, reset
├── run-qemu.sh        manual QEMU runner
└── services/          service and GUI end-to-end tests
```

Examples:

```bash
python3 asimaos-testbed/main/boot-test.py --iso                  # Main, encrypted install
ASIMAOS_EDITION=lts python3 asimaos-testbed/main/boot-test.py --iso   # Cosmic LTS
./test.sh main services
./test.sh lts vm-secureboot
```

Shared helpers belong in `../common/`. Real signing keys are checked from the edition's `build/keys/`
with `../common/keys-check.sh main|lts`; never commit key contents or other secrets here.
