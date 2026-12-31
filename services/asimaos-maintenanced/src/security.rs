//! Secure Boot with the Asima OS key (D16) and the disk's secrets: TPM unlock (D10), passphrase and
//! recovery key. Secrets reach systemd-cryptenroll through its environment ($PASSWORD,
//! $NEWPASSWORD), never through its command line.

use anyhow::{bail, ensure, Context, Result};
use asimaos_svc::{cmd, efi, system, Root};
use serde_json::{json, Value};
use std::os::unix::fs::PermissionsExt;
use std::path::PathBuf;
use std::time::Duration;

pub const ASIMAOS_KEY: &str = "/usr/share/asimaos/keys/asimaos.der";
/// TPM unlock with systemd-pcrlock: the helper that keeps the policy in the TPM up to date, and
/// the policy file systemd-cryptenroll binds the disk to.
pub const PCRLOCK_HELPER: &str = "/usr/lib/asimaos/asimaos-pcrlock";
pub const PCRLOCK_JSON: &str = "/var/lib/systemd/pcrlock.json";
/// A re-enrolment waiting for its second step: {"new": slot, "old": [slots]} (versions before the
/// disk keys moved to the start: finished at the next start, apply_keys).
pub const TPM_ROTATION: &str = "/var/lib/asimaos/tpm2-rotation.json";
/// Disk-key changes wait for the next start (D73, asimaos-official's question 4: the running system never
/// writes its own disk's key slots). Asima OS Manager stages them here: root only, in @reserve, which
/// is mounted for this service alone and is in no snapshot and no backup. The start-up image applies
/// them before anything of the system runs (`asimaos-maintenanced --apply-keys`, in /sysroot) and
/// removes them; Asima OS Manager shows what the start did (KEYS_RESULT).
pub const KEYS_PLAN: &str = "/run/initramfs/reserve/.keys-plan.json";
pub const KEYS_RESULT: &str = "/var/lib/asimaos/keys-result.json";
/// The service's own mode-700 runtime directory (RuntimeDirectory= in its unit): private working
/// files for root go here, never in the world-writable /tmp.
const SERVICE_WORKDIR: &str = "/run/asimaos-maintenanced";

/// The staged changes. `secret` is the current passphrase or recovery key that proved them (it
/// opened the disk when they were staged) and unlocks the key slots at the start.
#[derive(serde::Serialize, serde::Deserialize, Default, Debug, Clone, PartialEq)]
pub struct KeyPlan {
    pub secret: String,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub passphrase: Option<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub recovery_key: Option<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub tpm: Option<TpmPlan>,
    #[serde(default)]
    pub remove_tpm: bool,
    /// The start-up keyboard the new passphrase is typed with at every start (D59), when it
    /// changed with the passphrase: "layout" or "layout:variant".
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub startup_keyboard: Option<String>,
}

#[derive(serde::Serialize, serde::Deserialize, Default, Debug, Clone, PartialEq)]
pub struct TpmPlan {
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub pin: Option<String>,
    /// "4+7+11", "4+7" or "7+11", decided when it was staged.
    pub tier: String,
}

impl KeyPlan {
    /// What waits, in Asima OS Manager's words: "passphrase", "recovery-key", "tpm", "tpm-pin",
    /// "remove-tpm".
    pub fn pending(&self) -> Vec<&'static str> {
        let mut v = Vec::new();
        if self.passphrase.is_some() {
            v.push("passphrase");
        }
        if self.recovery_key.is_some() {
            v.push("recovery-key");
        }
        match &self.tpm {
            Some(t) if t.pin.is_some() => v.push("tpm-pin"),
            Some(_) => v.push("tpm"),
            None => {}
        }
        if self.remove_tpm {
            v.push("remove-tpm");
        }
        if self.startup_keyboard.is_some() {
            v.push("startup-keyboard");
        }
        v
    }
}

pub fn load_plan(root: &Root) -> KeyPlan {
    std::fs::read_to_string(root.path(KEYS_PLAN)).ok().and_then(|t| serde_json::from_str(&t).ok()).unwrap_or_default()
}

fn save_plan(root: &Root, plan: &KeyPlan) -> Result<()> {
    use std::os::unix::fs::OpenOptionsExt;
    let path = root.path(KEYS_PLAN);
    std::fs::create_dir_all(path.parent().context("bad path")?)
        .context("The disk keys' changes can't be kept for the next start (@reserve isn't open)")?;
    let tmp = path.with_extension("new");
    let mut f = std::fs::OpenOptions::new().write(true).create(true).truncate(true).mode(0o600).open(&tmp)?;
    std::io::Write::write_all(&mut f, serde_json::to_string(plan)?.as_bytes())?;
    f.sync_all()?;
    std::fs::rename(&tmp, &path)?;
    Ok(())
}

/// Removes the staged changes, their secrets written over first.
pub fn cancel_keys(root: &Root) -> Result<()> {
    let path = root.path(KEYS_PLAN);
    if let Ok(m) = std::fs::metadata(&path) {
        let _ = std::fs::write(&path, vec![0u8; m.len() as usize]);
        std::fs::remove_file(&path)?;
    }
    Ok(())
}

/// The current passphrase or recovery key must open the disk now (nothing is written).
async fn proves(dev: &str, secret: &str) -> Result<()> {
    let secret = crate::security::tidy_recovery_key(secret);
    cmd::run_with("cryptsetup", &["open", "--test-passphrase", "--key-file=-", dev], Some(secret.as_bytes()), &[])
        .await
        .map(|_| ())
        .map_err(|_| anyhow::anyhow!("That passphrase or recovery key doesn't unlock this disk"))
}

/// A recovery key typed with spaces, without dashes or in capitals, as systemd writes it.
pub fn tidy_recovery_key(s: &str) -> String {
    let key: String = s.chars().filter(|c| *c != ' ' && *c != '-').map(|c| c.to_ascii_lowercase()).collect();
    if key.len() == 64 && key.chars().all(|c| MODHEX.contains(c)) {
        key.as_bytes().chunks(8).map(|c| String::from_utf8_lossy(c).into_owned()).collect::<Vec<_>>().join("-")
    } else {
        s.to_string()
    }
}

const MODHEX: &str = "cbdefghijklnrtuv";

/// A recovery key as systemd makes them: 256 random bits, 8 groups of 8 "modhex" characters.
fn make_recovery_key() -> Result<String> {
    let mut bytes = [0u8; 32];
    std::io::Read::read_exact(&mut std::fs::File::open("/dev/urandom")?, &mut bytes)?;
    let hex: Vec<char> = MODHEX.chars().collect();
    let chars: String = bytes.iter().flat_map(|b| [hex[(b >> 4) as usize], hex[(b & 15) as usize]]).collect();
    Ok(chars.as_bytes().chunks(8).map(|c| String::from_utf8_lossy(c).into_owned()).collect::<Vec<_>>().join("-"))
}

