//! Join the three official release assets as a verified ZIP. Keep partial bytes across retries.
use anyhow::{bail, ensure, Context, Result};
use sha2::{Digest, Sha256};
use std::{
    fs::{File, OpenOptions},
    io::{Read, Seek, SeekFrom, Write},
    os::windows::{ffi::OsStrExt, fs::OpenOptionsExt, io::AsRawHandle},
    path::Path,
    sync::atomic::{AtomicBool, Ordering},
    time::Duration,
};
use windows_sys::Win32::Storage::FileSystem::{
    GetFileInformationByHandle, MoveFileW, BY_HANDLE_FILE_INFORMATION,
    FILE_ATTRIBUTE_REPARSE_POINT, FILE_FLAG_OPEN_REPARSE_POINT,
};

pub const NAME: &str = "Project IV6 1.6.zip";
const BASE: &str =
    "https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/download/data-1.6.0/IV6-1.6.zip";
pub(crate) const SHA: &str = "7e75d962a8f039c57b5f95ae1a29766bc6b005af783b46ceaffe823c6fe15cec";
const SIZES: [u64; 3] = [2_000_000_000, 2_000_000_000, 1_835_031_107];
pub(crate) const TOTAL: u64 = SIZES[0] + SIZES[1] + SIZES[2];
pub(crate) type Progress<'a> = &'a dyn Fn(u32, &str);

pub(crate) fn open_partial(path: &Path, most: u64) -> Result<File> {
    let mut opts = OpenOptions::new();
    opts.read(true)
        .write(true)
        .share_mode(0)
        .custom_flags(FILE_FLAG_OPEN_REPARSE_POINT);
    let mut file = match opts.create_new(true).open(path) {
        Ok(f) => return Ok(f),
        Err(e) if e.kind() == std::io::ErrorKind::AlreadyExists => opts
            .create_new(false)
            .open(path)
            .context("Can't resume. Is another download running?")?,
        Err(e) => return Err(e.into()),
    };
    // Inspect the opened object itself so a pre-existing link cannot redirect writes.
    let mut info: BY_HANDLE_FILE_INFORMATION = unsafe { std::mem::zeroed() };
    ensure!(
        unsafe { GetFileInformationByHandle(file.as_raw_handle(), &mut info) } != 0
            && info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT == 0
            && info.nNumberOfLinks == 1
            && file.metadata()?.is_file(),
        "Choose a different ZIP name."
    );
    let len = file.metadata()?.len();
    ensure!(
        len <= most,
        "The partial file is too large. Choose another ZIP name."
    );
    if len != 0 {
        let mut sig = [0u8; 4];
        let n = len.min(4) as usize;
        file.read_exact(&mut sig[..n])?;
        ensure!(
            sig[..n] == b"PK\x03\x04"[..n],
            "Unexpected partial file. Choose another ZIP name."
        );
    }
    Ok(file)
}

pub(crate) fn active(cancel: &AtomicBool) -> Result<()> {
    ensure!(
        !cancel.load(Ordering::Relaxed),
        "Download paused. Start it again to resume."
    );
    Ok(())
}

fn prefix(status: u16, range: Option<&str>, done: u64, size: u64) -> Result<u64> {
    match status {
        206 => {
            let expected = format!("bytes {done}-{}/{size}", size - 1);
            ensure!(
                range == Some(expected.as_str()),
                "GitHub returned an unexpected byte range."
            );
            Ok(0)
        }
        200 => Ok(done), // CDN ignored Range. Skip the prefix without rewriting saved bytes.
        _ => bail!("Unexpected GitHub response {status}"),
    }
}

// Commit only the missing bytes. Each read is bounded, including a CDN restart.
fn stream(
    mut input: impl Read,
    output: &mut impl Write,
    buf: &mut [u8],
    mut skip: u64,
    mut remaining: u64,
    cancel: &AtomicBool,
    progress: impl Fn(u64),
) -> Result<()> {
    let mut written = 0;
    let mut next = 0;
    while skip != 0 || remaining != 0 {
        active(cancel)?;
        let target = if skip != 0 { skip } else { remaining };
        let chunk = target.min(buf.len() as u64) as usize;
        let n = input.read(&mut buf[..chunk])?;
        active(cancel)?;
        ensure!(n != 0, "The connection closed before the part finished.");
        if skip != 0 {
            skip -= n as u64;
            continue;
        }
        output.write_all(&buf[..n])?;
        remaining -= n as u64;
        written += n as u64;
        if written >= next || remaining == 0 {
            progress(written);
            next = written + 8 * 1024 * 1024;
        }
    }
    active(cancel)
}

