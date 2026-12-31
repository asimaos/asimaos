//! The versions of Asima OS on this computer and the start menu: which run, which are current and
//! the backup, the files of versions that left the menu, and changing which one starts. Asima
//! Updater's service writes new versions (an update); Asima OS Manager's service shows them and
//! changes the start menu (Stable 1.12: the Versions page moved there). One change of the start
//! menu at a time across both: [`lock_start_menu`].

use crate::{efi, system, version, Root};
use anyhow::{bail, Context, Result};
use asimaos_update::boot;
use serde_json::{json, Value};
use std::collections::BTreeSet;
use std::fs::{self, File};

pub use crate::system::{esp, SLOTS};

/// A copy of each version's boot image stays next to its system image (`<slots>/boot/`), so
/// "Repair this computer" on the USB stick can rebuild a lost or damaged ESP without
/// losing a version.
pub const BOOT_COPIES: &str = "boot";
/// The failed version whose changes to the system go back at the next start.
pub const ROLLBACK_FLAG: &str = "/run/initramfs/data/flags/rollback";
/// Held while a service changes the start menu (see [`lock_start_menu`]).
pub const START_MENU_LOCK: &str = "/run/lock/asimaos-start-menu.lock";

/// Versions with an image in the slots or an entry in the start menu, newest first.
pub fn installed_versions(root: &Root) -> Vec<String> {
    let mut v: BTreeSet<String> = boot::entries(&esp(root)).into_iter().map(|e| e.version).collect();
    if let Ok(rd) = fs::read_dir(root.path(SLOTS)) {
        for e in rd.flatten() {
            let n = e.file_name().to_string_lossy().into_owned();
            if let Some(ver) = n.strip_prefix("usr_").and_then(|r| r.strip_suffix(".erofs")) {
                if version::valid(ver) {
                    v.insert(ver.to_string());
                }
            }
        }
    }
    let mut v: Vec<String> = v.into_iter().collect();
    v.sort_by(|a, b| version::compare(b, a).unwrap_or(std::cmp::Ordering::Equal));
    v
}

/// Removes every version that is neither in the start menu nor running: its images, its boot
/// image and its staged parts. The menu holds the current version and its backup (and a failed
/// update until the next one), so two working versions stay, as the design says.
pub fn prune(root: &Root, running: &str) -> Result<Vec<String>> {
    let keep: BTreeSet<String> =
        boot::entries(&esp(root)).into_iter().map(|e| e.version).chain([running.to_string()]).collect();
    let mut removed = Vec::new();
    for ver in installed_versions(root).into_iter().filter(|v| !keep.contains(v)) {
        for f in [format!("usr_{ver}.erofs"), format!("verity_{ver}.img")] {
            let _ = fs::remove_file(root.path(SLOTS).join(f));
        }
        let _ = fs::remove_dir_all(root.path(SLOTS).join("staged").join(&ver));
        let _ = fs::remove_file(esp(root).join(boot::UKI_DIR).join(boot::uki_name(&ver)));
        let _ = fs::remove_file(root.path(SLOTS).join(BOOT_COPIES).join(boot::uki_name(&ver)));
        removed.push(ver);
    }
    // Leftovers of interrupted writes of versions that are gone.
    if let Ok(rd) = fs::read_dir(root.path(SLOTS)) {
        for e in rd.flatten() {
            let n = e.file_name().to_string_lossy().into_owned();
            if n.ends_with(".partial") && !keep.iter().any(|v| n.contains(v.as_str())) {
                let _ = fs::remove_file(e.path());
            }
        }
    }
    Ok(removed)
}

/// Every version with its place in the start menu and its boot state, as the apps show them.
pub fn status(root: &Root) -> Value {
    let running = system::running_version(root);
    let selected = efi::string(root, "LoaderEntrySelected", efi::LOADER).unwrap_or_default();
    let oneshot = efi::string(root, "LoaderEntryOneShot", efi::LOADER).unwrap_or_default();
    let esp = esp(root);
    let entries = boot::entries(&esp);
    let slots = root.path(SLOTS);

    let versions: Vec<Value> = installed_versions(root)
        .into_iter()
        .map(|v| {
            let entry = entries.iter().find(|e| e.version == v);
            let uki_present = esp.join(boot::UKI_DIR).join(boot::uki_name(&v)).is_file();
            let image = slots.join(format!("usr_{v}.erofs"));
            let size: u64 = [image.clone(), slots.join(format!("verity_{v}.img"))]
                .iter()
                .filter_map(|p| fs::metadata(p).ok())
                .map(|m| m.len())
                .sum();
            let installed = fs::metadata(&image)
                .ok()
                .and_then(|m| m.modified().ok())
                .and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok())
                .map(|d| d.as_secs());
            json!({
                "version": v,
                "display": version::display(&v),
                "running": v == running,
                "image": image.is_file() && slots.join(format!("verity_{v}.img")).is_file(),
                // current / backup / failed in the start menu (none: not in the menu any more)
                "role": entry.map(|e| e.role.name()),
                "bootable": entry.is_some() && uki_present,
                // No counter left in the entry's name means systemd-bless-boot marked it good.
                "blessed": entry.is_some_and(|e| e.blessed()),
                "triesLeft": entry.and_then(|e| e.tries.map(|t| t.0)),
                "triesDone": entry.and_then(|e| e.tries.map(|t| t.1)),
                "booted": entry.is_some_and(|e| selected == e.id()),
                "nextOnce": entry.is_some_and(|e| oneshot == e.id()),
                "size": size,
                "installed": installed,
            })
        })
        .collect();
    // D58: the new version used up its tries and the backup runs, until the person chooses.
    let unfinished =
        boot::unfinished(&esp, &running).map(|e| json!({ "version": e.version, "tries": e.tries.map_or(0, |t| t.1) }));

    json!({
        "contract": crate::CONTRACT,
        // Settings go back at the next start to before the update to this version.
        "settingsRollback": fs::read_to_string(root.path(ROLLBACK_FLAG)).unwrap_or_default().trim(),
        "version": running,
        "displayVersion": version::display(&running),
        "versions": versions,
        "unfinished": unfinished,
        // Free space for updates, on the pool that holds the slots.
        "free": crate::free_bytes(&root.path(SLOTS)).unwrap_or(0),
        "rescue": esp.join(boot::UKI_DIR).join(boot::RESCUE_UKI).is_file(),
    })
}

