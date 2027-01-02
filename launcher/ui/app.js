"use strict";
const $ = (id) => document.getElementById(id);
const svg = {
  zoom: "M16 16l5 5M18 10a8 8 0 1 1-16 0 8 8 0 1 1 16 0M10 6v8M6 10h8",
  discord:
    "M5.2 4.6Q7.3 3.5 9.5 3L10.2 4.5Q12 4.3 13.8 4.5L14.5 3Q16.7 3.5 18.8 4.6C21.4 8.2 22.4 12.4 22 16.9Q19.5 18.9 16.5 19.7L15.2 17.6L17.4 16.5L16.9 16Q12 18.3 7.1 16L6.6 16.5L8.8 17.6L7.5 19.7Q4.5 18.9 2 16.9C1.6 12.4 2.6 8.2 5.2 4.6ZM8.7 9.5a1.9 2.3 0 1 0 .01 0ZM15.3 9.5a1.9 2.3 0 1 0 .01 0Z",
  settings: "M3 5h18v14H3zM7 9h10M7 13h6",
  home: "M3 10 12 3 21 10V21H15V14H9V21H3Z",
  setup: "M3 5h18v12H3zM8 21h8m-4-4v4",
  features: "M3 7h4m4 0h10M3 17h10m4 0h4M7 5h4v4H7zM13 15h4v4h-4z",
  updates: "M20 9a8 8 0 0 0-14-3L3 9m0-5v5h5M4 15a8 8 0 0 0 14 3l3-3m0 5v-5h-5",
  help: "M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0M9 9a3 3 0 1 1 4 3q-1 0-1 2m0 3v.1",
  github:
    "M6 8v8M18 8c0 6-10 3-10 8M9 5a3 3 0 1 1-6 0 3 3 0 1 1 6 0M21 5a3 3 0 1 1-6 0 3 3 0 1 1 6 0M9 19a3 3 0 1 1-6 0 3 3 0 1 1 6 0",
  backup: "M4 3h13l4 4v14H3V4zM7 3v6h9V3M7 21v-7h10v7",
  box: "M12 2 22 7 12 12 2 7zM2 7v10l10 5 10-5V7M12 12v10M7 4.5l10 5",
  link: "M14 4h6v6M20 4 10 14M10 5H4v15h15v-6",
  folder: "M2 6V4h7l3 3h10v13H2zM2 10h20",
  next: "M5 12h14m-6-6 6 6-6 6",
  play: "M6 3 21 12 6 21Z",
  get: "M12 3v12m-5-5 5 5 5-5M4 16v5h16v-5",
  check: "M4 12l5 5L20 6",
  game: "M5 7q-2 0-3 10 0 4 5-1h10q5 5 5 1-1-10-3-10zM6 11h4m-2-2v4m7-2v.1m3 1v.1",
  clock: "M3 11a9 9 0 1 0 2-5L3 9m0-5v5h5m4-2v5l3 2",
};
const icon = (k) =>
  '<svg aria-hidden="true" viewBox="0 0 24 24"><path d="' +
  svg[k] +
  '"/></svg>';
const esc = (x) =>
  String(x ?? "")
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;");
const button = (id, label, style = "", ico = "") =>
  '<button type="button" class="' +
  style +
  '" data-action="' +
  id +
  '">' +
  (ico ? icon(ico) : "") +
  label +
  "</button>";
const small = (a, t, k) => button(a, t, "small soft", k);
const badge = (t, ok) =>
  '<span class="badge ' + (ok ? "ok" : "") + '">' + esc(t) + "</span>";
const tile = (k, cl = "") =>
  '<span class="icon ' + cl + '">' + icon(k) + "</span>";
const post = (action) =>
  window.ipc.postMessage(JSON.stringify({ action, flags }));
const pages = {
  home: "Home",
  setup: "Game setup",
  features: "Features",
  settings: "Mod settings",
  backup: "Backups",
  updates: "Updates",
  help: "Help & repair",
};
let page = "home",
  state,
  groups,
  flags = {},
  launcher = "",
  up,
  offline = false,
  tab = 0,
  tweaks = [],
  filter = "",
  search = "",
  busy = false,
  timer,
  repairTimer,
  chosen,
  shown = false,
  downloading = false;
