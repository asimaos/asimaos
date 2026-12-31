//! asimaos-maintenanced: the Asima OS Manager service (io.github.asimaos.Maintenance1 on the system bus).
//!
//! Looking after the installed system: the health check, Secure Boot and the disk's secrets,
//! snapshots, restoring /etc files and resetting the settings, and the factory reset.
//! Reading status never needs a password; every change is authorised with polkit for the caller.
//!
//!   asimaos-maintenanced                      system bus, polkit (started by D-Bus activation)
//!   asimaos-maintenanced --session --root DIR test mode: session bus, no polkit, a scratch system tree
//!   asimaos-maintenanced --snapshot-daily     every night (asimaos-snapshot.timer), when the schedule says so
//!   asimaos-maintenanced --tpm-rotation       asimaos-tpm-rotation.service: TPM unlock set up again, second step

mod crashes;
mod devicepacks;
mod etc;
mod health;
mod ownkeys;
mod report;
mod rescuestick;
mod reset;
mod schedule;
mod security;
mod status;
mod storage;
mod window;

use anyhow::Context;
use asimaos_svc::{polkit, snapshots, Root};
use std::path::PathBuf;
use std::sync::atomic::{AtomicU64, Ordering};
use std::time::Duration;
use zbus::{connection, fdo, interface, message::Header, Connection};

const NAME: &str = "io.github.asimaos.Maintenance1";
const PATH: &str = "/io/github/asimaos/Maintenance1";
const WORKDIR: &str = "/run/asimaos-maintenanced";
/// The pool's top level, for snapshots (private mount namespace).
const POOL: &str = "/run/asimaos-maintenanced/pool";

struct Maintenance {
    root: Root,
    polkit: bool,
    workdir: PathBuf,
    jobs: AtomicU64,
}

/// Errors carry a sentence meant for people (the outermost context), shown as is by the GUI.
fn failed(e: anyhow::Error) -> fdo::Error {
    fdo::Error::Failed(e.to_string())
}

impl Maintenance {
    async fn auth(&self, conn: &Connection, header: &Header<'_>, action: &str) -> fdo::Result<()> {
        polkit::authorize(conn, header, action, self.polkit).await
    }

    fn scratch(&self) -> fdo::Result<PathBuf> {
        let dir = self.workdir.join(format!("w{}", self.jobs.fetch_add(1, Ordering::Relaxed)));
        std::fs::create_dir_all(&dir).map_err(|e| fdo::Error::Failed(e.to_string()))?;
        Ok(dir)
    }
}

#[interface(name = "io.github.asimaos.Maintenance1")]
impl Maintenance {
    /// Everything Asima OS Manager shows, as a JSON object. No password needed.
    async fn status(&self) -> String {
        status::status(&self.root, POOL).await.to_string()
    }

    async fn run_health_check(&self) -> String {
        health::run(&self.root).await.to_string()
    }

    // ── Disk use and limits (D55) ──────────────────────────────────────────────

    /// How much each area takes and its limit, as JSON: containers, virtual machines and Nix
    /// programs (the system's and each person's), Flatpak apps, /home and /var. No password needed.
    async fn storage(&self) -> String {
        storage::status(&self.root).await.to_string()
    }

    /// A limit for one area ("nix", "vm", "containers:asha" …), in bytes; 0 removes it.
    async fn set_storage_limit(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        area: &str,
        bytes: u64,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.storage").await?;
        storage::set_limit(&self.root, area, bytes).await.map_err(failed)
    }

    /// Flatpak repair (D55) of the system's installation: every installed app and runtime is
    /// checked, broken objects are removed and what is missing is downloaded again. Returns
    /// Flatpak's report. (Each person's own installation is repaired without root.)
    async fn repair_flatpak(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<String> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.flatpak").await?;
        let out = asimaos_svc::cmd::run("flatpak", &["repair", "--system"]).await.map_err(failed)?;
        Ok(out.stdout)
    }

    // ── Snapshots ──────────────────────────────────────────────────────────────

    /// A snapshot of /home now (also taken every night). Returns its name.
    async fn snapshot_now(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<String> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.backup").await?;
        let pool = snapshots::Pool::open(&self.root, POOL).await.map_err(failed)?;
        pool.snapshot_home().await.map_err(failed)
    }

    /// Deletes one snapshot: an id from Status's list (`home/<stamp>` or `update/<version>`). The
    /// set from before the newest update stays: going back after a failed start needs it.
    async fn delete_snapshot(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        id: &str,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.backup").await?;
        let pool = snapshots::Pool::open(&self.root, POOL).await.map_err(failed)?;
        pool.remove(id).await.map_err(failed)
    }