/// The start-up keyboard a new passphrase may be typed with: a layout or layout:variant this
/// system knows (the XKB symbols file exists), in the same syntactic form as the installer.
pub fn valid_startup_keyboard(root: &Root, keyboard: &str) -> bool {
    asimaos_svc::keyboard::valid_keyboard(keyboard)
        && (!root.is_system()
            || root
                .path(&format!("/usr/share/X11/xkb/symbols/{}", asimaos_svc::keyboard::layout_of(keyboard)))
                .is_file())
}

/// Stages a new passphrase for the next start, and optionally the start-up keyboard it is typed
/// with at start-up (D59): the two change together, so the new passphrase is always typed with
/// the keyboard it was made with. Without `keyboard`, the start-up keyboard stays as it is.
pub async fn stage_passphrase(root: &Root, current: &str, new: &str, keyboard: Option<&str>) -> Result<()> {
    ensure!(new.chars().count() >= 8, "The new passphrase needs at least 8 characters");
    if let Some(k) = keyboard {
        ensure!(valid_startup_keyboard(root, k), "That keyboard layout doesn't exist on this computer");
    }
    let dev = luks_device().await?;
    proves(&dev, current).await?;
    let mut plan = load_plan(root);
    plan.secret = tidy_recovery_key(current);
    plan.passphrase = Some(new.to_string());
    if let Some(k) = keyboard {
        plan.startup_keyboard = Some(k.to_string());
    }
    save_plan(root, &plan)
}

/// Stages the start-up keyboard alone (the person keeps their passphrase, changes only the keyboard
/// the passphrase is typed with at every start).
pub fn stage_startup_keyboard(root: &Root, keyboard: &str) -> Result<()> {
    ensure!(valid_startup_keyboard(root, keyboard), "That keyboard layout doesn't exist on this computer");
    let mut plan = load_plan(root);
    plan.startup_keyboard = Some(keyboard.to_string());
    save_plan(root, &plan)
}

/// Stages a new recovery key for the next start and returns it, to be written down now: it opens
/// the disk from the next start; the old one works until then.
pub async fn stage_recovery_key(root: &Root, current: &str) -> Result<String> {
    let dev = luks_device().await?;
    proves(&dev, current).await?;
    let key = make_recovery_key()?;
    let mut plan = load_plan(root);
    plan.secret = tidy_recovery_key(current);
    plan.recovery_key = Some(key.clone());
    save_plan(root, &plan)?;
    Ok(key)
}

/// Stages TPM unlock for the next start: everything that can be checked now is (the chip, Secure
/// Boot, which tier this PC allows, the PIN's chip not locked); the policy in the TPM is brought up to
/// date now (it is the chip's, not the disk's). The start-up image then adds the slot, tries it (in
/// the start-up phase every tier can be tried) and only then removes the old ones.
pub async fn stage_tpm(root: &Root, secret: &str, pin: Option<&str>) -> Result<()> {
    let tier = prepare_tpm(root, pin).await?;
    let dev = luks_device().await?;
    proves(&dev, secret).await?;
    let mut plan = load_plan(root);
    plan.secret = tidy_recovery_key(secret);
    plan.tpm = Some(TpmPlan { pin: pin.map(String::from), tier: tier.name().to_string() });
    plan.remove_tpm = false;
    save_plan(root, &plan)
}

/// Stages turning TPM unlock off for the next start.
pub fn stage_remove_tpm(root: &Root) -> Result<()> {
    let mut plan = load_plan(root);
    plan.tpm = None;
    plan.remove_tpm = true;
    save_plan(root, &plan)
}
/// A TPM PIN (D49): at least this many characters, of any kind.
pub const PIN_MIN: usize = 4;
const PIN_MAX: usize = 64;
/// The Argon2id memory that hardens a TPM PIN. systemd sizes it from this computer's RAM by
/// default (up to half of it), and every start must find that much free before it can unlock.
const PIN_ARGON2ID_MEMORY: &str = "--tpm2-argon2id-memory=512M";
pub const POOL_MAPPING: &str = "crypt_pool";

pub async fn status(root: &Root) -> Value {
    let key = root.path(ASIMAOS_KEY);
    let key_s = key.to_string_lossy().into_owned();
    let mok = cmd::exists("mokutil") && key.is_file();
    let encrypted = root.path(&format!("/dev/mapper/{POOL_MAPPING}")).exists();
    let lockdown = std::fs::read_to_string(root.path("/sys/kernel/security/lockdown")).unwrap_or_default();
    let lockdown =
        lockdown.split_whitespace().find(|w| w.starts_with('[')).map(|w| w.trim_matches(['[', ']']).to_string());
    let lsms: Vec<String> = std::fs::read_to_string(root.path("/sys/kernel/security/lsm"))
        .unwrap_or_default()
        .trim()
        .split(',')
        .filter(|s| !s.is_empty())
        .map(String::from)
        .collect();
    // The probes are independent and each starts a tool; run them together and let every tool
    // time out rather than hold Status for ever.
    let approved = async move {
        mok && cmd::probe("mokutil", &["--test-key", &key_s]).await.is_some_and(|o| o.contains("already enrolled"))
    };
    let pending =
        async move { mok && cmd::probe("mokutil", &["--list-new"]).await.is_some_and(|o| o.contains("[key")) };
    let verity_fut = async { cmd::probe("dmsetup", &["status", "usr"]).await.is_some_and(|o| o.contains(" verity V")) };
    let retiring =
        async move { mok && cmd::probe("mokutil", &["--list-delete"]).await.is_some_and(|o| o.contains("[key")) };
    let tpm_state = async {
        let (mut tpm_enrolled, mut tpm_pin, mut recovery) = (false, false, false);
        if encrypted && root.is_system() {
            if let Ok(dev) = luks_device().await {
                for (_, kind) in keyslots(&dev).await.unwrap_or_default() {
                    tpm_enrolled |= kind == "tpm2";
                    recovery |= kind == "recovery";
                }
                tpm_pin = tpm_enrolled && tpm_pins(&luks_meta(&dev).await).iter().any(|&(_, pin)| pin);
            }
        }
        (tpm_enrolled, tpm_pin, recovery)
    };
    let other_fut = async {
        if mok && root.is_system() {
            other_keys(root).await.unwrap_or_default()
        } else {
            Vec::new()
        }
    };
    let own_fut = crate::ownkeys::status(root);
    let ext_fut = extensions(root);
    let (
        key_approved,
        key_pending,
        verity,
        retire_pending,
        (tpm_enrolled, tpm_pin, recovery),
        other_keys,
        own_keys,
        extensions,
    ) = tokio::join!(approved, pending, verity_fut, retiring, tpm_state, other_fut, own_fut, ext_fut);
    json!({
        "managed": true,
        "secureBoot": efi::secure_boot(root),
        "keyApproved": key_approved,
        "keyPending": key_pending,
        "encrypted": encrypted,
        "tpm": root.path("/sys/class/tpm/tpm0").exists(),
        "tpmEnrolled": tpm_enrolled,
        "tpmPin": tpm_pin,
        "tpmKnown": encrypted,
        // What TPM unlock binds the key to (D60): "4+7+11", "4+7" or "7+11"; empty for older set-ups.
        "tpmTier": if tpm_enrolled { std::fs::read_to_string(root.path(TPM_TIER)).unwrap_or_default().trim().to_string() } else { String::new() },
        // TPM unlock is set up without a PIN, but this start needed the passphrase (the start-up
        // image notes how the disk opened): it stopped working, so it should be set up again.
        "tpmMissed": tpm_enrolled && !tpm_pin
            && std::fs::read_to_string(root.path("/run/asimaos/disk-unlock")).is_ok_and(|w| w.trim() == "passphrase"),
        "recoveryEnrolled": recovery,
        // Disk-key changes waiting for the next start, and what the last start did with them (D73).
        "keysPending": load_plan(root).pending(),
        "keysResult": std::fs::read_to_string(root.path(KEYS_RESULT)).ok().and_then(|t| serde_json::from_str::<Value>(&t).ok()).unwrap_or(Value::Null),
        "lockdown": lockdown.unwrap_or_else(|| "none".into()),
        "lsms": lsms,
        "verity": verity,
        "otherKeys": other_keys,
        "ownKeys": own_keys,
        "retirePending": retire_pending,
        "extensions": extensions,
    })
}

