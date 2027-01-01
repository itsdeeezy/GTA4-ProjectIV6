//! Project IV6 1.6 user-facing binary switches from VIOptions, SWITCHES and the release INIs.
//! settings.json columns: file, section, key, group, label, graphics profile.
//! Do not expose settings for developer tools, save sharing, memory budgets or numeric tuning.
use crate::{game, install, plan};
use anyhow::{ensure, Context, Result};
use serde_json::{json, Value};
use std::{
    collections::HashMap,
    fs::{self, File},
    io::Write,
    path::Path,
    sync::Mutex,
    time::{SystemTime, UNIX_EPOCH},
};

type Row = [&'static str; 6];
const BACKUPS: &str = "IV6-settings-backups";
static EDIT: Mutex<()> = Mutex::new(());

fn rows() -> Result<Vec<Row>> {
    Ok(serde_json::from_str(include_str!("settings.json"))?)
}

fn allowed(root: &Path) -> Result<Vec<Row>> {
    ensure!(
        install::status(root) == "installed",
        "Install Project IV6 first."
    );
    install::safe(root, ".iv6-launcher/record.json")?;
    let flags = install::settings(root).context("Could not load your installation settings.")?;
    let files = plan::plan(&flags)?;
    let renderer = flags.get("renderer").context("Missing graphics profile.")?;
    let mut permitted = Vec::new();
    for row in rows()? {
        let [file, _, _, _, _, profile] = row;
        if file == "scripts/VIMinimap.ini" && !files.contains_key("scripts/VIMinimap.net.dll") {
            continue;
        }
        if files.contains_key(file) && (profile == "both" || profile == renderer.as_str()) {
            permitted.push(row);
        }
    }
    Ok(permitted)
}

// IDs are opaque to the webview. Paths and keys only come from the embedded table.
fn key_id(row: &Row) -> String {
    format!("{}:{}:{}", row[0].replace('/', "."), row[1], row[2])
}

// Settings with more than off and on: the names of 0, 1, 2 ...
fn choices(key: &str) -> Option<&'static [&'static str]> {
    match key {
        "FSRMode" => Some(&["Off", "Native AA", "Quality", "Balanced", "Performance"]),
        "Upscaler" => Some(&["AMD FSR", "NVIDIA DLSS"]),
        "RayTracing" => Some(&["Off", "Lamp shadows", "Full", "Path tracing"]),
        "FSRFrameGeneration" => Some(&["Off", "2x", "3x", "4x"]),
        "Season" => Some(&["Winter all year", "Living year", "Spring", "Summer", "Autumn"]),
        _ => None,
    }
}

// Return the one editable byte. Reject duplicate keys, custom numbers and UTF-16.
// The rest of the file, including comments in legacy code pages, is never decoded.
pub(crate) fn position(data: &[u8], section: &str, key: &str) -> Option<usize> {
    if data.contains(&0) {
        return None;
    }
    let mut inside = section.is_empty();
    let mut found = None;
    for raw in data
        .strip_prefix(b"\xef\xbb\xbf")
        .unwrap_or(data)
        .split(|b| *b == b'\n')
    {
        let text = raw.split(|b| *b == b';' || *b == b'#').next()?.trim_ascii();
        if text.starts_with(b"[") {
            inside = text
                .strip_prefix(b"[")?
                .strip_suffix(b"]")?
                .trim_ascii()
                .eq_ignore_ascii_case(section.as_bytes());
        } else if inside {
            let Some(n) = text.iter().position(|c| *c == b'=') else {
                continue;
            };
            if !text[..n].trim_ascii().eq_ignore_ascii_case(key.as_bytes()) {
                continue;
            }
            let value = text[n + 1..].trim_ascii();
            if found.is_some() || !(value.len() == 1
                && (b'0'..=choices(key).map_or(b'1', |c| b'/' + c.len() as u8)).contains(&value[0])) {
                return None;
            }
            found = Some(value.as_ptr() as usize - data.as_ptr() as usize);
        }
    }
    found
}