/// Adds the missing bytes of one release file behind `base`.
pub(crate) fn fetch(
    url: &str,
    base: u64,
    size: u64,
    file: &mut File,
    buf: &mut [u8],
    received: &dyn Fn(u64),
    cancel: &AtomicBool,
) -> Result<()> {
    let done = file
        .seek(SeekFrom::End(0))?
        .checked_sub(base)
        .context("Missing previous part.")?;
    if done >= size {
        return Ok(());
    }
    active(cancel)?;
    let mut response = open(url, done)?;
    active(cancel)?;
    let skip = prefix(
        response.status().as_u16(),
        response
            .headers()
            .get("Content-Range")
            .and_then(|v| v.to_str().ok()),
        done,
        size,
    )?;
    if let Some(length) = response.headers().get("Content-Length") {
        ensure!(
            length.to_str()?.parse::<u64>()? == size - done + skip,
            "The GitHub asset size changed."
        );
    }
    let input = response.body_mut().with_config().limit(size + 1).reader();
    stream(input, file, buf, skip, size - done, cancel, |written| {
        received(done + written)
    })
}

pub(crate) fn open(url: &str, done: u64) -> Result<ureq::http::Response<ureq::Body>> {
    let mut req = ureq::get(url)
        .header(
            "User-Agent",
            concat!("IV6-Launcher/", env!("CARGO_PKG_VERSION")),
        )
        .header("Accept-Encoding", "identity");
    if done > 0 {
        req = req.header("Range", format!("bytes={done}-"));
    }
    // Avoid a total-transfer timeout for large releases on slower connections.
    Ok(req
        .config()
        .https_only(true)
        .timeout_resolve(Some(Duration::from_secs(10)))
        .timeout_connect(Some(Duration::from_secs(15)))
        .timeout_recv_response(Some(Duration::from_secs(60)))
        .timeout_per_read(Some(Duration::from_secs(15)))
        .build()
        .call()?)
}

/// Where the package goes when the player did not choose: a started download first, then
/// beside the launcher, in Downloads or in the game folder, whichever has the space.
pub fn place(game: &Path) -> Result<std::path::PathBuf> {
    let mut dirs = vec![std::env::current_exe()?.parent().context("folder")?.to_owned()];
    dirs.extend(crate::updates::downloads().ok());
    dirs.push(game.to_owned());
    let files: Vec<_> = dirs.iter().map(|d| d.join(NAME)).collect();
    if let Some(f) = files.iter().find(|f| partial(f).is_file()) {
        return Ok(f.clone());
    }
    files
        .into_iter()
        .zip(dirs)
        .find(|(f, d)| {
            let probe = d.join(format!(".iv6-{}.tmp", std::process::id()));
            let writable = File::create_new(&probe).is_ok();
            let _ = std::fs::remove_file(probe);
            writable && !f.exists() && crate::game::free(d) > TOTAL + 512 * 1024 * 1024
        })
        .map(|(f, _)| f)
        .context("Free 6.3 GB on one of your drives for the Project IV6 download.")
}

fn partial(dest: &Path) -> std::path::PathBuf {
    dest.with_extension("zip.iv6-1ae404ee.part")
}

/// Runs a download step again after a dropped connection.
pub(crate) fn patient(
    cancel: &AtomicBool,
    wait: &dyn Fn(),
    step: &mut dyn FnMut() -> Result<()>,
) -> Result<()> {
    for attempt in 0..3 {
        active(cancel)?;
        let result = step();
        active(cancel)?;
        match result {
            Ok(()) => break,
            Err(e) if attempt == 2 => {
                return Err(e).context("Download paused. Start it again to resume.");
            }
            Err(_) => {
                wait();
                for _ in 0..(20 << attempt) {
                    active(cancel)?;
                    std::thread::sleep(Duration::from_millis(100));
                }
            }
        }
    }
    Ok(())
}

