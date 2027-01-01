//! Copies of saves, scripts and mod settings in ordinary ZIP files.
//! A restore never deletes anything and first saves the current state.
use crate::{game, install};
use anyhow::{bail, ensure, Context, Result};
use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use std::{
    fs::{self, File},
    io::{self, Read, Write},
    path::{Path, PathBuf},
};
use zip::{write::SimpleFileOptions, ZipArchive, ZipWriter};

const MANIFEST: &str = "iv6-backup.json";
type Progress<'a> = dyn Fn(u32, &str) + 'a;

/// Where GTA IV keeps its saves and its graphics settings for this player.
pub struct Places {
    pub saves: PathBuf,
    pub local: PathBuf,
}
impl Places {
    pub fn find() -> Result<Self> {
        let game = |p: PathBuf| p.join("Rockstar Games/GTA IV");
        Ok(Self {
            saves: game(game::documents().context("Windows has no Documents folder.")?),
            local: game(PathBuf::from(
                std::env::var_os("LOCALAPPDATA").context("Missing LocalAppData")?,
            )),
        })
    }
}
pub fn default_folder() -> PathBuf {
    game::documents()
        .unwrap_or_default()
        .join("Project IV6 Backups")
}

#[derive(Serialize, Deserialize)]
struct Manifest {
    version: u32,
    saves: usize,
    mods: usize,
    installed: bool,
}

// OneDrive marks every file it looks after as a reparse point. Only real links are skipped.
fn walk(dir: &Path, rel: &str, skip: &[&str], out: &mut Vec<(PathBuf, String)>) -> Result<()> {
    let list = match fs::read_dir(dir) {
        Ok(list) => list,
        Err(e) if e.kind() == io::ErrorKind::NotFound => return Ok(()),
        Err(e) => return Err(e).with_context(|| format!("Cannot read {}", dir.display())),
    };
    for item in list {
        let item = item?;
        let name = item
            .file_name()
            .into_string()
            .map_err(|n| anyhow::anyhow!("Unsupported file name {}.", n.to_string_lossy()))?;
        let kind = item.file_type()?;
        if kind.is_symlink() || skip.iter().any(|s| s.eq_ignore_ascii_case(&name)) {
            continue;
        }
        let rel = format!("{rel}/{name}");
        if kind.is_dir() {
            walk(&item.path(), &rel, skip, out)?;
        } else if !name.to_ascii_lowercase().ends_with(".log") {
            out.push((item.path(), rel));
        }
    }
    Ok(())
}

fn is_setting(name: &str) -> bool {
    let name = name.to_ascii_lowercase();
    name.ends_with(".ini") || name.ends_with(".cfg") || name == "commandline.txt"
}

fn collect(root: &Path, places: &Places) -> Result<(Vec<(PathBuf, String)>, usize)> {
    let mut list = Vec::new();
    walk(&places.saves, "saves", &["Videos", "User Music"], &mut list)?;
    walk(&places.local.join("Settings"), "local/Settings", &[], &mut list)?;
    let saves = list.len();
    if root.is_absolute() && root.join("GTAIV.exe").is_file() {
        // Files the launcher installs come back with the launcher. Their settings
        // and everything the player or a script added belong into the backup.
        let ours = install::owned(root);
        let mut mods = Vec::new();
        walk(&root.join("scripts"), "game/scripts", &[], &mut mods)?;
        walk(&root.join("plugins"), "game/plugins", &[], &mut mods)?;
        for dir in ["", "VIWinter", "VIMinimap"] {
            let Ok(items) = fs::read_dir(root.join(dir)) else {
                continue;
            };
            for item in items.flatten() {
                let name = item.file_name().to_string_lossy().into_owned();
                let wanted = is_setting(&name)
                    || (dir.is_empty() && name.to_ascii_lowercase().ends_with(".asi"));
                if wanted && item.file_type()?.is_file() {
                    let rel = if dir.is_empty() {
                        format!("game/{name}")
                    } else {
                        format!("game/{dir}/{name}")
                    };
                    mods.push((item.path(), rel));
                }
            }
        }
        mods.retain(|(_, rel)| {
            is_setting(rel.rsplit('/').next().unwrap())
                || !ours.contains(&rel["game/".len()..].to_ascii_lowercase())
        });
        list.extend(mods);
    }
    Ok((list, saves))
}

