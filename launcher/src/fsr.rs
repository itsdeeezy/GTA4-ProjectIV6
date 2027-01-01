//! AMD FSR, NVIDIA DLSS, the sky and Living Water belong to Standard graphics, where the 64-bit renderer draws the game.
use crate::plan::Flags;

/// Came with 1.6.
pub const FILES: [&str; 13] = [
    "IV6Render64/FSR-SDK-License.md",
    "IV6Render64/amd_fidelityfx_framegeneration_vk.dll",
    "IV6Render64/amd_fidelityfx_loader_vk.dll",
    "IV6Render64/amd_fidelityfx_upscaler_vk.dll",
    "IV6Render64/moon.bin",
    "IV6Render64/nvngx_dlss.dll",
    "IV6Render64/nvngx_dlssg.dll",
    "IV6 Licences/NVIDIA DLSS.txt",
    "IV6 Licences/Living Water.txt",
    "LivingWater.asi",
    "LivingWater.city",
    "LivingWater.ini",
    "update/pc/textures/water.wtd",
];

pub fn select(flags: &mut Flags) {
    if flags.get("renderer").is_some_and(|v| v == "standard") {
        flags.insert("fsr".into(), "1".into());
    } else {
        flags.remove("fsr");
    }
}

pub fn enabled(flags: &Flags) -> bool {
    flags.get("fsr").is_some_and(|v| v == "1")
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::plan::{defaults, plan};
    use anyhow::Result;

    #[test]
    fn only_standard_gets_fsr_and_old_receipts_stay_restorable() -> Result<()> {
        for mut flags in [defaults(), crate::snow::flags("standard")] {
            flags.insert("renderer".into(), "standard".into());
            let old = plan(&flags)?;
            select(&mut flags);
            let mut new = plan(&flags)?;
            for dst in FILES {
                assert!(!old.contains_key(dst));
                assert_eq!(new.remove(dst), Some(format!("standard/{dst}")));
            }
            assert_eq!(old, new);
            flags.insert("renderer".into(), "rtx".into());
            select(&mut flags);
            assert!(!enabled(&flags));
            assert!(FILES.iter().all(|k| !plan(&flags).unwrap().contains_key(*k)));
        }
        Ok(())
    }
}
