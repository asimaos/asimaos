# Asima OS Cosmic LTS's desktop: COSMIC, from Arch's own packages (D71). The shared build stages
# call this edition's part here (asimaos-shared/builder/common.sh reads it): the login screen's unit
# (stage 30's test build breaks it on purpose) and desktop_system (stage 15), the desktop's own
# defaults. The function's body is not indented, as Asima OS's.
ASIMAOS_LOGIN_UNIT="cosmic-greeter.service"

desktop_system() {
step "The desktop: COSMIC's login screen, with face sign-in, the set-up and game mode"
# COSMIC's login screen (greetd) starts with the system, through asimaos-greetd (builder/rootfs):
# its own PAM service (/etc/pam.d/cosmic-greeter: face sign-in at the login screen, as at Asima OS's),
# and the first start's set-up and game mode signed in by themselves (D59, D55).
[[ -f ${ROOT}/usr/lib/systemd/system/cosmic-greeter.service ]] || die "COSMIC's login screen (cosmic-greeter) is not in the image"
[[ -x ${ROOT}/usr/lib/asimaos/asimaos-greetd && -f ${ROOT}/usr/lib/systemd/system/cosmic-greeter.service.d/asimaos-setup.conf ]] \
    || die "COSMIC's login screen doesn't start through asimaos-greetd"
grep -q '^-auth *sufficient *pam_asimaos_face.so *use=greeter' "${ROOT}/etc/pam.d/cosmic-greeter" 2>/dev/null \
    || die "COSMIC's login screen has no face sign-in (/etc/pam.d/cosmic-greeter)"
[[ -f ${ROOT}/usr/lib/security/pam_asimaos_face.so ]] || die "the face sign-in module is not in the image"
# COSMIC's lock screen (Arch's "login" service): Enter alone unlocks with the face or the finger (D72).
grep -q 'pam_asimaos_face.so use=choice' "${ROOT}/etc/pam.d/login" 2>/dev/null \
    || die "COSMIC's lock screen has no face or fingerprint unlock (/etc/pam.d/login)"
with_root_mounts chroot "${ROOT}" systemctl enable cosmic-greeter.service
}
