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
  downloading = false;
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
}
function receive(v) {
  if (v.options) {
    tweaks = v.options;
    draw();
    return;
  }
  if (v.changed) {
    let opt = tweaks.find((o) => o.id === v.changed);
    if (opt) opt.on = v.on;
    toast("Saved · Applies on next launch");
    if (page === "settings") draw();
    return;
  }
  if (v.beginDownload) {
    busy = true;
    $("modal").innerHTML =
      '<h2>Downloading Project IV6</h2><progress id="meter" max="100" value="0"></progress><p id="progress">Connecting to GitHub…</p><small>To resume later, choose the same ZIP name and folder.</small><div class="row">' +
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
          : { ...v.state.saved };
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
      page = "home";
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
      "Update downloaded",
      "Verified the GitHub checksum. Close this launcher and run the new version at<br><br>" +
        esc(v.download),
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
  $("view").scrollTop = 0;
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
function draw() {
  const active = document.activeElement?.id;
  const cursor = active === "search" ? $("search").selectionStart : null;
  const { valid, version, status, config, archiveOk, free, steam } = state;
  const managed = status === "installed",
    external = status === "external",
    restore = managed || status === "interrupted",
    ready = valid && archiveOk && status === "empty";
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
      ? ["play", "Play GTA IV", "play"]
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
    ? up.newer
      ? "Update available"
      : "Up to date"
    : offline
      ? "Check for updates"
      : "Checking for updates";
  $("rail").innerHTML =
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
    esc(launcher) +
    " &nbsp; · &nbsp; x64</div>";
  let h =
    '<div><div class="top between"><h2>' +
    pages[page] +
    "</h2>" +
    button("updates", updateText, "small", "updates") +
    "</div>";
  const warning = external
    ? '<div class="notice">Existing IV6 files found. Remove the old version with its original installer or mod manager before installing here. This launcher leaves those files alone.</div>'
    : status === "staging"
      ? '<div class="notice">Setup was interrupted during extraction. Close all launcher windows and rename the .iv6-launcher folder as a backup before retrying.</div>'
      : restore
        ? '<div class="notice">Use Help & repair to restore your previous files before changing features.</div>'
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
    '<div class="grow"><h3>Project IV6 1.5</h3><small>' +
    (managed
      ? (state.saved?.snow === "1" ? "Snow Only · " : "Installed · ") +
        (state.saved?.renderer === "rtx" ? "RTX Remix" : "Standard")
      : external
        ? "Existing installation"
        : archiveOk
          ? "Archive found · Verified on install"
          : "Full package · 5.35 GiB") +
    '</small></div></div><div class="clip path" title="' +
    esc(config.archive) +
    '">' +
    esc(config.archive || "Download directly from GitHub") +
    '</div><div class="actions">' +
    (managed
      ? badge("✓  INSTALLED", true)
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
      '<div><div class="eyebrow">Winter edition &nbsp; / &nbsp; 1.5</div><h1>Project IV<span class="pink">6</span></h1><p>Grand Theft Auto IV  ·  Complete Edition</p><div class="row">' +
      button(next[0], next[1], "primary", next[2]) +
      (managed
        ? button("settings", "Mod settings", "soft", "features")
        : button("customize", "Customize", "soft", "features")) +
      "</div></div></div>";
    h +=
      '<div class="title between">Your installation <small>' +
      (valid ? free + " GB free" : "Windows 10 / 11") +
      "</small></div>" +
      cards;
    h +=
      !valid && config.root
        ? strip(
            "updates",
            "Check your game version",
            "IV6 needs Complete Edition 1.2.0.59.",
            repair,
          )
        : warning && !managed
          ? warning
          : strip(
              "updates",
              "Winter in Liberty City",
              "Snow tracks, frozen ponds, street races and the holiday rink.",
              small("updates", "Release notes", "next"),
            );
  } else if (page === "setup") {
    h +=
      '<div class="text">Choose your own copy of GTA IV, then download IV6 here or select an existing full 1.5 ZIP. The base game is never included.</div>' +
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
        "Vulkan 1.3 · Includes IV6 Fix, script hooks and the 64-bit renderer.",
      ) +
      choice(
        "renderer",
        "rtx",
        "RTX Remix",
        "Requires an NVIDIA RTX GPU, driver 616.92+ and gta4-rtx 1.8.0 with FusionFix.",
      ) +
      "</div>";
    if (flags.renderer === "rtx")
      h += strip(
        "get",
        "Install gta4-rtx first",
        "Back up d3d9.dll and .trex. Keep the FusionFix supplied with RTX.",
        small("rtx", "Get 1.8.0", "link"),
      );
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
      choice(
        "profile",
        "full",
        "Recommended",
        "All features with the original IV6 defaults.",
      ) +
      choice(
        "profile",
        "custom",
        "Custom",
        "Choose the interface, phone, vehicles and gameplay.",
      ) +
      choice(
        "profile",
        "snow",
        "Snow Only",
        "Snow and winter weather with the GTA IV interface and phone.",
      ) +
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
        '<section class="snowcard gap"><img src="http://iv6.localhost/liberty.png" alt="Snow-covered Liberty City"><div><h3>Snow Only</h3><p>Keep the GTA IV map, radar and phone. Add snow to streets, rooftops and trees, with tracks in the snow.</p><small>Holiday decorations, extra vehicles and optional gameplay features start off. IV6 still installs its shared files and winter tools.</small></div></section>';
    } else {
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
      ? '<div class="notice">To change presets, restore previous files in Help &amp; repair first. Use Mod settings for individual switches.</div>'
      : '<div class="notice">After setup, open Mod settings to switch winter and individual features on or off. Install extra modules from this page after restoring your previous files.</div>';
    h +=
      '<div class="sticky between">' +
      button(
        "setup",
        flags.renderer === "rtx" ? "RTX Remix" : "Standard",
        "small soft",
        "setup",
      ) +
      button("reset", "Reset choices", "small") +
      button("review", "Review setup", "primary", "next") +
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
      h +=
        '<div class="text">Close GTA IV before editing. Changes are saved immediately and apply on the next launch. Each edit backs up the original settings file.</div><div class="row"><input id="search" type="search" placeholder="Search ' +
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
      "IV6 1.5 · Launcher " + esc(launcher) + " · Stable releases only",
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
              : "Download launcher " + esc(up.launcher),
            "primary",
            "get",
          )
        : up?.newer
          ? ""
          : small("package", "Download IV6 1.5", "get")) +
      '</div><p class="text gap">The launcher checks GitHub at startup. New launcher downloads go to Downloads after verification. Open the new EXE yourself. Open the latest launcher to get the matching mod package from GitHub.</p>';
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
      );
    h +=
      '<div class="card gap"><h3>Before you install</h3><p class="text">Back up saves and your scripts folder. Remove old IV6 modules. Leave save slots 10–12 free for Character Switch. Standard requires Vulkan 1.3 and no other d3d9.dll beside the game.</p><h3>Changing your setup</h3><p class="text">Enable winter, start the game once and close it. Restore your previous files here, then select a new feature set. Modified files stay in an IV6-preserved folder.</p><h3>Something went wrong?</h3><p class="text">Include your game version, renderer and steps to reproduce. Remove personal information from any logs before sharing them.</p>' +
      '<div class="row wrap">' +
      button("discord", "Get help on Discord", "small discord", "discord") +
      small("support", "Get help on GitHub", "link") +
      "</div></div>";
  }
  $("view").innerHTML = h + "</div>";
  if ($("switches")) renderSwitches();
  if (active === "search" && $("search")) {
    $("search").focus({ preventScroll: true });
    $("search").setSelectionRange(cursor, cursor);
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
function visualHint(name) {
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
function renderSwitches() {
  const list = tweaks.filter(
    (o) =>
      (!filter || o.group === filter) &&
      (o.group + " " + o.label)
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
              '</span><input class="switch" type="checkbox" role="switch" data-mod="' +
              esc(o.id) +
              '" ' +
              (o.on ? "checked" : "") +
              "></label>",
          )
          .join("") +
        "</div>",
    )
    .join("");
  if (tweaks.length && !tweaks[0].on && tweaks[0].group === "Winter")
    html =
      '<div class="notice">Winter is off. Snow and holiday options take effect when winter is enabled again. Restart once with winter enabled before restoring.</div>' +
      html;
  $("switches").innerHTML =
    html ||
    '<p class="text gap">No matching switches. Only installed modules appear here.</p>';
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
    0: ["gtaphone", "GTA IV HUD", "Original weapon icon and wanted behaviour."],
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
      "gtaphone",
      "GTA IV phone",
      "Original menus. Skips the IV6 phone, rides and vehicle shops.",
    ],
  },
  radar: {
    1: ["driving", "IV6 radar", "Rectangular radar with GPS routes."],
    0: ["gtaphone", "GTA IV radar", "Classic circular radar."],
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
function shot(image, title) {
  return (
    '<img alt="' +
    esc(title) +
    '" src="http://iv6.localhost/previews/' +
    image +
    '.jpg">'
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
        const art = image
          ? '<span class="still">' +
            image
              .split("+")
              .map((x) => shot(x, title))
              .join("") +
            "</span>"
          : '<span class="swatch">' +
            colours
              .map((c) => '<i style="background:#' + c + '"></i>')
              .join("") +
            "</span>";
        return (
          '<div class="sample"><button class="option" data-action="pick:' +
          key +
          ":" +
          value +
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
          "</small></span></button>" +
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
  if (x.dataset.mod) {
    x.disabled = true;
    window.ipc.postMessage(
      JSON.stringify({ action: "toggle", id: x.dataset.mod, on: x.checked }),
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
    flags[k] = v;
    draw();
    document
      .querySelector('[data-action="' + a + '"]')
      ?.focus({ preventScroll: true });
    return;
  }
  if (a.startsWith("tab")) {
    tab = Number(a.slice(3));
    go("features");
    return;
  }
  if (a === "close") {
    $("modal").close();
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
    if (state.status === "empty" && state.valid && !state.archiveOk) {
      dialog(
        "Download Project IV6?",
        "We’ll get the full 5.75 GB package from GitHub, verify it and return you to your selected features. Only your chosen files will be installed. You can also select an existing ZIP in Game setup.",
        "quickzip",
        "Save beside launcher",
      );
      $("modal")
        .querySelector(".row")
        .insertAdjacentHTML(
          "afterbegin",
          button("package", "Save as…", "soft"),
        );
      return;
    }
    if (state.status !== "empty" || !state.valid || !state.archiveOk) {
      go("setup");
      toast(
        state.status === "installed"
          ? "Restore the current setup first."
          : "Complete game setup to continue.",
      );
      return;
    }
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
      "Install Project IV6 1.5?",
      "<b>" +
        (flags.renderer === "rtx" ? "RTX Remix" : "Standard") +
        " · " +
        (flags.profile === "full"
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
            (off.length ? "<br>Disabled · " + esc(off.join(", ")) : "")
          : "") +
        (flags.profile === "snow"
          ? "<br><br>Snow with the GTA IV interface and phone. Holiday decorations and optional gameplay features start off."
          : "") +
        "<br><br>Close the game and back up your saves and scripts first. Existing matching files will be moved to a local backup." +
        (flags.profile === "full" ||
        (flags.profile === "custom" && flags.CharacterSwitch === "1")
          ? " Leave slots 10–12 free for Character Switch."
          : ""),
      "install",
      "Install IV6",
    );
    return;
  }
  if (a === "undo") {
    dialog(
      "Restore previous files?",
      "Turn winter on, start GTA IV once and close it first. This removes the managed IV6 installation and restores your previous files. Edited files are kept separately.",
      "restore",
      "Restore",
    );
    return;
  }
  if (a === "fix") {
    if (state.status === "installed" || state.status === "interrupted") {
      dialog(
        "Restore before repairing",
        "Restore your installation in Help & repair before verifying game files. If your game updated while winter was off, restore your compatible game backup, enable winter and launch it once before restoring IV6.",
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
  if ((a === "package" || a === "quickzip") && $("modal").open)
    $("modal").close();
  if (a === "repair") {
    $("modal").close();
    go("setup");
  }
  if (a === "install" || a === "restore") {
    busy = true;
    $("modal").innerHTML =
      "<h2>" +
      (a === "install" ? "Installing IV6" : "Restoring files") +
      '</h2><progress id="meter" max="100" value="0"></progress><p id="progress">Preparing…</p><small>Leave the launcher open and GTA IV closed.</small>';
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