/// One change of the start menu at a time across the services (an update being written by Asima
/// Updater's service, a version made current by Asima OS Manager's): an exclusive lock, held while
/// the returned file stays open. `None` when another change holds it.
pub fn lock_start_menu(root: &Root) -> Result<Option<File>> {
    use std::os::fd::AsRawFd;
    let path = root.path(START_MENU_LOCK);
    if let Some(dir) = path.parent() {
        fs::create_dir_all(dir)?;
    }
    let f = fs::OpenOptions::new().create(true).truncate(false).write(true).open(&path)?;
    // SAFETY: flock on a descriptor this function owns; it is released when the file closes.
    if unsafe { libc::flock(f.as_raw_fd(), libc::LOCK_EX | libc::LOCK_NB) } == 0 {
        return Ok(Some(f));
    }
    let e = std::io::Error::last_os_error();
    if e.raw_os_error() == Some(libc::EWOULDBLOCK) {
        Ok(None)
    } else {
        Err(e.into())
    }
}

/// Opens the slots read-write in the calling service's private mount namespace only (its unit has
/// PrivateMounts=yes); everyone else keeps seeing them read-only. Nothing to do in test mode.
pub async fn slots_writable(root: &Root, writable: bool) -> Result<()> {
    if !root.is_system() {
        return Ok(());
    }
    let opts = if writable { "remount,rw,bind" } else { "remount,ro,bind" };
    crate::cmd::run("mount", &["-o", opts, SLOTS]).await.map(|_| ())
}

/// TPM unlock with systemd-pcrlock follows the start menu: a new version's boot image (and a new
/// boot loader on trial) is allowed before the restart, removed versions are taken out
/// (`/usr/lib/asimaos/asimaos-pcrlock`). Nothing happens when TPM unlock uses no pcrlock policy
/// here. A failure only means the passphrase is asked at the next start, so it never stops a change.
pub async fn refresh_tpm_policy(root: &Root) {
    if !root.is_system() {
        return;
    }
    if let Err(e) = crate::cmd::run("/usr/lib/asimaos/asimaos-pcrlock", &["refresh"]).await {
        eprintln!(
            "Asima OS: the TPM unlock policy was not updated ({e}); the passphrase may be asked at the next start"
        );
    }
}

/// The person's order of the start menu (Asima OS Manager): `order` names "current", "backup"
/// and "rescue", each once. Kept in loader.conf, so a factory reset forgets it.
pub fn set_order(root: &Root, order: &str) -> Result<()> {
    let Some(order) = boot::parse_order(order) else {
        bail!("The order must name current, backup and rescue once each")
    };
    let _lock = lock_start_menu(root)?.context("An update is being installed: try again when it's done")?;
    let esp = esp(root);
    boot::write_loader_conf(&esp, boot::menu_shown(&esp), &order)?;
    boot::apply_order(&esp)
}

/// `once`: start `version` at the next start only. Otherwise make it "current" in the start menu
/// (going back to the backup swaps the two; a version that didn't finish starting, or a failed
/// update, gets a fresh trial; keeping the backup after one that didn't finish starting makes that
/// one the failed update, D58). The caller has checked the person may.
pub async fn set_default(root: &Root, version: &str, once: bool) -> Result<()> {
    let esp = esp(root);
    let Some(entry) = boot::entries(&esp).into_iter().find(|e| e.version == version) else {
        bail!("That version isn't in the start menu")
    };
    if once {
        return crate::cmd::run("bootctl", &["set-oneshot", &entry.id()]).await.map(|_| ());
    }
    let _lock = lock_start_menu(root)?.context("An update is being installed: try again when it's done")?;
    let trying_again = entry.role == boot::Role::Current && entry.bad();
    boot::make_current(&esp, version)?;
    // Trying a version again keeps the settings it changed: the rollback planned for the next
    // start (after its fallback) is called off.
    if trying_again && fs::read_to_string(root.path(ROLLBACK_FLAG)).is_ok_and(|f| f.trim() == version) {
        let _ = fs::remove_file(root.path(ROLLBACK_FLAG));
    }
    // A failed update that gets another try pushes out the older backup.
    if slots_writable(root, true).await.is_ok() {
        let _ = prune(root, &system::running_version(root));
        let _ = slots_writable(root, false).await;
    }
    refresh_tpm_policy(root).await;
    Ok(())
}
