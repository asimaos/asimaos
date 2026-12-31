//! Asima Rescue engine (`asimaos-engine rescue`, inside Rescue as `asimaos-rescue-engine`). Runs
//! entirely in RAM, as root, and never starts the installed system. Driven by the Asima Rescue GUI;
//! usable from a terminal.
//!
//! Events (one JSON object per line), like the installer engine: step {id, state} · progress
//! {value, detail} · log {message} · code {code} · recovery-key {key} · error {message} · done {message}

use crate::common::PRODUCT;
use crate::common::{self, ok, read_file, read_line, run, stop, Out};
use anyhow::{Context, Result};
use serde_json::{json, Value};
use std::fs;
use std::io::{BufRead, BufReader};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

pub const USAGE: &str = "\
asimaos-rescue-engine status --json
asimaos-rescue-engine unlock --json --secret-stdin          passphrase or recovery key on stdin
asimaos-rescue-engine check | repair | free-space | start-previous | use-previous | approve-key | remove-tpm --json
asimaos-rescue-engine restore SNAPSHOT --json                @snapshots/home/2026-11-16-0300 or @snapshots/update/VERSION/home
asimaos-rescue-engine restore-settings SNAPSHOT --json       the settings and accounts (/etc's changes): @snapshots/data/STAMP
                                                            or @snapshots/update/VERSION/data
asimaos-rescue-engine reinstall FILE --json                  a signed .aosupd update file
asimaos-rescue-engine factory-reset --json [--admin NAME] --user NAME --fullname TEXT --secrets-stdin
                                                            stdin: account password, then disk passphrase
asimaos-rescue-engine wipe --json --serial-tail XXXX [--admin NAME --secrets-stdin]
                                                            erases the whole disk, OS included (D14)
  Both need proof that the computer is yours (D70): an encrypted disk unlocked in this session, or,
  without encryption, --admin NAME and that administrator's password as stdin's first line.";

const RUN: &str = "/run/asimaos-rescue";
const RELEASE_KEY: &str = "/usr/share/asimaos/keys/release.pub";
const LOADER: &str = "4a67b082-0a4c-41cf-b6c7-440b29bb8c4f";

fn run_dir() -> PathBuf {
    PathBuf::from(RUN)
}
fn top() -> PathBuf {
    run_dir().join("pool") // the pool's top level (subvolid=5) once available
}
fn keyfile() -> PathBuf {
    run_dir().join("unlock.key") // RAM only, root only, for this rescue session
}

/// The Asima OS disk: the one whose ESP this rescue system was started from.
struct Disk {
    disk: String,
    esp: String,
    part: String,
    encrypted: bool,
}

fn efivar_string(name: &str, guid: &str) -> Option<String> {
    let d = fs::read(format!("/sys/firmware/efi/efivars/{name}-{guid}")).ok()?;
    let units: Vec<u16> = d.get(4..)?.as_chunks::<2>().0.iter().map(|c| u16::from_le_bytes(*c)).collect();
    Some(String::from_utf16_lossy(&units).chars().filter(|c| !c.is_control()).collect())
}

fn find_disk() -> Option<Disk> {
    let uuid: String = efivar_string("LoaderDevicePartUUID", LOADER)
        .unwrap_or_default()
        .chars()
        .filter(|c| c.is_ascii_hexdigit() || *c == '-')
        .collect();
    let by_uuid = Path::new("/dev/disk/by-partuuid").join(uuid.to_lowercase());
    let has_pool =
        |disk: &str| common::part_of(disk, "crypt_pool").is_some() || common::part_of(disk, "asimaos_pool").is_some();
    // Started from the computer's own ESP: that disk. Started from an Asima Rescue USB stick (made
    // in Asima OS Manager), the stick holds no pool: the disk with Asima OS's pool partition.
    let from_loader = (!uuid.is_empty() && by_uuid.exists())
        .then(|| fs::canonicalize(&by_uuid).ok())
        .flatten()
        .map(|esp| esp.to_string_lossy().into_owned())
        .and_then(|esp| common::disk_of(&esp).map(|disk| (disk, esp)))
        .filter(|(disk, _)| has_pool(disk));
    let (disk, esp) = match from_loader {
        Some(found) => found,
        None => {
            let label = ["crypt_pool", "asimaos_pool"]
                .into_iter()
                .map(|l| Path::new("/dev/disk/by-partlabel").join(l))
                .find(|p| p.exists())?;
            let part = fs::canonicalize(label).ok()?.to_string_lossy().into_owned();
            let disk = common::disk_of(&part)?;
            let esp = common::part_of(&disk, "ESP").unwrap_or_default();
            (disk, esp)
        }
    };
    let (part, encrypted) = match common::part_of(&disk, "crypt_pool") {
        Some(p) => (p, true),
        None => (common::part_of(&disk, "asimaos_pool")?, false),
    };
    Some(Disk { disk, esp, part, encrypted })
}

impl Disk {
    fn pool_device(&self) -> String {
        if self.encrypted {
            "/dev/mapper/crypt_pool".into()
        } else {
            self.part.clone()
        }
    }

    fn unlocked(&self) -> bool {
        !self.encrypted || Path::new("/dev/mapper/crypt_pool").exists()
    }

    fn need_pool(&self) -> Result<()> {
        if !self.unlocked() {
            return stop("Unlock the disk first");
        }
        fs::create_dir_all(top())?;
        if !ok("mountpoint", &["-q", &top().to_string_lossy()]) {
            run("mount", &["-t", "btrfs", "-o", "subvolid=5,noatime", &self.pool_device(), &top().to_string_lossy()])?;
        }
        Ok(())
    }

    fn mount_esp(&self) -> Result<PathBuf> {
        let esp = run_dir().join("esp");
        fs::create_dir_all(&esp)?;
        if !ok("mountpoint", &["-q", &esp.to_string_lossy()]) {
            run("mount", &["-t", "vfat", &self.esp, &esp.to_string_lossy()])?;
        }
        Ok(esp)
    }

    /// The start menu (the same code as Asima Updater): "ROLE VERSION LEFT DONE ID" lines, current first.
    fn menu(&self) -> Result<Vec<Vec<String>>> {
        let esp = self.mount_esp()?;
        Ok(run("aosupd", &["boot", "list", "--plain", "--esp", &esp.to_string_lossy()])?
            .lines()
            .map(|l| l.split_whitespace().map(String::from).collect::<Vec<_>>())
            .filter(|f| f.len() >= 5)
            .collect())
    }
}

/// The version to treat as this computer's own: the current one, or the backup when the current
/// one keeps failing (no tries left). (version, entry id)
fn good_version(menu: &[Vec<String>]) -> Option<(String, String)> {
    let role = |r: &str, f: &dyn Fn(&Vec<String>) -> bool| {
        menu.iter().find(|e| e[0] == r && f(e)).map(|e| (e[1].clone(), e[4].clone()))
    };
    role("current", &|e| e[2] != "0").or_else(|| role("backup", &|_| true)).or_else(|| role("current", &|_| true))
}

/// The other version in the start menu: the one that doesn't start by itself (the backup, or the
/// current one that didn't finish starting, D58). (version, entry id)
fn previous_version(menu: &[Vec<String>]) -> Option<(String, String)> {
    let (good, _) = good_version(menu)?;
    menu.iter().find(|e| (e[0] == "current" || e[0] == "backup") && e[1] != good).map(|e| (e[1].clone(), e[4].clone()))
}

/// An update file's version, unpacked size, product and signer (header and manifest checked):
/// signed by this system's Asima OS key, by a later Asima OS key through the file's links, by
/// another builder's key ("foreign"), or with no key at all ("unsigned"). A key in broken.list is
/// never accepted. Asima Rescue asks the person before installing a file it can't tie to Asima OS.
struct UpdateInfo {
    version: String,
    unpacked: u64,
    fingerprint: String,
    trust: String,
    product: String,
    product_id: String,
}

/// The installed flavour's product id. Rescue's own os-release says `asimaos-rescue`, so the
/// flavour comes from the Rescue image's build (it lives on that flavour's ESP); an earlier
/// Cosmic LTS image that started from a USB stick is recognised by its build too.
fn current_product_id() -> String {
    for path in ["/usr/lib/os-release", "/etc/os-release"] {
        if let Ok(text) = fs::read_to_string(path) {
            for line in text.lines() {
                if let Some(v) = line.strip_prefix("IMAGE_ID=") {
                    let id = v.trim().trim_matches('"');
                    if id != "asimaos-rescue" {
                        return id.to_string();
                    }
                }
            }
        }
    }
    common::PRODUCT_ID.to_string()
}

fn flavour_change(info: &UpdateInfo) -> bool {
    let here = current_product_id();
    !info.product_id.is_empty()
        && !here.is_empty()
        && common::product_id_key(&info.product_id) != common::product_id_key(&here)
}

fn update_info(file: &str) -> Option<UpdateInfo> {
    let j: Value = serde_json::from_str(
        &run("aosupd", &["inspect", "--key", RELEASE_KEY, "--foreign", "any", "--allow-unsigned", file]).ok()?,
    )
    .ok()?;
    let version = j["version"].as_str()?.to_string();
    common::valid_version(&version).then(|| UpdateInfo {
        version,
        unpacked: j["unpackedSize"].as_u64().unwrap_or(0),
        fingerprint: j["signer"]["fingerprint"].as_str().unwrap_or_default().to_string(),
        trust: j["signer"]["trust"].as_str().unwrap_or("unsigned").to_string(),
        product: j["product"].as_str().unwrap_or_default().to_string(),
        product_id: j["productId"].as_str().unwrap_or_default().to_string(),
    })
}

/// Room an install needs, like Asima Updater: 1.5 × the unpacked size, at least 10 GB; a
/// reinstall of the same version replaces files that are there, so half of that.
pub fn space_needed(unpacked: u64, same: bool) -> u64 {
    let need = (unpacked * 3 / 2).max(10 << 30);
    if same {
        need / 2
    } else {
        need
    }
}

fn df(path: &Path, column: &str) -> u64 {
    run("df", &["-B1", &format!("--output={column}"), &path.to_string_lossy()])
        .ok()
        .and_then(|s| s.lines().last()?.trim().parse().ok())
        .unwrap_or(0)
}

/// Recovery keys may be typed with spaces, without dashes or in capitals: put them back. Anything
/// else is a passphrase and stays exactly as typed, spaces included (before 11 December 2026 every
/// space was dropped, so a passphrase with spaces never opened the disk in Asima Rescue).
pub fn tidy_secret(s: &str) -> String {
    let key: String = s.chars().filter(|c| *c != ' ' && *c != '-').map(|c| c.to_ascii_lowercase()).collect();
    if key.len() == 64 && key.chars().all(|c| "cbdefghijklnrtuv".contains(c)) {
        key.as_bytes().chunks(8).map(|c| String::from_utf8_lossy(c).into_owned()).collect::<Vec<_>>().join("-")
    } else {
        s.to_string()
    }
}

struct Opts {
    arg: String,
    secret_stdin: bool,
    secrets_stdin: bool,
    user: String,
    fullname: String,
    serial_tail: String,
    /// Another builder's key the person confirmed (its fingerprint), for `reinstall`.
    foreign: String,
    /// An administrator of the installed system, for the proof on a disk without encryption (D70).
    admin: String,
    /// The fresh system's start-up keyboard (D59), for `factory-reset`: layout or layout:variant.
    keymap: String,
}

pub fn main(args: &[String], out: &mut Out) -> Result<()> {
    let action = args.first().cloned().unwrap_or_default();
    let mut o = Opts {
        arg: String::new(),
        secret_stdin: false,
        secrets_stdin: false,
        user: String::new(),
        fullname: String::new(),
        serial_tail: String::new(),
        foreign: String::new(),
        admin: String::new(),
        keymap: String::new(),
    };
    let mut it = args.iter().skip(1);
    let need = |it: &mut std::iter::Skip<std::slice::Iter<String>>, name: &str| -> Result<String> {
        it.next().cloned().ok_or_else(|| common::Stop(format!("{name} needs a value")).into())
    };
    while let Some(a) = it.next() {
        match a.as_str() {
            "--json" => out.json = true,
            "--secret-stdin" => o.secret_stdin = true,
            "--secrets-stdin" => o.secrets_stdin = true,
            "--user" => o.user = need(&mut it, "--user")?,
            "--fullname" => o.fullname = need(&mut it, "--fullname")?,
            "--serial-tail" => o.serial_tail = need(&mut it, "--serial-tail")?,
            "--foreign" => o.foreign = need(&mut it, "--foreign")?,
            "--admin" => o.admin = need(&mut it, "--admin")?,
            "--keymap" => o.keymap = need(&mut it, "--keymap")?,
            s if s.starts_with('-') => return stop(format!("unknown option: {s}")),
            s => o.arg = s.to_string(),
        }
    }
    if !matches!(
        action.as_str(),
        "status"
            | "unlock"
            | "check"
            | "repair"
            | "free-space"
            | "restore"
            | "restore-settings"
            | "reinstall"
            | "start-previous"
            | "use-previous"
            | "approve-key"
            | "remove-tpm"
            | "factory-reset"
            | "wipe"
    ) {
        println!("{USAGE}");
        std::process::exit(2);
    }
    let disk = find_disk().ok_or_else(|| common::Stop("No Asima OS disk was found on this computer".into()))?;
    let done = |out: &Out, msg: &str| {
        if out.json {
            out.event(json!({ "event": "done", "message": msg }));
        } else {
            println!("{msg}");
        }
    };
    match action.as_str() {
        "status" => println!("{}", status(&disk)?),
        "unlock" => {
            if !disk.encrypted {
                done(out, "This disk isn't encrypted.");
                return Ok(());
            }
            if disk.unlocked() {
                done(out, "Your disk is unlocked.");
                return Ok(());
            }
            if !o.secret_stdin {
                return stop("--secret-stdin is required");
            }
            fs::create_dir_all(run_dir())?;
            let secret = tidy_secret(
                &read_line(&mut std::io::stdin().lock())
                    .ok_or_else(|| common::Stop("no passphrase on standard input".into()))?,
            );
            {
                use std::os::unix::fs::OpenOptionsExt;
                let mut f =
                    fs::OpenOptions::new().write(true).create(true).truncate(true).mode(0o600).open(keyfile())?;
                std::io::Write::write_all(&mut f, secret.as_bytes())?;
            }
            if !ok(
                "cryptsetup",
                &["open", "--type", "luks", "--key-file", &keyfile().to_string_lossy(), &disk.part, "crypt_pool"],
            ) {
                let _ = fs::remove_file(keyfile());
                return stop("That didn't unlock the disk");
            }
            done(out, "Your disk is unlocked.");
        }
        "check" => check(&disk, out, &done)?,
        "repair" => {
            disk.need_pool()?;
            out.step("repair", "active", "repair");
            // Scrub rewrites damaged blocks from Btrfs' second metadata copy: the safe repair.
            let log = fs::File::create(run_dir().join("scrub.log"))?;
            let _ = Command::new("btrfs")
                .args(["scrub", "start", "-B", &top().to_string_lossy()])
                .stdout(log.try_clone()?)
                .stderr(log)
                .status();
            out.step("repair", "done", "");
            out.progress(0.6, "");
            out.step("verify", "active", "verify");
            let _ = ok("umount", &["-q", &top().to_string_lossy()]);
            if ok("btrfs", &["check", "--readonly", &disk.pool_device()]) {
                out.step("verify", "done", "");
                done(out, "The file system is repaired.");
            } else {
                return stop(
                    "Some errors remain. Copy your files to another drive (they can still be read) and reinstall.",
                );
            }
        }
        "free-space" => {
            disk.need_pool()?;
            out.step("reserve", "active", "reserve");
            let ballast = top().join("@reserve/.emergency_ballast");
            let Ok(meta) = fs::metadata(&ballast) else { return stop("The emergency space is already in use") };
            fs::remove_file(&ballast)?;
            // SAFETY: sync has no preconditions.
            unsafe { libc::sync() };
            out.step("reserve", "done", "");
            out.progress(1.0, "");
            done(
                out,
                &format!(
                    "{} GB were freed. Asima OS has room to start; delete some files soon.",
                    meta.len() / 1_000_000_000
                ),
            );
        }
        "restore" => {
            disk.need_pool()?;
            let files = o.arg.starts_with("@snapshots/home/") || o.arg.ends_with("/home");
            if !restorable(&o.arg) || !files || !top().join(&o.arg).is_dir() {
                return stop("That snapshot doesn't exist");
            }
            out.step("save", "active", "save");
            // Today's files become a snapshot like the scheduled ones (UTC, as asimaos-svc names
            // them), so Asima OS Manager lists it and can bring single files back from it.
            let stamp = run("date", &["-u", "+%Y-%m-%d-%H%M"])?.trim().to_string();
            let t = top();
            let keep = t.join("@snapshots/home").join(&stamp);
            fs::create_dir_all(t.join("@snapshots/home"))?;
            if !keep.exists() {
                run(
                    "btrfs",
                    &["subvolume", "snapshot", "-r", &t.join("@home").to_string_lossy(), &keep.to_string_lossy()],
                )?;
            }
            out.step("save", "done", "");
            out.progress(0.4, "");
            out.step("restore", "active", "restore");
            if t.join("@home.restoring").exists() {
                // A restore that stopped half-way (a power cut): its copy is made again.
                run("btrfs", &["subvolume", "delete", "-c", &t.join("@home.restoring").to_string_lossy()])?;
            }
            run(
                "btrfs",
                &[
                    "subvolume",
                    "snapshot",
                    &t.join(&o.arg).to_string_lossy(),
                    &t.join("@home.restoring").to_string_lossy(),
                ],
            )?;
            // Each person's containers and virtual machine disks are subvolumes of their own in
            // @home (asimaos-dev-storage, D55): snapshots leave them out, so they move over to the
            // restored files as they are; only then can the old @home go.
            move_nested(&t, "@home", "@home.restoring")?;
            run("btrfs", &["subvolume", "delete", "-c", &t.join("@home").to_string_lossy()])?;
            fs::rename(t.join("@home.restoring"), t.join("@home"))?;
            // SAFETY: sync has no preconditions.
            unsafe { libc::sync() };
            out.step("restore", "done", "");
            out.progress(1.0, "");
            done(
                out,
                &format!(
                    "Your files are back as they were. Today's files are kept in the snapshot of {}.",
                    stamp_title(&stamp)
                ),
            );
        }
        // The settings and accounts (/etc's changes) as a snapshot had them (the disk guard's fifth
        // layer, D73: a broken /etc, /etc/pam.d deleted, an account file damaged, no longer needs the
        // USB stick). Today's are kept first as a snapshot of /home and the settings, as Asima OS
        // takes them; the start-up flags and everything else in @data stay as they are.
        "restore-settings" => {
            disk.need_pool()?;
            let t = top();
            let from = t.join(&o.arg).join("overlay/etc/upper");
            if !restorable(&o.arg)
                || !(o.arg.starts_with("@snapshots/data/") || o.arg.ends_with("/data"))
                || !from.is_dir()
            {
                return stop("That snapshot of the settings doesn't exist");
            }
            out.step("save", "active", "save");
            let stamp = run("date", &["-u", "+%Y-%m-%d-%H%M"])?.trim().to_string();
            for (sub, kind) in [("@home", "home"), ("@data", "data")] {
                let keep = t.join("@snapshots").join(kind).join(&stamp);
                fs::create_dir_all(t.join("@snapshots").join(kind))?;
                if !keep.exists() {
                    run(
                        "btrfs",
                        &["subvolume", "snapshot", "-r", &t.join(sub).to_string_lossy(), &keep.to_string_lossy()],
                    )?;
                }
            }
            out.step("save", "done", "");
            out.progress(0.4, "");
            out.step("restore", "active", "restore");
            let etc = t.join("@data/overlay/etc");
            let (upper, work) = (etc.join("upper"), etc.join("work"));
            let (incoming, replaced) = (etc.join("upper.restoring"), etc.join("upper.replaced"));
            let _ = fs::remove_dir_all(&incoming);
            let _ = fs::remove_dir_all(&replaced);
            // Everything as the snapshot has it: owners, modes, the overlay's own marks (whiteouts,
            // opaque folders) and extended attributes.
            run("cp", &["-a", "--reflink=auto", &from.to_string_lossy(), &incoming.to_string_lossy()])?;
            if upper.exists() {
                fs::rename(&upper, &replaced)?;
            }
            fs::rename(&incoming, &upper)?;
            let _ = fs::remove_dir_all(&replaced);
            // A fresh work folder: the overlay needs one that matches the upper folder.
            let _ = fs::remove_dir_all(&work);
            fs::create_dir_all(&work)?;
            // SAFETY: sync has no preconditions.
            unsafe { libc::sync() };
            out.step("restore", "done", "");
            out.progress(1.0, "");
            let when = o
                .arg
                .strip_prefix("@snapshots/data/")
                .map(stamp_title)
                .unwrap_or_else(|| format!("before the update to {}", o.arg.split('/').nth(2).unwrap_or_default()));
            done(
                out,
                &format!(
                    "The settings and accounts are back as they were ({when}). Today's are kept in the snapshot of {}.",
                    stamp_title(&stamp)
                ),
            );
        }
        "reinstall" => reinstall(&disk, &o.arg, &o.foreign, &o, out, &done)?,
        // The other version, once or from now on: the start order is set here as in Asima
        // Maintenance (the same code, aosupd's boot make-current; D58).
        "start-previous" | "use-previous" => {
            out.step("boot", "active", "boot");
            let menu = disk.menu()?;
            let Some((version, id)) = previous_version(&menu) else {
                return stop("There is no other version on this computer");
            };
            if action == "start-previous" {
                if !ok("bootctl", &["set-oneshot", &id]) {
                    return stop("The start menu couldn't be changed");
                }
            } else {
                let esp = disk.mount_esp()?;
                if !ok("aosupd", &["boot", "make-current", "--esp", &esp.to_string_lossy(), "--version", &version]) {
                    return stop("The start menu couldn't be changed");
                }
            }
            out.step("boot", "done", "");
            out.progress(1.0, "");
            done(
                out,
                &if action == "start-previous" {
                    format!("{PRODUCT} {version} starts next, once. Restart now.")
                } else {
                    format!("{PRODUCT} {version} starts from now on. Restart now.")
                },
            );
        }
        "approve-key" => {
            out.step("key", "active", "key");
            // Without Secure Boot in the firmware there is nothing to approve (mokutil would only say
            // "This system doesn't support Secure Boot").
            if !Path::new("/sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c").exists() {
                return stop("This computer's firmware has no Secure Boot, so there is no key to approve");
            }
            let esp = disk.mount_esp()?;
            let key = esp.join("EFI/BOOT/asimaos.der");
            if !key.is_file() {
                return stop("The Asima OS key isn't on this computer's boot partition");
            }
            let code = digits(8)?;
            let hash = run("mokutil", &[&format!("--generate-hash={code}")])?;
            let hash_file = run_dir().join("mok.hash");
            fs::create_dir_all(run_dir())?;
            fs::write(&hash_file, hash.trim())?;
            let queued =
                ok("mokutil", &["--import", &key.to_string_lossy(), "--hash-file", &hash_file.to_string_lossy()]);
            let _ = fs::remove_file(&hash_file);
            if !queued {
                return stop("The key couldn't be queued for approval");
            }
            out.event(json!({ "event": "code", "code": format!("{} {}", &code[..4], &code[4..]) }));
            out.step("key", "done", "");
            out.progress(1.0, "");
            done(out, "At the next start, type this code on the blue screen to approve the Asima OS key.");
        }
        "remove-tpm" => {
            if !disk.encrypted {
                return stop("This disk isn't encrypted");
            }
            out.step("tpm", "active", "tpm");
            if !ok("systemd-cryptenroll", &["--wipe-slot=tpm2", &disk.part]) {
                return stop("Automatic unlock couldn't be removed");
            }
            out.step("tpm", "done", "");
            out.progress(1.0, "");
            done(out, "Automatic unlock is off. Set it up again in Asima OS Manager → Security.");
        }
        "factory-reset" => factory_reset(&disk, &o, out, &done)?,
        "wipe" => wipe(&disk, &o, out, &done)?,
        _ => unreachable!(),
    }
    Ok(())
}

/// Eight digits for the blue screen (MokManager reads the keyboard with the US layout).
fn digits(n: usize) -> Result<String> {
    let mut f = fs::File::open("/dev/urandom")?;
    let mut code = String::new();
    while code.len() < n {
        let mut b = [0u8; 16];
        std::io::Read::read_exact(&mut f, &mut b)?;
        // 250 and above are dropped so that every digit is equally likely.
        code.extend(b.iter().filter(|x| **x < 250).map(|x| char::from(b'0' + x % 10)));
    }
    code.truncate(n);
    Ok(code)
}

fn status(disk: &Disk) -> Result<String> {
    let menu = disk.menu().unwrap_or_default();
    let current = menu.iter().find(|e| e[0] == "current");
    let (version, _) = good_version(&menu).unwrap_or_default();
    // The other version: the one "Start the previous version" starts.
    let previous = previous_version(&menu).map(|(v, _)| v).unwrap_or_default();
    let reason = match current {
        Some(c) if c[2] == "0" => format!(
            "{PRODUCT} {} didn't finish starting {} times in a row.",
            c[1],
            if c[3] == "-" { "5" } else { c[3].as_str() }
        ),
        _ if efivar_string("LoaderEntrySelected", LOADER).unwrap_or_default().contains("rescue") => {
            "Asima Rescue was chosen in the start menu.".into()
        }
        _ => String::new(),
    };
    let tpm = Path::new("/sys/class/tpm/tpm0").exists();
    let enrolled = disk.encrypted
        && run("systemd-cryptenroll", &[&disk.part])
            .unwrap_or_default()
            .lines()
            .any(|l| l.split_whitespace().nth(1) == Some("tpm2"));
    let (mut free, mut total, mut reserve, mut snaps, mut settings) = (0, 0, 0, Vec::new(), Vec::new());
    if disk.unlocked() {
        disk.need_pool()?;
        total = df(&top(), "size");
        free = df(&top(), "avail");
        reserve = fs::metadata(top().join("@reserve/.emergency_ballast")).map(|m| m.len()).unwrap_or(0);
        // The snapshots of /home (asimaos-svc's layout): the scheduled ones, newest first, then
        // the /home part of each set taken before an update. The size isn't known here (-1).
        let names = |dir: &str| -> Vec<String> {
            let mut v: Vec<String> = fs::read_dir(top().join(dir))
                .map(|rd| {
                    rd.flatten()
                        .filter(|e| e.path().is_dir())
                        .map(|e| e.file_name().to_string_lossy().into_owned())
                        .collect()
                })
                .unwrap_or_default();
            v.sort();
            v.reverse();
            v
        };
        for n in names("@snapshots/home") {
            let id = format!("@snapshots/home/{n}");
            snaps.push(json!({ "id": id, "title": stamp_title(&n), "kind": "daily", "size": -1 }));
        }
        for v in names("@snapshots/update") {
            let (id, title) = (format!("@snapshots/update/{v}/home"), format!("Before the update to {v}"));
            if top().join(&id).is_dir() {
                snaps.push(json!({ "id": id, "title": title, "kind": "update", "size": -1 }));
            }
        }
        // The settings and accounts kept with them (the daily ones, and each update's).
        for n in names("@snapshots/data") {
            let id = format!("@snapshots/data/{n}");
            if top().join(&id).join("overlay/etc/upper").is_dir() {
                settings.push(json!({ "id": id, "title": stamp_title(&n), "kind": "daily" }));
            }
        }
        for v in names("@snapshots/update") {
            let id = format!("@snapshots/update/{v}/data");
            if top().join(&id).join("overlay/etc/upper").is_dir() {
                settings.push(json!({ "id": id, "title": format!("Before the update to {v}"), "kind": "update" }));
            }
        }
    }
    // Update files on USB sticks (mounted read-only under RUN/usb): any readable .aosupd; damaged
    // files or files with a broken keys part are left out.
    let mut files = Vec::new();
    for line in run("lsblk", &["-nrpo", "NAME,RM,FSTYPE"]).unwrap_or_default().lines() {
        let f: Vec<&str> = line.split_whitespace().collect();
        if f.len() < 3 || f[1] != "1" {
            continue;
        }
        let dev = f[0];
        let mnt = run_dir().join("usb").join(Path::new(dev).file_name().unwrap_or_default());
        fs::create_dir_all(&mnt)?;
        if !ok("mountpoint", &["-q", &mnt.to_string_lossy()])
            && !ok("mount", &["-o", "ro", dev, &mnt.to_string_lossy()])
        {
            continue;
        }
        let model = common::disk_of(dev).map(|d| common::lsblk_value(&d, "MODEL")).unwrap_or_default();
        for path in find_updates(&mnt, 3) {
            let p = path.to_string_lossy().into_owned();
            let Some(info) = update_info(&p) else { continue };
            let older = !version.is_empty() && common::older(&info.version, &version);
            files.push(
                json!({ "path": p, "version": info.version, "size": fs::metadata(&path).map(|m| m.len()).unwrap_or(0),
                               "unpacked": info.unpacked, "older": older, "device": model,
                               "signer": info.fingerprint,
                               "foreign": info.trust == "foreign",
                               "unsigned": info.trust == "unsigned",
                               "flavourChange": flavour_change(&info),
                               "product": info.product, "productId": info.product_id }),
            );
        }
    }
    let sb = fs::read("/sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c")
        .ok()
        .and_then(|d| d.get(4).copied())
        == Some(1);
    // The computer's current start-up keyboard (D59), preselected in the reset dialog.
    let startup_keyboard = fs::read_to_string(top().join("@data/overlay/etc/upper/asimaos/install.conf"))
        .unwrap_or_default()
        .lines()
        .find_map(|l| l.strip_prefix("STARTUP_KEYBOARD=").map(|v| v.trim().to_string()))
        .filter(|v| {
            !v.is_empty() && v.len() <= 80 && v.chars().all(|c| c.is_ascii_alphanumeric() || "_.:-".contains(c))
        })
        .unwrap_or_else(|| "us".to_string());
    Ok(json!({
        "product": PRODUCT,
        "productId": current_product_id(),
        "version": version,
        "previousVersion": previous,
        "reason": reason,
        "disk": { "path": disk.disk, "model": common::lsblk_value(&disk.disk, "MODEL"),
                  "size": run("lsblk", &["-dbno", "SIZE", &disk.disk]).ok().and_then(|s| s.trim().parse::<u64>().ok()).unwrap_or(0),
                  "serial": common::lsblk_value(&disk.disk, "SERIAL") },
        "encrypted": disk.encrypted,
        "unlocked": disk.unlocked(),
        "secureBoot": if sb { "on" } else { "off" },
        "tpm": tpm,
        "tpmEnrolled": enrolled,
        "freeBytes": free,
        "totalBytes": total,
        "reserveBytes": reserve,
        "snapshots": snaps,
        "settingsSnapshots": settings,
        "updateFiles": files,
        "startupKeyboard": startup_keyboard,
    })
    .to_string())
}

/// The subvolumes nested in `from` (the outermost ones: theirs go with them) move to the same place
/// in `to`, a snapshot of `from` from an earlier day, where each has an empty folder or nothing. A
/// folder above one that the snapshot lacks is made like the one in `from` (owner and mode).
fn move_nested(top: &Path, from: &str, to: &str) -> Result<()> {
    use std::os::unix::fs::{MetadataExt, PermissionsExt};
    let listed = run("btrfs", &["subvolume", "list", "-o", &top.join(from).to_string_lossy()])?;
    let prefix = format!("{from}/");
    let mut paths: Vec<String> = listed
        .lines()
        .filter_map(|l| l.split_once(" path ").map(|(_, p)| p.trim().to_string()))
        .filter(|p| p.starts_with(&prefix))
        .collect();
    paths.sort();
    let mut moved: Vec<String> = Vec::new();
    for p in paths {
        if moved.iter().any(|m| p.starts_with(&format!("{m}/"))) {
            continue;
        }
        let rel = Path::new(&p[prefix.len()..]);
        if rel.components().any(|c| !matches!(c, std::path::Component::Normal(_))) {
            continue;
        }
        let mut built = PathBuf::new();
        for part in rel.parent().into_iter().flat_map(|d| d.components()) {
            built.push(part);
            let dir = top.join(to).join(&built);
            if dir.is_dir() {
                continue;
            }
            fs::create_dir(&dir).with_context(|| format!("{} couldn't be made", dir.display()))?;
            if let Ok(m) = fs::metadata(top.join(from).join(&built)) {
                std::os::unix::fs::chown(&dir, Some(m.uid()), Some(m.gid()))?;
                fs::set_permissions(&dir, fs::Permissions::from_mode(m.mode() & 0o7777))?;
            }
        }
        let dest = top.join(to).join(rel);
        if dest.is_dir() {
            fs::remove_dir(&dest).with_context(|| format!("{} is in the way", dest.display()))?;
        }
        fs::rename(top.join(&p), &dest).with_context(|| format!("{p} couldn't be moved"))?;
        moved.push(p);
    }
    Ok(())
}

/// .aosupd files up to `depth` folders down.
fn find_updates(dir: &Path, depth: u32) -> Vec<PathBuf> {
    let mut out = Vec::new();
    for e in fs::read_dir(dir).into_iter().flatten().flatten() {
        let p = e.path();
        let Ok(t) = e.file_type() else { continue };
        if t.is_dir() && depth > 1 {
            out.extend(find_updates(&p, depth - 1));
        } else if t.is_file() && p.extension().is_some_and(|x| x == "aosupd") {
            out.push(p);
        }
    }
    out
}

fn check(disk: &Disk, out: &Out, done: &dyn Fn(&Out, &str)) -> Result<()> {
    if !disk.unlocked() {
        return stop("Unlock the disk first");
    }
    let _ = ok("umount", &["-q", &top().to_string_lossy()]);
    out.step("fs", "active", "fs");
    fs::create_dir_all(run_dir())?;
    let log = fs::File::create(run_dir().join("check.log"))?;
    let fs_ok = Command::new("btrfs")
        .args(["check", "--readonly", &disk.pool_device()])
        .stdout(log.try_clone()?)
        .stderr(log)
        .status()
        .is_ok_and(|s| s.success());
    out.step("fs", "done", "");
    out.progress(0.4, "");
    disk.need_pool()?;
    out.step("images", "active", "images");
    let esp = disk.mount_esp()?;
    let mut bad = Vec::new();
    let menu = disk.menu()?;
    for e in menu.iter().filter(|e| e[0] != "failed") {
        let v = &e[1];
        let uki = fs::read(esp.join(format!("EFI/Asima/asimaos_{v}.efi"))).unwrap_or_default();
        let hash = usr_hash(&uki);
        let good = hash.is_some_and(|h| {
            ok(
                "veritysetup",
                &[
                    "verify",
                    &top().join(format!("@slots/usr_{v}.erofs")).to_string_lossy(),
                    &top().join(format!("@slots/verity_{v}.img")).to_string_lossy(),
                    &h,
                ],
            )
        });
        if !good {
            bad.push(v.clone());
        }
    }
    out.step("images", "done", "");
    out.progress(0.75, "");
    out.step("boot", "active", "boot");
    let boot_ok = esp.join("EFI/BOOT/BOOTX64.EFI").is_file()
        && esp.join("loader/loader.conf").is_file()
        && menu.iter().any(|e| e[0] == "current");
    out.step("boot", "done", "");
    out.step("space", "active", "space");
    let free = df(&top(), "avail");
    out.step("space", "done", "");
    out.progress(1.0, "");
    let mut msg = String::new();
    msg += if fs_ok { "The file system is fine. " } else { "The file system has errors: use Repair. " };
    if bad.is_empty() {
        msg += "Both Asima OS versions are intact. ";
    } else {
        msg += &format!("Damaged version(s): {} — reinstall from a USB update file. ", bad.join(" "));
    }
    if !boot_ok {
        msg += "Boot files are missing. ";
    }
    if free < 3 << 30 {
        msg += "The disk is nearly full: freeing the emergency space lets Asima OS start again.";
    }
    done(out, msg.trim_end());
    Ok(())
}

/// The /usr verity root hash in a boot image's command line (asimaos.usrhash=…).
pub fn usr_hash(uki: &[u8]) -> Option<String> {
    let needle = b"asimaos.usrhash=";
    let at = uki.windows(needle.len()).position(|w| w == needle)? + needle.len();
    let hash: String = uki[at..].iter().take_while(|b| b.is_ascii_hexdigit()).map(|b| *b as char).collect();
    (!hash.is_empty()).then_some(hash)
}

fn reinstall(disk: &Disk, file: &str, foreign: &str, o: &Opts, out: &Out, done: &dyn Fn(&Out, &str)) -> Result<()> {
    disk.need_pool()?;
    // The person's own computer: an encrypted disk is unlocked in this session with its passphrase
    // or recovery key; without encryption an administrator of the installed system signs in first.
    {
        let mut stdin = std::io::stdin().lock();
        prove_owner(disk, o, &mut stdin)?;
    }
    if !Path::new(file).is_file() {
        return stop("The update file was not found");
    }
    let Some(info) = update_info(file) else { return stop("This update file is damaged or its keys are broken") };
    // Another builder's version: the fingerprint the person confirmed in the app.
    if info.trust == "foreign" && foreign != info.fingerprint {
        return stop(format!(
            "This version was built and signed by someone else (key {}). Confirm that key to install it.",
            info.fingerprint
        ));
    }
    let (v, n) = (info.version.clone(), info.unpacked);
    let switch = flavour_change(&info);
    // Older versions are allowed here (D35): Asima Rescue is for getting a computer working again.
    let installed = good_version(&disk.menu()?).map(|g| g.0).unwrap_or_default();
    if !installed.is_empty() && common::older(&v, &installed) {
        out.say(&format!("{PRODUCT} {v} is older than the installed {installed}."));
    }
    if switch {
        out.say(&format!(
            "{} changes flavour: after the first good start your settings are reset and the old version is removed; your files stay.",
            info.product
        ));
    }
    let need = space_needed(n, v == installed);
    let free = df(&top(), "avail");
    if free < need {
        return stop(format!(
            "Not enough free space: {} GB needed, {} GB free. Use \"Free up space\" first, or delete files after starting Asima OS.",
            need.div_ceil(1 << 30),
            free >> 30
        ));
    }
    let esp = disk.mount_esp()?;
    // aosupd checks the signature and every part before it writes anything, then writes the way
    // Asima Updater does and makes the version "current" (five tries; the current one becomes
    // the backup). Its events are passed on; its "done" is not (the boot step follows), and its
    // error message is the precise one.
    let t = top();
    let mut child = Command::new("aosupd")
        .args(["install", "--json", "--key", RELEASE_KEY, "--allow-unsigned"])
        .args(if info.trust == "foreign" { vec!["--foreign", foreign] } else { vec![] })
        .arg("--slots")
        .arg(t.join("@slots"))
        .arg("--esp")
        .arg(&esp)
        .arg("--staged")
        .arg(t.join("@slots/staged"))
        .arg(file)
        .stdout(Stdio::piped())
        .spawn()
        .context("aosupd could not be started")?;
    let (mut written, mut said) = (String::new(), false);
    for line in BufReader::new(child.stdout.take().context("no output")?).lines().map_while(Result::ok) {
        let Ok(ev) = serde_json::from_str::<Value>(&line) else { continue };
        match ev["event"].as_str() {
            Some("done") => written = ev["version"].as_str().unwrap_or_default().to_string(),
            Some("error") => {
                said = true;
                if out.json {
                    println!("{line}");
                } else {
                    eprintln!("{}", ev["message"].as_str().unwrap_or_default());
                }
            }
            _ => {
                if out.json {
                    println!("{line}");
                }
            }
        }
    }
    let status = child.wait()?;
    if !status.success() {
        if said {
            std::process::exit(1);
        }
        return stop("The update could not be written");
    }
    if !common::valid_version(&written) {
        return stop("The update could not be written");
    }
    // A flavour switch is a reset: schedule the settings reset for the next start and let the
    // new version remove the old one after it starts well.
    if switch {
        let data = top().join("@data");
        let data_text = data.to_string_lossy().into_owned();
        let status = Command::new("aosupd")
            .arg("reset-flags")
            .arg("--data")
            .arg(&data_text)
            .arg("--version")
            .arg(&written)
            .status()
            .context("aosupd reset-flags could not be started")?;
        if !status.success() {
            return stop("The switch was written, but its settings reset could not be prepared; restart and use Asima OS Manager's Reset settings.");
        }
    }
    out.step("boot", "active", "boot");
    // A firmware "start once" choice from before would skip the reinstalled version.
    let _ = ok("bootctl", &["set-oneshot", ""]);
    let _ = ok("aosupd", &["boot", "rescue", "--esp", &esp.to_string_lossy()]);
    // SAFETY: sync has no preconditions.
    unsafe { libc::sync() };
    out.step("boot", "done", "");
    out.progress(1.0, "");
    if switch {
        done(out, &format!("{PRODUCT} {written} is installed. Restart to switch: your settings are reset and the old version is removed; your files stay."));
    } else {
        done(out, &format!("{PRODUCT} {written} is reinstalled. Restart to start it."));
    }
    Ok(())
}

/// STARTUP_KEYBOARD/STARTUP_KEYMAP lines for a chosen keyboard (D59), for the reset plan.
fn keyboard_lines(keyboard: &str) -> String {
    format!(
        "STARTUP_KEYBOARD={keyboard}\nSTARTUP_KEYMAP={}\n",
        asimaos_svc::keyboard::console_keymap(asimaos_svc::keyboard::layout_of(keyboard))
    )
}

fn factory_reset(disk: &Disk, o: &Opts, out: &Out, done: &dyn Fn(&Out, &str)) -> Result<()> {
    disk.need_pool()?;
    // Without --user the fresh system starts with the set-up, which asks for the account (D59).
    let setup = o.user.is_empty();
    if !setup {
        if !common::valid_username(&o.user) {
            return stop("The username isn't valid");
        }
        if o.fullname.is_empty() || o.fullname.contains(['\n', '\r', ':']) {
            return stop("The name isn't valid");
        }
    }
    if !o.secrets_stdin && (disk.encrypted || !setup) {
        return stop("--secrets-stdin is required");
    }
    // On standard input: the administrator's password (with --admin, the proof without encryption),
    // the account password (with --user), then the new disk passphrase.
    let mut stdin = std::io::stdin().lock();
    prove_owner(disk, o, &mut stdin)?;
    let password = if setup {
        String::new()
    } else {
        read_line(&mut stdin).ok_or_else(|| common::Stop("no password on standard input".into()))?
    };
    let passphrase = if o.secrets_stdin { read_line(&mut stdin).unwrap_or_default() } else { String::new() };
    if !setup && password.chars().count() < 4 {
        return stop("The password needs at least 4 characters");
    }
    out.step("account", "active", "account");
    let Some((version, _)) = good_version(&disk.menu()?) else {
        return stop("No Asima OS version was found in the start menu");
    };
    let hash = if setup {
        String::new()
    } else {
        common::run_input("openssl", &["passwd", "-6", "-stdin"], format!("{password}\n").as_bytes(), &[])?
            .trim()
            .to_string()
    };
    let usr = run_dir().join("usr");
    fs::create_dir_all(&usr)?;
    if !ok("mountpoint", &["-q", &usr.to_string_lossy()]) {
        run(
            "mount",
            &[
                "-o",
                "loop,ro",
                "-t",
                "erofs",
                &top().join(format!("@slots/usr_{version}.erofs")).to_string_lossy(),
                &usr.to_string_lossy(),
            ],
        )?;
    }
    let factory = usr.join("share/factory/etc");
    let uid = crate::install::free_uid(&read_file(&factory.join("passwd")));
    let (mut keep, mut rkey) = (String::new(), String::new());
    if disk.encrypted {
        if passphrase.chars().count() < 8 {
            return stop("The disk passphrase needs at least 8 characters");
        }
        let slots = |d: &str| -> Vec<String> {
            run("systemd-cryptenroll", &[d])
                .unwrap_or_default()
                .lines()
                .filter_map(|l| l.split_whitespace().next().filter(|s| s.parse::<u32>().is_ok()).map(String::from))
                .collect()
        };
        let before = slots(&disk.part);
        let k = format!("--unlock-key-file={}", keyfile().display());
        common::run_input("systemd-cryptenroll", &[&k, "--password", &disk.part], b"", &[("NEWPASSWORD", &passphrase)])
            .map_err(|_| common::Stop("The new passphrase couldn't be added".into()))?;
        rkey = run("systemd-cryptenroll", &[&k, "--recovery-key", &disk.part])
            .ok()
            .and_then(|t| common::recovery_key(&t))
            .unwrap_or_default();
        if rkey.is_empty() {
            return stop("The new recovery key couldn't be made");
        }
        keep = slots(&disk.part).into_iter().filter(|s| !before.contains(s)).collect::<Vec<_>>().join(",");
    }
    let days = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH)?.as_secs() / 86400;
    let plan = run_dir().join("reset.plan");
    let encrypted = if disk.encrypted { "yes" } else { "no" };
    // The keyboard the disk passphrase is typed with at start-up stays as it is (D59).
    let plain =
        |v: &str| !v.is_empty() && v.len() <= 80 && v.chars().all(|c| c.is_ascii_alphanumeric() || "_.:-".contains(c));
    let startup: String = if o.keymap.is_empty() {
        read_file(&top().join("@data/overlay/etc/upper/asimaos/install.conf"))
            .lines()
            .filter(|l| {
                l.split_once('=').is_some_and(|(k, v)| (k == "STARTUP_KEYBOARD" || k == "STARTUP_KEYMAP") && plain(v))
            })
            .map(|l| format!("{l}\n"))
            .collect()
    } else {
        if !asimaos_svc::keyboard::valid_keyboard(&o.keymap) {
            return stop(format!("invalid --keymap: {}", o.keymap));
        }
        format!("{}\n", keyboard_lines(&o.keymap))
    };
    let body = if setup {
        format!("SETUP=yes\nENCRYPTED={encrypted}\nKEEP_SLOTS={keep}\n")
    } else {
        format!(
            "USERNAME={u}\nUSER_ID={uid}\nPASSWD_LINE={u}:x:{uid}:{uid}:{f}:/home/{u}:/bin/bash\nSHADOW_LINE={u}:{hash}:{days}:0:99999:7:::\nENCRYPTED={encrypted}\nKEEP_SLOTS={keep}\n",
            u = o.user,
            f = o.fullname,
        )
    };
    fs::write(&plan, startup + &body)?;
    out.step("account", "done", "");
    out.progress(0.2, "");
    out.step("wipe", "active", "wipe");
    let _ = ok("umount", &["-q", &top().to_string_lossy(), &run_dir().join("esp").to_string_lossy()]);
    let log = run_dir().join("reset.log");
    let logf = fs::File::create(&log)?;
    // Asima Rescue's own copy (stage 55); a Rescue built before it had none: the version's own then.
    let own = Path::new("/usr/lib/asimaos/asimaos-reset");
    let program = if own.is_file() { own.to_path_buf() } else { usr.join("lib/asimaos/asimaos-reset") };
    // The computer's own boot partition: a Rescue started from a USB stick isn't on it.
    let mut args = vec![
        disk.pool_device(),
        plan.to_string_lossy().into_owned(),
        version.clone(),
        factory.to_string_lossy().into_owned(),
    ];
    if !disk.esp.is_empty() {
        args.push(disk.esp.clone());
    }
    let reset = Command::new(&program)
        .args(&args)
        .stdout(logf.try_clone()?)
        .stderr(logf)
        .status()
        .map_err(|e| common::Stop(format!("The reset couldn't start ({}): {e}", program.display())))?;
    if !reset.success() {
        let last = read_file(&log).lines().last().unwrap_or("").to_string();
        return stop(format!("The reset failed: {last}"));
    }
    for (id, state) in [("wipe", "done"), ("keys", "active"), ("keys", "done"), ("trim", "active"), ("trim", "done")] {
        out.step(id, state, id);
    }
    let _ = fs::remove_file(&plan);
    let _ = fs::remove_file(keyfile());
    let _ = ok("umount", &["-q", &usr.to_string_lossy()]);
    if !rkey.is_empty() {
        out.event(json!({ "event": "recovery-key", "key": rkey }));
    }
    out.progress(1.0, "");
    if setup {
        done(out, &format!("{PRODUCT} {version} is fresh. Restart: its set-up asks for your language and account."));
    } else {
        done(out, &format!("{PRODUCT} {version} is fresh. Restart and sign in as {}.", o.user));
    }
    Ok(())
}