/// Signed system extensions (D55): the ones merged into /usr now, and those asimaos-sysext left
/// out, with the reason.
async fn extensions(root: &Root) -> Value {
    let merged: Vec<String> = if root.is_system() {
        cmd::probe("systemd-sysext", &["list", "--json=short"])
            .await
            .and_then(|t| serde_json::from_str::<Value>(&t).ok())
            .and_then(|v| v.as_array().cloned())
            .unwrap_or_default()
            .iter()
            .filter_map(|e| e["name"].as_str().map(String::from))
            .collect()
    } else {
        Vec::new()
    };
    let dir = root.path("/var/lib/asimaos/refused-extensions");
    let mut refused: Vec<Value> = std::fs::read_dir(&dir)
        .map(|rd| {
            rd.flatten()
                .filter_map(|e| {
                    let file = e.file_name().to_string_lossy().into_owned();
                    let name = file.strip_suffix(".why")?;
                    let why = std::fs::read_to_string(e.path()).ok()?;
                    Some(json!({ "name": name, "why": why.trim() }))
                })
                .collect()
        })
        .unwrap_or_default();
    refused.sort_by(|a, b| a["name"].as_str().cmp(&b["name"].as_str()));
    json!({ "merged": merged, "refused": refused })
}

// ───────────────────────────────────────────────────────────────────────── Secure Boot (MOK)

/// Queues the Asima OS key for approval at the next start and returns the one-time code to type on
/// the blue MokManager screen. Digits only: MokManager reads the keyboard with the US layout.
pub async fn approve_key(root: &Root, workdir: &std::path::Path) -> Result<String> {
    let key = root.path(ASIMAOS_KEY);
    ensure!(key.is_file(), "The Asima OS key is missing from this system");
    let code = asimaos_svc::random_digits(8)?;
    let hash = cmd::run("mokutil", &[&format!("--generate-hash={code}")]).await?.stdout;
    let hash_file = workdir.join("mok.hash");
    std::fs::write(&hash_file, hash.trim())?;
    let result =
        cmd::run("mokutil", &["--import", &key.to_string_lossy(), "--hash-file", &hash_file.to_string_lossy()]).await;
    let _ = std::fs::remove_file(&hash_file);
    result?;
    Ok(format!("{} {}", &code[..4], &code[4..]))
}

pub async fn cancel_key() -> Result<()> {
    cmd::run("mokutil", &["--revoke-import"]).await.map(|_| ())
}

/// A key approved on this computer (in shim's MOK list).
struct MokKey {
    file: std::path::PathBuf,
    sha256: String,
    name: String,
    since: String,
}

/// The MOK list's keys, exported into `dir` (`mokutil --export` writes MOK-NNNN.der there).
async fn mok_keys(dir: &std::path::Path) -> Result<Vec<MokKey>> {
    std::fs::create_dir_all(dir)?;
    let mut export = tokio::process::Command::new("mokutil");
    export
        .arg("--export")
        .current_dir(dir)
        .stdout(std::process::Stdio::null())
        .stderr(std::process::Stdio::null())
        .kill_on_drop(true);
    let status = tokio::time::timeout(Duration::from_secs(20), export.status())
        .await
        .context("mokutil --export timed out")?
        .context("mokutil could not be started")?;
    ensure!(status.success(), "The approved keys could not be read");
    let mut keys = Vec::new();
    let mut files: Vec<_> = std::fs::read_dir(dir)?
        .flatten()
        .map(|e| e.path())
        .filter(|p| p.extension().is_some_and(|e| e == "der"))
        .collect();
    files.sort();
    for file in files {
        let f = file.to_string_lossy().into_owned();
        let out = cmd::run_timeout(
            "openssl",
            &[
                "x509",
                "-inform",
                "DER",
                "-in",
                &f,
                "-noout",
                "-subject",
                "-startdate",
                "-fingerprint",
                "-sha256",
                "-nameopt",
                "utf8,sep_comma_plus",
            ],
            15,
        )
        .await?;
        let (name, since, sha256) = describe_key(&out.stdout);
        keys.push(MokKey { file, sha256, name, since });
    }
    Ok(keys)
}

