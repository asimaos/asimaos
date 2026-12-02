//! When the self-maintenance runs (Stable 1.12): at the timers' own times (the default), at night
//! or in the evening, and whether the automatic backup waits for the charger ("Back up now" never
//! does). The times are drop-ins for the timers in /etc/systemd/system, so they show on the System
//! changes page like any other setting. A computer that is off at that time catches up soon after
//! its next start (the timers are persistent). The disk check and the balance always wait for the
//! charger (their units say so).

use anyhow::{ensure, Result};
use asimaos_svc::{cmd, Root};
use serde_json::{json, Value};
use std::fs;

pub const CONF: &str = "/etc/asimaos/maintenance-window.conf";
pub const WINDOWS: [&str; 3] = ["any", "night", "evening"];
/// Each self-maintenance timer and how often it runs.
const TIMERS: [(&str, &str); 5] = [
    ("asimaos-snapshot", "daily"),
    ("asimaos-backup", "daily"),
    ("asimaos-scrub", "weekly"),
    ("asimaos-balance", "monthly"),
    ("asimaos-ssd-audit", "weekly"),
];
const DROP_IN: &str = "asimaos-window.conf";

fn value(text: &str, key: &str) -> Option<String> {
    text.lines().find_map(|l| l.strip_prefix(key)?.strip_prefix('=').map(|v| v.trim().to_string()))
}

/// { window (any, night, evening), pluggedIn (the automatic backup only on the charger) }
pub fn get(root: &Root) -> Value {
    let text = fs::read_to_string(root.path(CONF)).unwrap_or_default();
    let window = value(&text, "WINDOW").filter(|w| WINDOWS.contains(&w.as_str())).unwrap_or_else(|| "any".into());
    json!({ "window": window, "pluggedIn": value(&text, "PLUGGED_IN").as_deref() == Some("yes") })
}

fn calendar(every: &str, hour: u32) -> String {
    match every {
        "daily" => format!("*-*-* {hour:02}:00:00"),
        "weekly" => format!("Mon *-*-* {hour:02}:00:00"),
        _ => format!("*-*-01 {hour:02}:00:00"),
    }
}

/// Writes or removes one drop-in.
fn drop_in(root: &Root, unit: &str, text: Option<String>) -> Result<()> {
    let dir = root.path(&format!("/etc/systemd/system/{unit}.d"));
    let file = dir.join(DROP_IN);
    match text {
        Some(t) => {
            fs::create_dir_all(&dir)?;
            fs::write(&file, t)?;
        }
        None => {
            let _ = fs::remove_file(&file);
            let _ = fs::remove_dir(&dir); // only when empty
        }
    }
    Ok(())
}

/// Whether the computer runs from the wall: a charger is in, or it has no battery at all.
pub fn on_mains(root: &Root) -> bool {
    let Ok(rd) = fs::read_dir(root.path("/sys/class/power_supply")) else { return true };
    let (mut battery, mut charger) = (false, false);
    for e in rd.flatten() {
        let read = |f: &str| fs::read_to_string(e.path().join(f)).unwrap_or_default().trim().to_string();
        match read("type").as_str() {
            "Battery" if read("scope") != "Device" => battery = true,
            "Mains" | "USB" if read("online") == "1" => charger = true,
            _ => {}
        }
    }
    charger || !battery
}

/// The automatic backup waits: the person wants it on the charger only, and it isn't in.
pub fn backup_waits(root: &Root) -> bool {
    get(root)["pluggedIn"] == true && !on_mains(root)
}

pub async fn set(root: &Root, window: &str, plugged_in: bool) -> Result<()> {
    ensure!(WINDOWS.contains(&window), "Choose any time, night or evening");
    let start = match window {
        "night" => Some(1),
        "evening" => Some(19),
        _ => None,
    };
    for (timer, every) in TIMERS {
        drop_in(
            root,
            &format!("{timer}.timer"),
            start.map(|h| {
                format!(
                    "# Asima Maintenance: the maintenance window ({window}).\n[Timer]\nOnCalendar=\nOnCalendar={}\nRandomizedDelaySec=3h\n",
                    calendar(every, h)
                )
            }),
        )?;
    }
    let conf = root.path(CONF);
    fs::create_dir_all(conf.parent().unwrap())?;
    fs::write(
        &conf,
        format!(
            "# Asima Maintenance: when the self-maintenance runs.\nWINDOW={window}\nPLUGGED_IN={}\n",
            if plugged_in { "yes" } else { "no" }
        ),
    )?;
    if root.is_system() {
        cmd::run("systemctl", &["daemon-reload"]).await?;
        let timers: Vec<String> = TIMERS.iter().map(|(t, _)| format!("{t}.timer")).collect();
        let mut args = vec!["try-restart"];
        args.extend(timers.iter().map(String::as_str));
        cmd::run("systemctl", &args).await?;
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[tokio::test]
    async fn window_drop_ins() {
        let dir = std::env::temp_dir().join(format!("asimaos-window-{}", std::process::id()));
        let root = Root(dir.clone());
        assert_eq!(get(&root)["window"], "any");
        set(&root, "night", true).await.unwrap();
        let scrub = fs::read_to_string(dir.join("etc/systemd/system/asimaos-scrub.timer.d").join(DROP_IN)).unwrap();
        assert!(scrub.contains("OnCalendar=Mon *-*-* 01:00:00"));
        assert_eq!(get(&root), json!({ "window": "night", "pluggedIn": true }));
        set(&root, "any", false).await.unwrap();
        assert!(!dir.join("etc/systemd/system/asimaos-scrub.timer.d").exists());
        assert!(set(&root, "noon", false).await.is_err());
        let _ = fs::remove_dir_all(dir);
    }
}
