// VI Drive (Project IV6 1.1, 2026-12-09) - Nexus post P5 (Fantajii): performance parts from the Pay 'n' Spray, a driving
// Focus that shows the police, and a compass along the top of the screen.
//  - PARTS, bought in a Pay 'n' Spray's menu (VI WAiNK asks this script through "VI.Drive.Parts" / "VI.Drive.Fit"):
//      ENGINE 1-3   the car pulls harder: its own acceleration x 1.09 / 1.19 / 1.32 (GTA IV has no tuning parts: the
//                   script adds a share of what the car gains each frame, only on all four wheels, going straight)
//      NITROUS      GTA 6's: hold Left Shift (pad: A) at FULL THROTTLE (or Press once / again: NitroPress=1) - about 3 s of
//                   thrust, blue flames from the tail pipes (the game's own blue blowtorch flame) with a blue light on the
//                   street, the view's edges tinted soft blue; the bottle refills by itself in 12 s. Its blue
//                   ring sits in VI Minimap's gauge row over the map (engine, fuel, nitrous), else a bar at the bottom.
//                   Some street cars he takes already have a kit (6 %, sports and muscle cars 22 %): a help box says so.
//      NEON         under-glow, 6 colours (the shop's Neon row changes the colour once it is fitted)
//    A registered car (VI Garage) keeps its parts in scripts\VIDrive.state; any other car keeps them while it exists.
//  - DRIVE FOCUS: Caps Lock (pad L3 + R3, Gunplay's Focus buttons) while driving and not aiming - the world slows to 0.45,
//    every police car and officer within 160 m is boxed in blue, a meter drains in 6 s and refills in 25 s of driving.
//  - COMPASS (off unless Compass=1 or the options menu): a heading strip at the top centre, the waypoint marked on it.
// Drawn on VI Minimap's UI layer (slot 12: focus, nitrous, the boxes; slot 13: the compass); without it the parts and the
// slow motion still work. Settings: scripts\VIDrive.ini. Log: scripts\VIDrive.log. Test hook: <game>\vidrive_test.txt
// (whole file, write it again for a new command): parts | fit <engine|nitro|neon> | nitro <0|1> | focus | compass <0|1> | car <model>
// | button <0|1> | flames <0|1|fx rx ry rz scale> | street <-1|0|1> | press <0|1> | nstate
using System;
using System.IO;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class VIDrive : Script
{
    bool Parts = true, FocusOn = true, Compass = false, LogOn = true;
    int NitroKey = 0xA0, FocusKey = 0x14;                  // Left Shift, Caps Lock
    ushort NitroPad = 0x0040, FocusPad = 0x00C0;          // L3 = the horn button (1.5, Nexus 1197827: A is GTA IV's handbrake); L3 + R3
    float FocusSeconds = 6f, FocusRefill = 25f, FocusScale = 0.45f, NitroSeconds = 3f, NitroRefill = 12f, NitroPush = 6.5f;      // (NX1: 9 took the Infernus 52 -> 149 km/h in 3 s)
    // (1210, GTA 6's nitrous) only at full throttle, Hold or Press, blue flames from the exhaust, a blue ring over the minimap,
    // and some street cars he takes already have a kit (sports and muscle cars more often)
    bool NitroThrottle = true, NitroPress = false, NitroFlames = true, NitroStreaks = true, StreetNitro = true;
    int StreetNitroChance = 6, StreetNitroSports = 22;
    string FlameFx = "drawn"; float FlameScale = 1.6f, FlameRX = 0f, FlameRY = 0f, FlameRZ = 0f;
    static readonly float[] ENGINE_K = { 0f, 0.08f, 0.16f, 0.24f };
    // (1210 e) his call: "remove from the mod for now, they not ready for release, they still look bad" - no neon is fitted or drawn
    //  until NeonReady is true again (the shop row, Fit("neon") and Neon() all check it); the code stays for the next pass
    const bool NeonReady = true;      // (1.2, 1211) back: his "fix the underlight" - the tubes now sit ON the outline (see NeonPoints)
    static readonly string[] NEON_NAME = { "Pink", "Blue", "Green", "Red", "Purple", "White", "Ice", "Amber", "Violet", "Teal", "Lime", "Coral" };
    static readonly int[,] NEON_RGB = { { 255, 40, 190 }, { 40, 120, 255 }, { 40, 255, 100 }, { 255, 30, 30 }, { 160, 60, 255 }, { 235, 240, 255 }, { 0,209,255 },{255,127,8},{91,29,255},{0,255,184},{182,255,6},{255,63,71} };

    class Kit { public Vehicle v; public int gid, engine, neon = -1; public bool nitro, found, told,lift; }
    readonly List<Kit> kits = new List<Kit>();
    readonly Dictionary<int, Kit> saved = new Dictionary<int, Kit>();      // garage id -> parts
    readonly string dir, logPath, statePath;
    readonly Stopwatch sw = Stopwatch.StartNew();
    double Now() { return sw.Elapsed.TotalSeconds; }

    public VIDrive()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory;
        logPath = Path.Combine(dir, "scripts\\VIDrive.log"); statePath = Path.Combine(dir, "scripts\\VIDrive.state");
        try { File.Delete(logPath); } catch { }
        OptInit(); LoadIni(); Load();
        Publish(true);
        Interval = 0;
        Tick += OnTick;
        Log("start: parts " + Parts + ", focus " + FocusOn + ", compass " + Compass + ", " + saved.Count + " registered cars with parts");
    }
    void Log(string s) { if (!LogOn) return; try { File.AppendAllText(logPath, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }

    // ---- settings (VIOptions writes the ini; read again within 2 s of a change)
    string optIni; DateTime optStamp; int optAt;
    DateTime OptStampNow() { try { if (Disk.Same(optIni, optStamp)) return optStamp; return File.Exists(optIni) ? File.GetLastWriteTimeUtc(optIni) : DateTime.MinValue; } catch { return optStamp; } }
    void OptInit() { optIni = Path.Combine(dir, @"scripts\VIDrive.ini"); optStamp = OptStampNow(); optAt = Environment.TickCount; }
    bool OptChanged() { int t = Environment.TickCount; if (unchecked(t - optAt) < 2000) return false; optAt = t; DateTime st = OptStampNow(); if (st == optStamp) return false; optStamp = st; return true; }
    void LoadIni()
    {
        try
        {
            if (!File.Exists(optIni)) return;
            pipeFix.Clear();
            foreach (string ln in File.ReadAllLines(optIni))
            {
                string[] kv = ln.Split('='); if (kv.Length != 2) continue; string k = kv[0].Trim().ToLowerInvariant(), v = kv[1].Split(';')[0].Trim(); float f; int iv;
                bool hf = float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f), b = v == "1" || v.ToLowerInvariant() == "true";
                bool hi = v.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ? int.TryParse(v.Substring(2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out iv) : int.TryParse(v, out iv);
                switch (k)
                {
                    case "matchedtuning":matched=b;break;case "parts": Parts = b; break; case "focus": FocusOn = b; break; case "compass": Compass = b; break; case "log": LogOn = b; break;
                    case "nitrokey": if (hi) NitroKey = iv; break; case "focuskey": if (hi) FocusKey = iv; break;
                    case "nitropad": if (hi) NitroPad = (ushort)iv; break; case "focuspad": if (hi) FocusPad = (ushort)iv; break;
                    case "focusseconds": if (hf && f > 1f) FocusSeconds = f; break; case "focusrefill": if (hf && f > 1f) FocusRefill = f; break;
                    case "focusscale": if (hf && f >= 0.2f && f <= 1f) FocusScale = f; break;
                    case "nitroseconds": if (hf && f > 0.5f) NitroSeconds = f; break; case "nitrorefill": if (hf && f > 1f) NitroRefill = f; break; case "nitropush": if (hf && f > 0f) NitroPush = f; break;
                    case "nitrothrottle": NitroThrottle = b; break; case "nitropress": NitroPress = b; break; case "nitrohornquiet": NitroHornQuiet = b; break;
                    case "realpipes": RealPipes = b; break;
                    case "nitroflames": NitroFlames = b; break; case "nitrostreaks": NitroStreaks = b; break; case "streetnitro": StreetNitro = b; break;
                    case "streetnitrochance": if (hi) StreetNitroChance = Math.Max(0, Math.Min(100, iv)); break;
                    case "streetnitrosports": if (hi) StreetNitroSports = Math.Max(0, Math.Min(100, iv)); break;
                    case "flamelead": if (hf && f >= 0f && f <= 3f) FlameLead = f; break;
                    case "pipefix":
                        {   // (1210 g) PipeFix = MODELHASH  bx by bz  x y z: when that model's exhaust bone reads (+-bx, by, bz) - that one
                            // model file, not every car of the name - its pipe pair is really at +-x, y, z (car space)
                            string[] pf = v.Split(new[] { ' ', ',', '\t' }, StringSplitOptions.RemoveEmptyEntries); int mh; float[] q = new float[6]; bool ok = pf.Length == 7;
                            if (ok) ok = int.TryParse(pf[0].Replace("0x", "").Replace("0X", ""), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out mh); else mh = 0;
                            for (int i = 0; ok && i < 6; i++) ok = float.TryParse(pf[i + 1], NumberStyles.Float, CultureInfo.InvariantCulture, out q[i]);
                            if (ok) pipeFix[mh] = new[] { new Vector3(Math.Abs(q[0]), q[1], q[2]), new Vector3(Math.Abs(q[3]), q[4], q[5]) };
                            break;
                        }
                    case "remixflames": FlameApi = b; break; case "rtxflamelead": if (hf && f >= 0f && f <= 4f) RtxLead = f; break; case "flameglow": if (hf && f >= 0f && f <= 200f) FlameGlow = f; break; case "flamelength": if (hf && f >= 0.2f && f <= 3f) FlameLen = f; break;
                    case "neon": NeonOn = b; break; case "neontubes": NeonTubes = b; break; case "neonbrightness": if (hf && f >= 0f && f <= 4f) NeonBrightness = f; break;
                    case "flamefx": if (v.Length > 2) FlameFx = v; break; case "flamescale": if (hf && f > 0.05f) FlameScale = f; break;
                    case "flamerot": { string[] r3 = v.Split(' ', ','); float q; int n3 = 0; foreach (string t in r3) { if (t.Length == 0 || !float.TryParse(t, NumberStyles.Float, CultureInfo.InvariantCulture, out q)) continue; if (n3 == 0) FlameRX = q; else if (n3 == 1) FlameRY = q; else if (n3 == 2) FlameRZ = q; n3++; } break; }
                }
            }
        }
        catch { optStamp = DateTime.MinValue; }
    }

    // ---- the parts: what a car has, what the shop fits
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)]
    static extern int MM_DriveLift(int handle,int enabled,short[] keep,int count,int bones);
    readonly Dictionary<int,short[]> unsprung=new Dictionary<int,short[]>();
    readonly Dictionary<int,int> skeletons=new Dictionary<int,int>();
    bool specsLoaded;
    int LiftState(Vehicle v) {
        if(!Parts || !OriginalCar(v) || !v.Model.isCar)return -1;
        if(!specsLoaded){
            specsLoaded=true;
            foreach(string line in File.ReadAllLines(Path.Combine(dir,@"scripts\VIModShop.susp"))){
                if(line.Length==0 || line[0]=='#')continue;
                string[] a=line.Split('\t');if(a.Length<4)continue;
                short[] keep=Array.ConvertAll(a[2].Split(' '),short.Parse);
                int hash=new Model(a[0]).Hash;
                if(keep.Length>=4 && keep.Length<=24){unsprung[hash]=keep;skeletons[hash]=int.Parse(a[1]);}
            }
        }
        if(!skeletons.ContainsKey(v.Model.Hash))return -1;
        Kit k=KitOf(v,false);
        return k!=null && k.lift?1:0;
    }
    bool Lift(Vehicle v,bool on) {
        try{
            if(LiftState(v)<0)return false;
            int hash=v.Model.Hash;
            short[] keep=unsprung[hash];
            return MM_DriveLift(((GTA.@base.iHandleObject)v).Handle,on?1:0,keep,keep.Length,skeletons[hash])==1;
        }catch{return false;}
    }
    void Publish(bool on)
    {
        try
        {
            AppDomain d = AppDomain.CurrentDomain;
            d.SetData("VI.Drive.Lift",on && Parts?new Func<Vehicle,int>(LiftState):null);
            d.SetData("VI.Drive.Glow",on && Parts && NeonOn ? NEON_NAME : null);
            d.SetData("VI.Drive.Parts", on && Parts ? new Func<Vehicle, string>(PartsOf) : null);
            d.SetData("VI.Drive.Fit", on && Parts ? new Func<Vehicle, string, string>(Fit) : null);
        }
        catch { }
    }
    int GarageId(Vehicle v) { try { Func<Vehicle, int> f = AppDomain.CurrentDomain.GetData("VI.Garage.IdOf") as Func<Vehicle, int>; return f != null ? f(v) : 0; } catch { return 0; } }
    static bool OriginalCar(Vehicle v)
    {
        if(v==null)return false;
        try {
            Func<Vehicle,bool> original=AppDomain.CurrentDomain.GetData("VI.ModShop.Original") as Func<Vehicle,bool>;
            return original!=null && original(v);
        } catch {return false;}
    }
    Kit KitOf(Vehicle v, bool make)
    {
        if (!OriginalCar(v)) return null;
        for (int i = kits.Count - 1; i >= 0; i--)
        {
            bool gone = false; try { gone = kits[i].v == null || !kits[i].v.Exists(); } catch { gone = true; }
            if (gone) { kits.RemoveAt(i); continue; }
            if (kits[i].v == v) return kits[i];
        }
        int gid = GarageId(v); Kit s;
        if (gid > 0 && saved.TryGetValue(gid, out s)) { s.v = v; kits.Add(s); Log("parts back on garage car " + gid + ": " + Describe(s)); return s; }
        if (!make) return null;
        Kit k = new Kit(); k.v = v; k.gid = gid; kits.Add(k); return k;
    }
    static string Describe(Kit k) { return "engine " + k.engine + ", nitrous " + (k.nitro ? "yes" : "no") + ", neon " + (k.neon >= 0 ? NEON_NAME[k.neon] : "none"); }
    // "engine|nitro|neon|neon name": engine 0-3, nitro 0/1, neon -1 (none) or 0-5
    string PartsOf(Vehicle v)
    {
        if(!OriginalCar(v))return null;
        Kit k = KitOf(v, false);
        return k == null ? "0|0|-1|" : k.engine + "|" + (k.nitro ? 1 : 0) + "|" + k.neon + "|" + (k.neon >= 0 ? NEON_NAME[k.neon] : "");
    }
    // the shop has taken the money: fit it, and say what happened (null = nothing fitted)
    string Fit(Vehicle v, string part)
    {
        Kit k = KitOf(v, true); if (k == null) return null;
        if (k.gid == 0) k.gid = GarageId(v);
        string note = null;
        if(part=="lift" || part=="standard") {
            bool on=part=="lift";
            if(k.lift==on || !Lift(v,on))return null;
            k.lift=on;note=on?"Lift kit fitted (+35 mm)":"Lift kit removed";
        }
        else if (part == "engine") { if (k.engine >= 3) return null; k.engine++; note = "Engine upgraded - level " + k.engine + " of 3"; }
        else if (part == "nitro") { if (k.nitro) return null; k.nitro = true; k.found = false; k.told = true; nitroLeft = 1f; note = "Nitrous fitted - " + HowTo(); }
        else if (part.StartsWith("neon="))
        {
            int n; if(!NeonReady || !NeonOn || !int.TryParse(part.Substring(5),out n) || n < -1 || n>=NEON_NAME.Length) return null;
            k.neon=n; note=n<0?"Underglow off":"Underglow "+NEON_NAME[n];
        }
        else if (part == "neon") { if (!NeonReady) return null; k.neon = (k.neon + 1) % NEON_NAME.Length; note = "Neon: " + NEON_NAME[k.neon]; }
        else return null;
        if (k.gid > 0) { saved[k.gid] = k; Save(); }
        if (v == lastVeh) kit = k;      // (the car he sits in: the parts work at once, not only after he gets in again)
        Log("fitted " + part + " on " + ModelName(v) + (k.gid > 0 ? " (garage car " + k.gid + ")" : "") + ": " + Describe(k));
        return note;
    }
    string HowTo() { return (NitroPress ? "press " : "hold ") + KeyName(NitroKey) + " (pad " + PadName(NitroPad) + ")" + (NitroThrottle ? " at full throttle" : " while driving"); }
    static string PadName(ushort m) { return m == 0x1000 ? "A" : m == 0x2000 ? "B" : m == 0x4000 ? "X" : m == 0x8000 ? "Y" : m == 0x0040 ? "L3" : m == 0x0080 ? "R3" : m == 0x0100 ? "LB" : m == 0x0200 ? "RB" : "0x" + m.ToString("X4"); }
    // (1210) GTA 6: "some customised cars you steal already have it" - one roll per car he drives off in (not his registered cars)
    static readonly string[] SPORTY = { "INFERNUS", "TURISMO", "COMET", "BANSHEE", "SULTAN", "SULTANRS", "COQUETTE", "SUPERGT", "F620", "FELTZER", "FUTO",
        "RUINER", "SABREGT", "SABRE", "DUKES", "VIGERO", "STALION", "BUCCANEER", "PHOENIX", "BULLET", "BATI", "BATI2", "NRG900", "PCJ", "HAKUCHOU", "HELLFURY", "SENTINEL", "URANUS", "BLISTA", "PENUMBRA", "TAMPA" };
    static readonly string[] NO_KIT = { "POLICE", "POLICE2", "POLPATRIOT", "NOOSE", "NSTOCKADE", "FBI", "PSTOCKADE", "AMBULANCE", "FIRETRUK", "BUS", "COACH",
        "AIRTUG", "RIPLEY", "FORKLIFT", "TRASH", "BIFF", "FLATBED", "MULE", "PACKER", "PHANTOM", "BENSON", "BOXVILLE", "STOCKADE", "TOURMAV", "POLMAV", "MAVERICK", "ANNIHILATOR", "SUBWAY", "TRAIN", "CABLECAR" };
    readonly List<Vehicle> rolled = new List<Vehicle>(); readonly Random rnd = new Random(); int testStreet = -1;
    Kit StreetRoll(Vehicle v)
    {
        if (!Parts || !StreetNitro || v == null) return null;
        for (int i = rolled.Count - 1; i >= 0; i--) { bool gone = false; try { gone = rolled[i] == null || !rolled[i].Exists(); } catch { gone = true; } if (gone) rolled.RemoveAt(i); else if (rolled[i] == v) return null; }
        rolled.Add(v); if (rolled.Count > 80) rolled.RemoveAt(0);
        if (GarageId(v) > 0) return null;
        string nm = ""; try { nm = (v.Name ?? "").ToUpperInvariant(); } catch { }
        try { Model m = v.Model; if (m.isBoat || m.isHelicopter) return null; } catch { }
        foreach (string x in NO_KIT) if (nm == x) return null;
        bool sporty = false; foreach (string x in SPORTY) if (nm == x) sporty = true;
        int chance = sporty ? StreetNitroSports : StreetNitroChance, roll = rnd.Next(100);
        bool has = testStreet >= 0 ? testStreet > 0 : roll < chance;
        Log("street car " + nm + ": " + (sporty ? "sporty, " : "") + chance + " % chance, " + (has ? "it has NITROUS" : "no kit") + (testStreet >= 0 ? " (test)" : ""));
        if (!has) return null;
        Kit k = KitOf(v, true); if (k == null) return null; k.nitro = true; k.found = true; return k;
    }
    // GTA 6's top-left help box (VI HUD's queue), else the game's own text
    static void Help(string s)
    {
        try
        {
            AppDomain d = AppDomain.CurrentDomain; object al = d.GetData("VIHud.Alive");
            if (al is int && Math.Abs(unchecked(Environment.TickCount - (int)al)) < 2000) { string q = d.GetData("VI.HelpQ") as string; d.SetData("VI.HelpQ", (q ?? "") + "5||" + s.Replace("\n", " ") + "\n"); return; }
        }
        catch { }
        try { Game.DisplayText(s, 4000); } catch { }
    }
    static string KeyName(int vk) { return vk == 0xA0 ? "LEFT SHIFT" : vk == 0xA1 ? "RIGHT SHIFT" : vk == 0x14 ? "CAPS LOCK" : vk >= 0x41 && vk <= 0x5A ? ((char)vk).ToString() : "0x" + vk.ToString("X2"); }
    static string ModelName(Vehicle v) { try { return v.Name; } catch { return "car"; } }
    void Load()
    {
        try
        {
            if (!File.Exists(statePath)) return;
            foreach (string ln in File.ReadAllLines(statePath))
            {
                string[] a = ln.Split('|'); int id, en, ne; if (a.Length < 5 || a[0] != "G" || !int.TryParse(a[1], out id) || id <= 0) continue;
                Kit k = new Kit(); k.gid = id; int.TryParse(a[2], out en); k.engine = Math.Max(0, Math.Min(3, en)); k.nitro = a[3] == "1";
                if (int.TryParse(a[4], out ne)) k.neon = ne >= 0 && ne < NEON_NAME.Length ? ne : -1;
                k.lift=a.Length>5 && a[5]=="1"; saved[id] = k;
            }
        }
        catch (Exception ex) { Log("state: " + ex.Message); }
    }
    void Save()
    {
        try
        {
            System.Text.StringBuilder sb = new System.Text.StringBuilder("# VI Drive - parts on registered cars: G|garage id|engine|nitrous|neon|lift\r\n");
            foreach (KeyValuePair<int, Kit> kv in saved) sb.Append("G|" + kv.Key + "|" + kv.Value.engine + "|" + (kv.Value.nitro ? 1 : 0) + "|" + kv.Value.neon + "|" + (kv.Value.lift?1:0) + "\r\n");
            File.WriteAllText(statePath, sb.ToString());
        }
        catch (Exception ex) { Log("save: " + ex.Message); }
    }

    // ---- input
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vKey);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [StructLayout(LayoutKind.Sequential)] struct XPad { public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [StructLayout(LayoutKind.Sequential)] struct XState { public uint packet; public XPad pad; }
    [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetStateRaw(uint index, out XState st);
    int padSlot = -1, padScanAt, padRT, padLX; bool padBroken;
    ushort PadButtons()
    {
        if (padBroken) return 0;
        try
        {
            XState st;
            padRT = 0; padLX = 0;
            if (padSlot >= 0 && XInputGetStateRaw((uint)padSlot, out st) == 0) { padRT = st.pad.rt; padLX = st.pad.lx; return st.pad.buttons; }
            padSlot = -1; int t = Environment.TickCount; if (padScanAt != 0 && unchecked(t - padScanAt) < 2000) return 0; padScanAt = t | 1;
            for (uint i = 0; i < 4; i++) if (XInputGetStateRaw(i, out st) == 0) { padSlot = (int)i; padRT = st.pad.rt; padLX = st.pad.lx; return st.pad.buttons; }
        }
        catch { padBroken = true; }
        return 0;
    }
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id;
    bool Fg() { if (testFg) return true; try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid == myPid; } catch { return false; } }
    bool Key(int vk) { return vk != 0 && (GetAsyncKeyState(vk) & 0x8000) != 0; }

    // ---- the frame
    Vehicle lastVeh; Kit kit; double lastT; float lastSpd; bool wasIn;
    float nitroLeft = 1f, engAdded; double nitroUsedAt = -99; bool nitroWas; int nitroBursts;
    bool nitroLatched, nitroHeldWas, needRelease; float boostFx, pubLast = -2f; double gidAt, boostEndAt = -99, rumbleAt;
    static string Cap(string s) { return string.IsNullOrEmpty(s) ? s : char.ToUpperInvariant(s[0]) + s.Substring(1); }
    float focusMeter = 1f, scaleNow = 1f; bool focus, focusKeyWas, scaleOurs; double focusAt; int focusCops;
    bool testNitro, testFocusPress, testFlames, testButton, testFg, testOld, telem; int testFocusLogs;
    double telemAt; float telHead = -999f, telEng, telShift, telGrip; int telGripN;
    readonly List<Ped> cops = new List<Ped>(); double copScanAt;
    void OnTick(object s, EventArgs e)
    {
        try { Frame(); }
        catch (Exception ex) { Log("err " + ex.GetType().Name + ": " + ex.Message); FocusEnd("error"); }
    }
    void Frame()
    {
        if (OptChanged()) { bool p0 = Parts; LoadIni(); if (p0 != Parts) Publish(true); if (!FocusOn) FocusEnd("off in the options"); Log("options: parts " + Parts + ", focus " + FocusOn + ", compass " + Compass); }
        double now = Now(); float dt = (float)Math.Min(0.1, Math.Max(0.001, now - lastT)); lastT = now;
        TestHook();
        Ped me = Player.Character;
        bool alive = false; try { alive = me != null && me.Exists() && me.isAlive; } catch { }
        Vehicle v = null; bool driver = false;
        if (alive) { try { if (me.isInVehicle()) { v = me.CurrentVehicle; driver = v != null && v.GetPedOnSeat(VehicleSeat.Driver) == me; } } catch { v = null; } }
        if (!alive || !driver) { if (focus) FocusEnd(alive ? "out of the driver's seat" : "dead"); }
        if ((v != lastVeh || !wasIn) && driver)
        {
            assistReady=false; lastVeh = v; kit = KitOf(v, false); if (kit == null) kit = StreetRoll(v);
            lastSpd = 0f; pullWindow=shiftWindow=0; nePrev=false; nitroLeft = 1f; engAdded = 0f; nitroLatched = false; boostFx = 0f; FlamesOff("another car");
            if (kit != null)
            {
                if(Parts && kit.lift && !Lift(v,true))Log("lift deferred: incompatible or already lowered");
                Log("in a car with parts: " + Describe(kit) + (kit.found ? " (found on the street)" : ""));
                if (kit.nitro && !kit.told) { kit.told = true; Help((kit.found ? "Lucky - this car came with NITROUS fitted. " : "This car has NITROUS. ") + Cap(HowTo()) + "."); }
            }
        }
        if (watchUntil > 0) WatchTick(v);
        if (!driver) { kit = KitOf(lastVeh, false); FlamesOff("out of the driver's seat"); boostFx = 0f; nitroWas = false; }
        if (driver && kit != null && kit.gid == 0 && now >= gidAt)
        {   // a found kit stays on the car once he registers it (VI Garage)
            gidAt = now + 2.0; int g = GarageId(v); if (g > 0) { kit.gid = g; saved[g] = kit; Save(); Log("parts kept on garage car " + g + ": " + Describe(kit)); }
        }
        ui.Length = 0; wui.Length = 0; PipeLogFlush();
        if (driver && kit != null && kit.nitro && RealPipes && v != pipeAsked) { pipeAsked = v; Vector3[] pq; try { PipesFor(v.Model.Hash, out pq); } catch { } }      // (read while he drives, before the first burst)
        bool fg = Fg(); ushort pad = fg ? PadButtons() : (ushort)0;
        if (hornLog && driver) HornLog(pad);
        bool hasN = false;
        if (driver && Parts && kit != null && fg && !Game.Paused && Player.CanControlCharacter) {
            Performance(v,dt,fg,pad);hasN=kit.nitro;
        } else {
            assistReady=false;pullWindow=shiftWindow=0;
            nitroLatched=nitroWas=nitroHeldWas=false;
            boostFx=0;boostEndAt=-99;
            FlamesOff("drive control suspended");
        }
        if (telem && driver && v != null) Telemetry(v, fg, now);
        float pubN = hasN ? nitroLeft + (boostFx > 0.05f ? 10f : 0f) : -1f;
        if (pubN != pubLast) { pubLast = pubN; try { AppDomain.CurrentDomain.SetData("VI.Drive.Nitro", pubN); } catch { } }
        if (NeonReady && Parts && lastVeh!=null)
        {
            int colour=kit==null?-1:kit.neon;
            int[] sample=AppDomain.CurrentDomain.GetData("VI.ModShop.Glow") as int[];
            if (sample!=null && sample.Length>=3 && Math.Abs((long)unchecked(Environment.TickCount-sample[0]))<650 &&
                lastVeh.Exists() && ((GTA.@base.iHandleObject)lastVeh).Handle==sample[1]) colour=sample[2];
            if(colour>=0 && colour<NEON_NAME.Length) Neon(lastVeh,me,colour);
            else { nePrev=false; neTubeSt=0; }
        }
        if (FocusOn) FocusTick(me, v, driver, dt, fg, pad, now);
        if (ui.Length > 0) UiSend(12); else UiClear(12);

        if (wui.Length > 0) WorldSend(); else UiClear(16);
        if (Compass && alive) CompassDraw(me); else UiClear(13);
        wasIn = driver;
    }

    // engine and nitrous: a share of what the car gains, a push while the bottle lasts
    bool assistReady;
    float pullWindow,shiftWindow;
    // Add only the forward component. SET_CAR_FORWARD_SPEED can also
    // discard steering slip and suspension velocity on a ramp or after a cut.
    static bool AssistDelta(float x,float y,float z,float vx,float vy,float vz,
                            float add,out float ax,out float ay) {
        ax=ay=0;
        float norm=x*x+y*y;
        if(!(add>0 && add<=3 && norm>.64f && norm<=1.05f && Math.Abs(z)<.55f &&
             Math.Abs(vz)<10 && Math.Abs(vx)<100 && Math.Abs(vy)<100))return false;
        float scale=1f/(float)Math.Sqrt(norm);
        x*=scale;y*=scale;
        float f=x*vx+y*vy;
        if(f<1.5f || Math.Abs(vx*y-vy*x)>Math.Min(1.5f,.095f*f))return false;
        ax=x*add;ay=y*add;
        return true;
    }
    static float ShiftAssist(int stage,float gain,float dt,ref float pull,ref float shift) {
        if(stage<1 || gain < -1.6f || gain>12f || dt<=0 || dt>.12f) {pull=shift=0;return 0;}
        if(gain>1.3f) {pull=Math.Min(.24f,pull+dt);shift=0;return 0;}
        if(pull>=.18f && gain<.35f) {shift=.12f;pull=0;}
        if(shift<=0) {pull=Math.Max(0,pull-dt);return 0;}
        float t=Math.Min(shift,dt);shift-=t;
        return Math.Min(3,stage)*.63f*t;
    }
    static float GripAssist(float lateral,int stage,float dt) {
        if(Math.Abs(lateral)>3.5f || dt<=0 || dt>.12f || stage<=0)return 0f;
        return lateral*Math.Min(.12f,.42f*stage*dt);
    }
    void Performance(Vehicle v, float dt, bool fg, ushort pad)
    {
        float spd = 0f; try { spd = v.Speed; } catch { return; }
        float gain = (spd - lastSpd) / dt; lastSpd = spd;
        bool wheels = false; try { wheels = Function.Call<bool>("IS_VEHICLE_ON_ALL_WHEELS", v); } catch { }
        Vector3 travel; bool straight = Straight(v,spd,dt,out travel);
        // Require consecutive grounded samples. The first after returning from
        // a shop, cutscene or jump establishes a baseline, never an impulse.
        bool stable = wheels && assistReady;
        assistReady = wheels;
        if(!stable){gain=0;pullWindow=shiftWindow=0;}
        // (NX8, NX11) a held burst burns on through wobbles, turns and slides like GTA 6's (a bike's lean, a car swinging to the
        // kerb broke it, flames off 0.8 s): only the push itself waits for the frames that go straight with the wheels down
        float add = 0f;
        // (1.2.1, TahaEren 12-16: "loses traction (spins its wheels) and fails to turn left or right" with engine stages) the push
        // set the car's forward speed every frame it accelerated - also while he steered out of a straight line (still inside the
        // 10-degree "straight" test), so the slip the tyres turn the car with was wiped each frame; and the grip assist below rewrote
        // the velocity in every bend at full throttle. Now: the push only while he is not steering, no velocity rewrite in bends.
        bool steering = !testOld && Steering(fg);
        if (kit.engine > 0 && stable && straight && !steering && spd > 2f && spd < 75f && gain > 0.4f && gain < 25f) { float e = gain * ENGINE_K[kit.engine] * dt; add += e; engAdded += e; telEng += e; }
        // GTA 6: the button only fires the nitrous at full throttle (Hold, or Press once to start / again to stop)
        // Pair each engine with torque fill during brief full-throttle
        // interruptions. Leave launches, braking, slides and impacts alone.
        if(matched && kit.engine>0 && stable && spd>6f && spd<60f && Throttle(fg) &&
           !v.isRequiredForMission && v.Model.isCar && !Function.Call<bool>("GET_MISSION_FLAG") &&
           !Key(0x20) && !Key(0x53) && (pad&4096)==0) {
            if(straight && !steering) { float sa=ShiftAssist(kit.engine,gain,dt,ref pullWindow,ref shiftWindow); add+=sa; telShift+=sa; }
            else if(!testOld) pullWindow=shiftWindow=0;      // (1.2.1) no grip assist: the tyres do the turning
            else {
                pullWindow=shiftWindow=0;
                Vector3 vel=v.Velocity, fwd=v.Direction, side=new Vector3(fwd.Y,-fwd.X,0f);
                if(Vector3.Dot(vel,fwd)>5 && Math.Abs(gain)<8f) {
                    float correction=GripAssist(Vector3.Dot(vel,side),kit.engine,dt);
                    if(Math.Abs(correction)>.001f) { v.Velocity=vel-side*correction; telGrip+=Math.Abs(correction); telGripN++; }
                }
            }
        } else pullWindow=shiftWindow=0;
        if (NitroHornQuiet && fg && kit.nitro && NitroPad == 0x0040 && (!NitroThrottle || Throttle(fg)) && L3Kept()) pad |= 0x0040;
        bool held = kit.nitro && ((fg && (Key(NitroKey) || (NitroPad != 0 && (pad & NitroPad) == NitroPad && (pad & FocusPad) != FocusPad))) || testNitro || testButton);
        bool want;
        if (NitroPress && !testNitro) { if (held && !nitroHeldWas) { nitroLatched = !nitroLatched; Log("nitrous: " + (nitroLatched ? "on (press)" : "off (press)")); } want = nitroLatched; }
        else want = held;
        nitroHeldWas = held;
        bool throttle = !NitroThrottle || testNitro || Throttle(fg);
        // (NX1) an empty bottle cuts out until the button is let go (it re-fired 1 % bursts while held), a new burst needs 12 %
        // (NX2) a burst cut by a crash or a slide does not stutter back on at once (it re-fired 3 bursts in a second): 0.8 s
        double now = Now();
        if (!held) needRelease = false;
        if (!want) holdOffUntil = 0;
        bool boosting = want && throttle && !needRelease && (nitroWas ? nitroLeft > 0.01f : nitroLeft >= 0.12f && now >= holdOffUntil) && spd > 1.5f;
        if (nitroWas && !boosting && want) holdOffUntil = now + 0.8;
        if (want && !throttle && !nitroWas && now - noThrottleSaid > 6.0) { noThrottleSaid = now; Log("nitrous: button without full throttle - nothing (GTA 6)"); }
        if (boosting)
        {
            if (!nitroWas) { nitroBursts++; Log("nitrous: burst " + nitroBursts + " at " + (int)(spd * 3.6f) + " km/h, bottle " + (int)(nitroLeft * 100) + " %"); }
            nitroLeft = Math.Max(0f, nitroLeft - dt / NitroSeconds); nitroUsedAt = now; boostEndAt = now;
            if (spd < 80f && straight && stable && !steering) add += NitroPush * dt;      // (NX9: a push in a wheelie threw the PCJ 3 m up - wheels down only)
            if (nitroLeft <= 0.01f) { Log("nitrous: the bottle is empty at " + (int)(spd * 3.6f) + " km/h"); nitroLatched = false; needRelease = held; }
        }
        else if (now - nitroUsedAt > 1.5) nitroLeft = Math.Min(1f, nitroLeft + dt / NitroRefill);
        nitroWas = boosting;
        if (add>0f && stable && straight && !steering) {
            try {
                Vector3 axis=v.Direction,vel=travel;float ax,ay;
                if(AssistDelta(axis.X,axis.Y,axis.Z,vel.X,vel.Y,vel.Z,add,out ax,out ay)){
                    // A center impulse leaves the base physics in charge of slip,
                    // springs and contact. Do not set Vehicle.Velocity on CE.
                    v.ApplyForce(new Vector3(ax,ay,0f));
                    lastSpd=spd+add;
                }
            }catch{assistReady=false;}
        }
        // the look: flames held 0.15 s past a one-frame gap (a bump must not blink them), the screen eased in and out
        bool show = (kit.nitro && now - boostEndAt < 0.15) || testFlames;
        boostFx += ((show ? 1f : 0f) - boostFx) * Math.Min(1f, dt * (show ? 9f : 3.2f)); if (boostFx < 0.01f) boostFx = 0f;
        if (show) { Flames(v, now); Rumble(now); } else FlamesOff("burst over");
        if (kit.nitro && uiOn)
        {
            if (!RowAlive()) NitroGauge(boosting);      // without VI Minimap's gauge row: the bar at the bottom
            if (boostFx > 0f && NitroStreaks) Streaks(boostFx, now);
        }
    }
    double noThrottleSaid = -99, holdOffUntil;
    bool Steering(bool fg)
    {   // his hands on the wheel: the left stick off centre, or the steer keys / game keys held
        if (Math.Abs(padLX) > 4200) return true;
        if (fg && (Key(0x41) || Key(0x44) || Key(0x25) || Key(0x27))) return true;
        try { if (fg && (Game.isGameKeyPressed(GameKey.MoveLeft) || Game.isGameKeyPressed(GameKey.MoveRight))) return true; } catch { }
        return false;
    }
    void Telemetry(Vehicle v, bool fg, double now)
    {   // (1.2.1 tests) every 0.2 s: speed, heading, yaw rate, slip, the stage and what the assists added
        if (now < telemAt) return;
        try
        {
            float h = v.Heading, spd = v.Speed; Vector3 vel = v.Velocity, f = v.Direction; f.Z = 0f; if (f.Length() > 0.1f) f.Normalize();
            Vector3 side = new Vector3(f.Y, -f.X, 0f); float slip = Vector3.Dot(vel, side);
            float yaw = 0f; double span = now - (telemAt - 0.2); if (telHead > -900f) { float d = h - telHead; while (d > 180f) d -= 360f; while (d < -180f) d += 360f; yaw = d / (float)Math.Max(0.05, span); }
            Log("telem " + (kit != null ? kit.engine : 0) + (testOld ? " old" : " new") + " v " + N(spd * 3.6f) + " km/h head " + N(h) + " yaw " + N(yaw) + " deg/s slip " + N(slip) +
                " thr " + (Throttle(fg) ? 1 : 0) + " steer " + (Steering(fg) ? 1 : 0) + " push " + N(telEng * 3.6f) + " shift " + N(telShift * 3.6f) + " grip " + N(telGrip) + "/" + telGripN +
                " pos " + N(v.Position.X) + " " + N(v.Position.Y));
            telHead = h;
        }
        catch (Exception ex) { Log("telem: " + ex.Message); }
        telEng = telShift = telGrip = 0f; telGripN = 0; telemAt = now + 0.2;
    }
    // (1.5) L3 is the horn too: in a car with nitrous, at full throttle, that press belongs to the nitrous and VIMinimap.asi keeps it from the
    // game until it is let go. Every other press still sounds the horn. True while such a press is down
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_PadKeep(int mask);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_PadTest(int buttons, int rt, int ms);
    bool NitroHornQuiet = true, keepBroken, hornLog, hornWas, l3Was;
    bool L3Kept() { if (keepBroken) return false; try { return (MM_PadKeep(0x0040) & 0x0040) != 0; } catch { keepBroken = true; return false; } }
    void HornLog(ushort pad)
    {   // (test) what the game hears against what is pressed
        bool h = false; try { h = Function.Call<bool>("IS_PLAYER_PRESSING_HORN", Player); } catch { } bool l = (pad & 0x0040) != 0;
        if (h != hornWas || l != l3Was) Log("horn test: L3 " + (l ? "down" : "up") + ", the game's horn " + (h ? "ON" : "off") + ", full throttle " + Throttle(true) + ", nitrous in the car " + (kit != null && kit.nitro) + ", burning " + nitroWas);
        hornWas = h; l3Was = l;
    }
    bool Throttle(bool fg)
    {   // full throttle: the right trigger nearly all the way, or the accelerate key (W / Up)
        if (padRT >= 200) return true;
        if (fg && (Key(0x57) || Key(0x26))) return true;
        try { if (fg && Game.isGameKeyPressed(GameKey.MoveForward)) return true; } catch { }
        return false;
    }
    bool RowAlive()
    {   // VI Minimap's C# half stamps "VI.Minimap.Row" every frame it draws: then our ring sits in GTA 6's gauge row over the map
        try { object o = AppDomain.CurrentDomain.GetData("VI.Minimap.Row"); return o is int && Math.Abs(unchecked(Environment.TickCount - (int)o)) < 1000; } catch { return false; }
    }
    void Rumble(double now)
    {
        if (padSlot < 0 || now < rumbleAt) return; rumbleAt = now + 0.12;
        try { Function.Call("SHAKE_PAD", 0, 140, 150); } catch { }
    }

    // ---- GTA 6's blue exhaust flames: a blue jet drawn from each tail pipe (NX1: GTA IV gives scripts no blue flame - its
    // blowtorch gave no handle, the gas burner is a big orange cloud), a blue light behind the car; FlameFx = an effect name tries one
    readonly int[] fxH = new int[2]; int fxN; bool fxLive; Vehicle fxCar; int fxSaid;
    readonly List<Vector3> exAt = new List<Vector3>(), exDir = new List<Vector3>(); bool exGuess; int exHash, exSaid; Vector3 exMn, exMx;
    void Exhausts(Vehicle v)
    {   // the model's own pipes when its bones are read ("the real tail pipes" below), else guessed from the car's box: low at the
        // back, a hand either side of the middle (a bike: one, right side), pointing straight back
        exAt.Clear(); exDir.Clear(); exGuess = false; exHash = 0; try { exHash = v.Model.Hash; } catch { }
        exMn = new Vector3(-0.9f, -2.2f, -0.6f); exMx = new Vector3(0.9f, 2.2f, 0.9f);      // the car's box: what hides a flame
        try { Vector3 a = new Vector3(), b = new Vector3(); v.Model.GetDimensions(ref a, ref b); if (b.Y - a.Y > 1f && b.X - a.X > 0.3f) { exMn = a; exMx = b; } } catch { }
        Vector3[] p = null; bool known = RealPipes && exHash != 0 && PipesFor(exHash, out p);
        Vector3[] fx;
        if (known && p != null && p.Length >= 2 && pipeFix.TryGetValue(exHash, out fx))
        {   // (1210 g) PipeFix in VIDrive.ini: his GTAMEN00 Comet's lone exhaust_2 bone sits 6 cm wide of the modelled pipe and 3 cm low
            // (FT2, measured from behind: the flames came out beside the pipes) - only when the bone read is that model's
            bool same = false;
            for (int i = 0; i + 1 < p.Length; i += 2)
                if (Math.Abs(Math.Abs(p[i].X) - fx[0].X) < 0.02f && Math.Abs(p[i].Y - fx[0].Y) < 0.02f && Math.Abs(p[i].Z - fx[0].Z) < 0.02f) same = true;
            if (same)
            {
                exAt.Add(new Vector3(-fx[1].X, fx[1].Y, fx[1].Z)); exDir.Add(new Vector3(0f, -1f, 0f));
                if (fx[1].X > 0.02f) { exAt.Add(fx[1]); exDir.Add(new Vector3(0f, -1f, 0f)); }
                if (exSaid++ < 30) Log("exhausts on " + ModelName(v) + ": " + exAt.Count + " pipe(s) from PipeFix (" + N(fx[1].X) + " " + N(fx[1].Y) + " " + N(fx[1].Z) + ")");
                return;
            }
        }
        if (known && p != null && p.Length >= 2)
        {
            bool bk = false; try { bk = v.Model.isBike; } catch { }
            int r = 0; for (int i = 2; i + 1 < p.Length; i += 2) if (p[i].Y < p[r].Y) r = i;
            string d = "";
            for (int i = 0; i + 1 < p.Length; i += 2)
            {   // a bike: its last pipe (and the mirror one of a pair) - NX6: the PCJ's header bone threw a jet by the rider's foot
                if (bk && i != r && !(Math.Abs(p[i].X + p[r].X) < 0.1f && Math.Abs(p[r].X) > 0.08f && Math.Abs(p[i].Y - p[r].Y) < 0.15f)) continue;
                exAt.Add(p[i]); exDir.Add(p[i + 1]); d += " (" + N(p[i].X) + " " + N(p[i].Y) + " " + N(p[i].Z) + ")";
            }
            if (exSaid++ < 30) Log("exhausts on " + ModelName(v) + ": " + exAt.Count + " pipe(s) from the model's exhaust bones" + d);
            return;
        }
        exGuess = RealPipes && exHash != 0 && !known;      // not read yet: guessed now, the real ones swapped in when they come
        Vector3 mn = new Vector3(-0.9f, -2.2f, -0.6f), mx = new Vector3(0.9f, 2.2f, 0.9f);
        try { Vector3 a = new Vector3(), b = new Vector3(); v.Model.GetDimensions(ref a, ref b); if (b.Y - a.Y > 1f && b.X - a.X > 0.3f) { mn = a; mx = b; } } catch { }
        bool bike = false; try { bike = v.Model.isBike; } catch { }
        float w = mx.X - mn.X, half = bike ? 0f : Math.Min(0.16f, Math.Max(0.10f, w * 0.06f)), y = mn.Y + 0.16f, z = mn.Z + 0.42f;      // (NX4: 0.36 sat a hand under the Infernus pipe)
        if (!bike) { exAt.Add(new Vector3(-half, y, z)); exDir.Add(new Vector3(0f, -1f, 0f)); }
        exAt.Add(new Vector3(bike ? 0.16f : half, y, z)); exDir.Add(new Vector3(0f, -1f, 0f));
        if (exSaid++ < 30) Log("exhausts on " + ModelName(v) + ": guessed" + (exGuess ? " while the model is read" : known ? " (no exhaust bones)" : "") + " - box " + N(mn.X) + "," + N(mn.Y) + "," + N(mn.Z) + " .. " + N(mx.X) + "," + N(mx.Y) + "," + N(mx.Z) + " -> pipes at x +-" + N(half) + ", y " + N(y) + ", z " + N(z));
    }
    // ---- (NX5) the real tail pipes. GTA IV's vehicle models carry "exhaust" bones (exhaust, exhaust_2, ...: where the game puffs
    // its exhaust smoke), each with a position and a direction. NX5: the box guess put the Comet's two corner pipes in the middle,
    // the Sultan RS / Presidente pipe under the car, the Banshee's side exits on its bumper. VI Drive reads the bones of the very
    // model the game loads - FusionFix's update folder first (sorted, the first one found wins: his GTAMEN00 real cars over
    // FusionFix's own copies, as seen in game), then the game's vehicles.img, then the episodes' - once per model, on a background
    // thread. The archives' tables are AES-encrypted with the game's key: read from the player's own GTAIV.exe and checked by its
    // SHA-1 (nothing of Rockstar's ships with the mod). A model without bones, or unreadable, keeps the box guess.
    class PipeSrc { public string path; public long off; public int len; }
    readonly object pipeLock = new object();
    readonly Dictionary<int, PipeSrc> pipeIndex = new Dictionary<int, PipeSrc>();
    readonly Dictionary<int, Vector3[]> pipesOf = new Dictionary<int, Vector3[]>();      // model hash -> at, dir, at, dir ... (empty: none)
    readonly Dictionary<int, Vector3[]> wheelsOf = new Dictionary<int, Vector3[]>();     // (1210 c) model hash -> lf rf lr rr hubs (null: none read)
    readonly Queue<int> pipeWant = new Queue<int>();
    readonly List<string> pipeLog = new List<string>();
    volatile int pipeState;      // 0 not indexed, 2 indexed, 3 failed
    volatile System.Threading.Thread pipeThread;
    static readonly byte[] KEY_SHA1 = { 0xde, 0xa3, 0x75, 0xef, 0x1e, 0x6e, 0xf2, 0x22, 0x3a, 0x12, 0x21, 0xc2, 0xc5, 0x75, 0xc4, 0x7b, 0xf1, 0x7e, 0xfa, 0x5e };
    bool RealPipes = true; Vehicle pipeAsked;
    float FlameLead = 0.85f; bool jHas; double jAt; Vector3 jCp, jF;      // (UV1) the camera's lead for the drawn flames (NX16: 0 = on the bumper, 1 = 15 cm behind it, 2 = on the road)
    void PLog(string s) { lock (pipeLock) pipeLog.Add(s); }
    void PipeLogFlush() { string[] m; lock (pipeLock) { if (pipeLog.Count == 0) return; m = pipeLog.ToArray(); pipeLog.Clear(); } foreach (string s in m) Log(s); }
    bool PipesFor(int hash, out Vector3[] p)
    {   // true: known (p empty = the model has none); false: not read yet - asked for
        lock (pipeLock)
        {
            if (pipesOf.TryGetValue(hash, out p)) return true;
            if (pipeState == 3) { p = new Vector3[0]; return true; }
            if (!pipeWant.Contains(hash)) pipeWant.Enqueue(hash);
        }
        StartPipes(); p = null; return false;
    }
    bool PipesKnown(int hash) { lock (pipeLock) return pipesOf.ContainsKey(hash) || pipeState == 3; }
    void StartPipes()
    {
        System.Threading.Thread t = pipeThread;
        if (t != null && t.IsAlive) return;
        t = new System.Threading.Thread(PipeWork); t.IsBackground = true; t.Priority = System.Threading.ThreadPriority.BelowNormal; pipeThread = t; t.Start();
    }
    void PipeWork()
    {
        try
        {
            if (pipeState != 2)
            {
                Stopwatch sw = Stopwatch.StartNew();
                string exe = Process.GetCurrentProcess().MainModule.FileName, game = Path.GetDirectoryName(exe);
                byte[] key = ReadGameKey(exe, game);
                List<string> src = new List<string>(), upd = new List<string>();
                string ud = Path.Combine(game, "update");
                if (Directory.Exists(ud)) foreach (string f in Directory.GetFiles(ud, "*.*", SearchOption.AllDirectories)) { string e = Path.GetExtension(f).ToLowerInvariant(); if (e == ".img" || e == ".wft") upd.Add(f); }
                upd.Sort(StringComparer.OrdinalIgnoreCase); src.AddRange(upd);
                src.Add(Path.Combine(game, @"pc\models\cdimages\vehicles.img"));
                src.Add(Path.Combine(game, @"TLAD\pc\models\cdimages\vehicles.img")); src.Add(Path.Combine(game, @"TBoGT\pc\models\cdimages\vehicles.img"));
                int imgs = 0, models = 0, skipped = 0;
                foreach (string f in src)
                {
                    if (!File.Exists(f)) continue;
                    try
                    {
                        if (f.EndsWith(".wft", StringComparison.OrdinalIgnoreCase))
                        {   // a loose model in the update folder
                            int h = Joaat(Path.GetFileNameWithoutExtension(f));
                            lock (pipeLock) if (!pipeIndex.ContainsKey(h)) { PipeSrc s = new PipeSrc(); s.path = f; s.len = (int)new FileInfo(f).Length; pipeIndex[h] = s; models++; }
                            continue;
                        }
                        int n = IndexImg(f, key); if (n < 0) skipped++; else { models += n; imgs++; }
                    }
                    catch (Exception ex) { PLog("pipes: " + Path.GetFileName(f) + " - " + ex.Message); }
                }
                pipeState = 2;
                PLog("pipes: " + models + " vehicle models indexed from " + imgs + " archives in " + sw.ElapsedMilliseconds + " ms" + (key == null ? " - the game's key was not found: " + skipped + " encrypted archives skipped" : ""));
            }
            double idle = 0;
            while (idle < 30.0)
            {
                int want = 0; bool any = false;
                lock (pipeLock) { if (pipeWant.Count > 0) { want = pipeWant.Dequeue(); any = true; } }
                if (!any) { System.Threading.Thread.Sleep(100); idle += 0.1; continue; }
                idle = 0;
                Vector3[] p = new Vector3[0], wh = null; PipeSrc s; string from = "in no archive";
                lock (pipeLock) pipeIndex.TryGetValue(want, out s);
                if (s != null) { try { p = ReadPipes(s, out wh); from = "from " + Path.GetFileName(s.path); } catch (Exception ex) { from = "from " + Path.GetFileName(s.path) + ", unreadable (" + ex.Message + ")"; } }
                lock (pipeLock) { pipesOf[want] = p; wheelsOf[want] = wh; }
                if (wh != null) PLog("wheels: model " + want.ToString("X8") + " lf " + N(wh[0].X) + " " + N(wh[0].Y) + " " + N(wh[0].Z) + ", rr " + N(wh[3].X) + " " + N(wh[3].Y) + " " + N(wh[3].Z));
                string d = ""; for (int i = 0; i + 1 < p.Length; i += 2) d += " (" + N(p[i].X) + " " + N(p[i].Y) + " " + N(p[i].Z) + " -> " + N(p[i + 1].X) + " " + N(p[i + 1].Y) + " " + N(p[i + 1].Z) + ")";
                PLog("pipes: model " + want.ToString("X8") + " " + from + ": " + (p.Length / 2) + " exhaust bone(s)" + d);
            }
        }
        catch (Exception ex) { if (pipeState != 2) pipeState = 3; PLog("pipes: " + ex.Message + " - pipes guessed from each car's size"); }
    }
    static int Joaat(string s)
    {   // GTA IV's model hash (Jenkins one-at-a-time over the lower-case name)
        uint h = 0;
        foreach (char ch in s.ToLowerInvariant()) { h += (byte)ch; h += h << 10; h ^= h >> 6; }
        h += h << 3; h ^= h >> 11; h += h << 15; return unchecked((int)h);
    }
    static int ReadAll(Stream s, byte[] b) { int n = 0, r; while (n < b.Length && (r = s.Read(b, n, b.Length - n)) > 0) n += r; return n; }
    static bool SameHash(byte[] a, byte[] b) { if (a.Length != b.Length) return false; for (int i = 0; i < a.Length; i++) if (a[i] != b[i]) return false; return true; }
    byte[] ReadGameKey(string exe, string game)
    {   // the game's AES key, out of the player's own GTAIV.exe: where Complete Edition 1.2.0.59 keeps it, a spot found before, or a search
        try
        {
            using (FileStream fs = File.OpenRead(exe))
            using (System.Security.Cryptography.SHA1 sha = System.Security.Cryptography.SHA1.Create())
            {
                byte[] k = new byte[32];
                if (fs.Length >= 0xC5B73C + 32) { fs.Position = 0xC5B73C; ReadAll(fs, k); if (SameHash(sha.ComputeHash(k), KEY_SHA1)) return k; }
                string cache = Path.Combine(game, @"scripts\VIDrive.keyat"); long at;
                if (File.Exists(cache) && long.TryParse(File.ReadAllText(cache).Trim(), out at) && at > 0 && at + 32 <= fs.Length) { fs.Position = at; ReadAll(fs, k); if (SameHash(sha.ComputeHash(k), KEY_SHA1)) return k; }
                if (fs.Length > (64 << 20)) return null;
                byte[] all = new byte[fs.Length]; fs.Position = 0; ReadAll(fs, all);
                Stopwatch sw = Stopwatch.StartNew();
                for (int o = 0; o + 32 <= all.Length; o += 4)
                    if (SameHash(sha.ComputeHash(all, o, 32), KEY_SHA1)) { Array.Copy(all, o, k, 0, 32); try { File.WriteAllText(cache, o.ToString()); } catch { } PLog("pipes: the game's key found in this GTAIV.exe at " + o.ToString("X") + " (" + sw.ElapsedMilliseconds + " ms)"); return k; }
            }
        }
        catch (Exception ex) { PLog("pipes: GTAIV.exe - " + ex.Message); }
        return null;
    }
    static byte[] Dec(byte[] b, byte[] key)
    {   // GTA IV's archive tables: AES-256 ECB, sixteen times over
        int n = b.Length / 16 * 16; byte[] o = (byte[])b.Clone(); if (n == 0) return o;
        using (System.Security.Cryptography.RijndaelManaged a = new System.Security.Cryptography.RijndaelManaged())
        {
            a.Mode = System.Security.Cryptography.CipherMode.ECB; a.Padding = System.Security.Cryptography.PaddingMode.None; a.KeySize = 256; a.BlockSize = 128; a.Key = key;
            using (System.Security.Cryptography.ICryptoTransform d = a.CreateDecryptor())
            {
                byte[] t = new byte[n];
                for (int r = 0; r < 16; r++) { d.TransformBlock(o, 0, n, t, 0); Array.Copy(t, o, n); }
            }
        }
        return o;
    }
    int IndexImg(string f, byte[] key)
    {   // an IMG v3 archive: its .wft models -> where each one is (the first archive to name a model keeps it); -1: encrypted, no key
        int n = 0;
        using (FileStream fs = File.OpenRead(f))
        {
            byte[] h = new byte[20]; if (ReadAll(fs, h) < 20) return 0;
            bool enc = BitConverter.ToUInt32(h, 0) != 0xA94E2A52;
            if (enc)
            {
                if (key == null) return -1;
                byte[] h16 = new byte[16]; Array.Copy(h, h16, 16); h16 = Dec(h16, key);
                if (BitConverter.ToUInt32(h16, 0) != 0xA94E2A52) return 0; Array.Copy(h16, h, 16);
            }
            int count = BitConverter.ToInt32(h, 8), tsize = BitConverter.ToInt32(h, 12);
            if (count <= 0 || tsize <= 0 || tsize > (64 << 20) || (long)count * 16 > tsize) return 0;
            byte[] toc = new byte[tsize]; fs.Position = 20; if (ReadAll(fs, toc) < tsize) return 0;
            if (enc) toc = Dec(toc, key);
            int p = count * 16;
            for (int i = 0; i < count && p < tsize; i++)
            {
                int e = p; while (e < tsize && toc[e] != 0) e++;
                string name = System.Text.Encoding.ASCII.GetString(toc, p, e - p); p = e + 1;
                if (name.Length < 5 || !name.EndsWith(".wft", StringComparison.OrdinalIgnoreCase)) continue;
                int rtype = BitConverter.ToInt32(toc, i * 16 + 4); uint boff = BitConverter.ToUInt32(toc, i * 16 + 8);
                int used = BitConverter.ToUInt16(toc, i * 16 + 12), pad = BitConverter.ToUInt16(toc, i * 16 + 14);
                int hh = Joaat(name.Substring(0, name.Length - 4));
                lock (pipeLock) if (!pipeIndex.ContainsKey(hh)) { PipeSrc s = new PipeSrc(); s.path = f; s.off = (long)boff * 2048; s.len = used * 2048 - (rtype != 0 ? (pad & 0x7FF) : pad); pipeIndex[hh] = s; n++; }
            }
        }
        return n;
    }
    static float Fl(byte[] z, int o) { return BitConverter.ToSingle(z, o); }
    static Vector3 QRot(float qx, float qy, float qz, float qw, Vector3 v)
    {   // v turned by the unit quaternion (qx qy qz qw)
        float cx = qy * v.Z - qz * v.Y + qw * v.X, cy = qz * v.X - qx * v.Z + qw * v.Y, cz = qx * v.Y - qy * v.X + qw * v.Z;
        return new Vector3(v.X + 2f * (qy * cz - qz * cy), v.Y + 2f * (qz * cx - qx * cz), v.Z + 2f * (qx * cy - qy * cx));
    }
    static readonly string[] WHEEL_BONES = { "wheel_lf", "wheel_rf", "wheel_lr", "wheel_rr" };
    static int BoneAt(byte[] z, int lim, int nameAt)
    {   // the bone record whose name pointer points at nameAt (-1: none)
        uint ptr = 0x50000000u + (uint)nameAt;
        for (int b = 0; b + 0x70 <= lim; b += 4) if (BitConverter.ToUInt32(z, b) == ptr) return b;
        return -1;
    }
    Vector3[] ReadPipes(PipeSrc s, out Vector3[] wheels)
    {   // the model's skeleton: each bone named exhaust / exhaust_N (0xE0 bytes: name pointer at +0, rotation at +0x40, position in the
        // model at +0x60); its flame points along the bone's -Y (straight back for a bone that is not turned).
        // (1210 c) and the four wheel hubs (wheel_lf rf lr rr), for the neon: null when the model lacks one
        wheels = null;
        byte[] blob = new byte[s.len];
        using (FileStream fs = File.OpenRead(s.path)) { fs.Position = s.off; if (ReadAll(fs, blob) < 16) return new Vector3[0]; }
        if (blob[0] != (byte)'R' || blob[1] != (byte)'S' || blob[2] != (byte)'C') return new Vector3[0];
        uint fl = BitConverter.ToUInt32(blob, 8); int vs = (int)((fl & 0x7FF) << (int)(((fl >> 11) & 0xF) + 8));
        byte[] z;
        using (System.IO.MemoryStream ms = new System.IO.MemoryStream(blob, 14, blob.Length - 14))
        using (System.IO.Compression.DeflateStream ds = new System.IO.Compression.DeflateStream(ms, System.IO.Compression.CompressionMode.Decompress))
        using (System.IO.MemoryStream o = new System.IO.MemoryStream())
        {
            byte[] buf = new byte[65536]; int r;
            while ((r = ds.Read(buf, 0, buf.Length)) > 0) { o.Write(buf, 0, r); if (o.Length >= vs) break; }
            z = o.ToArray();
        }
        int lim = Math.Min(vs, z.Length);
        try
        {
            Vector3[] wv = new Vector3[4]; int got = 0;
            for (int o = 1; o + 9 < lim && got < 4; o++)
            {
                if (z[o] != (byte)'w' || z[o + 1] != (byte)'h' || z[o + 5] != (byte)'_' || (z[o - 1] != 0 && z[o - 1] != 0xCD) || z[o + 8] != 0) continue;
                string name = System.Text.Encoding.ASCII.GetString(z, o, 8); int k = Array.IndexOf(WHEEL_BONES, name); if (k < 0 || wv[k].X != 0f || wv[k].Y != 0f) continue;
                int b = BoneAt(z, lim, o); if (b < 0) continue;
                Vector3 p = new Vector3(Fl(z, b + 0x60), Fl(z, b + 0x64), Fl(z, b + 0x68));
                if (float.IsNaN(p.X + p.Y + p.Z) || Math.Abs(p.X) > 3f || Math.Abs(p.Y) > 8f || Math.Abs(p.Z) > 3f || (p.X == 0f && p.Y == 0f)) continue;
                wv[k] = p; got++;
            }
            if (got == 4 && wv[0].Y > wv[2].Y + 0.8f && Math.Abs(wv[0].X - wv[1].X) > 0.6f) wheels = wv;      // a real car's four (bikes / odd rigs: the box guess)
        }
        catch { wheels = null; }
        List<Vector3> at = new List<Vector3>(), dir = new List<Vector3>(); List<string> nm = new List<string>();
        for (int o = 1; o + 8 < lim; o++)
        {
            if (z[o] != (byte)'e' || (z[o - 1] != 0 && z[o - 1] != 0xCD) || z[o + 1] != (byte)'x' || z[o + 2] != (byte)'h' || z[o + 3] != (byte)'a' || z[o + 4] != (byte)'u' || z[o + 5] != (byte)'s' || z[o + 6] != (byte)'t') continue;
            int e = o + 7; while (e < lim && z[e] != 0) e++;
            string name = System.Text.Encoding.ASCII.GetString(z, o, e - o);
            if (name != "exhaust" && !(name.StartsWith("exhaust_") && name.Length <= 10)) continue;
            uint ptr = 0x50000000u + (uint)o;
            for (int b = 0; b + 0x70 <= lim; b += 4)
            {
                if (BitConverter.ToUInt32(z, b) != ptr) continue;
                Vector3 p = new Vector3(Fl(z, b + 0x60), Fl(z, b + 0x64), Fl(z, b + 0x68));
                float qx = Fl(z, b + 0x40), qy = Fl(z, b + 0x44), qz = Fl(z, b + 0x48), qw = Fl(z, b + 0x4C), ql = (float)Math.Sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
                if (float.IsNaN(p.X + p.Y + p.Z) || Math.Abs(p.X) > 6f || Math.Abs(p.Y) > 12f || Math.Abs(p.Z) > 6f) break;
                Vector3 d = new Vector3(0f, -1f, 0f);
                if (ql > 0.5f && ql < 1.5f && !float.IsNaN(ql)) { d = QRot(qx / ql, qy / ql, qz / ql, qw / ql, d); d.Normalize(); }
                // a side pipe blows out, never into the car (his GTAMEN00 Banshee's side bones are turned inwards); a flame stays near level
                if (d.X * p.X < 0f && Math.Abs(d.X) > 0.3f) d.X = -d.X;
                if (d.Y > 0.2f) d.Y = -d.Y;      // (the Speedo's bone points forward, into the van)
                d.Z = Math.Max(-0.2f, Math.Min(0.2f, d.Z)); d.Normalize();
                if (p.Z > 1.2f) { d = new Vector3(0f, -0.3f, 1f); d.Normalize(); }      // a truck's stack, high up: it flames upwards
                // bones along one pipe (a bike's: the Wayfarer, the Angel, the PCJ) or a double: only the one furthest back keeps a flame
                int same = -1; for (int i = 0; i < at.Count; i++) if (Math.Abs(at[i].X - p.X) < 0.12f && Math.Abs(at[i].Z - p.Z) < 0.15f) same = i;
                if (same >= 0) { if (p.Y < at[same].Y) { at[same] = p; dir[same] = d; nm[same] = name; } }
                else if (at.Count < 4) { at.Add(p); dir.Add(d); nm.Add(name); }
                break;
            }
        }
        float rear = 99f; for (int i = 0; i < at.Count; i++) rear = Math.Min(rear, at[i].Y);
        for (int i = at.Count - 1; i >= 0 && at.Count > 1; i--)
            if ((at[i].Y > rear + 0.6f && Math.Abs(at[i].X) < 0.6f && at[i].Z < 1.2f)      // a bike's header under the engine (the Akuma)
                || (at[i].Y > rear + 0.9f && Math.Abs(at[i].X) > 0.7f && at[i].Z < 1.2f))      // NX7: a side bone far ahead of the car's
            { at.RemoveAt(i); dir.RemoveAt(i); nm.RemoveAt(i); }      // pipes at the back - jets from under the doors (his Dukes, Huntley, Patriot); side-exit-only cars (the Banshee) keep theirs
        // a lone "exhaust_2" off to one side, pointing back: the model lost its "exhaust" twin (his GTAMEN00 Comet) - mirrored
        if (at.Count == 1 && nm[0] == "exhaust_2" && Math.Abs(at[0].X) > 0.25f && dir[0].Y < -0.7f) { at.Add(new Vector3(-at[0].X, at[0].Y, at[0].Z)); dir.Add(new Vector3(-dir[0].X, dir[0].Y, dir[0].Z)); }
        Vector3[] res = new Vector3[at.Count * 2];
        for (int i = 0; i < at.Count; i++) { res[i * 2] = at[i]; res[i * 2 + 1] = dir[i]; }
        return res;
    }
    void Flames(Vehicle v, double now)
    {
        if (!NitroFlames) return;
        if (fxCar != v || (exGuess && PipesKnown(exHash))) { FlamesOff(fxCar != v ? "new car" : "the real pipes read"); fxCar = v; Exhausts(v); }
        bool drawn = ptfxDead || FlameFx.Equals("drawn", StringComparison.OrdinalIgnoreCase);
        if (drawn) { if (!fxLive) { fxLive = true; fxN = 0; flashAt = now; if (fxSaid++ < 12) Log("flames: drawn jets (GTA 6 blue), " + exAt.Count + " pipe(s)"); } if (!RemixFlames(v)) DrawnJets(v, now); }
        if (!fxLive)
        {
            fxN = 0;
            foreach (Vector3 o in exAt)
            {
                int h = 0; try { h = Function.Call<int>("START_PTFX_ON_VEH", FlameFx, v, o.X, o.Y, o.Z, FlameRX, FlameRY, FlameRZ, FlameScale); } catch (Exception ex) { if (fxSaid++ < 8) Log("flames: " + ex.Message); }
                if (h != 0 && fxN < 2) fxH[fxN++] = h;
            }
            fxLive = true;
            if (fxN == 0) { ptfxDead = true; Log("flames: the game gave no effect \"" + FlameFx + "\" - drawn jets instead"); }
            if (fxSaid++ < 12) Log("flames: " + FlameFx + " x" + fxN + " (handles " + (fxN > 0 ? fxH[0].ToString() : "none") + (fxN > 1 ? "," + fxH[1] : "") + "), rot " + N(FlameRX) + " " + N(FlameRY) + " " + N(FlameRZ) + ", scale " + N(FlameScale));
            flashAt = now;
        }
        // the blue light: the street and the bumper go blue behind the car (a brighter pop as it lights; NX1: it was a white flood)
        try
        {
            float pop = (float)Math.Max(0.0, 1.0 - (now - flashAt) / 0.18), fl = 0.85f + 0.15f * (float)Math.Sin(now * 47.0) * (float)Math.Sin(now * 13.0);
            Vector3 mid = new Vector3(), md = new Vector3(); int pn = Math.Max(1, exAt.Count);
            for (int i = 0; i < exAt.Count; i++) { mid += exAt[i]; md += exDir[i]; }
            mid = mid * (1f / pn) + md * (0.6f / pn); Vector3 w = v.GetOffsetPosition(mid);      // 0.6 m out along the pipes
            Function.Call("DRAW_LIGHT_WITH_RANGE", w.X, w.Y, w.Z, 35, 105, 255, (1.9f + 3.5f * pop) * fl * Math.Max(boostFx, 0.3f), 4.5f);
        }
        catch { }
    }
    double flashAt; bool ptfxDead;
    // (1210 f) his note: "fix bugges like the nitro showing over object, or when looking sideway it starting getting on top of the car".
    // The drawn jets are painted over the picture, so nothing in the world can hide them. Under RTX Remix VI Minimap now puts each
    // flame IN the scene (MM_Flame: three nested additive cones at the pipe, placed from the same three marker lights the neon used),
    // where a pole, a wall or the car's own body hides it. Without Remix MM_Flame answers 0: the drawn jets, as before (the non-RTX look).
    // (g2) FT2: at glow 6 the core clipped to a white bar and the mouth to a cream ball - new pictures (blue that stays blue), glow 3.5
    bool FlameApi = true, flOn; float FlameGlow = 3.5f, FlameLen = 1f; int flSt = -9, flSaid; float[] flArr;
    // (1210 h) his note "The nos still look wrong": at speed the RTX flames trailed the pipes (NF c_side: ~0.8 m behind the bumper at
    // 30+ m/s, e_pipes: out of the road under the tips). The markers are lit from where the script sees the car - BEFORE the game moves
    // it this frame - and the car is drawn after. So each marker goes where its point will be after this frame's step: its own move
    // since the last tick (the script runs every frame), times RtxFlameLead (1 = one step; 0 = off). (The drawn jets had the same
    // one-frame lag in their camera: FlameLead, UV1 / NX16.)
    float RtxLead = 1f; Vector3 flPo, flPf, flPr; int flPt, flLogN, flLogC; float flPdt = 1f / 60f; bool flPrev;
    readonly Dictionary<int, Vector3[]> pipeFix = new Dictionary<int, Vector3[]>();      // model hash -> { the bone it reads, the real pipe }
    bool RemixFlames(Vehicle v)
    {
        if (!FlameApi || exAt.Count == 0) return false;
        int n = Math.Min(4, exAt.Count);
        if (flArr == null || flArr.Length != n * 6) flArr = new float[n * 6];
        for (int i = 0; i < n; i++) { Vector3 p = exAt[i], d = exDir[i]; flArr[i * 6] = p.X; flArr[i * 6 + 1] = p.Y; flArr[i * 6 + 2] = p.Z; flArr[i * 6 + 3] = d.X; flArr[i * 6 + 4] = d.Y; flArr[i * 6 + 5] = d.Z; }
        // (g) the camera in car space: the flame sprites turn to face it (worked out where the car is drawn, so it rides with the car)
        Vector3 o = Vector3.Zero, mf = Vector3.Zero, mr = Vector3.Zero; float cx = 0f, cy = -6f, cz = 1.5f;
        try
        {
            o = v.GetOffsetPosition(new Vector3()); mf = v.GetOffsetPosition(new Vector3(0f, 1f, 0f)); mr = v.GetOffsetPosition(new Vector3(0.5f, 0f, 0f));
            Vector3 cp, cf, cr, cu; float cfov;
            if (CamNow(out cp, out cf, out cr, out cu, out cfov, true))
            {   // (the camera and the car read at the same moment: its place in car space before any lead)
                Vector3 ax = mr - o, ay = mf - o; ax.Normalize(); ay.Normalize(); Vector3 az = Vector3.Cross(ax, ay), d = cp - o;
                cx = Vector3.Dot(d, ax); cy = Vector3.Dot(d, ay); cz = Vector3.Dot(d, az);
            }
            if (carApi) { Vector3 ax = mr - o, ay = mf - o; ax.Normalize(); ay.Normalize(); try { MM_FlameCar(o.X, o.Y, o.Z, ay.X, ay.Y, ay.Z, ax.X, ax.Y, ax.Z, 0f); } catch { carApi = false; } }      // which car: VI Minimap finds it among the game's own draws
            {   // (1210 h) lead each marker by its last step (a teleport, a new car or a gap in the ticks: no lead this frame)
                // NF c_side: the gap changed frame to frame with the frame time - so the step is the last one scaled to THIS frame's
                // step (Game.LastFrameTime, the one the game is about to move the car by)
                Vector3 r0 = o, r1 = mf, r2 = mr; int tn = Environment.TickCount;
                float dtn = 1f / 60f; try { dtn = Game.LastFrameTime; } catch { }
                if (!(dtn > 0.001f && dtn < 0.2f)) dtn = flPdt;
                if (flPrev && RtxLead > 0f && tn - flPt < 100 && (o - flPo).Length() < 3f)
                {
                    float k = RtxLead * Math.Max(0.25f, Math.Min(4f, dtn / flPdt));
                    if (flLogN < 40 && ++flLogC % 45 == 0) { flLogN++; Log("flames: lead " + N((o - flPo).Length() * k) + " m (last step " + N((o - flPo).Length()) + " m in " + N(flPdt * 1000f) + " ms, this one " + N(dtn * 1000f) + " ms)"); }
                    o += (o - flPo) * k; mf += (mf - flPf) * k; mr += (mr - flPr) * k;
                }
                flPo = r0; flPf = r1; flPr = r2; flPt = tn; flPdt = dtn; flPrev = true;
            }
        }
        catch { }
        int st = 0;
        try { st = MM_Flame(flArr, n, Math.Max(boostFx, testFlames ? 1f : 0f), FlameLen, FlameGlow, cx, cy, cz); flOn = true; }
        catch (Exception ex) { FlameApi = false; Log("flames: no RTX flames here (" + ex.GetType().Name + ") - drawn jets"); return false; }
        if (st != flSt) { flSt = st; if (flSaid++ < 12) Log("flames: " + (st == 3 ? "real flames in the scene, by VI Minimap" : st == 2 ? "RTX flames - drawn in the scene by VI Minimap" : st == 1 ? "waiting for VI Minimap's RTX flames (drawn jets meanwhile)" : "no RTX Remix here - drawn jets") + ", " + n + " pipe(s), glow " + N(FlameGlow) + ", length " + N(FlameLen)); }
        if (st == 1 || st == 2)
        {   // the car's frame for the frame being drawn: its origin, 1 m forward, 0.5 m right - inside the body, near black, never seen
            try
            {
                Function.Call("DRAW_LIGHT_WITH_RANGE", o.X, o.Y, o.Z, 8, 16, 24, 0.3f, 1f);
                Function.Call("DRAW_LIGHT_WITH_RANGE", mf.X, mf.Y, mf.Z, 16, 32, 48, 0.3f, 1f);
                Function.Call("DRAW_LIGHT_WITH_RANGE", mr.X, mr.Y, mr.Z, 24, 48, 72, 0.3f, 1f);
            }
            catch { }
        }
        return st >= 2;
    }
    // GTA 6's nitrous flame, drawn (NX3; NX2's polygons read as flat blue planes): soft light from each pipe - VI Minimap's
    // "glow" blob stretched along the jet and ADDED (MM_UI "F", additive), in layers: a wide blue haze, the flame body tapering
    // to a flickering tip, a pale inner flame, a white-hot core at the nozzle. Projected from the car through the camera shown
    // (the root camera: film cameras too) every frame, into VI Minimap's WORLD layer (slot 16): under every panel, and still
    // drawn under VI Cinema (film / crash cameras) and when the game's HUD is hidden (NX3: the HUD layer vanished with them).
    readonly Random flk = new Random(7);
    readonly System.Text.StringBuilder wui = new System.Text.StringBuilder();
    void DrawnJets(Vehicle v, double now)
    {   // (his NX10 picture) the jets are drawn over the picture, so the car's own body has to hide them: seen from behind, the
        // Banshee's side exits (ahead of the rear wheels) were painted on its bumper. Each flame is tested against the car's box
        // from the camera, 11 points along it; only the part the camera can see is drawn - from the pipe when the pipe shows (a
        // pipe sits a hand inside the box: 0.4 m of box is let through), else from where the flame clears the body
        if (!uiOn || boostFx <= 0.02f) return;
        try { System.Drawing.Size res = Game.Resolution; if (res.Height > 0) aspect = (float)res.Width / res.Height; } catch { }
        Vector3 cp, f, r, u; float fov; if (!CamNow(out cp, out f, out r, out u, out fov, true)) return;
        {   // (UV1, his picture of the moving Comet) at speed the flames sat on the bumper and the plate, not on the tips (parked they
            // were right): the camera read here is where the game drew LAST frame, the car is already where this frame draws it - the
            // camera ran one frame (v x dt, 0.3 m at 70 km/h) behind. Lead it by its own motion over FlameLead frames.
            Vector3 cpRaw = cp, fRaw = f;
            if (jHas && now - jAt < 0.1 && FlameLead > 0f)
            {
                Vector3 dc = cp - jCp;
                if (dc.Length() < 4f)
                {
                    cp = cp + dc * FlameLead; Vector3 fp = f + (f - jF) * FlameLead;
                    if (fp.Length() > 0.5f) { fp.Normalize(); f = fp; r = new Vector3(f.Y, -f.X, 0f); if (r.Length() > 0.01f) { r.Normalize(); u = Vector3.Cross(r, f); } }
                }
            }
            jCp = cpRaw; jF = fRaw; jAt = now; jHas = true;
        }
        float th = (float)Math.Tan(fov * Math.PI / 360.0); if (th < 0.01f) return;
        Vector3 o, ax, ay, az;      // the car's own axes: the camera in the car's space
        try { o = v.GetOffsetPosition(new Vector3()); ax = v.GetOffsetPosition(new Vector3(1f, 0f, 0f)) - o; ay = v.GetOffsetPosition(new Vector3(0f, 1f, 0f)) - o; az = v.GetOffsetPosition(new Vector3(0f, 0f, 1f)) - o; } catch { return; }
        Vector3 cw = cp - o, cl = new Vector3(Vector3.Dot(cw, ax), Vector3.Dot(cw, ay), Vector3.Dot(cw, az));
        Occluders(v, cp, o, now);
        for (int i = 0; i < exAt.Count; i++)
        {   // each pipe along its own direction (side exits blow sideways - the Banshee)
            Vector3 p0, back; try { p0 = v.GetOffsetPosition(exAt[i]); back = v.GetOffsetPosition(exAt[i] + exDir[i]) - p0; } catch { return; }
            if (back.Length() < 0.5f) continue; back.Normalize();
            float dc = (cp - p0).Length(); if (dc < 0.5f || dc > 120f) continue;
            Vector3 dl = exDir[i]; if (dl.Length() < 0.5f) continue; dl.Normalize();
            float len = (0.95f + 0.3f * (float)flk.NextDouble() + 0.12f * (float)Math.Sin(now * 29.0 + i * 2.3)) * (0.35f + 0.65f * boostFx);
            // the box that hides it: the car's, drawn in (sides 10 cm: the mirrors); a side exit's own side is the body there
            // (NX11: the Banshee's flames from behind started a hand outside its body - the box's width is its mirrors')
            Vector3 lo = exMn + new Vector3(0.1f, 0.06f, 0.06f), hi = exMx - new Vector3(0.1f, 0.06f, 0.06f);
            if (Math.Abs(dl.X) > 0.5f) { float hx = Math.Abs(exAt[i].X) + 0.03f; lo.X = Math.Max(lo.X, -hx); hi.X = Math.Min(hi.X, hx); }
            float ta = -1f, tb = -1f, tPrev = -1f;
            for (int sIx = 0; sIx <= 10; sIx++)
            {
                float t = sIx * 0.1f;
                if (CarHides(cl, exAt[i] + dl * (len * t), lo, hi) < (t < 0.05f ? 0.4f : 0.12f) && !OthersHide(cp, p0 + back * (len * t))) { if (ta < 0f) ta = t; tb = t; }
                else if (ta < 0f) tPrev = t;
            }
            if (ta < 0f || tb - ta < 0.15f) continue;      // the car hides it
            if (ta > 0.05f && tPrev >= 0f)
            {   // where it clears the body, to a few cm: on screen that is the car's outline
                float a = tPrev, b = ta;
                for (int it = 0; it < 4; it++) { float m = (a + b) * 0.5f; if (CarHides(cl, exAt[i] + dl * (len * m), lo, hi) < 0.12f && !OthersHide(cp, p0 + back * (len * m))) b = m; else a = m; }
                ta = Math.Max(0f, b - 0.07f);      // (NX17) a few cm onto the outline: light spills past the tail's edge (else a 10 cm dark gap)
            }
            bool nozzle = ta < 0.05f;
            Vector3 pa = p0 + back * (len * ta), pb = p0 + back * (len * tb);
            {   // (UV1) a flame pointing at the lens (a camera close behind the tail): end it in front of the camera - a sprite drawn on
                // toward the camera plane smears across the screen; seen end-on it is a short bright cone round the tip
                float da = Vector3.Dot(pa - cp, f), db = Vector3.Dot(pb - cp, f), dmin = Math.Max(0.7f, da * 0.55f);
                if (db < dmin)
                {
                    if (da <= dmin + 0.03f) continue;
                    tb = ta + (tb - ta) * (da - dmin) / (da - db); pb = p0 + back * (len * tb);
                }
            }
            float x0, y0, x1, y1;
            if (!ToScreen(pa, cp, f, r, u, fov, out x0, out y0) || !ToScreen(pb, cp, f, r, u, fov, out x1, out y1)) continue;
            float depth = Vector3.Dot(pa - cp, f); if (depth < 0.5f) continue;
            float W = 360f * 0.15f / (depth * th) * (1f - 0.45f * ta);          // the flame's width there on screen (0.15 m at the nozzle)
            float dx = x1 - x0, dy = y1 - y0, L = (float)Math.Sqrt(dx * dx + dy * dy), ang = (float)(Math.Atan2(dy, dx) * 180.0 / Math.PI);
            float nx = L > 0.5f ? -dy / L : 0f, ny = L > 0.5f ? dx / L : 0f, k = boostFx;
            if (nozzle)
            {
                Blob(x0 + dx * 0.45f, y0 + dy * 0.45f, L * 1.25f + W * 2.2f, W * 2.6f, ang, 30, 90, 255, 0.16f * k);      // the haze
                for (int bb = 0; bb < 6; bb++)
                {   // the body: six blobs tapering to the tip, each wobbling a little across the jet
                    float t = 0.05f + 0.14f * bb, wob = ((float)flk.NextDouble() - 0.5f) * 0.07f * L;
                    Blob(x0 + dx * t + nx * wob, y0 + dy * t + ny * wob, L * 0.36f + W * 1.1f, W * (1.5f - 1.15f * t), ang, (int)(70 - 30 * t), (int)(150 - 60 * t), 255, (0.34f - 0.2f * t) * k);
                }
                for (int bb = 0; bb < 3; bb++) { float t = 0.04f + 0.11f * bb; Blob(x0 + dx * t, y0 + dy * t, L * 0.22f + W * 0.8f, W * (0.85f - 0.9f * t), ang, 150, 210, 255, 0.38f * k); }      // the inner flame
                Blob(x0 + dx * 0.04f, y0 + dy * 0.04f, L * 0.14f + W * 0.6f, W * 0.55f, ang, 235, 248, 255, 0.7f * k);      // the white-hot core
            }
            else
            {   // the flame coming out from behind the body: no nozzle, bright where it clears the car's outline, blobs from there out
                float hot = Math.Max(0.25f, 1f - ta * 1.2f), wr = 1f / (1f - 0.45f * ta);
                Blob(x0 + dx * 0.5f, y0 + dy * 0.5f, L * 1.05f + W * 1.6f, W * 2.4f, ang, 30, 90, 255, 0.15f * k);
                for (int bb = 0; bb < 6; bb++)
                {
                    float sv = 0.1f + 0.15f * bb, t = ta + (tb - ta) * sv, wob = bb == 0 ? 0f : ((float)flk.NextDouble() - 0.5f) * 0.07f * L;
                    Blob(x0 + dx * sv + nx * wob, y0 + dy * sv + ny * wob, L * 0.24f + W * 0.7f, W * (1.45f - 1.1f * t) * wr, ang, (int)(70 - 30 * t), (int)(150 - 60 * t), 255, (0.36f - 0.2f * t) * k);
                }
                for (int bb = 0; bb < 2; bb++) { float sv = 0.08f + 0.12f * bb; Blob(x0 + dx * sv, y0 + dy * sv, L * 0.16f + W * 0.5f, W * 0.75f * wr, ang, 150, 210, 255, 0.4f * hot * k); }
            }
        }
    }
    // (NX13) another car between the camera and the pipes hides the flames too (a parked car had them painted over it):
    // the cars near the line from the camera, each as its box, listed 4x a second, placed every frame
    struct Occ { public Vector3 o, ax, ay, az, lo, hi; }
    readonly List<Occ> occ = new List<Occ>(); Vehicle[] occNear = new Vehicle[0]; double occAt = -9;
    readonly Dictionary<int, Vector3[]> boxOf = new Dictionary<int, Vector3[]>();
    void Occluders(Vehicle me, Vector3 cp, Vector3 o, double now)
    {
        occ.Clear();
        if (now - occAt > 0.25) { occAt = now; try { occNear = World.GetVehicles(o, 30f) ?? new Vehicle[0]; } catch { occNear = new Vehicle[0]; } }
        Vector3 seg = o - cp; float sl = seg.Length(); if (sl < 0.5f) return; seg = seg * (1f / sl);
        foreach (Vehicle q in occNear)
        {
            if (occ.Count >= 8) break;
            try
            {
                if (q == null || q == me || !q.Exists()) continue;
                Vector3 qp = q.Position, rel = qp - cp; float along = Vector3.Dot(rel, seg);
                if (along < -3f || along > sl + 1f || (rel - seg * along).Length() > 4.5f) continue;      // nowhere near the line of sight
                int mh = q.Model.Hash; Vector3[] bx;
                if (!boxOf.TryGetValue(mh, out bx))
                {
                    Vector3 a = new Vector3(), b = new Vector3(); q.Model.GetDimensions(ref a, ref b);
                    bx = (b.X - a.X > 0.2f && b.Y - a.Y > 0.5f) ? new Vector3[] { a + new Vector3(0.1f, 0.12f, 0.06f), b - new Vector3(0.1f, 0.12f, 0.15f) } : null;
                    boxOf[mh] = bx;
                }
                if (bx == null) continue;
                Occ c = new Occ(); c.o = q.GetOffsetPosition(new Vector3()); c.ax = q.GetOffsetPosition(new Vector3(1f, 0f, 0f)) - c.o;
                c.ay = q.GetOffsetPosition(new Vector3(0f, 1f, 0f)) - c.o; c.az = q.GetOffsetPosition(new Vector3(0f, 0f, 1f)) - c.o; c.lo = bx[0]; c.hi = bx[1];
                occ.Add(c);
            }
            catch { }
        }
    }
    bool OthersHide(Vector3 cp, Vector3 w)
    {
        for (int k = 0; k < occ.Count; k++)
        {
            Occ c = occ[k]; Vector3 a = cp - c.o, b = w - c.o;
            if (InBox(new Vector3(Vector3.Dot(a, c.ax), Vector3.Dot(a, c.ay), Vector3.Dot(a, c.az)), new Vector3(Vector3.Dot(b, c.ax), Vector3.Dot(b, c.ay), Vector3.Dot(b, c.az)), c.lo, c.hi) > 0.12f) return true;
        }
        return false;
    }
    static float CarHides(Vector3 c, Vector3 q, Vector3 lo, Vector3 hi)
    {   // the car in plan view: the body; its last 0.9 m 17 cm narrower a side - a car tapers behind its rear wheels (NX12: with
        // one box the Banshee's side flames, seen from behind, started a hand outside its rear fenders); and (his UV1b picture, the
        // Comet from the side: the far pipe's flame came out 0.8 m behind the car, floating) the tail's corners ROUNDED - a square
        // corner hid the far flame long after the real, rounded tail lets it show. The line from the camera is clipped to the
        // box, then walked: the length of it inside that shape
        float t0, t1; if (!Clip(c, q, lo, hi, out t0, out t1)) return 0f;
        Vector3 d = q - c; float L = d.Length() * (t1 - t0); if (L < 1e-4f) return 0f;
        float tail = Math.Min(0.9f, (hi.Y - lo.Y) * 0.3f), cxm = (hi.X + lo.X) * 0.5f, hwB = Math.Max(0.05f, (hi.X - lo.X) * 0.5f - 0.17f);
        float R = Math.Min(0.45f, Math.Min(hwB * 0.7f, tail)), cy = lo.Y + R, cx = hwB - R;
        int n = Math.Max(8, Math.Min(48, (int)(L / 0.03f))), inside = 0;
        for (int k = 0; k < n; k++)
        {
            Vector3 p = c + d * (t0 + (t1 - t0) * (k + 0.5f) / n);
            if (p.Y < lo.Y + tail)
            {
                float ax = Math.Abs(p.X - cxm); if (ax > hwB) continue;
                if (p.Y < cy && ax > cx) { float ex = ax - cx, ey = cy - p.Y; if (ex * ex + ey * ey > R * R) continue; }
            }
            inside++;
        }
        return L * inside / n;
    }
    static bool Clip(Vector3 c, Vector3 q, Vector3 mn, Vector3 mx, out float t0, out float t1)
    {   // the part [t0, t1] of the line c..q inside the box mn..mx
        t0 = 0f; t1 = 1f; Vector3 d = q - c;
        float[] cs = { c.X, c.Y, c.Z }, ds = { d.X, d.Y, d.Z }, lo = { mn.X, mn.Y, mn.Z }, hi = { mx.X, mx.Y, mx.Z };
        for (int k = 0; k < 3; k++)
        {
            if (Math.Abs(ds[k]) < 1e-6f) { if (cs[k] < lo[k] || cs[k] > hi[k]) return false; continue; }
            float a = (lo[k] - cs[k]) / ds[k], b = (hi[k] - cs[k]) / ds[k]; if (a > b) { float sw = a; a = b; b = sw; }
            if (a > t0) t0 = a; if (b < t1) t1 = b; if (t0 >= t1) return false;
        }
        return true;
    }
    static float InBox(Vector3 c, Vector3 q, Vector3 mn, Vector3 mx)
    {   // how much of the line from the camera c to the point q runs inside the box mn..mx (car space)
        float t0 = 0f, t1 = 1f; Vector3 d = q - c;
        float[] cs = { c.X, c.Y, c.Z }, ds = { d.X, d.Y, d.Z }, lo = { mn.X, mn.Y, mn.Z }, hi = { mx.X, mx.Y, mx.Z };
        for (int k = 0; k < 3; k++)
        {
            if (Math.Abs(ds[k]) < 1e-6f) { if (cs[k] < lo[k] || cs[k] > hi[k]) return 0f; continue; }
            float a = (lo[k] - cs[k]) / ds[k], b = (hi[k] - cs[k]) / ds[k]; if (a > b) { float sw = a; a = b; b = sw; }
            if (a > t0) t0 = a; if (b < t1) t1 = b; if (t0 >= t1) return 0f;
        }
        return (t1 - t0) * d.Length();
    }
    void Blob(float x, float y, float w, float h, float ang, int cr, int cg, int cb, float al)
    {   // VI Minimap's "glow" fills about 0.6 of its cell: drawn 1.6x so that w x h is what shows
        wui.Append("F ").Append(N(x)).Append(' ').Append(N(y)).Append(' ').Append(N(w * 1.6f)).Append(' ').Append(N(h * 1.6f)).Append(' ').Append(N(ang)).Append(' ')
           .Append(cr).Append(' ').Append(cg).Append(' ').Append(cb).Append(' ').Append(N(al)).Append("|glow\n");
    }
    bool matched=true;
    void WorldSend()
    {   // slot 16, VI Minimap's world layer: not hushed by VI Cinema (a film or crash camera still shows the flames)
        if (!uiOn) return;
        try { MM_UI(16, wui.ToString()); uiSent[16] = true; } catch (Exception ex) { uiOn = false; Log("no VI Minimap world layer (" + ex.GetType().Name + ")"); }
    }
    void FlamesOff(string why)
    {
        if (flOn) { flOn = false; try { MM_Flame(null, 0, 0f, 1f, 0f, 0f, -6f, 1.5f); } catch { } }      // (1210 f) the RTX flames out at once
        if (!fxLive) return; fxLive = false;
        for (int i = 0; i < fxN; i++) { try { Function.Call("STOP_PTFX", fxH[i]); } catch { } fxH[i] = 0; }
        fxN = 0;
    }
    // the view while it burns: GTA 6's cool tint at the edges, nothing else.
    // (2026-12-10, his note: "I dont like those weird white line you added that appear on screen when using nitro" - the 26
    //  blue-white speed lines that rushed out from the middle are gone, and so are NitroGauge's white edge bands)
    void Streaks(float k, double now)
    {
        UG(ui, 0f, 0f, 210f, 720f, 40, 110, 230, 0.26f * k, 40, 110, 230, 0f);
        UG(ui, 1070f, 0f, 210f, 720f, 40, 110, 230, 0f, 40, 110, 230, 0.26f * k);
    }
    Vector3 lastPos;
    bool Straight(Vehicle v,float spd,float dt,out Vector3 travel)
    {
        travel=Vector3.Zero;
        try {
            // CE can report heading times speed even when sliding sideways.
            Vector3 p=v.Position,d=p-lastPos;lastPos=p;
            float len=d.Length();
            if(!(assistReady && dt>0 && dt<.1f && spd>1 && len>.002f &&
                 len<Math.Min(6f,spd*dt*3f+.18f)))return false;
            travel=d*(spd/len);
            Vector3 a=v.Direction;
            return Vector3.Dot(a,travel)>.988f*spd;
        }catch{assistReady=false;return false;}
    }
    // ---- (1210 c) the neon: GTA 6's under-glow is four tubes - along both sills (wheel arch to wheel arch) and across both
    // bumpers - so the street lights up as a band hugging the car's outline. His note on the old one: "atleast make them look
    // right, not just a random spot under the car" (it was three big lights down the middle: a pink blob behind the rear bumper).
    // A first ring tucked under the body made only dots by the tyres (NN): the lights now sit ON the outline, low, close together,
    // set from the model's own wheel hubs (read with the exhaust bones; else guessed from its box), on the car's own axes.
    Vector3 neMn, neMx; int neHash; bool neGuess, NeonOld; readonly List<Vector3> neAt = new List<Vector3>();
    // (1.2, 1211) why it still looked bad (u11NN shots): the sill tubes were at the hub track + 8 cm - INSIDE the tyres, under the sill -
    // and the bumper tubes 22 cm in under the bumpers, so the body hid them and the light only got out at the wheel arches (purple
    // patches by each tyre, nothing along the doors). Now: the sill tubes just outside the tyres' faces (track + 15 cm), the bumper
    // tubes 10 cm in from the body's ends and as wide as the track, all 10 cm off the street - the street lights up around the outline.
    float NeonRange = 1.16f, NeonPower = 1.45f, NeonSpacing = 0.36f, NeonHeight = 0.145f, NeonOut = 0.07f, NeonEnd = 0.18f, NeonBrightness = 1f; bool NeonOn = true;
    // (1210 d) his next note: "still look like spotlight instead of a smooth realistic strip light underglow". A row of the game's point
    // lights can only make dots (gta4-rtx makes each a 6 mm sphere). Under RTX Remix the same four runs are now real tube lights -
    // Remix cylinder lights, drawn by VI Minimap (MM_Neon) - so the street lights up as one even band. Without Remix: the small lights.
    readonly List<float> neTubes = new List<float>(); float[] neTubeArr; bool NeonTubes = true, neTubeApi = true; int neTubeSt = -9, neTubeSaid;
    Vector3 nePo, nePf, nePr; int nePt, neLogN, neLogC; float nePdt = 1f / 60f; bool nePrev;      // (1.2) the neon markers' lead, as the flames'
    float NeonTubeRadiance = 380f, NeonTubeRadius = 0.024f;      // (1.2, v12N1: 220 too faint on the outline, 1000 blows out the wet street)      // (NT, five views at night: 220 / 2 cm / 14 cm up / 8 cm out an even band all round)
    void NeonStrip(Vector3 a, Vector3 b)
    {   // lights from a to b, NeonSpacing apart (at least two)
        float len = (b - a).Length(); int n = Math.Min(9,Math.Max(3, (int)Math.Ceiling(len / Math.Max(0.2f, NeonSpacing)) + 1));
        for (int i = 0; i < n; i++) neAt.Add(a + (b - a) * ((float)i / (n - 1)));
        neTubes.Add(a.X); neTubes.Add(a.Y); neTubes.Add(a.Z); neTubes.Add(b.X); neTubes.Add(b.Y); neTubes.Add(b.Z);      // (the same run as one tube)
    }
    // Four runs in model space, inset from the body. Follow front/rear track
    // independently. Clip each end inside its bumper and outside its arch.
    float[] FilmStrips(float[] w,float minX,float maxX,float minY,float maxY,float ground) {
        float r=w[6], front=w[1], rear=w[4];
        float half=Math.Min(-minX,maxX)-Math.Max(.045f,NeonTubeRadius+.02f);
        float a=rear+r+.065f,b=front-r-.065f;
        if(half<.4f || b-a<.3f || r<.2f || r>.55f)return null;
        float f=Math.Min(half,w[0]+Math.Min(NeonOut,w[7]*.38f));
        float t=Math.Min(half,w[3]+Math.Min(NeonOut,w[7]*.38f));
        float sx=t+(f-t)*(a-rear)/(front-rear),ex=t+(f-t)*(b-rear)/(front-rear);
        float floor=(w[2]+w[5])*.5f-r;
        if(!float.IsNaN(ground) && Math.Abs(ground-floor)<.115f)floor=ground;
        float z=floor+NeonHeight;
        float fy=Math.Min(maxY-.06f,Math.Max(front+r+.035f,maxY-NeonEnd));
        float ry=Math.Max(minY+.06f,Math.Min(rear-r-.035f,minY+NeonEnd));
        float fx=Math.Min(w[0]*.86f,f-.08f),rx=Math.Min(w[3]*.86f,t-.08f);
        return new float[]{-sx,a,z,-ex,b,z, sx,a,z,ex,b,z, -fx,fy,z,fx,fy,z, -rx,ry,z,rx,ry,z};
    }
    void NeonPoints(Vehicle v)
    {
        int h = 0; try { h = v.Model.Hash; } catch { }
        neHash = h; neAt.Clear(); neTubes.Clear();
        neMn = new Vector3(-0.9f, -2.2f, -0.6f); neMx = new Vector3(0.9f, 2.2f, 0.9f);
        try { Vector3 a = new Vector3(), b = new Vector3(); v.Model.GetDimensions(ref a, ref b); if (b.Y - a.Y > 1f && b.X - a.X > 0.3f) { neMn = a; neMx = b; } } catch { }
        bool bike = false; try { bike = v.Model.isBike; } catch { }
        float len = neMx.Y - neMn.Y, cx = (neMx.X + neMn.X) * 0.5f;
        // the hubs: the model's wheel bones, else guessed (track 80 % of the box, which has the mirrors in it; axles a fifth in)
        Vector3[] wh = null; neGuess = false;
        float[] fit=null;
        var lookup=AppDomain.CurrentDomain.GetData("VI.ModShop.FilmLightFit") as Func<int,float[]>;
        if(lookup!=null && !bike)try {fit=lookup(h);} catch {fit=null;}
        if (fit==null && RealPipes && h != 0) { Vector3[] dummy; bool known = PipesFor(h, out dummy); lock (pipeLock) wheelsOf.TryGetValue(h, out wh); neGuess = !known; }
        // the ground: NN's box was symmetric (-0.72 .. 0.72 on the Comet), its bottom a quarter metre UNDER the street - every light
        // of that try was buried. So the street is probed under the car, checked against the hubs (a tyre is 0.2 - 0.65 m)
        float gl = float.NaN;
        try
        {
            Vector3 o = v.Position; GTA.Native.Pointer gp = typeof(float); Function.Call("GET_GROUND_Z_FOR_3D_COORD", o.X, o.Y, o.Z + 0.2f, gp);
            float g = (float)gp - o.Z; if (g > -1.4f && g < -0.12f) gl = g;
        }
        catch { }
        if(fit!=null && fit.Length==8) {
            float[] p=FilmStrips(fit,neMn.X,neMx.X,neMn.Y,neMx.Y,gl);
            if(p!=null){
                for(int i=0;i<p.Length;i+=6)NeonStrip(new Vector3(p[i],p[i+1],p[i+2]),new Vector3(p[i+3],p[i+4],p[i+5]));
                neTubeArr=neTubes.ToArray();
                if(neSaid++<50)Log("neon film "+h.ToString("X8")+" track "+N(p[6])+" to "+N(p[9])+" y "+N(p[1])+" .. "+N(p[4])+" z "+N(p[2])+" bounds "+N(neMn.X)+" "+N(neMx.X)+" "+N(neMn.Y)+" "+N(neMx.Y)+" bumpers "+N(p[19])+" "+N(p[13]));
                return;
            }
        }
        float hx, fy, ry, rad, hz;
        if (wh != null) { hx = (Math.Abs(wh[0].X) + Math.Abs(wh[1].X) + Math.Abs(wh[2].X) + Math.Abs(wh[3].X)) * 0.25f; fy = (wh[0].Y + wh[1].Y) * 0.5f; ry = (wh[2].Y + wh[3].Y) * 0.5f; hz = (wh[0].Z + wh[1].Z + wh[2].Z + wh[3].Z) * 0.25f; }
        else { hx = (neMx.X - neMn.X) * 0.5f * 0.80f; fy = neMx.Y - len * 0.21f; ry = neMn.Y + len * 0.20f; hz = float.NaN; }
        if (!float.IsNaN(hz)) { rad = float.IsNaN(gl) ? 0.33f : hz - gl; if (rad < 0.2f || rad > 0.65f) rad = 0.33f; gl = hz - rad; }
        else { rad = 0.33f; if (float.IsNaN(gl)) gl = -0.47f; }      // (no hubs and no street under it: a car's usual ride)
        float z = gl + NeonHeight;
        if (bike)
        {   // a bike: one tube down the middle, between the wheels
            NeonStrip(new Vector3(cx, ry + rad + 0.08f, z), new Vector3(cx, fy - rad - 0.08f, z));
        }
        else
        {
            float sx = Math.Min(hx+NeonOut,(neMx.X-neMn.X)*.482f), s0 = ry + rad + 0.055f, s1 = fy - rad - 0.055f;      // the sills, wheel arch to wheel arch, outside the tyres
            if (s1 - s0 > 0.3f) { NeonStrip(new Vector3(cx - sx, s0, z), new Vector3(cx - sx, s1, z)); NeonStrip(new Vector3(cx + sx, s0, z), new Vector3(cx + sx, s1, z)); }
            float bx = Math.Max(0.2f, hx*.88f), fb = Math.Max(fy + rad * 0.9f, neMx.Y - NeonEnd), rb = Math.Min(ry - rad * 0.9f, neMn.Y + NeonEnd);      // at each bumper's edge
            NeonStrip(new Vector3(cx - bx, fb, z), new Vector3(cx + bx, fb, z));
            NeonStrip(new Vector3(cx - bx, rb, z), new Vector3(cx + bx, rb, z));
        }
        neTubeArr = neTubes.ToArray();
        if (neSaid++ < 20) Log("neon on " + ModelName(v) + ": " + neTubeArr.Length / 6 + " tubes / " + neAt.Count + " lights (" + (wh != null ? "its wheel bones" : neGuess ? "guessed while the model is read" : "guessed from its box") + "), hubs x +-" + N(hx) + " y " + N(ry) + " .. " + N(fy) + " r " + N(rad) + ", street at z " + N(gl) + ", box " + N(neMn.X) + "," + N(neMn.Y) + "," + N(neMn.Z) + " .. " + N(neMx.X) + "," + N(neMx.Y) + "," + N(neMx.Z) + ", range " + N(NeonRange) + ", power " + N(NeonPower * NeonBrightness));
    }
    int neSaid;
    static float LightChannel(int value)
    {
        float x=value/255f;
        return x<=.04045f ? x/12.92f : (float)Math.Pow((x+.055f)/1.055f,2.4);
    }
    void Neon(Vehicle v, Ped me, int colour)
    {
        if (!NeonOn) return;
        try
        {
            if (!v.Exists() || v.Position.DistanceTo(me.Position) > 90f) return;
            int c = colour; int r = NEON_RGB[c, 0], g = NEON_RGB[c, 1], b = NEON_RGB[c, 2];
            if (NeonOld)
            {   // (tests only: the 1.1 beta's look, for a before / after) three big lights down the middle
                Vector3 p = v.Position, f = v.Direction; Vector3 down = new Vector3(0f, 0f, -0.42f);
                Function.Call("DRAW_LIGHT_WITH_RANGE", p.X + down.X, p.Y + down.Y, p.Z + down.Z, r, g, b, 2.6f, 3.4f);
                Vector3 q1 = p + f * 1.5f + down, q2 = p - f * 1.5f + down;
                Function.Call("DRAW_LIGHT_WITH_RANGE", q1.X, q1.Y, q1.Z, r, g, b, 2.0f, 2.8f);
                Function.Call("DRAW_LIGHT_WITH_RANGE", q2.X, q2.Y, q2.Z, r, g, b, 2.0f, 2.8f);
                return;
            }
            int h = 0; try { h = v.Model.Hash; } catch { }
            if (h != neHash || neAt.Count == 0 || (neGuess && PipesKnown(h))) NeonPoints(v);
            Vector3 o = v.GetOffsetPosition(new Vector3()), ax = v.GetOffsetPosition(new Vector3(1f, 0f, 0f)) - o, ay = v.GetOffsetPosition(new Vector3(0f, 1f, 0f)) - o, az = v.GetOffsetPosition(new Vector3(0f, 0f, 1f)) - o;
            // IV's point sources need enough height for their cones to clear the rocker panels.
            // Normalise the fallback light pool across short and long cars.
            float pw = NeonPower * NeonBrightness * Math.Max(.55f,Math.Min(1.25f,20f/Math.Max(1,neAt.Count)));
            if (NeonTubes && neTubeApi && neTubeArr != null && neTubeArr.Length >= 6)
            {   // (1210 d) the tubes: VI Minimap draws them at the start of the frame the game renders, from three marker lights here that
                // carry the car's frame (its origin, 1 m forward, 0.5 m right - inside the body, near black, never seen; NT showed the
                // game drops a light of intensity 0.0005). Until it says it draws them, the small lights stay on: never dark.
                int st = 0;
                try { st = MM_Neon(neTubeArr, neTubeArr.Length / 6, LightChannel(r), LightChannel(g), LightChannel(b), NeonTubeRadiance * NeonBrightness * (AppDomain.CurrentDomain.GetData("VI.ModShop.Menu") != null ? 125f/380f : 1f), NeonTubeRadius); }
                catch (Exception ex) { neTubeApi = false; Log("neon: no tube lights here (" + ex.GetType().Name + ") - small lights"); }
                if (st != neTubeSt) { neTubeSt = st; if (neTubeSaid++ < 12) Log("neon tubes: " + (st == 2 ? "drawn by VI Minimap" : st == 1 ? "waiting for VI Minimap" : "none here (no RTX Remix) - small lights") + " (the car at " + N(o.X) + " " + N(o.Y) + " " + N(o.Z) + ")"); }
                if (st > 0)
                {
                    Vector3 mf = o + ay, mr = o + ax * 0.5f;
                    // (1.2, his "fix the underlight") the same one-step lead as the RTX flames (RtxLead): the markers are lit where the
                    // script sees the car, before the game moves it this frame - at speed the tubes trailed the sills by a car's step
                    Vector3 r0 = o, r1 = mf, r2 = mr; int tn = Environment.TickCount;
                    float dtn = 1f / 60f; try { dtn = Game.LastFrameTime; } catch { }
                    if (!(dtn > 0.001f && dtn < 0.2f)) dtn = nePdt;
                    if (nePrev && RtxLead > 0f && tn - nePt < 100 && (o - nePo).Length() < 3f)
                    {
                        float k = Math.Min(1.4f/Math.Max(.01f,(o-nePo).Length()),RtxLead*Math.Max(.25f,Math.Min(2f,dtn/nePdt)));
                        if (neLogN < 20 && ++neLogC % 90 == 0) { neLogN++; Log("neon: lead " + N((o - nePo).Length() * k) + " m"); }
                        o += (o - nePo) * k; mf += (mf - nePf) * k; mr += (mr - nePr) * k;
                    }
                    nePo = r0; nePf = r1; nePr = r2; nePt = tn; nePdt = dtn; nePrev = true;
                    Function.Call("DRAW_LIGHT_WITH_RANGE", o.X, o.Y, o.Z, 8, 16, 24, 0.3f, 1f);
                    Function.Call("DRAW_LIGHT_WITH_RANGE", mf.X, mf.Y, mf.Z, 16, 32, 48, 0.3f, 1f);
                    Function.Call("DRAW_LIGHT_WITH_RANGE", mr.X, mr.Y, mr.Z, 24, 48, 72, 0.3f, 1f);
                }
                if (st == 2) return;
            }
            foreach (Vector3 l in neAt)
            {
                Vector3 w = o + ax * l.X + ay * l.Y + az * l.Z;
                // Saturate the vanilla light pool. Keep the independent Remix tube colours.
                if(c!=5) {
                    r=r<65?0:r; g=g<65?0:g; b=b<65?0:b;
                }
                Vector3 light=w+az*.075f;
                Function.Call("DRAW_LIGHT_WITH_RANGE",light.X,light.Y,light.Z,r,g,b,NeonRange*1.25f,pw*8.4f);
            }
        }
        catch { }
    }

    // drive focus: the world slows, the police show blue
    void FocusTick(Ped me, Vehicle v, bool driver, float dt, bool fg, ushort pad, double now)
    {
        bool aiming = false; try { aiming = Game.isGameKeyPressed(GameKey.Aim); } catch { }
        bool key = (fg && (Key(FocusKey) || (FocusPad != 0 && (pad & FocusPad) == FocusPad))) || testFocusPress;
        bool press = key && !focusKeyWas; focusKeyWas = key && !testFocusPress; testFocusPress = false;
        if (press && driver && !aiming && !Mission() && !PhoneUp())
        {
            if (focus) FocusEnd("pressed again");
            else if (focusMeter > 0.08f) { focus = true; focusAt = now; focusCops = -1; Log("focus on, meter " + (int)(focusMeter * 100) + " %"); }
            else Log("focus: the meter is empty (" + (int)(focusMeter * 100) + " %)");
        }
        if (focus && (aiming || !driver)) FocusEnd(aiming ? "aiming" : "out of the car");
        // the meter: real seconds (the slowed world must not stretch it)
        float rdt = dt;      // (dt is the stopwatch's: real seconds already)
        if (focus) { focusMeter = Math.Max(0f, focusMeter - rdt / FocusSeconds); if (focusMeter <= 0f) FocusEnd("the meter ran out"); }
        else if (driver) focusMeter = Math.Min(1f, focusMeter + rdt / FocusRefill);
        // the time scale, eased both ways; let go of it once back at 1 (Gunplay's Focus may want it)
        float target = focus ? FocusScale : 1f;
        if (focus || scaleOurs)
        {
            float k = Math.Min(1f, rdt * 6f); scaleNow += (target - scaleNow) * k;
            if (!focus && scaleNow > 0.995f) { scaleNow = 1f; SetScale(1f); scaleOurs = false; }
            else { SetScale(scaleNow); scaleOurs = true; }
        }
        if (!uiOn) return;
        if (focus || focusMeter < 0.999f && driver) FocusMeterDraw();
        if (!focus) return;
        // the police within 160 m: every officer, every car one of them is in
        if (now >= copScanAt)
        {
            copScanAt = now + 0.25; cops.Clear();
            Ped[] ps = null; try { ps = World.GetPeds(me.Position, 160f); } catch { }
            if (ps != null) foreach (Ped p in ps) { try { if (p != null && p.Exists() && p != me && p.isAlive && IsCop(p)) cops.Add(p); } catch { } }
            if (cops.Count != focusCops) { focusCops = cops.Count; Log("focus: " + cops.Count + " police within 160 m"); }
        }
        FocusDraw(me);
    }
    void FocusEnd(string why)
    {
        if (!focus) return; focus = false; cops.Clear();
        Log("focus off (" + why + "), meter " + (int)(focusMeter * 100) + " %");
    }
    void SetScale(float s) { try { Function.Call("SET_TIME_SCALE", s); } catch { } }
    bool Mission() { try { return Function.Call<bool>("GET_MISSION_FLAG"); } catch { return false; } }
    bool PhoneUp() { try { object o = AppDomain.CurrentDomain.GetData("iFruit.Out"); return o is bool && (bool)o; } catch { return false; } }      // (iFruit publishes "iFruit.Out")
    static readonly int[] COP_MODELS = CopHashes("M_Y_COP", "M_M_FATCOP_01", "M_Y_COP_TRAFFIC", "M_Y_STROOPER", "M_M_FBI", "M_Y_SWAT", "M_M_ARMOURED", "M_Y_NHELIPILOT");
    static int[] CopHashes(params string[] n) { int[] h = new int[n.Length]; for (int i = 0; i < n.Length; i++) { try { h[i] = new Model(n[i]).Hash; } catch { } } return h; }
    bool IsCop(Ped p) { try { if (p.PedType == PedType.Cop) return true; } catch { } try { int h = p.Model.Hash; foreach (int c in COP_MODELS) if (c == h) return true; } catch { } return false; }

    // ---- drawing (VI Minimap's UI layer, 1280 x 720 units)
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)] static extern void MM_UI(int slot, string cmds);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_Neon(float[] s, int n, float r, float g, float b, float radiance, float tube);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_FlameCar(float px, float py, float pz, float fx, float fy, float fz, float rx, float ry, float rz, float warm); bool carApi = true;
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_Flame(float[] s, int n, float power, float len, float glow, float camx, float camy, float camz);
    bool uiOn = true; readonly bool[] uiSent = new bool[17];
    readonly System.Text.StringBuilder ui = new System.Text.StringBuilder(), cui = new System.Text.StringBuilder();
    static string N(float v) { return v.ToString("0.##", CultureInfo.InvariantCulture); }
    void UP(System.Text.StringBuilder b, float x, float y, float w, float h, int r, int g, int bl, float a, float rad) { b.Append("P ").Append(N(x)).Append(' ').Append(N(y)).Append(' ').Append(N(w)).Append(' ').Append(N(h)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(bl).Append(' ').Append(N(a)).Append(' ').Append(N(rad)).Append('\n'); }
    void UT(System.Text.StringBuilder b, float x, float y, float cap, int r, int g, int bl, float a, int align, string t) { b.Append("T ").Append(N(x)).Append(' ').Append(N(y)).Append(' ').Append(N(cap)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(bl).Append(' ').Append(N(a)).Append(' ').Append(align).Append('|').Append(t).Append('\n'); }
    void UG(System.Text.StringBuilder b, float x, float y, float w, float h, int r1, int g1, int b1, float a1, int r2, int g2, int b2, float a2) { b.Append("G ").Append(N(x)).Append(' ').Append(N(y)).Append(' ').Append(N(w)).Append(' ').Append(N(h)).Append(' ').Append(r1).Append(' ').Append(g1).Append(' ').Append(b1).Append(' ').Append(N(a1)).Append(' ').Append(r2).Append(' ').Append(g2).Append(' ').Append(b2).Append(' ').Append(N(a2)).Append('\n'); }
    // (1210) no world prompt over the WASTED / BUSTED screens or the crash camera (VI Extras sets AppDomain "VI.Cinema"),
    // nor while he is dead or being arrested (w1622: OPEN TRUNK was drawn across the WASTED word)
    bool Hush() { try { object c = AppDomain.CurrentDomain.GetData("VI.Cinema"); if (c is bool && (bool)c) return true; } catch { } try { Ped p = Player.Character; if (p == null || !p.Exists() || !p.isAlive || p.Health <= 0) return true; return Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { return false; } }
    void UiSend(int slot)
    {
        if (!uiOn) return;
        try { MM_UI(slot, Hush() ? "" : (slot == 13 ? cui : ui).ToString()); uiSent[slot] = true; }
        catch (Exception ex) { uiOn = false; Log("no VI Minimap UI layer (" + ex.GetType().Name + ") - parts and slow motion only"); }
    }
    void UiClear(int slot) { if (!uiSent[slot] || !uiOn) return; try { MM_UI(slot, ""); } catch { } uiSent[slot] = false; }

    void NitroGauge(bool boosting)
    {   // a short bar by the bottom centre: blue while it fills, white while it burns
        float w = 150f, x = 640f - w / 2f, y = 668f;
        UP(ui, x - 8f, y - 15f, w + 16f, 26f, 14, 14, 18, 0.62f, 8f);
        UT(ui, x, y - 5f, 7f, 170, 172, 180, 1f, 0, "NITROUS");
        UT(ui, x + w, y - 5f, 7f, boosting ? 255 : 170, boosting ? 255 : 172, boosting ? 255 : 180, 1f, 2, nitroLeft >= 0.999f ? KeyName(NitroKey) : (int)(nitroLeft * 100) + "%");
        UP(ui, x, y + 3f, w, 3.5f, 70, 70, 76, 0.85f, 1.7f);
        if (nitroLeft > 0.003f) UP(ui, x, y + 3f, w * nitroLeft, 3.5f, boosting ? 235 : 80, boosting ? 245 : 170, 255, 1f, 1.7f);
        // (12-10: no white edge bands while it burns any more - his "weird white line" note; Streaks keeps the soft blue edges)
    }
    void FocusMeterDraw()
    {
        float w = 150f, x = 640f - w / 2f, y = kit != null && kit.nitro && !RowAlive() ? 636f : 668f;
        UP(ui, x - 8f, y - 15f, w + 16f, 26f, 14, 14, 18, 0.62f, 8f);
        UT(ui, x, y - 5f, 7f, focus ? 120 : 170, focus ? 180 : 172, focus ? 255 : 180, 1f, 0, "DRIVE FOCUS");
        UT(ui, x + w, y - 5f, 7f, 170, 172, 180, 1f, 2, focus ? (focusCops > 0 ? focusCops + " POLICE" : "NO POLICE") : focusMeter >= 0.999f ? KeyName(FocusKey) : (int)(focusMeter * 100) + "%");
        UP(ui, x, y + 3f, w, 3.5f, 70, 70, 76, 0.85f, 1.7f);
        if (focusMeter > 0.003f) UP(ui, x, y + 3f, w * focusMeter, 3.5f, 90, 160, 255, 1f, 1.7f);
    }
    // the camera, for the boxes
    bool CamNow(out Vector3 pos, out Vector3 fwd, out Vector3 right, out Vector3 up, out float fov, bool root = false)
    {
        pos = fwd = right = up = Vector3.Zero; fov = 50f;
        try
        {   // (1209b, w1628: no compass, no police boxes in a car) the game's camera from the first source that has one, as Gunplay reads it
            int cam = 0; string why = "";
            GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float), rx = typeof(float), ry = typeof(float), rz = typeof(float), f = typeof(float);
            string used = "";
            foreach (string src in root ? CAM_ROOT_FIRST : CAM_SRC)      // (NX2) the root camera is the one shown - a film camera too
            {
                GTA.Native.Pointer c = typeof(int); try { Function.Call(src, c); cam = (int)c; } catch { cam = 0; }
                if (cam == 0) { why += src + " 0; "; continue; }
                Function.Call("GET_CAM_FOV", cam, f); if ((float)f < 1f) { why += src + " fov " + (float)f + "; "; cam = 0; continue; }
                used = src; break;
            }
            if (cam == 0) { if (camFailSaid++ < 3) Log("camera: none readable (" + why + ")"); return false; }
            if (used != camUsed && !root) { camUsed = used; Log("camera: " + used + " (" + why + "h " + cam + ")"); }
            Function.Call("GET_CAM_POS", cam, x, y, z); Function.Call("GET_CAM_ROT", cam, rx, ry, rz); Function.Call("GET_CAM_FOV", cam, f);
            pos = new Vector3((float)x, (float)y, (float)z); fov = (float)f; if (fov < 1f) return false;
            double p = (float)rx * Math.PI / 180.0, yw = (float)rz * Math.PI / 180.0;
            fwd = new Vector3((float)(-Math.Sin(yw) * Math.Cos(p)), (float)(Math.Cos(yw) * Math.Cos(p)), (float)Math.Sin(p));
            right = new Vector3(fwd.Y, -fwd.X, 0f); right.Normalize(); up = Vector3.Cross(right, fwd);
            camYaw = (float)rz;
            return true;
        }
        catch { return false; }
    }
    float aspect = 16f / 9f, camYaw; int camFailSaid; string camUsed = ""; static readonly string[] CAM_SRC = { "GET_GAME_CAM", "GET_GAME_CAM_CHILD", "GET_ROOT_CAM" }; static readonly string[] CAM_ROOT_FIRST = { "GET_ROOT_CAM", "GET_GAME_CAM", "GET_GAME_CAM_CHILD" };
    bool ToScreen(Vector3 w, Vector3 cp, Vector3 f, Vector3 r, Vector3 u, float fov, out float sx, out float sy)
    {
        Vector3 d = w - cp; float depth = Vector3.Dot(d, f); sx = sy = 0f;
        if (depth < 0.5f) return false;
        float th = (float)Math.Tan(fov * Math.PI / 360.0);
        sx = (0.5f + 0.5f * Vector3.Dot(d, r) / (depth * th * aspect)) * 1280f;
        sy = (0.5f - 0.5f * Vector3.Dot(d, u) / (depth * th)) * 720f;
        return true;
    }
    void FocusDraw(Ped me)
    {
        // the view tinted cool at its edges
        UG(ui, 0f, 0f, 220f, 720f, 20, 60, 140, 0.34f, 20, 60, 140, 0f);
        UG(ui, 1060f, 0f, 220f, 720f, 20, 60, 140, 0f, 20, 60, 140, 0.34f);
        UP(ui, 0f, 0f, 1280f, 720f, 30, 70, 150, 0.10f, 0f);
        try { System.Drawing.Size res = Game.Resolution; if (res.Height > 0) aspect = (float)res.Width / res.Height; } catch { }
        Vector3 cp, f, r, u; float fov; if (!CamNow(out cp, out f, out r, out u, out fov)) return;
        List<Vehicle> cars = new List<Vehicle>();
        foreach (Ped p in cops)
        {
            try
            {
                if (!p.Exists() || !p.isAlive) continue;
                Vehicle cv = null; try { if (p.isInVehicle()) cv = p.CurrentVehicle; } catch { }
                if (cv != null) { bool dup = false; foreach (Vehicle o in cars) if (o == cv) dup = true; if (!dup) { cars.Add(cv); CarBox(cv, cp, f, r, u, fov); } continue; }
                Vector3 head = p.Position + new Vector3(0f, 0f, 1.05f); float sx, sy;
                if (!ToScreen(head, cp, f, r, u, fov, out sx, out sy) || sx < -20f || sx > 1300f || sy < -20f || sy > 740f) continue;
                float dist = p.Position.DistanceTo(me.Position), s = Math.Max(4f, Math.Min(9f, 120f / Math.Max(10f, dist)));
                UP(ui, sx - s, sy - s * 2.6f, s * 2f, s * 2f, 70, 150, 255, 0.95f, s);
                UP(ui, sx - 0.8f, sy - s * 0.6f, 1.6f, s * 0.9f, 70, 150, 255, 0.8f, 0f);
            }
            catch { }
        }
    }
    void CarBox(Vehicle v, Vector3 cp, Vector3 f, Vector3 r, Vector3 u, float fov)
    {   // the car's box from its eight corners, drawn as GTA 6's corner brackets
        try
        {
            Vector3 c = v.Position, fw = v.Direction; Vector3 rt = new Vector3(fw.Y, -fw.X, 0f); rt.Normalize(); Vector3 up = new Vector3(0f, 0f, 1f);
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; int seen = 0;
            for (int i = 0; i < 8; i++)
            {
                Vector3 w = c + fw * ((i & 1) == 0 ? 2.5f : -2.5f) + rt * ((i & 2) == 0 ? 1.0f : -1.0f) + up * ((i & 4) == 0 ? -0.5f : 1.0f);
                float sx, sy; if (!ToScreen(w, cp, f, r, u, fov, out sx, out sy)) continue; seen++;
                x0 = Math.Min(x0, sx); y0 = Math.Min(y0, sy); x1 = Math.Max(x1, sx); y1 = Math.Max(y1, sy);
            }
            if (seen < 4 || x1 < 0f || x0 > 1280f || y1 < 0f || y0 > 720f || x1 - x0 > 900f) return;
            float L = Math.Max(6f, Math.Min(22f, (x1 - x0) * 0.25f)), t = 2f; const int R = 70, G = 150, B = 255;
            UP(ui, x0, y0, L, t, R, G, B, 0.95f, 0f); UP(ui, x0, y0, t, L, R, G, B, 0.95f, 0f);
            UP(ui, x1 - L, y0, L, t, R, G, B, 0.95f, 0f); UP(ui, x1 - t, y0, t, L, R, G, B, 0.95f, 0f);
            UP(ui, x0, y1 - t, L, t, R, G, B, 0.95f, 0f); UP(ui, x0, y1 - L, t, L, R, G, B, 0.95f, 0f);
            UP(ui, x1 - L, y1 - t, L, t, R, G, B, 0.95f, 0f); UP(ui, x1 - t, y1 - L, t, L, R, G, B, 0.95f, 0f);
            UP(ui, x0, y0, x1 - x0, y1 - y0, R, G, B, 0.12f, 4f);
        }
        catch { }
    }

    // ---- the compass: the camera's heading along the top, the waypoint on it
    Vector3 wpPos; bool wpOn; double wpScanAt;
    void CompassDraw(Ped me)
    {
        cui.Length = 0;
        bool phone = PhoneUp(); if (phone) { UiClear(13); return; }
        Vector3 cp, f, r, u; float fov; if (!CamNow(out cp, out f, out r, out u, out fov)) { UiClear(13); return; }
        float bearing = ((360f - camYaw) % 360f + 360f) % 360f;      // GTA IV: yaw counter-clockwise from north; a compass: clockwise
        const float cx = 640f, half = 190f, span = 75f, y = 24f;
        UP(cui, cx - half - 14f, y - 13f, (half + 14f) * 2f, 26f, 14, 14, 18, 0.42f, 13f);
        string[] lab = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
        for (int b = 0; b < 360; b += 15)
        {
            float d = Wrap(b - bearing); if (Math.Abs(d) > span) continue;
            float x = cx + d / span * half, fade = 1f - Math.Max(0f, (Math.Abs(d) - span * 0.7f) / (span * 0.3f));
            if (b % 45 == 0) { bool card = b % 90 == 0; UT(cui, x, y, card ? 9.5f : 7.5f, b == 0 ? 255 : 238, b == 0 ? 90 : 238, b == 0 ? 90 : 240, fade, 1, lab[b / 45]); }
            else UP(cui, x - 0.6f, y - 3f, 1.2f, 6f, 200, 200, 206, 0.8f * fade, 0f);
        }
        UP(cui, cx - 1f, y - 14f, 2f, 5f, 255, 255, 255, 0.95f, 0f);      // where he looks
        // the waypoint (the game's own blip, or the pause map's)
        double now = Now();
        if (now >= wpScanAt) { wpScanAt = now + 1.0; wpOn = FindWaypoint(out wpPos); }
        if (wpOn)
        {
            Vector3 d3 = wpPos - me.Position; float wb = (float)(Math.Atan2(d3.X, d3.Y) * 180.0 / Math.PI); float d = Wrap(wb - bearing);
            float x = cx + Math.Max(-span, Math.Min(span, d)) / span * half, a = Math.Abs(d) > span ? 0.55f : 1f;
            UP(cui, x - 4.5f, y + 6f, 9f, 9f, 236, 96, 190, a, 4.5f);
            float m = new Vector3(d3.X, d3.Y, 0f).Length();
            UT(cui, x, y + 22f, 6.5f, 236, 236, 240, a, 1, m >= 1000f ? (m / 1000f).ToString("0.0", CultureInfo.InvariantCulture) + " km" : ((int)(m / 10f) * 10) + " m");
        }
        try { MM_UI(13, Hush() ? "" : cui.ToString()); uiSent[13] = true; } catch (Exception ex) { uiOn = false; Log("compass: no UI layer (" + ex.GetType().Name + ")"); }
    }
    static float Wrap(float d) { d %= 360f; if (d > 180f) d -= 360f; if (d < -180f) d += 360f; return d; }
    bool FindWaypoint(out Vector3 at)
    {
        at = Vector3.Zero;
        foreach (BlipType t in new BlipType[] { BlipType.Coordinate, BlipType.Contact })
        {
            Blip[] bs = null; try { bs = Blip.GetAllBlipsOfType(t); } catch { }
            if (bs == null) continue;
            foreach (Blip b in bs) { try { if (b != null && b.Icon == BlipIcon.Misc_Waypoint) { at = b.Position; return true; } } catch { } }
        }
        return false;
    }

    // ---- test hook
    DateTime testStamp; Vehicle testCar; Blip testWp; double watchUntil, watchAt, watchT0; float watchLast;
    void WatchTick(Vehicle v)
    {   // (tests) the speed twice a second while "watch" runs, with what the parts add
        double now = Now(); if (now > watchUntil || now < watchAt) return; watchAt = now + 0.5;
        float s = 0f; string why = ""; try { if (v != null) { s = v.Speed; if (watchLast - s > 6f) why = " - a sudden stop (hit something at " + (int)v.Position.X + " " + (int)v.Position.Y + ")"; } else why = " - not in a car"; } catch { } watchLast = s;
        Log("watch " + (now - watchT0).ToString("0.0", CultureInfo.InvariantCulture) + " s: " + (int)(s * 3.6f) + " km/h" + why + (kit != null ? " (engine " + kit.engine + ", nitrous " + (nitroWas ? "ON" : kit.nitro ? "ready" : "none") + ", engine added " + (int)(engAdded * 3.6f) + " km/h)" : ""));
    }
    int testLook;
    void TestHook()
    {
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(dir, "vidrive_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            string[] a = File.ReadAllText(p).Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) return;
            Log("test: " + string.Join(" ", a));
            Ped me = Player.Character; Vehicle v = null; try { if (me.isInVehicle()) v = me.CurrentVehicle; } catch { }
            switch (a[0])
            {
                case "parts": Log("test: parts " + (v != null ? PartsOf(v) : "(on foot)")); break;
                case "fit": if (v != null && a.Length > 1) { string n = Fit(v, a[1]); Log("test: fit " + a[1] + " -> " + (n ?? "refused")); kit = KitOf(v, false); } break;
                case "nitro": testNitro = a.Length > 1 && a[1] == "1"; break;
                case "pad": { int pr = a.Length > 3 ? MM_PadTest(Convert.ToInt32(a[1], 16), int.Parse(a[2]), int.Parse(a[3])) : -1; Log("test: pad " + (pr == 1 ? "held" : "refused, no padsim.flag")); break; }      // pad <hex buttons> <right trigger 0-255> <ms>
                case "hornlog": hornLog = a.Length > 1 && a[1] == "1"; break;
                case "nonitro": if (v != null) { Kit k = KitOf(v, false); if (k != null) k.nitro = false; Log("test: no nitrous in this car"); } break;
                case "fg": testFg = a.Length > 1 && a[1] == "1"; Log("test: foreground forced " + testFg); break;      // (1.2.1) headless runs: held keys count as his input
                case "old": testOld = a.Length > 1 && a[1] == "1"; Log("test: engine assists " + (testOld ? "1.2 (old)" : "1.2.1")); break;
                case "telem": telem = a.Length > 1 && a[1] == "1"; telHead = -999f; Log("test: telemetry " + telem); break;
                case "stage": { int sn = 0; if (v != null && a.Length > 1 && int.TryParse(a[1], out sn)) { Kit k = KitOf(v, true); if (k != null) { k.engine = Math.Max(0, Math.Min(3, sn)); kit = k; Log("test: stage " + k.engine + " on " + v.Model.Hash.ToString("X8")); } else Log("test: stage - not an original car"); } break; }
                case "button": testButton = a.Length > 1 && a[1] == "1"; break;      // (1210) the nitrous button alone: no full throttle, no burst
                case "rtxlead": { float lf3; if (a.Length > 1 && float.TryParse(a[1], NumberStyles.Float, CultureInfo.InvariantCulture, out lf3)) RtxLead = Math.Max(0f, Math.Min(4f, lf3)); Log("test: RTX flame lead " + N(RtxLead) + " step(s)"); break; }
                case "flameglow": { float gf; if (a.Length > 1 && float.TryParse(a[1], NumberStyles.Float, CultureInfo.InvariantCulture, out gf)) FlameGlow = gf; float lf2; if (a.Length > 2 && float.TryParse(a[2], NumberStyles.Float, CultureInfo.InvariantCulture, out lf2)) FlameLen = lf2; if (a.Length > 3) FlameApi = a[3] != "jets"; flSt = -9; Log("test: flame glow " + N(FlameGlow) + ", length " + N(FlameLen) + (FlameApi ? "" : " - drawn jets forced")); break; }
                case "lead": { float lf; if (a.Length > 1 && float.TryParse(a[1], NumberStyles.Float, CultureInfo.InvariantCulture, out lf)) FlameLead = lf; Log("test: flame lead " + N(FlameLead) + " frame(s)"); break; }
                case "flames":
                {   // (1210) the exhaust flames on a still car: "flames 1", "flames 0", or "flames <fx> <rx> <ry> <rz> <scale>" to try a look
                    if (a.Length >= 6) { FlameFx = a[1]; float.TryParse(a[2], NumberStyles.Float, CultureInfo.InvariantCulture, out FlameRX); float.TryParse(a[3], NumberStyles.Float, CultureInfo.InvariantCulture, out FlameRY);
                        float.TryParse(a[4], NumberStyles.Float, CultureInfo.InvariantCulture, out FlameRZ); float.TryParse(a[5], NumberStyles.Float, CultureInfo.InvariantCulture, out FlameScale); testFlames = true; }
                    else testFlames = a.Length > 1 && a[1] == "1";
                    FlamesOff("test"); ptfxDead = false; boostFx = testFlames ? 1f : 0f; Log("test: flames " + testFlames + " - " + FlameFx + " rot " + N(FlameRX) + " " + N(FlameRY) + " " + N(FlameRZ) + " scale " + N(FlameScale)); break;
                }
                case "street": { int sv; testStreet = a.Length > 1 && int.TryParse(a[1], out sv) ? sv : -1; Log("test: street cars " + (testStreet < 0 ? "by chance" : testStreet > 0 ? "always nitrous" : "never")); break; }
                case "press": NitroPress = a.Length > 1 && a[1] == "1"; nitroLatched = false; Log("test: nitrous " + (NitroPress ? "Press" : "Hold")); break;
                case "cams":
                {   // (1210) where each camera source is: does the root camera follow a scripted (film) camera?
                    foreach (string src in CAM_SRC)
                    {
                        try { GTA.Native.Pointer c = typeof(int), x = typeof(float), y = typeof(float), z = typeof(float), fv = typeof(float); Function.Call(src, c); int ch = (int)c;
                            if (ch == 0) { Log("test: cams " + src + " none"); continue; }
                            Function.Call("GET_CAM_POS", ch, x, y, z); Function.Call("GET_CAM_FOV", ch, fv); Log("test: cams " + src + " " + ch + " at " + N((float)x) + " " + N((float)y) + " " + N((float)z) + " fov " + N((float)fv)); }
                        catch (Exception ex) { Log("test: cams " + src + " - " + ex.Message); }
                    }
                    break;
                }
                case "bottle": { float bf; if (a.Length > 1 && float.TryParse(a[1], NumberStyles.Float, CultureInfo.InvariantCulture, out bf)) nitroLeft = Math.Max(0f, Math.Min(1f, bf)); Log("test: bottle " + (int)(nitroLeft * 100) + " %"); break; }
                case "pipes": if (v != null) { fxCar = null; Exhausts(v); fxCar = v; } break;
                case "neonlook":
                {   // (1210 c) try a neon look live: "neonlook <range> <power> [spacing] [height] [out] [end]", or "neonlook old" (the beta's three lights)
                    NeonOld = a.Length > 1 && a[1] == "old";
                    float q; if (!NeonOld && a.Length > 1 && float.TryParse(a[1], NumberStyles.Float, CultureInfo.InvariantCulture, out q)) NeonRange = q;
                    if (a.Length > 2 && float.TryParse(a[2], NumberStyles.Float, CultureInfo.InvariantCulture, out q)) NeonPower = q;
                    if (a.Length > 3 && float.TryParse(a[3], NumberStyles.Float, CultureInfo.InvariantCulture, out q)) NeonSpacing = q;
                    if (a.Length > 4 && float.TryParse(a[4], NumberStyles.Float, CultureInfo.InvariantCulture, out q)) NeonHeight = q;
                    if (a.Length > 5 && float.TryParse(a[5], NumberStyles.Float, CultureInfo.InvariantCulture, out q)) NeonOut = q;
                    if (a.Length > 6 && float.TryParse(a[6], NumberStyles.Float, CultureInfo.InvariantCulture, out q)) NeonEnd = q;
                    neHash = 0; Log("test: neon look " + (NeonOld ? "OLD (three lights)" : "range " + N(NeonRange) + ", power " + N(NeonPower) + ", spacing " + N(NeonSpacing) + ", height " + N(NeonHeight) + ", out " + N(NeonOut) + ", end " + N(NeonEnd))); break;
                }
                case "neontube":
                {   // (1210 d) "neontube <radiance> [radius] [height] [out]", "neontube off" (the small lights)
                    NeonTubes = !(a.Length > 1 && a[1] == "off"); NeonOld = false;
                    float q; if (a.Length > 1 && float.TryParse(a[1], NumberStyles.Float, CultureInfo.InvariantCulture, out q)) NeonTubeRadiance = q;
                    if (a.Length > 2 && float.TryParse(a[2], NumberStyles.Float, CultureInfo.InvariantCulture, out q)) NeonTubeRadius = q;
                    if (a.Length > 3 && float.TryParse(a[3], NumberStyles.Float, CultureInfo.InvariantCulture, out q)) NeonHeight = q;
                    if (a.Length > 4 && float.TryParse(a[4], NumberStyles.Float, CultureInfo.InvariantCulture, out q)) NeonOut = q;
                    neHash = 0; Log("test: neon tubes " + (NeonTubes ? "radiance " + N(NeonTubeRadiance) + ", radius " + NeonTubeRadius.ToString("0.000", CultureInfo.InvariantCulture) + ", height " + N(NeonHeight) + ", out " + N(NeonOut) : "OFF (small lights)")); break;
                }
                case "neoncol": { int nc; if (kit != null && a.Length > 1 && int.TryParse(a[1], out nc) && nc >= -1 && nc < NEON_NAME.Length) kit.neon = nc; Log("test: neon colour " + (kit != null && kit.neon >= 0 ? NEON_NAME[kit.neon] : "none")); break; }
                case "nstate": Log("test: nitrous " + (kit != null ? (kit.nitro ? "fitted" + (kit.found ? " (found)" : "") : "none") : "no kit") + ", bottle " + (int)(nitroLeft * 100) + " %, latched " + nitroLatched + ", fx " + N(boostFx) + ", flames " + fxLive + " x" + fxN + ", row " + RowAlive() + ", published " + N(pubLast)); break;
                case "focus": testFocusPress = true; break;
                case "compass": Compass = a.Length > 1 && a[1] == "1"; break;
                case "car":
                {   // a fresh car on the nearest road, pointing along it, the street ahead cleared (the old test car goes)
                    Model m = new Model(a.Length > 1 ? a[1] : "SULTAN"); Function.Call("REQUEST_MODEL", m.Hash);
                    for (int i = 0; i < 40 && !Function.Call<bool>("HAS_MODEL_LOADED", m.Hash); i++) Wait(50);
                    Vector3 at = me.Position + me.Direction * 4f; float hd = me.Heading;
                    bool node = false;
                    try
                    {   // (w1628: a Vector3 pointer threw) the node is x, y, z, heading: four float pointers
                        GTA.Native.Pointer nx = typeof(float), ny = typeof(float), nz = typeof(float), nh = typeof(float);
                        Vector3 q = me.Position + me.Direction * 6f;
                        if (Function.Call<bool>("GET_CLOSEST_CAR_NODE_WITH_HEADING", q.X, q.Y, q.Z, nx, ny, nz, nh)) { Vector3 n3 = new Vector3((float)nx, (float)ny, (float)nz); if (n3.DistanceTo(q) < 60f) { at = n3 + new Vector3(0f, 0f, 0.6f); hd = (float)nh; node = true; } }
                    }
                    catch (Exception ex) { Log("test: car node: " + ex.Message); }
                    // (w1628: he stood on the new car's roof) out of the old car to the kerb side, and only then the new car, beside him
                    if (v != null) { try { Function.Call("WARP_CHAR_FROM_CAR_TO_COORD", me, at.X + 4f, at.Y + 4f, at.Z + 1f); } catch { } for (int i = 0; i < 20 && me.isInVehicle(); i++) Wait(50); }
                    if (testCar != null) { try { if (testCar.Exists()) testCar.Delete(); } catch { } }
                    try { Function.Call("CLEAR_AREA_OF_CARS", at.X, at.Y, at.Z, 60f); } catch { }
                    Vehicle nv = World.CreateVehicle(m, at);
                    if (nv != null && nv.Exists())
                    {
                        nv.Heading = hd; testCar = nv; try { Function.Call("SET_CAR_ON_GROUND_PROPERLY", nv); } catch { }
                        Wait(100);
                        for (int i = 0; i < 4 && !(me.isInVehicle() && me.CurrentVehicle == nv); i++) { try { Function.Call("WARP_CHAR_INTO_CAR", me, nv); } catch { me.WarpIntoVehicle(nv, VehicleSeat.Driver); } Wait(150); }
                        bool inIt = false; try { inIt = me.isInVehicle() && me.CurrentVehicle == nv; } catch { }
                        Log("test: " + (inIt ? "in" : "NOT in") + " a new " + (a.Length > 1 ? a[1] : "SULTAN") + " at " + (int)at.X + " " + (int)at.Y + " heading " + (int)hd + (node ? " (road node)" : " (no road node: in front of him)"));
                    }
                    break;
                }
                case "speed": if (v != null) Log("test: speed " + (int)(v.Speed * 3.6f) + " km/h"); break;
                case "watch": { float s; float.TryParse(a.Length > 1 ? a[1] : "4", NumberStyles.Float, CultureInfo.InvariantCulture, out s); watchUntil = Now() + s; watchAt = 0; watchT0 = Now(); watchLast = 0f; Log("test: speed log for " + s + " s"); break; }
                case "out": if (v != null) { Vector3 o = v.Position + new Vector3(v.Direction.Y, -v.Direction.X, 0f) * 2.5f; try { Function.Call("WARP_CHAR_FROM_CAR_TO_COORD", me, o.X, o.Y, o.Z); } catch { } Log("test: out of the car"); } break;
                case "stop": if (v != null) { try { Function.Call("SET_CAR_FORWARD_SPEED", v, 0f); } catch { } Log("test: stopped"); } break;
                case "cops":
                {   // a police car with an officer ahead on the road and one on foot beside it
                    Vector3 c0 = me.Position + me.Direction * 28f + new Vector3(me.Direction.Y, -me.Direction.X, 0f) * 4f;
                    Model pm = new Model("POLICE"), cm = new Model("M_Y_COP"); Function.Call("REQUEST_MODEL", pm.Hash); Function.Call("REQUEST_MODEL", cm.Hash);
                    for (int i = 0; i < 40 && !(Function.Call<bool>("HAS_MODEL_LOADED", pm.Hash) && Function.Call<bool>("HAS_MODEL_LOADED", cm.Hash)); i++) Wait(50);
                    Vehicle pc = World.CreateVehicle(pm, c0); int n = 0;
                    if (pc != null && pc.Exists()) { pc.Heading = me.Heading; n++; try { Ped d = pc.CreatePedOnSeat(VehicleSeat.Driver, cm); if (d != null) n++; } catch { } }
                    try { Ped f = World.CreatePed(cm, c0 + new Vector3(me.Direction.Y, -me.Direction.X, 0f) * 3f); if (f != null) { n++; f.BlockPermanentEvents = true; } } catch { }
                    Log("test: police spawned ahead (" + n + " of 3)"); break;
                }
                case "waypoint":
                {   // a waypoint-style blip dx dy metres from him (the compass shows it), "waypoint off" removes it
                    if (testWp != null) { try { testWp.Delete(); } catch { } testWp = null; }
                    if (a.Length > 2)
                    {
                        float dx, dy; float.TryParse(a[1], NumberStyles.Float, CultureInfo.InvariantCulture, out dx); float.TryParse(a[2], NumberStyles.Float, CultureInfo.InvariantCulture, out dy);
                        try { testWp = Blip.AddBlip(me.Position + new Vector3(dx, dy, 0f)); testWp.Icon = BlipIcon.Misc_Waypoint; Log("test: waypoint " + dx + " " + dy); } catch (Exception ex) { Log("test: waypoint: " + ex.Message); }
                    }
                    wpScanAt = 0; break;
                }
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
}
