//! An installation preset. Snow is drawn by VIMinimap.asi and VIWinter,
//! so the official custom plan must keep their loaders, shared scripts,
//! graphics files, assets and the in-game options menu. This is not a
//! smaller download. Shift+G can still throw snowballs even with
//! ambient snowball fights off. Players can change settings after install.
use crate::{plan::Flags, settings::position};
use anyhow::{Context, Result};

const INI: &str = "VIWinter/VIWinter.ini";

// Keep the stock menu, radar, HUD, phone, cash and driving. Omitting every
// optional SelectAny flag also removes the fleet and extra gameplay scripts.
pub fn flags(renderer: &str) -> Flags {
    [
        ("snow", "1"),
        ("independent", "1"),
        ("profile", "custom"),
        ("renderer", renderer),
        ("pause", "2"),
        ("palette", "Episode"),
        ("radar", "0"),
        ("hud", "0"),
        ("modern", "0"),
        ("wallet", "0"),
        ("fuel", "0"),
        ("skills", "0"),
        ("screens", "0"),
        ("police", "0"),
        ("extras", "0"),
    ]
    .into_iter()
    .map(|(key, value)| (key.to_owned(), value.to_owned()))
    .collect()
}

pub fn needs_config(dst: &str) -> bool {
    dst.eq_ignore_ascii_case(INI) || dst.eq_ignore_ascii_case(r"VIWinter\VIWinter.ini")
}

// Leave the release's snow, tracks, weather, visibility, memory and
// renderer tuning intact. SnowHandling gates grip for *all* cars.
// SnowTraffic is a count, not a switch, and is also used for visual effects.
const OFF: &[&str] = &[
    // Holiday decorations and events
    "Christmas",
    "SantaFigures",
    "Figures",
    "PlazaTree",
    "TreeLights",
    "TreeShadows",
    "Skaters",
    "VehicleAds",
    "StreamAds",
    "WinterSounds",
    // Vehicle and water effects outside the snow layer
    "SnowHandling",
    "BlackIce",
    "CarGrime",
    "WindowFrost",
    "Wipers",
    "FrozenWater",
    "ShoreIce",
    "IceBreaks",
    "BuildingFrost",
    "Icicles",
    // Population, clothing, movement and cold
    "SnowPloughs",
    "Shovellers",
    "SnowballFights",
    "WinterWardrobe",
    "NikoCold",
    "ColdHurts",
    "ColdIdles",
    "ColdBreath",
    "PeopleHabits",
    "Shelter",
    "BlizzardWalk",
    "IcySteps",
    "DeepSnowWalk",
    "HighKnees",
    "CoatClear",
    // Snow all year, under GTA IV's own sky and beside its own sea
    "Season",
    "Sky",
    "LocalWeather",
    "LivingWater",
    "WindForces",
    "Drift",
];
const ON: &[&str] = &[
    "Enabled",
    "Snowfall",
    "Displacement",
    "BuildingSnow",
    "CarSnow",
    "PedFootprints",
];

// Edit only staged package bytes before the installer records their hashes.
// Fail closed on missing/duplicate/non-binary switches in an unexpected INI.
pub fn configure(dst: &str, original: &[u8]) -> Result<Vec<u8>> {
    let mut data = original.to_vec();
    if needs_config(dst) {
        for (keys, value) in [(ON, b'1'), (OFF, b'0')] {
            for key in keys {
                let at = position(original, "Winter", key)
                    .with_context(|| format!("Snow Only needs a valid {key} switch in {INI}."))?;
                data[at] = value;
            }
        }
    }
    Ok(data)
}

/// Everything except the snow. All files are installed, winter starts off and the
/// mod then leaves its snow archives out, so the city is GTA IV's own. Mod settings
/// can switch it on later.
pub fn without(flags: &Flags) -> bool {
    flags.get("winter").is_some_and(|v| v == "0")
}

pub fn switch_off(mut data: Vec<u8>) -> Result<Vec<u8>> {
    let at = position(&data, "Winter", "Enabled")
        .with_context(|| format!("Missing the winter switch in {INI}."))?;
    data[at] = b'0';
    Ok(data)
}

