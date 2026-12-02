//! Other systems in Asima OS's start menu (Windows, macOS, another Linux on the same boot partition):
//! the entries systemd-boot found at this start (`LoaderEntries`), apart from Asima OS's own and the
//! start menu's tools. "Start it once" in Asima Maintenance starts one of them at the next start
//! only (`bootctl set-oneshot`, as for an Asima OS version). The firmware's own start order is left
//! alone: it is the firmware's settings to change.

use anyhow::{Context, Result};
use asimaos_svc::{cmd, efi, Root};
use serde_json::{json, Value};
use std::path::Path;

/// The start menu's own tools, not systems (systemd-boot's automatic entries).
const TOOLS: [&str; 5] =
    ["auto-efi-shell", "auto-efi-default", "auto-reboot-to-firmware-setup", "auto-poweroff", "auto-reboot"];

/// A start menu entry's name: systemd-boot's automatic ones by what they start, a Boot Loader
/// Specification entry by its title (on the ESP at `esp`), anything else by its identifier.
fn name(esp: &Path, id: &str) -> String {
    match id {
        "auto-windows" => return "Windows".into(),
        "auto-osx" => return "macOS".into(),
        _ => {}
    }
    if id.ends_with(".conf") && !id.contains('/') {
        if let Ok(text) = std::fs::read_to_string(esp.join("loader/entries").join(id)) {
            if let Some(t) = text.lines().find_map(|l| l.strip_prefix("title")).map(str::trim).filter(|t| !t.is_empty())
            {
                return t.to_string();
            }
        }
    }
    id.trim_end_matches(".conf").trim_end_matches(".efi").to_string()
}

/// [{ id, name }]: the other systems the start menu can start.
pub fn list(root: &Root) -> Vec<Value> {
    let esp = asimaos_svc::system::esp(root);
    efi::string(root, "LoaderEntries", efi::LOADER)
        .unwrap_or_default()
        .split('\0')
        .filter(|id| !id.is_empty() && !id.starts_with("asimaos-") && !TOOLS.contains(id))
        .map(|id| json!({ "id": id, "name": name(&esp, id) }))
        .collect()
}

/// Starts another system once, at the next start; returns its name.
pub async fn start_once(root: &Root, id: &str) -> Result<String> {
    let Some(entry) = list(root).into_iter().find(|e| e["id"] == id) else {
        anyhow::bail!("That system isn't in the start menu")
    };
    cmd::run("bootctl", &["set-oneshot", id]).await.context("The start menu's next start could not be set")?;
    Ok(entry["name"].as_str().unwrap_or(id).to_string())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn other_systems() {
        let d = std::env::temp_dir().join(format!("md-others-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        let root = Root(d.clone());
        let var = root.path(&format!("/sys/firmware/efi/efivars/LoaderEntries-{}", efi::LOADER));
        std::fs::create_dir_all(var.parent().unwrap()).unwrap();
        let ids = [
            "asimaos-current.conf",
            "asimaos-rescue.conf",
            "fedora.conf",
            "auto-windows",
            "auto-efi-shell",
            "auto-reboot-to-firmware-setup",
            "other.efi",
        ];
        let mut data = vec![6, 0, 0, 0];
        for id in ids {
            data.extend(id.encode_utf16().chain([0]).flat_map(|u| u.to_le_bytes()));
        }
        std::fs::write(&var, data).unwrap();
        let entries = root.path("/boot/loader/entries");
        std::fs::create_dir_all(&entries).unwrap();
        std::fs::write(entries.join("fedora.conf"), "title Fedora Linux 45\nlinux /vmlinuz\n").unwrap();
        assert_eq!(
            serde_json::Value::Array(list(&root)),
            json!([
                { "id": "fedora.conf", "name": "Fedora Linux 45" },
                { "id": "auto-windows", "name": "Windows" },
                { "id": "other.efi", "name": "other" },
            ])
        );
        std::fs::remove_dir_all(d).unwrap();
    }
}
