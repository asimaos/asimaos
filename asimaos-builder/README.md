# Asima OS builder and tester: one front door for both editions

Asima OS comes in two editions with one vision: **Asima OS Cosmic LTS** (Arch with COSMIC and the
long-term kernel: out of the box, long-term reliability) and **Asima OS** (Main: Arch and KDE Plasma,
for advanced users). They share one codebase (`asimaos-shared/`), one builder and one tester (D71).

```text
asimaos/
├── build.sh            the builder: asks "1. Cosmic LTS  2. Main", then builds that edition
├── test.sh             the tester: asks the edition, then the suite
├── asimaos-builder/
│   ├── editions.sh     the menu (read by build.sh and test.sh)
│   └── profiles/       one profile per edition: number, names, who it is for, folder, test suites
├── asimaos-shared/     what both editions share: services, apps, engines, system files and
│                       builder/ (lib.sh, run-stages.sh and the shared stages 40–80)
├── asimaos-lts/        Cosmic LTS: its settings (builder/asimaos.conf) and its own stages
├── asimaos-main/       Main: its settings and its own stages
└── asimaos-testbed/    the tests
```

## Build

```bash
./build.sh                   # the menu: 1. Cosmic LTS, 2. Main
./build.sh lts               # or 1: every stage of Cosmic LTS
./build.sh main 40 50 60     # or 2: only these stages of Main
./build.sh lts --list        # the stages, and where each comes from
```

Each edition's own `build.sh` (in `asimaos-lts/`, `asimaos-main/`) prepares its builder image and
runs the stages: the edition's own (`builder/stages`) and the shared ones
(`asimaos-shared/builder/stages`), in the order of their numbers; an edition's own stage with the
same number as a shared one replaces it. What differs between the editions is in their
`builder/asimaos.conf` and `builder/stages/common.sh` (`asimaos-shared/builder/lib.sh` lists it).
The output of every build is also kept in `asimaos-builder/logs/`.

## Test

```bash
./test.sh                    # the menu: the edition, then the suite
./test.sh main services      # each service end to end, each app against its service
./test.sh lts vm             # Cosmic LTS's disk image in a virtual machine
./test.sh main --list        # the suites of an edition
```

The suites an edition has are in its profile (`tests`). The ones Main has and Cosmic LTS not yet
are the parity work still to do.

## Long runs

Builds and VM tests take hours; run them as user units, so they outlive the terminal, and run only
one Podman container or virtual machine at a time:

```bash
systemd-run --user --unit=asimaos-build --collect --working-directory="$PWD" ./build.sh lts
```
