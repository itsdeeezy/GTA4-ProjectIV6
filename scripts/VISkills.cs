// VI Skills for GTA IV (ScriptHookDotNet): the GTA VI-Inspired HUD's skills (vice_hud skills.lua) and honor (qbx_honor).
// SKILLS - each its own XP, levels 0..100 (XP to the next level = 100 + 18 x level), everyone starts at 50 ("an average
// character", plays exactly stock). XP from what you do, at their rates:
//   Stamina   0.5 / metre sprinted     -> VI HUD's sprint bar lasts 7 + 16 x level/100 seconds
//   Health    0.35 / metre jogged, Tai Chi sets (their gym)  -> up to +60 max health at 100
//   Strength 12 / melee hit landed   Shooting 6 / shot on target   Stealth 2 / metre crouched
//   Driving  0.1 / metre driven (not for 5 s after a crash)   Flying 4 / second airborne   Lung 6 / second swimming
//   Levels are published for other mods (AppDomain "VISkills.<id>", int). A level up shows a card at the top.
//   The list is the VI menu's SKILLS tab (hold V). Tai Chi: hold E standing in the parks (amb@park_taichi).
// CRIMINAL PROFILE (GTA 6's, 2026-12-09 - was "honor" with Angel / Devil faces): a hidden -100..100 score from 0 moves with
//   what you do - killed a bystander -8, killed a police officer -15, complied with police +3 (arrested without a
//   fight), greeted a stranger +1 (G next to someone, 3 min apart, 6 a session), antagonised a civilian -2 (hold G, 45 s apart,
//   8 a session); killing someone who attacked you in the last 25 s, or who was armed, costs nothing. 2 min without trouble
//   and no wanted level win it back, 1 a minute, up to 0. GTA 6's five profiles from it (ini HardenedAt / ViolentAt / PsychoAt):
//     Professional (> -20, you start here), Hardened, Violent, Psycho (<= -70: the cops won't take your surrender - VI HUD -
//     and people on foot run from you), Irredeemable: Psycho for IrredeemableMinutes (16) of play - the face cracks three
//     times as the warning, then shatters, and that is for good (IrredeemableMinutes = 0: never).
//   Focus (the Shooting skill) from the profile: Professional / Hardened - kind acts (a greeting) and takedowns that leave
//   them alive; Violent / Psycho - headshots (Gunplay counts them); Irredeemable - none.
//   A change shows as GTA 6's progress card (VI HUD, bottom right): the face in a ring that fills as the profile darkens.
// State: scripts\VISkills.state (outside the save, like VI Bank).
using System;
using System.IO;
using System.Diagnostics;
using System.Globalization;
using System.Collections.Generic;
using GTA;
using GTA.Native;