/// From `openssl x509 -subject -startdate -fingerprint`: the name (CN, or the whole subject), the
/// date it was made, and the SHA-256 fingerprint (hex, no colons).
fn describe_key(text: &str) -> (String, String, String) {
    let field = |prefix: &str| text.lines().find_map(|l| l.strip_prefix(prefix)).unwrap_or("").trim().to_string();
    let subject = field("subject=");
    let name = subject
        .split(',')
        .find_map(|part| part.trim().strip_prefix("CN=").or_else(|| part.trim().strip_prefix("CN = ")))
        .map(String::from)
        .unwrap_or(subject);
    let since = field("notBefore=");
    let sha = text
        .lines()
        .find_map(|l| l.split_once("Fingerprint=").map(|(_, v)| v))
        .unwrap_or("")
        .replace(':', "")
        .to_lowercase();
    (name, since, sha)
}

async fn key_fingerprint(der: &std::path::Path) -> Option<String> {
    let f = der.to_string_lossy().into_owned();
    let out =
        cmd::probe("openssl", &["x509", "-inform", "DER", "-in", &f, "-noout", "-fingerprint", "-sha256"]).await?;
    Some(describe_key(&out).2)
}

/// The shim the computer starts with (with Secure Boot through the Asima OS key, D16): the
/// firmware starts it as EFI/BOOT/BOOTX64.EFI and it starts systemd-boot as grubx64.efi.
fn shim_binary(root: &Root) -> Option<Vec<u8>> {
    let esp = system::esp(root);
    esp.join("EFI/BOOT/grubx64.efi").is_file().then(|| std::fs::read(esp.join("EFI/BOOT/BOOTX64.EFI")).ok()).flatten()
}

/// A certificate built into the shim itself (its maker's key, Fedora's for Asima OS's shim): the
/// MOK list shown at runtime carries it, but it was never approved on the blue screen, so it can't
/// be removed there (MokManager answers with a security violation). Found by its bytes in the shim.
fn built_into(shim: Option<&[u8]>, der: &std::path::Path) -> bool {
    match (shim, std::fs::read(der)) {
        (Some(shim), Ok(der)) if !der.is_empty() && der.len() <= shim.len() => {
            shim.windows(der.len()).any(|w| w == der.as_slice())
        }
        _ => false,
    }
}

