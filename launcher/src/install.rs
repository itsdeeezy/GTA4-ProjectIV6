use crate::{
    game,
    plan::{plan, Flags, Plan},
};
use anyhow::{bail, ensure, Context, Result};
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use std::{
    collections::BTreeMap,
    fs::{self, File, OpenOptions},
    io::{Read, Seek, Write},
    os::windows::fs::{MetadataExt, OpenOptionsExt},
    path::Path,
    time::{SystemTime, UNIX_EPOCH},
};
use zip::ZipArchive;
pub(crate) const STATE: &str = ".iv6-launcher";
pub(crate) type Progress<'a> = dyn Fn(u32, &str) + 'a;
#[derive(Serialize, Deserialize)]
struct Record {
    flags: Flags,
    hashes: Plan,
    // A missing inventory must not be mistaken for a verified clean install.
    #[serde(default)]
    originals: Option<BTreeMap<String, u64>>,
    /// Version of the package. Receipts of 1.5 do not have it.
    #[serde(default)]
    pack: Option<String>,
}
fn stamp() -> u128 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default()
        .as_millis()
}
pub(crate) fn safe(root: &Path, rel: &str) -> Result<()> {
    let mut p = root.to_owned();
    for c in rel.split('/') {
        p.push(c);
        match p.symlink_metadata() {
            Ok(m) => ensure!(
                m.file_attributes() & 0x400 == 0,
                "Linked folder or file at {}. Choose a normal install.",
                p.display()
            ),
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => break,
            Err(e) => return Err(e.into()),
        }
    }
    Ok(())
}
// Dry.h parks these files when winter or holiday adverts are disabled.
// Only consider aliases of files selected by the embedded package plan.
fn winter_alias(dst: &str) -> Option<String> {
    let name = dst.strip_prefix("update/pc/textures/");
    let advert = match name {
        Some("eyeadvert_0.wtd" | "webtvadverts.wtd") => true,
        Some(item) => item
            .strip_prefix("webadverts_")
            .and_then(|v| v.strip_suffix(".wtd"))
            .is_some_and(|n| n.parse::<u8>().is_ok_and(|i| i < 15 && i.to_string() == n)),
        None => false,
    };
    let winter = matches!(
        dst,
        "rtx-remix/mods/0_IV6Winter/mod.usda"
            | "rtx_comp/addon_settings/iv6_winter_trees.conf"
            | "rtx_comp/addon_settings/iv6_winter_lights.toml"
    );
    (advert || winter).then(|| format!("{dst}.off"))
}

fn check_alias(root: &Path, dst: &str) -> Result<()> {
    if let Some(alias) = winter_alias(dst) {
        safe(root, &alias)?;
        ensure!(!root.join(&alias).try_exists()?, "Back up and move the existing {alias} before installing. IV6 needs this name for its winter switch.");
    }
    Ok(())
}

