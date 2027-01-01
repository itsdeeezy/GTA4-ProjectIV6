use anyhow::{bail, ensure, Result};
use std::{
    fs, mem,
    os::windows::ffi::OsStrExt,
    path::{Path, PathBuf},
    process::Command,
    ptr,
};
use windows_sys::Win32::{
    Foundation::*, Storage::FileSystem::*, System::Diagnostics::ToolHelp::*,
    UI::Shell::ShellExecuteW,
};
use winreg::{enums::*, RegKey};
pub const REQUIRED: &str = "1.2.0.59";
fn wide(p: &Path) -> Vec<u16> {
    p.as_os_str().encode_wide().chain(Some(0)).collect()
}
pub fn version(root: &Path) -> Option<String> {
    let file = wide(&root.join("GTAIV.exe"));
    unsafe {
        let size = GetFileVersionInfoSizeW(file.as_ptr(), ptr::null_mut());
        if size == 0 || size > 8_000_000 {
            return None;
        }
        let mut data = vec![0u8; size as usize];
        if GetFileVersionInfoW(file.as_ptr(), 0, size, data.as_mut_ptr().cast()) == 0 {
            return None;
        }
        let mut info = ptr::null_mut();
        let mut len = 0;
        if VerQueryValueW(data.as_ptr().cast(), [92, 0].as_ptr(), &mut info, &mut len) == 0
            || len < mem::size_of::<VS_FIXEDFILEINFO>() as u32
        {
            return None;
        }
        let v = ptr::read_unaligned(info.cast::<VS_FIXEDFILEINFO>());
        let (a, b) = (v.dwFileVersionMS, v.dwFileVersionLS);
        Some(format!(
            "{}.{}.{}.{}",
            a >> 16,
            a & 65535,
            b >> 16,
            b & 65535
        ))
    }
}
/// The player's Documents folder, also when it was moved, belongs to OneDrive or does
/// not exist yet. Saving a backup creates it.
pub fn documents() -> Option<PathBuf> {
    let mut buf = [0u16; 260];
    let found = unsafe {
        windows_sys::Win32::UI::Shell::SHGetFolderPathW(
            ptr::null_mut(),
            5 | 0x4000, // CSIDL_PERSONAL | CSIDL_FLAG_DONT_VERIFY
            ptr::null_mut(),
            0,
            buf.as_mut_ptr(),
        )
    } == 0;
    let len = buf.iter().position(|c| *c == 0)?;
    (found && len > 2).then(|| PathBuf::from(String::from_utf16_lossy(&buf[..len])))
}
pub fn local_time() -> String {
    let t = unsafe {
        let mut t = mem::zeroed();
        windows_sys::Win32::System::SystemInformation::GetLocalTime(&mut t);
        t
    };
    format!(
        "{:04}-{:02}-{:02} {:02}-{:02}",
        t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute
    )
}
pub fn free(p: &Path) -> u64 {
    let mut bytes = 0;
    unsafe {
        GetDiskFreeSpaceExW(
            wide(p).as_ptr(),
            &mut bytes,
            ptr::null_mut(),
            ptr::null_mut(),
        )
    };
    bytes
}
pub fn stopped() -> Result<()> {
    // Tests that only work in their own temporary folder may run beside a game.
    #[cfg(test)]
    if std::env::var_os("IV6_TEST_BESIDE_GAME").is_some() {
        return Ok(());
    }
    unsafe {
        let h = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        ensure!(h != INVALID_HANDLE_VALUE, "Could not check running games.");
        let mut item: PROCESSENTRY32W = mem::zeroed();
        item.dwSize = mem::size_of_val(&item) as u32;
        let mut ok = Process32FirstW(h, &mut item);
        if ok == 0 {
            CloseHandle(h);
            bail!("Could not read running games.")
        }
        while ok != 0 {
            let exe = String::from_utf16_lossy(&item.szExeFile)
                .trim_end_matches('\0')
                .to_lowercase();
            if matches!(
                exe.as_str(),
                "gtaiv.exe" | "playgtaiv.exe" | "iv6render64.exe" | "eflc.exe"
            ) {
                CloseHandle(h);
                bail!("Close GTA IV and wait for it to finish exiting.")
            }
            ok = Process32NextW(h, &mut item);
        }
        CloseHandle(h);
    }
    Ok(())
}
pub fn normalize(p: PathBuf) -> PathBuf {
    if p.join("GTAIV.exe").is_file() {
        p
    } else if p.join("GTAIV/GTAIV.exe").is_file() {
        p.join("GTAIV")
    } else {
        p
    }
}
pub fn complete(p: &Path) -> bool {
    p.is_absolute()
        && p.join("GTAIV.exe").is_file()
        && p.join("pc/data/maps").is_dir()
        && p.join("common/data/gta.dat").is_file()
}
pub fn valid(p: &Path) -> bool {
    complete(p) && version(p).as_deref() == Some(REQUIRED)
}
fn reg(key: winreg::HKEY, path: &str, field: &str) -> Option<PathBuf> {
    RegKey::predef(key)
        .open_subkey(path)
        .ok()?
        .get_value::<String, _>(field)
        .ok()
        .map(PathBuf::from)
}
pub fn discover() -> Option<PathBuf> {
    let mut list = Vec::new();
    if let Some(steam) = reg(HKEY_CURRENT_USER, r"Software\Valve\Steam", "SteamPath") {
        let add = |p: PathBuf| p.join(r"steamapps\common\Grand Theft Auto IV\GTAIV");
        list.push(add(steam.clone()));
        if let Ok(vdf) = fs::read_to_string(steam.join("steamapps/libraryfolders.vdf")) {
            for line in vdf.lines().filter(|l| l.trim().starts_with("\"path\"")) {
                if let Some(path) = line.split('"').nth(3) {
                    list.push(add(path.replace("\\\\", "\\").into()))
                }
            }
        }
    }
    for prefix in [
        r"SOFTWARE\Rockstar Games",
        r"SOFTWARE\WOW6432Node\Rockstar Games",
    ] {
        for game in [
            "Grand Theft Auto IV",
            "Grand Theft Auto IV The Complete Edition",
            "Grand Theft Auto IV Complete Edition",
        ] {
            for field in ["InstallFolder", "InstallLocation", "InstallPath"] {
                if let Some(p) = reg(HKEY_LOCAL_MACHINE, &format!("{prefix}\\{game}"), field) {
                    list.push(normalize(p))
                }
            }
        }
    }
    for base in ["ProgramFiles", "ProgramFiles(x86)"] {
        if let Some(p) = std::env::var_os(base) {
            list.push(normalize(
                PathBuf::from(p).join("Rockstar Games/Grand Theft Auto IV"),
            ))
        }
    }
    list.iter()
        .find(|p| valid(p))
        .cloned()
        .or_else(|| list.into_iter().find(|p| p.join("GTAIV.exe").is_file()))
}
pub fn steam(p: &Path) -> bool {
    let Some(lib) = p.ancestors().nth(3) else {
        return false;
    };
    let Ok(text) = fs::read_to_string(lib.join("appmanifest_12210.acf")) else {
        return false;
    };
    text.lines()
        .filter(|l| l.trim().starts_with("\"installdir\""))
        .filter_map(|l| l.split('"').nth(3))
        .any(|name| {
            lib.join("common")
                .join(name)
                .join("GTAIV")
                .to_string_lossy()
                .replace('/', "\\")
                .eq_ignore_ascii_case(&p.to_string_lossy().replace('/', "\\"))
        })
}
pub fn open(path: &str) -> Result<()> {
    let r = unsafe {
        ShellExecuteW(
            ptr::null_mut(),
            ptr::null(),
            wide(Path::new(path)).as_ptr(),
            ptr::null(),
            ptr::null(),
            1,
        )
    };
    ensure!(
        r as isize > 32,
        "Windows couldn't open the requested application."
    );
    Ok(())
}
pub fn repair(p: &Path) -> Result<()> {
    stopped()?;
    ensure!(
        !p.join(".iv6-launcher").exists(),
        "Restore the managed install first."
    );
    if steam(p) {
        return open("steam://validate/12210");
    }
    let mut launch = vec![];
    if let Some(dir) = reg(
        HKEY_LOCAL_MACHINE,
        r"SOFTWARE\Rockstar Games\Launcher",
        "InstallFolder",
    ) {
        launch.push(dir.join("Launcher.exe"))
    }
    if let Some(dir) = std::env::var_os("ProgramFiles") {
        launch.push(PathBuf::from(dir).join("Rockstar Games/Launcher/Launcher.exe"))
    }
    if let Some(exe) = launch.into_iter().find(|p| p.is_file()) {
        Command::new(exe).spawn()?;
    } else {
        open("https://support.rockstargames.com/articles/1LPrvXoriD2629aSKW2gnQ/how-to-verify-game-files-in-the-rockstar-games-launcher")?
    }
    Ok(())
}
pub fn play(p: &Path) -> Result<()> {
    stopped()?;
    ensure!(valid(p), "Choose GTA IV Complete Edition 1.2.0.59 first.");
    if steam(p) {
        open("steam://rungameid/12210")
    } else {
        Command::new(p.join("PlayGTAIV.exe"))
            .current_dir(p)
            .spawn()?;
        Ok(())
    }
}
#[test]
fn detect_only() {
    if let Some(root) = discover() {
        println!(
            "Detected version {:?}, Steam {}, complete {}",
            version(&root),
            steam(&root),
            complete(&root)
        );
    }
}
