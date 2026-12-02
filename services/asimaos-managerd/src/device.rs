//! Device settings through the kernel's own interfaces (sysfs), so they work the same on every
//! machine that has the hardware: the battery's charge limit. Fan and power modes stay with
//! power-profiles-daemon (one owner per setting); the handheld power limit and RGB lighting belong
//! to Asima Gaming (asimaos-gamingd).

use anyhow::{ensure, Context, Result};
use asimaos_svc::Root;
use serde_json::{json, Value};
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

// ───────────────────────────────────────────────────────────────────────── battery charge limit

/// The chosen limit, put back at every start (`asimaos-managerd --apply-battery`): some laptops forget
/// it when they restart.
pub const BATTERY_CONF: &str = "/etc/asimaos/battery.conf";

/// How this laptop limits its charge: the first of the kernel's interfaces that exists.
enum Method {
    /// A percentage: `charge_control_end_threshold` on the battery (ThinkPad, ASUS, Dell, …).
    Percent(Vec<PathBuf>),
    /// Fixed battery care, on or off, at a level the laptop decides (about 60–80 %): the battery's
    /// `charge_types` (or `charge_type`) offering "Long Life" (newer kernels: Lenovo IdeaPad and
    /// Legion, and others).
    LongLife(Vec<PathBuf>),
    /// The same through the older Lenovo ideapad driver: `conservation_mode` (0 or 1).
    Conservation(PathBuf),
}

fn all_batteries(root: &Root) -> Vec<PathBuf> {
    entries(&root.path("/sys/class/power_supply"))
        .into_iter()
        .filter(|p| read(&p.join("type")).as_deref() == Some("Battery"))
        .collect()
}

/// The battery's charge-type file that offers "Long Life", if any.
fn long_life_file(bat: &Path) -> Option<PathBuf> {
    ["charge_types", "charge_type"].iter().map(|f| bat.join(f)).find(|f| {
        read(f).is_some_and(|s| {
            let s = s.to_lowercase();
            s.contains("long life") || s.contains("long_life")
        })
    })
}

fn method(root: &Root) -> Option<Method> {
    let bats = all_batteries(root);
    let percent: Vec<PathBuf> =
        bats.iter().filter(|b| b.join("charge_control_end_threshold").exists()).cloned().collect();
    if !percent.is_empty() {
        return Some(Method::Percent(percent));
    }
    let long: Vec<PathBuf> = bats.iter().filter_map(|b| long_life_file(b)).collect();
    if !long.is_empty() {
        return Some(Method::LongLife(long));
    }
    entries(&root.path("/sys/bus/platform/drivers/ideapad_acpi"))
        .into_iter()
        .map(|d| d.join("conservation_mode"))
        .find(|f| f.exists())
        .map(Method::Conservation)
}

/// One value of battery.conf (`KEY=number`).
fn conf_value(root: &Root, key: &str) -> Option<i64> {
    read(&root.path(BATTERY_CONF))?
        .lines()
        .find_map(|l| l.strip_prefix(key)?.strip_prefix('=').map(|v| v.trim().to_string()))
        .and_then(|v| v.parse().ok())
}

/// Sets or removes one value of battery.conf, keeping the others.
fn set_conf(root: &Root, key: &str, value: Option<i64>) -> Result<()> {
    let conf = root.path(BATTERY_CONF);
    let old = read(&conf).unwrap_or_default();
    let mut lines: Vec<String> = old
        .lines()
        .filter(|l| !l.starts_with('#') && !l.trim().is_empty() && !l.starts_with(&format!("{key}=")))
        .map(String::from)
        .collect();
    if let Some(v) = value {
        lines.push(format!("{key}={v}"));
    }
    lines.sort();
    fs::create_dir_all(conf.parent().unwrap())?;
    fs::write(
        &conf,
        format!(
            "# Asima Manager: the battery's charge limit, put back at every start (LIMIT), and the limit to go\n\
             # back to after charging to 100 % once (FULL_ONCE).\n{}\n",
            lines.join("\n")
        ),
    )?;
    Ok(())
}

/// Remembers the battery's charge limit, so the next start puts it back (some laptops forget it).
/// Asima Manager sets the limit itself through KDE's own charge-limit helper (PowerDevil's, the
/// one System Settings uses: one owner per setting, Stable 1.12); this only saves what it chose.
/// `percent` below 100 is battery care on (at that level where the laptop allows one), 100 off.
pub fn remember_charge_limit(root: &Root, percent: i64) -> Result<()> {
    ensure!((50..=100).contains(&percent), "The charge limit must be between 50 and 100 %");
    // A new limit chosen while charging to 100 % once ends that.
    set_conf(root, "FULL_ONCE", None)?;
    set_conf(root, "LIMIT", Some(percent))
}