public class VISkills : Script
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
    static readonly string[] Ids = { "stamina", "health", "strength", "shooting", "stealth", "driving", "flying", "lung" };
    static readonly string[] Labels = { "Stamina", "Health", "Strength", "Shooting", "Stealth", "Driving", "Flying", "Lung capacity" };
    readonly long[] xp = new long[8]; readonly int[] level = new int[8];
    // (1209, Nexus P5 "the criminal profile: angel / devil / broken devil, and at the broken one people run from you")
    bool BrokenFlee = true; float FleeRange = 9f; double fleeAt; int fleeSaid; readonly Dictionary<int, double> fled = new Dictionary<int, double>();
    // (2026-12-09) GTA 6's criminal profile (his link: GAMES.GG, "Every criminal profile in GTA 6, explained")
    int HardenedAt = -20, ViolentAt = -45, PsychoAt = -70; float IrredeemableMinutes = 16f, RecoverPerMinute = 1f;
    bool irredeemable; double psychoSecs, recoverAcc, lastBadAt = -999, crackLogAt; int cracksShown, profShown = -1, headSeen = -1;
    readonly List<KeyValuePair<Ped, double>> takedowns = new List<KeyValuePair<Ped, double>>(); double takedownCheck;
    static readonly string[] ProfileNames = { "Professional", "Hardened", "Violent", "Psycho", "Irredeemable" };
    static readonly string[] ProfileSays = { "Clean jobs. Wound, don't kill, stay unseen", "You use force when the job needs it",
        "Killing is your answer. Headshots build Focus", "Chaos. The cops won't take your surrender", "There is no way back. No Focus bonus" };
    static readonly int[,] ProfileCol = { { 248, 214, 120 }, { 236, 150, 80 }, { 176, 96, 222 }, { 196, 194, 236 }, { 160, 168, 190 } };
    int honor; bool Enabled = true, HonorOn = true; int PanelKey = 0x5A, GreetKey = 0x47;
    readonly Stopwatch sw = Stopwatch.StartNew(); readonly string dir, log, stateFile; double now, last; float dt; int frame;
    double saveAt, toastUntil = -1, honorUntil = -1, deltaUntil = -1; string toast1 = "", toast2 = ""; int lastDelta; string lastReason = "";
    Vector3 lastPos; bool havePos; double crashUntil = -1; float lastCarHp = -1; int carId;
    readonly Dictionary<int, double> hurtMeAt = new Dictionary<int, double>(); readonly Dictionary<int, bool> deadSeen = new Dictionary<int, bool>();
    readonly List<Ped> near = new List<Ped>(); double nextScan; double compliedAt = -99, greetAt = -999, antagAt = -999;
    int greets, antags; double antagSaidAt = -99; double zDown = -1; bool panel; double gDown = -1;
    int taichi; double taichiUntil = -1, taichiRest = -99; int baseMax = -1;

    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id;
    bool Key(int vk) { try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); if (pid != myPid) return false; } catch { } return (GetAsyncKeyState(vk) & 0x8000) != 0; }

    public VISkills()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory; log = Path.Combine(dir, "scripts\\VISkills.log"); stateFile = Path.Combine(dir, "scripts\\VISkills.state");
        try { File.Delete(log); } catch { }
        for (int i = 0; i < 8; i++) xp[i] = XpForLevel(50);
        Load(); for (int i = 0; i < 8; i++) level[i] = LevelOf(xp[i]);
        LoadIni();
        if (Enabled) Publish(); Log("started: " + string.Join(", ", Array.ConvertAll(Ids, s => s + " " + level[Array.IndexOf(Ids, s)])) + ", honor " + honor);
        Interval = 0; Tick += OnTick;
    }
    DateTime iniStamp; double iniCheckAt;
    string iniFile;
    void IniWatch(string path)
    {
        if (now < iniCheckAt) return; iniCheckAt = now + 2.0;
        try { DateTime st = Disk.Same(path, iniStamp) ? iniStamp : File.Exists(path) ? File.GetLastWriteTimeUtc(path) : DateTime.MinValue; if (st != iniStamp) { bool first = iniStamp == DateTime.MinValue && st != DateTime.MinValue; iniStamp = st; if (!first) { LoadIni(); Log("ini reloaded"); } } } catch { }
    }
    bool TaiChiOn = true;
    void LoadIni()
    {
        string p = Path.Combine(dir, "scripts\\VIExtras.ini"); if (!File.Exists(p)) return;
        try
        {
            bool inSec = false;
            foreach (string raw in File.ReadAllLines(p))
            {
                string ln = raw.Split(';')[0].Trim(); if (ln.StartsWith("[")) { inSec = ln.ToLowerInvariant() == "[skills]"; continue; }
                int eq = ln.IndexOf('='); if (!inSec || eq < 0) continue;
                string k = ln.Substring(0, eq).Trim().ToLowerInvariant(), v = ln.Substring(eq + 1).Trim(); bool b = v == "1" || v.ToLowerInvariant() == "true";
                switch (k)
                {
                    case "skills": Enabled = b; break;
                    case "honor": HonorOn = b; break;
                    case "hardenedat": { int bi; if (int.TryParse(v, out bi)) HardenedAt = Math.Max(-98, Math.Min(-1, bi)); } break;
                    case "violentat": { int bi; if (int.TryParse(v, out bi)) ViolentAt = Math.Max(-99, Math.Min(-2, bi)); } break;
                    case "psychoat": { int bi; if (int.TryParse(v, out bi)) PsychoAt = Math.Max(-100, Math.Min(-3, bi)); } break;
                    case "irredeemableminutes": { float f; if (float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) IrredeemableMinutes = Math.Max(0f, f); } break;
                    case "profilerecover": { float f; if (float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) RecoverPerMinute = Math.Max(0f, f); } break;
                    case "brokenflee": BrokenFlee = b; break;
                    case "taichi": TaiChiOn = b; break;
                    case "panelkey": try { PanelKey = Convert.ToInt32(v, v.StartsWith("0x") ? 16 : 10); } catch { } break;
                    case "greetkey": try { GreetKey = Convert.ToInt32(v, v.StartsWith("0x") ? 16 : 10); } catch { } break;
                }
            }
        }
        catch (Exception ex) { Log("ini: " + ex.Message); }
        // off: other mods see no skill levels (VI HUD's sprint goes back to its own)
        if (!Enabled) { try { AppDomain d = AppDomain.CurrentDomain; foreach (string id in Ids) d.SetData("VISkills." + id, null); } catch { } }
        else Publish();
        if (!HonorOn) { try { AppDomain.CurrentDomain.SetData("VISkills.honor", null); AppDomain.CurrentDomain.SetData("VISkills.profile", null); } catch { } }
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss.fff ") + s + "\r\n"); } catch { } }
    static long XpToNext(int lv) { return lv >= 100 ? 0 : 100 + 18L * Math.Max(0, lv); }
    static long XpForLevel(int lv) { long t = 0; for (int n = 0; n < Math.Min(100, lv); n++) t += XpToNext(n); return t; }
    static int LevelOf(long x) { int lv = 0; while (lv < 100 && x >= XpToNext(lv)) { x -= XpToNext(lv); lv++; } return lv; }
    float Frac(int i) { if (level[i] >= 100) return 1f; long into = xp[i] - XpForLevel(level[i]); return (float)into / XpToNext(level[i]); }
    void Load()
    {
        try
        {
            if (!File.Exists(stateFile)) return;
            foreach (string ln in File.ReadAllLines(stateFile))
            {
                int eq = ln.IndexOf('='); if (eq < 0) continue; string k = ln.Substring(0, eq), v = ln.Substring(eq + 1);
                if (k == "muscle") { int n; if(int.TryParse(v,out n)) muscle=Math.Max(0,Math.Min(100,n)); }
                if (k == "honor") int.TryParse(v, out honor);
                if (k == "irredeemable") irredeemable = v == "1";
                if (k == "psycho") double.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out psychoSecs);
                int i = Array.IndexOf(Ids, k); long x; if (i >= 0 && long.TryParse(v, out x)) xp[i] = Math.Max(0, x);
            }
        }
        catch { }
    }
    void Save()
    {
        try { var l = new List<string>(); l.Add("muscle="+muscle); l.Add("honor=" + honor); l.Add("irredeemable=" + (irredeemable ? 1 : 0)); l.Add("psycho=" + psychoSecs.ToString("0", CultureInfo.InvariantCulture)); for (int i = 0; i < 8; i++) l.Add(Ids[i] + "=" + xp[i]); File.WriteAllLines(stateFile, l.ToArray()); } catch { }
    }
    void PublishList()
    {
        try
        {
            int[] lv = new int[8]; float[] fr = new float[8]; for (int i = 0; i < 8; i++) { lv[i] = level[i]; fr[i] = Frac(i); }
            AppDomain d = AppDomain.CurrentDomain; d.SetData("VISkills.levels", Enabled ? lv : null); d.SetData("VISkills.fracs", Enabled ? fr : null); d.SetData("VISkills.names", Labels);
            d.SetData("VISkills.honorOn", HonorOn); d.SetData("VISkills.honorValue", honor); d.SetData("VISkills.taichiOn", TaiChiOn);
            d.SetData("VISkills.profileName", ProfileNames[ProfileTier()]); d.SetData("VISkills.profileIcon", ProfileIcon()); d.SetData("VISkills.profileSays", ProfileSays[ProfileTier()]);
        }
        catch { }
    }
    void Publish() { try { AppDomain d = AppDomain.CurrentDomain; for (int i = 0; i < 8; i++) d.SetData("VISkills." + Ids[i], level[i]); d.SetData("VISkills.honor", honor); d.SetData("VISkills.profile", HonorOn ? ProfileTier() : 0); } catch { } }
    readonly Stopwatch costSw = new Stopwatch(); double costSum, costMax, costLogAt; int costN;
    void CostEnd(Action<string> log)
    {
        costSw.Stop(); double ms = costSw.Elapsed.TotalMilliseconds; costSum += ms; if (ms > costMax) costMax = ms; costN++;
        if (sw.Elapsed.TotalSeconds > costLogAt) { costLogAt = sw.Elapsed.TotalSeconds + 10; if (costN > 0 && Disk.Tests) log("cost: avg " + (costSum / costN).ToString("0.000", CultureInfo.InvariantCulture) + " ms, max " + costMax.ToString("0.00", CultureInfo.InvariantCulture) + " ms over " + costN + " frames"); costSum = costMax = 0; costN = 0; }
    }
    void OnTick(object sender, EventArgs e) { costSw.Reset(); costSw.Start(); try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); } CostEnd(Log); }

    void AddXp(int i, float amount)
    {
        if (amount <= 0 || !Enabled || i < 0) return;
        xpFrac[i] += amount; long whole = (long)xpFrac[i]; if (whole <= 0) return; xpFrac[i] -= whole;
        xp[i] += whole; int lv = LevelOf(xp[i]);
        if (lv != level[i])
        {
            level[i] = lv; Publish(); Save(); Log(Labels[i] + " level " + lv); ApplyHealth();
            // (patch_popups 2026-12-02) GTA 6's level-up: VI HUD's dark system card with the skill's ring icon -
            // "Focus Leveled Up / Max focus increased" (GTA 6's own words for Focus and Health). Shooting IS GTA 6's Focus
            // (Gunplay's bar grows with it). The old centred SKILL UP box stays only for a game without VI HUD.
            if (!Pop("{sys:" + PopIcon[i] + "}" + PopName[i] + " Leveled Up", PopBody(i, lv))) { Card(PopIcon[i], PopName[i] + " Leveled Up", PopBody(i, lv), false); }
        }
    }
    static readonly string[] PopIcon = { "st_stamina", "st_health", "st_strength", "st_focus", "st_stealth", "st_driving", "st_flying", "st_lung" };
    static readonly string[] PopName = { "Stamina", "Health", "Strength", "Focus", "Stealth", "Driving", "Flying", "Lung Capacity" };
    // only what the level really changes: stamina = VI HUD's sprint time, health = max health above 50, focus = Gunplay's bar
    static string PopBody(int i, int lv)
    {
        if (i == 0) return "Max stamina increased";
        if (i == 1 && lv > 50) return "Max health increased";
        if (i == 3) return "Max focus increased";
        return PopName[i] + " is now level " + lv;
    }
    // a card for VI HUD's notice queue (it is alive = it posted VIHud.Alive in the last 2 s); false = draw our own
    static bool Pop(string title, string body)
    {
        try
        {
            AppDomain d = AppDomain.CurrentDomain; object al = d.GetData("VIHud.Alive");
            if (!(al is int) || Math.Abs(unchecked(Environment.TickCount - (int)al)) >= 2000) return false;
            string q0 = d.GetData("VI.NoticeQ") as string; d.SetData("VI.NoticeQ", (q0 ?? "") + (title + "|" + body).Replace("\n", " ") + "\n"); return true;
        }
        catch { return false; }
    }
    readonly float[] xpFrac = new float[8];
    void Honor(int delta, string reason) { Honor(delta, reason, true); }
    void Honor(int delta, string reason, bool card)
    {
        if (!HonorOn) return;
        if (delta < 0) { lastBadAt = now; recoverAcc = 0; }
        if (irredeemable) { Log("profile: Irredeemable - " + reason + " changes nothing"); return; }
        int was = honor, tierWas = ProfileTier(); honor = Math.Max(-100, Math.Min(100, honor + delta));
        int tierNow = ProfileTier();
        lastDelta = delta; lastReason = reason;
        Publish(); PublishList(); Save(); Log("honor " + (delta > 0 ? "+" : "") + delta + " (" + reason + "): " + was + " -> " + honor + " = " + ProfileNames[tierNow]);
        // (w1642) a new tier = one card (the face and what it means), not the progress card stacked over it
        if (tierNow != tierWas) ProfileTierCard(tierWas, tierNow);
        else if (card) ProfileCard(reason, Darkness(was), Darkness(honor));
    }
    // the ring's fill: how dark the profile is - empty at 0 (and above), full at -100
    static float Darkness(int h) { return Math.Max(0f, Math.Min(1f, -h / 100f)); }
    int ProfileTier() { if (irredeemable) return 4; return honor <= PsychoAt ? 3 : honor <= ViolentAt ? 2 : honor <= HardenedAt ? 1 : 0; }
    int Cracks() { if (ProfileTier() != 3 || IrredeemableMinutes <= 0f) return 0; return Math.Min(3, (int)(psychoSecs / (IrredeemableMinutes * 15.0))); }
    string ProfileIcon() { int t = ProfileTier(); int c = Cracks(); return "sg_cp_" + ProfileNames[t].ToLowerInvariant() + (c > 0 ? "_c" + c : ""); }
    string ProfileRing(float f0, float f1)
    {
        int t = ProfileTier();
        return "{ring:" + ProfileIcon() + ":" + ProfileCol[t, 0] + "," + ProfileCol[t, 1] + "," + ProfileCol[t, 2] + ":" + f0.ToString("0.###", CultureInfo.InvariantCulture) + ":" + f1.ToString("0.###", CultureInfo.InvariantCulture) + "}";
    }
    // GTA 6's progress card (VI HUD): the reason over "Criminal Profile: <tier>", the face in its ring; without VI HUD our own copy
    void ProfileCard(string reason, float f0, float f1)
    {
        string val = "Criminal Profile: " + ProfileNames[ProfileTier()];
        if (!Pop(ProfileRing(f0, f1) + reason, val)) { Card(ProfileIcon(), reason, val, true); cardF0 = f0; cardF1 = f1; }
    }
    void ProfileTierCard(int from, int to)
    {
        Log("profile: " + ProfileNames[from] + " -> " + ProfileNames[to]);
        string title = to > from ? "You're " + ProfileNames[to] + " now" : "Back to " + ProfileNames[to];
        if (!Pop("{sys:" + ProfileIcon() + "}" + title, ProfileSays[to])) Card(ProfileIcon(), title, ProfileSays[to], false);
    }
    // (2026-12-09) the profile over time: Psycho time cracks the face three times, then it shatters for good; out of trouble
    // (no wanted level, nothing bad for 2 min) the score comes back toward 0
    void ProfileTick(Player pl)
    {
        if (!HonorOn || irredeemable) return;
        int t = ProfileTier();
        if (t == 3 && IrredeemableMinutes > 0f)
        {
            psychoSecs += dt;
            int c = Cracks();
            if (c > cracksShown)
            {
                cracksShown = c; Publish(); PublishList(); Save(); Log("profile: Psycho, crack " + c + " of 3 (" + (int)psychoSecs + " s)");
                if (!Pop("{sys:" + ProfileIcon() + "}Your profile is cracking", "Crack " + c + " of 3. Stay Psycho and it shatters for good")) Card(ProfileIcon(), "Your profile is cracking", "Crack " + c + " of 3", false);
            }
            if (psychoSecs >= IrredeemableMinutes * 60.0)
            {
                irredeemable = true; Publish(); PublishList(); Save(); Log("profile: Irredeemable (" + (int)psychoSecs + " s as Psycho)");
                ProfileTierCard(3, 4);
            }
        }
        else if (psychoSecs > 0) { psychoSecs = Math.Max(0.0, psychoSecs - dt * 0.5); cracksShown = (int)Math.Min(3.0, psychoSecs / Math.Max(1.0, IrredeemableMinutes * 15.0)); }
        int wanted = wantedQ;
        if (honor < 0 && RecoverPerMinute > 0f && wanted == 0 && now - lastBadAt > 120)
        {
            recoverAcc += dt * RecoverPerMinute / 60.0;
            if (recoverAcc >= 1.0) { int n = (int)recoverAcc; recoverAcc -= n; int tw = ProfileTier(); honor = Math.Min(0, honor + n); if (ProfileTier() != tw) { Publish(); PublishList(); Save(); ProfileTierCard(tw, ProfileTier()); } }
        }
        else if (wanted > 0) recoverAcc = 0;
    }
    // Focus from the profile: takedowns that leave them alive (Professional / Hardened), Gunplay's headshots (Violent / Psycho)
    void ProfileFocus()
    {
        if (!HonorOn || !Enabled) return;
        int t = ProfileTier();
        try
        {
            object ho = AppDomain.CurrentDomain.GetData("Gunplay.Headshots");
            if (ho is int) { int h = (int)ho; if (headSeen >= 0 && h > headSeen && (t == 2 || t == 3)) { AddXp(3, 20f * Math.Min(5, h - headSeen)); Log("focus: headshot (" + ProfileNames[t] + ")"); } headSeen = h; }
        }
        catch { }
        if (now < takedownCheck) return; takedownCheck = now + 1.0;
        for (int i = takedowns.Count - 1; i >= 0; i--)
        {
            if (now - takedowns[i].Value < 8.0) continue;
            Ped p = takedowns[i].Key; takedowns.RemoveAt(i);
            bool alive = false; try { alive = p != null && p.Exists() && p.isAlive; } catch { }
            if (alive && t <= 1) { AddXp(3, 10f); Log("focus: takedown left alive (" + ProfileNames[t] + ")"); }
        }
    }
    string cardTitle = "", cardText = ""; float cardF0, cardF1; double cardAt = -99; bool uiWas;
    void Card(string icon, string title, string text, bool ring) { cardIcon = icon; cardTitle = title; cardText = text; cardRing = ring; cardF0 = cardF1 = Darkness(honor); cardAt = now; }
    void ApplyHealth()
    {
        try
        {
            Ped me = Player.Character; if (baseMax < 0) { Pointer p = typeof(int); Function.Call("GET_PLAYER_MAX_HEALTH", Player, p); baseMax = (int)p; if (baseMax <= 0) baseMax = 200; }
            int bonus = (int)(60f * Math.Max(0, level[1] - 50) / 50f);
            Function.Call("SET_CHAR_MAX_HEALTH", me, baseMax + bonus);
        }
        catch { }
    }

    void Frame()
    {
        frame++; now = sw.Elapsed.TotalSeconds; dt = (float)Math.Min(0.1, now - last); last = now;
        IniWatch(iniFile ?? (iniFile = Path.Combine(dir, "scripts\\VIExtras.ini")));
        Player pl = Player; Ped me = pl.Character; if (me == null || !me.Exists()) return;
        if (frame == 30) ApplyHealth();
        TestHook(pl, me);
        bool alive = me.isAlive, inCar = me.isInVehicle();
        if (now >= nextSample) { Sample(pl, me, alive, inCar); PublishList(); }
        ParkPrompt(pl, me, alive, inCar);
        if (now >= nextCombat) { nextCombat = now + 0.25; Combat(pl, me); }
        Conduct(pl, me);
        ProfileTick(pl); ProfileFocus();
        if (HonorOn && BrokenFlee && now >= fleeAt) { fleeAt = now + 0.5; try { BrokenFleeTick(me, alive, inCar); } catch (Exception ex) { Log("flee: " + ex.Message); BrokenFlee = false; } }
        TaiChi(pl, me);
        if (now > saveAt) { saveAt = now + 30; Save(); }
        Draw(pl, me);
    }
    double wantedAt; int wantedQ;
    double nextSample, nextCombat, lastSampleAt, fightUntil = -99, nextArrestCheck; bool bustedNow; int lastHp = -1;
    // 4 times a second: XP from the distance since the last sample
    void Sample(Player pl, Ped me, bool alive, bool inCar)
    {
        float dt = (float)Math.Min(1.0, now - lastSampleAt); lastSampleAt = now; nextSample = now + 0.25;
        Vector3 pos = me.Position;
        float moved = havePos ? (float)Math.Sqrt((pos.X - lastPos.X) * (pos.X - lastPos.X) + (pos.Y - lastPos.Y) * (pos.Y - lastPos.Y)) : 0f;
        if (moved > 60f) moved = 0f;                                         // a teleport, not a run
        lastPos = pos; havePos = true;
        int myHp = me.Health; if (lastHp >= 0 && myHp < lastHp) fightUntil = now + 10; lastHp = myHp;   // got hurt: watch who did it
        try { if (Function.Call<bool>("IS_CHAR_SHOOTING", me) || Function.Call<bool>("IS_CHAR_IN_MELEE_COMBAT", me)) fightUntil = now + 10; } catch { }
        if (alive && taichi == 0)
        {
            if (!inCar)
            {
                float sp = dt > 0 ? moved / dt : 0f; bool swim = false, duck = false;
                try { swim = Function.Call<bool>("IS_CHAR_SWIMMING", me); } catch { }
                try { duck = Function.Call<bool>("IS_CHAR_DUCKING", me); } catch { }
                if (swim) AddXp(7, dt * 6f);
                else if (duck) AddXp(4, moved * 2f);
                else if (sp > 5.2f) AddXp(0, moved * 0.5f);
                else if (sp > 2.2f) AddXp(1, moved * 0.35f);
            }
            else
            {
                Vehicle v = me.CurrentVehicle; bool driver = false; try { driver = v.GetPedOnSeat(VehicleSeat.Driver) == me; } catch { }
                bool air = false; int mh = 0; try { mh = v.Model.Hash; air = Function.Call<bool>("IS_THIS_MODEL_A_HELI", mh) || Function.Call<bool>("IS_THIS_MODEL_A_PLANE", mh); } catch { }
                if (driver && air) { bool inAir = false; try { inAir = Function.Call<bool>("IS_CAR_IN_AIR_PROPER", v); } catch { } if (inAir) AddXp(6, dt * 4f); }
                else if (driver)
                {
                    float hp = -1; try { hp = v.EngineHealth + v.Health; } catch { }
                    int id = v.GetHashCode(); if (id != carId) { carId = id; lastCarHp = hp; }
                    if (lastCarHp >= 0 && hp >= 0 && lastCarHp - hp > 25f) crashUntil = now + 5.0;
                    lastCarHp = hp;
                    if (now > crashUntil) AddXp(5, moved * 0.1f);
                }
            }
        }
    }

    // ------------------------------------------------------------------ hits and kills (skills + honor)
    void Combat(Player pl, Ped me)
    {
        if (now > fightUntil) return;                                       // nobody to check: no fight in the last 10 s
        if (now > nextScan)
        {
            nextScan = now + 0.5; near.Clear();
            try { foreach (Ped p in World.GetPeds(me.Position, 40f)) { if (p != null && p.Exists() && p != me) near.Add(p); if (near.Count >= 24) break; } } catch { }
        }
        bool gun = false; try { int gt = (int)me.Weapons.Current.Type; gun = gt >= 7 && gt < 45 && gt != 41; } catch { }      // (ph10) not the phone (45 / 46) or the parachute (41)
        foreach (Ped p in near)
        {
            try
            {
                if (!p.Exists()) continue; int id = p.GetHashCode();
                if (Function.Call<bool>("HAS_CHAR_BEEN_DAMAGED_BY_CHAR", me, p)) hurtMeAt[id] = now;          // they hit me: self-defence
                if (deadSeen.ContainsKey(id)) continue;
                bool byMe = Function.Call<bool>("HAS_CHAR_BEEN_DAMAGED_BY_CHAR", p, me);
                if (!p.isAlive)
                {
                    deadSeen[id] = true; if (deadSeen.Count > 400) deadSeen.Clear();
                    if (!byMe) continue;
                    double hit; bool selfDefence = hurtMeAt.TryGetValue(id, out hit) && now - hit < 25.0;
                    bool armed = false; try { armed = (int)p.Weapons.Current.Type != 0; } catch { }
                    PedType t = PedType.CivMale; try { t = p.PedType; } catch { }
                    if (t == PedType.Cop) { if (!selfDefence) Honor(-15, "Killed a police officer"); }
                    else if (!selfDefence && !armed && IsCivilian(t)) Honor(-8, "Killed a bystander");
                    continue;
                }
                if (byMe) { if(!gun && muscle>0) TrainedHit(me,p); AddXp(gun ? 3 : 2, gun ? 6f : 12f); Function.Call("CLEAR_CHAR_LAST_DAMAGE_ENTITY", p); if (!gun && takedowns.Count < 16 && !takedowns.Exists(k => k.Key == p)) takedowns.Add(new KeyValuePair<Ped, double>(p, now)); }
            }
            catch { }
        }
    }
    int muscle;
    readonly Random trainingRandom=new Random();
    double nextTrainingHit;
    static int TrainingEffect(int trained,int roll) {
        return trained<1 ? 0 : roll<trained*12/100 ? -1 : 1+trained/15;
    }
    void TrainedHit(Ped me,Ped p) {
        if(now<nextTrainingHit || (int)me.Weapons.Current.Type!=0 || p.isRequiredForMission ||
           p.isInVehicle() || p.isRagdoll || !p.isAlive || (me.Position-p.Position).Length()>2.8f ||
           Function.Call<bool>("GET_MISSION_FLAG") || !Function.Call<bool>("IS_CHAR_IN_MELEE_COMBAT",me)) return;
        nextTrainingHit=now+.32;
        int effect=TrainingEffect(muscle,trainingRandom.Next(100));
        if(effect<0) Function.Call("SWITCH_PED_TO_RAGDOLL",p,3500,4800,0,1,1,0);
        else if(p.Health>effect) p.Health-=effect;
    }
    static bool IsCivilian(PedType t) { return t == PedType.CivMale || t == PedType.CivFemale || t == PedType.Bum || t == PedType.Prostitute; }

    int streetSeen=-1; double streetSuppress;
    void Conduct(Player pl, Ped me)
    {
        if (now >= wantedAt) { wantedAt = now + 0.2; try { wantedQ = pl.WantedLevel; } catch { } }
        // A wanted transition alone carries no evidence of a new act.
        // Score witnessed player actions in Hits and Conduct instead.
        if (now > nextArrestCheck) { nextArrestCheck = now + 0.2; try { bustedNow = Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { } }
        bool busted = bustedNow;
        if (busted && now - compliedAt > 120) { compliedAt = now; Honor(3, "Complied with police"); }
        // greet (tap G) / antagonise (hold G) the person next to you
        // VI Street owns targeted G/H and controller actions. Consume each
        // completed interaction once, without interpreting a held greet as a taunt.
        var shared=AppDomain.CurrentDomain;
        object tick=shared.GetData("VI.StreetAction");
        if(tick is int && (int)tick!=streetSeen && Math.Abs((long)unchecked(Environment.TickCount-(int)tick))<1000) {
            streetSeen=(int)tick;streetSuppress=now+1.2;gDown=-1;
            if((string)shared.GetData("VI.StreetKind")=="greet"){
                if(now-greetAt>180 && greets<6){greetAt=now;greets++;Honor(1,"Greeted a stranger");if(ProfileTier()<=1)AddXp(3,25f);}
            }else if(now-antagAt>45 && antags<8){antagAt=now;antags++;Honor(-2,"Antagonized a civilian");}
        }
        if(object.Equals(shared.GetData("VI.Targeting"),true) || now<streetSuppress){gDown=-1;return;}
        bool g = Key(GreetKey) && !me.isInVehicle() && me.isAlive;
        if (g && gDown < 0) gDown = now;
        Ped who = null;
        if (g || gDown > 0)
        {
            if (now > nextScan) { nextScan = now + 0.5; near.Clear(); try { foreach (Ped p in World.GetPeds(me.Position, 40f)) { if (p != null && p.Exists() && p != me) near.Add(p); if (near.Count >= 24) break; } } catch { } }
            who = Nearest(me, 4.0f);
        }
        // the line and the reaction always play (every 4 s); only the honour change is rationed (Nexus: stonem09, "most of
        // the time, the option to greet or insult NPCs doesn't seem to work" - it was 2.5 m, 45 s apart, 8 a session)
        if (gDown > 0 && who != null && now - gDown > 0.8 && now - antagSaidAt > 4)
        {
            antagSaidAt = now; gDown = 1e9;
            try { Function.Call("SAY_AMBIENT_SPEECH", me, "GENERIC_INSULT", 1, 1, 0); Function.Call("TASK_LOOK_AT_CHAR", who, me, 3000, 0); } catch { }
            if (now - antagAt > 45 && antags < 8) { antagAt = now; antags++; Honor(-2, "Antagonized a civilian"); }
        }
        if (!g && gDown > 0 && gDown < 1e8)
        {
            if (who != null && now - gDown < 0.8)
            {
                try { Function.Call("SAY_AMBIENT_SPEECH", me, "GENERIC_HI", 1, 1, 0); Function.Call("TASK_LOOK_AT_CHAR", who, me, 3000, 0); } catch { }
                if (now - greetAt > 180 && greets < 6) { greetAt = now; greets++; Honor(1, "Greeted a stranger"); if (ProfileTier() <= 1) AddXp(3, 25f); }      // (GTA 6: kind acts build a Professional's Focus)
            }
        }
        if (!g) gDown = -1;
    }
    Ped Nearest(Ped me, float r)
    {
        Ped best = null; float bd = r; Vector3 p = me.Position;
        foreach (Ped q in near) { try { if (!q.Exists() || !q.isAlive || q.isInVehicle()) continue; PedType t = q.PedType; if (t == PedType.Cop || !IsCivilian(t)) continue; float d = (q.Position - p).Length(); if (d < bd) { bd = d; best = q; } } catch { } }
        return best;
    }

    // ------------------------------------------------------------------ Tai Chi (their gym: a set pays Health XP)
    // The engine can report zero duration on the task submission frame.
    // Wait for observed playback. A clip ending early cannot count as a rep.
    bool tcSeen;
    float tcProgress;
    static int SetState(double elapsed,bool seen,bool playing,float progress,bool abort) {
        if(abort || elapsed>45.0)return -1;
        if(!seen)return elapsed>2.0?-1:0;
        if(progress>=.975f || (!playing && progress>=.9f))return 1;
        if(!playing)return -1;
        return 0;
    }
    void TaiChi(Player pl, Ped me)
    {
        if (taichi == 0) return;
        bool playing=false;
        bool unsafeState=!me.isAlive || me.isInVehicle() || wantedQ>0 || Function.Call<bool>("GET_MISSION_FLAG");
        bool cancel=Key(0x08);
        if(!unsafeState && !cancel)try{
            playing=Function.Call<bool>("IS_CHAR_PLAYING_ANIM",me,taichiDict,taichiClip);
            if(playing){
                tcSeen=true; Pointer progress=typeof(float);
                Function.Call("GET_CHAR_ANIM_CURRENT_TIME",me,taichiDict,taichiClip,progress);
                float u=(float)progress;
                if(u>=0 && u<=1)tcProgress=Math.Max(tcProgress,u);
            }
        }catch{}
        int state=SetState(now-taichiStarted,tcSeen,playing,tcProgress,cancel || unsafeState);
        if(state==0){if(!uiOk)Help("Tai Chi  (move or Backspace to stop)");return;}
        bool stop=state<0;
        if (!stop && taichi < 4)
        {
            AddXp(1, 60f); taichi++;
            string clip = taichi % 2 == 0 ? "taichi02" : "taichi01", dict = taichi % 2 == 0 ? "amb@park_taichi_b" : "amb@park_taichi_a";
            PlayTaiChi(me, dict, clip); return;
        }
        if (!stop) {
            AddXp(1,60f);
            if(!Function.Call<bool>("GET_MISSION_FLAG") && wantedQ==0) {
                muscle=Math.Min(100,muscle+4); AddXp(2,250f); Save();
                Card("st_strength","Strength workout","Muscle "+muscle+" / 100",false);
            }
        }
        taichi=0;taichiRest=now+(stop?2:60);
        if(!unsafeState && (playing || cancel))try { Function.Call("CLEAR_CHAR_TASKS", me); }catch{}
        if(stop){Log("tai chi interrupted, no set bonus");return;}
        Log("tai chi set done, health level " + level[1]);
        // (2026-12-09) GTA 6's workout card ("Strength Workout / +11%"): what the set gave the Health skill, the ring = its level
        float gain = (level[1] - tcL0) + (Frac(1) - tcF0);
        if (gain > 0.004f)
        {
            string val = "+" + Math.Max(1, (int)Math.Round(gain * 100f)) + "%"; float a0 = level[1] > tcL0 ? 0f : tcF0;
            if (!Pop("{ring:sg_health:240,160,184:" + a0.ToString("0.###", CultureInfo.InvariantCulture) + ":" + Frac(1).ToString("0.###", CultureInfo.InvariantCulture) + "}Tai Chi Workout", val)) Card("st_health", "Tai Chi Workout", val, false);
        }
    }
    int tcL0; float tcF0;
    // ---- Tai Chi in the parks (Liberty City's Tai Chi spots): hold E
    static readonly string[] ParkZones = { "MIDPA", "MEADP", "CASGR" };
    double zoneAt, eHoldStart = -1; bool inPark;
    void ParkPrompt(Player pl, Ped me, bool alive, bool inCar)
    {
        if (!TaiChiOn || !Enabled || taichi != 0 || inCar || !alive) { eHoldStart = -1; return; }
        if (now >= zoneAt)
        {
            zoneAt = now + 1.0; inPark = false;
            try { Vector3 p = me.Position; string z = Function.Call<string>("GET_NAME_OF_ZONE", p.X, p.Y, p.Z) ?? ""; inPark = Array.IndexOf(ParkZones, z) >= 0; } catch { }
            if (inPark) inPark = RoadDistance(me.Position) >= 18f;           // the zone takes in the streets around a park: the lawns only
            if (inPark) { bool swim = false; try { swim = Function.Call<bool>("IS_CHAR_IN_WATER", me); } catch { } if (swim || wantedQ > 0) inPark = false; }
        }
        if (!inPark) { eHoldStart = -1; return; }
        float sp = 0f; try { sp = me.Velocity.Length(); } catch { }
        if (sp > 0.6f) { eHoldStart = -1; return; }                      // standing still to train
        bool e = Key(0x45);
        if (e && eHoldStart < 0) eHoldStart = now; if (!e) eHoldStart = -1;
        float hold = eHoldStart > 0 ? (float)Math.Min(1.0, (now - eHoldStart) / 0.8) : -1f;
        if (uiOk) { ui.Append("H ").Append(N(hold)).Append("|E|").Append(now < taichiRest ? "Tai Chi (rest " + (int)(taichiRest - now + 1) + " s)" : "Hold for Tai Chi (Health + Muscle)").Append('\n'); UiFlush(6); }
        if (hold >= 1f && now >= taichiRest) { eHoldStart = -1; StartTaiChi(pl, me); }
    }
    float RoadDistance(Vector3 p)
    {
        try { Pointer x = typeof(float), y = typeof(float), z = typeof(float); Function.Call("GET_CLOSEST_CAR_NODE", p.X, p.Y, p.Z, x, y, z); float dx = (float)x - p.X, dy = (float)y - p.Y; return (float)Math.Sqrt(dx * dx + dy * dy); }
        catch { return 999f; }
    }
    void StartTaiChi(Player pl, Ped me)
    {
        if(!TaiChiOn || !Enabled || taichi!=0 || !me.isAlive || me.isInVehicle() || pl.WantedLevel>0 || Function.Call<bool>("GET_MISSION_FLAG"))return;
        if (now < taichiRest) { if (!Pop("{sys:app_fitness}Fitness", "Rest a minute before your next Tai Chi set")) { Card("app_fitness", "Fitness", "Rest a minute first", false); } return; }
        try { me.Weapons.Select(Weapon.Unarmed); } catch { }
        taichi = 1; tcL0 = level[1]; tcF0 = Frac(1); PlayTaiChi(me, "amb@park_taichi_a", "taichi01"); Log("tai chi set started");
    }
    string taichiDict = "", taichiClip = ""; double taichiStarted;
    void PlayTaiChi(Ped me, string dict, string clip)
    {
        taichiDict = dict; taichiClip = clip; taichiStarted = now; tcProgress=0;tcSeen=false;
        try
        {
            Function.Call("REQUEST_ANIMS", dict); for (int i = 0; i < 40 && !Function.Call<bool>("HAVE_ANIMS_LOADED", dict); i++) Wait(25);
            Function.Call("TASK_PLAY_ANIM", me, clip, dict, 4.0f, 0, 0, 0, 0, -1);
            taichiUntil=now+45;
    }
        catch (Exception ex) { Log("tai chi anim: " + ex.Message); taichiUntil = now + 12.0; }
    }

    // ------------------------------------------------------------------ drawing (game text, render id 8)
    // ---- the plugin's look (MM_UI): 1280x720 coordinates
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi", CallingConvention = System.Runtime.InteropServices.CallingConvention.Cdecl, CharSet = System.Runtime.InteropServices.CharSet.Ansi)]
    static extern void MM_UI(int slot, string cmds);
    bool uiOk = true; readonly System.Text.StringBuilder ui = new System.Text.StringBuilder();
    static string N(float v) { return v.ToString("0.##", CultureInfo.InvariantCulture); }
    void UP(float x, float y, float w, float h, int r, int g, int b, float a, float rad) { ui.Append("P ").Append(N(x)).Append(' ').Append(N(y)).Append(' ').Append(N(w)).Append(' ').Append(N(h)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(N(a)).Append(' ').Append(N(rad)).Append('\n'); }
    void UT(float x, float y, float cap, int r, int g, int b, float a, int align, string t) { ui.Append("T ").Append(N(x)).Append(' ').Append(N(y)).Append(' ').Append(N(cap)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(N(a)).Append(' ').Append(align).Append('|').Append(t.Replace('\n', ' ')).Append('\n'); }
    void UB(float x, float y, float w, float h, float frac, int r, int g, int b, float a) { ui.Append("B ").Append(N(x)).Append(' ').Append(N(y)).Append(' ').Append(N(w)).Append(' ').Append(N(h)).Append(' ').Append(N(frac)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(N(a)).Append('\n'); }
    void UQ(int r, int g, int b, float a, params float[] xy) { ui.Append("Q ").Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(N(a)).Append(' ').Append(xy.Length / 2); for (int i = 0; i < xy.Length; i++) ui.Append(' ').Append(N(xy[i])); ui.Append('\n'); }
    void UA(float cx, float cy, float rad, float th, float a0, float a1, int r, int g, int b, float a) { ui.Append("A ").Append(N(cx)).Append(' ').Append(N(cy)).Append(' ').Append(N(rad)).Append(' ').Append(N(th)).Append(' ').Append(N(a0)).Append(' ').Append(N(a1)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(N(a)).Append('\n'); }
    void UDisc(float cx, float cy, float d, int r, int g, int b, float a) { UP(cx - d / 2f, cy - d / 2f, d, d, r, g, b, a, d / 2f); }
    void ULine(float x0, float y0, float x1, float y1, float w, int r, int g, int b, float a)
    {
        float dx = x1 - x0, dy = y1 - y0, l = (float)Math.Sqrt(dx * dx + dy * dy); if (l < 0.01f) return; float nx = -dy / l * w / 2f, ny = dx / l * w / 2f;
        UQ(r, g, b, a, x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny);
    }
    // (1209 P5) a Broken Devil walking up: the people near him run (GTA 6's criminal profile at its worst). Not cops, not during a
    // mission, not people in cars; each one once a minute.
    void BrokenFleeTick(Ped me, bool alive, bool inCar)
    {
        if (ProfileTier() < 3 || !alive || inCar) return;      // (2026-12-09) Psycho and Irredeemable
        bool mission = false; try { mission = Function.Call<bool>("GET_MISSION_FLAG"); } catch { }
        if (mission) return;
        Ped[] ps = null; try { ps = World.GetPeds(me.Position, FleeRange); } catch { }
        if (ps == null) return;
        int n = 0;
        foreach (Ped p in ps)
        {
            if (p == null || !p.Exists() || p == me || !p.isAlive || p.isInVehicle()) continue;
            try { if (p.RelationshipGroup == RelationshipGroup.Cop) continue; } catch { }
            int h = p.GetHashCode(); double at; if (fled.TryGetValue(h, out at) && now - at < 60) continue;
            fled[h] = now; n++;
            try { Function.Call("TASK_SMART_FLEE_CHAR", p, me, 60f, 9000); } catch { }
        }
        if (n > 0 && fleeSaid++ < 12) Log("broken devil: " + n + (n == 1 ? " person runs" : " people run") + " from him");
        if (fled.Count > 200) fled.Clear();
    }
    void UK(float x, float y, float cap, string t) { ui.Append("K ").Append(N(x)).Append(' ').Append(N(y)).Append(' ').Append(N(cap)).Append('|').Append(t).Append('\n'); }
    bool UiFlush(int slot) { if (!uiOk) { ui.Length = 0; return false; } try { MM_UI(slot, ui.ToString()); } catch (Exception ex) { uiOk = false; Log("MM_UI: " + ex.Message); } ui.Length = 0; return uiOk; }
    // (2026-12-09) without VI HUD: our own copy of GTA 6's progress card, bottom right (VI HUD draws it when it runs)
    string cardIcon = ""; bool cardRing;
    void CardUi(float a)
    {
        float h = 86f / 1.5f, w = 390f / 1.5f, x = 1883f / 1.5f - w, y = 1052f / 1.5f - h, rcx = x + 43f / 1.5f, rcy = y + h * 0.5f, R = 32f / 1.5f, th = 4f / 1.5f;
        UP(x, y, w, h, 30, 30, 36, 0.56f * a, 8f);
        bool face = cardIcon.StartsWith("sg_cp_"); int t = ProfileTier();
        if (cardRing)
        {
            UA(rcx, rcy, R, th, 0f, 359.9f, 255, 255, 255, 0.16f * a);
            if (cardF1 > 0.002f) UA(rcx, rcy, R, th, 0f, Math.Min(359.9f, cardF1 * 360f), ProfileCol[t, 0], ProfileCol[t, 1], ProfileCol[t, 2], a);
        }
        if (cardIcon.Length > 0) ui.Append("S ").Append(N(rcx)).Append(' ').Append(N(rcy)).Append(face ? " 40 " : " 40 ").Append("255 255 255 ").Append(N(a)).Append('|').Append(cardIcon).Append('\n');
        UT(x + 89f / 1.5f, y + 28f / 1.5f, 10f, 232, 232, 234, a, 0, cardTitle);
        if (cardText.Length > 0) UT(x + 89f / 1.5f, y + 59f / 1.5f, 10f, 244, 244, 246, a, 20, cardText);
    }
    bool DrawUi(Player pl, Ped me)
    {
        if (!uiOk) return false;
        double ct = now - cardAt;
        if (ct < 4.5) CardUi((float)Math.Max(0.0, Math.Min(1.0, Math.Min(ct / 0.25, (4.5 - ct) / 0.4))));
        if (taichi > 0 && now < taichiUntil)
        {
            ui.Append("H -1|Backspace|Stop Tai Chi\n");
        }
        UiFlush(0);
        return true;
    }
    void Draw(Player pl, Ped me)
    {
        bool cinema = false; try { object c = AppDomain.CurrentDomain.GetData("VI.Cinema"); cinema = c is bool && (bool)c; } catch { }
        if (cinema) return;
        try { object mo = AppDomain.CurrentDomain.GetData("VI.Menu"); if (mo is bool && (bool)mo) return; } catch { }       // the VI menu / an ATM is open
        if (now - cardAt >= 4.5 && taichi == 0) { if (uiWas) { uiWas = false; UiFlush(0); } return; }   // nothing on screen (an empty slot clears ours)
        uiWas = true;
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        panel = false;                                                   // the skills list is the VI menu's SKILLS tab (hold V)
        if (DrawUi(pl, me)) return;
        // no VI Minimap (no MM_UI): the card as plain game text
        if (now - cardAt < 4.5)
        {
            float a = (float)Math.Min(1.0, (4.5 - (now - cardAt)) / 0.5); int al = (int)(255 * a);
            Rect(0.86f, 0.90f, 0.26f, 0.07f, 22, 22, 26, (int)(170 * a));
            Txt(cardTitle, 0.74f, 0.872f, 0.30f, 245, 245, 247, al);
            Txt(cardText, 0.74f, 0.899f, 0.26f, 220, 222, 228, al);
        }
    }
    string HonorWord() { return ProfileNames[ProfileTier()]; }
    void HonorBar(float x, float y, float w)
    {
        Rect(x + w / 2f, y, w, 0.005f, 60, 60, 66, 220); Rect(x + w / 2f, y, 0.0015f, 0.01f, 200, 200, 204, 220);
        float f = honor / 100f; float half = w / 2f;
        if (f >= 0) Rect(x + half + half * f / 2f, y, half * f, 0.005f, 139, 224, 154, 240); else Rect(x + half + half * f / 2f, y, -half * f, 0.005f, 214, 70, 70, 240);
    }
    void Help(string s) { Rect(0.06f + 0.1f, 0.30f + 0.02f, 0.2f, 0.04f, 12, 14, 18, 215); Txt(s, 0.068f, 0.308f, 0.27f, 238, 238, 240, 255); }
    void Rect(float cx, float cy, float w, float h, int r, int g, int b, int a) { if (a > 0) Function.Call("DRAW_RECT", cx, cy, w, h, r, g, b, Math.Min(255, a)); }
    void Txt(string s, float x, float y, float sc, int r, int g, int b, int a) { Txt(s, x, y, sc, r, g, b, a, false); }
    void Txt(string s, float x, float y, float sc, int r, int g, int b, int a, bool centre)
    {
        if (a <= 0) return;
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", r, g, b, Math.Min(255, a));
        Function.Call("SET_TEXT_CENTRE", centre); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0); Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y, "STRING", s);
    }

    // test hook (<game>\viskills_test.txt, re-read when it changes): "xp <id> N", "honor N", "panel", "taichi"
    DateTime testStamp; bool testPanel;
    int testLook;
    void TestHook(Player pl, Ped me)
    {
        if (frame % 15 != 0) return;
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(dir, "viskills_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            foreach (string raw in File.ReadAllLines(p))
            {
                string[] a = raw.Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue; Log("test: " + raw.Trim());
                if (a[0] == "xp") AddXp(Array.IndexOf(Ids, a[1]), float.Parse(a[2], CultureInfo.InvariantCulture));
                if (a[0] == "honor") { if (a[1] == "set" && a.Length > 2) Honor(int.Parse(a[2]) - honor, "Test"); else Honor(int.Parse(a[1]), "Test"); }
                if (a[0] == "taichi") StartTaiChi(pl, me);
                if (a[0] == "psycho" && a.Length > 1) { double ps; if (double.TryParse(a[1], NumberStyles.Float, CultureInfo.InvariantCulture, out ps)) psychoSecs += ps; Log("test: psycho time now " + (int)psychoSecs + " s"); }
                if (a[0] == "profile" && a.Length > 1 && a[1] == "reset") { irredeemable = false; psychoSecs = 0; cracksShown = 0; honor = 0; Publish(); PublishList(); Save(); Log("test: profile reset"); }
                if (a[0] == "profile" && a.Length > 1 && a[1] == "show") ProfileCard("Test", Darkness(honor), Darkness(honor));
                if (a[0] == "lawn")
                {
                    for (float x = -500f; x <= 100f; x += 15f) for (float y = 450f; y <= 1000f; y += 15f)
                    {
                        string z = ""; try { z = Function.Call<string>("GET_NAME_OF_ZONE", x, y, 20f) ?? ""; } catch { }
                        if (z != "MIDPA") continue;
                        if (RoadDistance(new Vector3(x, y, 20f)) < 40f) continue;
                        Pointer gz = typeof(float); Function.Call("GET_GROUND_Z_FOR_3D_COORD", x, y, 60f, gz);
                        me.Position = new Vector3(x, y, (float)gz + 1f); Log("test: lawn at " + x + " " + y); x = 9999f; break;
                    }
                }
                if (a[0] == "zones")                                          // every zone of the map: code, name, a point in it
                {
                    var seen = new Dictionary<string, string>();
                    for (float x = -2600f; x <= 3000f; x += 80f) for (float y = -1200f; y <= 2600f; y += 80f)
                    {
                        string z = ""; try { z = Function.Call<string>("GET_NAME_OF_ZONE", x, y, 20f) ?? ""; } catch { }
                        if (z.Length == 0 || seen.ContainsKey(z)) continue;
                        string nm = ""; try { nm = Function.Call<string>("GET_STRING_FROM_TEXT_FILE", z) ?? ""; } catch { }
                        seen[z] = nm; Log("zone " + z + " = " + nm + " at " + x + " " + y);
                    }
                    Log("zones: " + seen.Count);
                }
                if (a[0] == "greet" || a[0] == "insult")                    // as if G were tapped / held next to the nearest civilian
                {
                    near.Clear(); try { foreach (Ped q in World.GetPeds(me.Position, 40f)) { if (q != null && q.Exists() && q != me) near.Add(q); if (near.Count >= 24) break; } } catch { }
                    { string types = ""; int nn = 0; foreach (Ped q in near) { try { types += q.PedType + (q.isInVehicle() ? "(car)" : "") + " "; } catch { } if (++nn >= 12) break; } Log("test: peds near: " + near.Count + " - " + types); }
                    Ped who = Nearest(me, 40f); Log("test: nearest civilian " + (who != null ? (who.Position - me.Position).Length().ToString("0.0") + " m" : "none"));
                    if (who != null) { me.Position = who.Position + new Vector3(1.2f, 0f, 0f); if (a[0] == "greet") { greetAt = -999; Honor(1, "Greeted a stranger"); try { Function.Call("SAY_AMBIENT_SPEECH", me, "GENERIC_HI", 1, 1, 0); } catch (Exception ex) { Log("speech: " + ex.Message); } } else { Honor(-2, "Antagonized a civilian"); try { Function.Call("SAY_AMBIENT_SPEECH", me, "GENERIC_INSULT", 1, 1, 0); } catch (Exception ex) { Log("speech: " + ex.Message); } } }
                }
                if (a[0] == "panel") { zDown = now - 5; testPanel = true; }
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
}