/// D70: the factory reset and the erase start only once the person has shown the computer is theirs.
/// An encrypted disk: unlocked in this session, with its passphrase or recovery key. Without
/// encryption: the password of one of the installed system's administrators (the group wheel, on
/// both editions), checked against its own accounts (the settings layer's /etc, as the system sees
/// it). A system whose set-up never made an account has nothing of anyone's to protect.
fn prove_owner(disk: &Disk, o: &Opts, stdin: &mut impl BufRead) -> Result<()> {
    if disk.encrypted {
        if !disk.unlocked() {
            return stop("Unlock the disk first: its passphrase or recovery key shows the computer is yours");
        }
        return Ok(());
    }
    disk.need_pool()?;
    let etc = top().join("@data/overlay/etc/upper");
    let (Ok(shadow), Ok(group)) = (fs::read_to_string(etc.join("shadow")), fs::read_to_string(etc.join("group")))
    else {
        return Ok(()); // no account was ever made on this system
    };
    let admins = administrators(&group);
    if admins.is_empty() {
        return Ok(());
    }
    let password = if o.admin.is_empty() { None } else { read_line(stdin) };
    let hash = shadow.lines().find_map(|l| {
        let mut f = l.split(':');
        (f.next() == Some(o.admin.as_str())).then(|| f.next().unwrap_or("").to_string())
    });
    let proven = admins.contains(&o.admin.as_str())
        && password.as_deref().is_some_and(|pw| hash.as_deref().is_some_and(|h| crypt_matches(pw, h)));
    if !proven {
        // A wrong guess costs time.
        std::thread::sleep(std::time::Duration::from_secs(2));
        return stop("That isn't the name and password of an administrator of this computer");
    }
    Ok(())
}

