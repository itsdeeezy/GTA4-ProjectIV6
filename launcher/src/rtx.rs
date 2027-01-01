//! One-click setup of gta4-rtx 1.8.0 by xoxor4d, the RTX Remix mod IV6 can run on.
//! Its license does not let others pass the files on, so this launcher carries none of them:
//! they come from the official GitHub repositories straight to the player's PC.
use crate::{
    game,
    install::{self, Progress},
    package::{active, fetch, open, open_partial, patient, verify},
    plan::{Flags, Plan},
};
use anyhow::{ensure, Context, Result};
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
use std::{
    collections::BTreeMap,
    fs::{self, File},
    io::{Read, Seek, Write},
    path::{Path, PathBuf},
    sync::atomic::AtomicBool,
};
use winreg::{enums::HKEY_LOCAL_MACHINE, RegKey};
use zip::ZipArchive;

const STATE: &str = ".iv6-rtx";
const DOWNLOADS: &str = ".iv6-rtx-download";
const RELEASE: &str = "https://github.com/xoxor4d/gta4-rtx/releases/download/v1.8.0";
struct Asset {
    name: &'static str,
    size: u64,
    sha: &'static str,
}
const ASSETS: [Asset; 2] = [
    Asset {
        name: "GTAIV-Remix-CompatibilityMod-1.8.0.zip",
        size: 210_831_671,
        sha: "871d483b342fc6b35283160209331fc0304a32826aebd81862a135348feb4a99",
    },
    Asset {
        name: "GTAIV-Remix-RemixRuntime-1.8.0.zip",
        size: 532_340_206,
        sha: "7db46c7fc20dfe7121c7658866eaaa4962f02ab1b37d729c63547e13f78402eb",
    },
];
/// The Remix materials gta4-rtx needs. GitHub packs this exact version on request and
/// does not say how large the ZIP gets, so the size only feeds the progress bar.
const BASE: &str = "https://github.com/xoxor4d/gta4-rtx-base-mod/archive";
const BASE_COMMIT: &str = "c8bad49d384a4f38d48276685cf7f02d2cf34bb4";
const BASE_SIZE: u64 = 2_801_427_477;
const DOWNLOAD: u64 = ASSETS[0].size + ASSETS[1].size + BASE_SIZE;
const UNPACKED: u64 = 6_000_000_000;
/// Driver 616.92, the oldest one the runtime supports.
const DRIVER: u32 = 61692;
const CONFIG: &str = "plugins/GTAIV.EFLC.FusionFix.cfg";

/// "32.0.16.2101" is NVIDIA driver 621.01.
fn driver(version: &str) -> Option<u32> {
    let digits: String = version.chars().filter(char::is_ascii_digit).collect();
    digits.get(digits.len().checked_sub(5)?..)?.parse().ok()
}

fn card() -> Option<(String, u32)> {
    let class = RegKey::predef(HKEY_LOCAL_MACHINE)
        .open_subkey(
            r"SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}",
        )
        .ok()?;
    class
        .enum_keys()
        .flatten()
        .filter_map(|k| {
            let key = class.open_subkey(k).ok()?;
            let name: String = key.get_value("DriverDesc").ok()?;
            let version: String = key.get_value("DriverVersion").ok()?;
            name.contains("NVIDIA")
                .then(|| Some((name.replace("NVIDIA ", ""), driver(&version)?)))?
        })
        .max_by_key(|(name, _)| name.contains("RTX"))
}

pub fn present(root: &Path) -> bool {
    [
        "d3d9.dll",
        ".trex/NvRemixBridge.exe",
        "a_gta4-rtx.asi",
        "plugins/GTAIV.EFLC.FusionFix.asi",
        "rtx-remix/mods/gta4rtx/gta4rtx.usda",
    ]
    .iter()
    .all(|p| root.join(p).is_file())
}

/// True when this launcher installed the RTX files and can take them out again.
pub fn ours(root: &Path) -> bool {
    install::stage_of(root, STATE) != "empty"
}

pub fn info(root: &Path) -> Value {
    let card = card();
    json!({
        "ready": root.is_absolute() && present(root) && matches!(install::stage_of(root, STATE), "empty" | "installed"),
        "ours": ours(root),
        "unfinished": matches!(install::stage_of(root, STATE), "interrupted" | "staging"),
        "card": card.as_ref().map(|c| &c.0),
        "rtx": card.as_ref().is_some_and(|c| c.0.contains("RTX")),
        "driver": card.as_ref().map(|c| format!("{}.{:02}", c.1 / 100, c.1 % 100)),
        "driverOk": card.as_ref().is_some_and(|c| c.1 >= DRIVER),
    })
}

