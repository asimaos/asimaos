/* pam_asimaos_face: sign in by looking at the camera, and approve administrator tasks with a
 * fingerprint or a face chosen in the Asima OS password dialog (asimaos-faced, io.github.asimaos.Face1).
 *
 *   auth  sufficient  pam_asimaos_face.so use=login     login manager (infrared cameras only)
 *   auth  required    pam_asimaos_face.so use=unlock    lock screen: its Face button (kde-face)
 *   auth  sufficient  pam_asimaos_face.so use=admin     polkit-1: the dialog's fingerprint/face token
 *   auth  sufficient  pam_asimaos_face.so use=greeter   COSMIC (Asima OS Cosmic LTS): its login and
 *                                                      lock screens share one PAM service
 *                                                      (cosmic-greeter). The login screen
 *                                                      (greetd, as root) is use=login; the lock
 *                                                      screen, which runs as the person and starts
 *                                                      asking the moment it locks, has no face
 *                                                      button to start the camera, so it steps aside
 *   auth  requisite   pam_asimaos_face.so use=fingerprint a gate before pam_fprintd on the lock screen
 *                                                      (kde-fingerprint; Cosmic LTS's "login"): only
 *                                                      for the person themself (never a text console's
 *                                                      login, as root), once they signed in since the
 *                                                      start, while "Unlocking the screen" is on
 *   auth  [success=done ignore=2 authinfo_unavail=ignore default=die]
 *                     pam_asimaos_face.so use=choice   COSMIC's lock screen (Cosmic LTS: Arch's "login"
 *                                                      service). It asks as soon as the screen locks
 *                                                      and has no face or fingerprint button, so the
 *                                                      password question is asked here, saying that
 *                                                      Enter alone unlocks with the face or the
 *                                                      finger: a typed password goes on to pam_unix
 *                                                      (PAM_AUTHTOK, try_first_pass; PAM_IGNORE skips
 *                                                      the finger's two lines); Enter alone tries the
 *                                                      face here, then the finger's lines follow
 *                                                      (PAM_AUTHINFO_UNAVAIL). Nothing set up, right
 *                                                      after a start, the switch off, or root:
 *                                                      PAM_IGNORE, straight to the password
 *   session optional  pam_asimaos_face.so              notes that the person signed in (login screen)
 *
 * Never right after a restart (asimaos-official, 10 December 2026): until the person has signed in once since
 * the computer started, with the password, neither the face nor the fingerprint opens anything. The
 * session part notes each sign-in that was checked (authenticated through this same service, so not
 * the sign-ins a login screen makes by itself: game mode, the first start's set-up) in
 * /run/asimaos/signed-in/UID, in RAM, gone at the next start; the face's uses and the fingerprint's
 * gate look for it. (Before, the face could sign in right after a start unless AFTER_RESTART=no in
 * face.conf; that setting no longer counts.)
 *
 * login/unlock: a normal webcam never signs in at the login screen; it unlocks the screen and
 * approves admin tasks with two blinks (D47). Without a face set up, the module steps aside and the
 * password is asked as usual.
 *
 * admin (D37): nothing is looked at unless the person tapped the fingerprint or face button of the
 * Asima OS password dialog. The dialog then gets a one-time token from asimaos-faced, which checked
 * the finger or face as root, and sends it in place of the password. This module reads the
 * answer: a token is handed back to asimaos-faced (ConsumeToken); anything else is a password and
 * stays for pam_unix (try_first_pass), so other password dialogs and sudo work as before.
 * A token is only good from the dialog process that asked for it: polkit's helper runs as a
 * socket-activated service, so the process at the other end of its socket (SO_PEERCRED) is the
 * dialog; asimaos-faced compares it with the one the token was given to.
 */
#define _GNU_SOURCE   /* struct ucred */
#define PAM_SM_AUTH
#define PAM_SM_SESSION
#include <security/pam_ext.h>
#include <security/pam_modules.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <syslog.h>
#include <systemd/sd-bus.h>

#define TOKEN_PREFIX "asimaos-admin-token:"

#define SIGNED_IN "/run/asimaos/signed-in"
/* PAM data: this conversation checked who signs in (pam_sm_authenticate ran). */
#define CHECKED "pam_asimaos_face_checked"

/* Whether USER signed in since the computer started (pam_sm_open_session noted it). */
static int signed_in(const char *user)
{
    struct passwd *pw = getpwnam(user);
    char path[96];
    struct stat st;
    if (!pw)
        return 0;
    snprintf(path, sizeof path, SIGNED_IN "/%u", (unsigned)pw->pw_uid);
    return stat(path, &st) == 0;
}

/* /etc/asimaos/face.conf: LOGIN=no or UNLOCK=no switches a use off (Asima OS Manager writes it). */
static int setting_on(const char *name)
{
    FILE *f = fopen("/etc/asimaos/face.conf", "re");
    char line[128], key[32];
    int enabled = 1;
    snprintf(key, sizeof key, "%s=no", name);
    if (!f)
        return 1;
    while (fgets(line, sizeof line, f))
        if (strncmp(line, key, strlen(key)) == 0)
            enabled = 0;
    fclose(f);
    return enabled;
}

