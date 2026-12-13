# Asima OS: what to do when a command isn't there (sourced by /etc/bash.bashrc; stage 15).
# Offline only: it never goes online itself (D2). It says where the program can come from (Asima
# App Center, a container) and whether an installed Flatpak app has that name.

command_not_found_handle() {
    local cmd=$1 app
    printf 'asimaos: %s: command not found\n' "${cmd}" >&2
    case ${cmd} in
    pacman|apt|apt-get|dnf|yum|zypper|yay|paru|emerge|xbps-install|apk)
        printf '  Asima OS has no package manager in the system: the system is one signed image.\n' >&2
        printf '  Apps and programs come from Asima App Center; a whole other Linux system with its %s\n' "${cmd}" >&2
        printf '  from a container: Setup Asima → Containers, then  distrobox enter NAME\n' >&2
        return 127 ;;
    esac
    # An installed Flatpak app with that name (its command is flatpak run ID).
    if command -v flatpak >/dev/null 2>&1; then
        app=$(flatpak list --app --columns=application 2>/dev/null | grep -i -m1 -E "(^|\.)${cmd//[^A-Za-z0-9_-]/}$")
        if [[ -n ${app} ]]; then
            printf '  It is installed as a Flatpak app:  flatpak run %s\n' "${app}" >&2
            return 127
        fi
    fi
    printf '  To get it: Asima App Center finds apps, Nix and Homebrew programs and developer tools:\n' >&2
    printf '      asimaos-appcenter --search %q\n' "${cmd}" >&2
    printf '  or install it in a container of another Linux system (Setup Asima → Containers).\n' >&2
    return 127
}