fn checked(root: &Path, cb: &Progress, cancel: &AtomicBool) -> Result<[PathBuf; 3]> {
    let dir = root.join(DOWNLOADS);
    install::safe(root, DOWNLOADS)?;
    fs::create_dir_all(&dir).context("Can't write to your game folder.")?;
    let base = dir.join(format!("base-{BASE_COMMIT}.zip"));
    let files = [dir.join(ASSETS[0].name), dir.join(ASSETS[1].name), base];
    let saved: u64 = files
        .iter()
        .flat_map(|f| [f.clone(), f.with_extension("part")])
        .filter_map(|f| f.metadata().ok())
        .map(|m| m.len())
        .sum();
    let need = (DOWNLOAD + UNPACKED).saturating_sub(saved) + 512 * 1024 * 1024;
    ensure!(
        game::free(root) > need,
        "RTX Remix needs {:.0} GB free on the drive with GTA IV while it is set up.",
        need as f64 / 1e9
    );
    let mut buf = vec![0u8; 1024 * 1024];
    let mut before = 0;
    let show = |n: u64, what: &str| {
        cb(
            (n * 70 / DOWNLOAD).min(70) as u32,
            &format!("RTX Remix  ·  {what}  ·  {:.2} GB", n as f64 / 1e9),
        )
    };
    for (asset, path) in ASSETS.iter().zip(&files) {
        if !path.try_exists()? {
            let part = path.with_extension("part");
            let mut file = open_partial(&part, asset.size)?;
            let url = format!("{RELEASE}/{}", asset.name);
            patient(cancel, &|| show(before, "reconnecting"), &mut || {
                fetch(
                    &url,
                    0,
                    asset.size,
                    &mut file,
                    &mut buf,
                    &|n| show(before + n, "official GitHub release"),
                    cancel,
                )
            })?;
            file.sync_all()?;
            file.rewind()?;
            let good = verify(&mut file, asset.size, asset.sha, &mut buf, &|_| {}, cancel)?;
            drop(file);
            if !good {
                fs::remove_file(&part)?;
                anyhow::bail!("{} did not match the official release. Try again.", asset.name);
            }
            fs::rename(part, path)?;
        }
        before += asset.size;
        show(before, "official GitHub release");
    }
    if !files[2].try_exists()? {
        // GitHub builds this ZIP while sending it, so a broken transfer starts over.
        let part = files[2].with_extension("part");
        let url = format!("{BASE}/{BASE_COMMIT}.zip");
        patient(cancel, &|| show(before, "reconnecting"), &mut || {
            let mut response = open(&url, 0)?;
            let mut input = response.body_mut().with_config().limit(UNPACKED).reader();
            let mut file = File::create(&part)?;
            let (mut done, mut next) = (0u64, 0u64);
            loop {
                active(cancel)?;
                let n = input.read(&mut buf)?;
                if n == 0 {
                    break;
                }
                file.write_all(&buf[..n])?;
                done += n as u64;
                if done >= next {
                    show(before + done, "materials");
                    next = done + 8 * 1024 * 1024;
                }
            }
            file.sync_all()?;
            // The ZIP carries its commit, and a cut off one has no directory.
            let zip = ZipArchive::new(File::open(&part)?)
                .context("The connection closed before the download finished.")?;
            ensure!(
                zip.comment() == BASE_COMMIT.as_bytes(),
                "GitHub sent an unexpected version of the RTX materials."
            );
            Ok(())
        })?;
        fs::rename(part, &files[2])?;
    }
    Ok(files)
}

