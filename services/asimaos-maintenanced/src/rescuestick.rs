//! Asima Rescue on a USB stick (Stable 1.12), for a computer whose own disk won't start at all.
//! The stick gets a new partition table with one EFI system partition named `ASIMA-RESCUE`, and on
//! it this computer's boot loader (shim, its key manager and systemd-boot, or systemd-boot alone)
//! and Asima Rescue's signed boot image, with a start menu that starts Rescue at once. Started
//! from the stick, Rescue looks for the computer's own disk by its partitions
//! ([`asimaos_svc::system::esp_device`], the Rescue engine's `find_disk`). Everything on the stick
//! is erased.

use anyhow::{ensure, Context, Result};
use asimaos_svc::{cmd, system, Root};
use serde_json::{json, Value};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Mutex;

const MIN_SIZE: u64 = 1_000_000_000;
const MAX_SIZE: u64 = 2_000_000_000_000;

static BUSY: AtomicBool = AtomicBool::new(false);
/// The last stick made since the service started: { device, state (writing, done, failed), error }.
static LAST: Mutex<Option<Value>> = Mutex::new(None);

/// A stick is being written (the service doesn't exit while it is).
pub fn busy() -> bool {
    BUSY.load(Ordering::SeqCst)
}

pub fn status() -> Value {
    LAST.lock().unwrap().clone().unwrap_or(Value::Null)
}

fn set_last(v: Value) {
    *LAST.lock().unwrap() = Some(v);
}

/// The disk a partition belongs to (`lsblk`'s parent), e.g. /dev/nvme0n1 for /dev/nvme0n1p1.
async fn parent_disk(part: &Path) -> Option<String> {
    let real = std::fs::canonicalize(part).ok()?;
    let name = cmd::probe("lsblk", &["-no", "PKNAME", &real.to_string_lossy()]).await?;
    let name = name.trim();
    (!name.is_empty()).then(|| format!("/dev/{name}"))
}

/// The USB sticks that can take Rescue: whole USB disks, writable, 1 GB to 2 TB, not the disk this
/// computer started from. [{ path, name, size, mounted }]
pub async fn sticks() -> Result<Vec<Value>> {
    let out = cmd::run("lsblk", &["-J", "-b", "-o", "PATH,TRAN,TYPE,RO,SIZE,VENDOR,MODEL,MOUNTPOINTS"]).await?;
    let v: Value = serde_json::from_str(&out.stdout).context("lsblk's list can't be read")?;
    let own = match system::esp_device() {
        Some(esp) => parent_disk(&esp).await,
        None => None,
    };
    let truthy = |v: &Value| v.as_bool().unwrap_or(v.as_str() == Some("1"));
    let mut found = Vec::new();
    for d in v["blockdevices"].as_array().into_iter().flatten() {
        let path = d["path"].as_str().unwrap_or("");
        let size = d["size"].as_u64().unwrap_or(0);
        if d["type"] != "disk" || d["tran"] != "usb" || truthy(&d["ro"]) || !(MIN_SIZE..=MAX_SIZE).contains(&size) {
            continue;
        }
        if own.as_deref() == Some(path) {
            continue;
        }
        // Open anywhere (a partition mounted by Dolphin): it would be damaged while written.
        let mounted = d["children"].as_array().into_iter().flatten().chain(std::iter::once(d)).any(|p| {
            p["mountpoints"].as_array().is_some_and(|m| m.iter().any(|x| x.as_str().is_some_and(|s| !s.is_empty())))
        });
        let name =
            format!("{} {}", d["vendor"].as_str().unwrap_or("").trim(), d["model"].as_str().unwrap_or("").trim());
        found.push(json!({ "path": path, "name": name.trim(), "size": size, "mounted": mounted }));
    }
    Ok(found)
}

