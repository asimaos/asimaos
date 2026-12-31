//! Signed device-support packs (D87, D55): optional system extensions that add drivers and device
//! tools only when a matching device is present. The catalogue and the signed images ship in
//! `/usr/share/asimaos/device-packs`; installing a pack copies its signed image to
//! `/var/lib/extensions` and refreshes `asimaos-sysext`, which checks the dm-verity signature
//! against the build's certificate before merging it into `/usr`. Never installed silently: the
//! person picks it in Asima Setup.

use asimaos_svc::Root;
use serde_json::{json, Value};
use std::os::unix::fs::PermissionsExt;
use std::path::PathBuf;

const CATALOGUE: &str = "/usr/share/asimaos/device-packs.json";
const PACK_DIR: &str = "/usr/share/asimaos/device-packs";
const EXTENSIONS: &str = "/var/lib/extensions";

fn catalogue(root: &Root) -> Value {
    std::fs::read_to_string(root.path(CATALOGUE))
        .ok()
        .and_then(|t| serde_json::from_str(&t).ok())
        .unwrap_or_else(|| json!({ "packs": [] }))
}

fn dmi_values(root: &Root) -> Vec<String> {
    ["sys_vendor", "board_vendor", "board_name", "product_name", "product_version"]
        .iter()
        .filter_map(|field| std::fs::read_to_string(root.path(&format!("/sys/class/dmi/id/{field}"))).ok())
        .map(|s| s.trim().to_string())
        .filter(|s| !s.is_empty())
        .collect()
}

/// Values of one sysfs attribute for every USB device and interface (one level of interface
/// directories under each device).
fn usb_values(root: &Root, file: &str) -> Vec<String> {
    let mut out = Vec::new();
    let Ok(entries) = std::fs::read_dir(root.path("/sys/bus/usb/devices")) else {
        return out;
    };
    for entry in entries.flatten() {
        let dir = entry.path();
        if let Ok(v) = std::fs::read_to_string(dir.join(file)) {
            let v = v.trim().to_string();
            if !v.is_empty() {
                out.push(v);
            }
        }
        if let Ok(sub) = std::fs::read_dir(&dir) {
            for iface in sub.flatten() {
                if let Ok(v) = std::fs::read_to_string(iface.path().join(file)) {
                    let v = v.trim().to_string();
                    if !v.is_empty() {
                        out.push(v);
                    }
                }
            }
        }
    }
    out
}

fn matches(root: &Root, rules: &Value) -> Option<String> {
    if let Some(list) = rules.get("dmi").and_then(Value::as_array) {
        let want: Vec<String> = list.iter().filter_map(Value::as_str).map(str::to_lowercase).collect();
        for got in dmi_values(root) {
            let low = got.to_lowercase();
            if want.iter().any(|w| low.contains(w)) {
                return Some(got);
            }
        }
    }
    if let Some(list) = rules.get("usb_class").and_then(Value::as_array) {
        let want: Vec<String> = list.iter().filter_map(Value::as_str).map(str::to_lowercase).collect();
        for got in usb_values(root, "bInterfaceClass") {
            let low = got.to_lowercase();
            if want.iter().any(|w| w == &low) {
                return Some(format!("USB class {low}"));
            }
        }
    }
    if let Some(list) = rules.get("usb_vendor").and_then(Value::as_array) {
        let want: Vec<String> = list.iter().filter_map(Value::as_str).map(str::to_lowercase).collect();
        for got in usb_values(root, "idVendor") {
            let low = got.to_lowercase();
            if want.iter().any(|w| w == &low) {
                return Some(format!("USB device {low}"));
            }
        }
    }
    None
}

/// Every pack in the catalogue with whether a matching device is present and whether it is
/// installed in /var/lib/extensions. No password needed.
pub fn status(root: &Root) -> Value {
    let cat = catalogue(root);
    let mut packs = Vec::new();
    if let Some(list) = cat.get("packs").and_then(Value::as_array) {
        for pack in list {
            let Some(id) = pack.get("id").and_then(Value::as_str) else {
                continue;
            };
            let file = pack.get("file").and_then(Value::as_str).unwrap_or("");
            let source = root.path(&format!("{PACK_DIR}/{file}"));
            let installed = root.path(&format!("{EXTENSIONS}/{file}")).is_file();
            let available = source.is_file();
            let device = pack.get("match").and_then(|m| matches(root, m));
            packs.push(json!({
                "id": id,
                "title": pack.get("title").and_then(Value::as_str).unwrap_or(id),
                "summary": pack.get("summary").and_then(Value::as_str).unwrap_or(""),
                "size": pack.get("size").and_then(Value::as_u64).unwrap_or(0),
                "detected": device.is_some(),
                "device": device.unwrap_or_default(),
                "installed": installed,
                "available": available,
            }));
        }
    }
    json!({ "contract": asimaos_svc::CONTRACT, "packs": packs })
}