fn read(root: &Path, file: &str) -> Result<Vec<u8>> {
    install::safe(root, file)?;
    let path = root.join(file);
    if !path.try_exists()? {
        return Ok(Vec::new());
    }
    let meta = path.metadata()?;
    ensure!(
        meta.is_file() && meta.len() <= 2_097_152,
        "Unexpected settings file at {file}."
    );
    Ok(fs::read(path)?)
}

pub fn list(root: &Path) -> Result<Value> {
    if install::status(root) != "installed" {
        return Ok(json!([]));
    }
    let mut files = HashMap::new();
    let mut result = vec![];
    for row in allowed(root)? {
        let [file, section, key, group, label, _] = row;
        let data = match files.entry(file) {
            std::collections::hash_map::Entry::Vacant(entry) => entry.insert(read(root, file)?),
            std::collections::hash_map::Entry::Occupied(entry) => entry.into_mut(),
        };
        if let Some(at) = position(data, section, key) {
            result.push(
                json!({"id": key_id(&row), "group":group, "label":label, "on":data[at]!=b'0', "value":data[at]-b'0', "choices":choices(key)}),
            );
        }
    }
    Ok(Value::Array(result))
}

fn edit(root: &Path, row: Row, value: u8) -> Result<()> {
    let [file, section, key, _, _, _] = row;
    let mut bytes = read(root, file)?;
    let at = position(&bytes, section, key)
        .context("This switch has changed. Refresh your settings.")?;
    ensure!(
        usize::from(value) < choices(key).map_or(2, |c| c.len()),
        "Invalid value"
    );
    let new_value = b'0' + value;
    if bytes[at] == new_value {
        return Ok(());
    }

    install::safe(root, BACKUPS)?;
    let dir = root.join(BACKUPS);
    fs::create_dir_all(&dir)?;
    let now = SystemTime::now().duration_since(UNIX_EPOCH)?.as_nanos();
    let path = root.join(file);
    let backup = dir.join(format!("{now}-{}.bak", file.replace('/', "-")));
    let mut saved = File::create_new(backup)?;
    saved.write_all(&bytes)?;
    saved.sync_all()?;

    let tmp = path.with_extension(format!("iv6-{now}.tmp"));
    let mut writer = File::create_new(&tmp)?;
    let result = (|| -> Result<()> {
        let previous = bytes[at];
        bytes[at] = new_value;
        writer.write_all(&bytes)?;
        writer.sync_all()?;
        drop(writer);
        bytes[at] = previous;
        ensure!(
            read(root, file)? == bytes,
            "Another program changed {file}. Refresh and try again."
        );
        fs::rename(&tmp, &path)
            .with_context(|| format!("Cannot replace {file}. Close other editors."))?;
        Ok(())
    })();
    if result.is_err() {
        let _ = fs::remove_file(tmp);
    }
    result
}