    /// Clean up: deletes every snapshot but the newest of /home and the set from before the
    /// newest update. Returns how many went.
    async fn clean_up_snapshots(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<u32> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.backup").await?;
        let pool = snapshots::Pool::open(&self.root, POOL).await.map_err(failed)?;
        pool.clean_up().await.map(|n| n as u32).map_err(failed)
    }

    /// How often snapshots are taken by themselves: "daily", "weekly", "monthly" or "off".
    async fn set_snapshot_schedule(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        schedule: &str,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.backup").await?;
        schedule::set(&self.root, schedule).map_err(failed)
    }

    /// When the self-maintenance runs: "any", "night" or "evening".
    async fn set_maintenance_window(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        window: &str,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.backup").await?;
        window::set(&self.root, window).await.map_err(failed)
    }

    // ── Asima Rescue on a USB stick ─────────────────────────────────────────────

    /// The USB sticks that can take Asima Rescue, as JSON: [{ path, name, size, mounted }]. No
    /// password needed.
    async fn rescue_sticks(&self) -> fdo::Result<String> {
        rescuestick::sticks().await.map(|v| serde_json::Value::from(v).to_string()).map_err(failed)
    }

    /// Erases the stick and puts Asima Rescue on it; Status() follows it ("rescueStick").
    async fn make_rescue_stick(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        device: &str,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.rescue-stick").await?;
        rescuestick::make(&self.root, device, self.scratch()?).await.map_err(failed)
    }

    /// The start menu at every start (`true`), or only while a key is held at start (the default).
    async fn set_start_menu_shown(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        shown: bool,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.versions").await?;
        let esp = asimaos_svc::system::esp(&self.root);
        asimaos_update::boot::write_loader_conf(&esp, shown, &asimaos_update::boot::order(&esp)).map_err(failed)
    }

    /// The order of Asima OS's own start menu entries (2026-12-02): "current", "backup" and
    /// "rescue", each once; the one on top starts by itself. A new version still goes first for
    /// its trial.
    async fn set_start_order(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        order: Vec<String>,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.versions").await?;
        asimaos_svc::versions::set_order(&self.root, &order.join(" ")).map_err(failed)
    }

    // ── Problem report ───────────────────────────────────────────────

    /// The problem report as plain text, for the person to read and edit before saving it.
    async fn problem_report(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<String> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.report").await?;
        Ok(report::make(&self.root).await)
    }

    /// Forgets the recorded failed starts and kernel crashes (Health → "Clear old results").
    async fn clear_health_history(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<u32> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.health").await?;
        Ok(crashes::clear(&self.root) as u32)
    }

    // ── Secure Boot (D16) ──────────────────────────────────────────────────────

    /// Queues the Asima OS key for approval; returns the one-time code for the blue MOK screen.
    async fn approve_asimaos_key(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<String> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secureboot").await?;
        let dir = self.scratch()?;
        let r = security::approve_key(&self.root, &dir).await.map_err(failed);
        let _ = std::fs::remove_dir_all(&dir);
        r
    }

    async fn cancel_key_approval(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secureboot").await?;
        security::cancel_key().await.map_err(failed)
    }

    // ── Disk secrets (D10) ─────────────────────────────────────────────────────

    async fn enroll_tpm(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        secret: &str,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secrets").await?;
        security::require_encrypted(&self.root).map_err(failed)?;
        // Applied at the next start, before anything of the system runs (D73).
        security::stage_tpm(&self.root, secret, None).await.map_err(failed)
    }

    /// The optional way (D49): the TPM opens the disk only together with a PIN typed at every start.
    async fn enroll_tpm_pin(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        secret: &str,
        pin: &str,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secrets").await?;
        security::check_pin(pin).map_err(failed)?;
        security::require_encrypted(&self.root).map_err(failed)?;
        security::stage_tpm(&self.root, secret, Some(pin)).await.map_err(failed)
    }

    async fn remove_tpm(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secrets").await?;
        security::require_encrypted(&self.root).map_err(failed)?;
        security::stage_remove_tpm(&self.root).map_err(failed)
    }

    async fn change_passphrase(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        current: &str,
        new: &str,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secrets").await?;
        security::require_encrypted(&self.root).map_err(failed)?;
        security::stage_passphrase(&self.root, current, new, None).await.map_err(failed)
    }

    /// Changes the disk passphrase and the keyboard it is typed with at every start (D59), staged
    /// together: the new passphrase is always typed with the keyboard it was made with.
    async fn change_passphrase_with_keyboard(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        current: &str,
        new: &str,
        keyboard: &str,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secrets").await?;
        security::require_encrypted(&self.root).map_err(failed)?;
        security::stage_passphrase(&self.root, current, new, Some(keyboard)).await.map_err(failed)
    }

