#![windows_subsystem = "windows"]
mod game;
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
    window::{Icon, WindowBuilder},
};
use wry::WebViewBuilder;
#[derive(Serialize, Deserialize, Default, Clone)]
struct Config {
    root: PathBuf,
    archive: PathBuf,
}
enum Msg {
    Input(String),
    Archive(Result<PathBuf>),
    Reply(Value),
    Finish(Result<()>),
}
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
    json!({"config":c,"version":ver,"valid":ok,"steam":game::steam(root),"status":install::status(root),"saved":install::settings(root),"free":if root.is_absolute(){game::free(root)/1000000000}else{0},"archiveOk":c.archive.metadata().map(|m|m.len()==5749538941).unwrap_or(false)})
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
    if !cfg.archive.is_file() {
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
                    && p.metadata().is_ok_and(|m| m.len() == 5749538941)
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
        .build(&el)?;
    let html = include_str!("../ui/index.html")
        .replace("/*THEME*/", include_str!("../ui/style.css"))
        .replace("/*APP*/", include_str!("../ui/app.js"));
    let mut context = wry::WebContext::new(Some(base.join("WebView")));
    let web = WebViewBuilder::new_with_web_context(&mut context)
        .with_custom_protocol("iv6".into(), move |_, req| {
            let (mime, body): (&str, std::borrow::Cow<'static, [u8]>) = match req.uri().path() {
                "/index.html" => (
                    "text/html; charset=utf-8",
                    std::borrow::Cow::Owned(html.as_bytes().to_vec()),
                ),
                "/liberty.png" => (
                    "image/png",
                    std::borrow::Cow::Borrowed(include_bytes!("../ui/liberty.png")),
                ),
                "/previews/classic.jpg" => (
                    "image/jpeg",
                    std::borrow::Cow::Borrowed(include_bytes!("../ui/previews/classic.jpg")),
                ),
                "/previews/driving.jpg" => (
                    "image/jpeg",
                    std::borrow::Cow::Borrowed(include_bytes!("../ui/previews/driving.jpg")),
                ),
                "/previews/gtaphone.jpg" => (
                    "image/jpeg",
                    std::borrow::Cow::Borrowed(include_bytes!("../ui/previews/gtaphone.jpg")),
                ),
                "/previews/kcorner.jpg" => (
                    "image/jpeg",
                    std::borrow::Cow::Borrowed(include_bytes!("../ui/previews/kcorner.jpg")),
                ),
                "/previews/map.jpg" => (
                    "image/jpeg",
                    std::borrow::Cow::Borrowed(include_bytes!("../ui/previews/map.jpg")),
                ),
                "/previews/options.jpg" => (
                    "image/jpeg",
                    std::borrow::Cow::Borrowed(include_bytes!("../ui/previews/options.jpg")),
                ),
                "/previews/original.jpg" => (
                    "image/jpeg",
                    std::borrow::Cow::Borrowed(include_bytes!("../ui/previews/original.jpg")),
                ),
                "/previews/stock.jpg" => (
                    "image/jpeg",
                    std::borrow::Cow::Borrowed(include_bytes!("../ui/previews/stock.jpg")),
                ),
                "/previews/touch.jpg" => (
                    "image/jpeg",
                    std::borrow::Cow::Borrowed(include_bytes!("../ui/previews/touch.jpg")),
                ),
                "/previews/vanilla.jpg" => (
                    "image/jpeg",
                    std::borrow::Cow::Borrowed(include_bytes!("../ui/previews/vanilla.jpg")),
                ),
                "/previews/wanted.jpg" => (
                    "image/jpeg",
                    std::borrow::Cow::Borrowed(include_bytes!("../ui/previews/wanted.jpg")),
                ),
                _ => ("text/plain", std::borrow::Cow::Borrowed(&[])),
            };
            wry::http::Response::builder()
                .header("Content-Type", mime)
                .body(body)
                .unwrap()
        })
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
    let mut busy = false;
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
            Event::UserEvent(Msg::Reply(v)) => {
                if v.get("download").is_some() || v.get("error").is_some() {
                    busy = false;
                }
                let _ = web.evaluate_script(&format!("receive({v})"));
            }
            Event::UserEvent(Msg::Finish(result)) => {
                busy = false;
                send(
                    &proxy,
                    json!({"done":result.is_ok(),"error":result.err().map(|e|format!("{e:#}")),"state":info(&cfg)}),
                );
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
                        "check" => check(proxy.clone()),
                        "download" => {
                            busy = true;
                            let p = proxy.clone();
                            thread::spawn(move || match updates::download() {
                                Ok(path) => send(&p, json!({"download":path})),
                                Err(e) => send(&p, json!({"error":format!("{e:#}")})),
                            });
                        }
                        "game" | "zip" | "rescan" | "refresh" => {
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
                                    .add_filter("Project IV6 1.5 ZIP", &["zip"])
                                    .pick_file()
                                {
                                    cfg.archive = path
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
                        "play" => game::play(&cfg.root)?,
                        "repair" => {
                            game::repair(&cfg.root)?;
                            send(&proxy, json!({"repairStarted":true}));
                        }
                        "package" | "quickzip" => {
                            let dest = if action == "quickzip" {
                                Some(std::env::current_exe()?.with_file_name("Project IV6 1.5.zip"))
                            } else {
                                rfd::FileDialog::new()
                                    .set_parent(&window)
                                    .set_title("Save the Project IV6 package")
                                    .add_filter("ZIP", &["zip"])
                                    .set_file_name("Project IV6 1.5.zip")
                                    .save_file()
                            };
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
                        "options" => send(&proxy, json!({"options":settings::list(&cfg.root)?})),
                        "toggle" => {
                            let id = v["id"].as_str().context("Choose a setting")?;
                            let on = v["on"].as_bool().context("Invalid value")?;
                            settings::set(&cfg.root, id, on)?;
                            send(&proxy, json!({"changed":id,"on":on}));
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
                        "install" | "restore" => {
                            let flags: plan::Flags = serde_json::from_value(v["flags"].clone())?;
                            let p = proxy.clone();
                            let c = cfg.clone();
                            let remove = action == "restore";
                            busy = true;
                            thread::spawn(move || {
                                let progress = |pct: u32, label: &str| {
                                    send(&p, json!({"pct":pct,"label":label}))
                                };
                                let res = if remove {
                                    install::restore(&c.root, &progress)
                                } else {
                                    install::install(&c.root, &c.archive, flags, &progress)
                                };
                                let _ = p.send_event(Msg::Finish(res));
                            });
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
