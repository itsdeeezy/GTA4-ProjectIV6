//! Resolve the official, embedded 1.6 installer rules. No instructions come from a network response.
use anyhow::{ensure, Result};
use roxmltree::Node;
use serde_json::{json, Value};
use std::collections::BTreeMap;
pub type Flags = BTreeMap<String, String>;
pub type Plan = BTreeMap<String, String>;
const XML: &str = include_str!("ModuleConfig.xml");
fn attr<'a>(n: Node<'a, '_>, key: &str) -> &'a str {
    n.attribute(key).unwrap()
}
fn applies(n: Node, f: &Flags) -> bool {
    if n.has_tag_name("flagDependency") {
        return f.get(attr(n, "flag")).map(String::as_str) == Some(attr(n, "value"));
    }
    let mut kids = n.children().filter(Node::is_element);
    if n.attribute("operator") == Some("Or") {
        kids.any(|v| applies(v, f))
    } else {
        kids.all(|v| applies(v, f))
    }
}
pub fn choices() -> Value {
    let d = roxmltree::Document::parse(XML).unwrap();
    let mut groups = vec![];
    for g in d.descendants().filter(|n| n.has_tag_name("group")) {
        let mut options = vec![];
        for p in g.descendants().filter(|n| n.has_tag_name("plugin")) {
            let get = |tag: &str| p.descendants().find(|n| n.has_tag_name(tag)).unwrap();
            let f = get("flag");
            options.push(json!({"name":attr(p,"name"),"key":attr(f,"name"),"value":f.text().unwrap(),"default":attr(get("type"),"name")=="Recommended","desc":get("description").text().unwrap()}));
        }
        groups.push(
            json!({"title":attr(g,"name"),"many":attr(g,"type")=="SelectAny","options":options}),
        );
    }
    json!(groups)
}
pub fn plan(input: &Flags) -> Result<Plan> {
    let d = roxmltree::Document::parse(XML)?;
    let mut f = Flags::new();
    for step in d.descendants().filter(|n| n.has_tag_name("installStep")) {
        if step
            .children()
            .any(|n| n.has_tag_name("visible") && !applies(n, &f))
        {
            continue;
        }
        for g in step.descendants().filter(|n| n.has_tag_name("group")) {
            let mut selected = 0;
            for flag in g.descendants().filter(|n| n.has_tag_name("flag")) {
                let key = attr(flag, "name");
                if input.get(key).map(String::as_str) == flag.text() {
                    selected += 1;
                    f.insert(key.into(), flag.text().unwrap().into());
                }
            }
            ensure!(
                attr(g, "type") == "SelectAny" || selected == 1,
                "Choose a value for {}.",
                attr(g, "name")
            );
        }
    }
    let mut files = Plan::new();
    for p in d.descendants().filter(|n| n.has_tag_name("pattern")) {
        if !applies(
            p.children()
                .find(|n| n.has_tag_name("dependencies"))
                .unwrap(),
            &f,
        ) {
            continue;
        }
        for file in p.descendants().filter(|n| n.has_tag_name("file")) {
            let dst = attr(file, "destination").replace('\\', "/");
            ensure!(
                dst.split('/')
                    .all(|s| !s.is_empty() && s != ".." && s != "." && !s.contains(':')),
                "Unsafe path"
            );
            files.insert(dst, attr(file, "source").replace('\\', "/"));
        }
    }
    ensure!(
        files.contains_key("VIMinimap.asi") && files.len() > 100,
        "Incomplete package plan"
    );
    // Keep earlier Snow Only receipts restorable. Only new independent
    // installations omit the minimap script.
    if input.get("snow").is_some_and(|v| v == "1")
        && input.get("independent").is_some_and(|v| v == "1")
    {
        files.remove("scripts/VIMinimap.net.dll");
    }
    // 1.5 had none of these. Its receipts lack this flag and keep the file list
    // they were installed with, so they stay restorable.
    if !crate::fsr::enabled(input) {
        for dst in crate::fsr::FILES {
            files.remove(dst);
        }
    }
    Ok(files)
}
#[cfg(test)]
pub fn defaults() -> Flags {
    let mut f = Flags::new();
    for g in choices().as_array().unwrap() {
        for o in g["options"].as_array().unwrap() {
            if o["default"] == true {
                f.insert(
                    o["key"].as_str().unwrap().into(),
                    o["value"].as_str().unwrap().into(),
                );
            }
        }
    }
    f
}
#[test]
fn official_presets() {
    for gfx in ["standard", "rtx"] {
        let mut f = defaults();
        f.insert("renderer".into(), gfx.into());
        let full = plan(&f).unwrap();
        f.insert("profile".into(), "custom".into());
        let custom = plan(&f).unwrap();
        assert!(full.contains_key("update/IV6Garage/IV/iv6fleet.img"));
        assert_eq!(full.len(), custom.len());
        assert!(full == custom);
        assert_eq!(custom.contains_key("d3d9.dll"), gfx == "rtx");
        f.insert("modern".into(), "0".into());
        f.remove("Gunplay");
        f.remove("Fleet");
        let reduced = plan(&f).unwrap();
        assert!(!reduced.keys().any(|k| k.ends_with("iFruitOS.net.dll")
            || k.ends_with("Gunplay.net.dll")
            || k.starts_with("update/IV6Garage/IV/")));
        assert!(reduced.len() < full.len());
    }
}
