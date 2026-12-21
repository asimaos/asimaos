# Asima OS builder and tester

One front door for both Asima OS editions:

- **Asima OS (Main)** — Arch Linux with KDE Plasma and the newest kernel, for advanced users.
- **Asima OS Cosmic LTS** — Arch Linux with COSMIC and the long-term kernel, for people who want
  it to work out of the box and keep working for years.

Both editions share one codebase (`asimaos-shared/`), one builder and one tester (D71).

```text
asimaos/
├── build.sh            the builder: asks "1. Cosmic LTS  2. Main", then builds that edition
├── test.sh             the tester: asks the edition, then the suite
├── asimaos-builder/
│   ├── editions.sh     the edition menu (read by build.sh and test.sh)
│   └── profiles/       one profile per edition: number, names, folder, test suites
├── asimaos-shared/     what both editions share: services, apps, engines, system files and
│                       builder/ (lib.sh, run-stages.sh and the shared stages 40–80)
├── asimaos-lts/        Cosmic LTS: its settings, desktop part, own system files and stages
├── asimaos-main/       Main: its settings, desktop part, own system files and stages
└── asimaos-testbed/    the shared tests
```

## Build

```bash
./build.sh                   # the menu: 1. Cosmic LTS, 2. Main
./build.sh lts               # every stage of Cosmic LTS
./build.sh main 40 50 60     # only these stages of Main
./build.sh lts --list        # the stages, and where each comes from
```

Each edition's own `build.sh` prepares its builder image and runs the stages: the edition's own
(`builder/stages/`) and the shared ones (`asimaos-shared/builder/stages/`), in numerical order. An
edition's own stage with the same number replaces the shared stage. What differs between the
editions is in `builder/asimaos.conf` and `builder/desktop.sh`; the shared helpers are in
`asimaos-shared/builder/` (`lib.sh` lists what each edition provides). Build logs are kept in
`asimaos-builder/logs/` (not in git).

## Test

```bash
./test.sh                    # the menu: the edition, then the suite
./test.sh main services      # each service end to end, each app against its service
./test.sh lts vm             # Cosmic LTS's disk image in a virtual machine
./test.sh main --list        # the suites of an edition
```

The suites an edition has are in its profile (`asimaos-builder/profiles/*.profile.toml`). VM suites
need a finished build of that edition.

## Long runs

Builds and VM tests can take hours; run them as user units so they outlive the terminal, and run
only one Podman container or virtual machine at a time:

```bash
systemd-run --user --unit=asimaos-build --collect --working-directory="$PWD" ./build.sh lts
```