/// A new player has nothing to lose yet.
pub fn anything(root: &Path, places: &Places) -> Result<bool> {
    Ok(!collect(root, places)?.0.is_empty())
}

pub fn create(
    root: &Path,
    places: &Places,
    folder: &Path,
    label: &str,
    cb: &Progress,
) -> Result<PathBuf> {
    game::stopped()?;
    cb(0, "Looking for your saves");
    let (list, saves) = collect(root, places)?;
    ensure!(
        !list.is_empty(),
        "There are no saves, scripts or mod settings to back up yet."
    );
    fs::create_dir_all(folder).with_context(|| {
        format!(
            "Cannot create {}. Choose another backup folder.",
            folder.display()
        )
    })?;
    let base = format!("IV6 backup {}{label}", game::local_time());
    let mut target = folder.join(format!("{base}.zip"));
    let mut n = 2;
    while target.try_exists()? {
        target = folder.join(format!("{base} {n}.zip"));
        n += 1;
    }
    let part = target.with_extension("part");
    let result = (|| -> Result<()> {
        let mut zip = ZipWriter::new(File::create(&part).with_context(|| {
            format!(
                "Cannot write to {}. Choose another backup folder.",
                folder.display()
            )
        })?);
        let options = SimpleFileOptions::default();
        let sizes = list
            .iter()
            .map(|(p, _)| p.metadata().map(|m| m.len()))
            .collect::<io::Result<Vec<_>>>()?;
        let total = sizes.iter().sum::<u64>().max(1);
        let mut done = 0;
        for ((path, rel), size) in list.iter().zip(&sizes) {
            zip.start_file(rel.as_str(), options)?;
            let mut file =
                File::open(path).with_context(|| format!("Cannot read {}", path.display()))?;
            let copied = io::copy(&mut file, &mut zip)?;
            ensure!(copied == *size, "{rel} changed during the backup. Try again.");
            done += size;
            cb((done * 90 / total) as u32, "Backing up your files");
        }
        zip.start_file(MANIFEST, options)?;
        zip.write_all(&serde_json::to_vec(&Manifest {
            version: 1,
            saves,
            mods: list.len() - saves,
            installed: install::status(root) == "installed",
        })?)?;
        zip.finish()?.sync_all()?;
        // Read it back. Every entry carries a checksum.
        cb(92, "Checking the backup");
        let mut check = ZipArchive::new(File::open(&part)?)?;
        for i in 0..check.len() {
            io::copy(&mut check.by_index(i)?, &mut io::sink())
                .context("The backup could not be read back. Try another folder.")?;
        }
        Ok(())
    })();
    if let Err(e) = result {
        let _ = fs::remove_file(&part);
        return Err(e);
    }
    fs::rename(&part, &target)?;
    cb(100, "Backup saved");
    Ok(target)
}

fn manifest(zip: &mut ZipArchive<File>) -> Result<Manifest> {
    let mut text = String::new();
    zip.by_name(MANIFEST)
        .context("This ZIP is not a Project IV6 backup.")?
        .take(65536)
        .read_to_string(&mut text)?;
    let info: Manifest = serde_json::from_str(&text)?;
    ensure!(info.version == 1, "This backup needs a newer launcher.");
    Ok(info)
}