/// The approved keys besides this version's Asima OS key: those of earlier builds, or of
/// another system on this computer. The person chooses which to retire. Each certificate once,
/// however often it was approved ("count"); those built into the shim are marked and can't be
/// chosen.
async fn other_keys(root: &Root) -> Result<Vec<Value>> {
    let dir = PathBuf::from(SERVICE_WORKDIR).join(format!("mok-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&dir);
    std::fs::create_dir_all(&dir)?;
    std::fs::set_permissions(&dir, std::fs::Permissions::from_mode(0o700))?;
    let keys = mok_keys(&dir).await;
    let current = key_fingerprint(&root.path(ASIMAOS_KEY)).await.unwrap_or_default();
    let shim = shim_binary(root);
    let result = keys.map(|keys| {
        let mut seen: Vec<(MokKey, u32, bool)> = Vec::new();
        for k in keys.into_iter().filter(|k| k.sha256 != current) {
            if let Some(entry) = seen.iter_mut().find(|(s, _, _)| s.sha256 == k.sha256) {
                entry.1 += 1;
            } else {
                let builtin = built_into(shim.as_deref(), &k.file);
                seen.push((k, 1, builtin));
            }
        }
        seen.into_iter()
            .map(|(k, count, builtin)| json!({ "id": k.sha256, "name": k.name, "since": k.since, "count": count, "builtin": builtin }))
            .collect()
    });
    let _ = std::fs::remove_dir_all(&dir);
    result
}

/// Retires approved keys (by fingerprint) at the next start: shim's MokManager removes them from
/// the MOK list and adds them to MOKX, so nothing signed with them starts again, even if someone
/// approves them anew. Both requests take the same one-time code; this version's own key can't
/// be retired.
pub async fn retire_keys(root: &Root, workdir: &std::path::Path, ids: &[String]) -> Result<String> {
    ensure!(!ids.is_empty(), "Choose the keys to retire");
    let current = key_fingerprint(&root.path(ASIMAOS_KEY)).await.unwrap_or_default();
    ensure!(!ids.contains(&current), "This version's own Asima OS key can't be retired");
    let dir = workdir.join("mok");
    let keys = mok_keys(&dir).await?;
    // One file per chosen certificate: the MOK list may hold the same one several times.
    let shim = shim_binary(root);
    let mut chosen: Vec<String> = Vec::new();
    let mut found: Vec<&str> = Vec::new();
    for k in keys.iter().filter(|k| ids.contains(&k.sha256)) {
        if found.contains(&k.sha256.as_str()) {
            continue;
        }
        ensure!(!built_into(shim.as_deref(), &k.file), "{} is built into the shim and can't be retired", k.name);
        found.push(&k.sha256);
        chosen.push(k.file.to_string_lossy().into_owned());
    }
    ensure!(ids.iter().all(|id| found.contains(&id.as_str())), "A chosen key is no longer approved on this computer");
    let code = asimaos_svc::random_digits(8)?;
    let hash = cmd::run("mokutil", &[&format!("--generate-hash={code}")]).await?.stdout;
    let hash_file = workdir.join("mok.hash");
    std::fs::write(&hash_file, hash.trim())?;
    let h = hash_file.to_string_lossy().into_owned();
    let mut delete = vec!["--delete"];
    delete.extend(chosen.iter().map(String::as_str));
    delete.extend(["--hash-file", h.as_str()]);
    let mut block = vec!["--mokx", "--import"];
    block.extend(chosen.iter().map(String::as_str));
    block.extend(["--hash-file", h.as_str()]);
    let result = match cmd::run("mokutil", &delete).await {
        Ok(_) => cmd::run("mokutil", &block).await.map(|_| ()),
        Err(e) => Err(e),
    };
    let _ = std::fs::remove_file(&hash_file);
    let _ = std::fs::remove_dir_all(&dir);
    if result.is_err() {
        let _ = cmd::run("mokutil", &["--revoke-delete"]).await;
    }
    result.context("The keys could not be queued for retiring")?;
    Ok(format!("{} {}", &code[..4], &code[4..]))
}

pub async fn cancel_retire() -> Result<()> {
    let _ = cmd::run("mokutil", &["--mokx", "--revoke-import"]).await;
    cmd::run("mokutil", &["--revoke-delete"]).await.map(|_| ())
}

// ───────────────────────────────────────────────────────────────────────── LUKS2

/// The LUKS2 partition behind the unlocked pool.
pub async fn luks_device() -> Result<String> {
    let out =
        cmd::run_timeout("cryptsetup", &["status", POOL_MAPPING], 15).await.context("This disk isn't encrypted")?;
    out.stdout
        .lines()
        .find_map(|l| l.trim().strip_prefix("device:").map(|d| d.trim().to_string()))
        .context("The encrypted partition was not found")
}

/// Enrolled key slots: (slot, kind) with kind password | recovery | tpm2 | fido2 | pkcs11.
pub async fn keyslots(dev: &str) -> Result<Vec<(u32, String)>> {
    let out = cmd::run_timeout("systemd-cryptenroll", &[dev], 20).await?;
    Ok(out
        .stdout
        .lines()
        .filter_map(|l| {
            let mut it = l.split_whitespace();
            let slot = it.next()?.parse().ok()?;
            Some((slot, it.next()?.to_string()))
        })
        .collect())
}

/// A TPM PIN (D49): at least four characters of any kind (digits are the easiest to type at the
/// start), on one line.
pub fn check_pin(pin: &str) -> Result<()> {
    let n = pin.chars().count();
    ensure!(n >= PIN_MIN, "The PIN needs at least {PIN_MIN} characters");
    ensure!(n <= PIN_MAX, "The PIN can have at most {PIN_MAX} characters");
    ensure!(!pin.chars().any(char::is_control), "The PIN can't contain line breaks or other control characters");
    Ok(())
}

/// TPM unlock (D43), staged: automatic (`pin` None, the recommended way) or, optionally, together with
/// a PIN typed at every start (D49). What can be checked in the running system is; returns the tier.
async fn prepare_tpm(root: &Root, pin: Option<&str>) -> Result<Tier> {
    if let Some(pin) = pin {
        check_pin(pin)?;
        // Wrong PINs at the start lock the TPM for a while (its dictionary-attack protection);
        // a new PIN couldn't even be tried then, so say so instead of failing vaguely.
        let caps = cmd::probe("tpm2_getcap", &["properties-variable"]).await;
        if let Some(secs) = caps.as_deref().and_then(lockout_seconds) {
            bail!(
                "After several wrong PINs the security chip waits before it accepts one again: try again in about {} minutes. The passphrase works meanwhile.",
                secs.div_ceil(60).max(1)
            );
        }
    }
    ensure!(root.path("/sys/class/tpm/tpm0").exists(), "This computer has no TPM 2.0 chip");
    // The TPM hands out the disk key only when this computer starts Asima OS the way it should
    // (D60): Secure Boot as it is now (PCR 7, always), and as many of these as the PC supports:
    // one of the Asima OS versions in the start menu (PCR 4: shim, the boot loader and the boot
    // image as the firmware measured them; systemd-pcrlock keeps the allowed values in the TPM up
    // to date with every update), and only during the start-up phase (PCR 11, measured by the boot
    // image itself and signed with this build's TPM key, so later versions keep working and the
    // running system can't take the key out again). Asima Rescue's boot image is never allowed.
    // Never PCR 7 alone: any boot image with the Asima OS key would open the disk.
    ensure!(
        efi::secure_boot(root) == "on",
        "Switch Secure Boot on first (approve the Asima OS key above): TPM unlock relies on it."
    );
    let boot_chain = cmd::probe("/usr/lib/systemd/systemd-pcrlock", &["is-supported", "--quiet"]).await.is_some()
        && cmd::run(PCRLOCK_HELPER, &["refresh", "--init"]).await.is_ok();
    Ok(match (boot_chain, phase_measured(root)) {
        (true, true) => Tier::Full,
        (true, false) => Tier::BootChain,
        (false, true) => Tier::Phase,
        (false, false) => bail!(
            "This computer's start can't be checked well enough for TPM unlock (neither the start-up programs nor the start-up phase are measured), so the passphrase stays."
        ),
    })
}

/// TPM unlock set up in the start-up image (apply_keys): a new slot is added with the staged tier
/// and tried at once (in the start-up phase every tier can be tried: PCR 11 still says "start-up");
/// only when it opens the disk do the old TPM slots go. Never leaves the disk without a way in: the
/// passphrase and the recovery key always work.
async fn enroll_tpm_at_start(root: &Root, secret: &str, pin: Option<&str>, tier: Tier) -> Result<()> {
    let dev = luks_device().await?;
    let before = tpm_slots(&dev).await?;
    let lock = format!("--tpm2-pcrlock={PCRLOCK_JSON}");
    let key = format!("--tpm2-public-key={PCR_PUBLIC_KEY}");
    // `--tpm2-public-key=` (empty) for the pcrlock policy alone: otherwise systemd-cryptenroll
    // would add the signed PCR 11 policy by itself (the boot image's public key lies in
    // /run/systemd), which a PC that doesn't measure PCR 11 then refuses.
    let mut args: Vec<&str> = vec!["--tpm2-device=auto"];
    match tier {
        Tier::Full => args.extend([key.as_str(), "--tpm2-public-key-pcrs=11", lock.as_str()]),
        Tier::BootChain => args.extend(["--tpm2-public-key=", lock.as_str()]),
        Tier::Phase => args.extend([key.as_str(), "--tpm2-public-key-pcrs=11", "--tpm2-pcrs=7"]),
    }
    // With a PIN, systemd hardens it with Argon2id before it reaches the TPM; wrong PINs count
    // towards the TPM's own lockout. The PIN goes through the environment, never the command line.
    if pin.is_some() {
        args.extend(["--tpm2-with-pin=yes", PIN_ARGON2ID_MEMORY]);
    }
    args.push(dev.as_str());
    let mut env = vec![("PASSWORD", secret)];
    if let Some(pin) = pin {
        env.push(("NEWPIN", pin));
    }
    // A slot with the very same policy is not added twice by systemd-cryptenroll (a PIN's value
    // isn't part of the policy): the old ones go first then, and the slot is made again.
    cmd::run_with("systemd-cryptenroll", &args, None, &env).await.map_err(wrong_secret)?;
    let mut added: Vec<u32> = tpm_slots(&dev).await?.into_iter().filter(|s| !before.contains(s)).collect();
    if added.is_empty() {
        wipe(&dev, &before).await;
        cmd::run_with("systemd-cryptenroll", &args, None, &env).await.map_err(wrong_secret)?;
        added = tpm_slots(&dev).await?;
    }
    let Some(&new) = added.first() else { bail!("The TPM slot was not added") };
    if !opens(&dev, new, pin).await {
        wipe(&dev, &[new]).await;
        bail!("The TPM wouldn't open the disk with the new setting, so nothing was changed");
    }
    wipe(&dev, &before.into_iter().filter(|s| *s != new).collect::<Vec<_>>()).await;
    let _ = std::fs::remove_file(root.path(TPM_ROTATION));
    note_tier(root, tier)
}

/// What TPM unlock binds the disk's key to on this PC (D60), strongest first; never PCR 7 alone.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Tier {
    /// PCR 4 + 7 + 11: the boot chain, Secure Boot, and only during the start-up phase.
    Full,
    /// PCR 4 + 7: where the boot image doesn't measure itself into PCR 11.
    BootChain,
    /// PCR 7 + 11: where the boot chain can't be predicted (firmware that runs extra programs).
    Phase,
}

impl Tier {
    pub fn name(self) -> &'static str {
        match self {
            Tier::Full => "4+7+11",
            Tier::BootChain => "4+7",
            Tier::Phase => "7+11",
        }
    }
}