/// Where a file of pack 0, 1 or 2 belongs in the game, None for what players do not need.
fn target(pack: usize, name: &str, old_windows: bool) -> Option<String> {
    if name.ends_with('/') || name.ends_with(".pdb") || name.ends_with(".gitkeep") {
        return None;
    }
    let out = match pack {
        0 => {
            if let Some(rest) = name.strip_prefix("GTAIV-Remix-CompatibilityMod/") {
                // Tools of its author, and a switch that would hide files from Restore.
                if matches!(rest, "_LaunchTracySampling.bat" | "_toggle-gta4-rtx.bat") {
                    return None;
                }
                rest
            } else if let Some(rest) =
                name.strip_prefix("_installer_options/FusionFix_RTXRemixFork/")
            {
                rest
            } else {
                name.strip_prefix("_installer_options/mode_fullscreen/")?
            }
        }
        // Windows 10 needs its own copy of this library under the usual name.
        1 => match name {
            ".trex/rtxio.dll" if old_windows => return None,
            ".trex/rtxio_win10.dll" if old_windows => ".trex/rtxio.dll",
            _ => name,
        },
        _ => {
            return name
                .split_once('/')?
                .1
                .strip_prefix("mods/")
                .map(|rest| format!("rtx-remix/mods/{rest}"))
        }
    };
    Some(out.to_owned())
}

fn unpack(root: &Path, packs: &[PathBuf], cb: &Progress, cancel: &AtomicBool) -> Result<Plan> {
    let old_windows = RegKey::predef(HKEY_LOCAL_MACHINE)
        .open_subkey(r"SOFTWARE\Microsoft\Windows NT\CurrentVersion")
        .and_then(|k| k.get_value::<String, _>("CurrentBuildNumber"))
        .is_ok_and(|b| b.parse::<u32>().is_ok_and(|b| b < 22000));
    let stage = root.join(STATE).join("stage");
    // Later packs win, and Windows ignores the case of a name.
    let mut wanted: BTreeMap<String, (String, usize, usize)> = BTreeMap::new();
    let mut zips = Vec::new();
    let mut total = 1;
    for (pack, path) in packs.iter().enumerate() {
        let mut zip = ZipArchive::new(File::open(path)?)?;
        for i in 0..zip.len() {
            let entry = zip.by_index_raw(i)?;
            let Some(dst) = target(pack, entry.name(), old_windows) else {
                continue;
            };
            ensure!(
                dst.split('/').all(|p| !p.is_empty() && p != "." && p != "..")
                    && !dst.contains(['\\', ':']),
                "Unexpected file name in the RTX download."
            );
            if dst == CONFIG && root.join(CONFIG).exists() {
                continue; // the player's own graphics settings
            }
            total += entry.size();
            wanted.insert(dst.to_ascii_lowercase(), (dst, pack, i));
        }
        zips.push(zip);
    }
    ensure!(total < UNPACKED, "The RTX download is larger than expected.");
    let mut hashes = Plan::new();
    let mut buf = vec![0u8; 1024 * 1024];
    let (mut done, mut last) = (0, 0);
    for (dst, pack, i) in wanted.into_values() {
        active(cancel)?;
        install::safe(root, &dst)?;
        let out = stage.join(&dst);
        fs::create_dir_all(out.parent().context("path")?)?;
        let mut file = File::create_new(out)?;
        let mut entry = zips[pack].by_index(i)?;
        let mut sha = Sha256::new();
        loop {
            let n = entry.read(&mut buf)?;
            if n == 0 {
                break;
            }
            sha.update(&buf[..n]);
            file.write_all(&buf[..n])?;
            done += n as u64;
            let pct = 71 + (done * 24 / total) as u32;
            if pct != last {
                cb(pct, "RTX Remix  ·  Unpacking");
                last = pct;
            }
        }
        hashes.insert(dst, format!("{:x}", sha.finalize()));
    }
    Ok(hashes)
}

/// The downloads alone. Nothing in the game changes, so this can run first and be paused.
pub fn download(root: &Path, cb: &Progress, cancel: &AtomicBool) -> Result<()> {
    if !present(root) {
        cb(0, "RTX Remix  ·  Connecting to GitHub");
        checked(root, cb, cancel)?;
    }
    Ok(())
}

