//! Only the official stable release can supply an update. Never run it automatically.
use anyhow::{ensure, Context, Result};
use semver::Version;
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
use std::{
    fs::{self, OpenOptions},
    io::Write,
    os::windows::ffi::OsStrExt,
    path::{Path, PathBuf},
    time::Duration,
};
use windows_sys::Win32::Storage::FileSystem::MoveFileW;
use winreg::{enums::HKEY_CURRENT_USER, RegKey};

pub(crate) const MOD: &str = "1.6.0";
const LAUNCHER: &str = env!("CARGO_PKG_VERSION");
const REPO: &str = "itsdeeezy/GTA4-ProjectIV6";
const MAX_SIZE: u64 = 192 * 1024 * 1024;

struct Asset {
    version: Version,
    url: String,
    name: String,
    sha: Option<String>,
    size: u64,
}

fn stable(s: &str) -> Option<Version> {
    let v = Version::parse(s).ok()?;
    (v.pre.is_empty() && v.build.is_empty()).then_some(v)
}

// Release files are named IV6-Launcher-1.0.exe. Also accept a third number.
fn file_version(s: &str) -> Option<Version> {
    if s.bytes().filter(|b| *b == b'.').count() == 1 {
        return stable(&format!("{s}.0"));
    }
    stable(s)
}

fn asset(tag: &str, entry: &Value) -> Option<Asset> {
    let name = entry["name"].as_str()?;
    let version = file_version(name.strip_prefix("IV6-Launcher-")?.strip_suffix(".exe")?)?;
    let url = format!("https://github.com/{REPO}/releases/download/{tag}/{name}");
    if entry["browser_download_url"].as_str() != Some(url.as_str()) || entry["state"] != "uploaded"
    {
        return None;
    }
    let size = entry["size"].as_u64().unwrap_or_default();
    let sha = entry["digest"]
        .as_str()
        .and_then(|x| x.strip_prefix("sha256:"))
        .filter(|x| x.len() == 64 && x.bytes().all(|b| b.is_ascii_hexdigit()))
        .map(str::to_ascii_lowercase);
    Some(Asset {
        version,
        url,
        name: name.into(),
        sha,
        size,
    })
}

fn inspect(release: &Value) -> Result<(Value, Option<Asset>)> {
    ensure!(
        release["draft"] == false && release["prerelease"] == false,
        "No published stable release."
    );
    let tag = release["tag_name"]
        .as_str()
        .context("Missing release tag.")?;
    let game =
        stable(tag.strip_prefix('v').unwrap_or(tag)).context("Unrecognized stable version.")?;
    let best = release["assets"]
        .as_array()
        .into_iter()
        .flatten()
        .filter_map(|entry| asset(tag, entry))
        .max_by(|a, b| a.version.cmp(&b.version));
    let launcher = best.as_ref().map(|a| a.version.to_string());
    let current = Version::parse(LAUNCHER)?;
    let newer_exe = best.filter(|a| a.version > current);
    let newer = game > Version::parse(MOD)? || newer_exe.is_some();
    let verified = newer_exe.filter(|a| a.sha.is_some() && (1..=MAX_SIZE).contains(&a.size));
    let notes: String = release["body"]
        .as_str()
        .unwrap_or_default()
        .chars()
        .take(8000)
        .collect();
    Ok((
        json!({"tag": tag, "newer": newer, "launcher": launcher, "notes": notes, "downloadable": verified.is_some()}),
        verified,
    ))
}

fn latest() -> Result<(Value, Option<Asset>)> {
    let mut response = ureq::get(format!(
        "https://api.github.com/repos/{REPO}/releases/latest"
    ))
    .header(
        "User-Agent",
        concat!("IV6-Launcher/", env!("CARGO_PKG_VERSION")),
    )
    .header("Accept", "application/vnd.github+json")
    .config()
    .https_only(true)
    .timeout_global(Some(Duration::from_secs(12)))
    .build()
    .call()
    .context("GitHub is unavailable. Try checking for updates later.")?;
    inspect(
        &response
            .body_mut()
            .with_config()
            .limit(1024 * 1024)
            .read_json::<Value>()?,
    )
}

pub fn check() -> Result<Value> {
    Ok(latest()?.0)
}

pub(crate) fn downloads() -> Result<PathBuf> {
    let shell = RegKey::predef(HKEY_CURRENT_USER)
        .open_subkey(r"Software\Microsoft\Windows\CurrentVersion\Explorer\Shell Folders");
    let folder = shell
        .and_then(|k| k.get_value::<String, _>("{374DE290-123F-4565-9164-39C4925E467B}"))
        .ok()
        .map(PathBuf::from)
        .filter(|p| p.is_absolute() && p.is_dir())
        .or_else(|| std::env::var_os("USERPROFILE").map(|p| PathBuf::from(p).join("Downloads")))
        .context("Cannot find your Downloads folder.")?;
    ensure!(
        folder.is_absolute() && folder.is_dir(),
        "Open the GitHub release to choose a download location."
    );
    Ok(folder)
}

