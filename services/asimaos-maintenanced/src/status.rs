//! Everything Asima OS Manager's system pages show, as one JSON object: storage, security,
//! snapshots, the staged reset, the /etc files waiting to be restored, and the versions in the
//! start menu.

use crate::{crashes, etc, schedule, security};
use asimaos_svc::{cmd, snapshots, system, version, Root};
use asimaos_update::boot;
use serde_json::{json, Value};
use std::fs;

pub async fn status(root: &Root, pool: &str) -> Value {
    let home = system::pool_path(root);
    let data = root.path(system::DATA);
    let reset = data.join("flags/reset.json");
    // The versions and the start menu (moved from Asima Updater, Stable 1.12).
    let menu = asimaos_svc::versions::status(root);
    json!({
        "contract": asimaos_svc::CONTRACT,
        // Your changed /etc files whose factory default changed with an update.
        "etcNewDefaults": std::fs::read_to_string(root.path("/var/lib/asimaos/etc-new-defaults"))
            .unwrap_or_default()
            .lines()
            .map(String::from)
            .collect::<Vec<_>>(),
        "version": system::running_version(root),
        "displayVersion": version::display(&system::running_version(root)),
        // "FROM STEPS_FROM" when the settings come from a version older than the last update's
        // migration steps reach (D52).
        "settingsBehind": std::fs::read_to_string(root.path(etc::SETTINGS_BEHIND)).ok().map(|s| s.trim().to_string()),
        "storage": {
            "total": asimaos_svc::total_bytes(&home),
            "free": asimaos_svc::free_bytes(&home),
            "reserve": root.path("/run/initramfs/reserve/.emergency_ballast").is_file(),
        },
        "security": security::status(root).await,
        "snapshots": match snapshots::Pool::open(root, pool).await {
            Ok(p) => Value::Array(p.list()),
            Err(_) => Value::Array(Vec::new()),
        },
        "snapshotSchedule": schedule::get(root),
        // When the self-maintenance runs (Stable 1.12).
        "window": crate::window::get(root),
        // The last Asima Rescue USB stick made since the service started.
        "rescueStick": crate::rescuestick::status(),
        "crashes": crashes::list(root),
        "rescue": system::esp(root).join(boot::UKI_DIR).join(boot::RESCUE_UKI).is_file(),
        // The start menu at every start, or only while a key is held (the default, Stable 1.12),
        // and the person's order of its entries (2026-12-02).
        "menuShown": boot::menu_shown(&system::esp(root)),
        "startOrder": boot::order(&system::esp(root)).map(boot::Place::name),
        "reset": {
            "prepared": reset.is_file(),
            "scheduled": reset.is_file() && fs::read_to_string(&reset).is_ok_and(|t| t.contains("\"scheduled\": true")),
        },
        "restoreScheduled": etc::scheduled(root),
        "settingsReset": root.path(etc::RESET_PEOPLE).is_file(),
        // Every version with its place in the start menu; the one that didn't finish starting
        // (D58: { version, tries }) while the backup runs; a settings rollback planned for the
        // next start.
        "versions": menu["versions"],
        "unfinished": menu["unfinished"],
        "settingsRollback": menu["settingsRollback"],
        "tools": {
            "mokutil": cmd::exists("mokutil"),
            "cryptenroll": cmd::exists("systemd-cryptenroll"),
            "bootctl": cmd::exists("bootctl"),
        },
    })
}