/// Starts writing Rescue to `device` (one of [`sticks`]); `status()` follows it.
pub async fn make(root: &Root, device: &str, workdir: PathBuf) -> Result<()> {
    ensure!(!busy(), "A Rescue stick is being made already");
    let stick = sticks()
        .await?
        .into_iter()
        .find(|s| s["path"] == device)
        .context("This isn't a USB stick that can take Asima Rescue")?;
    ensure!(stick["mounted"] != true, "The stick is open: unmount it in Dolphin (keep it plugged in), then try again");
    let esp = system::esp(root);
    ensure!(esp.join("EFI/Asima/asimaos-rescue.efi").is_file(), "Asima Rescue isn't on this computer's boot partition");
    BUSY.store(true, Ordering::SeqCst);
    set_last(json!({ "device": device, "state": "writing" }));
    let device = device.to_string();
    tokio::spawn(async move {
        let result = write(&esp, &device, &workdir).await;
        let _ = std::fs::remove_dir_all(&workdir);
        set_last(match result {
            Ok(()) => json!({ "device": device, "state": "done" }),
            Err(e) => json!({ "device": device, "state": "failed", "error": format!("{e:#}") }),
        });
        BUSY.store(false, Ordering::SeqCst);
    });
    Ok(())
}

async fn write(esp: &Path, device: &str, workdir: &Path) -> Result<()> {
    let part =
        if device.ends_with(|c: char| c.is_ascii_digit()) { format!("{device}p1") } else { format!("{device}1") };
    cmd::run("wipefs", &["--all", "--force", device]).await.context("The stick couldn't be erased")?;
    let table = format!("label: gpt\nname={}, type=U\n", system::RESCUE_STICK_LABEL);
    cmd::run_with("sfdisk", &["--quiet", "--wipe", "always", device], Some(table.as_bytes()), &[])
        .await
        .context("The stick couldn't be partitioned")?;
    let _ = cmd::run("udevadm", &["settle", "--timeout=10"]).await;
    cmd::run("mkfs.vfat", &["-F", "32", "-n", "ASIMARESCUE", &part])
        .await
        .context("The stick couldn't be formatted")?;
    let mnt = workdir.join("stick");
    std::fs::create_dir_all(&mnt)?;
    let mnt_s = mnt.to_string_lossy().into_owned();
    cmd::run("mount", &["-t", "vfat", "-o", "flush", &part, &mnt_s]).await.context("The stick couldn't be opened")?;
    let copied = copy_files(esp, &mnt).await;
    let _ = cmd::run("sync", &[]).await;
    let unmounted = cmd::run("umount", &[&mnt_s]).await;
    copied?;
    unmounted.context("The stick couldn't be closed")?;
    Ok(())
}

async fn copy_files(esp: &Path, stick: &Path) -> Result<()> {
    let boot = stick.join("EFI/BOOT");
    let asima = stick.join("EFI/Asima");
    let entries = stick.join("loader/entries");
    for d in [&boot, &asima, &entries] {
        std::fs::create_dir_all(d)?;
    }
    // The boot loader as on this computer's ESP: with shim (grubx64.efi is systemd-boot then) or
    // systemd-boot alone. `cp` runs as a program of its own, so the service stays while it copies.
    let mut files = vec!["EFI/BOOT/BOOTX64.EFI", "EFI/Asima/asimaos-rescue.efi"];
    for f in ["EFI/BOOT/grubx64.efi", "EFI/BOOT/mmx64.efi", "EFI/BOOT/asimaos.der"] {
        if esp.join(f).is_file() {
            files.push(f);
        }
    }
    for f in files {
        cmd::run("cp", &[&esp.join(f).to_string_lossy(), &stick.join(f).to_string_lossy()])
            .await
            .with_context(|| format!("{f} couldn't be copied to the stick"))?;
    }
    let entry = std::fs::read_to_string(esp.join("loader/entries/asimaos-rescue.conf"))
        .unwrap_or_else(|_| "title Asima Rescue\nefi /EFI/Asima/asimaos-rescue.efi\n".into());
    std::fs::write(entries.join("asimaos-rescue.conf"), entry)?;
    std::fs::write(
        stick.join("loader/loader.conf"),
        "# Asima Rescue USB stick (made in Asima Maintenance): starts Rescue at once.\n\
         default asimaos-rescue.conf\ntimeout 0\neditor no\n",
    )?;
    Ok(())
}