    /// Changes only the keyboard the disk passphrase is typed with at every start (D59).
    async fn set_startup_keyboard(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        keyboard: &str,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secrets").await?;
        security::stage_startup_keyboard(&self.root, keyboard).map_err(failed)
    }

    /// A new recovery key, returned once to be written down: it opens the disk from the next start,
    /// when the old one goes (until then the old one works).
    async fn new_recovery_key(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        current: &str,
    ) -> fdo::Result<String> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secrets").await?;
        security::require_encrypted(&self.root).map_err(failed)?;
        security::stage_recovery_key(&self.root, current).await.map_err(failed)
    }

    /// The disk-key changes waiting for the next start are dropped (their secrets written over).
    async fn cancel_key_changes(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secrets").await?;
        security::cancel_keys(&self.root).map_err(failed)
    }

    /// What the last start did with the disk-key changes has been seen: Asima OS Manager stops
    /// showing it.
    async fn keys_result_seen(&self) -> fdo::Result<()> {
        match std::fs::remove_file(self.root.path(security::KEYS_RESULT)) {
            Err(e) if e.kind() != std::io::ErrorKind::NotFound => Err(failed(e.into())),
            _ => Ok(()),
        }
    }

    // ── System changes ─────────────────────────────────────────────────────────

    /// /etc's changes as JSON (path, kind, secret): the overlay's upper layer is only mounted for
    /// this service (D73). No password needed: it names files, as /etc itself does.
    async fn etc_changes(&self) -> String {
        serde_json::Value::from(etc::changes(&self.root)).to_string()
    }

    /// One changed /etc file's difference from its factory version; never a secret file's.
    async fn etc_diff(&self, path: &str) -> fdo::Result<String> {
        etc::diff(&self.root, path).await.map_err(failed)
    }

    /// Schedules restoring the factory version of one /etc file at the next start.
    async fn restore_etc(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        path: &str,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.etc").await?;
        etc::schedule(&self.root, path).map_err(failed)
    }

    /// Own Secure Boot keys, step 1: saves the firmware's db, KEK and dbx and makes this
    /// computer's Platform Key and KEK. Then the person puts the firmware into Setup Mode.
    async fn prepare_own_keys(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secureboot").await?;
        ownkeys::prepare(&self.root).await.map_err(failed)
    }

    /// Own Secure Boot keys, in Setup Mode: writes dbx, db (the kept certificates plus the
    /// Asima OS key), KEK and the Platform Key. `drop`: fingerprints to leave out.
    async fn enroll_own_keys(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        drop: Vec<String>,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secureboot").await?;
        ownkeys::enroll(&self.root, &drop).await.map_err(failed)
    }

    /// Retires approved Secure Boot keys (SHA-256 fingerprints from Status): removed from the MOK
    /// list and blocked in MOKX at the next start, confirmed with the returned one-time code.
    async fn retire_keys(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        ids: Vec<String>,
    ) -> fdo::Result<String> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secureboot").await?;
        let dir = self.scratch()?;
        let r = security::retire_keys(&self.root, &dir, &ids).await.map_err(failed);
        let _ = std::fs::remove_dir_all(&dir);
        r
    }

    async fn cancel_retire_keys(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.secureboot").await?;
        security::cancel_retire().await.map_err(failed)
    }

    /// `once`: start `version` at the next start only. Otherwise make it "current" in the start
    /// menu: going back to the backup, "Try it again" for a version that didn't finish starting,
    /// "Keep this one" for the backup that runs instead (D58). Moved from Asima Updater (Stable 1.12).
    async fn set_default_version(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        version: &str,
        once: bool,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.versions").await?;
        asimaos_svc::versions::set_default(&self.root, version, once).await.map_err(failed)
    }

    /// "Reset settings": the system's settings and the caller's desktop and app settings go back
    /// to this version's defaults at the next start (the accounts, files, networks, language,
    /// keyboard and time zone stay), then the computer restarts. Returns how many /etc entries
    /// are reset.
    async fn reset_settings(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<u32> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.etc").await?;
        let sender = header.sender().ok_or_else(|| fdo::Error::AccessDenied("no sender".into()))?.to_owned();
        let uid = fdo::DBusProxy::new(conn).await?.get_connection_unix_user(sender.into()).await?;
        let person = etc::person(&self.root, uid).map_err(failed)?;
        let n = etc::schedule_reset(&self.root, &person).await.map_err(failed)?;
        if self.root.is_system() {
            asimaos_svc::cmd::run("systemctl", &["reboot"]).await.map_err(failed)?;
        }
        Ok(n as u32)
    }

    // ── Reset (D7, D12, D13) ───────────────────────────────────────────────────

    /// Stages the fresh account (JSON: fullName, username, password, passphrase, current).
    /// Returns JSON { recoveryKey, username }; the key is empty without encryption.
    async fn prepare_factory_reset(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        fresh: &str,
    ) -> fdo::Result<String> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.reset").await?;
        let fresh: reset::Fresh = serde_json::from_str(fresh).map_err(|e| fdo::Error::InvalidArgs(e.to_string()))?;
        reset::prepare(&self.root, fresh).await.map(|v| v.to_string()).map_err(failed)
    }

    async fn cancel_factory_reset(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.reset").await?;
        reset::cancel(&self.root).await.map_err(failed)
    }

    // ── Device-support packs (D87) ─────────────────────────────────────────────

    /// The optional signed device packs: whether a matching device is present and whether the
    /// pack is installed (`/var/lib/extensions`). No password needed.
    async fn device_packs(&self) -> String {
        devicepacks::status(&self.root).to_string()
    }

    /// Adds a signed device pack: its image goes to /var/lib/extensions and asimaos-sysext merges
    /// it after checking the signature against the build's certificate.
    async fn install_device_pack(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        id: &str,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.device-pack").await?;
        devicepacks::install(&self.root, id).await.map_err(failed)
    }

    /// Removes an installed device pack (its drivers and tools go at the next refresh).
    async fn remove_device_pack(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
        id: &str,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.device-pack").await?;
        devicepacks::remove(&self.root, id).await.map_err(failed)
    }

    /// Marks the staged reset and restarts; the initramfs carries it out.
    async fn schedule_factory_reset(
        &self,
        #[zbus(header)] header: Header<'_>,
        #[zbus(connection)] conn: &Connection,
    ) -> fdo::Result<()> {
        self.auth(conn, &header, "io.github.asimaos.maintenance.reset").await?;
        reset::schedule(&self.root).map_err(failed)?;
        if self.root.is_system() {
            asimaos_svc::cmd::run("systemctl", &["reboot"]).await.map_err(failed)?;
        }
        Ok(())
    }
}

