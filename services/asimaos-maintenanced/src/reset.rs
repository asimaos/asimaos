//! Reset to a fresh installation of the current version (D7, D12, D13).
//!
//! Since Stable 1.12 the fresh system starts with the set-up (D59), which asks for the account; a
//! reset staged with an account (older apps, the terminal) still makes it. On encrypted disks the
//! new passphrase and a new recovery key are enrolled right away (the old secrets still work until
//! the reset runs). `ScheduleFactoryReset` marks the staged reset; the initramfs carries it out at
//! the next start (`asimaos-reset`): it removes every other key slot, deletes and recreates the
//! data subvolumes, keeps only the running version, turns the set-up on (or makes the account),
//! and TRIMs.

use crate::security;
use anyhow::{ensure, Context, Result};
use asimaos_svc::{cmd, system::DATA, Root};
use serde::Deserialize;
use serde_json::{json, Value};
use std::os::unix::fs::PermissionsExt;

#[derive(Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Fresh {
    #[serde(default)]
    pub full_name: String,
    #[serde(default)]
    pub username: String,
    #[serde(default)]
    pub password: String,
    #[serde(default)]
    pub passphrase: String,
    #[serde(default)]
    pub current: String,
    /// The fresh system's start-up keyboard (D59): the keyboard the new passphrase is typed with at
    /// every start; empty keeps the current one.
    #[serde(default)]
    pub keyboard: String,
}

fn plan_path(root: &Root) -> std::path::PathBuf {
    root.path(DATA).join("flags/reset.json")
}

pub async fn prepare(root: &Root, fresh: Fresh) -> Result<Value> {
    // No account: the fresh system's set-up asks for it at the first start (D59).
    let setup = fresh.username.is_empty();
    let mut hash = String::new();
    if !setup {
        ensure!(asimaos_svc::valid_username(&fresh.username), "The username isn't valid");
        ensure!(
            asimaos_svc::valid_fullname(&fresh.full_name) && !fresh.full_name.trim().is_empty(),
            "The name isn't valid"
        );
        ensure!(fresh.password.chars().count() >= 4, "The password needs at least 4 characters");
        hash = cmd::run_with(
            "openssl",
            &["passwd", "-6", "-stdin"],
            Some(format!("{}\n", fresh.password).as_bytes()),
            &[],
        )
        .await
        .context("The password could not be protected")?
        .stdout
        .trim()
        .to_string();
    }

    let encrypted = root.path(&format!("/dev/mapper/{}", security::POOL_MAPPING)).exists();
    if !fresh.keyboard.is_empty() {
        ensure!(
            security::valid_startup_keyboard(root, &fresh.keyboard),
            "That keyboard layout doesn't exist on this computer"
        );
    }
    let (mut keep, mut recovery_key) = (Vec::<u32>::new(), String::new());
    if encrypted {
        ensure!(fresh.passphrase.chars().count() >= 8, "The disk passphrase needs at least 8 characters");
        let dev = security::luks_device().await?;
        let before = security::keyslots(&dev).await?;
        cmd::run_with(
            "systemd-cryptenroll",
            &["--password", &dev],
            None,
            &[("PASSWORD", fresh.current.as_str()), ("NEWPASSWORD", fresh.passphrase.as_str())],
        )
        .await
        .context("That passphrase or recovery key doesn't unlock this disk")?;
        let out = cmd::run_with(
            "systemd-cryptenroll",
            &["--recovery-key", &dev],
            None,
            &[("PASSWORD", fresh.current.as_str())],
        )
        .await?;
        recovery_key = security::find_recovery_key(&out.stdout).context("The new recovery key could not be read")?;
        let after = security::keyslots(&dev).await?;
        keep = after.iter().map(|s| s.0).filter(|s| !before.iter().any(|b| b.0 == *s)).collect();
        ensure!(keep.len() == 2, "The new disk keys could not be identified");
    }

    let plan = json!({
        "version": 1,
        "setup": setup,
        "keyboard": fresh.keyboard,
        "username": fresh.username,
        "fullName": fresh.full_name.trim(),
        "passwordHash": hash,
        "encrypted": encrypted,
        "keepSlots": keep,
        "scheduled": false,
    });
    write_plan(root, &plan)?;
    Ok(json!({ "recoveryKey": recovery_key, "username": fresh.username }))
}

fn write_plan(root: &Root, plan: &Value) -> Result<()> {
    let path = plan_path(root);
    std::fs::create_dir_all(path.parent().unwrap())?;
    let tmp = path.with_extension("tmp");
    std::fs::write(&tmp, serde_json::to_string_pretty(plan)?)?;
    std::fs::set_permissions(&tmp, std::fs::Permissions::from_mode(0o600))?;
    std::fs::rename(&tmp, &path)?;
    Ok(())
}