fn apply_charge_limit(root: &Root, percent: i64) -> Result<()> {
    ensure!((50..=100).contains(&percent), "The charge limit must be between 50 and 100 %");
    let on = percent < 100;
    match method(root) {
        Some(Method::Percent(bats)) => {
            for b in bats {
                fs::write(b.join("charge_control_end_threshold"), percent.to_string())
                    .with_context(|| format!("{} refused the limit", b.display()))?;
                // Batteries with charge types apply thresholds only in "Custom" (as KDE's helper
                // does): Custom while the limit is on, Standard when it is off; best effort.
                for f in ["charge_types", "charge_type"].iter().map(|f| b.join(f)) {
                    if read(&f).is_some_and(|s| s.to_lowercase().contains("custom")) {
                        let _ = fs::write(&f, if on { "Custom" } else { "Standard" });
                    }
                }
            }
        }
        Some(Method::LongLife(files)) => {
            for f in files {
                let wanted = if on { ["Long Life", "Long_Life"] } else { ["Standard", "Standard"] };
                ensure!(wanted.iter().any(|w| fs::write(&f, w).is_ok()), "{} refused battery care", f.display());
            }
        }
        Some(Method::Conservation(f)) => {
            fs::write(&f, if on { "1" } else { "0" })
                .with_context(|| format!("{} refused battery care", f.display()))?;
        }
        None => anyhow::bail!("This battery can't limit its charge"),
    }
    Ok(())
}

/// At start-up: the saved limit back on the battery (asimaos-battery.service). Charging to 100 %
/// once ends with the restart. Nothing saved, nothing done.
pub fn apply_saved(root: &Root) -> Result<()> {
    if conf_value(root, "FULL_ONCE").is_some() {
        return full_once(root, false);
    }
    match conf_value(root, "LIMIT") {
        Some(limit) => apply_charge_limit(root, limit),
        None => Ok(()),
    }
}

// ───────────────────────────────────────────────────────────────────────── charge to 100 % once

/// "Charge to 100 % this time" (Stable 1.12), for a trip: battery care is lifted until the charger
/// is unplugged or the computer restarts, then the limit it had goes back by itself. battery.conf
/// keeps that limit as FULL_ONCE while it lasts. Off: the limit goes back now.
pub fn full_once(root: &Root, on: bool) -> Result<()> {
    if on {
        let (supported, value, _) = current(root);
        ensure!(supported, "This battery can't limit its charge");
        let limit = value.filter(|v| *v < 100).context("Battery care is off: the battery already charges to 100 %")?;
        apply_charge_limit(root, 100)?;
        set_conf(root, "FULL_ONCE", Some(limit))
    } else {
        let Some(limit) = conf_value(root, "FULL_ONCE") else { return Ok(()) };
        apply_charge_limit(root, limit)?;
        set_conf(root, "FULL_ONCE", None)
    }
}

/// A charger was unplugged (udev, asimaos-battery-unplugged.service): charging to 100 % once ends,
/// unless another charger still powers the computer.
pub fn charger_unplugged(root: &Root) -> Result<()> {
    let powered = entries(&root.path("/sys/class/power_supply")).iter().any(|p| {
        matches!(read(&p.join("type")).as_deref(), Some("Mains" | "USB"))
            && read(&p.join("online")).as_deref() == Some("1")
    });
    if powered {
        return Ok(());
    }
    full_once(root, false)
}

// ───────────────────────────────────────────────────────────────────────── battery health history

/// The battery's health, one line a day (asimaos-battery-log.timer): "2026-12-01 87.4 312", the
/// date, what it holds in % of what it held new, and its charge cycles ("-" when the battery
/// doesn't count them). Asima Manager draws it. About three years are kept.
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

/// Whether the battery can limit its charge, the limit now (100: battery care off) and whether the
/// laptop decides the level itself (on or off only).
fn current(root: &Root) -> (bool, Option<i64>, bool) {
    match method(root) {
        Some(Method::Percent(bats)) => (
            true,
            bats.first()
                .and_then(|b| read(&b.join("charge_control_end_threshold")))
                .and_then(|s| s.parse::<i64>().ok()),
            false,
        ),
        Some(Method::LongLife(files)) => {
            let on = files.first().and_then(|f| read(f)).is_some_and(|s| {
                let s = s.to_lowercase();
                // "charge_types" brackets the active one; "charge_type" holds only it.
                s.contains("[long life]") || s.contains("[long_life]") || s == "long life" || s == "long_life"
            });
            (true, Some(if on { 80 } else { 100 }), true)
        }
        Some(Method::Conservation(f)) => (true, Some(if read(&f).as_deref() == Some("1") { 80 } else { 100 }), true),
        None => (false, None, false),
    }
}

