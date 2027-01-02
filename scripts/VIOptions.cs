// VI menu for GTA IV (ScriptHookDotNet), like the GTA VI-Inspired HUD's HUD OPTIONS (hold V): a SKILLS tab (your skills,
// honor, where to train) and an OPTIONS tab where every VI feature can be switched on or off in game. Hold V (pad: hold
// Back) to open; Q / E (pad LB / RB) switch tabs; Up / Down (arrows, D-pad) choose; Enter / Space / Left / Right (pad: A,
// D-pad left / right) switch; Backspace / V (pad: B) close. Each switch is written into the ini that owns it
// (comments kept) and every VI script / VI Minimap reads its ini again within 2 seconds - no restart.
// Winter and Christmas opens under Options when the package is present. Q/E or the bumpers skip groups.
// Drawn through VI Minimap (MM_UI slot 5); without it, in the game's own text.
using System;
using System.IO;
using System.Diagnostics;
using System.Globalization;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using GTA;
using GTA.Native;

public class VIOptions : Script
{
    // The screen's render id. GTA IV hands render ids out as its viewports are made (the screen's is the script viewport's,
    // [0x118D804] + 0x540 in 1.2.0.59), so it is not always 8: it can differ on other setups and change when a load rebuilds
    // the viewports (Nexus 2026-11: everything drawn by the scripts invisible, or gone after a save load / an episode switch).
    static int ridPtr = -1, ridLast = -1;
    static int ScreenRid()
    {
        try
        {
            if (ridPtr < 0)
            {
                ridPtr = 0;
                int b = System.Diagnostics.Process.GetCurrentProcess().MainModule.BaseAddress.ToInt32();
                if (System.Runtime.InteropServices.Marshal.ReadByte((IntPtr)(b + 0x78286E)) == 0xA1 && System.Runtime.InteropServices.Marshal.ReadInt32((IntPtr)(b + 0x78286F)) == b + 0xD8D804) ridPtr = b + 0xD8D804;
            }
            if (ridPtr == 0) return 8;
            int vp = System.Runtime.InteropServices.Marshal.ReadInt32((IntPtr)ridPtr); if (vp == 0) return ridLast >= 0 ? ridLast : 8;
            int id = System.Runtime.InteropServices.Marshal.ReadInt32((IntPtr)(vp + 0x540));
            if (id < 0 || id > 255) return ridLast >= 0 ? ridLast : 8;
            ridLast = id; return id;
        }
        catch { ridPtr = 0; return 8; }
    }
    class Row { public List<Row> Children; public string[] Choices; public string Format; public bool Restart; public string Label, File, Section, Key, On, Off; public bool Header, Opt, DefOff; }      // (1210) DefOff: a missing key is off
    readonly List<Row> rows = new List<Row>();
    readonly List<Row> vis = new List<Row>(); double visAt;      // (opt 2026-12-03) the rows shown (see Refresh)
    readonly string dir, log; readonly Stopwatch sw = Stopwatch.StartNew(); double now;
    bool open; int sel = 1, top, tab;   /* tab 0 SKILLS, 1 OPTIONS */ double holdSince = -1, padHoldSince = -1; bool[] prev = new bool[8]; double repeatAt;
    readonly Dictionary<string, bool> state = new Dictionary<string, bool>(); double readAt;

    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential)] struct XPad { public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential)] struct XState { public uint packet; public XPad pad; }
    [System.Runtime.InteropServices.DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetStateRaw(uint index, out XState st);
    // Idle virtual controllers can precede the actual pad. Poll connected
    // controllers, throttling only the disconnected slots.
    static readonly int[] padRetry = new int[4];
    static int MenuPadPriority(XPad p)
    {
        if ((p.buttons & 0x0300) != 0) return 3;
        if (p.buttons != 0) return 2;
        return Math.Abs((int)p.lx)>7849 || Math.Abs((int)p.ly)>7849 ||
               Math.Abs((int)p.rx)>8689 || Math.Abs((int)p.ry)>8689 ? 1 : 0;
    }
    static bool PadAny(out XState st)
    {
        int now=Environment.TickCount, best=-1;
        st=new XState();
        for (uint slot=0; slot<4; ++slot)
        {
            if (padRetry[slot]!=0 && unchecked(now-padRetry[slot])<0) continue;
            XState p;
            if (XInputGetStateRaw(slot,out p)!=0) { padRetry[slot]=unchecked(now+1500); continue; }
            padRetry[slot]=0;
            int score=MenuPadPriority(p.pad);
            if (score>best) { best=score; st=p; }
        }
        return best>=0;
    }
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi", CallingConvention = System.Runtime.InteropServices.CallingConvention.Cdecl, CharSet = System.Runtime.InteropServices.CharSet.Ansi)]
    static extern void MM_UI(int slot, string cmds);
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id; bool padBroken, uiOk = true;
    int MenuKey = 0x56, MenuPad = 0x0020; DateTime menuIniStamp; double menuIniAt;      // VIExtras.ini [Menu]: V / Back by default
    void ReadMenuIni()
    {
        try
        {
            string p = Path.Combine(dir, "scripts\\VIExtras.ini"); if (Disk.Same(p, menuIniStamp) || !File.Exists(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == menuIniStamp) return; menuIniStamp = st;
            string sec = "";
            foreach (string raw in File.ReadAllLines(p))
            {
                string ln = raw.Split(';')[0].Trim(); if (ln.StartsWith("[")) { sec = ln.Trim('[', ']').ToLowerInvariant(); continue; }
                if (sec != "menu") continue; int eq = ln.IndexOf('='); if (eq < 0) continue;
                string k = ln.Substring(0, eq).Trim().ToLowerInvariant(), v = ln.Substring(eq + 1).Trim();
                int n; try { n = Convert.ToInt32(v, v.StartsWith("0x") ? 16 : 10); } catch { continue; }
                if (k == "menukey") MenuKey = n; if (k == "menupad") MenuPad = n;
            }
            Log("menu key 0x" + MenuKey.ToString("X2") + ", pad 0x" + MenuPad.ToString("X4"));
        }
        catch { }
    }

    public VIOptions()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory; log = Path.Combine(dir, "scripts\\VIOptions.log");
        try { File.Delete(log); } catch { }
        WinterStart(); try { if (HasWinter()) { string w = new WinterIni(WinterPath).Get("Enabled", "0") == "1" ? "1" : "0"; if (atStart != null && w != atStart) { winterDue = w; winterTold = true; } } } catch { }      // (a save was loaded in between)
        string hud = "scripts\\VIHud.ini", mm = "scripts\\VIMinimap.ini", look = "VIMinimap\\VIMinimap.ini", ex = "scripts\\VIExtras.ini", bank = "scripts\\VIBank.ini";
        // (1.2 theme) "for the people that want the mechanics but wanna keep the atmosphere of GTA 4": every VI panel, the radar, the
        // pause map's accents, the stars / money / weapon and WASTED / BUSTED in the loaded episode's own look (IV, TLAD, TBoGT)
        H("LOOK");
        Row th = R("GTA IV colours (follows the episode)", look, "Look", "Theme"); th.On = "Episode"; th.Off = "GTA6"; th.DefOff = true;
        H("MINIMAP");
        R("Minimap", mm, null, "Enabled"); R("Minimap on foot", mm, null, "OnFoot"); R("GPS route", mm, null, "Route"); R("Route to mission targets", mm, null, "MissionRoute");
        R("Police colours on the map", mm, null, "WantedColours"); R("3D buildings", look, "Look", "Buildings3D"); R("Building shadows", look, "Look", "Shadows");
        R("Clock", look, "Look", "Clock"); R("North badge", look, "Look", "North"); R("Distances in km", look, "Look", "Metric");
        R("Vehicle status (engine, fuel)", look, "Look", "VehicleCard"); R("Fuel gauge", look, "Look", "FuelGauge");
        R("Turn-by-turn card", look, "Look", "TurnByTurn"); R("Lane guidance", look, "Look", "LaneGuidance"); R("GTA 6 map icons", look, "Look", "GTA6Icons");
        // (1210) the 1.1 minimap pieces that only had ini keys: GTA IV's own buildings (0 = the plain blocks, lighter on old CPUs) and the
        // streets kept under the police flood (0 = GTA 6's flat panel). VIMinimap.asi reads its ini again within 2 s (LoadCfg)
        R("GTA IV buildings", look, "Look", "RadarCity"); R("Streets under police colours", look, "Look", "ChaseMap");
        // (1210) "people who rather keep the default pause menu or the default map ... can easily turn any feature on or off": PauseMap = 0
        // switches the whole GTA 6 pause menu off (its map, the page look, the NIKO page, the PROGRESS cards, the key filters - all hang off
        // the pause pass that PauseMap gates) and GTA IV's own menu comes back; read live like the rest
        H("PAUSE MENU");
        R("GTA 6 pause menu and map", look, "Look", "PauseMap");
        R("Menu colour per character (off: GTA 6 pink)", look, "Look", "AccentPerCharacter").DefOff = true;      // (1210) Niko blue / Johnny orange / Luis pink only when asked for
        R("2D view: GTA IV map (map mods)", look, "Look", "Map2DGame").DefOff = true;      // (1210, P16) radar.img map mods in the pause map's 2D VIEW: one toggle, in game
        H("WANTED");
        R("Wanted stars", hud, null, "Stars"); R("What the police know", hud, null, "Tells"); R("Wanted box", hud, null, "WantedBox");
        R("Police lights at the screen edge", hud, null, "PoliceLights"); R("Police arrow", hud, null, "PoliceArrow");
        R("Witnesses call the police", hud, null, "Witnesses"); R("Police remember you", hud, null, "Memory"); R("Surrender (hold E by a cop)", hud, null, "Surrender");
        R("Security cameras (CCTV)", hud, null, "Cctv"); R("Police warn you about a drawn gun", hud, null, "OpenCarry"); R("Police stop you over guns they see", hud, null, "CopStops");      // (police stop / cams 2026-12-03)
        // (1210) the wanted rules that were ini-only (VIHud reads its ini again within 2 s)
        R("Search area ring on the minimap", hud, null, "Zones"); R("Staying hidden loses the police", hud, null, "HiddenEscape");
        R("Busted takes the cash you carry", hud, null, "BustedCash"); R("Sleeping (saving) clears the heat", hud, null, "SleepClears");
        H("POLICE");
        R("Stun guns", ex, "PoliceForce", "StunGuns"); R("Arrests", ex, "PoliceForce", "PoliceArrests");
        R("Vehicle arrests (tap Space or A)", ex, "PoliceForce", "VehicleArrests");
        H("HUD");
        R("Money and ammo", hud, null, "MoneyAmmo"); R("Weapon fades when not in use", hud, null, "AmmoFade"); R("Sprint bar", hud, null, "Stamina"); R("Radio card", ex, "Radio", "RadioCard");
        // (1210) the radio strip and the game's own top-right HUD: one row each (VIRadio / VIHud read their ini again within 2 s)
        O("GTA 6 radio strip (hold Q in a car)", "scripts\\VIRadio.ini", null, "Enabled"); R("GTA IV's own top-right HUD", hud, null, "StockHud");
        H("SCREENS");
        R("WASTED screen", ex, "Screens", "Wasted"); R("BUSTED screen", ex, "Screens", "Busted"); R("Crash camera", ex, "CrashCam", "CrashCam");
        R("WASTED / BUSTED sound", ex, "Screens", "DeathSound"); R("WASTED / BUSTED flash", ex, "Screens", "DeathFlash");      // (1210, P9) the sound and the flash: one toggle each, in game
        H("MONEY");
        Row cap = R("Wallet cap ($20,000)", bank, null, "Cap"); cap.On = "20000"; cap.Off = "0";
        R("Card payment at shops", bank, null, "CardPayment");
        R("One bank for all saves", bank, null, "SharedBank").DefOff = true;      // (1.5) off = every save has its own; from the next load on
        H("FUEL");
        R("Fuel", ex, "Fuel", "Fuel"); R("Cars burn fuel", ex, "Fuel", "BurnFuel"); R("Gas station blips", ex, "Fuel", "Blips");
        H("SKILLS");
        R("Skills", ex, "Skills", "Skills"); R("Honor", ex, "Skills", "Honor"); R("Tai Chi training", ex, "Skills", "TaiChi"); R("Binoculars (B)", ex, "Binoculars", "Binoculars");
        // (opt 2026-12-03) the GTA 6 bundle's scripts (Project IV6): a row shows only when its script's ini is in the game
        // (this menu also ships in VI HUD alone); each script reads its ini again within 2 s, as the rows above
        string sl = "scripts\\VISling.ini", tk = "scripts\\VITrunk.ini", wk = "scripts\\VIWaink.ini", ga = "scripts\\VIGarage.ini", ry = "scripts\\VIRyde.ini",
            atm = "scripts\\VIAtms.ini", st = "scripts\\VIStreet.ini", sc = "scripts\\VIScenes.ini", dc = "scripts\\VIDriveCam.ini", bo = "scripts\\VIBody.ini";
        H("GUNS ON THE BODY");
        O("Guns on the body", sl, "Settings", "Enabled"); O("Long guns on the back", sl, "Settings", "ShowLong"); O("SMG on the thigh", sl, "Settings", "ShowSmg");
        O("Rocket launcher on the back", sl, "Settings", "ShowHeavy"); O("Draw and holster animations", sl, "Settings", "DrawAnims");
        O("SMG thigh straps", sl, "Settings", "Straps"); O("Straps on the back guns", sl, "Settings", "BackStraps");
        H("TRUNK AND LOADOUT");
        O("Car trunk and loadout", tk, null, "Enabled"); O("Two long guns at most", tk, null, "CarryLimit"); O("Car stats card", tk, null, "CarCard");
        H("CAR THEFT (WAINK)");
        O("WAiNK car theft", wk, null, "Enabled"); O("Break-ins and hotwiring", wk, null, "BreakIns"); O("Easy break-in mini-games", wk, null, "EasyMinigames");
        O("Car trackers alert the police", wk, null, "Trackers"); O("Pay 'n' Sprays and car buyers", wk, null, "Shops");
        H("GARAGES AND SERVICES");
        O("Garages and Scooter Bros", ga, null, "Enabled"); O("RydeMe rides", ry, null, "Enabled"); O("ATMs around the city", atm, null, "Enabled"); O("Extra ATM kiosks", atm, null, "Kiosks");
        H("STREET LIFE");
        O("Greet and antagonize people", st, null, "Enabled"); O("People notice being followed", st, null, "Follow"); O("Police traffic stops", sc, null, "Enabled");
        // (1210) 1.1's robberies, dealers and minigames had ini switches only: rows here and on the phone (each reads its ini within 2 s)
        H("CRIME");
        string rb = "scripts\\VIRob.ini", dr = "scripts\\VIDrugs.ini";
        O("Robberies and muggings", rb, null, "Enabled"); O("Robbery prompts", rb, null, "Prompts");
        O("Open a register yourself (clerk gone)", rb, null, "Register");      // (1210b) the safe is gone: the till, by hand
        O("Robbery cash in a bag (stash it)", rb, null, "Bag"); O("Shop cameras identify you", rb, null, "Footage");
        O("Bank of Liberty robberies", rb, null, "Banks");
        O("Bank alarm and reserve lock", rb, null, "BankSecurity");
        O("Bank security guard", rb, null, "BankGuard");
        O("Vault reserve bags", rb, null, "Reserve");
        O("Visible duffel", rb, null, "BagProp");
        O("Shoulder strap", rb, null, "BagStrap");
        O("Stow bag in a car", rb, null, "TrunkBag");
        O("Drug dealers", dr, null, "Enabled");
        // (1210) every dealer has his own place and pays top for one thing (drugs, valuables, dirty money) - and is on the map
        O("Dealers pay top for their speciality", dr, null, "Specialties"); O("Dealer places on the map", dr, null, "Blips");
        H("DRIVING");
        O("Weighted driving camera", dc, null, "Enabled");
        string dv = "scripts\\VIDrive.ini";      // (1209b, Nexus P5) VI Drive: parts from the Pay 'n' Spray, drive focus, the compass
        O("Engine and nitrous parts", dv, null, "Parts"); O("Drive focus (Caps Lock / L3+R3)", dv, null, "Focus"); O("Compass at the top", dv, null, "Compass").DefOff = true;
        // (1210) GTA 6's nitrous: the flames, the view's streaks, Press instead of Hold, kits already on some street cars
        O("Nitrous flames from the exhaust", dv, null, "NitroFlames"); O("Nitrous blue tint at the screen edges", dv, null, "NitroStreaks");
        O("Nitrous: press once (off: hold)", dv, null, "NitroPress").DefOff = true; O("Some street cars have nitrous", dv, null, "StreetNitro");
        H("BODY");
        O("Tiredness, meals and weight", bo, null, "Enabled"); O("Getting tired", bo, null, "Fatigue"); O("Food and drink buffs", bo, null, "MealBuffs");
        // (opt 2026-12-03) Gunplay, the GTA 6 phone and Character Switch: each reads its ini again within 2 s (Gunplay hands
        // its cameras / wheel / Focus back first; the phone takes Handheld the next time it comes out)
        string gpi = "scripts\\Gunplay.ini", phi = "scripts\\iFruitOS.ini", csi = "scripts\\CharacterSwitch.ini";
        H("GUNPLAY");
        O("Aim camera", gpi, null, "Camera"); O("GTA 6 walking camera", gpi, null, "FootCam"); O("Reticles", gpi, null, "Reticle"); O("One plain dot instead", gpi, null, "SimpleDot");
        O("Dot with a gun out", gpi, null, "IdleDot"); O("Hit markers", gpi, null, "HitMarkers"); O("Camera kick on shots", gpi, null, "ShotKick"); O("Kill camera", gpi, null, "KillCam");
        O("Focus (slow motion)", gpi, null, "Focus"); O("Focus: weak spots", gpi, null, "Vitals"); O("Focus: weak-spot shots", gpi, null, "VitalShots"); O("Health and Focus bars", gpi, null, "Bars");
        O("Weapon wheel", gpi, null, "Wheel"); O("Wheel items tab", gpi, null, "Items"); O("Shoulder switch (mirrored)", gpi, null, "ShoulderMirror"); O("Controller lock-on", gpi, null, "LockOn");
        H("PHONE");
        O("GTA 6 phone (from the next start)", phi, null, "Enabled"); O("Phone in his hand", phi, null, "Handheld"); O("Phone on screen while driving", phi, null, "DriveOnScreen");      // (1.2)
        O("Cheats in the Phone app", phi, null, "Cheats"); O("GTA 6 phone on screen (calls)", phi, null, "ScreenPhone");      // (1.2 cheats: GTA IV's cheat numbers as a list under Contacts)
        foreach(string style in new string[]{"iFruit","Classic","Touch","Story"}) {
            Row phone=R(style=="Classic" ? "Classic keypad" : style=="Touch" ? "Touchscreen" : style=="Story" ? "Story upgrade (Niko)" : "Original iFruit",phi,null,"Handset");
            phone.On=style; phone.Off="iFruit"; phone.DefOff=style!="iFruit"; phone.Opt=true;
        }
        H("CHARACTER SWITCH");
        O("Character Switch", csi, null, "Enabled"); O("Arrive somewhere new", csi, null, "RandomArrival"); O("Controller button", csi, null, "Pad"); O("Not while wanted", csi, null, "BlockWhenWanted");
        Refresh();
        Log("started, " + rows.Count + " rows, " + vis.Count + " shown");
        // (opt 2026-12-03) the GTA 6 phone's Settings; (1207) a log line either way: if the phone's plugin pages show no
        // switches, this line is what tells us whether the API was ever published
        try { AppDomain.CurrentDomain.SetData("VI.Options", new Converter<string, string>(Api)); Log("phone api: VI.Options published, " + rows.Count + " rows (" + vis.Count + " shown)"); }
        catch (Exception reg) { Log("phone api: publishing VI.Options FAILED: " + reg.Message); }
        Interval = 0; Tick += OnTick;
    }
    // (opt 2026-12-03) the same switches in the GTA 6 phone's Settings (Third-Party Plugins, one page per mod): the phone
    // calls this through AppDomain "VI.Options" (no natives here - files only). "list" -> one line per shown switch:
    // R|row|plugin|section|label|1/0 ; "set|row|1/0" -> writes the ini (the script reads it again within 2 s), returns 1/0
    static string Plugin(string file)
    {
        string f = Path.GetFileNameWithoutExtension(file).ToLowerInvariant();
        switch (f)
        {
            case "vihud": case "viminimap": case "viextras": case "vibank": return "vi_hud";
            case "gunplay": return "gunplay"; case "characterswitch": return "character_switch"; case "ifruitos": return "gta6_phone";
            case "visling": return "vi_sling"; case "vitrunk": return "vi_trunk"; case "viwaink": return "waink"; case "vigarage": return "vi_garage";
            case "viryde": return "rydeme"; case "viatms": return "vi_atms"; case "vistreet": return "vi_street"; case "viscenes": return "vi_scenes";
            case "vidrivecam": return "vi_drive_cam"; case "vibody": return "vi_body";
            // (1210) the phone showed "Vidrive" as a page name; the radio strip belongs to VI HUD's page
            case "vidrive": return "vi_drive"; case "viradio": return "vi_hud"; case "virob": return "vi_rob"; case "vidrugs": return "vi_drugs"; case "vimini": return "vi_mini";
        }
        return f;
    }
    static string Title(string h)
    {
        switch (h)
        {
            case "HUD": return "HUD"; case "CAR THEFT (WAINK)": return "WAiNK Car Theft"; case "GUNS ON THE BODY": return "Guns on the Body";
            case "TRUNK AND LOADOUT": return "Trunk and Loadout"; case "GARAGES AND SERVICES": return "Garages and Services";
        }
        string[] w = h.ToLowerInvariant().Split(' ');
        for (int i = 0; i < w.Length; i++) if (w[i].Length > 0 && (i == 0 || (w[i] != "and" && w[i] != "on" && w[i] != "the"))) w[i] = char.ToUpperInvariant(w[i][0]) + w[i].Substring(1);
        return string.Join(" ", w);
    }
    string Api(string q)
    {
        try
        {
            if (q == "list")
            {
                var sb = new System.Text.StringBuilder(); Dictionary<string, bool> has = new Dictionary<string, bool>(); string head = "";
                for (int i = 0; i < rows.Count; i++)
                {
                    Row r = rows[i]; if (r.Header) { head = Title(r.Label); continue; }
                    bool h; if (!has.TryGetValue(r.File, out h)) { h = Installed(r.File); has[r.File] = h; }
                    if (r.Opt && !h) continue;
                    sb.Append("R|" + i + "|" + Plugin(r.File) + "|" + head + "|" + r.Label + "|" + (IsOn(r) ? "1" : "0") + "\n");
                }
                return sb.ToString();
            }
            if (q.StartsWith("set|") || q.StartsWith("setn|"))
            {   // (1207) set|row|v stays; setn|plugin|label|v is the stable address for a cached list; every write is
                // logged with the old value, the ini and whether it actually took - a silent failure looked like a dead switch
                string[] a = q.Split('|'); Row r = null; bool on;
                if (a[0] == "set")
                {
                    int i; if (!int.TryParse(a[1], out i) || i < 0 || i >= rows.Count) { Log("phone: " + q + " -> no such row (" + rows.Count + " rows, a stale index after a script reload?)"); return ""; }
                    r = rows[i]; if (r.Header) { Log("phone: " + q + " -> that row is a header"); return ""; }
                    on = Bool(a[2]);
                }
                else
                {
                    if (a.Length < 4) { Log("phone: " + q + " -> bad setn"); return ""; }
                    foreach (Row x in rows)
                    {
                        if (x.Header || !string.Equals(Plugin(x.File), a[1], StringComparison.OrdinalIgnoreCase)) continue;
                        if (!string.Equals(x.Label, a[2], StringComparison.OrdinalIgnoreCase)) continue;
                        r = x; break;
                    }
                    if (r == null) { Log("phone: " + q + " -> no row for plugin " + a[1] + " / " + a[2]); return ""; }
                    on = Bool(a[3]);
                }
                bool was = IsOn(r); Set(r, on); bool now2 = IsOn(r);
                Log("phone: " + r.Label + " " + (was ? "on" : "off") + " -> " + (now2 ? "on" : "off") + " (asked " + (on ? "on" : "off") + "; " + r.File + " " + r.Key + ")" + (now2 != on ? " NOT APPLIED" : ""));
                return now2 ? "1" : "0";
            }
        }
        catch (Exception ex) { Log("phone api: " + ex.Message); }
        return "";
    }
    // (1207) "1" / "0" / true / on / yes - the phone sends 1/0, a hand-edited ini or an older caller may not
    static bool Bool(string s) { s = (s ?? "").Trim().ToLowerInvariant(); return s == "1" || s == "true" || s == "on" || s == "yes"; }
    void H(string t) { rows.Add(new Row { Label = t, Header = true }); }
    Row R(string label, string file, string sec, string key) { Row r = new Row { Label = label, File = file, Section = sec, Key = key, On = "1", Off = "0" }; rows.Add(r); return r; }
    Row O(string label, string file, string sec, string key) { Row r = R(label, file, sec, key); r.Opt = true; return r; }
    // (opt 2026-12-03) the rows shown: a bundle row (O) only when its ini is in the game, a header only with a row under it.
    // Built at the start, at each opening and every 2 s while open; the selected row stays selected.
    bool Installed(string file)
    {
        // The FOMOD stock-phone choice leaves an off switch for the renderer.
        // That config alone does not mean the optional app is installed.
        if (!File.Exists(Path.Combine(dir,file))) return false;
        if (!file.Equals(@"scripts\iFruitOS.ini",StringComparison.OrdinalIgnoreCase)) return true;
        return File.Exists(Path.Combine(dir,@"scripts\iFruitOS.net.dll")) || File.Exists(Path.Combine(dir,@"scripts\iFruitOS.cs"));
    }
    // Subpage of Options. Keep navigation rows out of the phone's boolean API and its stable row IDs.
    const string WinterFile = @"VIWinter\VIWinter.ini";
    readonly Row winterLink = new Row { Label="Winter and Christmas" };
    readonly Row master = new Row { Label="Everything off", Key="Enabled", Off="0", Choices=new string[]{"0","1"} };
    readonly List<Row> groups = new List<Row>();
    readonly Dictionary<string,Row> controls = new Dictionary<string,Row>(StringComparer.OrdinalIgnoreCase);
    Row group;
    WinterIni settings;
    bool winterOpen;
    string notice;
    double noticeUntil;
    // The winter switch this game was started with: flat snow, bare trees, rink and adverts follow it, not the menu. Kept with the process, because the scripts start again at every load.
    string atStart { get { return Environment.GetEnvironmentVariable("IV6_WINTER_START"); } }
    void WinterStart() { try { if (atStart == null && HasWinter()) Environment.SetEnvironmentVariable("IV6_WINTER_START", new WinterIni(WinterPath).Get("Enabled", "0") == "1" ? "1" : "0"); } catch (Exception e) { Log("winter options: " + e.Message); } }
    // What still waits for the next start: null = nothing, "1" = winter comes, "0" = it goes. The card stays beside the menu as long as that is so.
    string winterDue; bool winterTold;
    void WinterCard(System.Text.StringBuilder ui, float x, float y)
    {
        bool on = winterDue == "1"; string c = " 9 226 227 232 1 0|";
        ui.Append("P " + N(x) + " " + N(y) + " 300 150 14 14 18 0.92 10\n");
        ui.Append("P " + N(x + 16) + " " + N(y + 34) + " 70 2 240 190 80 1 1\n");
        ui.Append("T " + N(x + 16) + " " + N(y + 21) + " 11 245 245 247 1 0|" + (on ? "Winter is on again" : "Winter is off") + "\n");
        ui.Append("T " + N(x + 16) + " " + N(y + 53) + c + (on ? "The snow comes back right away." : "The deep snow is gone right away.") + "\n");
        ui.Append("T " + N(x + 16) + " " + N(y + 73) + c + "Flat snow, bare trees, the ice rink and" + "\n");
        ui.Append("T " + N(x + 16) + " " + N(y + 90) + c + (on ? "the holiday adverts only come back" : "the holiday adverts only go away") + "\n");
        ui.Append("T " + N(x + 16) + " " + N(y + 107) + c + "the next time you start the game." + "\n");
        ui.Append("T " + N(x + 16) + " " + N(y + 132) + " 8.5 240 190 80 1 0|Restart GTA IV to finish\n");
    }
    string WinterPath { get { return Path.Combine(dir,WinterFile); } }
    bool HasWinter()
    {
        return File.Exists(WinterPath) && File.Exists(Path.Combine(dir,@"scripts\VIWinter.net.dll"))
            && File.Exists(Path.Combine(dir,"VIMinimap.asi")) && File.Exists(Path.Combine(dir,@"VIWinter\ground.bin"));
    }
    void W(string title) { groups.Add(new Row {Label=title, Children=new List<Row>()}); }
    void W(string key,string title,bool restart=false) { W(key,title,"1","0 1","Off|On",restart); }
    void W(string key,string title,string def,string choices,string format="",bool restart=false)
    {
        var row = new Row {Key=key,Label=title,Off=def,Choices=choices.Split(' '),Format=format,Restart=restart};
        groups[groups.Count-1].Children.Add(row);
        controls.Add(key,row);
    }
    void WinterRows()
    {
        groups.Clear(); controls.Clear();
        W("Snow");
        W("Season","Season","0","0 1 2 3 4","Winter all year|Living year|Spring|Summer|Autumn");
        W("SeasonDays","Length of a season","7","1 3 7 14 91","days in the game");
        W("Drift","Falling leaves and fireflies","1","0 1","Off|On");
        W("DepthCm","Snow depth","13","0 5 10 13 18 24 30","cm");
        W("MaxDepthCm","Depth limit","26","10 15 20 26 30 40","cm");
        W("Accumulation","Build-up","1","0 0.5 1 1.5 2 5 10","x");
        W("Density","Snow density","110","55 80 110 160 220 350");
        W("Displacement","Snow on the ground");
        W("WinterWetness","Wetness","0.8","0 0.25 0.5 0.8 1","%",true);
        W("WinterDeepParks","Deep snow in parks","1","0 0.5 1 1.5","x",true);
        W("UnploughedStreets","Unploughed side streets",true);
        W("PostDrifts","Drifts by posts",true);
        W("PropPhysics","Snow on moving props");
        W("RoadSurface","Slush and ice on roads",true);
        W("SlushLakes","Slush puddles",true);
        W("BlackIce","Black ice",true);
        W("WarmSpots","Warm patches",true);
        W("SnowGlitter","Glitter in the sun",true);
        W("RoofSnow","Roof and prop snow");
        W("BuildingSnow","Fitted snow on steps and sills",true);
        W("Icicles","Icicles",true);
        W("TreeShed","Snow falling from trees");
        W("TreeWind","Wind on trees");
        W("DryGrass","Winter grass");
        W("SmoothTrees","Smooth trees");
        W("CleanTrees","Clear leaf edges");
        W("FrozenWater","Frozen ponds",true);
        W("IceBreaks","Cracking ice",true);
        W("ShoreIce","Ice on the shore",true);
        W("TrackMemory","Keep old tracks",true);
        W("WinterTrackMap","Track map",true);
        W("SnowDepth","RTX snow relief",true);
        W("SunShadow","Sun shadows","1","0 0.25 0.5 0.75 1","%");
        W("SnowBounce","Light off snow (FF)","1","0 0.25 0.5 0.75 1 1.25 1.5 2");
        W("RtxBounce","Light off snow (RTX)","1","0 0.25 0.5 0.75 1","%");
        W("GroundBrightness","Snow brightness","0.925","0.5 0.75 0.925 1 1.2","%");
        W("LampLight","Light from lamps","0.34","0 0.17 0.34 0.5 0.75 1","%");
        W("RtxNightRelief","RTX night relief");
        W("OnlyOurSnow","Block seasonal snow");
        W("Weather");
        W("Snowfall","Snowfall","1","0 0.25 0.5 0.75 1 1.25 1.6","%");
        W("Blizzard","Blizzards","1","0 1 2","Off|Sometimes|Always");
        W("SnowFog","Snow fog","1","0 0.25 0.5 0.75 1","%");
        W("Overcast","Cloudy skies","0.35","0 0.2 0.35 0.5 0.75 1","%");
        W("Wind","Wind","0.53","-4 -2 -1 -0.53 0 0.25 0.53 1 2 4","x");
        W("WhiteDay","White winter day (FF)","1","0 0.25 0.5 0.75 1","%");
        W("Daylight","Winter daylight","1","0 0.25 0.5 0.75 1","%");
        W("DayTint","Neutral daylight","0.4","0 0.2 0.4 0.6 0.8 1","%");
        W("BlowingSnow","Blowing snow");
        W("RoofCurtains","Snow off roofs");
        W("FlakeTrails","Flake trails","0.015","0 0.005 0.015 0.025 0.04","Off|Short|Normal|Long|Longest");
        W("NightWarmth","RTX warm nights");
        W("RtxFog","RTX fog");
        W("RtxSun","RTX sunlight");
        W("RtxSky","RTX sky");
        W("RtxAir","RTX haze");
        W("RtxSparkles","RTX sparkles");
        W("RtxDayLight","RTX day exposure","0","-1 -0.5 0 0.5 1");
        W("RtxNightShade","RTX night shade","1.3","0 0.5 1 1.3 1.6 2");
        W("RtxDayFlakes","RTX day flakes","1.9","0 1 1.9 2.5 3");
        W("RtxNightFlakes","RTX night flakes","0.3","0 0.15 0.3 0.5 1");
        W("RtxSnowGlow","RTX snow glow","0.48","0 0.24 0.48 0.75 1","%");
        W("RtxPowderLight","RTX powder light","1","0 0.5 1 1.5","x");
        W("Christmas");
        W("Christmas","Decorations");
        W("SantaFigures","Santas and snowmen");
        W("Figures","Detailed figures",true);
        W("PlazaTree","Plaza tree");
        W("TreeLights","Tree lights");
        W("TreeShadows","Plaza shadows");
        W("Skaters","Ice skaters");
        W("VehicleAds","Holiday ads",true);
        W("WinterSounds","Winter sounds","0","0 1","Off|On");
        W("WinterSoundVolume","Winter sound volume","50","0 10 20 30 40 50 60 70 80 90 100");
        W("Windows and rooms");
        W("RealWindows","Real windows (FF)","0","0 1","Off|On");
        W("SkyInGlass","Sky in glass (FF)","0.35","0.05 0.2 0.35 0.6 1","%");
        W("WindowLight","Room lights (FF)","0.3","0 0.15 0.3 0.5 1","%");
        W("WindowSize","Smallest window (FF)","0","0 6 12 18 24 36 60","Default|6 px|12 px|18 px|24 px|36 px|60 px");
        W("WindowRooms","Holiday rooms","0","0 1","Off|On",true);
        W("BuildingFrost","Building frost",true);
        W("Cars");
        W("CarSnow","Snow on cars");
        W("TyreSpray","Tyre spray");
        W("CarGrime","Salt and dirt");
        W("CarLights","Soft car lights");
        W("WindowFrost","Icy windscreens");
        W("Wipers","Wipers");
        W("SnowHandling","Winter grip");
        W("SnowTyre","Tyres","auto","auto winter race drift off","Auto|Winter|Race|Drift|Off-road");
        W("SnowTraffic","Nearby cars","4","0 1 2 3 4 5 6");
        W("SnowPloughs","Snowploughs",true);
        W("RtxIceLight","RTX ice light","1","0 0.5 1 1.5","x");
        W("People");
        W("PeopleSnow","Snow on clothes");
        W("ColdBreath","Visible breath");
        W("NikoCold","Feel the cold");
        W("ColdHurts","Cold causes damage","0","0 1","Off|On");
        W("WinterWardrobe","Winter clothes");
        W("ColdIdles","Cold gestures");
        W("PeopleHabits","Winter habits");
        W("Shelter","Seek shelter");
        W("BlizzardWalk","Lean into wind");
        W("IcySteps","Slip on ice");
        W("LegSnow","Snow on legs");
        W("StepKick","Kick up snow");
        W("DeepSnowWalk","Slow in deep snow");
        W("HighKnees","Lift knees");
        W("PedFootprints","Footprints");
        W("BodyPress","Body prints");
        W("CoatClear","Brush off snow");
        W("SnowBlood","Blood on snow");
        W("Shovellers","Shovelling",true);
        W("SnowballFights","Snowball fights");
        W("Performance");
        W("@preset","Snow preset","High","Low Medium High");
        W("Quality","Snow detail","1","0.35 0.55 0.8 1 1.3","%");
        W("DetailDistance","View distance","1","0 1 1.5 2 2.5 3","x");
        W("FlakeCount","Flake detail","1","0 0.35 0.65 1 1.25","%");
        W("SnowRange","Snow distance","1","0.5 0.7 0.85 1 1.1","%");
        W("MapMemory","Extra map memory","6000","0 400 800 1500 3000 6000 9000 12000","MB",true);
        W("WarmStart","Load snow early",true);
        W("SideWork","Background work",true);
        W("FSRMode","Upscaling","0","0 1 2 3 4","Off|Native AA|Quality|Balanced|Performance");
        W("FSRFrameGeneration","Frame generation","0","0 1 2 3","Off|2x|3x|4x");
        W("Upscaler","Upscaler","0","0 1","AMD FSR|NVIDIA DLSS");
        W("RayTracing","Ray tracing","0","0 1 2 3","Off|Lamp shadows|Full|Path tracing");
        W("TextureFilter","Texture filtering","4","0 1 2 3 4","Game default|2x|4x|8x|16x");
        W("Sharpness","DLSS sharpness","3","0 1 2 3 4 5","Off|Low|Medium|Standard|High|Maximum");
        W("ClearDistance","Clear distant buildings","1","0 1","Off|On");
        W("RayEdges","Smooth edges with rays","1","0 1","Off|On");
        W("CarPaint","Real car paint","1","0 1","Off|On");
        W("Sky","Real sky and clouds","0","0 1","Off|On");
        W("LocalWeather","New York weather","1","0 1","Off|On");
        W("WindForces","Wind pushes cars and boats","1","0 1","Off|On");
        W("LivingWater","Living Water (moving waves)","0","0 1","Off|On");
        W("RtxFogGrid","RTX fog grid","8","0 4 8 12 16","Default|4|8|12|16",true);
        W("RtxCard","RTX graphics card","0","0 12 8","Full|12 GB|8 GB");
        W("RtxRays","RTX light rays","0.6","0 0.75 0.6","As in Remix|75%|60%");
        W("RtxLeafMaps","RTX opacity maps","0","0 1","Off|On");
        W("RtxCache","RTX bounce quality","0","0 1","As in Remix|Medium");
        W("RtxCarView","RTX car distance","0","0 1 1.25 1.5","Normal|1x|1.25x|1.5x");
        W("RtxPeopleView","RTX people distance","0","0 1 1.25 1.5","Normal|1x|1.25x|1.5x");
        W("RtxRoomsBehind","RTX rooms behind you","1","0 1","Off|On");
        W("SimplifyDecor","Simplify distant lights");
        W("DecorLights","RTX holiday lights","12","0 4 8 12 16");
        W("DecorNear","RTX close detail","12","6 8 12 16","m");
        W("DecorMid","RTX mid detail","40","20 30 40 48","m");
        W("DecorFar","RTX decor range","150","80 100 125 150 160","m");
        W("DecorDay","RTX daytime range","72","36 54 72 80","m");
        // Include new workers' switches from later packages. Never guess the range of an unknown slider.
        bool more=false;
        foreach(string key in settings.Keys)
        {
            string value=settings.Get(key,"");
            if(key.Equals("Enabled",StringComparison.OrdinalIgnoreCase)||controls.ContainsKey(key)||
               (value!="0"&&value!="1"))continue;
            if(!more){W("More");more=true;}
            W(key,Regex.Replace(key,"([a-z])([A-Z])","$1 $2"),true);
        }
        // What a package leaves out has no row: rooms without their files, the people of a later version without VIHeads.exe.
        // The rows stay in "controls", the presets ask for WindowSize.
        if(!File.Exists(Path.Combine(dir,@"RealWindows\windows.bin"))){
            Hide("RealWindows","WindowLight","WindowSize","RtxRoomsBehind");
            foreach(Row g in groups)if(g.Label=="Windows and rooms")g.Label="Windows";
        }
        if(!File.Exists(Path.Combine(dir,@"VIWinter\rooms.dds")))Hide("WindowRooms");
        if(!ShowFsr(dir,GetModuleHandleW("a_gta4-rtx.asi")!=IntPtr.Zero))Hide("FSRMode","FSRFrameGeneration","Upscaler","RayTracing","TextureFilter","Sharpness","ClearDistance","RayEdges","CarPaint","Sky","Drift");
        if(!File.Exists(Path.Combine(dir,"LivingWater.asi"))||GetModuleHandleW("a_gta4-rtx.asi")!=IntPtr.Zero)Hide("LocalWeather","WindForces","LivingWater");
        if(!File.Exists(Path.Combine(dir,@"VIWinter\VIHeads.exe")))Hide("BetterPeople","BetterHeads","BetterClothes","BetterHair","HairPhysics","FaceTame","HeadWay","Mouth","PeopleNear","PeopleNearRtx");
    }
    [System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet=System.Runtime.InteropServices.CharSet.Unicode)]
    static extern IntPtr GetModuleHandleW(string module);
    // FSR belongs to the 64-bit renderer of the Standard edition. Remix keeps DLSS.
    static bool ShowFsr(string root,bool remix)
    {
        if(remix||File.Exists(Path.Combine(root,"d3d9.dll")))return false;
        foreach(string file in new[]{"IV6Render64.exe","amd_fidelityfx_loader_vk.dll","amd_fidelityfx_upscaler_vk.dll","amd_fidelityfx_framegeneration_vk.dll"})
            if(!File.Exists(Path.Combine(root,"IV6Render64",file)))return false;
        return true;
    }
    void Hide(params string[] keys)
    {
        foreach(Row g in groups)g.Children.RemoveAll(r=>Array.IndexOf(keys,r.Key)>=0);
        groups.RemoveAll(g=>g.Children.Count==0);
    }
    // Presets only adjust live settings. Keep personal choices like weather and handling.
    static readonly string[] costs = { "Low   2 cars   35% flakes", "Medium   3 cars   65% flakes", "High   4 cars   100% flakes" };
    static readonly string[] budgets = {
        "Quality 0.55 0.8 1", "DetailDistance 1 1 1", "SnowTraffic 2 3 4",
        "FlakeCount 0.35 0.65 1", "SnowRange 0.7 0.85 1", "SunShadow 0 0.5 1",
        "WindowSize 36 18 0", "DecorLights 4 8 12", "DecorFar 80 125 150", "DecorDay 36 54 72"
    };
    int Preset()
    {
        for(int i=0;i<3;i++){
            bool same=true;
            foreach(string line in budgets){
                string[] p=line.Split(' ');
                if(settings.Get(p[0],controls[p[0]].Off)!=p[i+1]){same=false;break;}
            }
            if(same)return i;
        }
        return -1;
    }
    int Choice(Row r)
    {
        if(r.Key=="@preset")return Preset();
        return Array.IndexOf(r.Choices,settings.Get(r.Key,r.Off));
    }
    string Value(Row r)
    {
        if(r==winterLink)return "Open";
        if(r.Children!=null)return ">";
        if(r==master)return "Select";
        int i=Choice(r);
        if(r.Key=="@preset")return i<0?"Custom":r.Choices[i];
        string v=settings.Get(r.Key,r.Off);
        if(i<0)return v.Length<=10?v:"Custom";
        if(r.Format.Contains("|"))return r.Format.Split('|')[i];
        if(r.Format=="%")return (100*double.Parse(v,CultureInfo.InvariantCulture)).ToString("0.#",CultureInfo.InvariantCulture)+"%";
        return v+(r.Format=="x"?"x":r.Format.Length>0?" "+r.Format:"");
    }
    string Caption(Row r)
    {
        string t=r==master&&settings.Get("Enabled","0")!="1"?"Turn winter on":r.Label;
        if(winterOpen&&t.Length>27)t=t.Substring(0,24)+"...";
        return t+(r.Restart?"  (after restart)":"");
    }
    void ShowWinter(Row section, Row focus)
    {
        group=section; winterOpen=true; tab=1;
        vis.Clear();
        if(group==null){vis.AddRange(groups); vis.Add(master);}
        else vis.AddRange(group.Children);
        sel=Math.Max(0,vis.IndexOf(focus)); top=Math.Max(0,sel-Visible+1);
    }
    void LeaveWinter()
    {
        winterOpen=false; group=null; settings=null;
        vis.Clear(); sel=top=0; Refresh(); sel=Math.Max(0,vis.IndexOf(winterLink));
    }
    void WinterBack()
    {
        if(group==null)LeaveWinter();else ShowWinter(null,group);
    }
    void WinterError(Exception e)
    {
        Log("winter options: "+e.Message);
        notice="Cannot read or save winter settings";noticeUntil=now+3;
        if(winterOpen&&!HasWinter())LeaveWinter();
    }
    void WinterAction(Row r,int direction)
    {
        try{
            if(!HasWinter()){if(winterOpen)LeaveWinter();return;}
            settings=new WinterIni(WinterPath);
            if(r==winterLink){WinterRows();ShowWinter(null,null);return;}
            if(r.Children!=null){ShowWinter(r,null);return;}
            int i=Choice(r), count=r.Choices.Length;
            i=i<0?(direction>0?0:count-1):(i+direction+count)%count;
            var change=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
            if(r.Key=="@preset")foreach(string line in budgets){
                string[] p=line.Split(' ');change.Add(p[0],p[i+1]);
            }else change.Add(r.Key,r.Choices[i]);
            WinterStart();
            settings.Save(change);
            AppDomain.CurrentDomain.SetData("VI.WinterChanged",new object());
            settings=new WinterIni(WinterPath);
            Log("winter "+r.Key+" = "+r.Choices[i]);
            noticeUntil=0;
            if(r==master){winterDue=r.Choices[i]!=atStart?r.Choices[i]:null;winterTold=false;
                if(winterDue!=null){notice=winterDue=="1"?"Restart the game for flat snow, trees, rink, ads":"Restart the game: flat snow, trees, rink, ads go";noticeUntil=now+12;}Log("winter waits for the next start: "+(winterDue==null?"nothing":winterDue=="1"?"comes":"goes"));}
        }catch(Exception e){WinterError(e);}
    }
    void Activate(int direction)
    {
        if(sel>=vis.Count)return;
        Row r=vis[sel];if(r.Header)return;
        if(winterOpen||r==winterLink)WinterAction(r,direction);
        else {bool on=!IsOnCached(r);Set(r,on);if(r.Key=="Handset")state.Clear();else state[r.Key+r.File]=on;}
        Sound();
    }
    string WinterHint()
    {
        if(now<noticeUntil)return notice;
        if(!winterOpen)return "";
        if(vis[sel].Key=="@preset"){
            int i=Preset();return i<0?"Custom   Left or right to choose":costs[i];
        }
        if(group!=null&&group.Label=="Windows and rooms"&&vis[sel].Label.EndsWith("(FF)"))return "FusionFix only   Requires RealWindows";
        if(vis[sel]==master)return "Flat snow, trees, rink and ads need a restart";
        if(vis[sel].Key=="Christmas")return "Holiday ads change after restart";
        if(vis[sel].Key=="Season")return "Living year: starts with winter, then spring, summer, autumn   A new season comes with the next start";
        if(vis[sel].Key=="Drift")return "Leaves in autumn, petals in April, fireflies in June   Needs ray tracing and a season other than winter";
        if(vis[sel].Key=="SeasonDays")return "91 = the real calendar   Winter begins in December and its snow keeps growing";
        if(vis[sel].Key=="FSRMode")return "Native AA smooths edges, always on with ray tracing   The others draw smaller for more fps";
        if(vis[sel].Key=="FSRFrameGeneration")return "3x and 4x need DLSS and a GeForce RTX 50, other cards make 2x";
        if(vis[sel].Key=="Upscaler")return "DLSS is sharper   Needs a GeForce RTX card, else FSR does the work";
        if(vis[sel].Key=="RayTracing")return "Full: neon and lit walls light the street too   Needs a ray tracing card";
        if(vis[sel].Key=="CarPaint")return "Lacquer, metal flakes and true reflections   Needs ray tracing on Full";
        if(vis[sel].Key=="DetailDistance")return "1 like GTA IV   2 detailed further out, costs fps";
        if(vis[sel].Key=="RtxFogGrid")return "8 saved about 1.3 ms in an RTX test";
        if(settings.Get("Enabled","0")!="1")return "Winter is off   Turn it on in the main list";
        return group==null?"Enter / A   Open     Backspace / B   Back":"Left / right   Change     Backspace / B   Back";
    }

    void Refresh()
    {
        if(winterOpen){
            if(!HasWinter()){LeaveWinter();return;}
            try{settings=new WinterIni(WinterPath);}catch(Exception e){WinterError(e);}return;
        }
        Row cur = sel >= 0 && sel < vis.Count ? vis[sel] : null;
        Dictionary<string, bool> has = new Dictionary<string, bool>();
        List<Row> v = new List<Row>(); Row head = null;
        foreach (Row r in rows)
        {
            if (r.Header) { head = r; continue; }
            if (r.Opt) { bool h; if (!has.TryGetValue(r.File, out h)) { h = Installed(r.File); has[r.File] = h; } if (!h) continue; }
            if (head != null) { v.Add(head); head = null; }
            v.Add(r);
        }
        if(HasWinter())v.Insert(Math.Min(2,v.Count),winterLink);
        if (v.Count == vis.Count) { bool same = true; for (int i = 0; i < v.Count && same; i++) same = v[i] == vis[i]; if (same) return; }
        vis.Clear(); vis.AddRange(v);
        int at = cur != null ? vis.IndexOf(cur) : -1;
        sel = at >= 0 ? at : Math.Max(0, Math.Min(sel, vis.Count - 1));
        for (int i = 0; i < vis.Count && vis[sel].Header; i++) sel = (sel + 1) % vis.Count;
        top = Math.Max(0, Math.Min(top, vis.Count - Visible));
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss.fff ") + s + "\r\n"); } catch { } }
    bool Fg() { try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid == myPid; } catch { return false; } }
    bool Key(int vk) { return Fg() && (GetAsyncKeyState(vk) & 0x8000) != 0; }

    // ---- ini read / write (keeps every other line and the comment after the value)
    static readonly Regex KV = new Regex(@"^(\s*)([A-Za-z0-9_]+)(\s*=\s*)([^;\r\n]*?)(\s*(;.*)?)$");
    string Get(Row r)
    {
        string p = Path.Combine(dir, r.File); if (!File.Exists(p)) return null;
        string sec = null;
        foreach (string ln in File.ReadAllLines(p))
        {
            string tl = ln.Trim(); if (tl.StartsWith("[")) { sec = tl.Trim('[', ']'); continue; }
            Match m = KV.Match(ln); if (!m.Success) continue;
            if (r.Section != null && !string.Equals(sec, r.Section, StringComparison.OrdinalIgnoreCase)) continue;
            if (string.Equals(m.Groups[2].Value, r.Key, StringComparison.OrdinalIgnoreCase)) return m.Groups[4].Value.Trim();
        }
        return null;
    }
    bool IsOn(Row r)
    {
        string v = Get(r); if (r.Key=="Handset") return string.Equals(string.IsNullOrEmpty(v)?"iFruit":v,r.On,StringComparison.OrdinalIgnoreCase); if (v == null) return !r.DefOff;                 // a missing switch is on (every default is) - but a DefOff one
        v = v.ToLowerInvariant();
        if (r.On != "1") { double d0; if (!double.TryParse(r.On, NumberStyles.Float, CultureInfo.InvariantCulture, out d0)) return v.Length > 0 && v != r.Off.ToLowerInvariant(); }      // (1.2 theme) a word switch: anything but its off word
        if (r.On != "1") { double d; return double.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out d) ? d > 0 : true; }
        return v == "1" || v == "true" || v == "on" || v == "yes";
    }
    void Set(Row r, bool on)
    {
        string p = Path.Combine(dir, r.File); string val = on ? r.On : r.Off;
        // (1207) an optional row whose ini is not in the game must never be created here: a stub with one key makes its
        // owner fall back to every other default (the switch then "does nothing" and everything else silently changes)
        if (r.Opt && !File.Exists(p)) { Log("write refused: " + r.File + " is not in the game (optional row, " + r.Key + ")"); return; }
        var lines = new List<string>(File.Exists(p) ? File.ReadAllLines(p) : new string[0]);
        string sec = null; int secLine = -1, lastInSec = -1; bool done = false;
        for (int i = 0; i < lines.Count; i++)
        {
            string tl = lines[i].Trim();
            if (tl.StartsWith("[")) { sec = tl.Trim('[', ']'); if (r.Section != null && string.Equals(sec, r.Section, StringComparison.OrdinalIgnoreCase)) { secLine = i; lastInSec = i; } continue; }
            bool inSec = r.Section == null || string.Equals(sec, r.Section, StringComparison.OrdinalIgnoreCase);
            if (inSec && secLine >= 0 && tl.Length > 0) lastInSec = i;
            Match m = KV.Match(lines[i]); if (!m.Success || !inSec) continue;
            if (string.Equals(m.Groups[2].Value, r.Key, StringComparison.OrdinalIgnoreCase))
            {
                string pad = m.Groups[4].Value.Length > val.Length ? new string(' ', m.Groups[4].Value.Length - val.Length) : "";
                lines[i] = m.Groups[1].Value + m.Groups[2].Value + m.Groups[3].Value + val + pad + m.Groups[5].Value; done = true; break;
            }
        }
        if (!done)
        {
            string add = r.Key + " = " + val;
            if (r.Section == null) lines.Add(add);
            else if (secLine >= 0) lines.Insert(lastInSec + 1, add);
            else { lines.Add(""); lines.Add("[" + r.Section + "]"); lines.Add(add); }
        }
        try { File.WriteAllLines(p, lines.ToArray()); Disk.Wrote(p); Log(r.Label + ": " + (on ? "on" : "off") + " (" + r.File + " " + r.Key + " = " + val + ")"); }
        catch (Exception ex) { Log("write " + p + ": " + ex.Message); }
    }

    void OnTick(object sender, EventArgs e) { try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); } Pace(open || sweep != null); }
    void Frame()
    {
        now = sw.Elapsed.TotalSeconds;
        XPad pad = new XPad(); if (!padBroken) { try { XState st; if (PadAny(out st)) pad = st.pad; } catch { padBroken = true; } }
        if (now >= menuIniAt) { menuIniAt = now + 2.0; ReadMenuIni(); }
        bool v = MenuKey != 0 && Key(MenuKey), back = MenuPad != 0 && (pad.buttons & MenuPad) != 0;
        TestHook();
        if (!open)
        {
            if (v) { if (holdSince < 0) holdSince = now; else if (now - holdSince > 0.8) { Open(pad.buttons); holdSince = 1e9; } } else holdSince = -1;
            if (back) { if (padHoldSince < 0) padHoldSince = now; else if (now - padHoldSince > 0.8) { Open(pad.buttons); padHoldSince = 1e9; } } else padHoldSince = -1;
            return;
        }
        // in the menu
        try { Function.Call("SET_PLAYER_CONTROL", Player, false); } catch { }
        try { Function.Call("HIDE_HELP_TEXT_THIS_FRAME"); } catch { }      // (1210) GTA IV's help box sat on the panel's tabs
        bool[] k = { Key(0x26) || (pad.buttons & 0x0001) != 0, Key(0x28) || (pad.buttons & 0x0002) != 0, Key(0x0D) || Key(0x20) || (pad.buttons & 0x1000) != 0,
                     Key(0x25) || Key(0x27) || (pad.buttons & 0x000C) != 0, Key(0x08) || (pad.buttons & 0x2000) != 0, v && holdSince < 0,
                     Key(0x51) || (pad.buttons & 0x0100) != 0, Key(0x45) || (pad.buttons & 0x0200) != 0 };
        bool[] press = new bool[8];
        for (int i = 0; i < 8; i++) { press[i] = k[i] && !prev[i]; prev[i] = k[i]; }
        if (press[6] || press[7]) {
            if(winterOpen){
                int i=groups.IndexOf(group),n=groups.Count;
                ShowWinter(groups[i<0?(press[6]?n-1:0):(i+n+(press[6]?-1:1))%n],null);
            }else tab = tab == 0 ? 1 : 0;
            Sound();
        }       // Q / E, LB / RB: the other tab
        if (tab == 0) { press[0] = press[1] = press[2] = press[3] = false; k[0] = k[1] = false; }      // SKILLS: nothing to move or switch
        if ((k[0] || k[1]) && now > repeatAt && !press[0] && !press[1]) { press[0] = k[0]; press[1] = k[1]; repeatAt = now + 0.09; }   // held: repeat
        if (press[0] || press[1]) { if (press[0] || press[1]) repeatAt = Math.Max(repeatAt, now + 0.35); Move(press[0] ? -1 : 1); }
        if(press[2]||press[3])Activate(Key(0x25)||(pad.buttons&0x0004)!=0?-1:1);
        if(press[5]||press[4]&&!winterOpen){Close();return;}
        if(press[4]){WinterBack();Sound();}
        if (!v) holdSince = -1;
        if (now > readAt) { readAt = now + 1.0; state.Clear(); }
        if (now > visAt) { visAt = now + 2.0; Refresh(); }      // (opt) a script's ini added / removed while open
        Draw();
    }
    // Every script has a thread of its own: handing it the turn and asking the same questions cost the game's thread 0.05 to 0.17 ms in every frame, also with
    // nothing to do. With nothing near it looks 27 times a second instead; the moment there is something it is back to every frame.
    int quietAt = 0;
    void Pace(bool busy) { int t = Environment.TickCount; if (busy) quietAt = t; int w = unchecked((uint)(t - quietAt)) < 1500u ? 0 : 37; if (Interval != w) Interval = w; }
    bool IsOnCached(Row r) { bool b; string id = r.Key + r.File + (r.Key=="Handset" ? r.On : ""); if (!state.TryGetValue(id, out b)) { b = IsOn(r); state[id] = b; } return b; }
    void Move(int d) { int n = vis.Count; if (n == 0) return; for (int i = 0; i < n; i++) { sel = (sel + d + n) % n; if (!vis[sel].Header) break; } Sound(); }
    void Sound() { try { Function.Call("PLAY_SOUND_FRONTEND", -1, "FRONTEND_MENU_HIGHLIGHT_DOWN_UP"); } catch { } }
    void Open(ushort held = 0) { open = true; state.Clear(); Refresh(); visAt = now + 2.0; for (int i = 0; i < 8; i++) prev[i] = true; prev[6]=Key(0x51) || (held&0x0100)!=0; prev[7]=Key(0x45) || (held&0x0200)!=0; try { AppDomain.CurrentDomain.SetData("VI.Menu", true); } catch { } Log("open"); }
    void Close() { if(winterOpen)LeaveWinter(); open = false;
        if(winterDue!=null&&!winterTold){winterTold=true;string t=winterDue=="1"?"Winter is on again|Restart GTA IV for the flat snow, bare trees, ice rink and holiday adverts":"Winter is off|Restart GTA IV to remove the flat snow, bare trees, ice rink and holiday adverts";
            try{AppDomain d=AppDomain.CurrentDomain;object a=d.GetData("VIHud.Alive");if(a is int&&Math.Abs(unchecked(Environment.TickCount-(int)a))<2000)d.SetData("VI.NoticeQ",(d.GetData("VI.NoticeQ") as string??"")+t+"\n");else Game.DisplayText(t.Replace("|",". "),8000);}catch{}}
 try { Function.Call("SET_PLAYER_CONTROL", Player, true); AppDomain.CurrentDomain.SetData("VI.Menu", false); } catch { } holdSince = 1e9; Log("close"); }

    // ---- drawing: a list on the left, 13 rows at a time (theirs), ON / OFF pills
    const int Visible = 13;
    static string Tabs(float x, float y, int tab)
    {
        var b = new System.Text.StringBuilder();
        b.Append("T " + N(x + 16f) + " " + N(y + 24f) + " 11 " + (tab == 0 ? "245 245 247 1" : "130 132 140 1") + " 0|SKILLS\n");
        b.Append("T " + N(x + 106f) + " " + N(y + 24f) + " 11 " + (tab == 1 ? "245 245 247 1" : "130 132 140 1") + " 0|OPTIONS\n");
        b.Append("P " + N(tab == 0 ? x + 16f : x + 106f) + " " + N(y + 34f) + " " + (tab == 0 ? "54" : "70") + " 2 120 200 132 1 1\n");
        b.Append("K " + N(x + 260f) + " " + N(y + 24f) + " 7|Q\n"); b.Append("K " + N(x + 290f) + " " + N(y + 24f) + " 7|E\n");
        return b.ToString();
    }
    void DrawSkills()
    {
        int[] lv = null; float[] fr = null; string[] nm = null; bool honorOn = false, taichiOn = false; int honor = 0;
        try
        {
            AppDomain d = AppDomain.CurrentDomain; lv = d.GetData("VISkills.levels") as int[]; fr = d.GetData("VISkills.fracs") as float[]; nm = d.GetData("VISkills.names") as string[];
            object o = d.GetData("VISkills.honorOn"); honorOn = o is bool && (bool)o; o = d.GetData("VISkills.honorValue"); if (o is int) honor = (int)o;
            o = d.GetData("VISkills.taichiOn"); taichiOn = o is bool && (bool)o;
        }
        catch { }
        var ui = new System.Text.StringBuilder();
        float x = 14f, y = 96f, w = 330f, rowH = 33f;
        int n = lv != null && nm != null ? Math.Min(lv.Length, nm.Length) : 0;
        float h = 52f + (n > 0 ? n * rowH : 30f) + (honorOn ? 64f : 0f) + (taichiOn && n > 0 ? 38f : 0f) + 34f;
        ui.Append("P " + N(x) + " " + N(y) + " " + N(w) + " " + N(h) + " 14 14 18 0.84 10\n");
        ui.Append(Tabs(x, y, 0));
        float cy = y + 56f;
        if (n == 0) { ui.Append("T " + N(x + 16f) + " " + N(cy + 10f) + " 9 200 202 210 1 0|Skills are off (OPTIONS: Skills)\n"); cy += 30f; }
        for (int i = 0; i < n; i++)
        {
            // the level as GTA shows a stat: 10 segments filled up to it
            int L = Math.Max(0, Math.Min(100, lv[i]));
            ui.Append("T " + N(x + 16f) + " " + N(cy + 6f) + " 9 225 226 232 1 0|" + nm[i] + "\n");
            ui.Append("T " + N(x + w - 16f) + " " + N(cy + 6f) + " 9.5 245 245 247 1 2|" + L + "\n");
            float sx0 = x + 16f, segW = (w - 32f - 9f * 3f) / 10f;
            for (int k = 0; k < 10; k++)
            {
                float fill = Math.Max(0f, Math.Min(1f, (L - k * 10) / 10f)), sxk = sx0 + k * (segW + 3f);
                ui.Append("P " + N(sxk) + " " + N(cy + 15f) + " " + N(segW) + " 5 62 62 68 0.95 1.5\n");
                if (fill > 0f) ui.Append("P " + N(sxk) + " " + N(cy + 15f) + " " + N(segW * fill) + " 5 120 200 132 1 1.5\n");
            }
            cy += rowH;
        }
        if (honorOn)
        {
            // (2026-12-09) GTA 6's criminal profile (VI Skills): the face, the profile's name in its colour, what it means
            string word = "Professional", icon = "sg_cp_professional", says = ""; int tier = 0;
            try
            {
                AppDomain d = AppDomain.CurrentDomain; object o = d.GetData("VISkills.profileName"); if (o is string) word = (string)o;
                o = d.GetData("VISkills.profileIcon"); if (o is string) icon = (string)o; o = d.GetData("VISkills.profileSays"); if (o is string) says = (string)o;
                o = d.GetData("VISkills.profile"); if (o is int) tier = (int)o;
            }
            catch { }
            string[] cols = { "248 214 120", "236 150 80", "190 120 236", "206 204 240", "176 184 204" };
            cy += 6f;
            ui.Append("S " + N(x + 32f) + " " + N(cy + 22f) + " 40 255 255 255 1|" + icon + "\n");
            ui.Append("T " + N(x + 58f) + " " + N(cy + 9f) + " 8 170 172 180 1 0|CRIMINAL PROFILE\n");
            ui.Append("T " + N(x + 58f) + " " + N(cy + 27f) + " 11 " + cols[Math.Max(0, Math.Min(4, tier))] + " 1 0|" + word + "\n");
            if (says.Length > 0) ui.Append("T " + N(x + 58f) + " " + N(cy + 44f) + " 7.5 190 192 200 1 20|" + says + "\n");
            cy += 58f;
        }
        if (taichiOn && n > 0)
        {
            ui.Append("T " + N(x + 16f) + " " + N(cy + 8f) + " 7.5 170 172 180 1 0|Tai Chi in Middle Park, Meadows Park or\n");
            ui.Append("T " + N(x + 16f) + " " + N(cy + 22f) + " 7.5 170 172 180 1 0|Castle Gardens trains Health (hold E there)\n");
            cy += 38f;
        }
        ui.Append("K " + N(x + 16f) + " " + N(y + h - 17f) + " 7.5|Backspace\n");
        ui.Append("T " + N(x + 104f) + " " + N(y + h - 17f) + " 8 200 202 210 1 0|Close\n");      // (w1634) at 4:3 the key pill (text scales with the height) reached x+97 and hid the C
        try { MM_UI(5, ui.ToString()); } catch (Exception ex) { uiOk = false; Log("MM_UI: " + ex.Message); }
    }
    void Draw()
    {
        if (tab == 0 && uiOk) { DrawSkills(); return; }
        if (sel < top + 1) top = Math.Max(0, sel - 1); if (sel > top + Visible - 2) top = Math.Min(Math.Max(0, vis.Count - Visible), sel - Visible + 2);
        if (uiOk)
        {
            var ui = new System.Text.StringBuilder();
            float x = 14f, y = 96f, w = winterOpen ? 420f : 330f, rowH = 27f, h = 50f + Visible * rowH + 34f;
            ui.Append("P " + N(x) + " " + N(y) + " " + N(w) + " " + N(h) + " 14 14 18 0.84 10\n");
            if(winterOpen){
                ui.Append("T "+N(x+16)+" "+N(y+22)+" 11 245 245 247 1 0|"+(group==null?"Winter and Christmas":group.Label)+"\n");
                ui.Append("P "+N(x+16)+" "+N(y+34)+" 70 2 120 200 132 1 1\n");
                string status=settings.Get("Enabled","0")=="1"?"Winter on":"Winter off";
                ui.Append("T "+N(x+w-62)+" "+N(y+22)+" 8 170 178 186 1 1|"+status+"\n");
            }else ui.Append(Tabs(x, y, 1));
            for (int i = 0; i < Visible && top + i < vis.Count; i++)
            {
                Row r = vis[top + i]; float ry = y + 50f + i * rowH;
                if (r.Header) { ui.Append("T " + N(x + 16f) + " " + N(ry + 12f) + " 7.5 150 152 160 1 0|" + r.Label + "\n"); continue; }
                bool s = top + i == sel;
                if (s) ui.Append("P " + N(x + 8f) + " " + N(ry + 1f) + " " + N(w - 16f) + " " + N(rowH - 2f) + " 236 236 238 0.95 6\n");
                ui.Append("T " + N(x + 18f) + " " + N(ry + 13f) + " 9 " + (s ? "24 25 28" : "232 232 236") + " 1 0|" + Caption(r) + "\n");
                if(winterOpen||r==winterLink){
                    string val=Value(r);
                    bool lit=val!="Off"&&val!="Turn off";
                    ui.Append("P "+N(x+w-99)+" "+N(ry+5)+" 81 17 "+(lit?"120 200 132":"90 90 96")+" 1 8\n");
                    ui.Append("T "+N(x+w-58.5f)+" "+N(ry+13.5f)+" 7.5 "+(lit?"14 30 18":"235 235 238")+" 1 1|"+val+"\n");
                    continue;
                }
                bool on=IsOnCached(r);
                ui.Append("P " + N(x + w - 62f) + " " + N(ry + 5f) + " 44 17 " + (on ? "120 200 132" : "90 90 96") + " 1 8\n");
                ui.Append("T " + N(x + w - 40f) + " " + N(ry + 13.5f) + " 7.5 " + (on ? "14 30 18" : "235 235 238") + " 1 1|" + (on ? "ON" : "OFF") + "\n");
            }
            if (vis.Count > Visible)                                         // scroll bar
            {
                float th = Visible * rowH, bh = th * Visible / vis.Count, by = y + 50f + th * top / vis.Count;
                ui.Append("P " + N(x + w - 6f) + " " + N(y + 50f) + " 3 " + N(th) + " 70 70 76 0.8 1.5\n");
                ui.Append("P " + N(x + w - 6f) + " " + N(by) + " 3 " + N(bh) + " 220 220 224 1 1.5\n");
            }
            if(winterOpen||now<noticeUntil)ui.Append("T "+N(x+16)+" "+N(y+h-17)+" 8 200 202 210 1 0|"+WinterHint()+"\n");
            else {
            ui.Append("K " + N(x + 16f) + " " + N(y + h - 17f) + " 7.5|Enter\n");      // Enter / Space / Left / Right
            ui.Append("T " + N(x + 62f) + " " + N(y + h - 17f) + " 8 200 202 210 1 0|Switch\n");
            ui.Append("K " + N(x + 120f) + " " + N(y + h - 17f) + " 7.5|Backspace\n");
            ui.Append("T " + N(x + 208f) + " " + N(y + h - 17f) + " 8 200 202 210 1 0|Close\n");
            }
            if(winterDue!=null)WinterCard(ui,x+w+12f,y);
            try { MM_UI(5, ui.ToString()); return; } catch (Exception ex) { uiOk = false; Log("MM_UI: " + ex.Message); }
        }
        // fallback: the game's text
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        float fx = 0.03f, fy = 0.13f, fw = winterOpen ? 0.42f : 0.3f, fr = 0.034f;
        Function.Call("DRAW_RECT", fx + fw / 2f, fy + (Visible + 2) * fr / 2f, fw, (Visible + 2) * fr, 14, 14, 18, 215);
        Txt(winterOpen?(group==null?"Winter and Christmas":group.Label):"HUD OPTIONS", fx + 0.01f, fy + 0.005f, 0.32f, 245);
        for (int i = 0; i < Visible && top + i < vis.Count; i++)
        {
            Row r = vis[top + i]; float ry = fy + (i + 1) * fr + 0.01f;
            if (top + i == sel) Function.Call("DRAW_RECT", fx + fw / 2f, ry + fr / 2f - 0.003f, fw - 0.01f, fr - 0.004f, 236, 236, 238, 230);
            Txt(r.Header ? r.Label : Caption(r) + "   " + (winterOpen||r==winterLink?Value(r):IsOnCached(r) ? "ON" : "OFF"), fx + 0.012f, ry, r.Header ? 0.22f : 0.26f, top + i == sel ? 30 : 230);
        }
        if(winterOpen||now<noticeUntil)Txt(WinterHint(),fx+.01f,fy+(Visible+1)*fr,.21f,220);
    }
    static string N(float v) { return v.ToString("0.##", CultureInfo.InvariantCulture); }
    void Txt(string s, float x, float y, float sc, int g)
    {
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", g, g, g + 2, 255);
        Function.Call("SET_TEXT_CENTRE", false); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0); Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y, "STRING", s);
    }

    // test hook (<game>\vioptions_test.txt, re-read when it changes): "open", "close", "down N", "up N", "toggle"
    DateTime testStamp;
    List<Row> sweep; readonly Dictionary<Row, bool> snap = new Dictionary<Row, bool>(); bool sweepOff; double sweepAt, sweepGap = 0.4;
    int testLook;
    void TestHook()
    {
        if (sweep != null && now >= sweepAt)
        {      // one row per gap, as a player going down the list
            if (sweep.Count == 0) { sweep = null; Log("test: sweep done"); }
            else
            {
                Row r = sweep[0]; sweep.RemoveAt(0); sweepAt = now + sweepGap; bool want = false;
                if (!sweepOff) { if (!snap.TryGetValue(r, out want)) want = true; }
                if (IsOn(r) != want) { Set(r, want); state.Clear(); }
            }
        }
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(dir, "vioptions_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            foreach (string raw in File.ReadAllLines(p))
            {
                string[] a = raw.Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue; Log("test: " + raw.Trim());
                if (a[0] == "open") Open(); if (a[0] == "close") Close();
                if (a[0] == "tab") tab = int.Parse(a[1]);
                if (a[0] == "down") for (int i = 0; i < int.Parse(a[1]); i++) Move(1);
                if (a[0] == "up") for (int i = 0; i < int.Parse(a[1]); i++) Move(-1);
                if(a[0]=="toggle")Activate(1);
                if(a[0]=="back"&&winterOpen)WinterBack();
                if(a[0]=="winter"&&a.Length>1){
                    if(!open)Open();
                    if(!winterOpen){tab=1;sel=vis.IndexOf(winterLink);if(sel<0){sel=0;continue;}Activate(1);}
                    if(!winterOpen)continue;
                    if(a[1]=="open"){ShowWinter(null,null);continue;}
                    if(a[1]=="Enabled")ShowWinter(null,master);
                    else{
                        Row r;if(!controls.TryGetValue(a[1],out r))continue;
                        ShowWinter(groups.Find(g=>g.Children.Contains(r)),r);
                    }
                    if(a.Length>2)Activate(a[2]=="left"?-1:1);
                }
                if (a[0] == "alloff" || a[0] == "allback") { if(winterOpen)LeaveWinter(); Refresh(); sweep = new List<Row>(); foreach (Row r in vis) if (!r.Header&&r!=winterLink) sweep.Add(r); if (a[0] == "alloff") { snap.Clear(); foreach (Row r in sweep) snap[r] = IsOn(r); sweep.Reverse(); } sweepOff = a[0] == "alloff"; sweepGap = a.Length > 1 ? double.Parse(a[1], CultureInfo.InvariantCulture) : 0.4; sweepAt = now; Log("test: " + a[0] + " over " + sweep.Count + " rows"); }      // (pk1 2026-12-03) every switch off one by one (sub-switches first), then back as they were
                if (a[0] == "row") { string lab = raw.Trim().Substring(4).Trim(); Refresh(); int k = vis.FindIndex(x => !x.Header && x.Label == lab); if (k >= 0) { sel = k; top = Math.Max(0, Math.Min(sel - 2, vis.Count - Visible)); Log("test: row " + lab + " = " + (winterOpen||vis[k]==winterLink?Value(vis[k]):IsOn(vis[k]) ? "on" : "off")); } else Log("test: no row " + lab); }      // (opt 2026-12-03)
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
}

// Keep the exact spacing, comments, unknown keys, other sections, newline style and UTF-8 BOM.
// Replace once per action, including presets. Also breaks a hard link to a staging base safely.
internal sealed class WinterIni
{
    static readonly Regex Entry = new Regex(@"^(\s*([A-Za-z0-9_]+)\s*=\s*)([^;#\r\n]*?)(\s*(?:[;#].*)?)$");
    readonly string path, newline;
    readonly bool bom;
    readonly string[] lines;
    readonly Dictionary<string, string> values = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
    readonly List<int> entries = new List<int>();
    int end = -1;
    public WinterIni(string file)
    {
        path = file;
        byte[] b = File.ReadAllBytes(path);
        bom = b.Length >= 3 && b[0] == 239 && b[1] == 187 && b[2] == 191;
        // A one-byte mapping preserves even legacy code-page comments. All edited tokens are ASCII.
        string raw = System.Text.Encoding.GetEncoding(28591).GetString(b, bom ? 3 : 0, b.Length - (bom ? 3 : 0));
        newline = raw.Contains("\r\n") ? "\r\n" : "\n";
        lines = Regex.Split(raw, @"(\r\n|\n)");
        bool inside = false;
        for (int i = 0; i < lines.Length; i += 2)
        {
            string text = lines[i].Split(';','#')[0].Trim();
            if (text.StartsWith("[")) inside = text.Equals("[Winter]", StringComparison.OrdinalIgnoreCase);
            if (!inside) continue;
            end = i;
            Match m = Entry.Match(lines[i]);
            if (!m.Success) continue;
            entries.Add(i);
            values[m.Groups[2].Value] = m.Groups[3].Value;
        }
        if (end < 0) throw new InvalidDataException("Missing [Winter] section");
    }
    public IEnumerable<string> Keys { get { return values.Keys; } }
    public string Get(string key, string fallback)
    {
        string value;
        return values.TryGetValue(key, out value) ? value : fallback;
    }
    public void Save(Dictionary<string,string> changes)
    {
        var missing = new Dictionary<string,string>(changes, StringComparer.OrdinalIgnoreCase);
        foreach (int i in entries)
        {
            Match m = Entry.Match(lines[i]);
            string key = m.Groups[2].Value, next;
            if (!changes.TryGetValue(key, out next)) continue;
            lines[i] = m.Groups[1].Value + next + m.Groups[4].Value;
            missing.Remove(key);
        }
        foreach (var pair in missing)
        {
            if (end == lines.Length - 1 && lines[end] == "") lines[end] = pair.Key + "=" + pair.Value + newline;
            else lines[end] += newline + pair.Key + "=" + pair.Value;
        }
        string tmp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            File.WriteAllBytes(tmp, System.Text.Encoding.GetEncoding(28591).GetBytes((bom ? "\u00ef\u00bb\u00bf" : "") + String.Concat(lines)));
            File.Replace(tmp, path, null); Disk.Wrote(path);
        }
        finally { if (File.Exists(tmp)) File.Delete(tmp); }
    }
}