fn valid(asset: &Asset, data: &[u8]) -> bool {
    data.len() as u64 == asset.size
        && asset
            .sha
            .as_ref()
            .is_some_and(|sha| sha == &format!("{:x}", Sha256::digest(data)))
}

fn wide(path: &Path) -> Vec<u16> {
    path.as_os_str().encode_wide().chain(Some(0)).collect()
}

pub fn download() -> Result<String> {
    let asset = latest()?
        .1
        .context("No newer launcher with a GitHub checksum is available.")?;
    let dir = downloads()?;
    let path = dir.join(&asset.name);
    ensure!(
        !path.try_exists()?,
        "Already in Downloads. No file was replaced."
    );
    let mut response = ureq::get(&asset.url)
        .header(
            "User-Agent",
            concat!("IV6-Launcher/", env!("CARGO_PKG_VERSION")),
        )
        .config()
        .https_only(true)
        .timeout_global(Some(Duration::from_secs(900)))
        .build()
        .call()
        .context("Couldn't download the launcher from GitHub.")?;
    let data = response
        .body_mut()
        .with_config()
        .limit(asset.size + 1)
        .read_to_vec()?;
    ensure!(
        valid(&asset, &data),
        "Download failed verification. Nothing was saved."
    );
    let temp = dir.join(format!("{}.{}.part", asset.name, std::process::id()));
    let mut out = OpenOptions::new()
        .write(true)
        .create_new(true)
        .open(&temp)?;
    let result = (|| -> Result<()> {
        out.write_all(&data)?;
        out.sync_all()?;
        drop(out);
        // MoveFileW fails if a file appeared at the destination during download.
        if unsafe { MoveFileW(wide(&temp).as_ptr(), wide(&path).as_ptr()) } == 0 {
            return Err(std::io::Error::last_os_error().into());
        }
        Ok(())
    })();
    if result.is_err() {
        let _ = fs::remove_file(temp);
    }
    result?;
    Ok(path.display().to_string())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn release(tag: &str, version: &str) -> Value {
        let name = format!("IV6-Launcher-{version}.exe");
        json!({"tag_name":tag, "draft":false, "prerelease":false, "body":"Test notes", "assets":[{
           "name":name, "state":"uploaded", "size":3,
           "digest":format!("sha256:{:x}",Sha256::digest(b"abc")),
           "browser_download_url":format!("https://github.com/{REPO}/releases/download/{tag}/{name}")
        }]})
    }

    #[test]
    fn stable_only() {
        for key in ["draft", "prerelease"] {
            let mut r = release("v1.6.0", "1.0.0");
            r[key] = true.into();
            assert!(inspect(&r).is_err());
        }
        assert!(inspect(&release("v1.6.0-rc.1", "1.2.0")).is_err());
        assert!(inspect(&release("v1.5.0", "1.9.0-beta"))
            .unwrap()
            .1
            .is_none());
    }

    #[test]
    fn compare_launcher_and_game_separately() {
        let (same, file) = inspect(&release(&format!("v{MOD}"), LAUNCHER)).unwrap();
        assert_eq!(same["newer"], false);
        assert!(file.is_none());
        let (game, file) = inspect(&release("v99.10.0", LAUNCHER)).unwrap();
        assert_eq!(game["newer"], true);
        assert!(file.is_none());
        let (app, file) = inspect(&release(&format!("v{MOD}"), "99.10.0")).unwrap();
        assert!(app["newer"] == true && app["downloadable"] == true);
        let a = file.unwrap();
        assert!(valid(&a, b"abc"));
        assert!(!valid(&a, b"xyz"));
    }

    #[test]
    fn short_file_names() {
        for (name, version) in [("1.0", "1.0.0"), ("1.1", "1.1.0"), ("2.3.4", "2.3.4")] {
            assert_eq!(file_version(name), Version::parse(version).ok());
        }
        for name in ["1", "1.0-beta", "1.0.0.0", "", "1.", "a.b"] {
            assert!(file_version(name).is_none(), "{name}");
        }
        let (info, file) = inspect(&release(&format!("v{MOD}"), "99.1")).unwrap();
        assert_eq!(info["launcher"], "99.1.0");
        assert_eq!(file.unwrap().name, "IV6-Launcher-99.1.exe");
    }

    #[test]
    fn reject_unverified_assets() {
        for (key, value) in [
            ("browser_download_url", json!("https://example.org/app.exe")),
            ("size", json!(MAX_SIZE + 1)),
            ("digest", Value::Null),
            ("state", json!("open")),
        ] {
            let mut r = release("v1.5.0", "99.1.0");
            r["assets"][0][key] = value;
            assert!(inspect(&r).unwrap().1.is_none());
        }
    }
}
