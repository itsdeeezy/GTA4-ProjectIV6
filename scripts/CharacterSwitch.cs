// Character Switch for GTA IV Complete Edition (ScriptHookDotNet script + CharacterSwitch.asi)
// GTA 6-style live switch between Niko (IV), Johnny (TLAD) and Luis (TBoGT). Each one keeps his OWN story, money,
// weapons and progress: switching away saves him into his own switch slot, switching to someone loads that man's save
// in his own episode - in the running game, through the game's own save and load (no restart, no menus).
// Hold the switch key (keyboard: Left Alt, pad: D-pad Down) -> the world slows and darkens, three portraits show
// bottom right. Pick with Left / Right (arrows, A / D, mouse wheel; pad: right stick or D-pad), let go to switch.
// Files: scripts\CharacterSwitch.cs (+ .ini), CharacterSwitch.asi in the game folder, update\pc\textures\charswitch.wtd
using System;
using System.IO;
using System.Globalization;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class CharacterSwitch : Script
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
    // ------------------------------------------------------------------ settings (scripts\CharacterSwitch.ini)
    int Key = 0xA4;                       // Left Alt (virtual key)
    bool PadEnabled = true;               // D-pad Down held
    int PadSwitch = 0x0002;               // the pad button held to switch (XInput mask; GTA 6 bundle: 0x0008 = D-pad Right, then LB / RB pick)
    float HoldSeconds = 0.25f;            // how long the key must be held before the picker shows
    // ScriptPicker = 1: the script draws the picker itself (game sprites) instead of the plugin's overlay at the swap
    // chain - for setups whose D3D layer does not show that overlay (Nexus: Roforme, a D3D12 layer: top-down view, no portraits)
    bool ScriptPicker;
    float PickerSlowMo = 0.25f;           // game speed while the picker is up
    int[] Slot = { 9, 10, 11 };           // the switch slots (SGTA409 / 410 / 411) of Niko, Johnny, Luis - never your own saves
    float SkyHeight = 140f;               // metres above the character for the top-down view
    bool BlockWhenWanted = true;

    static readonly string[] Who = { "NIKO", "JOHNNY", "LUIS" };
    static readonly string[] Episode = { "GTA IV", "THE LOST AND DAMNED", "THE BALLAD OF GAY TONY" };
    static readonly string[] FullName = { "NIKO BELLIC", "JOHNNY KLEBITZ", "LUIS LOPEZ" };
    static readonly string[] Tex = { "cs_niko", "cs_johnny", "cs_luis" };

    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern int CS_Episode();
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern int CS_Save(int slot);
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern int CS_SaveResult();
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern int CS_Load(int slot, int episode);
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern int CS_LoadResult();
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern int CS_Version();
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern int CS_Status();
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern int CS_CaptureSky();
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern void CS_Picker(int open, int sel, int cur);
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern void CS_Fx(int kind);
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern void CS_Preload(int ride, int prop, string anims);
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern void CS_FxRefresh();
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern int CS_EnterHit();      // (1209) Enter while the picker is up
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern int CS_FxKind();
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern void CS_ArrivalStarted();
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern int CS_LoadAt(int slot, int episode, float ox, float oy, float oz, float nx, float ny, float nz);
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern void CS_Overlay(int on);
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [StructLayout(LayoutKind.Sequential)] struct XPad { public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [StructLayout(LayoutKind.Sequential)] struct XState { public uint packet; public XPad pad; }
    [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetState(uint index, out XState st);

    readonly string dir, logPath, pendingPath, testPath;
    readonly CultureInfo inv = CultureInfo.InvariantCulture;
    bool asiOk, padBroken, texTried, texFreedLogged; int txd; int[] tPor = new int[3]; int tVig, tSoft; int texAt, texTries;
    float aspect = 16f / 9f;
    int me = -1;                          // this session's character (= episode)

    // picker / switch state
    enum St { Idle, Holding, Picker, Rise, Whip, Arrive, Dive }
    St st = St.Idle; double stT, now; int pick; double holdFrom = -1; bool keyWas, leftWas, rightWas;
    int cam; Vector3 camFrom, camTo; Vector3 rotFrom, rotTo; float fovFrom, fovTo;
    string msg; double msgUntil;
    Arrival arr;

    class Arrival { public int from, to, hour = -1, minute, weather = -1, act = -1; public bool havePos, haveSpot; public float x, y, z, h, health, armour, spotH; public Vector3 spot; public string ride; }

    public CharacterSwitch()
    {
        dir = Path.Combine(Path.GetDirectoryName(Path.GetFullPath("scripts\\x")), "");
        dir = Path.GetFullPath("scripts");
        logPath = Path.Combine(dir, "CharacterSwitch.log");
        pendingPath = Path.Combine(dir, "CharacterSwitch.pending");
        testPath = Path.Combine(Path.GetDirectoryName(dir), "switch_cs.txt");
        try { if (File.Exists(logPath) && new FileInfo(logPath).Length > 2000000) File.Delete(logPath); } catch { }
        ReadIni();
        try { int api = CS_Version(); asiOk = api >= 2; testBridge = api == 5; } catch (Exception ex) { asiOk = false; asiWhy = "Character Switch: CharacterSwitch.asi is not loaded. Put it next to GTAIV.exe (FusionFix or another ASI loader loads it)."; Log("CharacterSwitch.asi missing: " + ex.Message); }
        if (asiOk)
        {
            // (Nexus: "doesn't work." - on another game version the plugin switches itself off and the picker stayed silent)
            int stt = 0; try { stt = CS_Status(); } catch { }
            if (stt != 0)
            {
                asiOk = false;
                asiWhy = stt == 1 ? "Character Switch needs GTA IV: The Complete Edition 1.2.0.59 - this game is another version." : "Character Switch could not start - see CharacterSwitch.log next to GTAIV.exe.";
                Log("plugin status " + stt + ": " + asiWhy);
            }
        }
        if (asiOk) { me = CS_Episode(); Log("start, episode " + me + " (" + Who[Clamp(me)] + ")"); }
        arr = ReadPending();
        // (1207, Nexus 1187178 "switching TBoGT to IV turned the sky black") the plugin's sky still lives in the process, not in
        // the script, so it survives the episode load. When the arrival file was dropped (another session, a failed write) nothing
        // ever tears it away and the still stays over the world for good. No arrival = nothing to hold the cover for: clear it.
        if (asiOk && arr == null)
        {
            try
            {
                if (CS_FxKind() != 0)
                {
                    CS_Fx(0); Function.Call("DISPLAY_HUD", true); Function.Call("DISPLAY_RADAR", true);
                    Log("start: no pending arrival but the plugin still held the sky cover - cleared (black sky)");
                }
            }
            catch (Exception ex) { Log("start: sky cover check: " + ex.Message); }
        }
        // (1207) which character this session is, for the parts that keep per-character data (the phone shares one set of
        // contacts / messages / garages between all three - Nexus 1187794)
        try { AppDomain.CurrentDomain.SetData("VI.Character", me); AppDomain.CurrentDomain.SetData("VI.CharacterName", Who[Clamp(me)]); } catch { }
        Interval = 0;
        Tick += OnTick;
    }

    static int Clamp(int e) { return e < 0 ? 0 : e > 2 ? 2 : e; }
    void Log(string s) { try { File.AppendAllText(logPath, DateTime.Now.ToString("HH:mm:ss.fff") + " " + s + "\r\n"); } catch { } }

    void ReadIni()
    {
        string p = Path.Combine(dir, "CharacterSwitch.ini");
        if (!File.Exists(p)) return;
        foreach (string raw in File.ReadAllLines(p))
        {
            string l = raw.Split(';')[0].Trim(); int eq = l.IndexOf('='); if (eq < 0) continue;
            string k = l.Substring(0, eq).Trim().ToLowerInvariant(), v = l.Substring(eq + 1).Trim();
            try
            {
                if (k == "key") Key = v.StartsWith("0x") ? Convert.ToInt32(v, 16) : int.Parse(v, inv);
                else if (k == "pad") PadEnabled = v == "1";
                else if (k == "padswitch") PadSwitch = v.StartsWith("0x") ? Convert.ToInt32(v, 16) : int.Parse(v, inv);
                else if (k == "holdseconds") HoldSeconds = float.Parse(v, inv);
                else if (k == "pickerslowmo") PickerSlowMo = float.Parse(v, inv);
                else if (k == "scriptpicker") ScriptPicker = v == "1";
                else if (k == "slotniko") Slot[0] = int.Parse(v, inv);
                else if (k == "slotjohnny") Slot[1] = int.Parse(v, inv);
                else if (k == "slotluis") Slot[2] = int.Parse(v, inv);
                else if (k == "skyheight") SkyHeight = float.Parse(v, inv);
                else if (k == "arriveheight") ArriveHeight = float.Parse(v, inv);
                else if (k == "settleseconds") SettleSeconds = float.Parse(v, inv);
                else if (k == "blockwhenwanted") BlockWhenWanted = v == "1";
                else if (k == "randomarrival") RandomArrival = v == "1";
                else if (k == "enabled") Enabled = v == "1";      // (1.0.4 options)
            }
            catch { Log("ini: bad value for " + k); }
        }
    }

    // ------------------------------------------------------------------ saves on disk
    static string ProfileDir()
    {
        string root = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Rockstar Games\\GTA IV\\Profiles");
        string best = null; DateTime bt = DateTime.MinValue;
        if (!Directory.Exists(root)) return null;
        foreach (string d in Directory.GetDirectories(root))
            foreach (string f in Directory.GetFiles(d, "SGTA4*"))
            { DateTime t = File.GetLastWriteTime(f); if (t > bt) { bt = t; best = d; } }
        return best;
    }
    static int SaveEpisode(string f)      // the save's name starts "TLAD - " / "TBoGT - " in the episodes (UTF-16 at 0x10)
    {
        try
        {
            byte[] b = new byte[0x60]; using (FileStream s = File.OpenRead(f)) s.Read(b, 0, b.Length);
            if (b[0x0C] != 'S' || b[0x0D] != 'A') return -1;
            string n = System.Text.Encoding.Unicode.GetString(b, 0x10, 0x40);
            if (n.StartsWith("TLAD")) return 1; if (n.StartsWith("TBoGT")) return 2; return 0;
        }
        catch { return -1; }
    }
    string SlotFile(string prof, int slot) { return Path.Combine(prof, "SGTA4" + slot.ToString("00")); }
    string slotProfLogged;      // (1.0.4)

    // make sure the character's switch slot holds his save: the first time, his newest own save of his episode is copied in
    bool EnsureSlot(int who, out string why)
    {
        why = null;
        string prof = ProfileDir(); if (prof == null) { why = "no GTA IV profile folder"; return false; }
        if (prof != slotProfLogged) { slotProfLogged = prof; Log("profile folder " + prof); }      // (1.0.4)
        string target = SlotFile(prof, Slot[who]);
        if (File.Exists(target) && SaveEpisode(target) == who) return true;
        string best = null; DateTime bt = DateTime.MinValue;
        for (int i = 0; i <= 12; i++)
        {
            if (i == Slot[0] || i == Slot[1] || i == Slot[2]) continue;
            string f = SlotFile(prof, i); if (!File.Exists(f) || SaveEpisode(f) != who) continue;
            DateTime t = File.GetLastWriteTime(f); if (t > bt) { bt = t; best = f; }
        }
        if (best == null) { why = "no saved game of " + Episode[who] + " yet - play it once and save"; return false; }
        if (File.Exists(target)) File.Copy(target, target + ".bak", true);
        File.Copy(best, target, true); Log("seeded slot " + Slot[who] + " for " + Who[who] + " from " + Path.GetFileName(best));
        return true;
    }

    // ------------------------------------------------------------------ pending arrival (written before the load)
    void WritePending(int to)
    {
        Ped p = Player.Character; Vector3 v = p.Position;
        Pointer hh = typeof(int), mm = typeof(int), ww = typeof(int);
        Function.Call("GET_TIME_OF_DAY", hh, mm); Function.Call("GET_CURRENT_WEATHER", ww);
        string s = string.Format(inv, "{0} {1} {2} {3} {4} {5} {6} {7} {8} {9} {10}\r\n", me, to, (int)hh, (int)mm, (int)ww, spot.X, spot.Y, spot.Z, spotH, spotAct, rideNext ?? "-");
        File.WriteAllText(pendingPath, s);
        // where this man stands now: used when he is switched back to
        string pos = v.X.ToString("R", inv) + " " + v.Y.ToString("R", inv) + " " + v.Z.ToString("R", inv) + " " + p.Heading.ToString("R", inv) + " " + p.Health + " " + p.Armor;
        File.WriteAllText(Path.Combine(dir, "CharacterSwitch." + Who[me].ToLowerInvariant() + ".pos"), pos);
    }
    Arrival ReadPending()
    {
        try
        {
            if (!File.Exists(pendingPath)) return null;
            string[] a = File.ReadAllText(pendingPath).Trim().Split(' ');
            Arrival r = new Arrival(); r.from = int.Parse(a[0], inv); r.to = int.Parse(a[1], inv);
            if (a.Length >= 5) { r.hour = int.Parse(a[2], inv); r.minute = int.Parse(a[3], inv); r.weather = int.Parse(a[4], inv); }
            if (a.Length >= 10) { r.spot = new Vector3(float.Parse(a[5], inv), float.Parse(a[6], inv), float.Parse(a[7], inv)); r.spotH = float.Parse(a[8], inv); r.act = int.Parse(a[9], inv); r.haveSpot = true; }
            if (a.Length >= 11 && a[10] != "-") r.ride = a[10];
            if (r.to != me) { Log("pending switch to " + r.to + " but this session is " + me + " - dropped"); File.Delete(pendingPath); return null; }
            string pp = Path.Combine(dir, "CharacterSwitch." + Who[me].ToLowerInvariant() + ".pos");
            if (File.Exists(pp))
            {
                string[] b = File.ReadAllText(pp).Trim().Split(' ');
                r.x = float.Parse(b[0], inv); r.y = float.Parse(b[1], inv); r.z = float.Parse(b[2], inv); r.h = float.Parse(b[3], inv);
                r.health = float.Parse(b[4], inv); r.armour = float.Parse(b[5], inv); r.havePos = true;
            }
            File.Delete(pendingPath);
            Log("arriving as " + Who[me] + " from " + Who[Clamp(r.from)] + (r.havePos ? " at his last spot" : ""));
            return r;
        }
        catch (Exception ex) { Log("pending: " + ex.Message); try { File.Delete(pendingPath); } catch { } return null; }
    }

    // ------------------------------------------------------------------ input
    bool GameInFront()
    {
        uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid);
        return pid == (uint)System.Diagnostics.Process.GetCurrentProcess().Id;
    }
    XPad pad; bool padOk; bool[] padSlot = new bool[4]; double padScanAt;
    void ReadPad()
    {
        padOk = false; if (!PadEnabled || padBroken) return;
        try
        {
            double t = Environment.TickCount / 1000.0; bool scan = t >= padScanAt; if (scan) padScanAt = t + 2.0;
            XPad acc = new XPad();
            for (uint i = 0; i < 4; i++)      // every slot: Steam Input / DS4Windows / a second pad may not be slot 1
            {
                if (!padSlot[i] && !scan) continue;
                XState s; padSlot[i] = XInputGetState(i, out s) == 0; if (!padSlot[i]) continue;
                padOk = true; acc.buttons |= s.pad.buttons;
                if (s.pad.lt > acc.lt) acc.lt = s.pad.lt; if (s.pad.rt > acc.rt) acc.rt = s.pad.rt;
                if (Math.Abs((int)s.pad.lx) > Math.Abs((int)acc.lx)) acc.lx = s.pad.lx; if (Math.Abs((int)s.pad.ly) > Math.Abs((int)acc.ly)) acc.ly = s.pad.ly;
                if (Math.Abs((int)s.pad.rx) > Math.Abs((int)acc.rx)) acc.rx = s.pad.rx; if (Math.Abs((int)s.pad.ry) > Math.Abs((int)acc.ry)) acc.ry = s.pad.ry;
            }
            if (padOk) pad = acc;
        }
        catch { padBroken = true; }
    }
    bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
    bool SwitchHeld() { return (GameInFront() && Down(Key)) || (padOk && PadSwitch != 0 && (pad.buttons & PadSwitch) == PadSwitch); }
    // with the switch on a D-pad side (GTA 6: hold Right) the picker moves with LB / RB and the right stick instead
    bool PadSides() { return (PadSwitch & 0x000C) == 0; }
    bool LeftHeld() { return (GameInFront() && (Down(0x25) || Down(0x41))) || (padOk && (((pad.buttons & 0x0004) != 0 && PadSides()) || (pad.buttons & 0x0100) != 0 && !PadSides() || pad.rx < -20000)); }
    bool RightHeld() { return (GameInFront() && (Down(0x27) || Down(0x44))) || (padOk && (((pad.buttons & 0x0008) != 0 && PadSides()) || (pad.buttons & 0x0200) != 0 && !PadSides() || pad.rx > 20000)); }
    // no picker while the phone is on screen (D-pad Down scrolls it) or an ATM menu of VI Bank is open
    // (the game's CAN_PHONE_BE_SEEN_ON_SCREEN is true with the phone away - x71/x72 - so the phone is iFruit's own flag)
    static bool Flag(string k) { try { object m = AppDomain.CurrentDomain.GetData(k); return m is bool && (bool)m; } catch { return false; } }
    string BlockReason()
    {
        if (Flag("VI.Menu")) return "VI menu (ATM)";
        if (Flag("VI.Cinema")) return "VI binoculars / cinema";
        if (Flag("iFruit.Out")) return "phone out (iFruit)";
        return null;
    }
    bool PickerBlocked() { return BlockReason() != null; }
    bool heldWas; string blockWas = "";
    void WatchHold(double real)
    {
        bool h = SwitchHeld(); string b = h ? (BlockReason() ?? "") : "";
        if (h != heldWas || b != blockWas) Log("switch button " + (h ? "held" : "released") + " (pad " + (padOk ? "0x" + pad.buttons.ToString("X4") : "none") + ")" + (b.Length > 0 ? " - blocked: " + b : ""));
        heldWas = h; blockWas = b;
        try { AppDomain d = AppDomain.CurrentDomain; d.SetData("CS.Alive", Environment.TickCount); d.SetData("CS.Picker", st != St.Idle); } catch { }
    }
    int CurWeapon() { try { Pointer w = typeof(int); Function.Call("GET_CURRENT_CHAR_WEAPON", Player.Character, w); return (int)w; } catch { return -1; } }
    int pickWeapon = -1;

    // ------------------------------------------------------------------ drawing
    bool Textures()
    {
        // (round 1207, A10) LOAD_TXD / GET_TEXTURE can answer 0 while the charswitch dictionary is still streaming right
        // after a load, and the old latch kept those zeros for the rest of the session: the picker then drew its panels
        // with no portraits and no vignette until the script reloaded with another save - exactly the report. Ask again
        // until the handles are real, at most every 0.5 s and 20 times (a dictionary that is really missing stays missing).
        if (texTried && txd > 0 && tPor[0] > 0 && tPor[1] > 0 && tPor[2] > 0 && tVig > 0) return true;
        int tick = Environment.TickCount;
        if (texTried && unchecked(tick - texAt) < 500) return txd > 0;
        if (texTried && (txd < 0 || texTries >= 20)) return txd > 0;
        texAt = tick; texTries++; texTried = true;
        try
        {
            if (txd <= 0) txd = Function.Call<int>("LOAD_TXD", "charswitch");
            for (int i = 0; i < 3; i++) if (tPor[i] <= 0) tPor[i] = Function.Call<int>("GET_TEXTURE", txd, Tex[i]);
            if (tVig <= 0) tVig = Function.Call<int>("GET_TEXTURE", txd, "cs_vig");
            if (tSoft <= 0) tSoft = Function.Call<int>("GET_TEXTURE", txd, "cs_soft");      // (cs_soft is kept while the phone is out)
            Log("textures " + txd + ": " + tPor[0] + " " + tPor[1] + " " + tPor[2] + " " + tVig + " (try " + texTries + ")");
        }
        catch (Exception ex) { Log("textures: " + ex.Message); txd = -1; }
        return txd > 0 && tPor[0] > 0;
    }
    void Spr(int t, float cx, float cy, float w, float h, int r, int g, int b, int a)
    {
        if (t <= 0 || a <= 0) return;
        Function.Call("DRAW_SPRITE", t, cx, cy, w, h, 0.0f, r, g, b, a > 255 ? 255 : a);
    }
    void Rect(float x, float y, float w, float h, int r, int g, int b, int a)
    {
        if (a <= 0) return;
        Function.Call("DRAW_RECT", x + w / 2f, y + h / 2f, w, h, r, g, b, a > 255 ? 255 : a);
    }
    void Text(string s, float x, float y, float capH, int r, int g, int b, int a, bool centre)
    {
        if (a <= 0) return;
        float sc = capH / 0.0463f;                 // font 6 caps: 0.0463 of the screen height per unit of scale
        Function.Call("SET_TEXT_FONT", 6); Function.Call("SET_TEXT_SCALE", sc, sc);
        Function.Call("SET_TEXT_COLOUR", r, g, b, a > 255 ? 255 : a); Function.Call("SET_TEXT_CENTRE", centre);
        Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0); Function.Call("SET_TEXT_EDGE", false, 0, 0, 0, 0);
        Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y - capH * 0.19f, "STRING", s);
    }
    void Flash(float a01, bool warm) { int a = (int)(255 * Math.Max(0f, Math.Min(1f, a01))); if (warm) Rect(0, 0, 1, 1, 255, 236, 205, a); else Rect(0, 0, 1, 1, 255, 255, 255, a); }

    // the strip bottom right: three portraits, thin separators (no heart: they are not a couple), names under them
    void DrawPicker(float t01)
    {
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        Spr(tVig, 0.5f, 0.5f, 1f, 1f, 0, 0, 0, (int)(235 * t01));
        Rect(0, 0, 1, 1, 10, 12, 16, (int)(95 * t01));
        float h = 0.105f, w = h / aspect, gap = 0.0045f, y = 0.80f, x0 = 0.965f - 3 * w - 2 * gap;
        int a = (int)(255 * t01);
        for (int i = 0; i < 3; i++)
        {
            float x = x0 + i * (w + gap);
            bool sel = i == pick, cur = i == me;
            Rect(x, y, w, h, sel ? 92 : 38, sel ? 92 : 38, sel ? 92 : 40, (int)(a * 0.92f));
            Spr(tPor[i], x + w / 2f, y + h / 2f, w, h, 255, 255, 255, sel ? a : (int)(a * 0.62f));
            if (sel) { float bw = 0.0022f, bh = bw * aspect; Rect(x - bw, y - bh, w + 2 * bw, bh, 255, 255, 255, a); Rect(x - bw, y + h, w + 2 * bw, bh, 255, 255, 255, a); Rect(x - bw, y, bw, h, 255, 255, 255, a); Rect(x + w, y, bw, h, 255, 255, 255, a); }
            if (i < 2) Rect(x + w + gap / 2f - 0.0004f, y + h * 0.18f, 0.0008f, h * 0.64f, 200, 200, 200, (int)(a * 0.45f));
            Text(Who[i], x + w / 2f, y + h + 0.012f, 0.0135f, sel ? 255 : 170, sel ? 255 : 170, sel ? 255 : 170, a, true);
            if (cur) Rect(x + w * 0.3f, y + h + 0.032f, w * 0.4f, 0.0025f, 151, 201, 206, a);      // IV blue: the one you are now
        }
        // the protagonist's full name over the tiles, his story under it (Nexus: stonem09 "change the game titles to the
        // names of their respective protagonists")
        Text(FullName[pick], x0 + (3 * w + 2 * gap) / 2f, y - 0.052f, 0.0135f, 245, 245, 245, (int)(a * 0.92f), true);
        Text(Episode[pick], x0 + (3 * w + 2 * gap) / 2f, y - 0.026f, 0.0095f, 170, 170, 175, (int)(a * 0.80f), true);
        if (msg != null && now < msgUntil) Text(msg, 0.5f, 0.88f, 0.016f, 255, 255, 255, 255, true);
    }

    // ------------------------------------------------------------------ cameras
    int NewCam() { Pointer p = typeof(int); Function.Call("CREATE_CAM", 14, p); return (int)p; }
    void CamSet(int c, Vector3 pos, Vector3 rot, float fov) { Function.Call("SET_CAM_POS", c, pos.X, pos.Y, pos.Z); Function.Call("SET_CAM_ROT", c, rot.X, rot.Y, rot.Z); Function.Call("SET_CAM_FOV", c, fov); }
    void CamOn(int c) { Function.Call("SET_CAM_ACTIVE", c, true); Function.Call("SET_CAM_PROPAGATE", c, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true); }
    void CamOff() { if (cam != 0) { try { Function.Call("SET_CAM_ACTIVE", cam, false); Function.Call("SET_CAM_PROPAGATE", cam, false); Function.Call("ACTIVATE_SCRIPTED_CAMS", false, false); Function.Call("DESTROY_CAM", cam); } catch { } cam = 0; } }
    bool GameCam(out Vector3 pos, out Vector3 rot, out float fov)
    {
        pos = Vector3.Zero; rot = Vector3.Zero; fov = 45f;
        try
        {
            Pointer c = typeof(int); Function.Call("GET_GAME_CAM", c); int h = (int)c; if (h == 0) return false;
            Pointer x = typeof(float), y = typeof(float), z = typeof(float);
            Function.Call("GET_CAM_POS", h, x, y, z); pos = new Vector3((float)x, (float)y, (float)z);
            Pointer rx = typeof(float), ry = typeof(float), rz = typeof(float);
            Function.Call("GET_CAM_ROT", h, rx, ry, rz); rot = new Vector3((float)rx, (float)ry, (float)rz);
            Pointer f = typeof(float); Function.Call("GET_CAM_FOV", h, f); fov = (float)f;
            return true;
        }
        catch { return false; }
    }
    static float Ease(float t) { t = Math.Max(0f, Math.Min(1f, t)); return t * t * (3f - 2f * t); }
    static float EaseIn(float t) { t = Math.Max(0f, Math.Min(1f, t)); return t * t * t; }
    static Vector3 Lerp(Vector3 a, Vector3 b, float t) { return a + (b - a) * t; }

    // ------------------------------------------------------------------ rules
    // A story may start between the picker and the point where the session
    // is replaced. Recheck without testing player control during the camera cut.
    static string StoryBlock()
    {
        if (Function.Call<bool>("GET_MISSION_FLAG")) return "can't switch during a mission";
        if (Function.Call<bool>("IS_MINIGAME_IN_PROGRESS")) return "finish the activity first";
        return null;
    }
    string CannotSwitch()
    {
        if (!asiOk) return "CharacterSwitch.asi is missing";
        Ped p = Player.Character;
        if (p == null || !p.Exists() || p.isDead) return "not now";
        string why = StoryBlock();
        if (why != null) return why;
        if (BlockWhenWanted && Player.WantedLevel > 0) return "lose the cops first";
        if (!Player.CanControlCharacter) return "not now";
        return null;
    }

    // ------------------------------------------------------------------ frame
    void OnTick(object s, EventArgs e)
    {
        // GTA 6 bundle 2026-11-25: scripts share a small pool of texture handles; while iFruit's phone is out these are
        // released (the phone's pages lost letters / avatars) and loaded again when the picker next needs them
        // (2026-11-28) cs_soft is KEPT: with every handle of "charswitch" released the game dropped the dictionary, and once a
        // switch had drawn with it the game quit as soon as the game's phone drew (run f2: Johnny's phone up -> gone ~1 s
        // later, no crash report - Gunplay's n95-n102 crash). One held handle keeps it loaded, and while the phone is out an
        // invisible sprite still draws every frame (Gunplay's keep-alive).
        bool phOwn = false; try { object o = AppDomain.CurrentDomain.GetData("iFruit.Own"); phOwn = o is bool && (bool)o; } catch { }
        if (texTried && phOwn) { if (tPor[0] > 0) { try { Function.Call("RELEASE_TEXTURE", tPor[0]); } catch { } tPor[0] = 0; } if (tPor[1] > 0) { try { Function.Call("RELEASE_TEXTURE", tPor[1]); } catch { } tPor[1] = 0; } if (tPor[2] > 0) { try { Function.Call("RELEASE_TEXTURE", tPor[2]); } catch { } tPor[2] = 0; } if (tVig > 0) { try { Function.Call("RELEASE_TEXTURE", tVig); } catch { } tVig = 0; } texTried = false; texTries = 0; if (!texFreedLogged) { texFreedLogged = true; Log("phone out: textures released (cs_soft kept)"); } }
        if (phOwn && tSoft > 0) { try { Function.Call("SET_TEXT_RENDER_ID", ScreenRid()); Function.Call("DRAW_SPRITE", tSoft, 0.0005f, 0.0005f, 0.0004f, 0.0004f, 0.0f, 0, 0, 0, 1); } catch { } }
        if (!phOwn) texFreedLogged = false;
        try { PhoneKeeper(); } catch (Exception ex) { Log("phone keeper: " + ex.Message); pkNext = DateTime.Now.AddSeconds(10); }
        try { Frame(); }
        catch (Exception ex) { Log("ERR " + st + ": " + ex); Recover(); }
    }
    // THE PHONE KEEPER (2026-11-28). GTA IV saves keep the running scripts: a load brings back exactly the threads in the save
    // and main.sco resumes mid-loop, so initial.sco - the only thing that ever starts the phone script SPcellphone (IV, TLAD,
    // TBoGT; nothing ever stops it) - never runs again. A save made while SPcellphone was not running (e.g. the popular
    // downloaded 100% saves) loads with no phone at all, and a switch seeds its slot from the newest save of that episode:
    // as Johnny / Luis the phone never opened. In single player, when SPcellphone has been missing for 5 s while main runs
    // and initial does not, it is started alone the way initial.sco does (not initial itself: that doubles every ambient
    // script). Its start writes only phone globals; the next save keeps it. iFruit has the same keeper (3 s): each re-checks
    // the count right before starting, so it never runs twice.
    DateTime pkMissSince = DateTime.MinValue, pkNext = DateTime.MinValue; int pkStarts, pkBtn; bool pkWant, pkBtnAsked;
    void PhoneKeeper()
    {
        if (DateTime.Now < pkNext) return;
        pkNext = DateTime.Now.AddMilliseconds(500);
        if (pkWant)
        {
            if (Function.Call<int>("GET_NUMBER_OF_INSTANCES_OF_STREAMED_SCRIPT", "spcellphone") > 0) { Log("phone keeper: SPcellphone runs (someone else started it)"); pkWant = false; return; }
            if (!Function.Call<bool>("HAS_SCRIPT_LOADED", "SPcellphone")) { if ((DateTime.Now - pkMissSince).TotalSeconds > 20) { Log("phone keeper: SPcellphone did not load"); pkWant = false; pkMissSince = DateTime.MinValue; } return; }
            if (pkBtn <= 0) { pkBtn = Function.Call<int>("GET_TXD", "buttons"); if (pkBtn <= 0) { Log("phone keeper: the game's buttons dictionary is gone - SPcellphone NOT started (its first take-out would crash on it)"); pkWant = false; pkStarts = 2; return; } }
            int id = Function.Call<int>("START_NEW_SCRIPT", "SPcellphone", 512);
            Function.Call("MARK_SCRIPT_AS_NO_LONGER_NEEDED", "SPcellphone");
            pkStarts++; pkWant = false; pkMissSince = DateTime.MinValue;
            int ep = -1; try { ep = Function.Call<int>("GET_CURRENT_EPISODE"); } catch { }
            Log("phone keeper: the save had no phone script - SPcellphone started (thread " + id + ", episode " + ep + ")");
            return;
        }
        if (pkStarts >= 2) return;
        bool missing = !Function.Call<bool>("IS_NETWORK_SESSION")
            && Function.Call<int>("GET_NUMBER_OF_INSTANCES_OF_STREAMED_SCRIPT", "spcellphone") == 0
            && Function.Call<int>("GET_NUMBER_OF_INSTANCES_OF_STREAMED_SCRIPT", "main") > 0
            && Function.Call<int>("GET_NUMBER_OF_INSTANCES_OF_STREAMED_SCRIPT", "initial") == 0
            && Function.Call<bool>("IS_PLAYER_PLAYING", Function.Call<int>("CONVERT_INT_TO_PLAYERINDEX", Function.Call<int>("GET_PLAYER_ID")));
        if (!missing) { pkMissSince = DateTime.MinValue; return; }
        // a restored phone script holds the game's "buttons" dictionary from the first frame; with nobody holding it, it is
        // unloaded seconds after the load and the started phone script's GET_TXD("buttons") -> -1 crashed the game at its
        // first take-out (runs f4-f7). Hold one reference for the session, at once.
        if (!pkBtnAsked) { pkBtnAsked = true; pkBtn = Function.Call<int>("GET_TXD", "buttons"); Log("phone keeper: no phone script yet - holding the game's buttons dictionary (" + pkBtn + ")"); }
        if (pkMissSince == DateTime.MinValue) { pkMissSince = DateTime.Now; return; }
        if ((DateTime.Now - pkMissSince).TotalSeconds < 5) return;
        Function.Call("REQUEST_SCRIPT", "SPcellphone"); pkWant = true;
        Log("phone keeper: no SPcellphone for 5 s (main runs, initial does not) - requesting it");
    }
    // (1209, Nexus P10: "half the UI only comes if I load another file ... it doesn't change characters") a save loaded from
    // the pause menu keeps this script running but throws away the picture dictionaries and cameras the game gave it: the old
    // handles looked real, so Textures() never asked again and the picker drew without its portraits. The game's clock
    // going back = a new session: forget (never release) the old handles and camera, read who he is again.
    int lastGt = -1;
    void NewSessionCheck()
    {
        int gt = Game.GameTime;
        bool reset = lastGt > 0 && gt < lastGt - 1000; lastGt = gt;
        if (!reset) return;
        txd = 0; tPor[0] = tPor[1] = tPor[2] = 0; tVig = 0; tSoft = 0; texTried = false; texTries = 0; texFreedLogged = false;
        try { CS_FxRefresh(); } catch { }
        if (st == St.Idle || st == St.Picker || st == St.Holding)
        {
            if (st == St.Picker) { try { CS_Picker(0, pick, me); } catch { } }
            cam = 0; st = St.Idle; keyWas = true; holdFrom = -1;
            try { int e0 = CS_Episode(); if (e0 != me) Log("new session: episode " + me + " -> " + e0); me = e0; } catch { }
        }
        Log("new session (the game's clock went back: a save was loaded) - textures asked again, state " + st);
    }
    bool enterOk = true;
    bool EnterHit() { if (!enterOk) return false; try { return CS_EnterHit() != 0; } catch (Exception ex) { enterOk = false; Log("Enter: " + ex.GetType().Name + " (older plugin)"); return false; } }
    // (1209b, Nexus P10: Enter did nothing) with ScriptPicker=1 the plugin never heard the picker was up (CS_Picker is not
    // called then), so it never kept Enter for it: say so every frame the script's picker is up, and once when it goes
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)] static extern void CS_PickerKeys(int up);
    bool keysOk = true, keysUp;
    void PickerKeys(bool up)
    {
        if (!keysOk || (!up && !keysUp)) return;
        try { CS_PickerKeys(up ? 1 : 0); keysUp = up; } catch (Exception ex) { keysOk = false; Log("picker keys: " + ex.GetType().Name + " (older plugin)"); }
    }
    void Recover()
    {
        try { Function.Call("SET_TIME_SCALE", 1.0f); } catch { }
        try { CS_Fx(0); } catch { }      // (1207) an error must never leave the sky cover over the world
        CamOff();
        try { Player.CanControlCharacter = true; Function.Call("DISPLAY_HUD", true); Function.Call("DISPLAY_RADAR", true); } catch { }
        st = St.Idle;
    }

    void Frame()
    {
        now = Game.GameTime / 1000.0;      // pauses with the game
        double real = Environment.TickCount / 1000.0;
        if (!asiOk) { NoPluginHint(real); return; }
        NewSessionCheck();
        // (2026-11-26: not while iFruit's own screens are up - OnTick frees them then, and loading them again here every frame
        // churned LOAD_TXD + 5 handles each tick: 992 reloads in one test run, nothing freed for the phone)
        bool own = false; try { object o = AppDomain.CurrentDomain.GetData("iFruit.Own"); own = o is bool && (bool)o; } catch { }
        if (!own) Textures();
        ReadPad();
        WatchHold(real);
        TestHook();
        if (arr != null && st == St.Idle) { st = St.Arrive; stT = real; }

        bool hideHud = st != St.Idle || (SwitchHeld() && holdFrom > 0);
        if (hideHud) { Function.Call("HIDE_HUD_AND_RADAR_THIS_FRAME"); if (st != St.Idle && st != St.Picker) Function.Call("CLEAR_HELP"); }
        switch (st)
        {
            case St.Idle:
                {
                    if (unchecked(Environment.TickCount - iniCheckTick) > 2000) { iniCheckTick = Environment.TickCount; CheckIniChange(); }      // (1.0.4 options)
                    if (!Enabled) { holdFrom = 0; keyWas = false; break; }
                    bool held = SwitchHeld() && !PickerBlocked();
                    if (held && !keyWas) holdFrom = real;
                    if (held && holdFrom > 0 && real - holdFrom >= HoldSeconds) { OpenPicker(real); }
                    keyWas = held;
                    break;
                }
            case St.Picker:
                {
                    bool l = LeftHeld(), r = RightHeld();
                    if (l && !leftWas) pick = (pick + 2) % 3;
                    if (r && !rightWas) pick = (pick + 1) % 3;
                    leftWas = l; rightWas = r;
                    Function.Call("DISABLE_PLAYER_LOCKON", Player, true);
                    if (pickWeapon >= 0) { int w = CurWeapon(); if (w >= 0 && w != pickWeapon) { Function.Call("SET_CURRENT_CHAR_WEAPON", Player.Character, pickWeapon, true); Log("picker: weapon " + w + " back to " + pickWeapon); } }
                    if (!ScriptPicker) CS_Picker(1, pick, me);      // (with ScriptPicker the plugin draws nothing: its blurred world would cover the script's picker)
                    if (ScriptPicker) { try { DrawPicker(Math.Min(1f, (float)(real - stT) / 0.15f)); } catch (Exception ex) { Log("script picker: " + ex.Message); ScriptPicker = false; } }
                    // (the sky camera stays where it went up: a moving camera drags the overlay with it under Remix's upscaler)
                    bool enterGo = EnterHit();      // (1209) Enter chooses too (the plugin keeps it from the game's Alt+Enter)
                    if (enterGo || (!SwitchHeld() && real >= pickerTestUntil))
                    {
                        Function.Call("SET_TIME_SCALE", 1.0f);
                        if (pick == me) { CS_Picker(0, pick, me); CamOff(); st = St.Idle; keyWas = enterGo; if (enterGo) holdFrom = -1; break; }
                        string why = CannotSwitch(); string why2;
                        if (why == null && !EnsureSlot(pick, out why2)) why = why2;
                        if (why != null) { CS_Picker(0, pick, me); CamOff(); Say(why); st = St.Idle; keyWas = enterGo; if (enterGo) holdFrom = -1; break; }
                        StartSwitch(real);
                    }
                    break;
                }
            case St.Rise:      // asi: 0.3 s push into warm white, 0.4 s of it clearing on the top-down view (cut at once behind it)
                {
                    float t = (float)(real - stT);
                    if (!camCut && t >= 0.17f) { camCut = true; cutAt = real; cam = NewCam(); CamSet(cam, camTo, rotTo, fovTo); CamOn(cam); }      // at the white peak (its stall hides there)
                    // (the camera stays put: a moving one makes the path tracer smear the frame the still is taken from)
                    if (camCut && t >= 0.5f && CS_FxKind() == 0)      // the white has cleared: the asi keeps this view as the still that holds through the load; he is saved under it
                    {
                        string abort = StoryBlock();
                        if (abort != null) { Log("before save: " + abort); Recover(); Say(abort); break; }
                        CS_Fx(5); st = St.Whip; stT = real;
                        // behind the still the camera goes to where the new man's top-down will be: the new session's very first
                        // ray-traced frame is drawn from this camera and Remix can leave our picture out of it (x59-x66: one frame of
                        // the old city half unloaded) - from here it is the view the whip reveals, his area loaded
                        try { CamSet(cam, spot + new Vector3(0, 0, ArriveHeight), new Vector3(-89.5f, 0, spotH), ArriveFov); } catch { }
                        savedAsked = true; WritePending(pick); CS_Save(Slot[me]); Log("saving " + Who[me] + " to slot " + Slot[me]);
                    }
                    break;
                }
            case St.Whip:
                {
                    float t = (float)(real - stT);
                    int sr = savedAsked ? CS_SaveResult() : 0;
                    if (sr == 3 || (savedAsked && t > 12f && sr != 2)) { Log("save failed (" + sr + ")"); try { File.Delete(pendingPath); } catch { } CS_Fx(0); Recover(); Say("couldn't save " + Who[me] + " - switch cancelled"); break; }
                    if (sr == 2 && !loadAsked)      // saved: his load starts, the asi holds the sky view over it
                    {
                        // (1.0.4, Nexus 181030944) the folder just written to is the game's own profile: make sure the new man's
                        // slot is seeded THERE (with several profile folders the first check may have used another one)
                        string whyLoad = StoryBlock(); try { if (whyLoad == null) EnsureSlot(pick, out whyLoad); } catch (Exception ex) { whyLoad = ex.Message; }
                        if (whyLoad != null) { Log("before the load: " + whyLoad); try { File.Delete(pendingPath); } catch { } CS_Fx(0); Recover(); Say("couldn't switch to " + Who[pick] + ": " + whyLoad); break; }
                        loadAsked = true;
                        // (the asi also spawns him straight at the spot: the game streams that area during its own load)
                        if (RandomArrival) CS_LoadAt(Slot[pick], pick, havePrev ? prevPos.X : 0f, havePrev ? prevPos.Y : 0f, havePrev ? prevPos.Z : 0f, spot.X, spot.Y, spot.Z);
                        else CS_Load(Slot[pick], pick);      // (RandomArrival=0: he comes back where he was saved)
                        Log("loading " + Who[pick] + " (slot " + Slot[pick] + ", episode " + pick + ")" + (havePrev ? ", arriving straight at his spot" : ""));
                    }
                    if (loadAsked && CS_LoadResult() == 3) { Log("load failed (slot " + Slot[pick] + " in " + ProfileDir() + ")"); CS_Fx(0); Recover(); Say("couldn't load " + Who[pick] + "'s save - see scripts\\CharacterSwitch.log"); }      // (1.0.4)
                    break;      // the session restarts in his episode; this script ends with it
                }
            case St.Arrive: Arrive(real); break;
            case St.Dive: Dive(real); break;
        }
        PickerKeys(ScriptPicker && st == St.Picker);      // (1209b) Enter is the script picker's while it is up
        if (msg != null && now < msgUntil && st == St.Idle) Text(msg, 0.5f, 0.88f, 0.016f, 255, 255, 255, 255, true);
        if (driveHold && st == St.Idle && (DriveInput() || !Player.Character.isInVehicle())) { driveHold = false; Function.Call("CLEAR_CHAR_TASKS", Player.Character); if (actCar != null && actCar.Exists()) actCar.NoLongerNeeded(); }
        if (propUntil > 0 && st == St.Idle && real > propUntil) { propUntil = 0; try { Function.Call("CLEAR_CHAR_TASKS", Player.Character); } catch { } DropProp(); }
    }
    bool savedAsked, loadAsked, arrPlaced; double arrReadyAt; int arrStep;
    Vector3 spot, prevPos; float spotH; bool havePrev; int spotAct;

    string rideNext;
    static string AnimSet(Act a, int who)
    {
        switch (a)
        {
            case Act.Smoke: return who == 1 ? "amb@smoke_cig" : "amb@smoking_idles";
            case Act.LeanSmoke: return "amb@lean_smoke_idles";
            case Act.LeanPhone: return "amb@lean_phone_idles";
            case Act.Hang: return "amb@hang_str_idls";
            case Act.Beer: return "amb@drink_bottle";
        }
        return null;
    }
    // the plugin is not running: holding the switch button says why, instead of nothing happening
    string asiWhy = "Character Switch: CharacterSwitch.asi is not loaded."; double hintAt = -99;
    void NoPluginHint(double real)
    {
        ReadPad();
        if (!SwitchHeld() || real < hintAt) return;
        hintAt = real + 8.0; Log("switch held, plugin not running: " + asiWhy);
        try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", asiWhy, 7000, 1); } catch { }
    }
    void Say(string s)
    {
        Log("msg: " + s);
        // (2026-12-02, 1.0.4) with VI HUD running: its GTA 6 help box (top left) for 3 s instead of the plain centred line
        try
        {
            AppDomain d = AppDomain.CurrentDomain; object al = d.GetData("VIHud.Alive");
            if (al is int && Math.Abs(unchecked(Environment.TickCount - (int)al)) < 2000 && s.Length > 0)
            { string q = d.GetData("VI.HelpQ") as string; d.SetData("VI.HelpQ", (q ?? "") + "3||" + (char.ToUpperInvariant(s[0]) + s.Substring(1)).Replace("\n", " ") + "\n"); msg = null; return; }
        }
        catch { }
        msg = s; msgUntil = Game.GameTime / 1000.0 + 3.0;
    }

    void OpenPicker(double real)
    {
        st = St.Picker; stT = real; pick = me < 0 ? 0 : me; leftWas = rightWas = true; pickWeapon = CurWeapon();
        if (!ScriptPicker) CS_Picker(1, pick, me);      // the asi copies the world now (blurred behind the portraits)
        Function.Call("SET_TIME_SCALE", PickerSlowMo);
        // the top-down view goes up behind the (opaque) picker now: the camera cut's stall hides here, not in the rise
        try
        {
            Ped pp = Player.Character; Vector3 gp0, gr0; float gf0;
            if (!GameCam(out gp0, out gr0, out gf0)) gr0 = new Vector3(-10, 0, pp.Heading);
            camTo = pp.Position + new Vector3(0, 0, SkyHeight); rotTo = new Vector3(-89.5f, 0, gr0.Z); fovTo = 50f;
            if (cam == 0) { cam = NewCam(); CamSet(cam, camTo, rotTo, fovTo); CamOn(cam); }
            camCut = true; cutAt = real + 99999;
        }
        catch (Exception ex) { Log("picker cam: " + ex.Message); }
    }

    // release: his arrival spot + scene are chosen now (they go into his save data), this man is saved at once, the asi
    // pushes the view into the sky (the camera cuts to the top-down view behind its white)
    void StartSwitch(double real)
    {
        Ped p = Player.Character;
        float[] sp = Spots[pick]; int i = rng.Next(sp.Length / 4) * 4;
        spot = new Vector3(sp[i], sp[i + 1], sp[i + 2]); spotH = sp[i + 3];
        Act[] list = Acts[pick]; spotAct = (int)list[rng.Next(list.Length)];
        string fa = Path.Combine(dir, "CharacterSwitch.forceact");
        try { if (File.Exists(fa)) { spotAct = int.Parse(File.ReadAllText(fa).Trim()); File.Delete(fa); Log("scene forced: " + (Act)spotAct); } } catch { }
        rideNext = null; string pr = null;
        if ((Act)spotAct == Act.Drive) { string[] rl = Rides[pick]; rideNext = rl[rng.Next(rl.Length)]; }
        if ((Act)spotAct == Act.Beer) pr = "cspaperbag";
        string an = AnimSet((Act)spotAct, pick);
        try { CS_Preload(rideNext != null ? new Model(rideNext).Hash : 0, pr != null ? new Model(pr).Hash : 0, an ?? ""); } catch (Exception ex) { Log("preload: " + ex.Message); }
        // where the man he switches to was saved by us (the floats to find in his save data)
        havePrev = false;
        try
        {
            string pp = Path.Combine(dir, "CharacterSwitch." + Who[pick].ToLowerInvariant() + ".pos");
            if (File.Exists(pp)) { string[] b = File.ReadAllText(pp).Trim().Split(' '); prevPos = new Vector3(float.Parse(b[0], inv), float.Parse(b[1], inv), float.Parse(b[2], inv)); havePrev = true; }
        }
        catch { }
        Log("switch " + Who[me] + " -> " + Who[pick]);
        // what the last arrival left is let go before this session goes (x65: Luis still auto-driving the arrival car, owned
        // by this script, when the next switch tore the session down -> a crash in a CEntity destructor during the unload)
        try
        {
            if (driveHold) { driveHold = false; Function.Call("CLEAR_CHAR_TASKS", p); }
            if (actCar != null && actCar.Exists()) actCar.NoLongerNeeded();
            actCar = null; propUntil = 0; DropProp();
        }
        catch (Exception ex) { Log("release scene: " + ex.Message); }
        CS_Fx(2);
        Vector3 gp, gr; float gf;
        if (!GameCam(out gp, out gr, out gf)) { gr = new Vector3(-10, 0, p.Heading); }
        if (cam == 0) { camTo = p.Position + new Vector3(0, 0, SkyHeight); rotTo = new Vector3(-89.5f, 0, gr.Z); fovTo = 50f; camCut = false; }      // (no picker: cut at the white peak)
        else { camCut = true; cutAt = real; }      // up since the picker opened
        Player.CanControlCharacter = false;
        Function.Call("DISPLAY_HUD", false); Function.Call("DISPLAY_RADAR", false);
        savedAsked = false; loadAsked = false;
        st = St.Rise; stT = real;
    }

    // ------------------------------------------------------------------ arrival scenes (like GTA 6: he is somewhere in
    // his part of the city, in the middle of something). Places: random points in his districts (the game's own
    // info.zon boxes: Niko = Broker / Dukes / Bohan, Johnny = Alderney, Luis = Algonquin), snapped to a road node or the
    // pavement next to it. Clips: the game's own ambient sets (names found from their hashes in anim.img).
    static readonly float[][] Turf = {
        new float[] { 796f,776f,1260f,1015f, 267f,1342f,702f,1517f, 221f,1819f,781f,2207f, 1022f,1015f,1361f,1185f, 1361f,1015f,1452f,1115f, 596f,-5f,720f,102f, 660f,102f,720f,226f, 1444f,1512f,1644f,1887f, 1444f,1887f,1549f,1981f, 1484f,1467f,1602f,1512f, 720f,-20f,827f,34f, 954f,-13f,1120f,321f, 1180f,-472f,1282f,-365f, 1180f,-365f,1445f,-280f, 954f,-280f,1139f,-13f, 954f,-472f,1180f,-280f, 720f,-472f,954f,-232f, 720f,34f,827f,321f, 720f,-580f,1180f,-472f, 1180f,-580f,1282f,-472f, 720f,-232f,954f,-90f, 720f,321f,1051f,540f, 796f,656f,1206f,776f, 1260f,908f,1355f,1015f, 796f,540f,1260f,656f, 1355f,795f,1714f,1015f, 1355f,466f,1559f,795f, 1051f,321f,1355f,540f, 1355f,321f,1519f,466f, 650f,-441f,720f,-5f, 1519f,346f,1559f,466f, 1120f,-13f,1410f,321f, 1410f,274f,1519f,321f, 1714f,795f,1931f,1171f, 1139f,-280f,1519f,-13f, 1452f,1015f,1714f,1211f, 351f,1188f,702f,1342f, 1386f,1662f,1444f,1981f, 702f,1188f,863f,1517f, 863f,1198f,913f,1339f, 516f,1743f,781f,1819f, 781f,1743f,863f,2207f, 1206f,656f,1260f,776f, 1260f,540f,1355f,776f, 1264f,1662f,1386f,1848f, 827f,172f,875f,321f, 1282f,-580f,1445f,-365f, 1660f,346f,1874f,795f, 1180f,-280f,1393f,-226f, 1224f,-714f,1445f,-580f, 1224f,-924f,1496f,-714f, 1445f,-580f,1564f,-280f, 193f,1743f,516f,1819f, 193f,1517f,676f,1743f },
        new float[] { -1314f,374f,-855f,641f, -1454f,1148f,-738f,1418f, -1482f,882f,-746f,1148f, -1380f,641f,-746f,882f, -2024f,374f,-1314f,641f, -2024f,203f,-1384f,374f, -1384f,203f,-898f,374f, -2281f,-235f,-2024f,289f, -2281f,-840f,-933f,-235f, -1660f,882f,-1482f,1030f, -1082f,1955f,-850f,2020f, -1295f,-235f,-933f,203f, -2024f,-235f,-1295f,203f, -2024f,641f,-1380f,882f, -2024f,434f,-1428f,641f, -933f,-480f,-872f,-261f, -1648f,1030f,-1482f,1148f, -1601f,1148f,-1454f,1418f, -1563f,1418f,-711f,1955f },
        new float[] { -659f,-481f,-304f,-347f, -475f,-716f,-304f,-481f, -643f,609f,-382f,746f, -703f,907f,-382f,1191f, -382f,609f,-31f,1191f, -690f,1191f,-274f,1306f, -274f,1191f,153f,1407f, -606f,1407f,59f,1610f, -884f,-140f,-382f,148f, -796f,148f,-382f,362f, -643f,510f,-382f,609f, -31f,-140f,109f,148f, -31f,370f,267f,609f, -31f,148f,267f,370f, -483f,-222f,-31f,-140f, -255f,-322f,-76f,-222f, -691f,-347f,-483f,-140f, -483f,-347f,-255f,-222f, -255f,-347f,-76f,-322f, -304f,-603f,-76f,-347f, -76f,-505f,212f,-299f, -76f,-299f,212f,-222f, -31f,-222f,212f,-140f, 212f,-304f,394f,-140f, -304f,-774f,-76f,-603f, -76f,-581f,219f,-505f, -76f,-691f,269f,-581f, -76f,-774f,124f,-691f, -31f,907f,215f,1076f, -31f,609f,212f,907f, -31f,1076f,234f,1191f, 153f,1191f,224f,1298f, -510f,1610f,-166f,1871f, -166f,1610f,10f,1755f, -634f,1306f,-274f,1407f, -679f,746f,-382f,837f, -703f,837f,-382f,907f, -778f,439f,-382f,510f, -751f,362f,-382f,439f, -382f,-140f,-31f,148f, -166f,1755f,-46f,1811f, -579f,1610f,-510f,1817f, -774f,-286f,-691f,-140f, -382f,148f,-31f,609f },
    };
    static readonly string[][] Rides = {
        new string[] { "SULTAN", "FUTO", "ORACLE", "PRES", "BLISTA", "INTRUDER" },
        new string[] { "HEXER", "HEXER", "ANGEL", "DAEMON", "BOBBER", "SLAMVAN" },
        new string[] { "BUFFALO", "F620", "SUPERD", "COMET", "SCHAFTER2", "BULLET" } };
    enum Act { Drive, Walk, Phone, Smoke, LeanSmoke, LeanPhone, Hang, Beer }
    static readonly Act[][] Acts = {      // weighted: repeats = more likely
        new Act[] { Act.Drive, Act.Drive, Act.Drive, Act.Walk, Act.Walk, Act.Phone, Act.Phone, Act.LeanPhone, Act.Beer, Act.Hang },
        new Act[] { Act.Drive, Act.Drive, Act.Drive, Act.Drive, Act.Beer, Act.Beer, Act.Beer, Act.Walk, Act.Walk, Act.Hang },
        new Act[] { Act.Drive, Act.Drive, Act.Drive, Act.Phone, Act.Phone, Act.LeanPhone, Act.Walk, Act.Walk, Act.Beer, Act.Hang } };
    // (Smoke / LeanSmoke stay in the code but out of the pools: the game keeps no loose cigarette model to put in his hand)
    int forceAct = -1;      // test: "cs scene <n>" (0 Drive 1 Walk 2 Phone 3 Smoke 4 LeanSmoke 5 LeanPhone 6 Hang 7 Beer) for the next arrival
    int prop; int propFx; GTA.Object propObj;
    bool RandomArrival = true;
    bool Enabled = true; DateTime iniStamp; int iniCheckTick;      // (1.0.4 options) the in-game options menu writes the ini
    void CheckIniChange()
    {
        try
        {
            string p = Path.Combine(dir, "CharacterSwitch.ini"); if (Disk.Same(p, iniStamp) || !File.Exists(p)) return;
            DateTime t = File.GetLastWriteTimeUtc(p); if (t == iniStamp) return;
            try { File.ReadAllLines(p); } catch { return; }      // still being written: next check
            bool first = iniStamp == DateTime.MinValue; iniStamp = t; if (first) return;
            ReadIni(); Log("CharacterSwitch.ini changed: read again (enabled " + Enabled + ", random arrival " + RandomArrival + ", pad " + PadEnabled + ")");
        }
        catch (Exception ex) { Log("ini reload: " + ex.Message); }
    }
    readonly Random rng = new Random();
    Act act; Vehicle actCar; string actSet, actClip; bool actAnimOn;

    // real road points of his districts (x, y, z, driving heading), from the game's road graph (tools\spots.py)
    static readonly float[][] Spots = {
        new float[] { 1037.8f,314.6f,30.5f,112f, 1045.3f,762.2f,30.8f,270f, 1172.1f,-317.1f,37.5f,287f, 1191.7f,-492.2f,13.0f,268f, 1528.7f,-475.6f,32.3f,321f, 946.6f,685.0f,19.9f,180f, 1056.1f,229.2f,30.5f,146f, 1123.7f,88.9f,33.6f,270f, 1726.7f,449.7f,26.5f,113f, 912.0f,-214.4f,18.1f,180f, 1840.8f,908.2f,14.4f,25f, 780.5f,-362.3f,6.5f,270f, 840.1f,-466.2f,13.0f,255f, 612.9f,1783.3f,31.5f,90f, 1191.9f,-382.2f,20.6f,0f, 1116.7f,368.0f,28.8f,255f, 1321.3f,26.0f,31.5f,94f, 925.2f,-303.5f,17.2f,181f, 729.0f,1786.9f,38.4f,225f, 1465.7f,418.5f,17.7f,12f, 1382.7f,156.1f,26.5f,335f, 1278.1f,-667.3f,11.8f,265f, 774.3f,105.7f,5.2f,195f, 1283.4f,-466.1f,14.3f,270f, 1036.8f,12.4f,29.7f,360f, 840.0f,-244.5f,14.5f,270f, 799.5f,1885.6f,45.5f,44f, 1474.1f,-419.0f,18.0f,334f, 1623.2f,987.3f,23.2f,79f, 1110.0f,-568.4f,12.6f,270f, 1509.1f,776.4f,27.5f,270f, 1350.9f,1695.6f,15.6f,270f, 1208.6f,-211.2f,23.6f,272f, 946.6f,829.1f,19.3f,178f, 681.2f,1443.8f,13.7f,270f, 1227.6f,377.9f,21.0f,89f, 1728.4f,589.9f,28.2f,0f, 1189.3f,144.9f,31.9f,0f, 1285.4f,106.9f,37.2f,90f, 1128.6f,-226.4f,21.1f,0f, 1856.7f,988.5f,14.1f,177f, 1117.0f,-50.2f,35.3f,56f, 1315.7f,-137.6f,24.7f,2f, 1431.0f,489.6f,28.0f,231f, 758.9f,-452.9f,5.0f,169f, 590.9f,1453.5f,10.2f,269f, 1808.7f,708.1f,24.8f,89f, 1299.7f,465.5f,25.3f,0f, 1084.6f,-363.3f,15.9f,215f, 982.9f,762.2f,25.4f,270f, 1865.9f,783.2f,21.4f,1f, 1760.2f,889.0f,15.5f,306f, 1286.3f,-304.4f,22.0f,270f, 1918.4f,902.2f,17.5f,56f, 1069.4f,552.2f,25.2f,270f, 1093.6f,658.7f,37.6f,269f, 1183.3f,739.2f,35.2f,0f, 1291.2f,1816.4f,9.0f,360f, 1397.6f,282.6f,8.8f,300f, 1360.0f,-554.0f,13.3f,297f, 1335.7f,657.4f,37.7f,0f, 1406.7f,670.6f,33.8f,180f, 427.0f,1602.4f,15.3f,344f, 964.6f,894.2f,22.6f,360f, 1517.9f,600.6f,28.3f,356f, 833.1f,1780.9f,36.2f,314f, 601.6f,1654.4f,29.8f,270f, 352.9f,1677.0f,15.1f,99f, 1383.2f,34.9f,29.1f,270f, 1111.4f,882.5f,30.6f,360f, 877.7f,406.3f,10.4f,313f, 1321.7f,291.9f,26.7f,86f, 1792.1f,524.0f,27.7f,90f, 1407.0f,820.9f,24.9f,359f, 1305.7f,387.4f,21.5f,270f, 420.3f,1929.6f,22.4f,0f, 1436.7f,-46.2f,22.9f,326f, 1259.0f,815.2f,33.0f,0f, 1029.8f,627.3f,37.5f,89f, 1159.4f,624.2f,37.8f,270f, 1348.5f,106.6f,30.3f,334f, 1499.5f,-345.1f,13.4f,330f, 1371.7f,427.4f,22.9f,0f, 964.6f,558.3f,21.3f,0f, 750.5f,1490.8f,13.2f,181f, 622.7f,1579.9f,22.2f,275f, 785.9f,-277.2f,14.1f,255f, 1407.7f,-186.6f,19.9f,16f, 585.0f,1525.5f,16.7f,180f, 976.4f,961.3f,19.2f,313f, 999.5f,-309.2f,20.5f,180f, 967.7f,60.9f,28.5f,157f, 495.0f,1600.3f,19.1f,270f, 1412.5f,930.2f,13.0f,318f, 960.6f,345.9f,31.6f,334f, 428.0f,1494.2f,13.7f,28f, 794.5f,1311.3f,8.0f,281f, 1292.3f,-37.6f,27.5f,335f, 1573.3f,1029.6f,12.2f,264f, 990.1f,-551.1f,13.7f,1f, 912.0f,-539.2f,13.5f,0f, 1360.8f,1785.1f,8.3f,179f, 840.1f,667.4f,7.7f,256f, 1464.9f,1666.3f,14.1f,144f, 1258.3f,882.2f,30.6f,0f, 1308.3f,941.3f,15.4f,92f, 548.5f,1803.3f,31.4f,269f, 1728.4f,711.0f,24.8f,0f, 787.7f,-147.4f,4.8f,154f, 1297.4f,-559.6f,13.1f,102f, 1265.7f,752.7f,35.5f,232f, 819.1f,1500.0f,13.1f,88f, 1354.0f,-49.1f,23.6f,0f, 1690.8f,356.0f,21.1f,91f, 667.7f,1973.9f,32.7f,85f, 869.3f,-154.7f,5.1f,47f, 833.8f,-558.5f,12.8f,271f, 876.7f,475.3f,12.5f,279f, 581.7f,1365.4f,9.9f,305f, 1431.7f,-472.5f,29.3f,229f, 1406.8f,558.9f,30.1f,180f, 599.7f,1718.9f,32.4f,270f, 801.2f,249.1f,40.1f,270f, 791.7f,352.7f,6.7f,90f, 1867.1f,687.9f,26.0f,353f, 1254.0f,589.0f,37.5f,184f, 1281.8f,229.8f,33.7f,133f, 1351.7f,-815.7f,7.4f,90f, 990.1f,-399.4f,14.9f,180f, 856.3f,346.4f,5.0f,5f, 912.0f,-461.8f,14.6f,360f, 1242.3f,-133.0f,26.7f,271f, 967.2f,259.0f,46.4f,265f, 1161.9f,531.4f,27.8f,331f, 1172.8f,-135.2f,29.3f,352f, 1128.9f,153.6f,31.7f,162f, 1154.3f,16.9f,33.8f,90f, 987.3f,-167.9f,23.1f,17f, 1488.1f,328.7f,16.0f,97f, 1719.9f,949.8f,20.5f,259f, 557.0f,1275.7f,19.9f,359f, 474.7f,1971.6f,22.4f,272f, 1380.0f,-298.4f,19.4f,0f, 484.8f,1285.4f,1.6f,42f, 1469.7f,-272.1f,14.3f,224f, 1129.0f,945.3f,21.3f,102f, 1178.8f,860.0f,35.1f,243f, 1220.3f,242.1f,32.7f,304f, 1335.7f,525.4f,27.7f,180f, 1809.5f,586.3f,28.1f,0f, 729.9f,1295.3f,6.3f,289f, 1186.1f,-63.7f,31.2f,107f, 1151.8f,242.9f,38.7f,281f, 338.3f,1748.5f,15.4f,180f, 1341.8f,-723.5f,7.4f,90f, 1111.3f,802.8f,33.3f,360f, 1826.5f,1056.8f,9.0f,229f, 1084.6f,-271.0f,20.1f,270f, 1220.2f,16.9f,34.7f,90f, 1561.7f,932.0f,15.1f,302f },
        new float[] { -1964.9f,9.1f,27.2f,215f, -1637.1f,114.9f,11.4f,90f, -916.9f,1157.5f,17.0f,270f, -1162.2f,197.7f,3.4f,180f, -909.6f,1089.0f,19.7f,180f, -953.8f,1868.5f,21.6f,47f, -1627.4f,796.6f,28.7f,0f, -1916.8f,-32.9f,35.6f,36f, -1816.2f,435.5f,21.1f,146f, -1853.0f,283.9f,22.0f,89f, -1937.3f,122.3f,20.1f,56f, -993.6f,986.7f,21.1f,152f, -1318.1f,501.6f,11.5f,181f, -1104.7f,1245.7f,23.4f,179f, -985.1f,706.6f,3.0f,31f, -1519.1f,-511.9f,1.9f,357f, -1487.9f,90.1f,7.7f,0f, -1986.8f,215.6f,23.4f,160f, -2000.8f,105.1f,24.6f,185f, -1282.9f,256.8f,9.8f,348f, -1058.3f,1326.9f,23.5f,270f, -1199.4f,1619.7f,31.6f,359f, -1349.3f,250.5f,8.7f,268f, -2171.7f,-99.0f,5.7f,217f, -1222.3f,143.8f,3.2f,172f, -1498.5f,-29.6f,6.0f,286f, -1429.2f,-300.8f,50.2f,180f, -2005.9f,-198.1f,1.6f,181f, -1478.8f,495.3f,18.6f,0f, -1276.6f,437.3f,50.2f,0f, -1758.9f,399.6f,24.4f,150f, -1120.5f,779.2f,19.3f,90f, -1374.2f,981.7f,18.9f,0f, -1276.6f,358.6f,50.2f,0f, -986.2f,1245.8f,23.2f,90f, -1477.3f,569.6f,18.6f,350f, -1744.5f,-325.7f,4.8f,359f, -1506.7f,335.7f,16.6f,359f, -1240.1f,993.7f,18.6f,360f, -1402.6f,710.5f,18.7f,334f, -1504.7f,773.3f,24.0f,3f, -1289.6f,1378.4f,18.8f,0f, -2026.2f,-450.3f,3.4f,80f, -787.3f,1173.3f,18.3f,90f, -1433.0f,-38.6f,50.2f,192f, -1418.7f,199.1f,50.2f,156f, -1701.2f,282.3f,21.0f,242f, -1761.4f,-25.9f,7.7f,305f, -1614.6f,256.3f,14.5f,162f, -948.6f,789.3f,3.3f,91f, -1768.5f,-449.3f,50.2f,42f, -1403.0f,73.3f,6.2f,270f, -1483.4f,393.3f,18.5f,270f, -2155.9f,189.4f,12.0f,271f, -1038.6f,1414.9f,23.9f,270f, -1584.8f,690.6f,24.4f,270f, -952.1f,1300.8f,23.5f,83f, -1894.1f,52.3f,5.8f,187f, -1233.0f,1322.1f,20.7f,179f, -1743.3f,223.7f,19.1f,290f, -1796.9f,-275.3f,50.2f,12f, -1186.6f,1859.4f,5.5f,312f, -1273.9f,1252.0f,20.8f,309f, -1690.0f,16.6f,9.2f,286f, -1548.7f,999.8f,25.7f,0f, -1849.7f,-151.8f,50.1f,25f, -1767.6f,636.9f,26.3f,180f, -1482.7f,862.0f,18.5f,4f, -1039.4f,897.0f,22.0f,25f, -1672.3f,-70.6f,5.8f,8f, -1057.4f,725.2f,2.8f,255f, -1783.6f,103.6f,9.6f,285f, -896.8f,1470.3f,23.6f,270f, -1229.2f,25.3f,3.2f,179f, -1426.2f,832.7f,18.4f,182f, -1867.2f,-336.7f,2.1f,180f, -1659.2f,-475.1f,50.2f,96f, -1236.3f,1456.0f,19.8f,168f, -926.2f,1545.4f,23.6f,180f, -1129.4f,1326.9f,23.5f,270f, -1970.9f,-335.6f,2.1f,1f, -974.2f,1599.1f,22.9f,180f, -1393.3f,1693.3f,16.6f,360f, -1923.9f,294.2f,22.2f,318f, -1089.6f,1113.2f,12.7f,270f, -1332.6f,1163.5f,16.1f,270f, -2181.6f,42.2f,7.6f,358f, -1469.0f,1311.9f,10.0f,166f, -1275.0f,1607.5f,29.9f,180f, -1547.9f,1227.5f,11.7f,147f, -1576.6f,126.8f,11.7f,269f, -1548.7f,838.6f,18.6f,0f, -1281.0f,1723.6f,26.7f,0f, -1518.4f,-211.5f,6.0f,271f, -1149.8f,534.4f,3.4f,270f, -1235.0f,-441.4f,1.9f,196f, -2055.3f,-392.3f,3.4f,14f, -1060.2f,297.6f,3.4f,270f, -1025.8f,-314.6f,1.9f,270f, -1467.0f,1156.6f,29.7f,270f, -1603.5f,21.9f,9.1f,193f, -1362.7f,405.9f,13.6f,271f, -1379.2f,-5.0f,5.9f,237f, -1710.2f,120.3f,11.2f,358f, -1634.7f,335.5f,24.1f,270f, -1429.2f,-222.1f,50.2f,180f, -778.6f,1298.6f,7.8f,0f, -1397.8f,1331.7f,20.6f,60f, -1334.3f,110.5f,5.9f,312f, -1022.3f,1156.6f,22.9f,270f, -1135.3f,1390.3f,23.5f,0f, -1368.2f,1041.8f,18.9f,270f, -1282.3f,-226.6f,2.0f,2f, -1095.1f,477.7f,3.4f,262f, -2190.4f,-32.8f,5.8f,354f, -1549.9f,1146.9f,29.7f,120f, -1231.2f,1163.5f,17.9f,270f, -1981.7f,-109.1f,32.5f,271f, -994.7f,1774.4f,9.8f,305f, -903.4f,1239.8f,21.8f,0f, -1855.7f,378.9f,21.8f,143f, -1732.7f,760.9f,27.8f,144f, -1769.2f,545.2f,22.7f,174f, -1454.9f,940.3f,22.0f,179f, -1233.3f,826.6f,18.6f,4f, -1010.3f,1471.2f,23.5f,270f, -1548.0f,930.3f,25.7f,90f, -936.3f,1687.2f,22.1f,15f, -1190.7f,1513.2f,24.8f,270f, -1325.1f,620.9f,14.4f,146f, -2042.1f,-109.7f,22.5f,270f, -812.1f,908.2f,3.2f,269f, -1195.9f,1384.4f,21.2f,90f, -1430.7f,1553.8f,15.1f,164f, -1060.1f,550.2f,3.4f,358f, -1488.0f,1077.8f,22.4f,270f, -1883.6f,-83.7f,44.3f,30f, -1135.3f,1609.2f,33.7f,0f, -1616.6f,887.3f,29.7f,353f, -1296.3f,1050.7f,18.5f,269f, -1192.0f,736.1f,16.5f,341f, -1447.9f,668.0f,18.6f,150f, -1067.4f,1612.4f,33.1f,242f, -1858.1f,-566.0f,2.1f,1f, -1345.8f,-440.9f,1.9f,271f, -949.9f,1382.6f,23.9f,310f, -1316.3f,-92.5f,5.8f,181f, -1687.2f,589.3f,26.7f,256f, -1674.8f,-307.5f,1.9f,315f, -1744.5f,-243.3f,12.0f,0f, -1158.2f,878.2f,18.5f,181f, -1433.0f,131.9f,50.2f,168f, -1679.6f,518.0f,24.4f,243f, -1162.8f,-130.6f,3.2f,270f, -1584.7f,577.6f,24.5f,0f, -1052.1f,1210.0f,24.0f,269f, -1676.2f,671.8f,28.9f,90f, -1267.0f,673.4f,28.4f,170f, -1210.1f,489.2f,3.4f,179f, -1335.0f,1619.5f,26.8f,360f },
        new float[] { -459.7f,743.6f,9.0f,90f, -303.3f,533.7f,13.7f,271f, -556.5f,549.4f,5.7f,173f, -561.0f,1173.8f,18.1f,90f, -228.4f,361.2f,13.9f,192f, -453.6f,1350.8f,16.5f,270f, -155.6f,384.7f,13.7f,90f, -298.9f,261.3f,13.8f,90f, 259.7f,-145.6f,13.8f,90f, -151.0f,1544.5f,17.5f,270f, -519.5f,-132.9f,7.0f,180f, -354.4f,-161.4f,13.7f,250f, -501.1f,6.2f,6.9f,0f, 7.7f,814.3f,13.7f,180f, -128.9f,-742.3f,6.2f,0f, 123.4f,-197.7f,13.7f,272f, 123.5f,378.7f,14.0f,0f, -135.9f,138.1f,13.9f,270f, -351.7f,1413.4f,11.3f,360f, 149.4f,-364.3f,13.7f,178f, -131.7f,-670.6f,13.1f,180f, -255.8f,1647.4f,17.8f,270f, -564.2f,35.5f,3.7f,0f, -27.3f,1332.5f,19.1f,87f, -79.3f,-568.5f,13.8f,90f, -450.9f,362.1f,9.6f,0f, -202.3f,948.2f,9.9f,269f, 50.3f,-408.2f,13.8f,90f, -280.2f,-605.7f,3.8f,123f, -427.8f,-386.6f,4.0f,300f, 1.9f,-151.0f,13.6f,90f, 48.5f,1161.6f,13.8f,270f, 123.5f,831.1f,13.7f,91f, 43.5f,144.1f,13.8f,0f, -261.7f,1413.4f,19.5f,180f, -340.8f,-394.7f,4.0f,206f, -471.7f,855.6f,9.0f,90f, -640.2f,1246.4f,4.9f,174f, 105.9f,1126.5f,1.9f,272f, -475.4f,-227.8f,6.8f,292f, -621.3f,818.4f,5.6f,295f, -152.5f,-151.0f,13.8f,90f, -444.7f,1173.7f,12.0f,90f, 111.4f,1030.5f,19.6f,94f, -195.9f,-243.1f,13.5f,271f, -122.1f,-234.0f,11.7f,178f, -215.4f,-603.7f,4.0f,2f, -224.5f,-668.1f,3.9f,0f, -453.0f,1020.7f,9.0f,276f, -498.9f,479.2f,6.1f,91f, -75.5f,621.6f,13.8f,90f, 39.5f,951.6f,13.7f,360f, -354.7f,1571.2f,19.4f,127f, 33.4f,621.6f,13.7f,90f, -292.2f,-447.7f,4.0f,30f, -133.3f,1419.4f,19.5f,90f, -301.9f,-337.7f,8.4f,300f, -539.8f,363.8f,5.7f,0f, -295.1f,385.2f,13.7f,176f, -287.7f,1561.9f,19.3f,184f, 123.5f,659.0f,13.8f,180f, 43.5f,493.4f,13.6f,0f, 10.3f,1478.2f,8.3f,180f, -25.3f,138.1f,13.8f,270f, -376.7f,1774.4f,7.6f,288f, 87.2f,1293.7f,14.1f,15f, 123.5f,527.1f,13.7f,0f, -261.8f,1272.9f,23.7f,269f, -643.0f,956.3f,7.0f,0f, -261.4f,1506.9f,19.4f,270f, 21.5f,1263.6f,19.5f,90f, -37.3f,1173.6f,13.8f,90f, -643.5f,1053.8f,8.7f,348f, -429.7f,-164.3f,9.7f,267f, -547.5f,781.4f,7.3f,0f, 181.3f,1005.3f,13.8f,271f, 321.0f,-158.7f,8.0f,53f, -604.8f,1347.1f,16.2f,266f, -573.7f,939.0f,8.9f,293f, 173.4f,-675.3f,4.0f,120f, 214.8f,-234.4f,8.0f,181f, -578.3f,298.7f,5.6f,14f, -403.0f,-279.3f,10.4f,270f, 35.5f,420.7f,13.6f,180f, -12.2f,1646.7f,29.0f,118f, -610.2f,460.9f,20.5f,271f, -387.9f,30.2f,13.5f,91f, 190.7f,-150.2f,13.8f,98f, -422.1f,265.9f,10.3f,179f, -446.2f,75.3f,8.8f,179f, -194.7f,-50.6f,13.8f,270f, -5.1f,709.0f,13.7f,270f, -86.6f,1606.9f,29.0f,114f, 56.3f,-510.0f,13.8f,180f, 122.9f,924.4f,13.7f,268f, -160.6f,1168.7f,13.7f,0f, -46.3f,-42.3f,13.8f,340f, -141.4f,-493.3f,13.7f,360f, -440.8f,1742.1f,7.6f,302f, -203.7f,552.9f,13.8f,270f, 111.9f,-732.1f,4.0f,300f, -92.9f,318.5f,13.7f,179f, -351.7f,1317.2f,16.2f,360f, 280.8f,-233.9f,4.1f,178f, -205.9f,144.1f,13.8f,185f, -363.9f,375.5f,13.7f,91f, 48.6f,1090.2f,13.6f,180f, -453.7f,1429.2f,14.5f,89f, -231.2f,-436.5f,10.2f,120f, -584.2f,-136.3f,5.4f,2f, -212.9f,1703.1f,15.1f,254f, -381.7f,1497.2f,17.9f,270f, 178.4f,452.8f,7.6f,207f, -158.6f,621.6f,13.9f,90f, -188.5f,261.4f,13.8f,1f, -375.7f,1257.4f,22.1f,180f, -364.0f,459.6f,13.7f,90f, 46.5f,-646.4f,12.8f,1f, 35.5f,222.4f,13.7f,180f, -579.8f,1016.0f,8.8f,35f, -245.8f,-528.1f,4.0f,30f, -364.1f,943.3f,13.6f,269f, -549.7f,1425.4f,14.5f,0f, -575.0f,-293.5f,5.6f,310f, 35.5f,308.6f,13.5f,180f, 84.2f,-151.0f,13.6f,90f, 8.0f,-562.5f,13.7f,180f, -40.3f,-493.4f,13.8f,270f, -455.7f,201.4f,8.9f,180f, -33.8f,1012.0f,13.7f,180f, -605.4f,585.9f,3.7f,180f, -493.6f,1707.1f,7.5f,305f, -237.7f,1161.6f,13.8f,270f, -682.2f,343.3f,3.1f,91f, -576.5f,1238.3f,12.0f,0f, -64.6f,27.9f,13.8f,180f, -49.3f,1098.6f,13.8f,180f, -122.1f,-408.2f,13.7f,179f, -235.6f,-164.8f,13.5f,270f, -375.7f,1170.6f,13.8f,76f, -591.7f,1099.3f,8.9f,271f, -1.0f,1551.7f,9.5f,196f, 131.2f,-493.6f,13.7f,359f, -503.0f,1482.5f,17.9f,192f, -444.5f,543.6f,8.8f,179f, -49.2f,553.3f,13.6f,91f, -453.7f,1257.4f,18.7f,180f, -549.4f,612.3f,5.6f,89f, -58.3f,1263.4f,19.5f,90f, -261.7f,1347.4f,24.7f,180f, -455.5f,-41.3f,8.8f,270f, -519.3f,114.0f,6.8f,88f, -257.5f,-234.0f,13.6f,90f, -603.9f,226.9f,3.7f,268f, -303.7f,1161.6f,13.8f,270f, -536.2f,1648.2f,7.8f,349f, 223.9f,154.8f,12.9f,360f, -134.1f,-50.6f,13.8f,270f, 23.3f,-240.1f,13.8f,6f, 232.7f,343.5f,7.5f,357f },
    };
    bool RandomSpot(out Vector3 node, out float heading)
    {
        float[] sp = Spots[Clamp(me)];
        int i = rng.Next(sp.Length / 4) * 4;
        node = new Vector3(sp[i], sp[i + 1], sp[i + 2]); heading = sp[i + 3];
        Function.Call("REQUEST_COLLISION_AT_POSN", node.X, node.Y, node.Z);
        Function.Call("LOAD_SCENE", node.X, node.Y, node.Z);
        return true;
    }

    // the scene in two steps, nothing blocking: StartScene puts him at the spot (frozen) and asks for the area's
    // collision, his ride, the prop and the clip; FinishScene sets it all up once they are in (the dive waits for it)
    Vector3 sceneNode; float sceneHdg; bool sceneReady, sceneGround; double sceneAt; string rideName, propName;
    void StartScene(Ped p)
    {
        act = arr.act >= 0 ? (Act)arr.act : Acts[Clamp(me)][rng.Next(Acts[Clamp(me)].Length)];
        Vector3 node = arr.spot; float hdg = arr.spotH;
        if (!arr.haveSpot) { float[] sp = Spots[Clamp(me)]; int i = rng.Next(sp.Length / 4) * 4; node = new Vector3(sp[i], sp[i + 1], sp[i + 2]); hdg = sp[i + 3]; }
        sceneNode = node; sceneHdg = hdg; sceneReady = false; sceneGround = false; sceneAt = Environment.TickCount / 1000.0;
        float off = (p.Position - node).Length();
        Function.Call("REQUEST_COLLISION_AT_POSN", node.X, node.Y, node.Z);
        p.Position = node + new Vector3(0, 0, 1f); p.Heading = hdg;
        Function.Call("FREEZE_CHAR_POSITION", p, true);
        Log("placed at the spot (" + (int)off + " m from where the save put him), streaming in");
        rideName = null; propName = null; actSet = null; actClip = null; actAnimOn = false;
        if (act == Act.Drive)
        {
            string[] list = Rides[Clamp(me)];
            if (arr.ride != null && Function.Call<bool>("IS_MODEL_IN_CDIMAGE", new Model(arr.ride).Hash)) rideName = arr.ride;
            for (int t = 0; t < list.Length && rideName == null; t++) { string n = list[(rng.Next(list.Length) + t) % list.Length]; if (Function.Call<bool>("IS_MODEL_IN_CDIMAGE", new Model(n).Hash)) rideName = n; }
            if (rideName == null) act = Act.Walk;
            else { bool inMem = Function.Call<bool>("HAS_MODEL_LOADED", new Model(rideName).Hash); Function.Call("REQUEST_MODEL", new Model(rideName).Hash); Log("ride " + rideName + (inMem ? " already in memory" : " requested now")); }
        }
        switch (act)
        {
            case Act.Smoke: actSet = me == 1 ? "amb@smoke_cig" : "amb@smoking_idles"; actClip = "stand_smoke"; break;
            case Act.LeanSmoke: actSet = "amb@lean_smoke_idles"; actClip = "lean_stand"; break;
            case Act.LeanPhone: actSet = "amb@lean_phone_idles"; actClip = "lean_phone"; break;
            case Act.Hang: actSet = "amb@hang_str_idls"; actClip = rng.Next(2) == 0 ? "stand_idle_a" : "stand_idle_d"; break;
            case Act.Beer: actSet = "amb@drink_bottle"; actClip = "bottle_stand"; propName = "cspaperbag"; break;      // the bottle in a paper bag (DynamicScenarios' recipe)
        }
        if (actSet != null) Function.Call("REQUEST_ANIMS", actSet);
        if (propName != null) Function.Call("REQUEST_MODEL", new Model(propName).Hash);
    }
    // each frame until ready: true once the scene is set up (or after 4 s, whatever is in by then)
    bool FinishScene(Ped p)
    {
        if (sceneReady) return true;
        double el = Environment.TickCount / 1000.0 - sceneAt;
        if (!sceneGround)
        {
            Pointer gz = typeof(float);
            Function.Call("GET_GROUND_Z_FOR_3D_COORD", sceneNode.X, sceneNode.Y, sceneNode.Z + 4f, gz);
            float g = (float)gz;
            if (g != 0f && Math.Abs(g - sceneNode.Z) < 6f) sceneGround = true;
            else if (el < 4.0) { Function.Call("REQUEST_COLLISION_AT_POSN", sceneNode.X, sceneNode.Y, sceneNode.Z); return false; }
        }
        bool models = (rideName == null || Function.Call<bool>("HAS_MODEL_LOADED", new Model(rideName).Hash))
                   && (propName == null || Function.Call<bool>("HAS_MODEL_LOADED", new Model(propName).Hash));
        if (!models && el < 4.0) return false;
        Function.Call("FREEZE_CHAR_POSITION", p, false);
        Vector3 node = sceneNode; float hdg = sceneHdg;
        if (act == Act.Drive)      // the area is in now: snap the car onto the game's own nearest road node and its heading
        {
            Pointer nx = typeof(float), ny = typeof(float), nz = typeof(float), nh = typeof(float);
            Function.Call("GET_CLOSEST_CAR_NODE_WITH_HEADING", node.X, node.Y, node.Z, nx, ny, nz, nh);
            Vector3 rn = new Vector3((float)nx, (float)ny, (float)nz);
            if (rn != Vector3.Zero && (rn - node).Length() < 40f) { node = rn; hdg = (float)nh; }
            p.Position = node + new Vector3(0, 0, 3f);      // out of the car's way while it appears
            if (!SpawnRide(p, node, hdg)) act = Act.Walk;
        }
        if (act != Act.Drive)
        {
            Pointer sx = typeof(float), sy = typeof(float), sz = typeof(float);
            Vector3 side = node + new Vector3((float)Math.Cos(hdg * Math.PI / 180) * 7f, (float)Math.Sin(hdg * Math.PI / 180) * 7f, 0);
            bool ok = Function.Call<bool>("GET_SAFE_POSITION_FOR_CHAR", side.X, side.Y, side.Z + 1f, true, sx, sy, sz);
            Vector3 at = ok ? new Vector3((float)sx, (float)sy, (float)sz) : node;
            p.Position = at; p.Heading = hdg + (float)(rng.NextDouble() * 120 - 60);
        }
        if (act == Act.Walk) Function.Call("TASK_WANDER_STANDARD", p);
        else if (act == Act.Phone) Function.Call("TASK_USE_MOBILE_PHONE_TIMED", p, 9000);
        if (propName != null) HandProp(p, propName, 0.08f, 0.03f, -0.05f, 0f, 0f, 0f, false);
        sceneReady = true;
        Log("scene " + act + " at " + (int)node.X + "," + (int)node.Y + "," + (int)node.Z + " ready in " + (el * 1000).ToString("0", inv) + " ms (ground " + sceneGround + ")");
        return true;
    }
    void HandProp(Ped p, string model, float x, float y, float z, float rx, float ry, float rz, bool smoke)
    {
        try
        {
            int h = new Model(model).Hash;
            if (!Function.Call<bool>("HAS_MODEL_LOADED", h)) { Log("prop " + model + " not loaded in time"); return; }
            GTA.Object ob = World.CreateObject(new Model(model), p.Position + new Vector3(0f, 0f, -10f));
            if (ob == null || !ob.Exists()) { Log("prop " + model + " not created"); return; }
            propObj = ob; prop = 1;
            Function.Call("ATTACH_OBJECT_TO_PED", propObj, p, 1232, x, y, z, rx * (float)Math.PI / 180f, ry * (float)Math.PI / 180f, rz * (float)Math.PI / 180f, 0);
            Function.Call("SET_OBJECT_COLLISION", propObj, false);
            if (smoke) propFx = Function.Call<int>("START_PTFX_ON_OBJ", "ambient_cig_smoke", propObj, 0.04f, 0f, 0f, 0f, 0f, 0f, 1.0f);
            Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED", h);
            Log("prop " + model + " in his hand");
        }
        catch (Exception ex) { Log("prop " + model + ": " + ex.Message); }
    }
    void DropProp()
    {
        try { if (propFx != 0) Function.Call("STOP_PTFX", propFx); } catch { }
        try { if (propObj != null && propObj.Exists()) { Function.Call("DETACH_OBJECT", propObj, true); propObj.Delete(); } } catch { }
        propObj = null;
        prop = 0; propFx = 0;
    }
    void SceneTick(Ped p)       // starts the clip once its set is in memory
    {
        if (actSet == null || actAnimOn) return;
        if (!Function.Call<bool>("HAVE_ANIMS_LOADED", actSet)) { Function.Call("REQUEST_ANIMS", actSet); return; }
        try { Function.Call("TASK_PLAY_ANIM", p, actClip, actSet, 8.0f, 1, 0, 0, 0, -1); actAnimOn = true; }
        catch (Exception ex) { Log("anim " + actSet + "/" + actClip + ": " + ex.Message); actSet = null; }
    }
    bool SpawnRide(Ped p, Vector3 node, float hdg)
    {
        string[] list = rideName != null ? new string[] { rideName } : Rides[Clamp(me)];
        for (int t = 0; t < list.Length; t++)
        {
            string name = list[(rng.Next(list.Length) + t) % list.Length];
            Model m = new Model(name);
            if (!Function.Call<bool>("IS_MODEL_IN_CDIMAGE", m.Hash)) continue;
            Vehicle v = World.CreateVehicle(m, node + new Vector3(0, 0, 0.5f));
            if (v == null || !v.Exists()) continue;
            v.Heading = hdg; p.WarpIntoVehicle(v, VehicleSeat.Driver);
            Function.Call("SET_CAR_FORWARD_SPEED", v, 11f);
            Function.Call("TASK_CAR_DRIVE_WANDER", p, v, 13f, 2);
            actCar = v; Log("riding a " + name);
            return true;
        }
        return false;
    }
    double propUntil; bool driveHold;
    bool DriveInput()
    {
        if (GameInFront()) foreach (int k in new int[] { 0x57, 0x53, 0x41, 0x44, 0x20, 0x25, 0x26, 0x27, 0x28 }) if (Down(k)) return true;
        return padOk && (pad.lt > 30 || pad.rt > 30 || pad.lx > 9000 || pad.lx < -9000);
    }
    void SceneHandback(Ped p)       // control back: the car keeps rolling; a clip and its prop stay a few seconds
    {
        if (act == Act.Drive) driveHold = true;      // the car keeps going on its own until he touches the controls (as in GTA V)
        else if (act == Act.Walk || act == Act.Phone) Function.Call("CLEAR_CHAR_TASKS", p);
        else propUntil = Environment.TickCount / 1000.0 + 4.0;
        if (!driveHold && actCar != null && actCar.Exists()) actCar.NoLongerNeeded();
    }

    // new session (the asi still holds the sky cover): his scene is set up at the spot, the camera hangs in the sky over
    // him, then the asi tears the cover away into white and clears onto it (0.7 s), a beat, the dive (0.45 s to white),
    // cut to behind him with control back while the white clears (asi, 0.8 s)
    void Arrive(double real)
    {
        Ped p = Player.Character;
        if (p == null || !p.Exists()) return;
        if (!arrPlaced)
        {
            arrPlaced = true;
            Player.CanControlCharacter = false;
            Function.Call("DISPLAY_HUD", false); Function.Call("DISPLAY_RADAR", false);
            try { Function.Call("DO_SCREEN_FADE_IN", 0); } catch { }      // the game's own fade-in after a load: done at once (under the still)
            if (arr.hour >= 0)      // one world: the clock and the sky carry over (a few minutes later)
            {
                int m = arr.minute + 5 + rng.Next(20), h = (arr.hour + m / 60) % 24; m %= 60;
                Function.Call("SET_TIME_OF_DAY", h, m);
                if (arr.weather >= 0) { Function.Call("FORCE_WEATHER_NOW", arr.weather); weatherHeld = true; }
            }
            if (RandomArrival) StartScene(p); else sceneReady = true;
            Vector3 c = sceneReady ? p.Position : sceneNode;
            cam = NewCam(); rotTo = new Vector3(-89.5f, 0, arr.haveSpot ? arr.spotH : p.Heading);
            CamSet(cam, c + new Vector3(0, 0, ArriveHeight), rotTo, ArriveFov); CamOn(cam);      // up there already (under the still)
            try { CS_ArrivalStarted(); CS_FxRefresh(); } catch { }      // the still's texture sent again (the script start can leave it blank under Remix)
            arrStep = 0;
            Log("scene set up in " + ((real - stT) * 1000).ToString("0", inv) + " ms");
        }
        bool ready = FinishScene(p);
        SceneTick(p);
        // over him once his scene is set: ONE still camera spot (a moving camera, or one just put there, shows the path tracer's
        // half-settled picture: melted trees, speckles - x61), revealed only after it has had SettleSeconds to settle
        if (arrStep == 0) { if (!ready) return; arrStep = 1; tCam = real; camPos = p.Position + new Vector3(0, 0, ArriveHeight); CamSet(cam, camPos, rotTo, ArriveFov); return; }
        if (arrStep == 1) { if (real - tCam < SettleSeconds) return; CS_Fx(6); arrStep = 2; tBridge = real; Log("whip into " + Who[me]); return; }      // the still whips away into his top-down
        if (real - tBridge < 0.82) return;      // 0.67 s whip + clearing, a short beat
        CS_Fx(7); st = St.Dive; stT = real; diveFrom = camPos;      // the dive: the asi takes this top-down and falls into it
    }

    double tCam, tBridge; float ArriveHeight = 160f, ArriveFov = 44f, SettleSeconds = 0.6f; Vector3 camPos; bool camCut; double cutAt; Vector3 diveFrom;
    bool weatherHeld;
    void Dive(double real)
    {
        float t = (float)(real - stT);
        SceneTick(Player.Character);
        // the camera stays still until the cut: Remix's temporal upscaler moves the whole image along the camera's motion, our
        // dive picture with it (x67: a moving camera under the dive = ghosted, warped copies - his "weird zoom" since v5)
        if (t < 0.55f) return;
        // at the white peak: cut to the play camera behind him, he plays while the white clears
        try { Function.Call("SET_CAM_BEHIND_PED", Player.Character); } catch { }
        CamOff();
        Player.CanControlCharacter = true;
        Function.Call("DISPLAY_HUD", true); Function.Call("DISPLAY_RADAR", true);
        SceneHandback(Player.Character);
        if (weatherHeld) { Function.Call("RELEASE_WEATHER"); weatherHeld = false; }
        st = St.Idle; arr = null; keyWas = true;
        Log("arrived as " + Who[me]);
    }

    // test hook: lines in <game>\switch_cs.txt ("cs open <n>": picker on n for 2.5 s, "cs go <n>": switch to n)
    [DllImport("CharacterSwitch.asi", CallingConvention = CallingConvention.Cdecl)]
    static extern int CS_TakeTestLoad();
    bool testBridge;
    void CheckedTestLoad(int slot, int episode)
    {
        string why = (st != St.Idle || arr != null) ? "transition active" : CannotSwitch();
        if (slot < 0 || slot > 12 || episode < -1 || episode > 2) why = "invalid slot or episode";
        if (why != null) { Log("test: load refused: " + why); return; }
        Log("test: loading slot " + slot + " episode " + episode);
        CS_Load(slot, episode);
    }
    double nextTest;
    void TestHook()
    {
        double r = Environment.TickCount / 1000.0; if (r < nextTest) return; nextTest = r + 0.3;
        if (testBridge)
        {
            int req = CS_TakeTestLoad();
            if (req > 0) { CheckedTestLoad((req & 255) - 1, (req >> 8) - 1); return; }
        }
        string p = testPath; if (!Disk.There(p)) return;
        string all; try { all = File.ReadAllText(p); } catch { return; }
        if (all.IndexOf("cs ", StringComparison.Ordinal) < 0) return;
        string keep = "";
        foreach (string raw in all.Split('\n'))
        {
            string l = raw.Trim(); if (l.Length == 0) continue;
            if (!l.StartsWith("cs ")) { keep += l + "\r\n"; continue; }
            string[] a = l.Split(' ');
            Log("test: " + l);
            if (a[1] == "go" && a.Length > 2) { pick = int.Parse(a[2]); string why = CannotSwitch(); string w2; if (why == null && !EnsureSlot(pick, out w2)) why = w2; if (why != null) Say(why); else StartSwitch(r); }
            else if (a[1] == "scene" && a.Length > 2) { File.WriteAllText(Path.Combine(dir, "CharacterSwitch.forceact"), a[2]); Log("next arrival scene " + a[2]); }
            else if (a[1] == "save" && a.Length > 2) { CS_Save(int.Parse(a[2])); Log("test: saving to slot " + a[2]); }
            else if (a[1] == "load" && a.Length > 2) { int le = a.Length > 3 ? int.Parse(a[3]) : me; CheckedTestLoad(int.Parse(a[2]), le); }
            else if (a[1] == "open") { OpenPicker(r); if (a.Length > 2) pick = int.Parse(a[2]); pickerTestUntil = r + 2.5; }
        }
        try { File.WriteAllText(p, keep); } catch { }
    }
    double pickerTestUntil;
}