/* The password dialog this conversation belongs to: the peer of polkit's helper socket, or the
 * helper's parent when polkit starts it directly (older polkit, setuid helper). */
static unsigned requester(void)
{
    struct ucred cred;
    socklen_t len = sizeof cred;
    if (getsockopt(STDIN_FILENO, SOL_SOCKET, SO_PEERCRED, &cred, &len) == 0 && cred.pid > 0)
        return (unsigned)cred.pid;
    return (unsigned)getppid();
}

static int admin(pam_handle_t *pamh, const char *user)
{
    const char *answer = NULL;
    sd_bus *bus = NULL;
    sd_bus_message *reply = NULL;
    sd_bus_error error = SD_BUS_ERROR_NULL;
    int valid = 0, r;

    /* Asks the usual "Password:" question; the answer stays as PAM_AUTHTOK for pam_unix. */
    if (pam_get_authtok(pamh, PAM_AUTHTOK, &answer, NULL) != PAM_SUCCESS || !answer)
        return PAM_AUTHINFO_UNAVAIL;
    if (strncmp(answer, TOKEN_PREFIX, strlen(TOKEN_PREFIX)) != 0)
        return PAM_IGNORE;   /* a password */

    if (sd_bus_open_system(&bus) < 0)
        return PAM_AUTH_ERR;
    r = sd_bus_call_method(bus, "io.github.asimaos.Face1", "/io/github/asimaos/Face1", "io.github.asimaos.Face1",
                           "ConsumeToken", &error, &reply, "ssu", user, answer, requester());
    if (r >= 0)
        r = sd_bus_message_read(reply, "b", &valid);
    if (r < 0)
        pam_syslog(pamh, LOG_NOTICE, "admin token not checked: %s", error.message ? error.message : strerror(-r));
    sd_bus_error_free(&error);
    sd_bus_message_unref(reply);
    sd_bus_flush_close_unref(bus);
    /* A token is never a password: don't let pam_unix try it. */
    pam_set_item(pamh, PAM_AUTHTOK, NULL);
    if (r >= 0 && valid) {
        pam_syslog(pamh, LOG_INFO, "administrator task approved by fingerprint or face for %s", user);
        return PAM_SUCCESS;
    }
    return PAM_AUTH_ERR;
}

/* asimaos-faced looks at the person in front of the camera for USER (VerifyFor; use "login" or
 * "unlock"): PAM_SUCCESS when it is them, PAM_AUTH_ERR when not, PAM_AUTHINFO_UNAVAIL when it can't
 * (no face set up, no camera, …: the password then). */
static int look(pam_handle_t *pamh, const char *user, const char *use)
{
    sd_bus *bus = NULL;
    sd_bus_message *reply = NULL;
    sd_bus_error error = SD_BUS_ERROR_NULL;
    int match = 0, r;

    if (sd_bus_open_system(&bus) < 0)
        return PAM_AUTHINFO_UNAVAIL;
    {
        char *kind = NULL;
        sd_bus_get_property_string(bus, "io.github.asimaos.Face1", "/io/github/asimaos/Face1", "io.github.asimaos.Face1",
                                   "CameraKind", NULL, &kind);
        pam_info(pamh, kind && strcmp(kind, "webcam") == 0 ? "Look at the camera and blink twice…"
                                                            : "Look at the camera to sign in…");
        free(kind);
    }
    r = sd_bus_call_method(bus, "io.github.asimaos.Face1", "/io/github/asimaos/Face1", "io.github.asimaos.Face1",
                           "VerifyFor", &error, &reply, "ss", user, use);
    if (r >= 0)
        r = sd_bus_message_read(reply, "b", &match);
    if (r < 0 && !sd_bus_error_has_name(&error, "io.github.asimaos.Face1.NoFace"))
        pam_syslog(pamh, LOG_NOTICE, "face sign-in unavailable: %s", error.message ? error.message : strerror(-r));
    sd_bus_error_free(&error);
    sd_bus_message_unref(reply);
    sd_bus_flush_close_unref(bus);
    if (r < 0)
        return PAM_AUTHINFO_UNAVAIL;
    return match ? PAM_SUCCESS : PAM_AUTH_ERR;
}