/// The public half of this build's TPM key, as this start's boot image handed it over.
const PCR_PUBLIC_KEY: &str = "/run/systemd/tpm2-pcr-public-key.pem";
/// The tier the disk's TPM slot was made with (Asima OS Manager shows it).
pub const TPM_TIER: &str = "/var/lib/asimaos/tpm2-tier";

/// PCR 11 can be required when this start's boot image measured itself into it (systemd-stub
/// names the PCR in StubPcrKernelImage) and handed over its public TPM key.
fn phase_measured(root: &Root) -> bool {
    efi::string(root, "StubPcrKernelImage", efi::LOADER).is_some_and(|v| v.trim() == "11")
        && root.path(PCR_PUBLIC_KEY).is_file()
}

fn note_tier(root: &Root, tier: Tier) -> Result<()> {
    let file = root.path(TPM_TIER);
    std::fs::create_dir_all(file.parent().context("bad path")?)?;
    std::fs::write(file, format!("{}\n", tier.name()))?;
    Ok(())
}

/// After a re-enrolment, once per start (asimaos-maintenanced --tpm-rotation): when the new TPM slot
/// still opens the disk after a fresh start, the old ones are wiped; when it doesn't, the new one
/// goes and the old ones stay.
pub async fn finish_rotation(root: &Root) -> Result<()> {
    let file = root.path(TPM_ROTATION);
    let Ok(text) = std::fs::read_to_string(&file) else { return Ok(()) };
    let v: serde_json::Value = serde_json::from_str(&text).unwrap_or_default();
    let new = v["new"].as_u64().map(|n| n as u32);
    let old: Vec<u32> =
        v["old"].as_array().into_iter().flatten().filter_map(|s| s.as_u64().map(|n| n as u32)).collect();
    let dev = luks_device().await?;
    let slots = tpm_slots(&dev).await?;
    match new {
        Some(new) if slots.contains(&new) && opens(&dev, new, None).await => {
            let gone: Vec<u32> = old.into_iter().filter(|s| *s != new && slots.contains(s)).collect();
            wipe(&dev, &gone).await;
            eprintln!(
                "asimaos-maintenanced: TPM unlock: the new slot {new} works after a restart; old slots wiped: {gone:?}"
            );
        }
        Some(new) if slots.contains(&new) => {
            wipe(&dev, &[new]).await;
            eprintln!("asimaos-maintenanced: TPM unlock: the new slot {new} didn't open the disk after a restart; the old one stays");
        }
        _ => {}
    }
    std::fs::remove_file(file)?;
    Ok(())
}

/// The disk's TPM2 key slots.
async fn tpm_slots(dev: &str) -> Result<Vec<u32>> {
    Ok(keyslots(dev).await?.into_iter().filter(|(_, kind)| kind == "tpm2").map(|(s, _)| s).collect())
}

/// Whether the TPM opens the disk with key slot `slot` right now (its token, tried without
/// unlocking anything). A slot with a PIN gets `pin` on stdin, never on the command line.
async fn opens(dev: &str, slot: u32, pin: Option<&str>) -> bool {
    let meta = luks_meta(dev).await;
    let Some(token) = token_of(&meta, slot) else { return false };
    let id = token.to_string();
    let args = ["open", "--test-passphrase", "--token-only", "--token-id", &id, dev];
    cmd::run_with("cryptsetup", &args, pin.map(str::as_bytes), &[]).await.is_ok()
}

/// The disk's LUKS2 header as JSON (keyslots, tokens).
async fn luks_meta(dev: &str) -> Value {
    cmd::run_timeout("cryptsetup", &["luksDump", "--dump-json-metadata", dev], 20)
        .await
        .ok()
        .and_then(|out| serde_json::from_str(&out.stdout).ok())
        .unwrap_or_default()
}

/// When wrong PINs have locked the TPM (`tpm2_getcap properties-variable`): about how many seconds
/// until it accepts one again (each lockout interval forgives one wrong try).
fn lockout_seconds(caps: &str) -> Option<u64> {
    let value = |key: &str| {
        caps.lines().find_map(|l| l.trim().strip_prefix(key)?.trim_start().strip_prefix(':')).and_then(|v| {
            let v = v.trim();
            match v.strip_prefix("0x") {
                Some(hex) => u64::from_str_radix(hex, 16).ok(),
                None => v.parse().ok(),
            }
        })
    };
    if value("inLockout")? != 1 {
        return None;
    }
    let (counter, max) = (value("TPM2_PT_LOCKOUT_COUNTER").unwrap_or(1), value("TPM2_PT_MAX_AUTH_FAIL").unwrap_or(1));
    Some((counter + 1).saturating_sub(max).max(1) * value("TPM2_PT_LOCKOUT_INTERVAL").unwrap_or(0))
}

/// The TPM2 key slots, and whether each asks for a PIN (`tpm2-pin` in its token).
fn tpm_pins(meta: &Value) -> Vec<(u32, bool)> {
    let Some(tokens) = meta["tokens"].as_object() else { return Vec::new() };
    tokens
        .values()
        .filter(|t| t["type"] == "systemd-tpm2")
        .flat_map(|t| {
            let pin = t["tpm2-pin"].as_bool().unwrap_or(false);
            t["keyslots"].as_array().into_iter().flatten().filter_map(move |s| Some((s.as_str()?.parse().ok()?, pin)))
        })
        .collect()
}

/// The LUKS2 token that unlocks key slot `slot`.
fn token_of(meta: &serde_json::Value, slot: u32) -> Option<u32> {
    meta["tokens"].as_object()?.iter().find_map(|(id, tok)| {
        tok["keyslots"]
            .as_array()?
            .iter()
            .any(|s| s.as_str() == Some(&slot.to_string()))
            .then(|| id.parse().ok())
            .flatten()
    })
}

async fn wipe(dev: &str, slots: &[u32]) {
    if slots.is_empty() {
        return;
    }
    let list = slots.iter().map(u32::to_string).collect::<Vec<_>>().join(",");
    let _ = cmd::run("systemd-cryptenroll", &[&format!("--wipe-slot={list}"), dev]).await;
}

