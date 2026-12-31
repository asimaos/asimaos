//! aosupd: make and check Asima OS update files (.aosupd).
//!
//!   aosupd keygen PREFIX                       PREFIX.key (secret) + PREFIX.pub
//!   aosupd pack --key K --version V [--channel C] [--min-from V] [--product-id ID]
//!                [--level N] [--created TIME]
//!                --slot FILE --slot FILE --uki FILE [--bootloader FILE] [--shim FILE --shim FILE] [--rescue FILE]
//!                [--migration FILE]… [--notes FILE] [--chain FILE] [--part KIND=FILE]… -o OUT.aosupd
//!                                               --part: a part of a kind only later versions know
//!                                               (kept for the new version by the installed updater)
//!   aosupd inspect --key PUB [--foreign any|FINGERPRINT] [--allow-unsigned] FILE
//!                                               manifest and signer as JSON (signature checked; a
//!                                               later Asima OS key through the file's links, or,
//!                                               with --foreign, another builder's key; --allow-unsigned
//!                                               also accepts a file with no keys; never a key in
//!                                               broken.list beside PUB)
//!   aosupd key-link --key OLD.key --new NEW.pub a key change's link line (build/keys/chain.list)
//!   aosupd verify --key PUB FILE               signature, manifest and every part
//!                                               (--key: release.pub also trusts a release-next.pub
//!                                               beside it; a directory trusts every *.pub)
//!   aosupd sign --key KEY FILE                 FILE.sig: a detached Ed25519 signature
//!   aosupd verify-file --key PUB FILE          checks FILE against FILE.sig
//!   aosupd key-info --key PUB                  the key as PEM, and its fingerprint
//!   aosupd install --key PUB --slots DIR --esp DIR [--staged DIR] [--rewrite] [--json]
//!                [--foreign FINGERPRINT] [--allow-unsigned] FILE
//!                                               writes a version and makes it "current" in the start
//!                                               menu (used by Asima Rescue); JSON event lines
//!   aosupd reset-flags --data DIR --version V   flags for a flavour switch: settings reset at the
//!                                               next start and the old versions removed after it
//!                                               starts well (used by Asima Updater and Rescue)
//!   aosupd boot list|loader-conf --esp DIR      the start menu: current / backup / failed (JSON;
//!                                               with --plain: "ROLE VERSION LEFT DONE ID" lines)
//!   aosupd boot promote|make-current --esp DIR --version V
//!   aosupd boot mark-unfinished --esp DIR --running V
//!                                               after a good start of the backup: the current version,
//!                                               out of tries, says "didn't finish starting" (D58)
//!   aosupd boot rescue --esp DIR                the Rescue entry exists exactly when its image does

use anyhow::{bail, Context, Result};
use asimaos_update::{
    boot, fingerprint, install, key_link, keygen, load_public_key, load_secret_key, load_trust, load_trusted_keys,
    pack, public_key_pem, reset, sign_file, verify_file, Kind, Mode, PackOptions, SignedBy, Targets, Update,
};
use serde_json::json;
use std::fs::File;
use std::path::PathBuf;

fn usage() -> ! {
    eprintln!("usage: aosupd keygen | pack | inspect | verify | install  (see the source header)");
    std::process::exit(2)
}

struct Args(Vec<String>);

impl Args {
    fn take(&mut self, flag: &str) -> Option<String> {
        let i = self.0.iter().position(|a| a == flag)?;
        self.0.remove(i);
        (i < self.0.len()).then(|| self.0.remove(i))
    }
    fn take_all(&mut self, flag: &str) -> Vec<String> {
        let mut v = Vec::new();
        while let Some(x) = self.take(flag) {
            v.push(x);
        }
        v
    }
    fn flag(&mut self, flag: &str) -> bool {
        match self.0.iter().position(|a| a == flag) {
            Some(i) => {
                self.0.remove(i);
                true
            }
            None => false,
        }
    }
    fn none(self) -> Result<()> {
        anyhow::ensure!(self.0.is_empty(), "unexpected {:?}", self.0);
        Ok(())
    }

    fn rest(self) -> Result<PathBuf> {
        match self.0.as_slice() {
            [one] => Ok(PathBuf::from(one)),
            _ => bail!("expected one file, got {:?}", self.0),
        }
    }
}

/// Takes --key (the release key; `broken.list` beside it is honoured), `--foreign FINGERPRINT`
/// (another builder's key the person confirmed: Asima Rescue) and the one remaining argument, the
/// update file; anything else is a mistake.
fn open(mut a: Args) -> Result<Update> {
    let mut trust = load_trust(&PathBuf::from(a.take("--key").context("--key PUB is required")?))?;
    trust.foreign = a.take("--foreign");
    trust.allow_unsigned = a.flag("--allow-unsigned");
    let file = a.rest()?;
    Update::open_with(File::open(&file).with_context(|| format!("can't open {}", file.display()))?, &trust)
}