/// The members of the administrators' group in an /etc/group: wheel (both editions).
fn administrators(group: &str) -> Vec<&str> {
    group
        .lines()
        .filter_map(|l| l.strip_prefix("wheel:"))
        .filter_map(|rest| rest.splitn(3, ':').nth(2))
        .flat_map(|m| m.split(',').map(str::trim).filter(|n| !n.is_empty()))
        .collect()
}

/// Whether `password` gives `hash` (any method libxcrypt knows: yescrypt, SHA-512, …), with
/// libxcrypt's crypt(), loaded only now: the engine starts on systems without it (Arch's
/// libcrypt.so.2; other distributions ship libcrypt.so.1). A locked or empty hash never matches.
fn crypt_matches(password: &str, hash: &str) -> bool {
    use std::ffi::{CStr, CString};
    type CryptFn = unsafe extern "C" fn(*const libc::c_char, *const libc::c_char) -> *mut libc::c_char;
    if hash.is_empty() || hash.starts_with('!') || hash.starts_with('*') {
        return false;
    }
    let (Ok(pw), Ok(setting)) = (CString::new(password), CString::new(hash)) else { return false };
    // SAFETY: dlopen and dlsym get valid C strings; crypt() gets valid C strings and its result
    // (its own buffer, or NULL) is read at once, on this one thread. The library stays loaded
    // while the result is compared.
    unsafe {
        let mut lib = libc::dlopen(c"libcrypt.so.2".as_ptr(), libc::RTLD_NOW);
        if lib.is_null() {
            lib = libc::dlopen(c"libcrypt.so.1".as_ptr(), libc::RTLD_NOW);
        }
        if lib.is_null() {
            return false;
        }
        let sym = libc::dlsym(lib, c"crypt".as_ptr());
        if sym.is_null() {
            libc::dlclose(lib);
            return false;
        }
        let crypt = std::mem::transmute::<*mut libc::c_void, CryptFn>(sym);
        let out = crypt(pw.as_ptr(), setting.as_ptr());
        let matched = if out.is_null() {
            false
        } else {
            let got = CStr::from_ptr(out).to_bytes();
            // Compared in full, whatever differs (no early exit on the first difference).
            got.len() == hash.len() && got.iter().zip(hash.as_bytes()).fold(0u8, |d, (a, b)| d | (a ^ b)) == 0
        };
        libc::dlclose(lib);
        matched
    }
}