pub fn list(folder: &Path) -> Vec<Value> {
    let mut found: Vec<_> = fs::read_dir(folder)
        .into_iter()
        .flatten()
        .flatten()
        .filter(|e| {
            let name = e.file_name().to_string_lossy().into_owned();
            name.starts_with("IV6 backup ") && name.ends_with(".zip")
        })
        .filter_map(|e| Some((e.metadata().ok()?.modified().ok()?, e)))
        .collect();
    found.sort_by_key(|(when, _)| std::cmp::Reverse(*when));
    found
        .into_iter()
        .take(30)
        .filter_map(|(_, e)| {
            let info = manifest(&mut ZipArchive::new(File::open(e.path()).ok()?).ok()?).ok()?;
            Some(json!({
                "name": e.file_name().to_string_lossy(),
                "kb": e.metadata().ok()?.len().div_ceil(1024),
                "saves": info.saves,
                "mods": info.mods,
                "installed": info.installed,
            }))
        })
        .collect()
}

/// `part` is "saves" or "mods". Current files are backed up first and never deleted.
pub fn restore(
    root: &Path,
    places: &Places,
    folder: &Path,
    name: &str,
    part: &str,
    cb: &Progress,
) -> Result<()> {
    game::stopped()?;
    ensure!(
        name.starts_with("IV6 backup ")
            && name.ends_with(".zip")
            && !name.contains(['/', '\\', ':']),
        "Choose a backup from the list."
    );
    let mut zip = ZipArchive::new(File::open(folder.join(name))?)?;
    let info = manifest(&mut zip)?;
    let prefixes: &[(&str, &Path)] = match part {
        "saves" => &[("saves/", &places.saves), ("local/", &places.local)],
        "mods" => {
            ensure!(
                root.is_absolute() && root.join("GTAIV.exe").is_file(),
                "Choose your game folder first."
            );
            ensure!(
                info.installed == (install::status(root) == "installed"),
                "{}",
                if info.installed {
                    "These mod settings were saved with IV6 installed. Install IV6 first, then restore them."
                } else {
                    "These mods were saved before IV6 was installed. Use Restore previous files in Help & repair first."
                }
            );
            &[("game/", root)]
        }
        _ => bail!("Choose what to restore."),
    };
    // Check all names before anything is written.
    let mut work = Vec::new();
    for i in 0..zip.len() {
        let entry = zip.by_index(i)?;
        let path = entry.name().to_owned();
        let Some((prefix, base)) = prefixes.iter().find(|(p, _)| path.starts_with(p)) else {
            continue;
        };
        let rel = &path[prefix.len()..];
        ensure!(
            !rel.is_empty()
                && !rel.contains(['\\', ':'])
                && rel.split('/').all(|s| !matches!(s, "" | "." | "..")),
            "Unsafe file name in this backup."
        );
        work.push((i, base.join(rel)));
    }
    ensure!(!work.is_empty(), "This backup has none of those files.");
    create(root, places, folder, " before restore", &|p, t| {
        cb(p / 2, t)
    })
    .context("Your current files could not be saved first, nothing was changed.")?;
    let count = work.len();
    for (n, (i, target)) in work.into_iter().enumerate() {
        fs::create_dir_all(target.parent().unwrap())?;
        let mut name = target.file_name().unwrap().to_owned();
        name.push(".iv6new");
        let fresh = target.with_file_name(name);
        let copied = (|| -> Result<()> {
            let mut out = File::create(&fresh)?;
            io::copy(&mut zip.by_index(i)?, &mut out)?;
            out.sync_all()?;
            drop(out);
            fs::rename(&fresh, &target)?;
            Ok(())
        })();
        if let Err(e) = copied {
            let _ = fs::remove_file(&fresh);
            return Err(e).with_context(|| {
                format!(
                    "Cannot restore {}. Your files from before are in the newest backup.",
                    target.display()
                )
            });
        }
        cb((50 + (n + 1) * 50 / count) as u32, "Restoring your files");
    }
    cb(
        100,
        if part == "saves" {
            "Saves restored"
        } else {
            "Mods and settings restored"
        },
    );
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn write(p: PathBuf, text: &str) {
        fs::create_dir_all(p.parent().unwrap()).unwrap();
        fs::write(p, text).unwrap();
    }

    #[test]
    fn saves_and_mods_come_back() -> Result<()> {
        let d = tempfile::tempdir()?;
        let root = d.path().join("game");
        let places = Places {
            saves: d.path().join("docs"),
            local: d.path().join("local"),
        };
        let folder = d.path().join("backups");
        let quiet = |_: u32, _: &str| {};
        assert!(create(&root, &places, &folder, "", &quiet).is_err());
        write(root.join("GTAIV.exe"), "game");
        write(root.join("big.img"), "not ours to copy");
        write(root.join("scripts/Mine.cs"), "script");
        write(root.join("scripts/Mine.log"), "noise");
        write(root.join("commandline.txt"), "-norestrictions");
        write(places.saves.join("Profiles/AB/SGTA400"), "old save");
        write(places.saves.join("Videos/clip.bin"), "big");
        write(places.local.join("Settings/SETTINGS.CFG"), "gfx");
        let zip = create(&root, &places, &folder, "", &quiet)?;
        let mut names: Vec<_> = ZipArchive::new(File::open(&zip)?)?
            .file_names()
            .map(String::from)
            .collect();
        names.sort();
        assert_eq!(
            names,
            [
                "game/commandline.txt",
                "game/scripts/Mine.cs",
                "iv6-backup.json",
                "local/Settings/SETTINGS.CFG",
                "saves/Profiles/AB/SGTA400"
            ]
        );
        let name = zip.file_name().unwrap().to_str().unwrap();
        write(places.saves.join("Profiles/AB/SGTA400"), "new save");
        write(places.saves.join("Profiles/AB/SGTA401"), "keep me");
        write(root.join("scripts/Mine.cs"), "changed");
        restore(&root, &places, &folder, name, "saves", &quiet)?;
        let save = |n: &str| fs::read_to_string(places.saves.join("Profiles/AB").join(n)).unwrap();
        assert_eq!(save("SGTA400"), "old save");
        assert_eq!(save("SGTA401"), "keep me");
        assert_eq!(fs::read_to_string(root.join("scripts/Mine.cs"))?, "changed");
        // The state from before the restore is a backup of its own.
        let all = list(&folder);
        assert_eq!(all.len(), 2);
        let before = all
            .iter()
            .filter_map(|b| b["name"].as_str())
            .find(|n| n.contains("before restore"))
            .unwrap();
        let mut old = String::new();
        ZipArchive::new(File::open(folder.join(before))?)?
            .by_name("saves/Profiles/AB/SGTA400")?
            .read_to_string(&mut old)?;
        assert_eq!(old, "new save");
        restore(&root, &places, &folder, name, "mods", &quiet)?;
        assert_eq!(fs::read_to_string(root.join("scripts/Mine.cs"))?, "script");
        for bad in ["../x.zip", "IV6 backup ../../x.zip", "other.zip"] {
            assert!(restore(&root, &places, &folder, bad, "saves", &quiet).is_err());
        }
        assert!(restore(&root, &places, &folder, name, "all", &quiet).is_err());
        Ok(())
    }

    #[test]
    fn a_foreign_path_stops_before_writing() -> Result<()> {
        let d = tempfile::tempdir()?;
        let places = Places {
            saves: d.path().join("docs"),
            local: d.path().join("local"),
        };
        let name = "IV6 backup evil.zip";
        let mut zip = ZipWriter::new(File::create(d.path().join(name))?);
        for (path, text) in [
            (MANIFEST, r#"{"version":1,"saves":2,"mods":0,"installed":false}"#),
            ("saves/good", "x"),
            ("saves/../../out", "x"),
        ] {
            zip.start_file(path, SimpleFileOptions::default())?;
            zip.write_all(text.as_bytes())?;
        }
        zip.finish()?;
        let r = restore(d.path(), &places, d.path(), name, "saves", &|_, _| {});
        assert!(r.is_err() && !places.saves.exists());
        Ok(())
    }
}