fn valid_file(file: &str) -> bool {
    !file.is_empty()
        && !file.contains("..")
        && file.chars().all(|c| c.is_ascii_alphanumeric() || c == '-' || c == '_' || c == '.')
}

/// The pack's image source for a catalogue id.
fn image_for(root: &Root, id: &str) -> anyhow::Result<(String, PathBuf)> {
    let cat = catalogue(root);
    for pack in cat.get("packs").and_then(Value::as_array).into_iter().flatten() {
        if pack.get("id").and_then(Value::as_str) != Some(id) {
            continue;
        }
        let file = pack
            .get("file")
            .and_then(Value::as_str)
            .filter(|f| valid_file(f))
            .ok_or_else(|| anyhow::anyhow!("The device pack has no valid image"))?;
        return Ok((file.to_string(), root.path(&format!("{PACK_DIR}/{file}"))));
    }
    anyhow::bail!("There is no device pack called {id}")
}

async fn refresh(root: &Root) -> anyhow::Result<()> {
    if !root.is_system() {
        return Ok(());
    }
    asimaos_svc::cmd::run("/usr/lib/asimaos/asimaos-sysext", &["refresh"]).await?;
    Ok(())
}

/// Adds a pack's signed image to /var/lib/extensions and refreshes the merged extensions.
pub async fn install(root: &Root, id: &str) -> anyhow::Result<()> {
    let (file, source) = image_for(root, id)?;
    anyhow::ensure!(source.is_file(), "The image of the device pack {id} is missing from this system");
    let dir = root.path(EXTENSIONS);
    std::fs::create_dir_all(&dir)?;
    let tmp = dir.join(format!(".{file}.tmp"));
    std::fs::copy(&source, &tmp)?;
    std::fs::set_permissions(&tmp, std::fs::Permissions::from_mode(0o644))?;
    std::fs::rename(&tmp, dir.join(&file))?;
    refresh(root).await
}

/// Removes an installed pack and refreshes the merged extensions.
pub async fn remove(root: &Root, id: &str) -> anyhow::Result<()> {
    let (file, _) = image_for(root, id)?;
    let dest = root.path(EXTENSIONS).join(&file);
    if dest.is_file() {
        std::fs::remove_file(&dest)?;
    }
    refresh(root).await
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::atomic::{AtomicU64, Ordering};

    static N: AtomicU64 = AtomicU64::new(1);

    fn scratch() -> Root {
        let dir = std::env::temp_dir().join(format!(
            "asimaos-devicepacks-{}-{}",
            std::process::id(),
            N.fetch_add(1, Ordering::Relaxed)
        ));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(dir.join("usr/share/asimaos/device-packs")).unwrap();
        std::fs::write(
            dir.join("usr/share/asimaos/device-packs.json"),
            r#"{"packs":[
                {"id":"asus","title":"ASUS","summary":"ASUS tools","match":{"dmi":["ASUSTeK"]},"file":"asus.raw","size":10},
                {"id":"printing","title":"Printers","summary":"Printing tools","match":{"usb_class":["07"]},"file":"printing.raw","size":20}
            ]}"#,
        )
        .unwrap();
        std::fs::write(dir.join("usr/share/asimaos/device-packs/asus.raw"), b"0123456789").unwrap();
        std::fs::write(dir.join("usr/share/asimaos/device-packs/printing.raw"), b"01234567890123456789").unwrap();
        Root(dir)
    }

    #[test]
    fn detection_uses_dmi_and_usb_class() {
        let root = scratch();
        std::fs::create_dir_all(root.path("/sys/class/dmi/id")).unwrap();
        std::fs::write(root.path("/sys/class/dmi/id/board_vendor"), "ASUSTeK COMPUTER INC.\n").unwrap();
        let state = status(&root);
        let packs = state["packs"].as_array().unwrap();
        assert_eq!(packs[0]["id"], "asus");
        assert_eq!(packs[0]["detected"], true);
        assert_eq!(packs[1]["detected"], false);
        assert_eq!(packs[0]["installed"], false);
        assert_eq!(packs[0]["available"], true);

        let dir = root.path("/sys/bus/usb/devices/1-2:1.0");
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join("bInterfaceClass"), "07\n").unwrap();
        let state = status(&root);
        assert_eq!(state["packs"][1]["detected"], true);
        let _ = std::fs::remove_dir_all(&root.0);
    }

    #[tokio::test]
    async fn install_and_remove_copy_the_signed_image() {
        let root = scratch();
        assert!(install(&root, "nothing").await.is_err());
        assert!(install(&root, "../asus").await.is_err());
        install(&root, "asus").await.unwrap();
        let installed = root.path("/var/lib/extensions/asus.raw");
        assert_eq!(std::fs::read(&installed).unwrap(), b"0123456789");
        let state = status(&root);
        assert_eq!(state["packs"][0]["installed"], true);
        remove(&root, "asus").await.unwrap();
        assert!(!installed.exists());
        let _ = std::fs::remove_dir_all(&root.0);
    }
}