const CFG: &str = "plugins/GTAIV.EFLC.FusionFix.cfg";
/// IV6 Fix takes the file above over once and reads only its own from then on.
const OWN_CFG: &str = "plugins/IV6Fix.cfg";
const NO_EVENTS: &[u8] = b"[MISC]\r\nTimedEvents = 0\r\n";

/// Takes the file away again if it still holds nothing but our one line.
pub fn forget_new_year(root: &std::path::Path) {
    let path = root.join(CFG);
    if std::fs::read(&path).is_ok_and(|d| d == NO_EVENTS) {
        let _ = std::fs::remove_file(path);
    }
}

/// FusionFix shows snow from 30 December to 2 January. Same switch as
/// Timed events in its own menu. Other settings in the file stay as they are.
pub fn no_new_year_snow(root: &std::path::Path) -> Result<()> {
    crate::install::safe(root, OWN_CFG)?;
    let cfg = if root.join(OWN_CFG).try_exists()? { OWN_CFG } else { CFG };
    crate::install::safe(root, cfg)?;
    let path = root.join(cfg);
    let mut data = if path.try_exists()? {
        std::fs::read(&path)?
    } else {
        Vec::new()
    };
    if let Some(at) = position(&data, "MISC", "TimedEvents") {
        data[at] = b'0';
    } else {
        let text = NO_EVENTS;
        match data.windows(6).position(|w| w.eq_ignore_ascii_case(b"[MISC]")) {
            Some(at) => {
                data.splice(at..at + 6, text[..text.len() - 2].iter().copied());
            }
            None => {
                if !data.is_empty() {
                    data.extend_from_slice(b"\r\n");
                }
                data.extend_from_slice(text);
            }
        }
    }
    std::fs::write(path, data)?;
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::plan::plan;
    use std::{fs::File, io::Read};

    #[test]
    fn stock_game_with_snow_runtime() -> Result<()> {
        for renderer in ["standard", "rtx"] {
            let files = plan(&flags(renderer))?;
            assert_eq!(files.contains_key("d3d9.dll"), renderer == "rtx");
            for required in [
                INI,
                "VIWinter/ground.bin",
                "VIMinimap.asi",
                "scripts/VIWinter.net.dll",
                "scripts/VIOptions.net.dll",
                "update/iv6winter/iv6snowbase.img",
            ] {
                assert!(files.contains_key(required), "Missing {required}");
            }
            for excluded in [
                "scripts/iFruitOS.net.dll",
                "scripts/VIMinimap.net.dll",
                "scripts/Gunplay.net.dll",
                "scripts/CharacterSwitch.net.dll",
                "scripts/VIDrive.net.dll",
                "scripts/VIStreet.net.dll",
                "scripts/VIRecordedCars.net.dll",
                "update/ModernPhone/IV/IV6Handsets.img",
                "update/IV6Garage/IV/iv6fleet.img",
                "update/IV6Garage/IV/iv6flt2.img",
                "common/data/iv6garage.ide",
                "scripts/VIRyde.net.dll",
            ] {
                assert!(!files.contains_key(excluded), "Unexpected {excluded}");
            }
            assert_eq!(
                files["VIMinimap/VIMinimap.ini"],
                "settings/VIMinimap/pause_2-palette_Episode.ini"
            );
            assert_eq!(
                files["scripts/VIMinimap.ini"],
                "settings/VIMinimap/radar_0.ini"
            );
            assert_eq!(files["scripts/VIHud.ini"], "settings/VIHud/hud_0.ini");
            assert_eq!(
                files["scripts/iFruitOS.ini"],
                "settings/iFruitOS/modern_0.ini"
            );
            assert_eq!(files["scripts/VIBank.ini"], "settings/VIBank/wallet_0.ini");
            assert_eq!(
                files["scripts/VIExtras.ini"],
                "settings/VIExtras/fuel_0-skills_0-screens_0-police_0-extras_0.ini"
            );
        }
        assert!(plan(&flags("invalid")).is_err());
        Ok(())
    }

    #[test]
    fn older_receipts_retain_their_original_manifest() -> Result<()> {
        let mut old = flags("standard");
        old.remove("independent");
        let mut files = plan(&old)?;
        assert!(files.remove("scripts/VIMinimap.net.dll").is_some());
        assert_eq!(files, plan(&flags("standard"))?);
        Ok(())
    }

    #[test]
    fn everything_except_snow() -> Result<()> {
        let mut flags = crate::plan::defaults();
        flags.insert("renderer".into(), "standard".into());
        assert!(!without(&flags));
        let full = plan(&flags)?;
        flags.insert("winter".into(), "0".into());
        assert!(without(&flags));
        assert_eq!(full, plan(&flags)?);
        assert_eq!(
            switch_off(b"[Winter]\r\nEnabled=1\r\nSnowfall=1".to_vec())?,
            b"[Winter]\r\nEnabled=0\r\nSnowfall=1"
        );
        assert!(switch_off(b"[Other]\r\nEnabled=1".to_vec()).is_err());
        Ok(())
    }

    #[test]
    fn new_year_snow_switch_keeps_other_settings() -> Result<()> {
        let d = tempfile::tempdir()?;
        std::fs::create_dir(d.path().join("plugins"))?;
        let file = d.path().join("plugins/GTAIV.EFLC.FusionFix.cfg");
        for (old, new) in [
            (None, "[MISC]\r\nTimedEvents = 0\r\n"),
            (
                Some("[MAIN]\r\nA = 1\r\n[MISC]\r\nTimedEvents = 1\r\nB = 1\r\n"),
                "[MAIN]\r\nA = 1\r\n[MISC]\r\nTimedEvents = 0\r\nB = 1\r\n",
            ),
            (
                Some("[MISC]\r\nB = 1\r\n"),
                "[MISC]\r\nTimedEvents = 0\r\nB = 1\r\n",
            ),
            (Some("[MAIN]\r\nA = 1"), "[MAIN]\r\nA = 1\r\n[MISC]\r\nTimedEvents = 0\r\n"),
        ] {
            if let Some(old) = old {
                std::fs::write(&file, old)?;
            }
            no_new_year_snow(d.path())?;
            assert_eq!(std::fs::read_to_string(&file)?, new);
            forget_new_year(d.path());
            assert_eq!(file.exists(), old.is_some());
        }
        Ok(())
    }

    #[test]
    fn only_changes_target_switches() -> Result<()> {
        let mut original = b"\xef\xbb\xbf[Winter]\r\n; \xff\r\nSnowTraffic=4\r\n".to_vec();
        let mut expected = original.clone();
        for (keys, value) in [(ON, 1), (OFF, 0)] {
            for key in keys {
                original.extend(format!(" {key} = {} ; note\r\n", 1 - value).as_bytes());
                expected.extend(format!(" {key} = {value} ; note\r\n").as_bytes());
            }
        }
        for data in [&mut original, &mut expected] {
            data.extend_from_slice(b"[Other]\nChristmas=1");
        }
        assert_eq!(configure(r"viwinter\VIWinter.ini", &original)?, expected);
        assert_eq!(configure(INI, &expected)?, expected);
        assert_eq!(configure("other/VIWinter.ini", &original)?, original);
        for extra in ["Christmas=1", "christmas=0", "Enabled=2"] {
            let mut invalid = original.clone();
            invalid.extend(format!("\n[Winter]\n{extra}").as_bytes());
            assert!(configure(INI, &invalid).is_err());
        }
        assert!(configure(INI, b"[Winter]\nEnabled=1").is_err());
        Ok(())
    }

    #[test]
    #[ignore = "set IV6_ZIP to the 1.6 release archive"]
    fn release_ini() -> Result<()> {
        let mut zip = zip::ZipArchive::new(File::open(std::env::var("IV6_ZIP")?)?)?;
        for renderer in ["standard", "rtx"] {
            let files = plan(&flags(renderer))?;
            let mut original = Vec::new();
            zip.by_name(&files[INI])?.read_to_end(&mut original)?;
            let data = configure(INI, &original)?;
            assert_eq!(data.len(), original.len());
            assert_eq!(configure(INI, &data)?, data);
            for key in [
                "Christmas",
                "SnowHandling",
                "NikoCold",
                "PeopleHabits",
                "Skaters",
            ] {
                assert_eq!(data[position(&data, "Winter", key).unwrap()], b'0');
            }
            for key in [
                "Enabled",
                "Snowfall",
                "CarSnow",
                "PedFootprints",
                "TrackMemory",
                "RoofSnow",
            ] {
                assert_eq!(data[position(&data, "Winter", key).unwrap()], b'1');
            }
        }
        Ok(())
    }
}