/// TPM unlock off, in the start-up image (apply_keys).
async fn remove_tpm_at_start(root: &Root) -> Result<()> {
    let _ = std::fs::remove_file(root.path(TPM_ROTATION));
    let _ = std::fs::remove_file(root.path(TPM_TIER));
    let dev = luks_device().await?;
    cmd::run("systemd-cryptenroll", &["--wipe-slot=tpm2", &dev]).await?;
    // The policy in the TPM and its copies go too; the disk no longer refers to them.
    let _ = cmd::run(PCRLOCK_HELPER, &["remove"]).await;
    Ok(())
}

/// The staged recovery key, in the start-up image: added as systemd-cryptenroll adds one (a key
/// slot with the fast key derivation a random key needs, and the "systemd-recovery" token that marks
/// it), so the system and Asima Rescue know it as the recovery key. The old ones go later (apply_keys).
async fn add_recovery_key(dev: &str, secret: &str, key: &str) -> Result<()> {
    use std::os::unix::fs::OpenOptionsExt;
    let before: Vec<u32> = keyslots(dev).await?.into_iter().map(|(s, _)| s).collect();
    let dir = std::path::Path::new("/run/asimaos-keys");
    std::fs::create_dir_all(dir)?;
    let write = |name: &str, text: &str| -> Result<std::path::PathBuf> {
        let p = dir.join(name);
        let mut f = std::fs::OpenOptions::new().write(true).create(true).truncate(true).mode(0o600).open(&p)?;
        std::io::Write::write_all(&mut f, text.as_bytes())?;
        Ok(p)
    };
    let old = write("old", secret)?;
    let new = write("new", key)?;
    let added = cmd::run(
        "cryptsetup",
        &[
            "luksAddKey",
            "--pbkdf",
            "pbkdf2",
            "--hash",
            "sha512",
            "--pbkdf-force-iterations",
            "1000",
            &format!("--key-file={}", old.display()),
            dev,
            &new.to_string_lossy(),
        ],
    )
    .await;
    let _ = std::fs::write(&old, vec![0u8; secret.len()]);
    let _ = std::fs::write(&new, vec![0u8; key.len()]);
    let _ = std::fs::remove_dir_all(dir);
    added.map_err(wrong_secret)?;
    let slots: Vec<(u32, String)> = keyslots(dev).await?;
    let Some(slot) = slots.iter().map(|(s, _)| *s).find(|s| !before.contains(s)) else {
        bail!("The recovery key's slot was not added")
    };
    let token = json!({ "type": "systemd-recovery", "keyslots": [slot.to_string()] }).to_string();
    if let Err(e) = cmd::run_with("cryptsetup", &["token", "import", dev], Some(token.as_bytes()), &[]).await {
        let _ = cmd::run("systemd-cryptenroll", &[&format!("--wipe-slot={slot}"), dev]).await;
        return Err(e.context("The recovery key couldn't be marked as one"));
    }
    Ok(())
}

/// Writes the start-up keyboard into /etc (install.conf's STARTUP_KEYBOARD/STARTUP_KEYMAP and
/// vconsole.conf), so the next start's passphrase prompt uses it. Runs in the start-up image
/// (apply_keys) with /etc already the system's own; never in the running system (D73).
fn apply_startup_keyboard(root: &Root, keyboard: &str) -> Result<()> {
    ensure!(valid_startup_keyboard(root, keyboard), "unknown start-up keyboard: {keyboard}");
    let conf_path = root.path("/etc/asimaos/install.conf");
    let conf = std::fs::read_to_string(&conf_path).unwrap_or_default();
    std::fs::create_dir_all(conf_path.parent().context("bad path")?)?;
    std::fs::write(&conf_path, asimaos_svc::keyboard::install_conf_with_keyboard(&conf, keyboard))?;
    let vconsole = root.path("/etc/vconsole.conf");
    std::fs::write(&vconsole, asimaos_svc::keyboard::vconsole_conf(keyboard))?;
    Ok(())
}

/// The staged disk-key changes, in the start-up image before anything of the system runs (the early
/// mount runs `asimaos-maintenanced --apply-keys` in /sysroot): TPM unlock first (set up or off),
/// then the new recovery key is added, then the new passphrase replaces the old ones, and only then
/// do the old recovery keys go, so the secret that proved the changes works until the end. Each step
/// is noted in KEYS_RESULT for Asima OS Manager; the plan goes, its secrets written over. Also
/// finishes a TPM set-up from a version before (TPM_ROTATION).
pub async fn apply_keys(root: &Root) -> Result<()> {
    if root.path(TPM_ROTATION).is_file() {
        if let Err(e) = finish_rotation(root).await {
            eprintln!("asimaos-maintenanced: the TPM's second step: {e}");
        }
    }
    let plan = load_plan(root);
    let pending = plan.pending();
    if pending.is_empty() {
        let _ = cancel_keys(root);
        return Ok(());
    }
    let mut done: Vec<&str> = Vec::new();
    let mut failed: Vec<Value> = Vec::new();
    let mut note = |what: &'static str, r: Result<()>| match r {
        Ok(()) => done.push(what),
        Err(e) => failed.push(json!({ "kind": what, "message": e.to_string() })),
    };
    let dev = luks_device().await?;
    if let Some(t) = &plan.tpm {
        let tier = match t.tier.as_str() {
            "4+7+11" => Tier::Full,
            "7+11" => Tier::Phase,
            _ => Tier::BootChain,
        };
        let what = if t.pin.is_some() { "tpm-pin" } else { "tpm" };
        note(what, enroll_tpm_at_start(root, &plan.secret, t.pin.as_deref(), tier).await);
    } else if plan.remove_tpm {
        note("remove-tpm", remove_tpm_at_start(root).await);
    }
    let old_recovery: Vec<u32> =
        keyslots(&dev).await?.into_iter().filter(|(_, k)| k == "recovery").map(|(s, _)| s).collect();
    let mut recovery_added = false;
    if let Some(key) = &plan.recovery_key {
        let r = add_recovery_key(&dev, &plan.secret, key).await;
        recovery_added = r.is_ok();
        note("recovery-key", r);
    }
    if let Some(new) = &plan.passphrase {
        let r = cmd::run_with(
            "systemd-cryptenroll",
            &["--password", "--wipe-slot=password", &dev],
            None,
            &[("PASSWORD", plan.secret.as_str()), ("NEWPASSWORD", new.as_str())],
        )
        .await
        .map(|_| ())
        .map_err(wrong_secret);
        note("passphrase", r);
    }
    if recovery_added {
        wipe(&dev, &old_recovery).await;
    }
    if let Some(keyboard) = &plan.startup_keyboard {
        let r = apply_startup_keyboard(root, keyboard);
        note("startup-keyboard", r);
    }
    let result = json!({ "done": done, "failed": failed });
    let file = root.path(KEYS_RESULT);
    std::fs::create_dir_all(file.parent().context("bad path")?)?;
    std::fs::write(&file, result.to_string())?;
    cancel_keys(root)?;
    eprintln!("asimaos-maintenanced: disk keys at this start: {result}");
    Ok(())
}