pub(crate) fn verify(
    mut input: impl Read,
    size: u64,
    digest: &str,
    buf: &mut [u8],
    cb: &dyn Fn(u64),
    cancel: &AtomicBool,
) -> Result<bool> {
    let mut hash = Sha256::new();
    let mut count = 0u64;
    let mut next = 0;
    while count < size {
        active(cancel)?;
        let chunk = (size - count).min(buf.len() as u64) as usize;
        let n = input.read(&mut buf[..chunk])?;
        ensure!(n != 0, "Couldn't read the entire download.");
        hash.update(&buf[..n]);
        count += n as u64;
        if count >= next {
            cb(count);
            next = count + 128 * 1024 * 1024;
        }
    }
    active(cancel)?;
    Ok(format!("{:x}", hash.finalize()) == digest)
}

fn finish(from: &Path, dest: &Path) -> Result<()> {
    let wide = |p: &Path| {
        p.as_os_str()
            .encode_wide()
            .chain(Some(0))
            .collect::<Vec<u16>>()
    };
    // MoveFileW refuses to replace an existing destination, including a racing new download.
    if unsafe { MoveFileW(wide(from).as_ptr(), wide(dest).as_ptr()) } == 0 {
        return Err(std::io::Error::last_os_error().into());
    }
    Ok(())
}

