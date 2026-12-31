//! The battery's health over the months (asimaos-battery-log.timer), read from the kernel (sysfs).
//! The charge limit isn't Asima OS Manager's: KDE System Settings → Power Management sets it (one owner
//! per setting). Fan and power modes stay with power-profiles-daemon; the handheld power limit is Asima
//! Gaming's (asimaos-gamingd), and RGB lighting is OpenRGB's (D69, Flathub).

use anyhow::Result;
use asimaos_svc::Root;
use std::fs;
use std::path::{Path, PathBuf};

fn read(p: &Path) -> Option<String> {
    fs::read_to_string(p).ok().map(|s| s.trim().to_string())
}

fn entries(dir: &Path) -> Vec<PathBuf> {
    let mut v: Vec<PathBuf> = fs::read_dir(dir).map(|rd| rd.flatten().map(|e| e.path()).collect()).unwrap_or_default();
    v.sort();
    v
}

fn all_batteries(root: &Root) -> Vec<PathBuf> {
    entries(&root.path("/sys/class/power_supply"))
        .into_iter()
        .filter(|p| read(&p.join("type")).as_deref() == Some("Battery"))
        .collect()
}

// ───────────────────────────────────────────────────────────────────────── battery health history

/// The battery's health, one line a day (asimaos-battery-log.timer): "2026-12-01 87.4 312", the
/// date, what it holds in % of what it held new, and its charge cycles ("-" when the battery
/// doesn't count them). Asima OS Manager draws it. About three years are kept.
pub const BATTERY_HISTORY: &str = "/var/lib/asimaos/battery-history";

pub fn log_health(root: &Root) -> Result<()> {
    // The computer's own battery, not a mouse's or a controller's.
    let Some(bat) = all_batteries(root).into_iter().find(|b| read(&b.join("scope")).as_deref() != Some("Device"))
    else {
        return Ok(());
    };
    let num = |f: &str| read(&bat.join(f)).and_then(|s| s.parse::<f64>().ok());
    let (full, design) = match (num("energy_full"), num("energy_full_design")) {
        (Some(f), Some(d)) => (f, d),
        _ => match (num("charge_full"), num("charge_full_design")) {
            (Some(f), Some(d)) => (f, d),
            _ => return Ok(()),
        },
    };
    if design <= 0.0 || full <= 0.0 {
        return Ok(());
    }
    let health = full / design * 100.0;
    let cycles = num("cycle_count").filter(|c| *c > 0.0).map_or("-".to_string(), |c| (c as i64).to_string());
    let today = asimaos_svc::date_string(asimaos_svc::today());
    let file = root.path(BATTERY_HISTORY);
    let old = read(&file).unwrap_or_default();
    let new = format!("{today} {health:.1} {cycles}");
    let mut lines: Vec<&str> = old.lines().filter(|l| !l.is_empty() && !l.starts_with(&today)).collect();
    lines.push(&new);
    let from = lines.len().saturating_sub(1100);
    fs::create_dir_all(file.parent().unwrap())?;
    fs::write(&file, lines[from..].join("\n") + "\n")?;
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn health_history() {
        let dir = std::env::temp_dir().join(format!("md-{}-{:?}", std::process::id(), std::thread::current().id()));
        let _ = fs::remove_dir_all(&dir);
        let bat = dir.join("sys/class/power_supply/BAT0");
        fs::create_dir_all(&bat).unwrap();
        fs::write(bat.join("type"), "Battery\n").unwrap();
        fs::write(bat.join("energy_full"), "43700000\n").unwrap();
        fs::write(bat.join("energy_full_design"), "50000000\n").unwrap();
        fs::write(bat.join("cycle_count"), "312\n").unwrap();
        let root = Root(dir.clone());
        log_health(&root).unwrap();
        log_health(&root).unwrap(); // once a day: the second replaces the first
        let text = fs::read_to_string(root.path(BATTERY_HISTORY)).unwrap();
        assert_eq!(text.lines().count(), 1);
        assert!(text.ends_with(" 87.4 312\n"), "{text}");
        let _ = fs::remove_dir_all(dir);
    }
}
