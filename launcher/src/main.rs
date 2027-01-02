#![windows_subsystem = "windows"]
mod backup;
mod discord;
mod fsr;
mod game;
mod rtx;
mod package;
mod settings;
mod snow;
use std::sync::{
    atomic::{AtomicBool, Ordering},
    Arc,
};
mod install;
mod plan;
mod updates;
use anyhow::{Context, Result};
use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use std::{fs, path::PathBuf, thread};
use tao::{
    dpi::LogicalSize,
    event::{Event, WindowEvent},
    event_loop::{ControlFlow, EventLoopBuilder, EventLoopProxy},
    platform::windows::IconExtWindows,
    window::{Icon, Theme, WindowBuilder},
};
use wry::WebViewBuilder;
#[derive(Serialize, Deserialize, Default, Clone)]
struct Config {
    root: PathBuf,
    archive: PathBuf,
    #[serde(default)]
    backups: PathBuf,
    /// Set when the player does not want to appear on Discord.
    #[serde(default)]
    hide_discord: bool,
}
impl Config {
    fn backup_folder(&self) -> PathBuf {
        if self.backups.is_absolute() {
            self.backups.clone()
        } else {
            backup::default_folder()
        }
    }
}
enum Msg {
    Input(String),
    Archive(Result<PathBuf>),
    Reply(Value),
    Finish(Result<()>),
    Package(PathBuf),
    Show,
}
const BACKGROUND: (u8, u8, u8, u8) = (12, 14, 22, 255);
macro_rules! art {
    ($($name:literal),* $(,)?) => {
        &[$((concat!("/", $name), include_bytes!(concat!("../ui/", $name)))),*]
    };
}
const ART: &[(&str, &[u8])] = art![
    "liberty.webp",
    "previews/classic.jpg",
    "previews/driving.webp",
    "previews/gtaphone.webp",
    "previews/kcorner.jpg",
    "previews/map.jpg",
    "previews/options.jpg",
    "previews/original.jpg",
    "previews/stock.jpg",
    "previews/touch.jpg",
    "previews/vanilla.jpg",
    "previews/wanted.jpg",
    "previews/t-snow.webp",
    "previews/t-full.webp",
    "previews/t-dry.webp",
    "previews/t-custom.webp",
    "previews/t-radar0.webp",
    "previews/t-radar1.webp",
    "previews/t-hud0.webp",
    "previews/t-hud1.webp",
    "previews/t-modern0.webp",
    "previews/t-modern1.webp",
];
type Proxy = EventLoopProxy<Msg>;
fn send(p: &Proxy, v: Value) {
    let _ = p.send_event(Msg::Reply(v));
}
fn check(proxy: Proxy) {
    thread::spawn(move || match updates::check() {
        Ok(v) => send(&proxy, json!({"update":v})),
        Err(_) => send(&proxy, json!({"offline":true})),
    });
}
fn info(c: &Config) -> Value {
    let root = &c.root;
    let ver = if root.is_absolute() {
        game::version(root)
    } else {
        None
    };
    let ok = ver.as_deref() == Some(game::REQUIRED) && game::complete(root);
    json!({"config":c,"version":ver,"valid":ok,"steam":game::steam(root),"rtx":rtx::info(root),"status":install::status(root),"saved":install::settings(root),"graphics":settings::presets(root).unwrap_or_default(),"pack":install::pack(root),"current":updates::MOD,"free":if root.is_absolute(){game::free(root)/1000000000}else{0},"backups":backup::list(&c.backup_folder()),"backupFolder":c.backup_folder(),"discord":discord::available().then_some(!c.hide_discord),"archiveOk":c.archive.metadata().map(|m|m.len()==package::TOTAL).unwrap_or(false)})
}
/// Everything from an empty folder to a finished setup. The downloads come first and can be
/// paused. Nothing in the game changes before they are complete and checked.
fn setup(
    c: &Config,
    flags: plan::Flags,
    copy: bool,
    p: &Proxy,
    cancel: &AtomicBool,
) -> Result<()> {
    let progress = |pct: u32, label: &str| send(p, json!({"pct":pct,"label":label}));
    let root = &c.root;
    anyhow::ensure!(
        game::valid(root),
        "Locate your own GTA IV Complete Edition 1.2.0.59 first."
    );
    game::stopped()?;
    let wants_rtx = flags.get("renderer").is_some_and(|r| r == "rtx");
    let mut archive = c.archive.clone();
    if !archive.metadata().is_ok_and(|m| m.len() == package::TOTAL) {
        archive = package::place(root)?;
        package::download(&archive, &progress, cancel)?;
        let _ = p.send_event(Msg::Package(archive.clone()));
    }
    if wants_rtx {
        rtx::download(root, &progress, cancel)?;
    }
    send(p, json!({"pausable":false}));
    game::stopped()?;
    if copy {
        let places = backup::Places::find()?;
        if backup::anything(root, &places)? {
            backup::create(root, &places, &c.backup_folder(), "", &progress)
                .context("The backup did not finish, so nothing was changed.")?;
        }
    }
    if install::status(root) != "empty" {
        install::restore(root, &progress)?;
    }
    if wants_rtx {
        rtx::install(root, &progress, &AtomicBool::new(false))?;
    } else if rtx::ours(root) {
        rtx::remove(root, &progress)?;
    }
    install::install(root, &archive, flags, &progress)
}
fn app() -> Result<()> {
    let _ = rustls::crypto::ring::default_provider().install_default();
    let base = PathBuf::from(std::env::var_os("LOCALAPPDATA").context("Missing LocalAppData")?)
        .join("ProjectIV6");
    fs::create_dir_all(&base)?;
    let file = base.join("paths.json");
    let mut cfg: Config = fs::read(&file)
        .ok()
        .and_then(|b| serde_json::from_slice(&b).ok())
        .unwrap_or_default();
    if !cfg.root.is_absolute() || !cfg.root.join("GTAIV.exe").is_file() {
        cfg.root = game::discover().unwrap_or_default()
    }
    // A saved path can still lead to the ZIP of an earlier version.
    if !cfg.archive.metadata().is_ok_and(|m| m.len() == package::TOTAL) {
        let mut dirs = vec![std::env::current_exe()?.parent().unwrap().to_owned()];
        if let Some(u) = std::env::var_os("USERPROFILE") {
            dirs.push(PathBuf::from(u).join("Downloads"))
        }
        cfg.archive = dirs
            .iter()
            .filter_map(|p| fs::read_dir(p).ok())
            .flatten()
            .flatten()
            .map(|e| e.path())
            .find(|p| {
                p.extension().is_some_and(|e| e.eq_ignore_ascii_case("zip"))
                    && p.metadata().is_ok_and(|m| m.len() == package::TOTAL)
            })
            .unwrap_or_default();
    }
    let el = EventLoopBuilder::<Msg>::with_user_event().build();
    let proxy = el.create_proxy();
    let handler = proxy.clone();
    let window = WindowBuilder::new()
        .with_title("GTA4 - ProjectIV6")
        .with_window_icon(Icon::from_resource(1, None).ok())
        .with_inner_size(LogicalSize::new(1160., 755.))
        .with_min_inner_size(LogicalSize::new(800., 540.))
        // Shown once the page is ready. The same dark colour behind the page keeps
        // the edge from flashing while the window is resized.
        .with_visible(false)
        .with_theme(Some(Theme::Dark))
        .with_background_color(BACKGROUND)
        .build(&el)?;
    let html = include_str!("../ui/index.html")
        .replace("/*THEME*/", include_str!("../ui/style.css"))
        .replace("/*APP*/", include_str!("../ui/app.js"));
    let mut context = wry::WebContext::new(Some(base.join("WebView")));
    let web = WebViewBuilder::new_with_web_context(&mut context)
        .with_custom_protocol("iv6".into(), move |_, req| {
            let path = req.uri().path();
            let (mime, body): (&str, std::borrow::Cow<'static, [u8]>) = if path == "/index.html" {
                (
                    "text/html; charset=utf-8",
                    std::borrow::Cow::Owned(html.as_bytes().to_vec()),
                )
            } else if let Some((_, data)) = ART.iter().find(|(name, _)| *name == path) {
                let mime = if path.ends_with(".webp") {
                    "image/webp"
                } else {
                    "image/jpeg"
                };
                (mime, std::borrow::Cow::Borrowed(*data))
            } else {
                ("text/plain", std::borrow::Cow::Borrowed(&[]))
            };
            wry::http::Response::builder()
                .header("Content-Type", mime)
                .header("Cache-Control", "no-cache")
                .body(body)
                .unwrap()
        })
        .with_background_color(BACKGROUND)
        .with_url("iv6://localhost/index.html")
        .with_navigation_handler(|url| {
            matches!(
                url.as_str(),
                "http://iv6.localhost/index.html" | "iv6://localhost/index.html"
            )
        })
        .with_ipc_handler(move |r| {
            let _ = handler.send_event(Msg::Input(r.into_body()));
        })
        .build(&window)?;
    // Never leave the window hidden if the page is slow or a WebView2 fault stops it.
    let fallback = proxy.clone();
    thread::spawn(move || {
        thread::sleep(std::time::Duration::from_secs(3));
        let _ = fallback.send_event(Msg::Show);
    });
    let status = discord::Status::default();
    status.hidden.store(cfg.hide_discord, Ordering::Relaxed);
    discord::start(status.clone());
    let mut busy = false;
    let mut fresh: Option<String> = None;
    let mut cancel: Option<Arc<AtomicBool>> = None;
    let mut dispatch = move |e: Event<'_, Msg>, flow: &mut ControlFlow| {
        *flow = ControlFlow::Wait;
        let _keep_alive = (&window, &context);
        match e {
            Event::WindowEvent {
                event: WindowEvent::CloseRequested,
                ..
            } => {
                if !busy {
                    *flow = ControlFlow::Exit
                }
            }
            Event::UserEvent(Msg::Show) => window.set_visible(true),
            Event::UserEvent(Msg::Reply(v)) => {
                if v.get("download").is_some() || v.get("error").is_some() {
                    busy = false;
                }
                if let Some(path) = v["download"].as_str() {
                    fresh = Some(path.to_owned());
                }
                let _ = web.evaluate_script(&format!("receive({v})"));
            }
            Event::UserEvent(Msg::Finish(result)) => {
                busy = false;
                cancel = None;
                status.installing.store(false, Ordering::Relaxed);
                send(
                    &proxy,
                    json!({"done":result.is_ok(),"error":result.err().map(|e|format!("{e:#}")),"state":info(&cfg)}),
                );
            }
            Event::UserEvent(Msg::Package(path)) => {
                cfg.archive = path;
                let _ = fs::write(&file, serde_json::to_vec(&cfg).unwrap());
            }
            Event::UserEvent(Msg::Archive(result)) => {
                cancel = None;
                busy = false;
                match result {
                    Ok(path) => {
                        cfg.archive = path;
                        let _ = fs::write(&file, serde_json::to_vec(&cfg).unwrap());
                        send(&proxy, json!({"archiveDone":true,"state":info(&cfg)}));
                    }
                    Err(e) => send(
                        &proxy,
                        json!({"archiveDone":false,"error":format!("{e:#}")}),
                    ),
                }
            }
            Event::UserEvent(Msg::Input(s)) if busy => {
                if let Some(flag) = &cancel {
                    if serde_json::from_str::<Value>(&s).is_ok_and(|v| v["action"] == "pause") {
                        flag.store(true, Ordering::Relaxed)
                    }
                }
            }
            Event::UserEvent(Msg::Input(s)) if !busy => {
                let Ok(v) = serde_json::from_str::<Value>(&s) else {
                    return;
                };
                let action = v["action"].as_str().unwrap_or("");
                let mut handle = || -> Result<()> {
                    match action {
                        "init" => {
                            send(
                                &proxy,
                                json!({"state":info(&cfg),"groups":plan::choices(),"launcher":env!("CARGO_PKG_VERSION")}),
                            );
                            check(proxy.clone())
                        }
                        "shown" => window.set_visible(true),
                        "check" => check(proxy.clone()),
                        "download" => {
                            busy = true;
                            let p = proxy.clone();
                            thread::spawn(move || match updates::download() {
                                Ok(path) => send(&p, json!({"download":path})),
                                Err(e) => send(&p, json!({"error":format!("{e:#}")})),
                            });
                        }
                        "game" | "zip" | "rescan" | "refresh" | "backup-folder" => {
                            if action == "game" {
                                if let Some(path) = rfd::FileDialog::new()
                                    .set_parent(&window)
                                    .set_title("Choose the folder containing GTAIV.exe")
                                    .pick_folder()
                                {
                                    cfg.root = game::normalize(path)
                                }
                            }
                            if action == "zip" {
                                if let Some(path) = rfd::FileDialog::new()
                                    .set_parent(&window)
                                    .add_filter("Project IV6 1.6 ZIP", &["zip"])
                                    .pick_file()
                                {
                                    cfg.archive = path
                                }
                            }
                            if action == "backup-folder" {
                                if let Some(path) = rfd::FileDialog::new()
                                    .set_parent(&window)
                                    .set_title("Choose where backups are kept")
                                    .pick_folder()
                                {
                                    cfg.backups = path
                                }
                            }
                            if action == "rescan" {
                                if let Some(p) = game::discover() {
                                    if game::valid(&p) || !game::valid(&cfg.root) {
                                        cfg.root = p
                                    }
                                }
                            }
                            if action != "refresh" {
                                fs::write(&file, serde_json::to_vec(&cfg)?)?
                            }
                            send(&proxy, json!({"state":info(&cfg)}));
                        }
                        "backup-open" => {
                            let folder = cfg.backup_folder();
                            fs::create_dir_all(&folder)?;
                            game::open(&folder.to_string_lossy())?
                        }
                        "backup" | "backup-restore" => {
                            let p = proxy.clone();
                            let c = cfg.clone();
                            let text = |key: &str| v[key].as_str().unwrap_or("").to_owned();
                            let (name, part) = (text("name"), text("part"));
                            let again = action == "backup-restore";
                            busy = true;
                            thread::spawn(move || {
                                let progress = |pct: u32, label: &str| {
                                    send(&p, json!({"pct":pct,"label":label}))
                                };
                                let folder = c.backup_folder();
                                let res = backup::Places::find().and_then(|places| {
                                    if again {
                                        backup::restore(
                                            &c.root, &places, &folder, &name, &part, &progress,
                                        )
                                    } else {
                                        backup::create(&c.root, &places, &folder, "", &progress)
                                            .map(|_| ())
                                    }
                                });
                                let _ = p.send_event(Msg::Finish(res));
                            });
                        }
                        "play" => game::play(&cfg.root)?,
                        "repair" => {
                            game::repair(&cfg.root)?;
                            send(&proxy, json!({"repairStarted":true}));
                        }
                        "package" => {
                            let dest = rfd::FileDialog::new()
                                .set_parent(&window)
                                .set_title("Save the Project IV6 package")
                                .add_filter("ZIP", &["zip"])
                                .set_file_name(package::NAME)
                                .save_file();
                            if let Some(dest) = dest {
                                busy = true;
                                let stop = Arc::new(AtomicBool::new(false));
                                cancel = Some(stop.clone());
                                let p = proxy.clone();
                                send(&p, json!({"beginDownload":true}));
                                thread::spawn(move || {
                                    let res = package::download(
                                        &dest,
                                        &|pct, label| send(&p, json!({"pct":pct,"label":label})),
                                        &stop,
                                    );
                                    let _ = p.send_event(Msg::Archive(res.map(|_| dest)));
                                });
                            }
                        }
                        "options" => send(&proxy, json!({"options":settings::list(&cfg.root)?,"presets":settings::presets(&cfg.root)?})),
                        "graphics" => {
                            let index = v["preset"].as_u64().and_then(|n| n.try_into().ok()).context("Choose a preset")?;
                            settings::use_preset(&cfg.root, index)?;
                            send(&proxy, json!({"options":settings::list(&cfg.root)?,"presets":settings::presets(&cfg.root)?,"applied":index}));
                        }
                        "toggle" => {
                            let id = v["id"].as_str().context("Choose a setting")?;
                            let value = match &v["on"] {
                                serde_json::Value::Bool(on) => *on as u8,
                                n => n.as_u64().and_then(|n| n.try_into().ok()).context("Invalid value")?,
                            };
                            settings::set(&cfg.root, id, value)?;
                            send(&proxy, json!({"changed":id,"value":value,"presets":settings::presets(&cfg.root)?}));
                        }

                        "presence" => {
                            cfg.hide_discord = v["on"] != true;
                            status.hidden.store(cfg.hide_discord, Ordering::Relaxed);
                            fs::write(&file, serde_json::to_vec(&cfg)?)?;
                            send(&proxy, json!({"state":info(&cfg)}));
                        }
                        "discord" => game::open("https://discord.gg/k7EHzCDRvQ")?,
                        "github" => game::open("https://github.com/itsdeeezy/GTA4-ProjectIV6")?,
                        "releases" => game::open(
                            "https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/latest",
                        )?,
                        "support" => {
                            game::open("https://github.com/itsdeeezy/GTA4-ProjectIV6/issues")?
                        }
                        "rtx" => {
                            game::open("https://github.com/xoxor4d/gta4-rtx/releases/tag/v1.8.0")?
                        }
                        "install" => {
                            let flags: plan::Flags = serde_json::from_value(v["flags"].clone())?;
                            let p = proxy.clone();
                            let c = cfg.clone();
                            let copy = v["backup"] == true;
                            let stop = Arc::new(AtomicBool::new(false));
                            cancel = Some(stop.clone());
                            busy = true;
                            status.installing.store(true, Ordering::Relaxed);
                            thread::spawn(move || {
                                let res = setup(&c, flags, copy, &p, &stop);
                                let _ = p.send_event(Msg::Finish(res));
                            });
                        }
                        "restore" | "rtx-install" | "rtx-remove" => {
                            let p = proxy.clone();
                            let c = cfg.clone();
                            let what = action.to_owned();
                            let stop = Arc::new(AtomicBool::new(false));
                            cancel = (what == "rtx-install").then(|| stop.clone());
                            busy = true;
                            thread::spawn(move || {
                                let progress = |pct: u32, label: &str| {
                                    send(&p, json!({"pct":pct,"label":label}))
                                };
                                let res = match what.as_str() {
                                    "restore" => install::restore(&c.root, &progress),
                                    "rtx-remove" => rtx::remove(&c.root, &progress),
                                    _ => rtx::install(&c.root, &progress, &stop),
                                };
                                let _ = p.send_event(Msg::Finish(res));
                            });
                        }
                        "relaunch" => {
                            // Only the file the updater has just downloaded and verified.
                            if let Some(path) = &fresh {
                                std::process::Command::new(path).spawn()?;
                                *flow = ControlFlow::Exit;
                            }
                        }
                        _ => {}
                    }
                    Ok(())
                };

                if let Err(e) = handle() {
                    send(&proxy, json!({"error":format!("{e:#}")}));
                }
            }
            _ => {}
        }
    };
    el.run(move |e, _, flow| dispatch(e, flow));
}
fn main() {
    if let Err(e) = app() {
        rfd::MessageDialog::new()
            .set_title("Project IV6")
            .set_description(format!(
                "{e:#}\nCheck that Microsoft Edge WebView2 Runtime is installed."
            ))
            .show();
    }
}
#[test]
#[ignore]
fn live_stable_check() {
    let _ = rustls::crypto::ring::default_provider().install_default();
    let r = updates::check().unwrap();
    println!(
        "Latest {} launcher {} newer={}",
        r["tag"], r["launcher"], r["newer"]
    );
}