fn retire_alias(root: &Path, dst: &str, expected: &str, stage: &Path) -> Result<bool> {
    let Some(alias) = winter_alias(dst) else {
        return Ok(false);
    };
    safe(root, &alias)?;
    let parked = root.join(alias);
    if parked.try_exists()?
        && parked.is_file()
        && checksum(&mut File::open(&parked)?, &|_, _| {})? == expected
    {
        move_file(&parked, stage)?;
        return Ok(true);
    }
    // Never consume an unknown or edited .off file.
    Ok(false)
}
fn move_file(from: &Path, to: &Path) -> Result<()> {
    ensure!(!to.try_exists()?, "File already exists at {}", to.display());
    fs::create_dir_all(to.parent().unwrap())?;
    fs::rename(from, to)
        .with_context(|| format!("Cannot move {} to {}", from.display(), to.display()))
}
fn checksum(f: &mut File, cb: &Progress) -> Result<String> {
    let mut sha = Sha256::new();
    let len = f.metadata()?.len().max(1);
    let mut b = vec![0; len.clamp(1, 1024 * 1024) as usize];
    let mut count = 0;
    let mut last = 0;
    loop {
        let n = f.read(&mut b)?;
        if n == 0 {
            break;
        }
        sha.update(&b[..n]);
        count += n as u64;
        let pct = (count * 30 / len) as u32;
        if pct > last {
            cb(pct, "Verifying the IV6 archive");
            last = pct
        }
    }
    Ok(format!("{:x}", sha.finalize()))
}
/// How far an installation with this folder name got.
pub(crate) fn stage_of(root: &Path, state: &str) -> &'static str {
    let dir = root.join(state);
    if !root.is_absolute() {
        "empty"
    } else if dir.join("installed").is_file() {
        "installed"
    } else if dir.join("record.json").exists() {
        "interrupted"
    } else if dir.exists() {
        "staging"
    } else {
        "empty"
    }
}
pub fn status(root: &Path) -> &'static str {
    let ours = stage_of(root, STATE);
    if ours != "empty" || !root.is_absolute() {
        ours
    } else if root.join("VIMinimap.asi").is_file()
        || root.join("scripts/VIWinter.net.dll").is_file()
    {
        "external"
    } else {
        "empty"
    }
}
/// Lower-case paths of the files the launcher put into the game.
pub fn owned(root: &Path) -> std::collections::HashSet<String> {
    fs::read(root.join(STATE).join("record.json"))
        .ok()
        .and_then(|b| serde_json::from_slice::<Record>(&b).ok())
        .map(|r| r.hashes.keys().map(|k| k.to_ascii_lowercase()).collect())
        .unwrap_or_default()
}
/// Version of the installed package, for the home page.
pub fn pack(root: &Path) -> Option<String> {
    if status(root) != "installed" {
        return None;
    }
    let bytes = fs::read(root.join(STATE).join("record.json")).ok()?;
    let r = serde_json::from_slice::<Record>(&bytes).ok()?;
    Some(r.pack.unwrap_or_else(|| "1.5.0".into()))
}
pub fn settings(root: &Path) -> Option<Flags> {
    if status(root) != "installed" {
        return None;
    }
    let bytes = fs::read(root.join(STATE).join("record.json")).ok()?;
    serde_json::from_slice::<Record>(&bytes)
        .ok()
        .map(|r| r.flags)
}
pub fn install(root: &Path, archive: &Path, flags: Flags, cb: &Progress) -> Result<()> {
    ensure!(
        game::valid(root),
        "Locate your own GTA IV Complete Edition 1.2.0.59 first."
    );
    game::stopped()?;
    ensure!(
        status(root) == "empty",
        "Restore or remove your existing IV6 installation first."
    );
    if flags.get("renderer").map(String::as_str) == Some("rtx") {
        ensure!(
            [
                "d3d9.dll",
                ".trex/NvRemixBridge.exe",
                "plugins/GTAIV.EFLC.FusionFix.asi"
            ]
            .iter()
            .all(|p| root.join(p).is_file()),
            "RTX Remix is not installed in this game yet."
        );
    } else {
        ensure!(!root.join("d3d9.dll").exists(),"Standard needs a clean graphics setup. Back up and move the existing d3d9.dll first, or choose RTX Remix for gta4-rtx 1.8.0.");
    }
    let mut flags = flags;
    if flags.get("profile").is_some_and(|s| s == "snow") {
        flags = crate::snow::flags(flags.get("renderer").context("Choose graphics first.")?);
        flags.remove("winter");
    } else {
        flags.remove("snow");
    }
    crate::fsr::select(&mut flags);
    let calm = crate::snow::without(&flags)
        && flags.get("renderer").is_some_and(|r| r == "standard");
    deploy(root, archive, flags, cb)?;
    if calm {
        // FusionFix has its own snow around New Year. The file belongs to the player,
        // so a failure here is no reason to undo a finished installation.
        let _ = crate::snow::no_new_year_snow(root);
    }
    Ok(())
}
fn deploy(root: &Path, archive: &Path, flags: Flags, cb: &Progress) -> Result<()> {
    let snow = flags.get("snow").is_some_and(|s| s == "1");
    let dry = crate::snow::without(&flags);
    let files = plan(&flags)?;
    let mut f = OpenOptions::new()
        .read(true)
        .share_mode(1)
        .open(archive)
        .context("Choose the full 1.6 ZIP from GitHub.")?;
    cb(0, "Verifying the IV6 archive");
    ensure!(
        f.metadata()?.len() == crate::package::TOTAL
            && checksum(&mut f, cb)? == crate::package::SHA,
        "This ZIP doesn't match Project IV6 1.6. Download the original full archive from GitHub."
    );
    f.rewind()?;
    let mut z = ZipArchive::new(f)?;
    let mut total = 0;
    for (dst, src) in &files {
        safe(root, dst)?;
        check_alias(root, dst)?;
        let path = root.join(dst);
        ensure!(
            !path.try_exists()? || path.is_file(),
            "A folder is blocking {dst}."
        );
        total += z.by_name(src)?.size();
    }
    ensure!(
        game::free(root) > total + 512 * 1024 * 1024,
        "Free at least {:.1} GB in the game library.",
        total as f64 / 1e9 + 0.54
    );
    let dir = root.join(STATE);
    fs::create_dir(&dir).context(
        "Can't create the backup folder. Check write access or an existing installation.",
    )?;
    let prep = (|| -> Result<Plan> {
        let mut hashes = Plan::new();
        let mut done = 0u64;
        let mut last = 0;
        let mut buf = vec![0u8; 512 * 1024];
        for (dst, src) in &files {
            let path = dir.join("stage").join(dst);
            fs::create_dir_all(path.parent().unwrap())?;
            let mut out = File::create_new(&path)?;
            let mut entry = z.by_name(src)?;
            let mut sha = Sha256::new();
            if (snow || dry) && crate::snow::needs_config(dst) {
                let mut configured = Vec::new();
                entry.read_to_end(&mut configured)?;
                done += configured.len() as u64;
                if snow {
                    configured = crate::snow::configure(dst, &configured)?;
                } else {
                    configured = crate::snow::switch_off(configured)?;
                }
                sha.update(&configured);
                out.write_all(&configured)?;
            } else {
                loop {
                    let n = entry.read(&mut buf)?;
                    if n == 0 {
                        break;
                    }
                    sha.update(&buf[..n]);
                    out.write_all(&buf[..n])?;
                    done += n as u64;
                    let pct = 30 + (done * 65 / total) as u32;
                    if pct != last {
                        cb(pct, "Unpacking your selection");
                        last = pct
                    }
                }
            }
            hashes.insert(dst.clone(), format!("{:x}", sha.finalize()));
        }
        Ok(hashes)
    })();
    let hashes = match prep {
        Ok(hashes) => hashes,
        Err(e) => {
            fs::remove_dir_all(&dir).context("Couldn't clear incomplete staging files.")?;
            return Err(e);
        }
    };
    commit(root, STATE, flags, hashes, cb)?;
    cb(100, "Project IV6 is ready");
    Ok(())
}
/// Puts the unpacked files of `<state>/stage` into the game. Files in the way are kept in
/// `<state>/original`. Anything that goes wrong is undone.
pub(crate) fn commit(
    root: &Path,
    state: &str,
    flags: Flags,
    hashes: Plan,
    cb: &Progress,
) -> Result<()> {
    let dir = root.join(state);
    let mut originals = BTreeMap::new();
    let files: Vec<String> = hashes.keys().cloned().collect();
    let prep = (|| -> Result<()> {
        game::stopped()?;
        // Take inventory immediately before the first move, after all extraction.
        for dst in &files {
            safe(root, dst)?;
            check_alias(root, dst)?;
            let target = root.join(dst);
            if target.try_exists()? {
                let meta = target.metadata()?;
                ensure!(meta.is_file(), "A folder is blocking {dst}.");
                originals.insert(dst.clone(), meta.len());
            }
        }
        let mut record = File::create_new(dir.join("writing.json"))?;
        record.write_all(&serde_json::to_vec(&Record {
            flags,
            hashes,
            originals: Some(originals.clone()),
            pack: Some(crate::updates::MOD.into()),
        })?)?;
        record.sync_all()?;
        drop(record);
        fs::rename(dir.join("writing.json"), dir.join("record.json"))?;
        Ok(())
    })();
    if let Err(e) = prep {
        fs::remove_dir_all(&dir).context("Couldn't clear incomplete staging files.")?;
        return Err(e);
    }
    let result = (|| -> Result<()> {
        cb(96, "Backing up and installing files");
        for dst in &files {
            safe(root, dst)?;
            let target = root.join(dst);
            let expected = originals.get(dst);
            ensure!(
                target.try_exists()? == expected.is_some(),
                "{dst} changed during setup."
            );
            if let Some(size) = expected {
                let meta = target.metadata()?;
                ensure!(
                    meta.is_file() && meta.len() == *size,
                    "{dst} changed during setup."
                );
                move_file(&target, &dir.join("original").join(dst))?
            }
            move_file(&dir.join("stage").join(dst), &target)?;
        }
        File::create_new(dir.join("installed"))?;
        Ok(())
    })();
    if let Err(e) = result {
        undo(root, state, None, cb)
            .with_context(|| format!("Install failed ({e}). Close the game and use Restore."))?;
        bail!("Install rolled back. {e}")
    }
    Ok(())
}
// On a retry, stage + live target means either the install never reached
// this item or a previous recovery already moved the original home.
fn check_original(root: &Path, dir: &Path, dst: &str, size: u64, installed: bool) -> Result<()> {
    let saved = dir.join("original").join(dst);
    let pending = dir.join("stage").join(dst);
    let candidate = if saved.try_exists()? {
        saved
    } else {
        ensure!(!installed && pending.try_exists()? && pending.metadata()?.is_file(),
            "Missing backup for {dst}. Recover the original in {} before restoring.", dir.join("original").display());
        root.join(dst)
    };
    let meta = candidate
        .metadata()
        .with_context(|| format!("Can't locate the original {dst}. Keep your backups."))?;
    ensure!(
        meta.is_file() && meta.len() == size,
        "Incomplete backup for {dst}. Keep your backups and recover the original first."
    );
    Ok(())
}
// Without a record no game file has been moved yet, or all of them are back.
// Only unpacked package files are left. Never delete a folder that holds originals.
fn clear_staging(dir: &Path, cb: &Progress) -> Result<()> {
    fn holds_file(p: &Path) -> Result<bool> {
        if !p.try_exists()? {
            return Ok(false);
        }
        for item in fs::read_dir(p)? {
            let item = item?;
            if !item.file_type()?.is_dir() || holds_file(&item.path())? {
                return Ok(true);
            }
        }
        Ok(false)
    }
    ensure!(dir.is_dir(), "There is no launcher installation to restore.");
    ensure!(
        !dir.join("installed").try_exists()? && !holds_file(&dir.join("original"))?,
        "The backup record is missing. Keep {} and contact support.",
        dir.display()
    );
    cb(50, "Clearing the unfinished setup");
    fs::remove_dir_all(dir).context("Close other launcher windows and try again.")?;
    cb(100, "Unfinished setup cleared. Your game files were not changed.");
    Ok(())
}
pub fn restore(root: &Path, cb: &Progress) -> Result<()> {
    undo(root, STATE, Some(&|flags: &Flags| plan(flags)), cb)?;
    crate::snow::forget_new_year(root);
    Ok(())
}
type Check<'a> = &'a dyn Fn(&Flags) -> Result<Plan>;
/// Takes out what `commit` put in and brings the originals back.
pub(crate) fn undo(root: &Path, state: &str, check: Option<Check>, cb: &Progress) -> Result<()> {
    ensure!(
        root.is_absolute() && root.join("GTAIV.exe").is_file(),
        "Choose your game folder first."
    );
    game::stopped()?;
    safe(root, state)?;
    let dir = root.join(state);
    if !dir.join("record.json").try_exists()? {
        return clear_staging(&dir, cb);
    }
    let r: Record = serde_json::from_slice(&fs::read(dir.join("record.json"))?)?;
    if let Some(plan) = check {
        ensure!(
            plan(&r.flags)?.keys().eq(r.hashes.keys()),
            "Unexpected backup manifest. Keep the backup and contact support."
        );
    }
    let files = &r.hashes;
    let originals = r
        .originals
        .as_ref()
        .context("Missing original file inventory. Keep the backup and contact support.")?;
    ensure!(
        originals.keys().all(|dst| files.contains_key(dst)),
        "Unexpected original file inventory."
    );
    let installed = dir.join("installed");
    let was_installed = installed.try_exists()?;
    let saved = root.join(format!("IV6-preserved-{}", stamp()));
    for dst in files.keys() {
        safe(root, dst)?;
        for sub in ["original", "stage", "retired"] {
            safe(&dir, &format!("{sub}/{dst}"))?
        }
        if let Some(size) = originals.get(dst) {
            check_original(root, &dir, dst, *size, was_installed)?;
        } else {
            ensure!(
                !dir.join("original").join(dst).try_exists()?,
                "Unexpected backup for {dst}. Keep your backups and contact support."
            );
        }
    }
    if was_installed {
        fs::remove_file(installed)?
    }
    for (i, dst) in files.keys().enumerate() {
        if i % 12 == 0 {
            cb((100 * i / files.len()) as u32, "Restoring previous files")
        }
        let target = root.join(dst);
        let orig = dir.join("original").join(dst);
        let stage = dir.join("stage").join(dst);
        // An item still in stage was never installed or has already been restored.
        if let Some(size) = originals.get(dst) {
            check_original(root, &dir, dst, *size, was_installed)?;
        }
        if !stage.try_exists()? {
            if target.try_exists()? {
                let same = checksum(&mut File::open(&target)?, &|_, _| {})? == r.hashes[dst];
                if same {
                    move_file(&target, &stage)?
                } else {
                    move_file(&target, &saved.join(dst))?;
                    fs::create_dir_all(stage.parent().unwrap())?;
                    File::create_new(&stage)?;
                }
            } else if !retire_alias(root, dst, &r.hashes[dst], &stage)? {
                fs::create_dir_all(stage.parent().unwrap())?;
                File::create_new(&stage)?;
            }
        }
        if orig.try_exists()? {
            move_file(&orig, &target)?
        } else if originals.contains_key(dst) {
            ensure!(
                target.try_exists()?,
                "Original {dst} disappeared. Keep your backups."
            );
        }
    }
    // Commit restoration before garbage collection so a crash during cleanup can
    // never cause a second restore to move the player's originals.
    fs::rename(dir.join("record.json"), dir.join("restored.json"))?;
    // Remove only the known staged payload. Preserve unrecognised files.
    for dst in files.keys() {
        let file = dir.join("stage").join(dst);
        if file.try_exists()? {
            fs::remove_file(&file)?
        }
    }
    fs::remove_file(dir.join("restored.json"))?;
    fn prune(p: &Path) -> Result<()> {
        for item in fs::read_dir(p)? {
            let item = item?;
            if item.file_type()?.is_dir() && item.metadata()?.file_attributes() & 0x400 == 0 {
                prune(&item.path())?
            }
        }
        if fs::read_dir(p)?.next().is_none() {
            fs::remove_dir(p)?
        }
        Ok(())
    }
    prune(&dir)?;
    cb(
        100,
        if saved.is_dir() {
            "Restored. Changed files are in IV6-preserved inside your game folder."
        } else {
            "Original files restored."
        },
    );
    Ok(())
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn winter_aliases_require_a_managed_name_and_exact_content() -> Result<()> {
        let dir = tempfile::tempdir()?;
        let root = dir.path();
        let files = plan(&crate::snow::flags("standard"))?;
        assert_eq!(
            files.keys().filter(|k| winter_alias(k).is_some()).count(),
            20
        );
        for name in ["webadverts_15.wtd", "webadverts_00.wtd", "other.wtd"] {
            assert!(winter_alias(&format!("update/pc/textures/{name}")).is_none());
        }
        let dst = "update/pc/textures/webadverts_0.wtd";
        let stage = root.join("stage").join(dst);
        let parked = root.join(winter_alias(dst).unwrap());
        fs::create_dir_all(parked.parent().unwrap())?;
        fs::write(&parked, b"custom")?;
        let hash = format!("{:x}", Sha256::digest(b"original texture"));
        assert!(check_alias(root, dst).is_err());
        assert!(!retire_alias(root, dst, &hash, &stage)?);
        assert_eq!(fs::read(&parked)?, b"custom");
        fs::write(&parked, b"original texture")?;
        assert!(retire_alias(root, dst, &hash, &stage)?);
        check_alias(root, dst)?;
        assert_eq!(fs::read(stage)?, b"original texture");
        Ok(())
    }
    #[test]
    fn unfinished_setup_is_cleared_but_originals_are_kept() -> Result<()> {
        let dir = tempfile::tempdir()?;
        let root = dir.path();
        let state = root.join(STATE);
        fs::write(root.join("GTAIV.exe"), b"fixture")?;
        fs::create_dir_all(state.join("stage/scripts"))?;
        fs::create_dir_all(state.join("original/scripts"))?;
        fs::write(state.join("stage/scripts/a.dll"), b"half")?;
        fs::write(state.join("original/scripts/a.dll"), b"player file")?;
        assert_eq!(status(root), "staging");
        assert!(clear_staging(&state, &|_, _| {}).is_err());
        assert!(state.join("original/scripts/a.dll").is_file());
        fs::remove_file(state.join("original/scripts/a.dll"))?;
        clear_staging(&state, &|_, _| {})?;
        assert_eq!(status(root), "empty");
        assert!(clear_staging(&state, &|_, _| {}).is_err());
        assert!(root.join("GTAIV.exe").is_file());
        Ok(())
    }
    #[test]
    fn missing_or_truncated_backup_blocks_restore_before_any_move() -> Result<()> {
        let dir = tempfile::tempdir()?;
        let root = dir.path();
        let state = root.join(STATE);
        fs::create_dir_all(state.join("original"))?;
        fs::write(root.join("Controls.txt"), b"working IV6")?;
        let original = state.join("original/Controls.txt");
        assert!(check_original(root, &state, "Controls.txt", 8, true).is_err());
        fs::write(&original, b"short")?;
        assert!(check_original(root, &state, "Controls.txt", 8, true).is_err());
        fs::write(&original, b"original")?;
        check_original(root, &state, "Controls.txt", 8, true)?;
        assert_eq!(fs::read(root.join("Controls.txt"))?, b"working IV6");
        Ok(())
    }

    #[test]
    fn retry_accepts_already_restored_or_not_yet_moved_originals() -> Result<()> {
        let dir = tempfile::tempdir()?;
        let root = dir.path();
        let state = root.join(STATE);
        fs::create_dir_all(state.join("stage"))?;
        fs::write(root.join("Controls.txt"), b"original")?;
        assert!(check_original(root, &state, "Controls.txt", 8, false).is_err());
        fs::write(state.join("stage/Controls.txt"), b"")?;
        check_original(root, &state, "Controls.txt", 8, false)?;
        assert!(check_original(root, &state, "Controls.txt", 8, true).is_err());
        fs::remove_file(root.join("Controls.txt"))?;
        assert!(check_original(root, &state, "Controls.txt", 8, false).is_err());
        Ok(())
    }
    #[test]
    fn invalid_zip_is_rejected() {
        let d = tempfile::tempdir().unwrap();
        let p = d.path().join("bad.zip");
        fs::write(&p, b"garbage").unwrap();
        assert!(deploy(d.path(), &p, crate::plan::defaults(), &|_, _| {}).is_err());
        assert!(!d.path().join(STATE).exists());
    }
    // Standard and RTX are separate so they can run side by side.
    #[test]
    #[ignore = "set IV6_ZIP to the 1.6 release archive"]
    fn archive_roundtrip_standard() -> Result<()> {
        archive_roundtrip("standard")
    }
    #[test]
    #[ignore = "set IV6_ZIP to the 1.6 release archive"]
    fn archive_roundtrip_rtx() -> Result<()> {
        archive_roundtrip("rtx")
    }
    fn archive_roundtrip(mode: &str) -> Result<()> {
        let path = std::env::var("IV6_ZIP")?;
        let d = tempfile::tempdir()?;
        let root = d.path();
        let mut f = crate::plan::defaults();
        if mode == "rtx" {
            f.insert("profile".into(), "custom".into());
            f.insert("modern".into(), "0".into());
            f.remove("Gunplay");
            f.remove("Fleet");
        }
        f.insert("renderer".into(), mode.into());
        crate::fsr::select(&mut f);
        fs::write(root.join("GTAIV.exe"), b"test fixture")?;
        fs::write(root.join("Controls.txt"), b"original")?;
        fs::write(root.join("keep.sav"), b"my save")?;
        let files = plan(&f)?;
        deploy(root, Path::new(&path), f, &|pct, t| {
            if pct % 25 == 0 {
                println!("{mode} {pct} {t}")
            }
        })?;
        assert!(files.keys().all(|k| root.join(k).is_file()));
        assert_eq!(root.join("d3d9.dll").exists(), mode == "rtx");
        assert_eq!(
            root.join("scripts/Gunplay.net.dll").exists(),
            mode == "standard"
        );
        fs::write(root.join("Controls.txt"), b"user edit")?;
        // Winter switched off: the game parks its files as .off. Restore must still work.
        let ini = root.join("VIWinter/VIWinter.ini");
        let text = fs::read(&ini)?;
        let at = crate::settings::position(&text, "Winter", "Enabled").context("Enabled")?;
        let mut off = text.clone();
        off[at] = b'0';
        fs::write(&ini, off)?;
        let mut parked = 0;
        for dst in files.keys() {
            if let Some(alias) = winter_alias(dst) {
                fs::rename(root.join(dst), root.join(alias))?;
                parked += 1;
            }
        }
        assert_eq!(parked, 20);
        restore(root, &|_, _| {})?;
        assert_eq!(fs::read(root.join("Controls.txt"))?, b"original");
        assert_eq!(fs::read(root.join("keep.sav"))?, b"my save");
        assert!(!root.join(STATE).exists());
        assert!(!root.join("VIMinimap.asi").exists());
        assert!(!files
            .keys()
            .filter_map(|k| winter_alias(k))
            .any(|k| root.join(k).exists()));
        assert!(fs::read_dir(root)?
            .flatten()
            .any(|e| fs::read(e.path().join("Controls.txt")).ok().as_deref()
                == Some(b"user edit")));
        println!("{mode} {} files verified", files.len());
        Ok(())
    }
}
