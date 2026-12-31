#!/usr/bin/env bash
# Runs inside the apps builder container (see builder/apps-build.sh), in this repository
# (/asimaos/edition; its build/ gets everything made here). The apps, services and engines are
# this product's own tree at /asimaos/edition.
#   apps-in-container.sh                  build
#   apps-in-container.sh screenshots [APP]  build, then render every screen (light + dark)
#   apps-in-container.sh e2e              build, then run the installer end to end (dry run)
#   apps-in-container.sh services-test    build, then the services' unit tests and end-to-end tests
#   apps-in-container.sh translations     collect new strings into apps/i18n/*.ts
#   apps-in-container.sh qmllint          build, then Qt's QML checker over every app (must stay clean)
#   apps-in-container.sh lint             build, then the services' formatting and Clippy
#   apps-in-container.sh dist             build, then stage everything the OS image adds
#                                         in build/asimaos-dist (copied into the image by build.sh)
set -euo pipefail
cd /asimaos/edition
SRC=/asimaos/edition
BUILD=build/apps
# The test tree lives in the repository (testbed/).
ASIMAOS_TESTBED=${ASIMAOS_TESTBED:-/asimaos/edition/testbed}

cmake -S "${SRC}/apps" -B "${BUILD}" -G Ninja -DCMAKE_BUILD_TYPE=Release > build/apps-configure.log 2>&1 \
    || { cat build/apps-configure.log; exit 1; }
# Translations: CMake makes empty files at configure time; the strings are collected from
# the sources once here, and `builder/apps-build.sh translations` collects new ones later.
grep -q '<message' "${SRC}/apps/i18n/asimaos_bn.ts" 2>/dev/null || cmake --build "${BUILD}" --target update_translations > /dev/null
cmake --build "${BUILD}"

# System services (Rust): crates are cached in build/cargo, objects in build/services. The face
# models are downloaded once (pinned SHA-256) into build/models; the PAM module is plain C.
export CARGO_HOME=/asimaos/edition/build/cargo
cargo build --release --quiet --manifest-path "${SRC}/services/Cargo.toml" --target-dir build/services
bash "${SRC}/services/asimaos-faced/models/fetch.sh" build/models
gcc -shared -fPIC -O2 -Wall -Wextra -o build/services/pam_asimaos_face.so "${SRC}/services/pam/pam_asimaos_face.c" -lpam -lsystemd

# Where an app's binary is: the Qt build's.
app_bin() {
    local name=$1
    echo "${BUILD}/${name}/${name}"
}

MODE="${1:-}"
if [[ ${MODE} == qmllint ]]; then
    # Warnings fail too: the apps are kept free of them.
    out=$(cmake --build "${BUILD}" --target all_qmllint 2>&1) || { echo "${out}"; exit 1; }
    if grep -qE '^(Warning|Error):' <<<"${out}"; then echo "${out}" | grep -A2 -E '^(Warning|Error):'; exit 1; fi
    echo "qmllint: every app is clean"
    exit 0
fi
if [[ ${MODE} == translations ]]; then
    cmake --build "${BUILD}" --target update_translations
    exit 0
fi
if [[ ${MODE} == lint ]]; then
    (cd "${SRC}/services" && cargo fmt --check) || { echo "cargo fmt: the services need formatting (cargo fmt)"; exit 1; }
    cargo clippy --quiet --manifest-path "${SRC}/services/Cargo.toml" --workspace --all-targets \
        --target-dir build/services -- -D warnings
    echo "lint: the services are formatted and Clippy-clean"
    exit 0
