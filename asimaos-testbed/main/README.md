# Main Asima OS test tree

Main Asima OS tests only. Shared helper scripts belong in `../common`.

```text
main/
├── README.md
├── boot-test.py       QEMU boot/install/update/rescue tests
├── run-qemu.sh        manual QEMU runner
└── services/          service and GUI against service end-to-end tests
```

Real Main signing keys are checked from `asimaos/asimaos-main/build/keys/` with `../common/keys-check.sh main`;
never commit key contents here.