// Updates a part of the page without rebuilding it. Pictures, focus, scroll position
// and running animations stay, only what differs is touched.
function morph(box, html) {
  const fresh = document.createElement("template");
  fresh.innerHTML = html;
  (function walk(a, b) {
    const old = [...a.childNodes];
    const now = [...b.childNodes];
    now.forEach((n, i) => {
      const o = old[i];
      if (!o) return a.append(n);
      if (o.nodeName !== n.nodeName) return o.replaceWith(n);
      if (o.nodeType !== 1) {
        if (o.data !== n.data) o.data = n.data;
        return;
      }
      for (const { name } of [...o.attributes])
        if (!n.hasAttribute(name)) o.removeAttribute(name);
      for (const { name, value } of n.attributes)
        if (o.getAttribute(name) !== value) o.setAttribute(name, value);
      if (o.type === "checkbox") o.checked = n.hasAttribute("checked");
      if ("disabled" in o) o.disabled = n.hasAttribute("disabled");
      if (!o.isEqualNode(n)) walk(o, n);
      if (o.nodeName === "SELECT") o.value = n.value;
    });
    old.slice(now.length).forEach((o) => o.remove());
  })(box, fresh.content);
}
function shortVersion(v) {
  return String(v).replace(/^(\d+\.\d+)\.0$/, "$1");
}
function toast(text) {
  clearTimeout(timer);
  $("toast").textContent = text;
  $("toast").style.display = "block";
  timer = setTimeout(() => ($("toast").style.display = "none"), 4800);
}
function defaults() {
  flags = {};
  groups.forEach((g) =>
    g.options.forEach((o) => {
      if (o.default) flags[o.key] = o.value;
    }),
  );
  flags.winter = "1";
}
function receive(v) {
  if ("presets" in v && state) state.graphics = v.presets;
  if (v.options) {
    tweaks = v.options;
    if (v.applied != null) toast(v.presets.names[v.applied] + " saved · Applies on next launch");
    draw();
    return;
  }
  if (v.changed) {
    let opt = tweaks.find((o) => o.id === v.changed);
    if (opt) {
      opt.value = v.value;
      opt.on = v.value > 0;
    }
    toast("Saved · Applies on next launch");
    draw();
    return;
  }
  if (v.pausable === false) {
    $("pausing")?.remove();
    return;
  }
  if (v.beginDownload) {
    busy = true;
    $("modal").innerHTML =
      '<h2>Downloading Project IV6</h2><progress id="meter" max="100" value="0"></progress><p id="progress">Connecting to GitHub…</p><small>To resume later, start the download again with the same name and folder.</small><div class="row">' +
      button("pause", "Pause download", "soft") +
      "</div>";
    $("modal").showModal();
    return;
  }
  if (v.archiveDone !== undefined) {
    busy = false;
    $("modal").close();
    if (v.archiveDone) {
      toast("Package verified. Choose your features.");
      page = "features";
    }
  }

  if (v.groups) {
    groups = v.groups;
    launcher = v.launcher;
    defaults();
    if (v.state.saved)
      flags =
        v.state.saved.snow === "1"
          ? { ...flags, renderer: v.state.saved.renderer, profile: "snow" }
          : { ...flags, winter: "1", ...v.state.saved };
  }
  if (v.state) state = v.state;
  if (v.offline || v.update) {
    up = v.update;
    offline = !!v.offline;
  }
  if (v.pct !== undefined && $("meter")) {
    $("meter").value = v.pct;
    $("progress").textContent = v.label + " · " + v.pct + "%";
    return;
  }
  if (v.done !== undefined) {
    busy = false;
    $("modal").close();
    if (v.done) {
      toast($("progress").textContent.replace(" · 100%", ""));
      if (page !== "backup") page = "home";
    }
  }
  if (v.error) {
    downloading = false;
    busy = false;
    dialog(
      v.error.startsWith("Download paused")
        ? "Download paused"
        : "Something needs attention",
      esc(v.error),
    );
  }
  if (v.download) {
    busy = false;
    downloading = false;
    dialog(
      "The new launcher is ready",
      "Downloaded from GitHub and checked. Your settings stay as they are.<br><br><small>" +
        esc(v.download) +
        "</small>",
      "relaunch",
      "Open it now",
    );
  }
  if (v.repairStarted) {
    clearInterval(repairTimer);
    repairTimer = setInterval(() => {
      if (!busy) post("refresh");
    }, 7000);
    setTimeout(() => clearInterval(repairTimer), 900000);
    toast("Complete verification in your game client.");
  }
  if (v.state && state?.valid && repairTimer) {
    clearInterval(repairTimer);
    repairTimer = null;
    toast("Compatible game found. You can continue.");
  }
  if (state) draw();
}
function dialog(title, body, action, label) {
  let d = $("modal");
  d.innerHTML =
    "<h2>" +
    esc(title) +
    "</h2><p>" +
    body +
    '</p><div class="row">' +
    button("close", action ? "Cancel" : "Got it", "soft") +
    (action ? button(action, label, "primary") : "") +
    "</div>";
  if (!d.open) d.showModal();
}
function go(p) {
  if (p === "settings" && state.status === "installed") {
    tweaks = [];
    post("options");
  }
  page = p;
  $("view").innerHTML = "";
  draw();
}
function strip(k, title, hint, cta, cl = "") {
  return (
    '<div class="strip">' +
    tile(k, cl) +
    '<div class="grow"><h3>' +
    title +
    "</h3><small>" +
    hint +
    "</small></div>" +
    cta +
    "</div>"
  );
}
const RTX_SIZE = "3.5 GB";
function rtxCard(valid, status) {
  const r = state.rtx;
  const pc = !r.card
    ? "No NVIDIA card found. RTX Remix needs an NVIDIA RTX card."
    : !r.rtx
      ? esc(r.card) + " has no RTX. Standard is the better choice for it."
      : r.driverOk
        ? esc(r.card) + " · driver " + r.driver
        : esc(r.card) + " · driver " + r.driver + " is too old. Update to 616.92 or newer first.";
  const warn = r.rtx && r.driverOk ? "" : " p";
  if (r.ready)
    return strip("check", "RTX Remix is installed", pc, badge("✓  READY", true), "ok");
  return strip(
    "get",
    "RTX Remix is set up for you",
    pc +
      "<br>Comes with your IV6 install, or on its own now. " +
      RTX_SIZE +
      " from the official GitHub of xoxor4d.",
    valid && status === "empty"
      ? button("rtx-install", "Install now", "small pink", "get")
      : small("rtx", "About", "link"),
    warn,
  );
}
function draw() {
  const active = document.activeElement?.id;
  const cursor = active === "search" ? $("search").selectionStart : null;
  const { valid, version, status, config, archiveOk, free, steam } = state;
  const managed = status === "installed",
    external = status === "external",
    restore = managed || status === "interrupted" || status === "staging",
    ready = valid && archiveOk && status === "empty";
  const old = managed && state.pack !== state.current;
  const gameText = valid
    ? "Complete Edition · " + esc(version)
    : version
      ? "Detected " + esc(version) + " · Repair needed"
      : "Requires Complete Edition 1.2.0.59";
  const pickGame = small(
    "game",
    config.root ? "Change folder" : "Locate game",
    "folder",
  );
  const next =
    managed && valid
      ? old
        ? ["review", "Update to 1.6", "updates"]
        : ["play", "Play GTA IV", "play"]
      : restore
        ? ["help", "Manage IV6", "features"]
        : external && valid
          ? ["play", "Play GTA IV", "play"]
          : ready
            ? ["review", "Install IV6", "get"]
            : valid && !archiveOk && status === "empty"
              ? ["features", "Get started", "next"]
              : ["setup", "Set up IV6", "next"];
  const updateText = up
    ? up.newer || old
      ? "Update available"
      : "Up to date"
    : offline
      ? "Check for updates"
      : "Checking for updates";
  const rail =
    '<div class="logo"><span>PROJECT</span>IV<b>6</b></div><div class="section">Launcher</div>' +
    Object.entries(pages)
      .map(([k, t]) =>
        button(
          k,
          t + (k === "updates" && up?.newer ? '<i class="dot hot"></i>' : ""),
          page === k ? "active" : "",
          k,
        ),
      )
      .join("") +
    '<div class="push"></div><div class="section">Community</div>' +
    button("discord", "Discord", "discord", "discord") +
    button("releases", "Releases", "", "box") +
    button("github", "GitHub", "", "github") +
    '<div class="bottom">Launcher ' +
    esc(shortVersion(launcher)) +
    " &nbsp; · &nbsp; x64</div>";
  morph($("rail"), rail);
  let h =
    '<div class="enter"><div class="top between"><h2>' +
    pages[page] +
    "</h2>" +
    button("updates", updateText, "small", "updates") +
    "</div>";
  const warning = external
    ? '<div class="notice">Existing IV6 files found. Remove the old version with its original installer or mod manager before installing here. This launcher leaves those files alone.</div>'
    : status === "staging"
      ? '<div class="notice">Setup stopped while unpacking. Your game files were not changed. Open Help & repair and select Restore to clear it, then install again.</div>'
      : restore
        ? '<div class="notice">Your setup was interrupted. Open Help & repair and select Restore, or install again to finish it.</div>'
        : "";
  const gameCard =
    '<div class="card"><div class="row">' +
    tile("game", valid ? "ok" : "") +
    '<div class="grow"><h3>Grand Theft Auto IV</h3><small>' +
    gameText +
    '</small></div></div><div class="clip path" title="' +
    esc(config.root) +
    '">' +
    esc(config.root || "Steam or Rockstar Games Launcher") +
    '</div><div class="actions">' +
    (valid
      ? badge("✓  DETECTED", true)
      : small("rescan", "Auto-find", "updates")) +
    pickGame +
    "</div></div>";
  const zipCard =
    '<div class="card"><div class="row">' +
    tile("box", "p") +
    '<div class="grow"><h3>Project IV6 1.6</h3><small>' +
    (managed
      ? (old
          ? "Version " + esc(state.pack.replace(/\.0$/, "")) + " installed · "
          : state.saved?.snow === "1"
            ? "Snow Only · "
            : "Installed · ") +
        (state.saved?.renderer === "rtx" ? "RTX Remix" : "Standard")
      : external
        ? "Existing installation"
        : archiveOk
          ? "Archive found · Verified on install"
          : "Full package · 5.40 GiB") +
    '</small></div></div><div class="clip path" title="' +
    esc(config.archive) +
    '">' +
    esc(config.archive || "Download directly from GitHub") +
    '</div><div class="actions">' +
    (managed
      ? old
        ? badge("UPDATE READY")
        : badge("✓  INSTALLED", true)
      : archiveOk
        ? badge("ZIP READY", true)
        : button("package", "Download", "small pink", "get")) +
    small("zip", archiveOk ? "Change ZIP" : "Select ZIP", "folder") +
    "</div></div>";
  const cards = '<div class="grid">' + gameCard + zipCard + "</div>";
  const repair = button("fix", "Fix game version", "soft", "updates");
  if (page === "home") {
    h +=
      '<div class="hero">' +
      $("art").innerHTML +
      '<div><div class="eyebrow">Winter edition &nbsp; / &nbsp; 1.6</div><h1>Project IV<span class="pink">6</span></h1><p>Grand Theft Auto IV  ·  Complete Edition</p><div class="row">' +
      button(next[0], next[1], "primary", next[2]) +
      (managed
        ? old
          ? button("play", "Play GTA IV", "soft", "play")
          : button("settings", "Graphics and settings", "soft", "features")
        : button("customize", "Customize", "soft", "features")) +
      "</div></div></div>";
    if (managed && !old && state.graphics)
      h += strip(
        "setup",
        "Graphics · " + esc(state.graphics.names[state.graphics.current] || "Custom"),
        "Five presets from most fps to best picture, and every feature on its own.".replace("Five", state.graphics.names.length > 4 ? "Five" : "Four"),
        small("settings", "Change", "features"),
        "p",
      );
    h +=
      '<div class="title between">Your installation <small>' +
      (valid ? free + " GB free" : "Windows 10 / 11") +
      "</small></div>" +
      cards;
    h += !valid && config.root
        ? strip(
            "updates",
            "Check your game version",
            "IV6 needs Complete Edition 1.2.0.59.",
            repair,
          )
        : warning && !managed
          ? warning
          : strip(
              "backup",
              "Back up your saves and mods",
              lastBackup(),
              small("backup-now", "Back up now", "backup"),
              "ok",
            );
  } else if (page === "setup") {
    h +=
      '<div class="text">Choose your own copy of GTA IV, then download IV6 here or select an existing full 1.6 ZIP. The base game is never included.</div>' +
      cards +
      warning;
    if (!valid && config.root)
      h += strip(
        "updates",
        "Version or files need attention",
        "IV6 requires GTA IV Complete Edition 1.2.0.59.",
        repair,
      );
    h +=
      '<div class="title">Graphics</div><div class="grid">' +
      choice(
        "renderer",
        "standard",
        "Standard",
        "DirectX 12 and Vulkan 1.3 · Includes IV6 Fix, script hooks, the 64-bit renderer and optional AMD FSR with frame generation.",
      ) +
      choice(
        "renderer",
        "rtx",
        "RTX Remix",
        "Path tracing for NVIDIA RTX cards. The launcher downloads and sets up gta4-rtx 1.8.0 by xoxor4d.",
      ) +
      "</div>";
    if (flags.renderer === "rtx") h += rtxCard(valid, status);
    h +=
      '<div class="actions"><small>' +
      (valid
        ? free + " GB available · Allow 8 GB for IV6"
        : "Select the folder that contains GTAIV.exe.") +
      "</small>" +
      button("features", "Choose features", "primary", "next") +
      "</div>";
  } else if (page === "features") {
    h +=
      '<div class="grid presets">' +
      [
        ["full", "Recommended", "Everything, with the snow."],
        ["dry", "No Snow", "Everything except the snow."],
        ["snow", "Snow Only", "Just the snow. GTA IV's own map, HUD and phone."],
        ["custom", "Custom", "Pick each feature yourself."],
      ]
        .map(([v, title, desc]) =>
          tileButton(
            "pick:profile:" + v,
            preset() === v,
            '<span class="still">' + shot("t-" + v + ".webp", "") + "</span>",
            title,
            desc,
          ),
        )
        .join("") +
      "</div>";
    if (flags.profile === "custom") {
      const cats = [
        "Interface",
        "Phone",
        "City & cars",
        "Character",
        "Settings",
      ];
      h +=
        '<div class="card gap"><label class="line"><div><b>Snow and winter</b><span class="hint">' +
        (flags.winter === "1"
          ? "Snow, winter weather and the holiday decorations."
          : "Off. Liberty City looks like GTA IV. You can switch it on later in Mod settings.") +
        '</span></div><input type="checkbox" role="switch" aria-label="Snow and winter" data-key="winter" class="switch" ' +
        (flags.winter === "1" ? "checked" : "") +
        "></label></div>" +
        '<div class="tabs">' +
        cats
          .map((c, i) => button("tab" + i, c, i === tab ? "active" : ""))
          .join("") +
        "</div>";
      for (const i of [
        [2, 3, 4, 5],
        [6, 7, 8, 9],
        [10, 11, 12],
        [13],
        [14, 15, 16, 17, 18, 19],
      ][tab]) {
        if (i > 6 && i < 10 && flags.modern === "0") continue;
        h += group(groups[i]);
      }
      if (tab === 1 && flags.modern === "0")
        h +=
          '<div class="notice">Handsets, the workshop and phone services require the IV6 phone.</div>';
    } else if (flags.profile === "snow") {
      h +=
        '<div class="card gap"><h3>Snow Only</h3><div class="text">Keep the GTA IV map, radar and phone. Add snow to streets, rooftops and trees, with tracks in the snow.</div><small>Holiday decorations, extra vehicles and optional gameplay features start off. Snow runs without the IV6 minimap script. Shared graphics files and winter tools are included.</small></div>';
    } else {
      if (flags.winter === "0")
        h +=
          '<div class="notice">Liberty City keeps its normal GTA IV look. The snow files are still installed, so you can switch winter on later in Mod settings.</div>';
      h +=
        strip(
          "setup",
          "Map, HUD & phone",
          "IV6 pause map, GPS, wanted system and 24 phone apps.",
          "",
        ) +
        strip(
          "game",
          "Driving & street life",
          "Import Garage, races, traffic stops, robberies and more.",
          "",
          "p",
        ) +
        strip(
          "features",
          "Character & gameplay",
          "Character Switch, Gunplay, the bank, fuel and skills.",
          "",
        );
    }
    h += managed
      ? '<div class="notice">Pick another preset, graphics mode or feature and select Review changes. Use Mod settings for individual switches.</div>'
      : '<div class="notice">After setup, open Mod settings to switch winter and individual features on or off. You can come back to this page at any time to change your setup.</div>';
    h +=
      '<div class="sticky between">' +
      button(
        "setup",
        flags.renderer === "rtx" ? "RTX Remix" : "Standard",
        "small soft",
        "setup",
      ) +
      button("reset", "Reset choices", "small") +
      button("review", managed ? "Review changes" : "Review setup", "primary", "next") +
      "</div>";
  } else if (page === "settings") {
    if (!managed)
      h += strip(
        "features",
        "Install with this launcher first",
        "This page edits only modules installed by the launcher. You can choose your features before setup.",
        small("features", "Features", "next"),
      );
    else {
      const names = [...new Set(tweaks.map((x) => x.group))];
      if (state.saved?.snow === "1")
        h +=
          '<div class="notice">Installed with Snow Only. Adjust snow, tracks and weather below. You can enable other installed features individually.</div>';
      h += graphics();
      h +=
        '<div class="text gap">Close GTA IV before editing. Changes are saved immediately and apply on the next launch. Each edit backs up the original settings file.</div><div class="row"><input id="search" type="search" placeholder="Search ' +
        tweaks.length +
        ' switches" class="grow" aria-label="Search settings" value="' +
        esc(search) +
        '"><select id="filter" aria-label="Setting group"><option value="">All groups</option>' +
        names
          .map(
            (n) =>
              "<option " +
              (filter === n ? "selected" : "") +
              ">" +
              esc(n) +
              "</option>",
          )
          .join("") +
        "</select>" +
        small("options", "Reload", "updates") +
        '</div><div id="switches"></div>';
    }
  } else if (page === "updates") {
    h += strip(
      "updates",
      up
        ? up.newer
          ? "New stable release available"
          : "You’re up to date"
        : offline
          ? "GitHub unavailable"
          : "Checking GitHub…",
      "IV6 1.6 · Launcher " + esc(shortVersion(launcher)) + " · Stable releases only",
      small("check", "Check now", "updates"),
      "ok",
    );
    if (up) {
      h +=
        '<div class="card gap"><div class="between"><h3>Project IV6 ' +
        esc(up.tag) +
        "</h3>" +
        badge("STABLE", true) +
        '</div><p class="notes">' +
        esc(
          (up.notes || "Read the release notes on GitHub.")
            .replace(/\[([^\]]+)\]\([^)]+\)/g, "$1")
            .replace(/^#+\s+/gm, "")
            .replaceAll("**", ""),
        ) +
        "</p></div>";
    }
    h +=
      '<div class="actions">' +
      small("releases", "View releases", "link") +
      (up?.downloadable
        ? button(
            "download",
            downloading
              ? "Downloading…"
              : "Download launcher " + esc(shortVersion(up.launcher)),
            "primary",
            "get",
          )
        : up?.newer
          ? ""
          : small("package", "Download IV6 1.6", "get")) +
      '</div><p class="text gap">The launcher checks GitHub at startup. A new launcher is checked, saved in your Downloads folder and opened for you. It brings the matching mod package from GitHub.</p>';
  } else if (page === "backup") {
    const all = state.backups || [];
    h +=
      '<div class="text">Keep a copy of your progress before you change anything. A backup holds your GTA IV saves and graphics settings, the scripts and plugins you added, and your mod settings. GTA IV itself is not copied.</div>' +
      strip(
        "backup",
        "Back up now",
        "Close GTA IV first. Each backup is a normal ZIP file that is checked after it is written.",
        button("backup-now", "Back up now", "primary", "backup"),
        "ok",
      ) +
      '<div class="title between">Your backups <span class="row">' +
      small("backup-folder", "Change folder", "folder") +
      small("backup-open", "Open folder", "link") +
      '</span></div><div class="clip path" style="margin:0 0 12px">' +
      esc(state.backupFolder) +
      '</div><div class="card">' +
      (all.length
        ? all
            .map(
              (b, i) =>
                '<div class="line"><div class="grow"><b>' +
                esc(backupName(b)) +
                '</b><span class="hint">' +
                (b.saves ? "Saves and settings" : "No saves") +
                (b.mods ? " · " + b.mods + " mod files" : "") +
                " · " +
                size(b.kb) +
                "</span></div>" +
                small("backup-pick:" + i, "Restore", "clock") +
                "</div>",
            )
            .join("")
        : "<small>No backups in this folder yet.</small>") +
      "</div>";
  } else {
    h +=
      strip("game", "Game compatibility", gameText, repair) +
      strip(
        "clock",
        "Restore previous files",
        restore
          ? "Remove this managed setup and restore backed-up files."
          : "Only installations made by this launcher can be restored.",
        restore ? small("undo", "Restore", "clock") : "",
        "p",
      ) +
      (state.rtx.ours && !managed
        ? strip(
            "setup",
            "RTX Remix",
            "Installed by this launcher. You can take it out and get the replaced files back.",
            small("rtx-out", "Remove", "clock"),
          )
        : "") +
      (state.discord == null
        ? ""
        : '<div class="card gap"><label class="line"><div><b>Show on Discord</b><span class="hint">While the launcher is open, your Discord activity shows Project IV6 and whether you are playing.</span></div><input id="presence" type="checkbox" role="switch" aria-label="Show on Discord" class="switch" ' +
          (state.discord ? "checked" : "") +
          "></label></div>");
    h +=
      '<div class="card gap"><h3>Before you install</h3><p class="text">Make a backup on the Backups page. Remove old IV6 modules. Leave save slots 10–12 free for Character Switch. Standard requires Vulkan 1.3 and no other d3d9.dll beside the game.</p><h3>Changing your setup</h3><p class="text">Close GTA IV. Restore your previous files here, then select a new feature set. Modified files stay in an IV6-preserved folder.</p><h3>Something went wrong?</h3><p class="text">Include your game version, renderer and steps to reproduce. Remove personal information from any logs before sharing them.</p>' +
      '<div class="row wrap">' +
      button("discord", "Get help on Discord", "small discord", "discord") +
      small("support", "Get help on GitHub", "link") +
      "</div></div>";
  }
  morph($("view"), h + "</div>");
  if ($("switches")) renderSwitches();
  if (active === "search" && $("search")) {
    $("search").focus({ preventScroll: true });
    $("search").setSelectionRange(cursor, cursor);
  }
  // The window stays hidden until there is something to see.
  if (!shown) {
    shown = true;
    post("shown");
  }
}
function dependency(o) {
  const require = {
    SmoothTrees: "CleanTrees",
    LegSnow: "PeopleSnow",
    ShoreIce: "FrozenWater",
    ColdHurts: "NikoCold",
    SlushLakes: "RoadSurface",
    BlackIce: "RoadSurface",
  };
  const parent = require[o.id.split(":").at(-1)];
  const match = parent && tweaks.find((v) => v.id.endsWith(":" + parent));
  return match && !match.on
    ? '<small class="hint">Requires ' + esc(match.label) + "</small>"
    : "";
}
// What each graphics preset does. The values are in settings.rs.
const presetText = {
  standard: [
    "The most fps. Upscaling, GTA IV’s own sky and lighter snow.",
    "Real clouds and sky, smooth edges, sharp textures. Runs on most PCs.",
    "Adds real shadows from every lamp. For GeForce RTX and Radeon RX 6000 or newer.",
    "Adds light from neon signs and reflections on cars. For fast RTX cards.",
    "Light travels from wall to wall, as it does outside. The best picture, for the fastest cards.",
  ],
  rtx: [
    "The most fps. Fewer light rays, lighter fog and snow.",
    "Full snow and detail with fewer light rays.",
    "More light rays for a calmer picture.",
    "Every light ray and the finest fog. For the fastest cards.",
  ],
};
// A starting point by the name of the graphics card. Players can pick any other.
function advised(rtx) {
  const [, kind, family, tier] = /(RTX|GTX)\s*(\d\d)(\d\d)/.exec(state.rtx?.card || "") || [];
  if (rtx) return family >= 40 && tier >= 80 ? 3 : family >= 30 && tier >= 70 ? 2 : family >= 30 && tier >= 60 ? 1 : 0;
  if (kind === "GTX") return 0;
  if (kind !== "RTX") return 1;
  return family >= 40 && tier >= 80 ? 3 : tier >= 70 || family >= 40 ? 2 : 1;
}
function graphics() {
  const g = state.graphics;
  if (!g) return "";
  const rtx = state.saved?.renderer === "rtx";
  const best = advised(rtx);
  return (
    '<div class="group between">Graphics preset<small>' +
    (g.current == null ? "Custom · your own choices" : "") +
    '</small></div><div class="grid graphics">' +
    g.names
      .map(
        (name, i) =>
          '<button class="option" data-action="graphics:' + i + '" aria-pressed="' + (g.current === i) +
          '"><div class="between"><b>' + esc(name) + "</b>" +
          (g.current === i ? '<span class="pink">' + icon("check") + "</span>" : i === best ? badge("FOR YOUR PC", true) : "") +
          "</div><small>" + presetText[rtx ? "rtx" : "standard"][i] + "</small></button>",
      )
      .join("") +
    "</div>"
  );
}
const filterText = [
  "Blurs streets and walls at a distance, as GTA IV does.",
  "A little sharper at flat angles.",
  "Sharper at flat angles.",
  "Sharp streets and walls.",
  "The sharpest streets and walls, for hardly any fps.",
];
const fsrText = [
  "Off. With ray tracing on, native AA still smooths every edge.",
  "Full size, only smoother edges. Costs some fps.",
  "Draws the world at 67% and rebuilds it. Looks close to full size.",
  "Draws the world at 59% and rebuilds it.",
  "Draws the world at 50% and rebuilds it. The most fps on a slow graphics card.",
];
const raysText = [
  "Off. The light is the game’s own.",
  "Every lamp and headlight throws real shadows.",
  "Real shadows, and neon signs and lit walls light the street around them.",
  "Path tracing: light travels on from wall to wall, as it does outside. The best picture, and the slowest.",
];
function about(o) {
  const key = o.id.split(":").at(-1);
  const text =
    key === "FSRMode"
      ? fsrText[o.value]
      : key === "FSRFrameGeneration"
        ? (o.value > 1 ? "Needs NVIDIA DLSS and a GeForce RTX 50; other cards make 2x." : "One generated picture between two real ones. Best from about 50 fps on.")
        : key === "Upscaler"
          ? (o.value ? "Sharper. Needs a GeForce RTX card; without one AMD FSR does the work." : "Works on every graphics card.")
        : key === "RayTracing"
          ? raysText[o.value] + " Needs a graphics card with ray tracing."
        : key === "TextureFilter"
          ? filterText[o.value]
        : key === "RayEdges"
          ? "Uses NVIDIA DLAA or AMD FSR at full size when Upscaling is off."
        : key === "CarPaint"
          ? "Lacquer, metal flakes and traced reflections on every car. Shown with Ray tracing: Full or Path tracing."
        : key === "Sky"
          ? "Volumetric clouds, sun, moon, stars and the weather of New York, in place of the game’s own sky."
        : key === "LocalWeather"
          ? "Storm cells over parts of the city, harbor fog, sea breeze and streets that dry slowly. Shown with Real sky and clouds."
        : key === "WindForces"
          ? "Gusts push high cars, motorbikes, boats and helicopters in a storm."
        : key === "LivingWater"
          ? "Off: GTA IV’s own water. On: waves follow the wind, boats leave a wake and everything that falls in makes rings."
        : key === "Season"
          ? (o.value === 1 ? "New York from snow to summer. Winter snow keeps growing until March." : "Trees and streets follow at the next start of the game.")
        : key === "Drift"
          ? "Leaves in autumn, petals in April, fireflies in June. Needs ray tracing and a season other than winter."
          : "";
  return text ? '<small class="hint">' + text + "</small>" : "";
}
function visualHint(name) {
  if (name === "Graphics")
    return '<small class="hint">Also in the game: Graphics</small>';
  const current = state.saved || {};
  if (name === "Winter")
    return button("zoom:guide:1", "In-game options", "small soft", "zoom");
  const key = {
    HUD: "hud",
    Wanted: "hud",
    Minimap: "radar",
    Phone: "handset",
    "Pause menu": "pause",
  }[name];
  if (!key) return "";
  const live = {
    radar: "scripts.VIMinimap.ini::Enabled",
    hud: "scripts.VIHud.ini::Enabled",
  }[key];
  const active = tweaks.find((o) => o.id === live);
  const value = active
    ? active.on
      ? "1"
      : "0"
    : current.profile === "full"
      ? { hud: "1", radar: "1", handset: "iFruit", pause: "0" }[key]
      : current[key];
  if (!comparisons[key][value]) return "";
  return button(
    "zoom:" + key + ":" + value,
    "Preview · " + esc(comparisons[key][value][1]),
    "small soft",
    "zoom",
  );
}
// Other names people search for.
const also = {
  FSRMode: "AMD FSR NVIDIA DLSS super resolution fps sharp",
  Upscaler: "AMD FSR NVIDIA DLSS super resolution",
  TextureFilter: "anisotropic AF 16x sharp blurry textures",
  RayEdges: "anti-aliasing antialiasing AA DLAA jagged",
  FSRFrameGeneration: "AMD FSR NVIDIA DLSS frame gen FG fps multi",
  RayTracing: "RTX path tracing light shadows neon",
  CarPaint: "reflections ray tracing vehicle metallic",
  Sky: "clouds sun moon stars weather",
  LocalWeather: "rain storm fog",
  LivingWater: "sea ocean waves",
  Season: "summer spring autumn fall winter snow calendar",
  Drift: "leaves petals fireflies",
};
function renderSwitches() {
  const list = tweaks.filter(
    (o) =>
      (!filter || o.group === filter) &&
      (o.group + " " + o.label + " " + (also[o.id.split(":").at(-1)] || ""))
        .toLowerCase()
        .includes(search.toLowerCase().trim()),
  );
  const names = [...new Set(list.map((o) => o.group))];
  let html = names
    .map(
      (name) =>
        '<div class="group between">' +
        esc(name) +
        visualHint(name) +
        '</div><div class="card">' +
        list
          .filter((o) => o.group === name)
          .map(
            (o) =>
              '<label class="line"><span>' +
              esc(o.label) +
              dependency(o) +
              about(o) +
              "</span>" +
              (o.choices
                ? '<select data-mod="' +
                  esc(o.id) +
                  '" aria-label="' +
                  esc(o.label) +
                  '">' +
                  o.choices
                    .map(
                      (c, i) =>
                        '<option value="' + i + '"' + (o.value === i ? " selected" : "") + ">" + c + "</option>",
                    )
                    .join("") +
                  "</select></label>"
                : '<input class="switch" type="checkbox" role="switch" data-mod="' +
              esc(o.id) +
              '" ' +
              (o.on ? "checked" : "") +
              "></label>"),
          )
          .join("") +
        "</div>",
    )
    .join("");
  if (tweaks.length && !tweaks[0].on && tweaks[0].group === "Winter")
    html =
      '<div class="notice">Winter is off. Snow and holiday options take effect when winter is enabled again. Restart once with winter enabled before restoring.</div>' +
      html;
  const all =
    html ||
    '<p class="text gap">No matching switches. Only installed modules appear here.</p>';
  morph($("switches"), all);
}
const preset = () =>
  flags.profile === "full" && flags.winter === "0" ? "dry" : flags.profile;
