//! The settings reset and old-version cleanup when an update changes flavour (Main ↔ Cosmic):
//! at the next start the initramfs restores the changed /etc settings, the new version's
//! `asimaos-reset-settings.service` moves each person's desktop settings aside (their files stay),
//! and after the new version starts well the old versions are removed (`flavour-switch` marker).

use anyhow::{Context, Result};
use std::io::Write;
use std::path::Path;

pub const RESET_ETC: &str = "reset-settings-etc";
pub const RESET_PEOPLE: &str = "reset-settings";
pub const FLAVOUR_SWITCH: &str = "flavour-switch";

/// What "Reset settings" leaves as it is in /etc. A `*` matches within one part of the path; a
/// folder keeps everything in it.
const RESET_KEEP: [&str; 32] = [
    // The accounts (and their backup copies) and this installation.
    "passwd",
    "passwd-",
    "shadow",
    "shadow-",
    "group",
    "group-",
    "gshadow",
    "gshadow-",
    "subuid",
    "subgid",
    "machine-id",
    "crypttab",
    "fstab",
    "asimaos/install.conf",
    // The computer's name, the language, the keyboard, the time zone and the clock.
    "hostname",
    "machine-info",
    "locale.conf",
    "vconsole.conf",
    "X11/xorg.conf.d/00-keyboard.conf",
    "localtime",
    "adjtime",
    // Wi-Fi, VPN and the other networks; this computer's SSH identity; certificates added by hand.
    "NetworkManager/system-connections",
    "ssh/ssh_host_*",
    "ca-certificates/trust-source",
    // Backups made before Asima OS left them to Pika Backup (D69): their settings and password stay,
    // so they can still be restored with restic by hand.
    "asimaos/backup.conf",
    "asimaos/restic.pw",
    // Virtual machines and the graphics card kept for them.
    "libvirt",
    "asimaos/passthrough.conf",
    "systemd/system/user@.service.d/90-asimaos-passthrough.conf",
    "systemd/user.conf.d/90-asimaos-passthrough.conf",
    // The installed snaps' mounts and services.
    "systemd/system/snap*",
    "systemd/system/*/snap*",
];

/// `*` matches any run of characters within one path part.
pub fn glob(pattern: &str, name: &str) -> bool {
    match pattern.split_once('*') {
        None => pattern == name,
        Some((head, tail)) => {
            name.len() >= head.len() + tail.len()
                && name.starts_with(head)
                && (0..=name.len() - head.len())
                    .any(|i| name.is_char_boundary(head.len() + i) && glob(tail, &name[head.len() + i..]))
        }
    }
}

/// Whether `rel` (relative to /etc) is kept by the reset: it is a kept path or inside one.
pub fn kept(rel: &str) -> bool {
    let parts: Vec<&str> = rel.split('/').collect();
    RESET_KEEP.iter().any(|k| {
        let keep: Vec<&str> = k.split('/').collect();
        parts.len() >= keep.len() && keep.iter().zip(&parts).all(|(k, p)| glob(k, p))
    })
}

/// Whether the folder `rel` holds a kept path (so it is walked, not reset as a whole).
fn holds_kept(rel: &str) -> bool {
    let parts: Vec<&str> = rel.split('/').collect();
    RESET_KEEP.iter().any(|k| {
        let keep: Vec<&str> = k.split('/').collect();
        keep.len() > parts.len() && keep.iter().zip(&parts).all(|(k, p)| glob(k, p))
    })
}

fn walk(dir: &Path, rel: &str, out: &mut Vec<String>) -> Result<()> {
    let mut names: Vec<String> = std::fs::read_dir(dir)
        .with_context(|| format!("{} could not be read", dir.display()))?
        .filter_map(|e| e.ok().map(|e| e.file_name().to_string_lossy().into_owned()))
        .collect();
    names.sort();
    for name in names {
        let r = if rel.is_empty() { name.clone() } else { format!("{rel}/{name}") };
        if kept(&r) {
            continue;
        }
        let path = dir.join(&name);
        let is_dir = path.symlink_metadata().is_ok_and(|m| m.is_dir());
        if is_dir && holds_kept(&r) {
            walk(&path, &r, out)?;
        } else {
            out.push(r);
        }
    }
    Ok(())
}

/// The /etc changes a reset undoes: every entry of the overlay's upper directory but the kept
/// ones, as paths relative to /etc.
pub fn etc_plan(upper: &Path) -> Result<Vec<String>> {
    let mut out = Vec::new();
    if upper.is_dir() {
        walk(upper, "", &mut out)?;
    }
    Ok(out)
}

fn valid_username(name: &str) -> bool {
    let mut c = name.chars();
    matches!(c.next(), Some('a'..='z' | '_'))
        && name.len() <= 32
        && c.all(|ch| ch.is_ascii_lowercase() || ch.is_ascii_digit() || ch == '_' || ch == '-')
}

