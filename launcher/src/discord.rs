//! Shows the launcher as the player's Discord activity.
//!
//! This only talks to the Discord app on the same PC, through the local pipe Discord
//! opens for it. Nothing about the PC, the game folder or the player is sent: just the
//! fixed lines below. If Discord is not running nothing happens.
use anyhow::{bail, Context, Result};
use serde_json::{json, Value};
use std::{
    io::{Read, Write},
    sync::{
        atomic::{AtomicBool, Ordering},
        Arc,
    },
    thread,
    time::{Duration, SystemTime, UNIX_EPOCH},
};

/// The public ID of the "Project IV6" application on Discord. It is not a secret.
const APP: &str = "1588383407908462714";

#[derive(Clone, Default)]
pub struct Status {
    pub hidden: Arc<AtomicBool>,
    pub installing: Arc<AtomicBool>,
}

pub const fn available() -> bool {
    !APP.is_empty()
}

/// Every message is a kind and a length, both 32 bit, followed by JSON.
fn talk(pipe: &mut (impl Read + Write), kind: u32, body: &Value) -> Result<Value> {
    let text = body.to_string();
    let mut out = Vec::with_capacity(text.len() + 8);
    out.extend(kind.to_le_bytes());
    out.extend((text.len() as u32).to_le_bytes());
    out.extend(text.as_bytes());
    pipe.write_all(&out)?;
    let mut head = [0; 8];
    pipe.read_exact(&mut head)?;
    let kind = u32::from_le_bytes(head[..4].try_into()?);
    let len = u32::from_le_bytes(head[4..].try_into()?) as usize;
    if kind != 1 || len > 1 << 20 {
        bail!("Discord closed the connection");
    }
    let mut body = vec![0; len];
    pipe.read_exact(&mut body)?;
    let answer: Value = serde_json::from_slice(&body)?;
    if answer["evt"] == "ERROR" {
        bail!("Discord refused the activity: {}", answer["data"]["message"]);
    }
    Ok(answer)
}

fn activity(line: &str, since: u64, turn: u64) -> Value {
    json!({"cmd":"SET_ACTIVITY","nonce":turn.to_string(),"args":{"pid":std::process::id(),"activity":{
        "details":"GTA IV · Project IV6 1.6",
        "state":line,
        "timestamps":{"start":since},
        "assets":{"large_image":"logo","large_text":"Project IV6"},
        "buttons":[{"label":"Get Project IV6","url":"https://github.com/itsdeeezy/GTA4-ProjectIV6"}]
    }}})
}

fn connect() -> Result<std::fs::File> {
    let mut pipe = (0..10)
        .find_map(|n| {
            std::fs::OpenOptions::new()
                .read(true)
                .write(true)
                .open(format!(r"\\.\pipe\discord-ipc-{n}"))
                .ok()
        })
        .context("Discord is not running")?;
    talk(&mut pipe, 0, &json!({"v":1,"client_id":APP}))?;
    Ok(pipe)
}

pub fn start(status: Status) {
    if !available() {
        return;
    }
    thread::spawn(move || {
        let since = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map_or(0, |d| d.as_secs());
        let mut pipe = None;
        let mut shown = "";
        let mut turn = 0u64;
        loop {
            if status.hidden.load(Ordering::Relaxed) {
                // Discord removes the activity as soon as the pipe closes.
                pipe = None;
                shown = "";
            } else {
                let line = if status.installing.load(Ordering::Relaxed) {
                    "Installing the mod"
                } else if crate::game::stopped().is_err() {
                    "Playing in Liberty City"
                } else {
                    "In the launcher"
                };
                if pipe.is_none() {
                    pipe = connect().ok();
                    shown = "";
                }
                // Repeated once a minute, which also notices that Discord was restarted.
                turn += 1;
                if let Some(p) = pipe.as_mut().filter(|_| line != shown || turn % 12 == 0) {
                    match talk(p, 1, &activity(line, since, turn)) {
                        Ok(_) => shown = line,
                        Err(_) => pipe = None,
                    }
                }
            }
            thread::sleep(Duration::from_secs(5));
        }
    });
}

#[cfg(test)]
mod tests {
    use super::*;
    struct Fake(std::io::Cursor<Vec<u8>>, Vec<u8>);
    impl Read for Fake {
        fn read(&mut self, b: &mut [u8]) -> std::io::Result<usize> {
            self.0.read(b)
        }
    }
    impl Write for Fake {
        fn write(&mut self, b: &[u8]) -> std::io::Result<usize> {
            self.1.extend(b);
            Ok(b.len())
        }
        fn flush(&mut self) -> std::io::Result<()> {
            Ok(())
        }
    }
    fn fake(kind: u32, body: &str) -> Fake {
        let mut v = kind.to_le_bytes().to_vec();
        v.extend((body.len() as u32).to_le_bytes());
        v.extend(body.as_bytes());
        Fake(std::io::Cursor::new(v), vec![])
    }
    #[test]
    fn messages_are_framed_and_errors_noticed() {
        let mut ok = fake(1, r#"{"evt":null}"#);
        let sent = activity("In the launcher", 5, 1);
        talk(&mut ok, 1, &sent).unwrap();
        assert_eq!(&ok.1[..4], &1u32.to_le_bytes());
        assert_eq!(
            u32::from_le_bytes(ok.1[4..8].try_into().unwrap()) as usize,
            ok.1.len() - 8
        );
        assert_eq!(serde_json::from_slice::<Value>(&ok.1[8..]).unwrap(), sent);
        assert!(talk(&mut fake(2, "{}"), 1, &sent).is_err());
        let bad = r#"{"evt":"ERROR","data":{"message":"no"}}"#;
        assert!(talk(&mut fake(1, bad), 1, &sent).is_err());
    }
}