/// The last four characters of the disk's serial number (ERASE when it has none) confirm the wipe.
pub fn wipe_word(serial: &str) -> String {
    if serial.chars().count() >= 4 {
        serial.chars().skip(serial.chars().count() - 4).collect()
    } else {
        "ERASE".into()
    }
}

fn wipe(disk: &Disk, o: &Opts, out: &Out, done: &dyn Fn(&Out, &str)) -> Result<()> {
    let serial = common::lsblk_value(&disk.disk, "SERIAL");
    if o.serial_tail.to_uppercase() != wipe_word(&serial).to_uppercase() {
        return stop("The serial number doesn't match this disk");
    }
    prove_owner(disk, o, &mut std::io::stdin().lock())?;
    for m in [top(), run_dir().join("esp"), run_dir().join("usr")] {
        let _ = ok("umount", &["-q", &m.to_string_lossy()]);
    }
    out.step("keys", "active", "keys");
    if disk.encrypted {
        let _ = ok("cryptsetup", &["close", "crypt_pool"]);
        // Destroying every key slot makes the data unreadable at once, even with old keys.
        let _ = ok("cryptsetup", &["erase", "--batch-mode", &disk.part]);
    }
    let _ = fs::remove_file(keyfile());
    out.step("keys", "done", "");
    out.progress(0.1, "");
    out.step("discard", "active", "discard");
    out.progress(0.15, &format!("Erasing {}", disk.disk));
    let _ = ok("wipefs", &["-a", &disk.disk]);
    if !ok("blkdiscard", &["--secure", "--force", &disk.disk]) && !ok("blkdiscard", &["--force", &disk.disk]) {
        // No discard support: overwrite with zeros (slow on large disks).
        let _ = ok(
            "dd",
            &["if=/dev/zero", &format!("of={}", disk.disk), "bs=16M", "oflag=direct", "status=none", "conv=fsync"],
        );
    }
    // SAFETY: sync has no preconditions.
    unsafe { libc::sync() };
    out.step("discard", "done", "");
    out.progress(1.0, "");
    done(out, "Nothing is left on this disk. To use the computer again, install an operating system from a USB stick.");
    Ok(())
}