/// The people whose own desktop settings the reset moves aside: accounts with a /home folder.
pub fn people(passwd: &str) -> Vec<String> {
    passwd
        .lines()
        .filter_map(|line| {
            let f: Vec<&str> = line.split(':').collect();
            let uid = f.get(2)?.parse::<u32>().ok()?;
            let home = *f.get(5)?;
            let name = *f.first()?;
            ((1000..60000).contains(&uid) && home.starts_with("/home/") && valid_username(name))
                .then(|| name.to_string())
        })
        .collect()
}

fn write_flag(flags: &Path, name: &str, body: &str) -> Result<()> {
    std::fs::create_dir_all(flags)?;
    let path = flags.join(name);
    let tmp = flags.join(format!(".{name}.tmp"));
    let mut f = std::fs::File::create(&tmp)?;
    f.write_all(body.as_bytes())?;
    f.sync_all()?;
    std::fs::rename(tmp, path)?;
    Ok(())
}

/// Schedules the flavour-switch reset for the next start: changed /etc settings go back to the
/// new version's defaults, every person's desktop settings are moved aside before the login screen
/// (files, accounts, networks and the rest stay), and `version` is marked to remove the old
/// versions after its first good start.
pub fn schedule_flavour_reset(upper: &Path, passwd: &str, flags: &Path, version: &str) -> Result<()> {
    std::fs::create_dir_all(flags).with_context(|| format!("can't make {}", flags.display()))?;
    let plan = etc_plan(upper)?;
    if !plan.is_empty() {
        let mut body = String::new();
        for rel in &plan {
            body.push_str(rel);
            body.push('\n');
        }
        write_flag(flags, RESET_ETC, &body)?;
    }
    let people = people(passwd);
    if !people.is_empty() {
        let mut body = String::new();
        for name in &people {
            body.push_str(name);
            body.push('\n');
        }
        write_flag(flags, RESET_PEOPLE, &body)?;
    }
    write_flag(flags, FLAVOUR_SWITCH, &format!("{version}\n"))?;
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reset_keeps_accounts_and_choices() {
        for p in [
            "passwd",
            "shadow",
            "group",
            "gshadow",
            "subuid",
            "subgid",
            "machine-id",
            "crypttab",
            "fstab",
            "asimaos/install.conf",
        ] {
            assert!(kept(p), "{p}");
        }
        assert!(glob("ssh_host_*", "ssh_host_ed25519_key") && !glob("ssh_host_*", "sshd_config"));
        assert!(glob("snap*", "snap-hello-42.mount") && glob("a*b*c", "aXbYc") && !glob("a*b", "ab_"));
        let d = std::env::temp_dir().join(format!("asimaos-reset-flags-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        let upper = d.join("overlay/etc/upper");
        for f in [
            "passwd",
            "shadow",
            "hostname",
            "locale.conf",
            "kernel/cmdline",
            "asimaos/install.conf",
            "asimaos/shield.conf",
            "asimaos/restic.pw",
            "NetworkManager/NetworkManager.conf",
            "NetworkManager/system-connections/home.nmconnection",
            "ssh/sshd_config.d/50-asimaos.conf",
            "ssh/ssh_host_ed25519_key",
            "systemd/system/multi-user.target.wants/sshd.service",
            "systemd/system/multi-user.target.wants/snap-hello-42.mount",
            "systemd/system/snap-hello-42.mount",
            "libvirt/qemu/win11.xml",
            "scx_loader/config.toml",
        ] {
            let p = upper.join(f);
            std::fs::create_dir_all(p.parent().unwrap()).unwrap();
            std::fs::write(p, "x").unwrap();
        }
        assert_eq!(
            etc_plan(&upper).unwrap(),
            [
                "NetworkManager/NetworkManager.conf",
                "asimaos/shield.conf",
                "kernel",
                "scx_loader",
                "ssh/sshd_config.d",
                "systemd/system/multi-user.target.wants/sshd.service",
            ]
        );
        let passwd = "root:x:0:0::/root:/bin/bash\nasha:x:1000:1000:Asha:/home/asha:/bin/bash\n";
        assert_eq!(people(passwd), vec!["asha".to_string()]);
        let flags = d.join("flags");
        schedule_flavour_reset(&upper, passwd, &flags, "2027.01.02.1").unwrap();
        assert!(std::fs::read_to_string(flags.join(FLAVOUR_SWITCH)).unwrap().contains("2027.01.02.1"));
        assert!(std::fs::read_to_string(flags.join(RESET_PEOPLE)).unwrap().contains("asha"));
        assert!(std::fs::read_to_string(flags.join(RESET_ETC)).unwrap().contains("asimaos/shield.conf"));
        let _ = std::fs::remove_dir_all(&d);
    }
}
