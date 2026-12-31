// VI Radio for GTA IV (ScriptHookDotNet): GTA 6's radio strip. In a vehicle hold Q (keyboard) or D-pad left (controller):
// the world blurs, a strip of station tiles opens at the top of the screen with the station you are on in the middle.
// LB / RB, the right stick, the arrow keys or the mouse move along it; the station plays as soon as you stop on it, and
// the station, song and artist show under the strip. Let go to close.
// Studied from launch-day GTA 6 footage (gta6ref\focus\9X7fOIkvFaA.mp4, 8skCFJxQEQs.mp4): a top-centre strip of five
// square tiles, the selected one framed in white, < > either side, an L1 / R1 track under it, then the name, song, artist.
// In GTA IV's colours: the game's own logos (radio_hud*.wtd, baked into VI Minimap's atlas as black tiles), white and greys.
// Drawn by VIMinimap.asi (MM_UI slot 7 + MM_Backdrop); without it, the old wheel in the game's own drawing.
using System;
using System.Collections.Generic;
using System.IO;
using System.Diagnostics;
using System.Globalization;
using System.Text;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class VIRadio : Script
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
    // every station of the game in its own tuning order (RETUNE_RADIO_UP through all of them, test nf3, 2026-11-19), tuned
    // by the game's own name for it (RETUNE_RADIO_TO_STATION_NAME, test nf5); the index is the fallback. No "off" tile:
    // once a script tunes to OFF, no script call turns the radio back on (test nf8).
    static readonly string[] SKey = { "THE_VIBE", "LIBERTY_ROCK", "JAZZ_NATION", "BOBBY_KONDERS", "K109_THE_STUDIO", "SELFREALIZATION", "WKTT", "VCFM",
                                     "HARDCORE", "CLASSICAL_AMBIENT", "FUSION_FM", "BEAT_95", "RAMJAMFM", "DANCE_ROCK", "VLADIVOSTOK", "PLR",
                                     "SAN_JUAN_SOUNDS", "DANCE_MIX", "NY_CLASSICS", "AFRO_BEAT", "BABYLON", "INDEPENDENT" };
    // the atlas tiles (VI Minimap's ui.txt "rad_<name>", tools\radio_logos.py LOGO: same order)
    static readonly string[] Tile = { "thevibe", "lrr", "jnr", "massiveb", "k109", "selfactualizationfm", "wktt", "vicecityfm", "lchc", "thejourney", "fusion", "beat",
                                      "ramjamfm", "radiobroker", "vladivostok", "plr", "sanjuan", "electrochoc", "theclassics", "if99", "tuffgong", "independence" };
    // the old wheel's logos (pc\textures\radio_hud.wtd; the three episode stations are not in it: their name is written)
    static readonly string[] Logo = { "thevibe", "lrr", "jnr", "massiveb", "k109", "", "wktt", "", "lchc", "thejourney", "fusion", "beat", "",
                                      "radiobroker", "vladivostok", "plr", "sanjuan", "electrochoc", "theclassics", "if99", "tuffgong", "independence" };
    static readonly string[] Station = { "The Vibe 98.8", "Liberty Rock Radio 97.8", "Jazz Nation Radio 108.5", "Massive B Soundsystem 96.9", "K109 The Studio",
                                      "Self-Actualization FM", "WKTT", "Vice City FM", "LCHC", "The Journey", "Fusion FM", "The Beat 102.7", "RamJam FM",
                                      "Radio Broker", "Vladivostok FM", "Public Liberty Radio", "San Juan Sounds", "Electro-Choc", "The Classics 104.1",
                                      "IF99", "Tuff Gong Radio", "Independence FM" };
    static readonly string[] Short = { "", "", "", "", "", "SELF-ACTUALIZATION FM", "", "VICE CITY FM", "", "", "", "", "RAMJAM FM",
                                       "", "", "", "", "", "", "", "", "" };
    int Key = 0x51;              // Q
    int PadButton = 0x0004;      // XInput D-pad left
    float Hold = 0.2f, Slow = 0.25f, Size = 0.36f, Dwell = 0.35f;
    bool Wheel;                  // Style = wheel in VIRadio.ini: the old round wheel
    readonly Stopwatch sw = Stopwatch.StartNew();
    int txd = -1; bool texTried; int[] tex; int tRing;
    bool open; double downAt = -1; int sel = -1; float aimX, aimY; float aspect = 16f / 9f;
    readonly string log;

    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [StructLayout(LayoutKind.Sequential)] struct XPad { public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [StructLayout(LayoutKind.Sequential)] struct XState { public uint packet; public XPad pad; }
    [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetState(uint index, out XState st);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)] static extern void MM_UI(int slot, string cmds);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_Backdrop(float alpha);
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id; bool padBroken, stripOk = true;
    // the first connected controller in any XInput slot (only slot 0 was read: a pad in slot 2-4 did nothing); empty slots
    // are slow to ask, so they are scanned every 2 s
    int padSlot = -1; double padScanAt;
    bool PadRead(out XState st)
    {
        st = new XState(); double t = sw.Elapsed.TotalSeconds;
        if (padSlot >= 0) { if (XInputGetState((uint)padSlot, out st) == 0) return true; padSlot = -1; }
        if (t < padScanAt) return false;
        padScanAt = t + 2.0;
        for (uint i = 0; i < 4; i++) if (XInputGetState(i, out st) == 0) { padSlot = (int)i; return true; }
        return false;
    }

    public VIRadio()
    {
        log = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "scripts\\VIRadio.log");
        try { File.Delete(log); } catch { }
        LoadIni();
        Interval = 0;
        Tick += OnTick;
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }

    // (1210) "every feature one toggle away": Enabled = 0 in VIRadio.ini (OPTIONS > HUD "GTA 6 radio strip") leaves the radio to
    // the game; the ini is read again within 2 s of a write, like the other parts
    bool Enabled = true; DateTime iniStamp = DateTime.MinValue; double iniCheckAt;
    void IniWatch()
    {
        double t = sw.Elapsed.TotalSeconds; if (t < iniCheckAt) return; iniCheckAt = t + 2.0;
        string p = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "scripts\\VIRadio.ini");
        DateTime st; try { st = Disk.Same(p, iniStamp) ? iniStamp : File.Exists(p) ? File.GetLastWriteTimeUtc(p) : DateTime.MinValue; } catch { return; }
        if (st == iniStamp) return;
        bool was = Enabled; LoadIni(); Log("ini reloaded" + (was != Enabled ? (Enabled ? " - radio strip on" : " - radio strip off") : ""));
    }
    void LoadIni()
    {
        string p = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "scripts\\VIRadio.ini");
        if (!File.Exists(p)) return;
        try { iniStamp = File.GetLastWriteTimeUtc(p); } catch { }
        foreach (string raw in File.ReadAllLines(p))
        {
            string ln = raw; int c = ln.IndexOf(';'); if (c >= 0) ln = ln.Substring(0, c);
            int eq = ln.IndexOf('='); if (eq < 1) continue;
            string k = ln.Substring(0, eq).Trim().ToLowerInvariant(), v = ln.Substring(eq + 1).Trim();
            int iv; float f;
            if (k == "enabled") Enabled = !(v == "0" || v.ToLowerInvariant() == "false");
            if (k == "key" && v.StartsWith("0x") && int.TryParse(v.Substring(2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out iv)) Key = iv;
            if (k == "padbutton" && v.StartsWith("0x") && int.TryParse(v.Substring(2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out iv)) PadButton = iv;
            if (k == "slow" && float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) Slow = f;
            if (k == "size" && float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) Size = f;
            if (k == "dwell" && float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) Dwell = f;
            if (k == "style") Wheel = v.ToLowerInvariant() == "wheel";
            if (k == "force") Force = v == "1" || v.ToLowerInvariant() == "true";
        }
    }

    bool Fg() { try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid == myPid; } catch { return false; } }
    bool KeyDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

    ushort padButtons;
    bool Held(out short rx, out short ry)
    {
        rx = 0; ry = 0; padButtons = 0; bool fg = Fg(), down = fg && KeyDown(Key);
        if (!padBroken)
        {
            try { XState st; if (PadRead(out st)) { rx = st.pad.rx; ry = st.pad.ry; padButtons = st.pad.buttons; if ((st.pad.buttons & PadButton) != 0) down = true; } }
            catch { padBroken = true; }
        }
        return down;
    }

    // GTA 6 bundle 2026-11-25: the station logos (one script texture handle each, ~20+) were kept for good after the first
    // wheel; scripts share a small pool and iFruit's phone pages ran out (letters / avatars vanished). While "iFruit.Out" is
    // true they are released; the wheel loads them again next time.
    void ReleaseLogos()
    {
        if (tex != null) foreach (int t in tex) if (t > 0) { try { Function.Call("RELEASE_TEXTURE", t); } catch { } }
        if (tRing > 0) { try { Function.Call("RELEASE_TEXTURE", tRing); } catch { } }
        tex = null; tRing = 0; texTried = false;
    }
    // Every script has a thread of its own: handing it the turn and asking the same questions cost the game's thread 0.05 to 0.17 ms in every frame, also with
    // nothing to do. With nothing near it looks 32 times a second instead; the moment there is something it is back to every frame.
    int quietAt = 0;
    void Pace(bool busy) { int t = Environment.TickCount; if (busy) quietAt = t; int w = unchecked((uint)(t - quietAt)) < 1500u ? 0 : 31; if (Interval != w) Interval = w; }
    void OnTick(object sender, EventArgs e)
    {
        if (texTried) { bool po = false; try { object o = AppDomain.CurrentDomain.GetData("iFruit.Own"); po = o is bool && (bool)o; } catch { } if (po) { ReleaseLogos(); Log("phone out: logos released"); } }
        try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); }
        Pace(open || downAt >= 0 || stripA > 0f || qI < qCmd.Count || testHold);
    }

    // Simple Weapon and Radio Wheel (IV_Weapon_Wheel.asi) has its own radio wheel on the same Q / D-pad left: both opened
    // at once. With its radio wheel on, VI Radio steps aside (Force = 1 in VIRadio.ini keeps it).
    [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] static extern IntPtr GetModuleHandleA(string name);
    [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] static extern uint GetModuleFileNameA(IntPtr m, StringBuilder s, uint n);
    [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] static extern uint GetPrivateProfileStringA(string sec, string key, string def, StringBuilder s, uint n, string file);
    bool otherChecked, otherWheel, otherNoted, Force; int frames;
    void CheckOtherWheel()
    {
        otherChecked = true;
        try
        {
            IntPtr m = GetModuleHandleA("IV_Weapon_Wheel.asi"); if (m == IntPtr.Zero) return;
            StringBuilder sb = new StringBuilder(520); GetModuleFileNameA(m, sb, 520);
            string ini = Path.ChangeExtension(sb.ToString(), ".ini");
            StringBuilder v = new StringBuilder(32); GetPrivateProfileStringA("OPTIONS", "RADIO_WHEEL", "true", v, 32, ini);
            bool on = v.ToString().Trim().ToLowerInvariant() != "false";
            Log("IV_Weapon_Wheel.asi loaded, its radio wheel " + (on ? "on" : "off") + (on && !Force ? ": VI Radio steps aside" : ""));
            if (on && !Force) otherWheel = true;      // (said the first time the radio button is held in a vehicle)
        }
        catch (Exception ex) { Log("other wheel check: " + ex.Message); }
    }

    // The game ignores a retune while the previous one is still fading in, so a fast scroll used to drop picks and the
    // strip kept showing the station he chose while another one played (Nexus: "switching ... not always consistent with
    // what I'd been switching to on screen"). The pick is now held and re-asked every 0.45 s, alternating name / index,
    // until the game itself reports that station - six tries (about 3 s); after that it gives up and the strip follows
    // what is really playing instead of lying about it.
    int checkKey = -1; double checkAt; bool byIndex; int checkTries;
    void CheckTune()
    {
        if (checkKey < 0 || sw.Elapsed.TotalSeconds < checkAt) return;
        int k = checkKey;
        string now = ""; try { now = Function.Call<string>("GET_PLAYER_RADIO_STATION_NAME") ?? ""; } catch { }
        if (now == SKey[k]) { checkKey = -1; if (checkTries > 0) Log("tune landed on " + Station[k] + " after " + checkTries + " retries"); return; }
        if (checkTries >= 6)
        {
            checkKey = -1;
            int real = CurrentIndex();
            Log("tune gave up: asked for " + Station[k] + ", the game is on " + (real >= 0 ? Station[real] : "[" + now + "]") + (sel == k ? " - the strip follows the game" : ""));
            if (real >= 0 && sel == k) sel = real;
            return;
        }
        checkTries++;
        try
        {
            if (byIndex) Function.Call("RETUNE_RADIO_TO_STATION_NAME", SKey[k]); else Function.Call("RETUNE_RADIO_TO_STATION_INDEX", k);
            Log("tune retry " + checkTries + " (" + (byIndex ? "by name" : "by index") + "), the game is on [" + now + "]");
        }
        catch { }
        byIndex = !byIndex;
        checkAt = sw.Elapsed.TotalSeconds + 0.45;
    }

    int tuned = -1;      // the station this open strip last tuned
    void Tune(int k)
    {
        if (k < 0) return;
        // by name (right in every episode); with the radio off a name does not switch it on (test nf6): then by index first
        string cur = ""; try { cur = Function.Call<string>("GET_PLAYER_RADIO_STATION_NAME") ?? ""; } catch { }
        if (cur == SKey[k]) { tuned = k; return; }
        byIndex = cur.Length == 0;
        try
        {
            if (byIndex) Function.Call("RETUNE_RADIO_TO_STATION_INDEX", k); else Function.Call("RETUNE_RADIO_TO_STATION_NAME", SKey[k]);
            Log("tuned " + Station[k] + " (" + (byIndex ? "index " + k : SKey[k]) + ")"); checkKey = k; checkTries = 0; checkAt = sw.Elapsed.TotalSeconds + 0.45;
        }
        catch (Exception ex) { Log("tune: " + ex.Message); }
        tuned = k;
        try { AppDomain.CurrentDomain.SetData("VI.RadioPick", Station[k]); AppDomain.CurrentDomain.SetData("VI.RadioPickAt", Environment.TickCount); } catch { }      // VI Extras' card / the strip's song line
    }

    int CurrentIndex()
    {
        string cur = ""; try { cur = Function.Call<string>("GET_PLAYER_RADIO_STATION_NAME") ?? ""; } catch { }
        if (cur.StartsWith("RADIO_")) cur = cur.Substring(6);
        return Array.IndexOf(SKey, cur);
    }

    float stripA; double movedAt, openedAt; double lastStep; int stepDir; bool wheelBroken; float mouseAcc;
    // VI Minimap hides the map and VI Extras its radio card while this is set (from the moment the button goes down)
    void SetOpenFlag(bool on) { try { AppDomain.CurrentDomain.SetData("VI.RadioOpen", on); } catch { } }
    void Frame()
    {
        Ped me = Player.Character;
        IniWatch();
        if (!Enabled)
        {   // (1210) switched off: close what is open and give the radio back to the game
            if (open) Close(false); else if (downAt >= 0) SetOpenFlag(false);
            downAt = -1; checkKey = -1;
            return;
        }
        CheckTune();
        if (!otherChecked && ++frames > 90) CheckOtherWheel();
        if (otherWheel)
        {
            short ox, oy;
            if (!otherNoted && me != null && me.Exists() && me.isInVehicle() && Held(out ox, out oy))
            {
                otherNoted = true; Log("radio button held: the other wheel mod has it (notice shown)");
                try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", "VI Radio: Simple Weapon and Radio Wheel has its own radio wheel on Q, so VI Radio is off. Set RADIO_WHEEL=false in IV_Weapon_Wheel.ini, or Force = 1 in VIRadio.ini.", 9000, 1); } catch { }
            }
            return;
        }
        TestHook(me);
        if (qI < qCmd.Count) RunQueue(me);
        bool inCar = me != null && me.Exists() && me.isInVehicle();
        short rx, ry; bool down = Held(out rx, out ry) || testHold;
        double now = sw.Elapsed.TotalSeconds;
        if (!inCar) { if (open) Close(false); else if (downAt >= 0) SetOpenFlag(false); downAt = -1; }
        else if (down && downAt < 0) { downAt = now; SetOpenFlag(true); }      // the minimap starts hiding now, so the backdrop copy has none of it
        else if (!down) { if (open) Close(true); else if (downAt >= 0) SetOpenFlag(false); downAt = -1; }
        if (inCar && down && !open && now - downAt >= Hold)
        {
            open = true; aimX = aimY = 0; tuned = -1; stepDir = 0; mouseAcc = 0;
            sel = CurrentIndex(); if (sel < 0) sel = 0; tuned = sel; movedAt = now;
            try { Function.Call("SET_TIME_SCALE", Slow); } catch { }
            openedAt = now;
            Log("open on " + Station[sel]);
        }
        if (open) try { Function.Call("DISABLE_PLAYER_SPRINT", Player, true); } catch { }
        bool strip = !Wheel && stripOk;
        if (!strip) { if (open) DrawWheelFrame(rx, ry); return; }

        // ---- the strip
        float dt = 1f / 60f; try { dt = Math.Max(0.001f, Math.Min(0.1f, Game.LastFrameTime)); } catch { }
        if (open)
        {
            int dir = 0;
            bool l = (padButtons & 0x0100) != 0 || rx < -20000, r = (padButtons & 0x0200) != 0 || rx > 20000;      // LB / RB, the right stick
            if (Fg()) { if (KeyDown(0x25)) l = true; if (KeyDown(0x27)) r = true; }                               // arrow keys
            int want = l && !r ? -1 : r && !l ? 1 : 0;
            if (want != 0)      // one step on the press, then held: a repeat after 0.35 s, every 0.14 s
            {
                if (want != stepDir) { dir = want; lastStep = now + 0.35; }
                else if (now >= lastStep) { dir = want; lastStep = now + 0.14; }
            }
            stepDir = want;
            try { Pointer mx = typeof(int), my = typeof(int); Function.Call("GET_MOUSE_INPUT", mx, my); mouseAcc += (int)mx; } catch { }
            if (mouseAcc > 60) { dir = 1; mouseAcc = 0; } else if (mouseAcc < -60) { dir = -1; mouseAcc = 0; }
            if (!wheelBroken) { try { Pointer mw = typeof(int); Function.Call("GET_MOUSE_WHEEL", mw); int w = (int)mw; if (w > 0) dir = -1; else if (w < 0) dir = 1; } catch { wheelBroken = true; } }
            if (testStep != 0) { dir = Math.Sign(testStep); testStep -= dir; }      // the test hook's "step N": one tile a frame
            if (dir != 0) { sel = (sel + dir + SKey.Length) % SKey.Length; movedAt = now; }
            if (sel != tuned && now - movedAt >= Dwell) Tune(sel);      // GTA 6: the station plays as soon as you stop on it
        }
        stripA += ((open ? 1f : 0f) - stripA) * Math.Min(1f, dt * 14f);
        if (stripA < 0.01f) { stripA = 0f; return; }
        DrawStrip(stripA);
    }

    // ---- GTA 6's strip, drawn by VIMinimap.asi in 1280 x 720 units (x across scaled by the width: kx keeps squares square)
    readonly StringBuilder ui = new StringBuilder(2048);
    static string N(float f) { return f.ToString("0.##", CultureInfo.InvariantCulture); }
    void DrawStrip(float a)
    {
        try { System.Drawing.Size res = Game.Resolution; if (res.Height > 0) aspect = (float)res.Width / res.Height; } catch { }
        float kx = (16f / 9f) / aspect;                 // one height unit across, in 1280-wide units
        const float T = 72f, G = 10f, cy = 64f;         // tile size, gap, centre line (GTA 6 at 1080p: 108 px tiles, 15 px gaps, top 36 px)
        int n = SKey.Length;
        ui.Length = 0;
        // the five tiles, the selected one in the middle with a white frame
        for (int k = -2; k <= 2; k++)
        {
            int i = ((sel + k) % n + n) % n; float cx = 640f + k * (T + G) * kx;
            float al = a * (k == 0 ? 1f : 0.86f);
            if (k == 0) ui.Append("P ").Append(N(cx - (T / 2 + 2.5f) * kx)).Append(' ').Append(N(cy - T / 2 - 2.5f)).Append(' ').Append(N((T + 5f) * kx)).Append(' ').Append(N(T + 5f)).Append(" 245 245 247 ").Append(N(a)).Append(" 4\n");
            ui.Append("S ").Append(N(cx)).Append(' ').Append(N(cy)).Append(' ').Append(N(T)).Append(" 255 255 255 ").Append(N(al)).Append("|rad_").Append(Tile[i]).Append('\n');
        }
        // < > either side
        float ax = 2f * (T + G) + T / 2f + 16f;
        ui.Append("T ").Append(N(640f - ax * kx)).Append(' ').Append(N(cy)).Append(" 13 230 230 234 ").Append(N(a * 0.9f)).Append(" 1|<\n");
        ui.Append("T ").Append(N(640f + ax * kx)).Append(' ').Append(N(cy)).Append(" 13 230 230 234 ").Append(N(a * 0.9f)).Append(" 1|>\n");
        // the tab: RADIO beside a short line with a dot (GTA 6's VEHICLE / RADIO / ON DEMAND column; GTA IV has the radio only)
        float tx = 640f - (ax + 22f) * kx;
        ui.Append("P ").Append(N(tx)).Append(' ').Append(N(cy - 20f)).Append(' ').Append(N(1.2f * kx)).Append(" 40 190 190 196 ").Append(N(a * 0.7f)).Append(" 0\n");
        ui.Append("S ").Append(N(tx + 0.6f * kx)).Append(' ').Append(N(cy)).Append(" 7 245 245 247 ").Append(N(a)).Append("|disc\n");
        ui.Append("T ").Append(N(tx - 9f * kx)).Append(' ').Append(N(cy)).Append(" 11 245 245 247 ").Append(N(a)).Append(" 2|RADIO\n");
        // the position track: LB [-----o-----] RB (keyboard: < >)
        bool pad = padSlot >= 0 && !padBroken; float ty = cy + T / 2f + 22f, tw = 150f;
        string kl = pad ? "LB" : "<", kr = pad ? "RB" : ">";
        ui.Append("K ").Append(N(640f - (tw / 2f + 30f) * kx)).Append(' ').Append(N(ty)).Append(" 8|").Append(kl).Append('\n');
        ui.Append("K ").Append(N(640f + (tw / 2f + 12f) * kx)).Append(' ').Append(N(ty)).Append(" 8|").Append(kr).Append('\n');
        ui.Append("P ").Append(N(640f - tw / 2f * kx)).Append(' ').Append(N(ty - 1f)).Append(' ').Append(N(tw * kx)).Append(" 2 120 120 126 ").Append(N(a * 0.55f)).Append(" 1\n");
        float th = 14f, pos = n > 1 ? (float)sel / (n - 1) : 0f;
        ui.Append("P ").Append(N(640f + (-tw / 2f + pos * (tw - th)) * kx)).Append(' ').Append(N(ty - 2f)).Append(' ').Append(N(th * kx)).Append(" 4 245 245 247 ").Append(N(a)).Append(" 2\n");
        // the station, then the song and the artist when it is the one playing (VI Extras reads them)
        string song = "", art = "";
        try
        {
            string[] nowp = AppDomain.CurrentDomain.GetData("VI.RadioNow") as string[];
            if (nowp != null && nowp.Length >= 4 && nowp[0] == SKey[sel]) { song = nowp[2] ?? ""; art = nowp[3] ?? ""; }
        }
        catch { }
        float ny = ty + 26f;
        ui.Append("T 640 ").Append(N(ny)).Append(" 14 245 245 247 ").Append(N(a)).Append(" 1|").Append(Station[sel].ToUpperInvariant()).Append('\n');
        if (song.Length > 0) ui.Append("T 640 ").Append(N(ny + 20f)).Append(" 10 235 235 238 ").Append(N(a)).Append(" 1|").Append(song).Append('\n');
        if (art.Length > 0) ui.Append("T 640 ").Append(N(ny + 35f)).Append(" 9 180 182 190 ").Append(N(a)).Append(" 1|").Append(art).Append('\n');
        // the backdrop copy waits until the minimap has faded out (0.12 s after the strip opens, 0.32 s into the hold)
        try { if (!open || sw.Elapsed.TotalSeconds - openedAt >= 0.12) MM_Backdrop(a); MM_UI(7, ui.ToString()); }
        catch (Exception ex) { stripOk = false; Log("strip: VI Minimap not there (" + ex.Message + "): the old wheel"); }
    }

    // test hook (only when <game>\viradio_test.txt exists): "car" = spawn a car and get in, "open" = hold the radio button,
    // "step N" = move N tiles (+ right, - left), "release"
    bool testHold; int testStep, testDone; DateTime testStamp;
    int testLook;
    void TestHook(Ped me)
    {
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "viradio_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            string[] lines = File.ReadAllLines(p); if (lines.Length < testDone) testDone = 0;      // only the lines added since (the runner appends)
            for (int li = testDone; li < lines.Length; li++)
            {
                string raw = lines[li];
                string[] a = raw.Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue;
                if (a[0] == "car") Car(me);
                if (a[0] == "open") { testHold = true; if (a.Length > 1) testSel = int.Parse(a[1]); }
                if (a[0] == "step") testStep = int.Parse(a[1]);
                if (a[0] == "release") { testHold = false; testSel = -1; }
                if (a[0] == "seq") { qCmd.Clear(); for (int q = 1; q < a.Length; q++) qCmd.Add(a[q]); qI = 0; qAt = sw.Elapsed.TotalSeconds; Log("test: seq " + string.Join(" ", qCmd.ToArray())); }
                Log("test: " + raw.Trim());
            }
            testDone = lines.Length;
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
    int testSel = -1;
    // "seq car ~1 open ~2 step=6 ~1 release": one line drives the whole test, "~N" waits N seconds (a test file cannot be
    // appended to line by line through the runner, which only rewrites it)
    readonly List<string> qCmd = new List<string>(); int qI; double qAt;
    void Car(Ped me) { Vehicle v = World.CreateVehicle(new Model("admiral"), me.Position + me.Direction * 4f); if (v != null) me.WarpIntoVehicle(v, VehicleSeat.Driver); }
    void RunQueue(Ped me)
    {
        while (qI < qCmd.Count)
        {
            string c = qCmd[qI];
            if (c.Length > 1 && c[0] == '~') { qAt = sw.Elapsed.TotalSeconds + double.Parse(c.Substring(1), CultureInfo.InvariantCulture); qI++; return; }
            if (sw.Elapsed.TotalSeconds < qAt) return;
            qI++;
            if (c == "car") Car(me);
            else if (c == "open") testHold = true;
            else if (c == "release") { testHold = false; testSel = -1; }
            else if (c.StartsWith("step=")) testStep = int.Parse(c.Substring(5));
            Log("test seq: " + c);
        }
    }

    void Close(bool tune)
    {
        open = false;
        try { Function.Call("SET_TIME_SCALE", 1.0f); } catch { }
        try { Function.Call("DISABLE_PLAYER_SPRINT", Player, false); } catch { }      // blocked while open (left on, Niko could never sprint again)
        SetOpenFlag(false);
        if (tune && sel >= 0 && sel != tuned) Tune(sel);
        Log("closed on " + (sel >= 0 ? Station[sel] : "-"));
    }

    // ---- the old round wheel (Style = wheel, or without VI Minimap): aim at a logo, release to tune
    void DrawWheelFrame(short rx, short ry)
    {
        try { Pointer mx = typeof(int), my = typeof(int); Function.Call("GET_MOUSE_INPUT", mx, my); aimX += (int)mx * 0.01f; aimY += (int)my * 0.01f; } catch { }
        if (Math.Abs(rx) > 9000 || Math.Abs(ry) > 9000) { aimX = rx / 32767f; aimY = -ry / 32767f; }
        float len = (float)Math.Sqrt(aimX * aimX + aimY * aimY);
        if (len > 1f) { aimX /= len; aimY /= len; len = 1f; }
        int n = SKey.Length;
        if (testSel >= 0) { aimX = (float)Math.Sin(2 * Math.PI * testSel / n); aimY = -(float)Math.Cos(2 * Math.PI * testSel / n); len = 1f; }
        if (len > 0.35f)
        {
            double ang = Math.Atan2(aimX, -aimY); if (ang < 0) ang += 2 * Math.PI;
            sel = (int)Math.Round(ang / (2 * Math.PI) * n) % n;
        }
        tuned = -1;      // the wheel tunes on release only
        DrawWheel(n);
    }
    void DrawWheel(int n)
    {
        try { System.Drawing.Size res = Game.Resolution; if (res.Height > 0) aspect = (float)res.Width / res.Height; } catch { }
        if (!texTried)
        {
            texTried = true;
            try
            {
                txd = Function.Call<int>("LOAD_TXD", "radio_hud");
                tex = new int[n];
                for (int i = 0; i < n; i++) tex[i] = Logo[i].Length > 0 ? Function.Call<int>("GET_TEXTURE", txd, Logo[i] + "_col") : 0;      // (a missing name gives a white square)
                int vt = Function.Call<int>("LOAD_TXD", "vihud"); if (vt > 0) tRing = Function.Call<int>("GET_TEXTURE", vt, "vh_disc");
                Log("radio_hud txd " + txd + " first " + tex[0] + " ring " + tRing);
            }
            catch (Exception ex) { Log("tex: " + ex.Message); }
        }
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        Function.Call("DRAW_RECT", 0.5f, 0.5f, 1f, 1f, 0, 0, 0, 90);
        float fit = Math.Min(1f, 19f / n), R = Size * (n > 19 ? 1.1f : 1f), cx = 0.5f, cy = 0.5f;
        if (tRing > 0) Function.Call("DRAW_SPRITE", tRing, cx, cy, (R * 2f + 0.16f) / aspect, R * 2f + 0.16f, 0.0f, 8, 8, 10, 200);
        for (int i = 0; i < n; i++)
        {
            double a = 2 * Math.PI * i / n;
            float x = cx + (float)Math.Sin(a) * R / aspect, y = cy - (float)Math.Cos(a) * R;
            bool on = i == sel;
            float h = (on ? 0.085f : 0.062f) * (0.15f + 0.85f * fit), w = h * 2f / aspect;
            if (on && tRing > 0) Function.Call("DRAW_SPRITE", tRing, x, y, h * 1.9f / aspect, h * 1.9f, 0.0f, 255, 255, 255, 60);
            if (tex != null && tex[i] > 0) Function.Call("DRAW_SPRITE", tex[i], x, y, w, h, 0.0f, 255, 255, 255, on ? 255 : 170);
            else if (Short[i].Length > 0)
            {
                float sc = on ? 0.25f : 0.23f; int al = on ? 255 : 185;
                Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", 245, 245, 245, al);
                Function.Call("SET_TEXT_CENTRE", true); Function.Call("SET_TEXT_DROPSHADOW", true, 0, 0, 0, 255); Function.Call("SET_TEXT_WRAP", x - w * 0.45f, x + w * 0.45f);
                Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y - 0.018f, "STRING", Short[i]);
            }
        }
        string title = sel >= 0 ? Station[sel] : "RADIO";
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", 0.42f, 0.42f); Function.Call("SET_TEXT_COLOUR", 245, 245, 245, 255);
        Function.Call("SET_TEXT_CENTRE", true); Function.Call("SET_TEXT_DROPSHADOW", true, 0, 0, 0, 255); Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", cx, cy - 0.02f, "STRING", title);
    }
}