/// Recovery keys are 8 groups of 8 "modhex" characters.
pub fn find_recovery_key(text: &str) -> Option<String> {
    const MODHEX: &str = "cbdefghijklnrtuv";
    text.split_whitespace()
        .find(|w| {
            let groups: Vec<&str> = w.split('-').collect();
            groups.len() == 8 && groups.iter().all(|g| g.len() == 8 && g.chars().all(|c| MODHEX.contains(c)))
        })
        .map(String::from)
}

/// A rejected passphrase deserves a plain message.
fn wrong_secret(e: anyhow::Error) -> anyhow::Error {
    let s = e.to_string();
    if s.contains("No key available")
        || s.contains("ermission")
        || s.contains("ailed to unlock")
        || s.contains("Incorrect")
    {
        anyhow::anyhow!("That passphrase or recovery key doesn't unlock this disk")
    } else {
        e
    }
}

pub fn require_encrypted(root: &Root) -> Result<()> {
    if !root.path(&format!("/dev/mapper/{POOL_MAPPING}")).exists() {
        bail!("This disk isn't encrypted (it was installed without encryption)");
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    #[test]
    fn startup_keyboard_plan() {
        let plan = super::KeyPlan {
            secret: "secret".into(),
            passphrase: Some("new-passphrase".into()),
            startup_keyboard: Some("bd:probhat".into()),
            ..Default::default()
        };
        assert!(plan.pending().contains(&"startup-keyboard"));
        assert!(serde_json::to_string(&plan).unwrap().contains("startup_keyboard"));
        assert!(super::valid_startup_keyboard(&asimaos_svc::Root(std::path::PathBuf::from("/scratch")), "bd:probhat"));
        assert!(!super::valid_startup_keyboard(&asimaos_svc::Root(std::path::PathBuf::from("/scratch")), "bd:"));
        assert!(!super::valid_startup_keyboard(&asimaos_svc::Root(std::path::PathBuf::from("/scratch")), "US"));
    }

    #[test]
    fn recovery_key() {
        let out = "A secret recovery key has been generated for this volume:\n\n    \
                   fkcrtjbg-ndhvhjrl-bucdbhit-tirlukce-hkjgrdlg-kbtnbilh-djvbrkfu-ihfcehcn\n\nPlease save it.";
        assert_eq!(super::find_recovery_key(out).unwrap().len(), 71);
        assert!(super::find_recovery_key("no key here").is_none());
    }

    #[test]
    fn approved_keys() {
        let out = "subject=CN=Asima OS Secure Boot (2026-11-21),O=Asima OS\n\
                   notBefore=Nov 21 09:00:00 2026 GMT\n\
                   sha256 Fingerprint=AB:CD:01\n";
        let (name, since, sha) = super::describe_key(out);
        assert_eq!(name, "Asima OS Secure Boot (2026-11-21)");
        assert_eq!(since, "Nov 21 09:00:00 2026 GMT");
        assert_eq!(sha, "abcd01");
        assert_eq!(super::describe_key("subject=O=Someone\n").0, "O=Someone");
    }

    #[test]
    fn certificates_built_into_the_shim() {
        let dir = std::env::temp_dir().join(format!("ms-shim-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let builtin = dir.join("builtin.der");
        let approved = dir.join("approved.der");
        std::fs::write(&builtin, b"0\x82FEDORA-CA").unwrap();
        std::fs::write(&approved, b"0\x82REFIND-KEY").unwrap();
        let shim = b"MZ....code....0\x82FEDORA-CA....more code".to_vec();
        assert!(super::built_into(Some(&shim), &builtin));
        assert!(!super::built_into(Some(&shim), &approved));
        assert!(!super::built_into(None, &builtin), "no shim (systemd-boot started directly): nothing is built in");
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn token_of_a_slot() {
        let meta = serde_json::json!({ "tokens": {
            "0": { "type": "systemd-recovery", "keyslots": ["1"] },
            "2": { "type": "systemd-tpm2", "keyslots": ["3"] },
        }});
        assert_eq!(super::token_of(&meta, 3), Some(2));
        assert_eq!(super::token_of(&meta, 1), Some(0));
        assert_eq!(super::token_of(&meta, 5), None);
    }

    #[test]
    fn tpm_pins_and_pin_rules() {
        let meta = serde_json::json!({ "tokens": {
            "0": { "type": "systemd-recovery", "keyslots": ["1"] },
            "1": { "type": "systemd-tpm2", "keyslots": ["2"], "tpm2-pin": false },
            "3": { "type": "systemd-tpm2", "keyslots": ["4"], "tpm2-pin": true, "tpm2_pcrlock": true },
        }});
        let mut pins = super::tpm_pins(&meta);
        pins.sort();
        assert_eq!(pins, vec![(2, false), (4, true)]);
        assert!(super::tpm_pins(&serde_json::json!({})).is_empty());
        assert!(super::check_pin("2468").is_ok() && super::check_pin("blue sky 7").is_ok());
        assert!(super::check_pin("123").is_err());
        assert!(super::check_pin("12\n34").is_err());
        assert!(super::check_pin(&"9".repeat(65)).is_err());
    }

    #[test]
    fn tpm_lockout() {
        // As tpm2_getcap printed it in the VM after one wrong PIN at the start (3 of 3 tries).
        let locked = "TPM2_PT_PERMANENT:\n  lockoutAuthSet: 0\n  inLockout: 1\nTPM2_PT_LOCKOUT_COUNTER: 0x3\n\
                      TPM2_PT_MAX_AUTH_FAIL: 0x3\nTPM2_PT_LOCKOUT_INTERVAL: 0x3E8\nTPM2_PT_LOCKOUT_RECOVERY: 0x3E8\n";
        assert_eq!(super::lockout_seconds(locked), Some(1000));
        let open = locked.replace("inLockout: 1", "inLockout: 0");
        assert_eq!(super::lockout_seconds(&open), None);
        assert_eq!(super::lockout_seconds(""), None);
    }
}