pub fn set(root: &Path, id: &str, value: u8) -> Result<()> {
    let _guard = EDIT
        .lock()
        .map_err(|_| anyhow::anyhow!("Restart the launcher to edit settings."))?;
    ensure!(
        game::valid(root),
        "Select GTA IV Complete Edition 1.2.0.59."
    );
    game::stopped()?;
    let row = allowed(root)?
        .into_iter()
        .find(|r| key_id(r) == id)
        .context("This setting is not available for your installation.")?;
    edit(root, row, value)
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn allowlist_matches_installer() -> Result<()> {
        let files = plan::plan(&plan::defaults())?;
        let mut ids = std::collections::HashSet::new();
        for row in rows()? {
            assert!(ids.insert(key_id(&row)));
            assert!(files.contains_key(row[0]), "{}", row[0]);
            assert!(row[0].ends_with(".ini"));
        }
        assert!(ids.len() > 180);
        Ok(())
    }

    #[test]
    fn edit_one_byte_and_preserve_backup() -> Result<()> {
        let dir = tempfile::tempdir()?;
        let root = dir.path();
        fs::create_dir(root.join("VIWinter"))?;
        let path = root.join("VIWinter/VIWinter.ini");
        let original = b"\xef\xbb\xbf[Winter]\r\n EnABled = 1 ; \xfc\r\n[Other]\nEnabled=1";
        fs::write(&path, original)?;
        let first = rows()?[0];
        edit(root, first, 0)?;
        assert_eq!(
            fs::read(&path)?,
            b"\xef\xbb\xbf[Winter]\r\n EnABled = 0 ; \xfc\r\n[Other]\nEnabled=1"
        );
        let saved = fs::read_dir(root.join(BACKUPS))?.next().unwrap()?.path();
        assert_eq!(fs::read(saved)?, original);
        edit(root, first, 1)?;
        assert_eq!(fs::read(path)?, original);
        Ok(())
    }

    #[test]
    fn presets_take_their_own_range() -> Result<()> {
        let dir = tempfile::tempdir()?;
        let root = dir.path();
        fs::create_dir(root.join("VIWinter"))?;
        let path = root.join("VIWinter/VIWinter.ini");
        fs::write(&path, b"[Winter]\r\nFSRMode=0\r\nFSRFrameGeneration=0\r\n")?;
        let all = rows()?;
        let row = |k| *all.iter().find(|r| r[2] == k).unwrap();
        for v in 0..5 {
            edit(root, row("FSRMode"), v)?;
        }
        assert!(edit(root, row("FSRMode"), 5).is_err());
        assert!(edit(root, row("FSRFrameGeneration"), 4).is_err());
        assert_eq!(fs::read(path)?, b"[Winter]\r\nFSRMode=4\r\nFSRFrameGeneration=0\r\n");
        assert_eq!(position(b"FSRMode=5", "", "FSRMode"), None);
        assert_eq!(position(b"Enabled=2", "", "Enabled"), None);
        Ok(())
    }

    #[test]
    fn skip_ambiguous_values() {
        assert_eq!(position(b"x=1\nX=0", "", "x"), None);
        assert_eq!(position(b"x=11", "", "x"), None);
        assert_eq!(position(b"[B]\nx=1", "A", "x"), None);
        assert_eq!(position(b"x=0 #hi", "", "x"), Some(2));
    }

    #[test]
    fn managed_list_filters_renderer_and_missing_modules() -> Result<()> {
        let dir = tempfile::tempdir()?;
        let root = dir.path();
        let state = root.join(".iv6-launcher");
        fs::create_dir(&state)?;
        fs::create_dir(root.join("VIWinter"))?;
        fs::write(
            root.join("VIWinter/VIWinter.ini"),
            b"[Winter]\r\nEnabled = 1 ; main\r\nCarSnow=0\r\nSmoothTrees=1\r\nRtxFog=0\r\nDebug=1\r\n",
        )?;
        let mut flags = plan::defaults();
        flags.insert("profile".into(), "custom".into());
        flags.remove("Gunplay");
        fs::create_dir(root.join("scripts"))?;
        // A player's leftover file must not enable controls for an uninstalled component.
        fs::write(root.join("scripts/Gunplay.ini"), b"Camera=1\n")?;
        for renderer in ["standard", "rtx"] {
            flags.insert("renderer".into(), renderer.into());
            fs::write(
                state.join("record.json"),
                serde_json::to_vec(&json!({ "flags": flags, "hashes": {} }))?,
            )?;
            assert_eq!(list(root)?, json!([]));
            fs::write(state.join("installed"), b"")?;
            let result = list(root)?;
            let switches = result.as_array().unwrap();
            let state_of = |key: &str| {
                let id = format!("VIWinter.VIWinter.ini:Winter:{key}");
                switches
                    .iter()
                    .find(|v| v["id"] == id)
                    .and_then(|v| v["on"].as_bool())
            };
            assert_eq!(state_of("Enabled"), Some(true));
            assert_eq!(state_of("CarSnow"), Some(false));
            assert_eq!(
                state_of("SmoothTrees"),
                (renderer == "standard").then_some(true)
            );
            assert_eq!(state_of("RtxFog"), (renderer == "rtx").then_some(false));
            assert_eq!(switches.len(), 3);
            fs::remove_file(state.join("installed"))?;
        }
        Ok(())
    }
}
