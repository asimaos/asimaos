# Asima OS (KDE) builder and tester

This repository builds Asima OS (KDE), the KDE Plasma product of Asima OS. Asima OS Cosmic is a
separate repository (`asimaos/asimaos-cosmic`) with its own builder and test tree; both use the
same Arch base and kernel and share the Secure Boot/TPM/feed keys, while each signs its updates
with its own release key.

```text
asimaos-kde/
├── build.sh            the builder: every stage, or the named ones
├── test.sh             the tester: the test suites
├── builder/
│   ├── build.sh, run-stages.sh, common.sh, lib.sh, shared.conf
│   ├── apps-build.sh, apps-in-container.sh, Containerfile.apps   the apps/services build
│   ├── stages/         the build stages (10–80)
│   ├── Containerfile, pacman.conf.in, repart.d/, fetch-shim.sh, check-kernel, check-sbat, make-sysext
│   ├── asimaos.conf, desktop.sh, rootfs/, migrations/, broken-keys.list   this product's settings and files
│   └── BUILDING.md     this file
├── apps/               the Qt/QML apps, Asima UI and DESIGN.md
├── docs/               architecture, status, building, decisions, guides and more
├── engines/, services/, system/
└── testbed/            the test tree: boot-test.py, run-qemu.sh, services/
```

## Build

From the repository root:

```bash
./build.sh                   # every stage
./build.sh 40 50 60          # only these stages, in order
./build.sh --list            # the stages
```

`./build.sh` runs `builder/build.sh` in this repository: it prepares the builder image and runs
the stages in `builder/stages/` in numerical order, each in its own container with the repository
mounted at `/work`. This product's settings are in `builder/asimaos.conf` and its desktop part in
`builder/desktop.sh`. Build logs are kept in `build/logs/` (not in git).
`builder/apps-build.sh` builds the apps and services the same way.

## Test

From the repository root:

```bash
./test.sh --list             # the suites
./test.sh services           # each service end to end, each app against its service
./test.sh vm                 # the disk image in a virtual machine
```

VM suites need a finished build; read the options in `testbed/boot-test.py` (or `./test.sh --list`).

## Long runs

Builds and VM tests can take hours; run them as user units so they outlive the terminal, and run
only one Podman container or virtual machine at a time:

```bash
systemd-run --user --unit=asimaos-build --collect --working-directory="$PWD" ./build.sh
```