fi
if [[ ${MODE} == dist ]]; then
    D=/asimaos/edition/build/asimaos-dist
    rm -rf "${D}"
    DESTDIR="${D}" cmake --install "${BUILD}" --prefix /usr > /dev/null
    # The installer only runs in the live session; early mount puts its entry in place there.
    mkdir -p "${D}/usr/share/asimaos/live"
    mv "${D}/usr/share/applications/io.github.asimaos.Installer.desktop" "${D}/usr/share/asimaos/live/"
    for s in asimaos-updaterd asimaos-maintenanced asimaos-managerd asimaos-gamingd asimaos-faced; do
        install -Dm0755 "build/services/release/${s}" "${D}/usr/lib/asimaos/${s}"
    done
    install -Dm0755 build/services/release/aosupd "${D}/usr/bin/aosupd"
    install -Dm0755 build/services/pam_asimaos_face.so "${D}/usr/lib/security/pam_asimaos_face.so"
    install -Dm0644 -t "${D}/usr/share/asimaos/face" build/models/face_detection_yunet_2023mar.onnx \
        build/models/face_recognition_sface_2021dec.onnx
    install -Dm0644 -t "${D}/usr/share/dbus-1/system.d" "${SRC}"/services/data/dbus/*.conf
    install -Dm0644 -t "${D}/usr/share/dbus-1/system-services" "${SRC}"/services/data/dbus/*.service
    install -Dm0644 -t "${D}/usr/lib/systemd/system" "${SRC}"/services/data/systemd/*.service "${SRC}"/services/data/systemd/*.timer
    install -Dm0644 -t "${D}/usr/share/polkit-1/actions" "${SRC}"/services/data/polkit/io.github.asimaos.policy
    install -Dm0644 -t "${D}/usr/share/mime/packages" "${SRC}"/services/data/mime/asimaos-update.xml
    install -Dm0644 -t "${D}/usr/lib/udev/rules.d" "${SRC}"/services/data/udev/*.rules
    # The services' and apps' design and contracts, named by each unit's Documentation= line.
    install -Dm0644 "${SRC}/apps/DESIGN.md" "${D}/usr/share/doc/asimaos/DESIGN.md"
    # Each app its own icon (apps/ui/assets/make-app-icons.py); the installer and update files the mark.
    for icon in Updater:updater Manager:manager Gaming:gaming SetupAsima:setupasima AppCenter:appcenter; do
        install -Dm0644 "${SRC}/apps/ui/assets/apps/${icon#*:}.svg" "${D}/usr/share/icons/hicolor/scalable/apps/io.github.asimaos.${icon%%:*}.svg"
    done
    install -Dm0644 "${SRC}/apps/ui/assets/asimaos-mark.svg" "${D}/usr/share/icons/hicolor/scalable/apps/io.github.asimaos.Installer.svg"
    install -Dm0644 "${SRC}/apps/ui/assets/asimaos-mark.svg" "${D}/usr/share/icons/hicolor/scalable/apps/asimaos.svg"   # os-release LOGO
    install -Dm0644 "${SRC}/apps/ui/assets/asimaos-mark.svg" "${D}/usr/share/icons/hicolor/scalable/mimetypes/application-x-asimaos-update.svg"
    echo "staged in build/asimaos-dist: $(find "${D}" -type f | wc -l) files, $(du -sh "${D}" | cut -f1)"
    exit 0
fi
if [[ ${MODE} == services-test ]]; then
    # A failing unit suite must fail this mode: keep cargo's own exit status and show its result lines.
    cargo_rc=0
    ASIMAOS_FACE_MODELS=/asimaos/edition/build/models cargo test --release --quiet --manifest-path "${SRC}/services/Cargo.toml" \
        --target-dir build/services > build/services-cargo-test.log 2>&1 || cargo_rc=$?
    grep -E 'test result|FAILED|panicked' build/services-cargo-test.log || true
    rc=0
    [[ ${cargo_rc} -eq 0 ]] || { echo "cargo test failed (${cargo_rc}); see build/services-cargo-test.log"; rc=1; }
    for s in updaterd maintenanced managerd gamingd; do
        bash "${ASIMAOS_TESTBED}/services/${s}-e2e.sh" "build/services/release/asimaos-${s}" || rc=1
    done
    bash "${ASIMAOS_TESTBED}/services/faced-e2e.sh" build/services/release/asimaos-faced build/models || rc=1
    # Each app against its service: Asima OS Manager against both of its services (D69).
    for pair in updater:updater maintenance:manager manager:manager gaming:gaming; do
        test=${pair%%:*} app=${pair#*:}
        bash "${ASIMAOS_TESTBED}/services/${test}-gui-e2e.sh" "$(app_bin "asimaos-${app}")" \
            "build/services/release/asimaos-${test}d" build/gui-e2e || rc=1
    done
    exit ${rc}
fi
[[ ${MODE} == screenshots || ${MODE} == e2e ]] || exit 0
ONLY="${2:-}"

export XDG_RUNTIME_DIR=/tmp/xdg-runtime && mkdir -p -m 0700 "${XDG_RUNTIME_DIR}"
export LIBGL_ALWAYS_SOFTWARE=1 QT_QPA_PLATFORM=xcb DISPLAY=:99
Xvfb :99 -screen 0 1920x1200x24 -nolisten tcp >/dev/null 2>&1 &
XVFB=$!
trap 'kill ${XVFB} 2>/dev/null || true' EXIT
sleep 1

if [[ ${MODE} == e2e ]]; then
    # Needs the installer files of an OS build (build/iso/asimaos) and its factory /etc
    # (build/rootfs/usr/share/factory/etc). No disk is touched: a sparse file stands in.
    [[ -d build/iso/asimaos && -f build/rootfs/usr/share/factory/etc/passwd ]] \
        || { echo "e2e: needs an OS build first (build/iso/asimaos, build/rootfs)"; exit 1; }
    # Sparse: the installer needs a disk of at least 48 GB.
    rm -rf /tmp/asimaos-install.* && truncate -s 64G /tmp/e2e-disk.img
    ASIMAOS_INSTALL_ENGINE="${SRC}/engines/asimaos-install" ASIMAOS_ENGINE=build/services/release/asimaos-engine \
    ASIMAOS_INSTALL_SOURCE=build/iso/asimaos \
    ASIMAOS_INSTALL_FACTORY_ETC=build/rootfs/usr/share/factory/etc ASIMAOS_INSTALL_KEEP_WORK=1 \
        "$(app_bin asimaos-installer)" --dry-run --autotest-target /tmp/e2e-disk.img \
        --size 1320x860 --screenshot /tmp/e2e-done.png --delay 9000 2>&1 \
        | grep -vE 'propagateSizeHints|XDG_RUNTIME_DIR' || true
    W=$(ls -d /tmp/asimaos-install.* 2>/dev/null | head -n1)
    U=${W}/pool/@data/overlay/etc/upper
    fails=0
    check() { if eval "$2"; then echo "  ok    $1"; else echo "  FAIL  $1"; fails=$((fails + 1)); fi; }
    # The installer asks only what can't change later; the first start's set-up asks for the
    # account, language and the rest (D59).
    check "engine staged a system"            '[[ -n ${W} && -d ${U} ]]'
    check "no account made by the installer"  '! grep -q ":x:1000:" "${U}/passwd" 2>/dev/null'
    check "the set-up signs in by itself" 'grep -qx "User=asimaos-setup" "${U}/plasmalogin.conf.d/80-asimaos-setup.conf"' 
    # Without an account from the installer, the new system's /etc/shadow is the shipped one: root
    # must be locked there (D24), and the installer must not write a shadow with root open.
    check "root stays locked (the shipped /etc)" 'grep -q "^root:!" build/rootfs/usr/share/factory/etc/shadow && { [[ ! -f ${U}/shadow ]] || grep -q "^root:!" "${U}/shadow"; }'
    check "install.conf says encrypted"       'grep -qx ENCRYPTED=yes "${U}/asimaos/install.conf"'
    check "GUI reached the Done page"         '[[ -s /tmp/e2e-done.png ]]'
    exit $(( fails > 0 ))
fi

OUT="${SRC}/apps/screenshots"
mkdir -p "${OUT}"

# shoot APP PAGE[:STATE][=NAME][@WxH] THEME → apps/screenshots/APP-PAGE[-NAME or last part of STATE]-THEME.png
# (@WxH: a taller window for a long page; 1320x860 otherwise)
shoot() {
    local app=$1 shot=$2 theme=$3 page state name suffix="" size=1320x860
    if [[ "${shot}" == *@* ]]; then size="${shot##*@}"; shot="${shot%@*}"; fi
    if [[ "${shot}" == *=* ]]; then suffix="${shot#*=}"; shot="${shot%%=*}"; fi
    page="${shot%%:*}"
    state=""
    [[ "${shot}" == *:* ]] && state="${shot#*:}"
    [[ -z ${suffix} && -n ${state} ]] && suffix="${state##*-}"
    name="${app}-${page}${suffix:+-${suffix}}-${theme}.png"
    "$(app_bin "${app}")" --demo --theme "${theme}" --page "${page}" \
        ${state:+--state "${state}"} --size "${size}" --screenshot "${OUT}/${name}" 2>&1 \
        | grep -vE 'propagateSizeHints|XDG_RUNTIME_DIR' || true
    echo "  ${name}"
}

declare -A SHOTS=(
    [asimaos-updater]="updates updates:update-ready updates:update-installing updates:update-done updates:update-error"
    [asimaos-manager]="home@1320x1010 power@1320x1500 display display:laptop biometrics biometrics:enrolling hardware@1320x1300 shield
                      home:laptop@1320x1110 biometrics:laptop biometrics:laptop-face biometrics:webcam overview health@1320x2600
                      health:health-report@1320x2600 security security:security-setup@1320x1600 security:security-pending security:security-plain
                      security:security-pin@1320x1600 security:security-keys security:security-retiring security:security-ownkeys
                      security:security-ownkeys-setup=ownkeys-setup@1320x1300 changes reset@1320x1900 reset:reset-key versions@1320x1900
                      versions:versions-unfinished@1320x1900 snapshots storage ports hardware:gpu=gpu@1320x1700"
    [asimaos-gaming]="gaming games@1320x1400 controllers@1320x1500 handheld@1320x1500 gaming:laptop"
    [asimaos-appcenter]="store store:search store:busy store:details=details@1320x1300 installed@1320x1600 updates file:file sources@1320x2600"
    [asimaos-setup-asima]="start@1320x1400 gaming@1320x1100 development@1320x1300 ai office@1320x1150 kids tools@1320x1000 containers@1320x1200 machines windows android design@1320x1150 maintenance@1320x1400"
    [asimaos-setup]="language account finish"
    [asimaos-installer]="welcome disk encryption:filled encryption:filled-plain
                        summary:filled install:installing install:error done:done done:done-filled-plain
                        repair-disk:repair-disks repair-choice:repair-probed repair-run:repair-running repair-run:repair-done
                        repair-run:repair-error"
    [asimaos-rescue]="home unlock disk:unlocked restore:unlocked settings:unlocked reinstall:unlocked keys reset:unlocked wipe
                     job:check-running=check-running job:check-done=check-done job:approve-key-done=key-done
                     job:factory-reset-done=reset-done job:wipe-running=wipe-running"
    [asimaos-polkit-agent]="dialog dialog:fingerprint dialog:error"
)

for theme in light dark; do
    for app in asimaos-updater asimaos-manager asimaos-gaming asimaos-appcenter asimaos-setup-asima asimaos-installer asimaos-rescue asimaos-setup \
               asimaos-polkit-agent; do
        [[ -z ${ONLY} || ${ONLY} == "${app}" ]] || continue
        for shot in ${SHOTS[${app}]}; do shoot "${app}" "${shot}" "${theme}"; done
    done
done
