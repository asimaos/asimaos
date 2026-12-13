#!/usr/bin/env bash
# Asima Builder for Asima OS Cosmic LTS (host side): the shared builder (asimaos-shared/builder/build-edition.sh,
# D71) with this edition's settings (builder/asimaos.conf), desktop part (builder/desktop.sh) and
# overlay files (builder/rootfs).
#   ./build.sh            run all stages
#   ./build.sh 40 50 60   run only the given stages
#   ./build.sh --list     the stages, and where each comes from
# asimaos/build.sh is the front door for both editions (1. Cosmic LTS, 2. Main).
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
exec ../asimaos-shared/builder/build-edition.sh "$@"