pub fn download(dest: &Path, cb: Progress<'_>, cancel: &AtomicBool) -> Result<()> {
    active(cancel)?;
    let parent = dest.parent().context("Choose a ZIP destination.")?;
    ensure!(
        dest.is_absolute()
            && parent.is_dir()
            && dest
                .extension()
                .is_some_and(|x| x.eq_ignore_ascii_case("zip"))
            && !dest
                .file_name()
                .unwrap_or_default()
                .to_string_lossy()
                .contains(':'),
        "Choose a .zip file in an existing folder."
    );
    ensure!(
        !dest.try_exists()?,
        "That ZIP already exists. Select it for installation or pick a new name."
    );
    let partial = partial(dest);
    let mut file = open_partial(&partial, TOTAL)?;
    let saved = file.metadata()?.len();
    ensure!(
        crate::game::free(parent) >= TOTAL - saved + 16 * 1024 * 1024,
        "Free up {:.2} GB for the remaining download.",
        (TOTAL - saved) as f64 / 1e9
    );
    let mut buf = vec![0u8; 1024 * 1024];
    cb((saved * 94 / TOTAL) as u32, "Connecting to GitHub");
    let mut base = 0;
    for (i, size) in SIZES.into_iter().enumerate() {
        let url = format!("{BASE}.{:03}", i + 1);
        let at = std::cell::Cell::new(base);
        let received = |n: u64| {
            at.set(base + n);
            cb(
                ((base + n) * 94 / TOTAL) as u32,
                &format!("Project IV6  ·  {:.2} / {:.2} GB", (base + n) as f64 / 1e9, TOTAL as f64 / 1e9),
            )
        };
        patient(
            cancel,
            &|| cb((at.get() * 94 / TOTAL) as u32, "Reconnecting to GitHub"),
            &mut || fetch(&url, base, size, &mut file, &mut buf, &received, cancel),
        )?;
        base += size;
    }
    active(cancel)?;
    file.sync_all()?;
    ensure!(file.metadata()?.len() == TOTAL, "Download size mismatch.");
    file.rewind()?;
    let checked = |count: u64| {
        cb(
            94 + (count * 5 / TOTAL) as u32,
            "Checking the complete ZIP against the release SHA-256",
        )
    };
    let valid = verify(&mut file, TOTAL, SHA, &mut buf, &checked, cancel)?;
    drop(file);
    active(cancel)?;
    if !valid {
        let suffix = std::time::SystemTime::now()
            .duration_since(std::time::UNIX_EPOCH)?
            .as_nanos();
        finish(
            &partial,
            &partial.with_extension(format!("{suffix}.failed")),
        )?;
        bail!("The ZIP did not match the official release. The incomplete file was isolated. Please retry.");
    }
    finish(&partial, dest)?;
    cb(100, "Project IV6 1.6 is ready");
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs;
    #[test]
    fn refuses_overwrite_and_unknown_partial() {
        let dir = tempfile::tempdir().unwrap();
        let dest = dir.path().join("project.zip");
        let partial = dir.path().join("saved.part");
        fs::write(&dest, b"keep").unwrap();
        fs::write(&partial, b"unrelated").unwrap();
        assert!(download(&dest, &|_, _| {}, &AtomicBool::new(false)).is_err());
        assert!(open_partial(&partial, TOTAL).is_err());
        assert!(finish(&partial, &dest).is_err());
        assert_eq!(fs::read(dest).unwrap(), b"keep");
        assert_eq!(fs::read(partial).unwrap(), b"unrelated");
    }
    #[test]
    fn resume_does_not_truncate() {
        let dir = tempfile::tempdir().unwrap();
        let part = dir.path().join("archive.part");
        fs::write(&part, b"PK\x03\x04abc").unwrap();
        let mut f = open_partial(&part, TOTAL).unwrap();
        assert_eq!(f.seek(SeekFrom::End(0)).unwrap(), 7);
        assert!(open_partial(&part, TOTAL).is_err());
    }

    #[test]
    fn both_range_and_full_response_resume_exactly() {
        let cancel = AtomicBool::new(false);
        for (status, body) in [(206, &b"def"[..]), (200, &b"abcdef"[..])] {
            let mut out = b"abc".to_vec();
            let skip = prefix(status, Some("bytes 3-5/6"), 3, 6).unwrap();
            stream(body, &mut out, &mut [0; 2], skip, 3, &cancel, |_| {}).unwrap();
            assert_eq!(out, b"abcdef");
        }
        for header in [None, Some("bytes 0-5/6"), Some("bytes 3-5/7")] {
            assert!(prefix(206, header, 3, 6).is_err());
        }
        assert!(prefix(416, None, 3, 6).is_err());
    }

    #[test]
    fn cancelled_or_truncated_part_keeps_only_received_bytes() {
        let cancel = AtomicBool::new(false);
        let mut saved = Vec::new();
        let mut buf = [0u8; 2];
        assert!(
            stream(&b"abcdef"[..], &mut saved, &mut buf, 0, 6, &cancel, |_| {
                cancel.store(true, Ordering::Relaxed);
            })
            .is_err()
        );
        assert_eq!(saved, b"ab");
        cancel.store(false, Ordering::Relaxed);
        assert!(stream(&b"cd"[..], &mut saved, &mut buf, 0, 4, &cancel, |_| {}).is_err());
        assert_eq!(saved, b"abcd");
        stream(&b"abcdef"[..], &mut saved, &mut buf, 4, 2, &cancel, |_| {}).unwrap();
        assert_eq!(saved, b"abcdef");
    }

    #[test]
    fn digest_checks_all_parts_and_honours_pause() {
        let cancel = AtomicBool::new(false);
        let digest = format!("{:x}", Sha256::digest(b"abcdef"));
        let mut buf = [0u8; 2];
        assert!(verify(&b"abcdef"[..], 6, &digest, &mut buf, &|_| {}, &cancel).unwrap());
        assert!(!verify(&b"abcdex"[..], 6, &digest, &mut buf, &|_| {}, &cancel).unwrap());
        assert!(verify(&b"abc"[..], 6, &digest, &mut buf, &|_| {}, &cancel).is_err());
        assert!(verify(
            &b"abcdef"[..],
            6,
            &digest,
            &mut buf,
            &|_| {
                cancel.store(true, Ordering::Relaxed);
            },
            &cancel
        )
        .is_err());
        assert_eq!(TOTAL, 5_835_031_107);
    }

    #[test]
    fn paused_before_request_preserves_partial() {
        let dir = tempfile::tempdir().unwrap();
        let dest = dir.path().join("project.zip");
        let partial = dest.with_extension("zip.iv6-1ae404ee.part");
        fs::write(&partial, b"PK\x03\x04abc").unwrap();
        assert!(download(&dest, &|_, _| {}, &AtomicBool::new(true)).is_err());
        assert_eq!(fs::read(partial).unwrap(), b"PK\x03\x04abc");
        assert!(!dest.exists());
    }
}