#[tokio::main]
async fn main() -> anyhow::Result<()> {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let (mut session, mut root) = (false, Root::system());
    let mut i = 0;
    while i < args.len() {
        match args[i].as_str() {
            "--session" => session = true,
            "--root" => {
                i += 1;
                root = Root(PathBuf::from(args.get(i).context("--root needs a directory")?));
            }
            "--version" => {
                println!("asimaos-maintenanced {}", env!("CARGO_PKG_VERSION"));
                return Ok(());
            }
            // Every night (asimaos-snapshot.timer): a snapshot when the schedule says one is due.
            "--snapshot-daily" => {
                let pool = snapshots::Pool::open(&root, POOL).await?;
                let when = schedule::get(&root);
                if !schedule::due(&when, pool.days_since_newest()) {
                    println!("Asima OS: no snapshot due (schedule: {when})");
                    return Ok(());
                }
                let name = pool.snapshot_home().await?;
                println!("Asima OS: snapshot {name} of /home and the settings");
                return Ok(());
            }
            // In the start-up image, in /sysroot, before anything of the system runs (the early mount):
            // the disk-key changes staged in Asima OS Manager (D73), and the second step of a TPM
            // set-up from a version before.
            "--apply-keys" => {
                security::apply_keys(&root).await?;
                return Ok(());
            }
            other => anyhow::bail!("unknown option {other}"),
        }
        i += 1;
    }
    // Polkit can only be skipped on a private test bus with a scratch root.
    anyhow::ensure!(!session || !root.is_system(), "--session needs --root (a scratch system tree)");
    // The health check reads the start menu, Secure Boot and Rescue need the ESP: opened only in
    // this service's namespace. Not fatal: everything else works without it.
    if let Err(e) = asimaos_svc::system::open_esp(&root).await {
        eprintln!("asimaos-maintenanced: {e}");
    }
    let workdir = if session { root.path(WORKDIR) } else { PathBuf::from(WORKDIR) };
    std::fs::create_dir_all(&workdir)?;
    let service = Maintenance { root, polkit: !session, workdir, jobs: AtomicU64::new(1) };
    let builder = if session { connection::Builder::session()? } else { connection::Builder::system()? };
    let conn = builder.name(NAME)?.serve_at(PATH, service)?.build().await?;
    // The ESP is mounted only while the service runs: it exits after 5 idle minutes and
    // D-Bus starts it again on the next call.
    let idle = if session { Duration::ZERO } else { Duration::from_secs(300) };
    asimaos_svc::idle::exit_when_idle(&conn, asimaos_svc::idle::after(idle), rescuestick::busy);
    std::future::pending::<()>().await;
    Ok(())
}