/// Who signed an opened file, for `inspect` and `verify`: { fingerprint, trust (release, chain,
/// foreign, unsigned) }.
fn signer_json(u: &Update) -> serde_json::Value {
    match &u.signer {
        Some((key, by)) => json!({ "fingerprint": fingerprint(key), "trust": match by {
            SignedBy::Release => "release",
            SignedBy::Chain(_) => "chain",
            SignedBy::Foreign => "foreign",
        } }),
        None => json!({ "fingerprint": "", "trust": "unsigned" }),
    }
}

fn event(json_mode: bool, v: serde_json::Value) {
    if json_mode {
        println!("{v}");
    } else if let Some(m) = v.get("message").and_then(|m| m.as_str()) {
        println!("{m}");
    }
}

fn main() {
    let mut args: Vec<String> = std::env::args().skip(1).collect();
    if args.is_empty() {
        usage();
    }
    let cmd = args.remove(0);
    let json_mode = args.iter().any(|a| a == "--json");
    if let Err(e) = run(&cmd, Args(args)) {
        if json_mode {
            println!("{}", json!({ "event": "error", "message": e.to_string() }));
        } else {
            eprintln!("aosupd: {e:#}");
        }
        std::process::exit(1);
    }
}

fn run(cmd: &str, mut a: Args) -> Result<()> {
    match cmd {
        "keygen" => keygen(&a.rest()?),
        "sign" => {
            let key = load_secret_key(&PathBuf::from(a.take("--key").context("--key KEY is required")?))?;
            let sig = sign_file(&key, &a.rest()?)?;
            println!("{}", sig.display());
            Ok(())
        }
        "verify-file" => {
            let keys = load_trusted_keys(&PathBuf::from(a.take("--key").context("--key PUB is required")?))?;
            let file = a.rest()?;
            verify_file(&keys, &file)?;
            println!("{}: the signature is good", file.display());
            Ok(())
        }
        // A key change: the new key, signed by the one before it; the line goes into the build's
        // chain file (build/keys/chain.list) and from there into every later update file.
        "key-link" => {
            let old = load_secret_key(&PathBuf::from(a.take("--key").context("--key OLD.key is required")?))?;
            let new = load_public_key(&PathBuf::from(a.take("--new").context("--new NEW.pub is required")?))?;
            a.none()?;
            println!("{}", key_link(&old, &new));
            Ok(())
        }
        "key-info" => {
            let key = load_public_key(&PathBuf::from(a.take("--key").context("--key PUB is required")?))?;
            a.none()?;
            print!("{}", public_key_pem(&key));
            println!("Fingerprint (SHA-256): {}", fingerprint(&key));
            Ok(())
        }
        "pack" => {
            let key = load_secret_key(&PathBuf::from(a.take("--key").context("--key is required")?))?;
            let mut parts: Vec<(Kind, PathBuf)> = Vec::new();
            for (flag, kind) in [
                ("--slot", Kind::Slot),
                ("--uki", Kind::Uki),
                ("--bootloader", Kind::Bootloader),
                ("--shim", Kind::Shim),
                ("--rescue", Kind::Rescue),
                ("--migration", Kind::Migration),
                ("--notes", Kind::Notes),
            ] {
                parts.extend(a.take_all(flag).into_iter().map(|p| (kind, PathBuf::from(p))));
            }
            let extra = a
                .take_all("--part")
                .into_iter()
                .map(|v| {
                    let (kind, file) = v.split_once('=').context("--part needs KIND=FILE")?;
                    Ok((kind.to_string(), PathBuf::from(file)))
                })
                .collect::<Result<Vec<_>>>()?;
            let o = PackOptions {
                version: a.take("--version").context("--version is required")?,
                channel: a.take("--channel").unwrap_or_else(|| "stable".into()),
                product_id: a.take("--product-id"),
                min_from: a.take("--min-from"),
                created: a.take("--created").unwrap_or_default(),
                parts,
                extra,
                // The build's key changes (aosupd key-link lines), carried in every file.
                chain: match a.take("--chain") {
                    Some(f) => std::fs::read_to_string(&f)
                        .with_context(|| format!("can't read {f}"))?
                        .lines()
                        .filter(|l| l.starts_with("link "))
                        .map(String::from)
                        .collect(),
                    None => Vec::new(),
                },
                level: a.take("--level").map(|l| l.parse()).transpose()?.unwrap_or(19),
            };
            let out = PathBuf::from(a.take("-o").context("-o OUT.aosupd is required")?);
            pack(&o, &key, &out)
        }
        "inspect" | "verify" => {
            let verify = cmd == "verify";
            let mut u = open(a)?;
            if verify {
                u.check_parts(&mut |_, _| {})?;
            }
            let m = &u.manifest;
            let files: Vec<_> = m
                .files
                .iter()
                .map(|e| {
                    json!({
                "name": e.name, "kind": e.kind_name, "size": e.size, "stored": e.stored, "zstd": e.zstd })
                })
                .collect();
            println!(
                "{}",
                serde_json::to_string_pretty(&json!({
                    "signature": if u.signer.is_some() { "valid" } else { "none" }, "partsChecked": verify,
                    "product": m.product, "productId": m.product_id,
                    "version": m.version, "channel": m.channel,
                    "arch": m.arch, "minFrom": m.min_from,
                    "unpackedSize": m.unpacked, "files": files, "signer": signer_json(&u),
                }))?
            );
            Ok(())
        }
        "install" => {
            let json_mode = a.flag("--json");
            let slots = PathBuf::from(a.take("--slots").context("--slots DIR is required")?);
            let esp = PathBuf::from(a.take("--esp").context("--esp DIR (the ESP's mount point) is required")?);
            let staged = a.take("--staged").map(PathBuf::from).unwrap_or_else(|| slots.join("staged"));
            let mode = if a.flag("--rewrite") { Mode::Rewrite } else { Mode::Resume };
            // Another builder's file is installed only for the exact key the person confirmed.
            if a.0.iter().any(|x| x == "any") {
                bail!("--foreign needs the confirmed key's fingerprint");
            }
            event(json_mode, json!({ "event": "step", "id": "verify", "state": "active" }));
            let mut u = open(a)?;
            u.check_parts(&mut |done, total| {
                if json_mode && done % (64 << 20) < (1 << 20) {
                    println!("{}", json!({ "event": "progress", "value": 0.05 * done as f64 / total.max(1) as f64, "detail": "Checking the update file" }));
                }
            })?;
            event(json_mode, json!({ "event": "step", "id": "verify", "state": "done" }));
            event(json_mode, json!({ "event": "step", "id": "write", "state": "active" }));
            let mut last = 0.0;
            let done =
                install(&mut u, &Targets { slots, uki_dir: esp.join(boot::UKI_DIR), staged }, mode, &mut |p, d| {
                    if json_mode && p - last >= 0.005 {
                        last = p;
                        println!("{}", json!({ "event": "progress", "value": 0.05 + 0.9 * p, "detail": d }));
                    }
                })?;
            let title_product = if u.manifest.product.trim().is_empty() {
                asimaos_update::PRODUCT
            } else {
                u.manifest.product.as_str()
            };
            let dropped = boot::promote_named(&esp, &done.version, title_product)?;
            event(json_mode, json!({ "event": "step", "id": "write", "state": "done" }));
            event(
                json_mode,
                json!({ "event": "done", "message": format!("{} {} is written.", asimaos_update::PRODUCT, done.version),
                                     "version": done.version, "kept": done.kept, "dropped": dropped }),
            );
            Ok(())
        }
        "reset-flags" => {
            let data = PathBuf::from(a.take("--data").context("--data DIR is required")?);
            let version = a.take("--version").context("--version is required")?;
            a.none()?;
            let upper = data.join("overlay/etc/upper");
            let passwd = std::fs::read_to_string(upper.join("passwd")).unwrap_or_default();
            reset::schedule_flavour_reset(&upper, &passwd, &data.join("flags"), &version)?;
            Ok(())
        }
        "boot" => {
            let what = if a.0.is_empty() { String::new() } else { a.0.remove(0) };
            let esp = PathBuf::from(a.take("--esp").context("--esp DIR is required")?);
            match what.as_str() {
                "list" if a.flag("--plain") => {
                    // For shell scripts (Asima Rescue): "ROLE VERSION LEFT DONE ID", current first;
                    // LEFT and DONE are "-" for an entry that started fine.
                    let mut es = boot::entries(&esp);
                    es.sort_by_key(|e| {
                        ["current", "backup", "failed"].iter().position(|r| *r == e.role.name()).unwrap_or(9)
                    });
                    for e in es {
                        let (left, done) =
                            e.tries.map_or(("-".to_string(), "-".to_string()), |t| (t.0.to_string(), t.1.to_string()));
                        println!("{} {} {left} {done} {}", e.role.name(), e.version, e.id());
                    }
                }
                "list" => {
                    let list: Vec<_> = boot::entries(&esp).iter().map(|e| json!({
                        "role": e.role.name(), "version": e.version, "id": e.id(), "blessed": e.blessed(), "bad": e.bad(),
                        "triesLeft": e.tries.map(|t| t.0), "triesDone": e.tries.map(|t| t.1) })).collect();
                    println!("{}", serde_json::to_string_pretty(&list)?);
                }
                // The person's choices (shown at every start or hidden, the order) are kept.
                "loader-conf" => print!("{}", boot::loader_conf(boot::menu_shown(&esp), &boot::order(&esp))),
                "promote" => println!(
                    "{}",
                    json!({ "dropped": boot::promote(&esp, &a.take("--version").context("--version V is required")?)? })
                ),
                "make-current" => println!(
                    "{}",
                    json!({ "dropped": boot::make_current(&esp, &a.take("--version").context("--version V is required")?)? })
                ),
                "mark-unfinished" => println!(
                    "{}",
                    json!({ "unfinished": boot::mark_unfinished(&esp, &a.take("--running").context("--running V is required")?)? })
                ),
                "rescue" => boot::sync_rescue(&esp)?,
                _ => bail!("aosupd boot list | loader-conf | promote | make-current | mark-unfinished | rescue"),
            }
            Ok(())
        }
        _ => usage(),
    }
}