/// A snapshot Asima Rescue may put back: `@snapshots/home/<YYYY-MM-DD-HHMM>` or
/// `@snapshots/update/<version>/home` (asimaos-svc's layout).
fn restorable(id: &str) -> bool {
    let stamp = |s: &str| {
        s.len() == 15
            && s.bytes().enumerate().all(|(i, b)| if matches!(i, 4 | 7 | 10) { b == b'-' } else { b.is_ascii_digit() })
    };
    let version =
        |v: &str| !v.is_empty() && v.split('.').all(|p| !p.is_empty() && p.bytes().all(|b| b.is_ascii_digit()));
    match id.strip_prefix("@snapshots/") {
        Some(rest) => match rest.split('/').collect::<Vec<_>>()[..] {
            ["home", s] | ["data", s] => stamp(s),
            ["update", v, "home"] | ["update", v, "data"] => version(v),
            _ => false,
        },
        None => false,
    }
}

/// `YYYY-MM-DD-HHMM` (UTC) → `YYYY-MM-DD HH:MM UTC`.
fn stamp_title(s: &str) -> String {
    match (s.get(..10), s.get(11..13), s.get(13..15)) {
        (Some(d), Some(h), Some(m)) => format!("{d} {h}:{m} UTC"),
        _ => s.to_string(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn administrator_password() {
        // Made by OpenSSL (passwd -6 and -5) for "correct horse"; libxcrypt reads both.
        let sha512 =
            "$6$AsimaTestSalt$Mk7yr8Ar052hBFJsTwEWPlIy59DGzs4dVA0HerVBIRvUm1sUefkNFscPmi2wNPvufQompk1S8RDBcT4JL.kPg.";
        let sha256 = "$5$AsimaTestSalt$u88qm7m3dY/4CixSf/7X5AnGRQiKLxbG4.HXbIjwq0.";
        assert!(crypt_matches("correct horse", sha512));
        assert!(crypt_matches("correct horse", sha256));
        assert!(!crypt_matches("correct horse!", sha512));
        assert!(!crypt_matches("", sha512));
        // A locked account or an empty hash never matches.
        assert!(!crypt_matches("correct horse", &format!("!{sha512}")));
        assert!(!crypt_matches("correct horse", "*"));
        assert!(!crypt_matches("", ""));
        // Administrators: wheel's members only; other and similarly named groups do not count.
        let group = "root:x:0:\nwheel:x:998:asha,ravi\nsudo:x:27:mina\nusers:x:100:tom\nwheelchair:x:5:bob\n";
        assert_eq!(administrators(group), vec!["asha", "ravi"]);
        assert!(administrators("wheel:x:998:\nusers:x:100:tom\n").is_empty());
    }

    #[test]
    fn restorable_snapshots() {
        assert!(restorable("@snapshots/home/2026-11-16-0300"));
        assert!(restorable("@snapshots/update/2026.12.02.1/home"));
        assert!(!restorable("@snapshots/home"));
        assert!(!restorable("@snapshots/update/2026.12.02.1/root"));
        assert!(!restorable("@snapshots/home/../../@root"));
        assert!(!restorable("@home"));
        assert!(restorable("@snapshots/data/2026-11-16-0300"));
        assert!(restorable("@snapshots/update/2026.12.02.1/data"));
        assert!(!restorable("@snapshots/data/../@root"));
        assert_eq!(stamp_title("2026-11-16-0300"), "2026-11-16 03:00 UTC");
    }

    #[test]
    fn rescue_helpers() {
        let menu = vec![
            "current 2026.12.01.1 0 3 asimaos-current+0-3".split(' ').map(String::from).collect::<Vec<_>>(),
            "backup 2026.11.22.1 - - asimaos-backup".split(' ').map(String::from).collect(),
        ];
        assert_eq!(good_version(&menu).unwrap().0, "2026.11.22.1"); // the current one keeps failing
        let fine =
            vec!["current 2026.12.01.1 2 1 asimaos-current+2-1".split(' ').map(String::from).collect::<Vec<_>>()];
        assert_eq!(good_version(&fine).unwrap().0, "2026.12.01.1");
        assert_eq!(space_needed(4 << 30, false), 10 << 30);
        assert_eq!(space_needed(10 << 30, false), 15 << 30);
        assert_eq!(space_needed(10 << 30, true), (15 << 30) / 2);
        assert_eq!(
            tidy_secret("fkcrtjbg ndhvhjrl bucdbhit tirlukce hkjgrdlg kbtnbilh djvbrkfu ihfcehcn"),
            "fkcrtjbg-ndhvhjrl-bucdbhit-tirlukce-hkjgrdlg-kbtnbilh-djvbrkfu-ihfcehcn"
        );
        assert_eq!(
            tidy_secret("FKCRTJBG-NDHVHJRL-BUCDBHIT-TIRLUKCE-HKJGRDLG-KBTNBILH-DJVBRKFU-IHFCEHCN"),
            "fkcrtjbg-ndhvhjrl-bucdbhit-tirlukce-hkjgrdlg-kbtnbilh-djvbrkfu-ihfcehcn"
        );
        // A passphrase stays as it was typed: its spaces are part of it.
        assert_eq!(tidy_secret("my pass phrase"), "my pass phrase");
        assert_eq!(tidy_secret(" Leading and trailing "), " Leading and trailing ");
        assert_eq!(usr_hash(b"...root=x asimaos.usrhash=ab12ef rw..."), Some("ab12ef".into()));
        assert_eq!(wipe_word("S4EVNF0M123456"), "3456");
        assert_eq!(wipe_word("AB"), "ERASE");
    }
}