function lastBackup() {
  const last = state.backups?.[0];
  return last
    ? "Last backup · " + esc(backupName(last))
    : "No backup yet. One click copies your saves, scripts and mod settings.";
}
const backupName = (b) =>
  b.name
    .replace(/^IV6 backup |\.zip$/g, "")
    .replace(/^(\S+) (\d\d)-(\d\d)/, "$1, $2:$3")
    .replace(" before restore", " · saved before a restore");
const size = (kb) =>
  kb < 1000 ? kb + " KB" : (kb / 1024).toFixed(kb < 10240 ? 1 : 0) + " MB";
function working(title, hint, pause) {
  busy = true;
  $("modal").innerHTML =
    "<h2>" +
    title +
    '</h2><progress id="meter" max="100" value="0"></progress><p id="progress">Preparing…</p><small>' +
    hint +
    "</small>" +
    (pause
      ? '<div class="row" id="pausing">' + button("pause", "Pause download", "soft") + "</div>"
      : "");
  if (!$("modal").open) $("modal").showModal();
}
function tileButton(action, yes, art, title, desc) {
  return (
    '<button class="option pic" data-action="' +
    action +
    '" aria-pressed="' +
    yes +
    '">' +
    art +
    '<span class="copy"><span class="between"><b>' +
    esc(title) +
    '</b><span class="tick">' +
    icon("check") +
    "</span></span><small>" +
    esc(desc) +
    "</small></span></button>"
  );
}
document.addEventListener("input", (e) => {
  if (e.target.id === "search") {
    search = e.target.value;
    renderSwitches();
  }
});
function choice(key, value, title, desc) {
  const yes = flags[key] === value;
  return (
    '<button class="option" data-action="pick:' +
    key +
    ":" +
    value +
    '" aria-pressed="' +
    yes +
    '"><div class="between"><b>' +
    title +
    "</b>" +
    (yes ? '<span class="pink">' + icon("check") + "</span>" : "") +
    "</div><small>" +
    desc +
    "</small></button>"
  );
}
const comparisons = {
  hud: {
    1: ["wanted", "IV6 HUD", "Cash, bank balance, ammo and wanted indicators."],
    0: ["gtaphone.webp", "GTA IV HUD", "Original weapon icon and wanted behaviour."],
  },
  guide: {
    1: [
      "options",
      "In-game options",
      "Hold V or Back, then press E or RB to adjust features during play.",
    ],
  },
  modern: {
    1: [
      "original",
      "IV6 phone",
      "24 apps, four handset options and optional phone services.",
    ],
    0: [
      "gtaphone.webp",
      "GTA IV phone",
      "Original menus. Skips the IV6 phone, rides and vehicle shops.",
    ],
  },
  radar: {
    1: ["driving.webp", "IV6 radar", "Rectangular radar with GPS routes."],
    0: ["gtaphone.webp", "GTA IV radar", "Classic circular radar."],
  },
  pause: {
    0: ["map", "IV6 map", "Pan the 3D city and switch tabs with LB / RB."],
    1: [
      "stock",
      "IV6 + 2D map",
      "Original map inside IV6. Press X for the 3D view.",
    ],
    2: [
      "vanilla",
      "GTA IV menu",
      "Original pause menu and map. Choose your radar below.",
    ],
  },
  palette: {
    GTA6: [
      null,
      "IV6",
      "Cool daylight blues with deeper night tones.",
      ["d6dce4", "9eaeca", "8094b2", "485880", "324064", "181e38"],
    ],
    Episode: [
      null,
      "Episode colours",
      "GTA IV radar greys with episode-specific accents.",
      ["5c646a", "464d53", "3c464a", "5c646a", "464d53", "3c464a"],
    ],
  },
  handset: {
    iFruit: [
      "original",
      "Original iFruit",
      "White case and two pages of apps.",
    ],
    Classic: [
      "classic",
      "Classic keypad",
      "LCD and numbered keys. Press A for apps.",
    ],
    Touch: [
      "touch",
      "Touchscreen",
      "Black case, app labels and a blue selection ring.",
    ],
    Story: [
      "classic+touch",
      "Story upgrade",
      "Start with the keypad. Unlock the touchscreen with the camera upgrade.",
    ],
  },
  held: {
    1: ["classic", "In hand", "Close-up view on foot."],
    0: ["kcorner", "Screen corner", "Keep the gameplay camera on foot."],
  },
};
// The close-ups on the cards are cut out beforehand. "Enlarge" shows the whole picture.
function shot(image, title) {
  return (
    '<img alt="' +
    esc(title) +
    '" decoding="async" src="http://iv6.localhost/previews/' +
    (image.includes(".") ? image : image + ".jpg") +
    '">'
  );
}
function compare(g, key) {
  const items = comparisons[key];
  return (
    '<div class="group">' +
    esc(g.title) +
    (key === "held" ? " <small>· Example with the keypad</small>" : "") +
    '</div><div class="compare ' +
    key +
    " count" +
    g.options.length +
    '">' +
    g.options
      .map(({ value }) => {
        const [image, title, desc, colours] = items[value];
        const yes = flags[key] === value;
        const close = ["radar", "hud", "modern"].includes(key);
        const art = image
          ? '<span class="still">' +
            (close ? ["t-" + key + value + ".webp"] : image.split("+"))
              .map((x) => shot(x, title))
              .join("") +
            "</span>"
          : '<span class="swatch">' +
            colours
              .map((c) => '<i style="background:#' + c + '"></i>')
              .join("") +
            "</span>";
        return (
          '<div class="sample">' +
          tileButton("pick:" + key + ":" + value, yes, art, title, desc) +
          (image
            ? '<button class="zoom" data-action="zoom:' +
              key +
              ":" +
              value +
              '" aria-label="Enlarge ' +
              esc(title) +
              '">' +
              icon("zoom") +
              "</button>"
            : "") +
          "</div>"
        );
      })
      .join("") +
    "</div>"
  );
}
function enlarge(key, value) {
  const [image, title, desc] = comparisons[key][value];
  const view = $("lightbox");
  view.innerHTML =
    '<div class="between"><h3>' +
    esc(title) +
    "</h3>" +
    button("dismiss", "Close", "small soft") +
    '</div><div class="expanded">' +
    image
      .split("+")
      .map((x) => shot(x, title))
      .join("") +
    "</div><small>" +
    esc(desc) +
    "</small>";
  view.showModal();
}
function group(g) {
  const o = g.options[0],
    k = o.key;
  if (comparisons[k]) return compare(g, k);
  const toggle = (t, key, d) =>
    '<label class="line"><div><b>' +
    esc(t) +
    '</b><span class="hint">' +
    esc(d) +
    '</span></div><input type="checkbox" role="switch" aria-label="' +
    esc(t) +
    '" data-key="' +
    key +
    '" class="switch" ' +
    (flags[key] === "1" ? "checked " : "") +
    (key === "WA" && flags.Workshop === "1" ? "disabled" : "") +
    "></label>";
  if (g.many)
    return (
      '<div class="group">' +
      esc(g.title) +
      '</div><div class="card">' +
      g.options.map((p) => toggle(p.name, p.key, p.desc)).join("") +
      "</div>"
    );
  if (o.name === "On")
    return '<div class="card gap">' + toggle(g.title, k, o.desc) + "</div>";
  return (
    '<div class="card gap between"><div class="grow"><b>' +
    esc(g.title) +
    '</b><span class="hint">' +
    esc(g.options.find((x) => x.value === flags[k])?.desc) +
    '</span></div><select aria-label="' +
    esc(g.title) +
    '" data-key="' +
    k +
    '">' +
    g.options
      .map(
        (p) =>
          '<option value="' +
          esc(p.value) +
          '" ' +
          (p.value === flags[k] ? "selected" : "") +
          ">" +
          esc(p.name) +
          "</option>",
      )
      .join("") +
    "</select></div>"
  );
}
document.addEventListener("change", (e) => {
  const x = e.target,
    k = x.dataset.key;
  if (x.id === "filter") {
    filter = x.value;
    renderSwitches();
    return;
  }
  if (x.id === "presence") {
    window.ipc.postMessage(JSON.stringify({ action: "presence", on: x.checked }));
    return;
  }
  if (x.dataset.mod) {
    x.disabled = true;
    window.ipc.postMessage(
      JSON.stringify({
        action: "toggle",
        id: x.dataset.mod,
        on: x.type === "checkbox" ? x.checked : +x.value,
      }),
    );
    return;
  }
  if (!k) return;
  flags[k] = x.type === "checkbox" ? (x.checked ? "1" : "0") : x.value;
  if (k === "Workshop" && x.checked) flags.WA = "1";
  const label = x.getAttribute("aria-label");
  draw();
  document
    .querySelector('[data-key="' + k + '"][aria-label="' + label + '"]')
    ?.focus({ preventScroll: true });
});
$("modal").oncancel = (e) => {
  if (busy) e.preventDefault();
};
document.addEventListener("click", (e) => {
  const a = e.target.closest("button")?.dataset.action;
  if (a === "pause") {
    post("pause");
    e.target.disabled = true;
    e.target.textContent = "Pausing…";
    return;
  }
  if (!a || busy) return;
  if (a === "dismiss") return $("lightbox").close();
  if (a.startsWith("zoom:")) return enlarge(...a.split(":").slice(1));
  if (a === "customize") {
    flags.profile = "custom";
    go("features");
    return;
  }
  if (Object.hasOwn(pages, a)) {
    go(a);
    return;
  }
  if (a.startsWith("pick:")) {
    let [, k, v] = a.split(":");
    if (k === "profile" && v !== "custom") flags.winter = v === "dry" ? "0" : "1";
    flags[k] = v === "dry" ? "full" : v;
    draw();
    document
      .querySelector('[data-action="' + a + '"]')
      ?.focus({ preventScroll: true });
    return;
  }
  if (a.startsWith("graphics:")) {
    window.ipc.postMessage(JSON.stringify({ action: "graphics", preset: +a.slice(9) }));
    return;
  }
  if (a.startsWith("tab")) {
    tab = Number(a.slice(3));
    draw();
    return;
  }
  if (a === "close") {
    $("modal").close();
    return;
  }
  if (a.startsWith("backup-pick:")) {
    chosen = state.backups[Number(a.slice(12))];
    const fits = chosen.installed === (state.status === "installed");
    dialog(
      "Restore this backup?",
      "<b>" +
        esc(backupName(chosen)) +
        "</b><br><br>Close GTA IV first. Your current files are backed up before anything changes, and nothing is deleted." +
        (chosen.mods && !fits
          ? "<br><br>" +
            (chosen.installed
              ? "The mod settings in it need IV6 installed."
              : "The mods in it are from before IV6. Restore previous files in Help &amp; repair to get them back.")
          : ""),
    );
    $("modal")
      .querySelector(".row")
      .insertAdjacentHTML(
        "beforeend",
        (chosen.mods && fits ? button("backup-mods", "Mods and settings", "soft") : "") +
          (chosen.saves ? button("backup-saves", "Restore saves", "primary") : ""),
      );
    $("modal").querySelector('[data-action="close"]').textContent = "Cancel";
    return;
  }
  if (a === "backup-saves" || a === "backup-mods") {
    working("Restoring your backup", "Leave the launcher open and GTA IV closed.");
    window.ipc.postMessage(
      JSON.stringify({
        action: "backup-restore",
        name: chosen.name,
        part: a.slice(7),
      }),
    );
    return;
  }
  if (a === "backup-now") {
    if (page !== "backup") go("backup");
    working("Backing up", "Leave the launcher open and GTA IV closed.");
    post("backup");
    return;
  }
  if (a === "reset") {
    const renderer = flags.renderer;
    defaults();
    flags.renderer = renderer;
    flags.profile = "custom";
    tab = 0;
    go("features");
    return;
  }
  if (a === "review") {
    if (state.status === "external" || !state.valid) {
      go("setup");
      toast(
        state.valid
          ? "Remove the old IV6 installation first."
          : "Complete game setup to continue.",
      );
      return;
    }
    const again = state.status !== "empty";
    const old = state.status === "installed" && state.pack !== state.current;
    const steps = [];
    if (!state.archiveOk) steps.push("Download Project IV6 · 5.80 GB from GitHub");
    if (flags.renderer === "rtx" && !state.rtx.ready)
      steps.push("Download and set up RTX Remix · " + RTX_SIZE + " from xoxor4d’s GitHub");
    if (again) steps.push("Take out your current IV6 setup");
    if (flags.renderer !== "rtx" && state.rtx.ours) steps.push("Take out RTX Remix");
    steps.push(old ? "Install version 1.6" : "Install your selection");
    let off = groups
      .slice(2)
      .flatMap((g) =>
        g.many
          ? g.options.filter((o) => flags[o.key] !== "1").map((o) => o.name)
          : g.options[0].name === "On" && flags[g.options[0].key] === "0"
            ? [g.title]
            : [],
      );
    dialog(
      old ? "Update to Project IV6 1.6?" : again ? "Change your setup?" : "Install Project IV6 1.6?",
      "<b>" +
        (flags.renderer === "rtx" ? "RTX Remix" : "Standard") +
        " · " +
        (preset() === "dry"
          ? "No Snow"
          : flags.profile === "full"
          ? "Recommended"
          : flags.profile === "snow"
            ? "Snow Only"
            : "Custom") +
        "</b><br>" +
        esc(state.config.root) +
        (flags.profile === "custom"
          ? "<br><br>Phone · " +
            (flags.modern === "1"
              ? "IV6"
              : "Original GTA IV (no phone services)") +
            (flags.winter === "0" ? "<br>Snow · Off" : "") +
            (off.length ? "<br>Disabled · " + esc(off.join(", ")) : "")
          : "") +
        (flags.profile === "snow"
          ? "<br><br>Snow with the GTA IV interface and phone. Holiday decorations and optional gameplay features start off."
          : "") +
        (steps.length > 1
          ? '<br><br><span class="steps">' +
            steps.map((s, i) => i + 1 + "&nbsp; " + s).join("<br>") +
            "</span>"
          : "") +
        "<br><br>Close the game first. " +
        (again
          ? "Mod settings return to their defaults. Files you edited are kept in IV6-preserved."
          : "Replaced game files are kept and can be restored.") +
        (flags.profile === "full" ||
        (flags.profile === "custom" && flags.CharacterSwitch === "1")
          ? " Leave slots 10–12 free for Character Switch."
          : ""),
      "install",
      old ? "Update IV6" : again ? "Change setup" : "Install IV6",
    );
    $("modal")
      .querySelector(".row")
      .insertAdjacentHTML(
        "beforebegin",
        '<label class="line"><div><b>Back up my saves and mods first</b><span class="hint">' +
          lastBackup() +
          '</span></div><input id="copyfirst" type="checkbox" role="switch" aria-label="Back up first" class="switch" checked></label>',
      );
    return;
  }
  if (a === "undo") {
    dialog(
      "Restore previous files?",
      "Close GTA IV first. This removes the managed IV6 installation and restores your previous files. Edited files are kept separately.",
      "restore",
      "Restore",
    );
    return;
  }
  if (a === "fix") {
    if (["installed", "interrupted", "staging"].includes(state.status)) {
      dialog(
        "Restore before repairing",
        "Restore your installation in Help & repair before verifying game files.",
      );
      return;
    }
    dialog(
      "Fix game version",
      "<b>Required · 1.2.0.59</b><br>Current · " +
        esc(state.version || "Unknown") +
        "<br><br>Use Auto-find in Game setup to find an existing compatible copy. You can also select your own backup with Change folder.<br><br>" +
        (state.steam
          ? "Steam will be asked to verify your copy. If it does not start, open Properties → Installed Files → Verify integrity."
          : "In Rockstar Games Launcher, choose Settings → My installed games → GTA IV → Verify integrity.") +
        "<br><br>Back up mods first. Repair can replace edited files and restores the version available from your store. We’ll recheck here.",
      "repair",
      state.steam ? "Verify in Steam" : "Open Rockstar",
    );
    return;
  }
  if (a === "package" && $("modal").open)
    $("modal").close();
  if (a === "repair") {
    $("modal").close();
    go("setup");
  }
  if (["install", "restore", "rtx-install", "rtx-remove"].includes(a)) {
    const backup = !!$("copyfirst")?.checked;
    const installing = a === "install" || a === "rtx-install";
    const loads =
      a === "rtx-install" ||
      (a === "install" &&
        (!state.archiveOk || (flags.renderer === "rtx" && !state.rtx.ready)));
    working(
      a === "install"
        ? "Installing IV6"
        : a === "rtx-install"
          ? "Setting up RTX Remix"
          : "Restoring files",
      loads
        ? "You can pause and go on later. Leave GTA IV closed."
        : "Leave the launcher open and GTA IV closed.",
      installing && loads,
    );
    window.ipc.postMessage(JSON.stringify({ action: a, flags, backup }));
    return;
  }
  if (a === "rtx-out") {
    dialog(
      "Remove RTX Remix?",
      "Close GTA IV first. This removes gta4-rtx and restores the files it replaced. Edited files are kept in IV6-preserved.",
      "rtx-remove",
      "Remove",
    );
    return;
  }
  if (a === "check") {
    up = null;
    offline = false;
    draw();
  }
  if (a === "download") {
    if (downloading) return;
    downloading = true;
    busy = true;
    $("modal").innerHTML =
      "<h2>Updating the launcher</h2><progress></progress><p>Downloading and verifying the new EXE…</p>";
    $("modal").showModal();
    draw();
  }
  post(a);
});
post("init");