/// Forgets a staged reset; on encrypted disks the newly added (never used) key slots go too.
pub async fn cancel(root: &Root) -> Result<()> {
    let path = plan_path(root);
    if let Ok(text) = std::fs::read_to_string(&path) {
        let plan: Value = serde_json::from_str(&text).unwrap_or_default();
        let slots: Vec<String> = plan["keepSlots"]
            .as_array()
            .into_iter()
            .flatten()
            .filter_map(|s| s.as_u64())
            .map(|s| s.to_string())
            .collect();
        if plan["encrypted"].as_bool() == Some(true) && !slots.is_empty() {
            let dev = security::luks_device().await?;
            cmd::run("systemd-cryptenroll", &[&format!("--wipe-slot={}", slots.join(",")), &dev]).await?;
        }
        std::fs::remove_file(&path)?;
    }
    let _ = std::fs::remove_file(path.with_file_name("reset.plan"));
    Ok(())
}

/// Marks the staged reset to run at the next start, and writes `reset.plan` for the initramfs:
/// `SETUP=yes` (the set-up asks for the account, D59) or the ready-made account lines (from this
/// version's factory /etc, as the installer did), and the key slots to keep, as plain KEY=VALUE
/// lines a shell can read without parsing JSON.
pub fn schedule(root: &Root) -> Result<()> {
    let path = plan_path(root);
    let text = std::fs::read_to_string(&path).context("Prepare the reset first")?;
    let mut plan: Value = serde_json::from_str(&text)?;
    let keep: Vec<String> =
        plan["keepSlots"].as_array().into_iter().flatten().filter_map(|s| s.as_u64()).map(|s| s.to_string()).collect();
    let encrypted = format!("ENCRYPTED={}", if plan["encrypted"] == true { "yes" } else { "no" });
    // The keyboard the disk passphrase is typed with at start-up: the one chosen with the fresh
    // passphrase, else the one it already had (D59).
    let chosen = plan["keyboard"].as_str().unwrap_or("").trim();
    let startup = if chosen.is_empty() { startup_keyboard(root) } else { startup_keyboard_for(chosen) };
    if plan["setup"] == true {
        let mut lines = vec![String::from("SETUP=yes"), encrypted, format!("KEEP_SLOTS={}", keep.join(","))];
        lines.extend(startup);
        write_env(root, &lines)?;
        plan["scheduled"] = Value::Bool(true);
        return write_plan(root, &plan);
    }
    let user = plan["username"].as_str().context("broken reset plan")?.to_string();
    let name = plan["fullName"].as_str().unwrap_or("").to_string();
    let hash = plan["passwordHash"].as_str().context("broken reset plan")?.to_string();
    ensure!(asimaos_svc::valid_username(&user) && asimaos_svc::valid_fullname(&name), "broken reset plan");
    ensure!(hash.starts_with("$6$") && !hash.contains([':', '\n']), "broken reset plan");

    // First free uid from 1000 in this version's factory accounts (the fresh system's).
    let factory = std::fs::read_to_string(root.path("/usr/share/factory/etc/passwd")).unwrap_or_default();
    let used: Vec<u32> = factory.lines().filter_map(|l| l.split(':').nth(2)?.parse().ok()).collect();
    let uid = (1000..60000).find(|u| !used.contains(u)).context("no free user id")?;
    let mut lines = vec![
        format!("USERNAME={user}"),
        format!("USER_ID={uid}"),
        format!("PASSWD_LINE={user}:x:{uid}:{uid}:{name}:/home/{user}:/bin/bash"),
        format!("SHADOW_LINE={user}:{hash}:{}:0:99999:7:::", asimaos_svc::today()),
        encrypted,
        format!("KEEP_SLOTS={}", keep.join(",")),
    ];
    lines.extend(startup);
    write_env(root, &lines)?;
    plan["scheduled"] = Value::Bool(true);
    write_plan(root, &plan)
}

/// The start-up keyboard lines for a chosen keyboard (D59), for the fresh system's install.conf.
fn startup_keyboard_for(keyboard: &str) -> Vec<String> {
    vec![
        format!("STARTUP_KEYBOARD={keyboard}"),
        format!("STARTUP_KEYMAP={}", asimaos_svc::keyboard::console_keymap(asimaos_svc::keyboard::layout_of(keyboard))),
    ]
}

/// This system's start-up keyboard (install.conf's STARTUP_KEYBOARD and STARTUP_KEYMAP), for the
/// fresh system's install.conf; nothing for a system from before Stable 1.12 (the fresh one is US).
fn startup_keyboard(root: &Root) -> Vec<String> {
    let conf = std::fs::read_to_string(root.path("/etc/asimaos/install.conf")).unwrap_or_default();
    let ok =
        |v: &str| !v.is_empty() && v.len() <= 80 && v.chars().all(|c| c.is_ascii_alphanumeric() || "_.:-".contains(c));
    conf.lines()
        .filter(|l| l.split_once('=').is_some_and(|(k, v)| (k == "STARTUP_KEYBOARD" || k == "STARTUP_KEYMAP") && ok(v)))
        .map(String::from)
        .collect()
}

/// `reset.plan` next to the JSON plan, root-only.
fn write_env(root: &Root, lines: &[String]) -> Result<()> {
    let env_path = plan_path(root).with_file_name("reset.plan");
    let tmp = env_path.with_extension("tmp");
    std::fs::write(&tmp, lines.join("\n") + "\n")?;
    std::fs::set_permissions(&tmp, std::fs::Permissions::from_mode(0o600))?;
    std::fs::rename(&tmp, &env_path)?;
    Ok(())
}