pub fn status(root: &Root) -> Value {
    // value: the limit in %, 100 when battery care is off. fixed: the laptop decides the level (a
    // switch, no slider). fullOnce: charging to 100 % once, and the limit that comes back after.
    let (supported, value, fixed) = current(root);
    json!({ "chargeLimit": {
        "supported": supported, "value": value, "fixed": fixed, "fullOnce": conf_value(root, "FULL_ONCE")
    } })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn tree() -> (Root, PathBuf) {
        let dir = std::env::temp_dir().join(format!("md-{}-{:?}", std::process::id(), std::thread::current().id()));
        let _ = fs::remove_dir_all(&dir);
        let bat = dir.join("sys/class/power_supply/BAT0");
        fs::create_dir_all(&bat).unwrap();
        fs::write(bat.join("type"), "Battery\n").unwrap();
        fs::write(bat.join("charge_control_end_threshold"), "100\n").unwrap();
        (Root(dir.clone()), dir)
    }

    #[test]
    fn charge_limit() {
        let (root, dir) = tree();
        remember_charge_limit(&root, 80).unwrap();
        assert!(remember_charge_limit(&root, 20).is_err());
        apply_charge_limit(&root, 80).unwrap();
        assert_eq!(status(&root)["chargeLimit"]["value"], 80);
        assert_eq!(status(&root)["chargeLimit"]["fixed"], false);
        assert!(fs::read_to_string(root.path(BATTERY_CONF)).unwrap().contains("LIMIT=80"));
        // Forgotten at a restart: the saved limit goes back on.
        fs::write(dir.join("sys/class/power_supply/BAT0/charge_control_end_threshold"), "100\n").unwrap();
        apply_saved(&root).unwrap();
        assert_eq!(status(&root)["chargeLimit"]["value"], 80);
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn full_once_ends_when_unplugged() {
        let (root, dir) = tree();
        let ac = dir.join("sys/class/power_supply/AC");
        fs::create_dir_all(&ac).unwrap();
        fs::write(ac.join("type"), "Mains\n").unwrap();
        fs::write(ac.join("online"), "1\n").unwrap();
        // Battery care off: nothing to lift.
        assert!(full_once(&root, true).is_err());
        remember_charge_limit(&root, 80).unwrap();
        apply_charge_limit(&root, 80).unwrap();
        full_once(&root, true).unwrap();
        assert_eq!(status(&root)["chargeLimit"]["value"], 100);
        assert_eq!(status(&root)["chargeLimit"]["fullOnce"], 80);
        // Still on the charger: nothing changes.
        charger_unplugged(&root).unwrap();
        assert_eq!(status(&root)["chargeLimit"]["value"], 100);
        fs::write(ac.join("online"), "0\n").unwrap();
        charger_unplugged(&root).unwrap();
        assert_eq!(status(&root)["chargeLimit"]["value"], 80);
        assert!(status(&root)["chargeLimit"]["fullOnce"].is_null());
        assert!(fs::read_to_string(root.path(BATTERY_CONF)).unwrap().contains("LIMIT=80"));
        // A restart ends it too.
        full_once(&root, true).unwrap();
        apply_saved(&root).unwrap();
        assert_eq!(status(&root)["chargeLimit"]["value"], 80);
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn health_history() {
        let (root, dir) = tree();
        let bat = dir.join("sys/class/power_supply/BAT0");
        fs::write(bat.join("energy_full"), "43700000\n").unwrap();
        fs::write(bat.join("energy_full_design"), "50000000\n").unwrap();
        fs::write(bat.join("cycle_count"), "312\n").unwrap();
        log_health(&root).unwrap();
        log_health(&root).unwrap(); // once a day: the second replaces the first
        let text = fs::read_to_string(root.path(BATTERY_HISTORY)).unwrap();
        assert_eq!(text.lines().count(), 1);
        assert!(text.ends_with(" 87.4 312\n"), "{text}");
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn lenovo_battery_care() {
        // Newer kernels: "Long Life" among the battery's charge types.
        let dir = std::env::temp_dir().join(format!("md-ll-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        let bat = dir.join("sys/class/power_supply/BAT0");
        fs::create_dir_all(&bat).unwrap();
        fs::write(bat.join("type"), "Battery\n").unwrap();
        fs::write(bat.join("charge_types"), "[Standard] Long Life\n").unwrap();
        let root = Root(dir.clone());
        assert_eq!(status(&root)["chargeLimit"]["fixed"], true);
        assert_eq!(status(&root)["chargeLimit"]["value"], 100);
        apply_charge_limit(&root, 80).unwrap();
        assert_eq!(fs::read_to_string(bat.join("charge_types")).unwrap(), "Long Life");
        // Older kernels: the ideapad driver's conservation mode.
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(&bat).unwrap();
        fs::write(bat.join("type"), "Battery\n").unwrap();
        let vpc = dir.join("sys/bus/platform/drivers/ideapad_acpi/VPC2004:00");
        fs::create_dir_all(&vpc).unwrap();
        fs::write(vpc.join("conservation_mode"), "0\n").unwrap();
        assert_eq!(status(&root)["chargeLimit"]["supported"], true);
        apply_charge_limit(&root, 80).unwrap();
        assert_eq!(fs::read_to_string(vpc.join("conservation_mode")).unwrap(), "1");
        assert_eq!(status(&root)["chargeLimit"]["value"], 80);
        apply_charge_limit(&root, 100).unwrap();
        assert_eq!(status(&root)["chargeLimit"]["value"], 100);
        let _ = fs::remove_dir_all(dir);
    }
}