/// Downloads, checks and installs everything. Files it replaces are kept for `remove`.
pub fn install(root: &Path, cb: &Progress, cancel: &AtomicBool) -> Result<()> {
    ensure!(
        game::valid(root),
        "Locate your own GTA IV Complete Edition 1.2.0.59 first."
    );
    game::stopped()?;
    ensure!(
        install::status(root) == "empty",
        "Restore your IV6 installation before you add RTX Remix."
    );
    if matches!(
        install::stage_of(root, STATE),
        "interrupted" | "staging"
    ) {
        cb(0, "RTX Remix  ·  Clearing an unfinished setup");
        install::undo(root, STATE, None, &|_, _| {})?;
    }
    if present(root) {
        return Ok(());
    }
    ensure!(
        !ours(root),
        "Some RTX files are missing. Remove RTX Remix in Help & repair, then install it again."
    );
    cb(0, "RTX Remix  ·  Connecting to GitHub");
    let packs = checked(root, cb, cancel)?;
    let dir = root.join(STATE);
    fs::create_dir(&dir)?;
    let hashes = match unpack(root, &packs, cb, cancel) {
        Ok(hashes) => hashes,
        Err(e) => {
            fs::remove_dir_all(&dir).context("Couldn't clear incomplete staging files.")?;
            return Err(e);
        }
    };
    install::commit(root, STATE, Flags::new(), hashes, cb)?;
    let _ = fs::remove_dir_all(root.join(DOWNLOADS));
    cb(100, "RTX Remix is ready");
    Ok(())
}

pub fn remove(root: &Path, cb: &Progress) -> Result<()> {
    ensure!(
        install::status(root) == "empty",
        "Restore your IV6 installation first. It is built on top of RTX Remix."
    );
    install::undo(root, STATE, None, cb)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_nvidia_driver_numbers() {
        assert_eq!(driver("32.0.16.2101"), Some(62101));
        assert_eq!(driver("32.0.15.9979"), Some(59979));
        assert_eq!(driver("1.2"), None);
    }

    #[test]
    fn every_file_goes_to_its_place() {
        let t = |p, n| target(p, n, false);
        assert_eq!(
            t(0, "GTAIV-Remix-CompatibilityMod/a_gta4-rtx.asi").unwrap(),
            "a_gta4-rtx.asi"
        );
        assert_eq!(
            t(0, "_installer_options/FusionFix_RTXRemixFork/plugins/GTAIV.EFLC.FusionFix.asi")
                .unwrap(),
            "plugins/GTAIV.EFLC.FusionFix.asi"
        );
        assert_eq!(
            t(2, "gta4-rtx-base-mod-abc/mods/gta4rtx/gta4rtx.usda").unwrap(),
            "rtx-remix/mods/gta4rtx/gta4rtx.usda"
        );
        for (pack, name) in [
            (0, "GTAIV-Remix-CompatibilityMod/gta4-rtx.pdb"),
            (0, "GTAIV-Remix-CompatibilityMod/_toggle-gta4-rtx.bat"),
            (0, "_installer_options/mode_windowed/commandline.txt"),
            (1, ".trex/"),
            (2, "gta4-rtx-base-mod-abc/README.md"),
        ] {
            assert!(t(pack, name).is_none(), "{name}");
        }
        assert!(target(1, ".trex/rtxio.dll", true).is_none());
        assert_eq!(
            target(1, ".trex/rtxio_win10.dll", true).unwrap(),
            ".trex/rtxio.dll"
        );
    }

    /// Needs IV6_RTX, a folder with the three downloads under their final names.
    #[test]
    #[ignore]
    fn rtx_roundtrip() -> Result<()> {
        let from = PathBuf::from(std::env::var("IV6_RTX")?);
        let dir = tempfile::tempdir()?;
        let root = dir.path();
        fs::write(root.join("GTAIV.exe"), b"game")?;
        fs::write(root.join("dinput8.dll"), b"the player's own")?;
        fs::create_dir(root.join(STATE))?;
        let packs = [
            from.join(ASSETS[0].name),
            from.join(ASSETS[1].name),
            from.join(format!("base-{BASE_COMMIT}.zip")),
        ];
        let hashes = unpack(root, &packs, &|_, _| {}, &AtomicBool::new(false))?;
        let count = hashes.len();
        install::commit(root, STATE, Flags::new(), hashes, &|_, _| {})?;
        assert!(present(root) && ours(root) && count > 1500, "{count}");
        assert_ne!(fs::read(root.join("dinput8.dll"))?, b"the player's own");
        fs::write(root.join("rtx.conf"), b"edited")?;
        remove(root, &|_, _| {})?;
        assert!(!present(root) && !ours(root));
        assert_eq!(fs::read(root.join("dinput8.dll"))?, b"the player's own");
        let kept: Vec<_> = fs::read_dir(root)?
            .flatten()
            .filter(|e| e.file_name().to_string_lossy().starts_with("IV6-preserved"))
            .collect();
        assert_eq!(fs::read(kept[0].path().join("rtx.conf"))?, b"edited");
        Ok(())
    }
}