/* COSMIC's lock screen (use=choice, see the top of this file). */
static int choice(pam_handle_t *pamh, const char *user)
{
    sd_bus *bus = NULL;
    sd_bus_message *reply = NULL;
    const char *method = NULL;
    char *answer = NULL;
    int face = 0, finger = 0, r;

    if (getuid() == 0 || !setting_on("UNLOCK") || !signed_in(user))
        return PAM_IGNORE;
    /* What this person can unlock with besides the password (asimaos-faced asks fprintd). */
    if (sd_bus_open_system(&bus) < 0)
        return PAM_IGNORE;
    r = sd_bus_call_method(bus, "io.github.asimaos.Face1", "/io/github/asimaos/Face1", "io.github.asimaos.Face1",
                           "AdminMethods", NULL, &reply, "s", user);
    if (r >= 0 && sd_bus_message_enter_container(reply, 'a', "s") >= 0) {
        while (sd_bus_message_read(reply, "s", &method) > 0) {
            if (strcmp(method, "face") == 0)
                face = 1;
            else if (strcmp(method, "fingerprint") == 0)
                finger = 1;
        }
    }
    sd_bus_message_unref(reply);
    sd_bus_flush_close_unref(bus);
    if (!face && !finger)
        return PAM_IGNORE;

    r = pam_prompt(pamh, PAM_PROMPT_ECHO_OFF, &answer, "%s",
                   face && finger ? "Password, or press Enter for your face or fingerprint"
                   : face         ? "Password, or press Enter to look at the camera"
                                  : "Password, or press Enter for your fingerprint");
    if (r != PAM_SUCCESS || !answer) {
        free(answer);
        return PAM_CONV_ERR;
    }
    if (answer[0] != '\0') {
        /* A password: pam_unix checks it (try_first_pass). */
        r = pam_set_item(pamh, PAM_AUTHTOK, answer);
        explicit_bzero(answer, strlen(answer));
        free(answer);
        return r == PAM_SUCCESS ? PAM_IGNORE : PAM_CONV_ERR;
    }
    free(answer);
    if (face && look(pamh, user, "unlock") == PAM_SUCCESS)
        return PAM_SUCCESS;
    return PAM_AUTHINFO_UNAVAIL;   /* the finger next (its gate and pam_fprintd), then the password */
}

PAM_EXTERN int pam_sm_authenticate(pam_handle_t *pamh, int flags, int argc, const char **argv)
{
    const char *user = NULL, *use = "login";
    (void)flags;

    for (int i = 0; i < argc; i++)
        if (strncmp(argv[i], "use=", 4) == 0)
            use = argv[i] + 4;
    /* Whatever the answer, this sign-in is being checked: its session may be noted (below). */
    pam_set_data(pamh, CHECKED, (void *)CHECKED, NULL);
    if (pam_get_user(pamh, &user, NULL) != PAM_SUCCESS || !user)
        return PAM_USER_UNKNOWN;
    if (strcmp(use, "admin") == 0)
        return admin(pamh, user);
    if (strcmp(use, "fingerprint") == 0)
        return getuid() != 0 && setting_on("UNLOCK") && signed_in(user) ? PAM_SUCCESS : PAM_AUTH_ERR;
    if (strcmp(use, "choice") == 0)
        return choice(pamh, user);
    if (strcmp(use, "greeter") == 0) {
        if (getuid() != 0)
            return PAM_IGNORE;   /* COSMIC's lock screen: the password */
        use = "login";
    }
    if (!setting_on(strcmp(use, "unlock") == 0 ? "UNLOCK" : "LOGIN"))
        return PAM_IGNORE;

    /* The first sign-in since the computer started: the password (asimaos-official, 10 December 2026). */
    if (!signed_in(user))
        return PAM_IGNORE;

    return look(pamh, user, use);
}

PAM_EXTERN int pam_sm_setcred(pam_handle_t *pamh, int flags, int argc, const char **argv)
{
    (void)pamh; (void)flags; (void)argc; (void)argv;
    return PAM_SUCCESS;
}

/* A session opened after a checked sign-in (the login screen, as root): the person signed in since
 * the start. A session the login screen opened by itself (no pam_authenticate) is not noted. */
PAM_EXTERN int pam_sm_open_session(pam_handle_t *pamh, int flags, int argc, const char **argv)
{
    const char *user = NULL;
    const void *checked = NULL;
    struct passwd *pw;
    char path[96];
    FILE *f;
    (void)flags; (void)argc; (void)argv;
    if (pam_get_data(pamh, CHECKED, &checked) != PAM_SUCCESS || !checked)
        return PAM_IGNORE;
    if (geteuid() != 0 || pam_get_user(pamh, &user, NULL) != PAM_SUCCESS || !user || !(pw = getpwnam(user)))
        return PAM_IGNORE;
    mkdir("/run/asimaos", 0755);
    mkdir(SIGNED_IN, 0755);
    snprintf(path, sizeof path, SIGNED_IN "/%u", (unsigned)pw->pw_uid);
    if ((f = fopen(path, "we")))
        fclose(f);
    return PAM_SUCCESS;
}

PAM_EXTERN int pam_sm_close_session(pam_handle_t *pamh, int flags, int argc, const char **argv)
{
    (void)pamh; (void)flags; (void)argc; (void)argv;
    return PAM_SUCCESS;
}
