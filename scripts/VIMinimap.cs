// VI Minimap for GTA IV (ScriptHookDotNet script): feeds VIMinimap.asi, which draws a GTA VI style minimap in GTA IV's
// colours - the ground seen at a slant, the buildings standing up in 3D, the GPS route under them, blips and the N riding
// the rounded frame, the whole map flooded red / blue while the police chase you.
// Files: scripts\VIMinimap.cs (+ VIMinimap.ini), VIMinimap.asi and the VIMinimap\ folder in the game folder.
// The plugin draws in the game's own radar slot (instead of the round radar) while this script feeds it, so it shows and
// hides exactly when the game's radar would; with the script off the game's radar is back.
using System;
using System.IO;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class VIMinimap : Script
{
    [StructLayout(LayoutKind.Sequential, Pack = 4)]
    struct MMFrame
    {
        public float x, y, z, camHeading, pedHeading, speed, air;
        public int flags;
        public float hour, health, armour, stamina, tx, ty, tz;
        public int targetKind, bars;
        public float zoomMul, r0, r1, r2, r3, r4, r5;
    }
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_Frame(ref MMFrame f);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_PauseWaypoint(out float x, out float y);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_SaveTrouble();
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_TestNewGame();
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_NativeNames();
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_Blips(float[] d, int n);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_Want(float r, float g, float b, float a);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_Search(float x, float y, int stars);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)] static extern void MM_Text(int slot, string t);
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("kernel32.dll")] static extern IntPtr GetModuleHandle(string n);
    [StructLayout(LayoutKind.Sequential)] struct XState { public uint packet; public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetStateRaw(uint index, out XState st);
    // "slot 0" = the first connected controller in any XInput slot: only slot 0 was read, so a pad that Windows, Steam Input
    // or DS4Windows put in slot 2-4 did nothing. Empty slots are slow to ask: they are scanned every 2 s.
    static int padSlotAny = -1, padScanTick;
    static uint XInputGetState(uint index, out XState st)
    {
        if (index != 0) return XInputGetStateRaw(index, out st);
        if (padSlotAny >= 0) { if (XInputGetStateRaw((uint)padSlotAny, out st) == 0) return 0; padSlotAny = -1; }
        st = new XState();
        if (padScanTick != 0 && unchecked(Environment.TickCount - padScanTick) < 2000) return 1167;
        padScanTick = Environment.TickCount; if (padScanTick == 0) padScanTick = 1;
        for (uint i = 0; i < 4; i++) if (XInputGetStateRaw(i, out st) == 0) { padSlotAny = (int)i; return 0; }
        return 1167;      // ERROR_DEVICE_NOT_CONNECTED
    }
    // the weapon wheel hides the minimap (Gunplay.ini WheelHidesMinimap, default 1): (1.2) Gunplay says when its wheel is on screen
    // (VI.WheelOpen, every frame it draws); an older Gunplay that never says: its wheel keys, read from Gunplay.ini
    int wheelKey = 0, wheelPad = 0; bool wheelRead, wheelSays;
    bool WheelOpen(bool inCar)
    {
        try { object ro = AppDomain.CurrentDomain.GetData("VI.RadioOpen"); if (ro is bool && (bool)ro) return true; } catch { }      // VI Radio's strip (GTA 6 blurs the map with the rest)
        try { object so = AppDomain.CurrentDomain.GetData("VI.ShopOpen"); if (so is int && Math.Abs(unchecked(Environment.TickCount - (int)so)) < 500) return true; } catch { }      // (2026-11-27) WAiNK's shop screen (GTA 6: no minimap in a shop)
        try { object wo = AppDomain.CurrentDomain.GetData("VI.WheelOpen"); if (wo is int) { wheelSays = true; int t = (int)wo; if (t != 0 && Math.Abs(unchecked(Environment.TickCount - t)) < 400) return true; } } catch { }
        if (wheelSays) return false;
        if (!wheelRead)
        {
            wheelRead = true;
            try
            {
                string gi = Path.Combine(gameDir, @"scripts\Gunplay.ini"); bool on = Part("Gunplay");
                if (on && File.Exists(gi)) foreach (string l in File.ReadAllLines(gi))
                {
                    string t = l.Split(';')[0].Replace(" ", ""); string tl = t.ToLowerInvariant();
                    if (tl == "wheel=0" || tl == "wheelhidesminimap=0") on = false;
                    if (tl.StartsWith("wheelkey=")) wheelKey = Convert.ToInt32(t.Substring(9), t.Substring(9).StartsWith("0x") ? 16 : 10);
                    if (tl.StartsWith("padwheel=")) wheelPad = Convert.ToInt32(t.Substring(9), t.Substring(9).StartsWith("0x") ? 16 : 10);
                }
                if (!on) { wheelKey = 0; wheelPad = 0; }
            }
            catch { wheelKey = 0; wheelPad = 0; }
        }
        if (wheelKey != 0 && (GetAsyncKeyState(wheelKey) & 0x8000) != 0 && Fg()) return true;
        if (wheelPad != 0 && !inCar) { try { XState st; if (XInputGetState(0, out st) == 0 && (st.buttons & wheelPad) != 0) return true; } catch { wheelPad = 0; } }
        return false;
    }
    [UnmanagedFunctionPointer(CallingConvention.ThisCall)] delegate uint HashFn(IntPtr self, string name);
    [UnmanagedFunctionPointer(CallingConvention.ThisCall)] delegate IntPtr TableFn(IntPtr self);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate void NativeFn(IntPtr ctx);

    // ------------------------------------------------------------------ settings (scripts\VIMinimap.ini)
    bool Enabled = true, OwnWanted = true, Route = true, MissionRoute = true, OnFoot = true;      // (g6live) GTA 6 shows the radar on foot
    int Bars = -1;                 // -1 = auto (off when Gunplay draws its own bars), 0 off, 1 on
    float Zoom = 1f; int ZoomKey = 0x5A;   // hold to see further (Z)
    int PadZoom = 0x0002;                  // (1209, Nexus "D-pad Down doesn't show the map") the same on a pad: D-pad Down (XInput mask, 0 = off)
    // (w1631, tests only) <game>\pad_test.txt "rx ry buttons [lx ly]" - the fake pad iFruit and VI Ryde read: its buttons count here too
    ushort padFake; double padFakeAt = -1;
    ushort PadFake() { if (now >= padFakeAt) { padFakeAt = now + 0.25; padFake = 0; try { string f = Path.Combine(gameDir, "pad_test.txt"); if (Disk.There(f)) { string[] v = File.ReadAllText(f).Trim().Split(new char[] { ' ' }, StringSplitOptions.RemoveEmptyEntries); if (v.Length > 2) padFake = ushort.Parse(v[2]); } } catch { } } return padFake; }
    double zoomDownAt = -1, peekUntil = -1;      // (2026-11-28) tap = peek
    double nextZone; string lastZone; int zoneErr; Dictionary<string, string> zoneLbl;      // (2026-11-29) area banner
    string zoneNow = "", vehNow = ""; double nextProf; int profErr;      // (p74) the NIKO page's rows
    string gameDir, logFile; bool test, dbg; readonly uint myPid = (uint)Process.GetCurrentProcess().Id;
    bool plugin = true, vihudTint; int frame; double now, last, nextBlips, nextScan, nextLog, nextClock; readonly Stopwatch sw = Stopwatch.StartNew();
    MMFrame mf;

    public VIMinimap()
    {
        gameDir = AppDomain.CurrentDomain.BaseDirectory;
        logFile = Path.Combine(gameDir, "scripts\\VIMinimap.log");
        try { if (File.Exists(logFile) && string.IsNullOrEmpty(Environment.GetEnvironmentVariable("NF_HEADLESS"))) File.Delete(logFile); } catch { }      // (a test run keeps it over its loads: Snow1550 lost its waypoint lines)
        LoadIni();
        test = File.Exists(Path.Combine(gameDir, "minimap_test.txt"));
        vihudTint = VIHudTints();
        Interval = 0;
        Tick += new EventHandler(OnTick);
        Log("started" + (test ? " (test file present)" : "") + "; VI HUD tints the map: " + vihudTint);
    }
    void Log(string s) { try { File.AppendAllText(logFile, DateTime.Now.ToString("HH:mm:ss.fff ") + s + "\r\n"); } catch { } }
    static string F(float v) { return v.ToString("0.0", CultureInfo.InvariantCulture); }

    DateTime iniStamp; double iniCheckAt;
    string iniFile;
    void IniWatch(string path)
    {
        if (now < iniCheckAt) return; iniCheckAt = now + 2.0;
        try { DateTime st = Disk.Same(path, iniStamp) ? iniStamp : File.Exists(path) ? File.GetLastWriteTimeUtc(path) : DateTime.MinValue; if (st != iniStamp) { bool first = iniStamp == DateTime.MinValue && st != DateTime.MinValue; iniStamp = st; if (!first) { LoadIni(); Log("ini reloaded"); } } } catch { }
    }
    void LoadIni()
    {
        string p = Path.Combine(gameDir, "scripts\\VIMinimap.ini"); if (!File.Exists(p)) return;
        foreach (string raw in File.ReadAllLines(p))
        {
            string l = raw; int c = l.IndexOf(';'); if (c >= 0) l = l.Substring(0, c);
            int e = l.IndexOf('='); if (e < 0) continue;
            string k = l.Substring(0, e).Trim().ToLowerInvariant(), v = l.Substring(e + 1).Trim(); float f; bool hasF = float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f);
            bool b = v == "1" || v.ToLowerInvariant() == "true";
            switch (k)
            {
                case "enabled": Enabled = b; break;
                case "route": Route = b; break;
                case "missionroute": MissionRoute = b; break;
                case "onfoot": OnFoot = b; break;
                case "wantedcolours": OwnWanted = b; break;
                case "bars": if (v.ToLowerInvariant() == "auto") Bars = -1; else Bars = b ? 1 : 0; break;
                case "zoom": if (hasF) Zoom = f; break;
                case "zoomkey": try { ZoomKey = Convert.ToInt32(v, v.StartsWith("0x") ? 16 : 10); } catch { } break;
                case "padzoom": try { PadZoom = Convert.ToInt32(v, v.StartsWith("0x") ? 16 : 10); } catch { } break;
                case "debug": dbg = b; break;
            }
        }
    }
    // (1209) a part of the package is installed: its script as source (scripts\X.cs) or built (scripts\X.net.dll, Project IV6 1.1+)
    bool Part(string n) { return File.Exists(Path.Combine(gameDir, "scripts\\" + n + ".cs")) || File.Exists(Path.Combine(gameDir, "scripts\\" + n + ".net.dll")); }
    // (1209) the GTA 6 phone is up: its D-pad moves through the phone, not the map
    static bool PhoneUp() { try { object o = AppDomain.CurrentDomain.GetData("iFruit.Own"); return o is bool && (bool)o; } catch { return false; } }
    // VI HUD (scripts\VIHud.cs) sends the wanted colouring itself when its RadarTint is on
    bool VIHudTints()
    {
        try
        {
            string cs = Path.Combine(gameDir, "scripts\\VIHud.cs");
            if (!File.Exists(cs)) { if (!File.Exists(Path.Combine(gameDir, "scripts\\VIHud.net.dll"))) return false; }      // (1209) Project IV6 ships its scripts built: its VI HUD sends the colouring
            else if (File.ReadAllText(cs).IndexOf("MM_Want", StringComparison.Ordinal) < 0) return false;
            string ini = Path.Combine(gameDir, "scripts\\VIHud.ini");
            if (File.Exists(ini)) foreach (string l in File.ReadAllLines(ini)) { string t = l.Split(';')[0].Replace(" ", "").ToLowerInvariant(); if (t == "radartint=0" || t == "enabled=0") return false; }
            return true;
        }
        catch { return false; }
    }
    bool GunplayBars()
    {
        try
        {
            if (!Part("Gunplay")) return false;
            string ini = Path.Combine(gameDir, "scripts\\Gunplay.ini");
            if (File.Exists(ini)) foreach (string l in File.ReadAllLines(ini)) { string t = l.Split(';')[0].Replace(" ", "").ToLowerInvariant(); if (t == "bars=0") return false; }
            return true;
        }
        catch { return false; }
    }

    // (r1202, Nexus caniscanem: "HUD text stretched and low res" until he moved the .asi next to GTAIV.exe) the plugin did not
    // load: say where it has to go instead of drawing the low-res fallback in silence
    double missAt;
    void MissingNotice()
    {
        bool inScripts = File.Exists(Path.Combine(gameDir, @"scripts\VIMinimap.asi"));
        // (the game cuts a literal string at about 100 characters - run t2 showed "... and install a")
        string msg = inScripts ? "VI HUD: VIMinimap.asi is in the scripts folder. Move it next to GTAIV.exe."
                               : "VI HUD: VIMinimap.asi did not load. Put it next to GTAIV.exe, with an ASI loader.";
        Log("told the player: " + msg);
        try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", msg, 15000, 1); } catch (Exception ex) { Log("notice: " + ex.Message); }
    }
    void OnTick(object sender, EventArgs e)
    {
        double t0 = sw.Elapsed.TotalMilliseconds;
        try { Frame(); }
        catch (Exception ex) { if (now > nextLog) { nextLog = now + 5; Log("tick: " + ex.GetType().Name + " " + ex.Message); } }
        if (missAt > 0 && now > missAt) { missAt = -1; MissingNotice(); }
        double ms = sw.Elapsed.TotalMilliseconds - t0; tAcc += ms; if (ms > tMax) tMax = ms;
        if (++tN == 600)
        {
            if (dbg) { string l = "script: avg " + (tAcc / 600).ToString("0.000", CultureInfo.InvariantCulture) + " ms, max " + tMax.ToString("0.00", CultureInfo.InvariantCulture) + " ms |"; for (int i = 0; i < 5; i++) { l += " " + SEC[i] + " " + secMax[i].ToString("0.00", CultureInfo.InvariantCulture); secMax[i] = 0; } Log(l); }
            tAcc = 0; tMax = 0; tN = 0;
        }
    }

    // Door probes run on the script thread. The renderer only receives the
    // currently usable thresholds, never calls a game native and cannot unlock a door.
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)]
    static extern void MM_Entrances(float[] markers,int count);
    struct Leaf
    {
        public int model,x,y,z;
        public Leaf(BinaryReader input, float dx, float dy, float dz) {
            model=input.ReadInt32();
            x=input.ReadInt32(); y=input.ReadInt32(); z=input.ReadInt32();
            if(model==0 || !(Math.Abs(BitConverter.ToSingle(BitConverter.GetBytes(x),0)-dx)<3 &&
                Math.Abs(BitConverter.ToSingle(BitConverter.GetBytes(y),0)-dy)<3 &&
                Math.Abs(BitConverter.ToSingle(BitConverter.GetBytes(z),0)-dz)<4))throw new InvalidDataException();
        }
    }
    sealed class Threshold {
        public int place;
        public float x,y,z,hw,ux,uy;
        public Leaf[] leaves;
        public int checkedAt;
        public bool usable;
        public Threshold(BinaryReader f) {
            place=f.ReadInt32(); x=f.ReadSingle(); y=f.ReadSingle(); z=f.ReadSingle();
            hw=f.ReadSingle(); ux=f.ReadSingle(); uy=f.ReadSingle();
            int n=f.ReadInt32();
            if(place<0 || place>=65536 || !(Math.Abs(x)<5000 && Math.Abs(y)<5000 && Math.Abs(z)<600 && hw>.25f && hw<3 &&
                Math.Abs(ux*ux+uy*uy-1)<.02f) || n<1 || n>2)throw new InvalidDataException();
            leaves=new Leaf[n];
            for(int j=0;j<n;j++)leaves[j]=new Leaf(f,x,y,z);
        }
    }
    Threshold[] entrances;
    float[] doorPins;
    int doorCursor,doorTick;
    bool doorOff;
    void LoadEntrances() {
        using (BinaryReader f=new BinaryReader(File.OpenRead(Path.Combine(gameDir,@"VIMinimap\entrances.bin")))) {
            if(f.ReadUInt32()!=0x31445649)throw new InvalidDataException();
            int n=f.ReadInt32();
            if(n<1 || n>4096)throw new InvalidDataException();
            entrances=new Threshold[n];
            for(int i=0;i<n;i++)entrances[i]=new Threshold(f);
            if(f.BaseStream.Position!=f.BaseStream.Length)throw new InvalidDataException();
            doorPins=new float[7*n];
        }
    }
    bool EntryOpen(Threshold d) {
        bool usable=false;
        foreach(Leaf l in d.leaves) {
            // A missing/streaming door can report unlocked. Match the panel too.
            // State 0 means unlocked, 1 locked, 2 is our untouched sentinel.
            int present=Raw("DOES_OBJECT_OF_TYPE_EXIST_AT_COORDS",5,l.x,l.y,l.z,0x3fa00000,l.model); // 1.25 m from hinge
            if(present==0)continue;
            Marshal.WriteInt32(Out(20),2);
            Marshal.WriteInt32(Out(21),0);
            Raw("GET_STATE_OF_CLOSEST_DOOR_OF_TYPE",6,l.model,l.x,l.y,l.z,P(20),P(21));
            int state=OutI(20);
            if(state==0)usable=true;
#if ENTRY_CHECK
            Log("entry " + d.place+" "+F(d.x)+" "+F(d.y)+" "+l.model.ToString("X8")+" nearest "+state+" present "+present+" angle "+F(OutF(21)));
#endif
        }
        return usable;
    }
    void CheckEntrances(float x,float y,float z) {
        if(doorOff)return;
        int tick=Environment.TickCount;
        if(doorTick!=0 && unchecked((uint)(tick-doorTick))<65)return;
        doorTick=tick;
        try {
            if(entrances==null)LoadEntrances();
            int n=entrances.Length,remaining=6;
            for(int j=0;j<n && remaining>0;j++) {
                if(doorCursor==n)doorCursor=0;
                Threshold d=entrances[doorCursor++];
                float dx=d.x-x,dy=d.y-y;
                if(dx*dx+dy*dy>115*115 || Math.Abs(z-1f-d.z)>5f) { d.usable=false;d.checkedAt=0;continue; }
                if(d.checkedAt!=0 && unchecked((uint)(tick-d.checkedAt))<240)continue;
                d.usable=EntryOpen(d);d.checkedAt=tick;remaining--;
            }
            int k=0;
            foreach(Threshold d in entrances) {
                if(!d.usable || unchecked((uint)(tick-d.checkedAt))>700)continue;
                float dx=d.x-x,dy=d.y-y;
                if(dx*dx+dy*dy>115*115 || Math.Abs(z-1f-d.z)>5f)continue;
                doorPins[k++]=d.place;doorPins[k++]=d.x;doorPins[k++]=d.y;doorPins[k++]=d.z;
                doorPins[k++]=d.hw;doorPins[k++]=d.ux;doorPins[k++]=d.uy;
            }
            MM_Entrances(doorPins,k/7);
        } catch(Exception ex) {
            doorOff=true;Log("Minimap door checks disabled: "+ex.Message);
        }
    }


    Pointer pF1 = typeof(float), pF2 = typeof(float), pF3 = typeof(float), pI1 = typeof(int), pI2 = typeof(int);
    int bars = -2; int nameCar; bool rawErr; int lastVeh; bool lastAir; double tAcc, tMax; int tN; readonly double[] secMax = new double[6]; static readonly string[] SEC = { "natives", "scan", "refresh", "want", "mm", "log" };
    double SecT() { return sw.Elapsed.TotalMilliseconds; }
    double tick0;
    void Frame()
    {
        IniWatch(iniFile ?? (iniFile = Path.Combine(gameDir, "scripts\\VIMinimap.ini")));
        now = sw.Elapsed.TotalSeconds; last = now; frame++; tick0 = SecT();
        if (test) TestHook();
        // MM_Frame also starts the shared renderer and feeds the pause map.
        // A stock radar still needs winter, the phone and options to draw.
        if (!plugin) return;
        if (bars == -2) bars = Bars >= 0 ? Bars : (GunplayBars() ? 0 : 1);
        int ped = 0; try { Raw("GET_PLAYER_CHAR", 2, R0("GET_PLAYER_ID"), P(0), 0, 0); ped = OutI(0); } catch (Exception ex) { if (!rawErr) { rawErr = true; Log("raw natives: " + ex.Message); } }
        bool show = ped != 0 && R1("DOES_CHAR_EXIST", ped) != 0;      // the game decides the rest (it draws its radar or not)
        mf.flags = 0;
        if (show)
        {
            Raw("GET_CHAR_COORDINATES", 4, ped, P(0), P(1), P(2)); Vector3 p = new Vector3(OutF(0), OutF(1), OutF(2)); mf.x = p.X; mf.y = p.Y; mf.z = p.Z;
            Raw("GET_CHAR_HEADING", 2, ped, P(0), 0, 0); mf.pedHeading = OutF(0);
            float camH; mf.camHeading = RawCamHeading(out camH) ? camH : mf.pedHeading;
            CheckEntrances(p.X,p.Y,p.Z);
            bool inCar = R1("IS_CHAR_IN_ANY_CAR", ped) != 0; int car = 0;
            if (inCar) { Raw("GET_CAR_CHAR_IS_USING", 2, ped, P(0), 0, 0); car = OutI(0); }
            myPed = ped; myCar = car;      // (1.2) RefreshBlips leaves out a blip on his own car / on him
            float spd = 0; if (car != 0) Raw("GET_CAR_SPEED", 2, car, P(0), 0, 0); else Raw("GET_CHAR_SPEED", 2, ped, P(0), 0, 0); spd = OutF(0);
            Vehicle v = null; Ped me = null;
            mf.speed = spd; mf.air = 0;
            mf.flags = (Enabled ? 1 : 0) | (inCar ? 2 : 0);
            // The camera can still be outside when the player crosses the threshold.
            // Only request the actual interior on foot and when the scene bit is clear.
            if (!inCar) {
                try {
                    if (R0("IS_INTERIOR_SCENE") != 0) mf.flags |= 256;
                    else {
                        Marshal.WriteInt32(Out(0), 0);
                        Raw("GET_INTERIOR_FROM_CHAR", 2, ped, P(0), 0, 0);
                        if (OutI(0) > 0) mf.flags |= 512;
                    }
                } catch { }
            }
            if (now >= nextZone)
            {   // (2026-11-29) GTA 6's place banner: the area's name when you cross into another one (not at load)
                nextZone = now + 0.5;
                try
                {
                    string zkey = ""; try { zkey = World.GetZoneName(p) ?? ""; } catch (Exception zex) { if (zoneErr++ < 2) Log("area: " + zex.Message); }      // (patch_g8b) SHDN's zone label
                    if (zoneLbl == null)
                    {   // common\data\info.zon: "ZHOVEB1, 0, x0, y0, z0, x1, y1, z1, 1, HOBEH" - the zone's text label is the last field
                        zoneLbl = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                        try { foreach (string zl in File.ReadAllLines(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"common\data\info.zon"))) { string[] zf = zl.Split(','); if (zf.Length >= 10) zoneLbl[zf[0].Trim()] = zf[9].Trim(); } } catch { }
                        Log("area: " + zoneLbl.Count + " zones");
                    }
                    { string lb; if (zkey.Length > 0 && zoneLbl.TryGetValue(zkey, out lb) && lb.Length > 0) zkey = lb; }      // sub-zones of one area share its label
                    if (!string.IsNullOrEmpty(zkey) && zkey != lastZone)
                    {
                        int sp = StrRaw("GET_STRING_FROM_TEXT_FILE", zkey); string zn = sp != 0 ? Marshal.PtrToStringAnsi((IntPtr)sp) : "";
                        if (string.IsNullOrEmpty(zn) || zn.IndexOf("NULL", StringComparison.Ordinal) >= 0) zn = zkey;
                        zoneNow = zn;      // (p74)
                        if (lastZone != null) { MM_Text(1, zn); Log("area: " + zkey + " = " + zn); } else Log("area at start: " + zkey + " = " + zn);
                        lastZone = zkey;
                    }
                }
                catch { }
            }
            mf.r0 = -1f; mf.r1 = 0f; mf.r2 = 0f; mf.r3 = 0f; mf.r4 = 99f;
            try
            {   // (2026-11-28) WAiNK's tracker joins GTA 6's status row over the map (VIWaink hands it to us while we run)
                AppDomain.CurrentDomain.SetData("VI.Minimap.Row", Environment.TickCount);
                string th = AppDomain.CurrentDomain.GetData("VI.Minimap.Tracker") as string;
                if (!string.IsNullOrEmpty(th)) { string[] ta = th.Split('|'); int tt, tg, tp; float tb;
                    if (ta.Length >= 4 && int.TryParse(ta[0], out tt) && tt > 0) { float.TryParse(ta[1], System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out tb); int.TryParse(ta[2], out tg); int.TryParse(ta[3], out tp);
                        mf.r2 = tt + (tg == 1 ? 10 : 0); mf.r3 = tb; mf.r4 = tp; } }
            }
            catch { }
            try { object fl = AppDomain.CurrentDomain.GetData("VIFuel.Level"); if (fl is float && (float)fl >= 0f) mf.r1 = 1f + (float)fl; } catch { }
            mf.r5 = 0f; try { object nz = AppDomain.CurrentDomain.GetData("VI.Drive.Nitro"); if (nz is float && (float)nz >= 0f) mf.r5 = 1f + (float)nz; } catch { }      // (1210) VI Drive's nitrous: 1 + bottle, + 10 while it burns
            if (car != 0)
            {
                try { Raw("GET_ENGINE_HEALTH", 1, car, 0, 0, 0); mf.r0 = Math.Max(0f, Math.Min(1f, BitConverter.ToSingle(BitConverter.GetBytes(Marshal.ReadInt32((IntPtr)(rc.ToInt32() + 0x100))), 0) / 1000f)); } catch { }
                if (car != nameCar) { nameCar = car; try { Raw("GET_CAR_MODEL", 2, car, P(12), 0, 0); int lbl = R1("GET_DISPLAY_NAME_FROM_VEHICLE_MODEL", OutI(12)); string key = lbl != 0 ? Marshal.PtrToStringAnsi((IntPtr)lbl) : ""; int str = key.Length > 0 ? StrRaw("GET_STRING_FROM_TEXT_FILE", key) : 0; string nm = str != 0 ? Marshal.PtrToStringAnsi((IntPtr)str) : key; MM_Text(0, nm ?? ""); vehNow = nm ?? ""; } catch (Exception ex) { Log("vehicle name: " + ex.Message); } }
                if (car != lastVeh) { lastVeh = car; lastAir = false; try { Raw("GET_CAR_MODEL", 2, car, P(0), 0, 0); int m = OutI(0); lastAir = R1("IS_THIS_MODEL_A_HELI", m) != 0 || R1("IS_THIS_MODEL_A_PLANE", m) != 0; } catch { } }
                bool air = lastAir;
                if (air) { mf.flags |= 4; try { Raw("GET_GROUND_Z_FOR_3D_COORD", 4, BitConverter.ToInt32(BitConverter.GetBytes(p.X), 0), BitConverter.ToInt32(BitConverter.GetBytes(p.Y), 0), BitConverter.ToInt32(BitConverter.GetBytes(p.Z), 0), P(0)); float gz = OutF(0); mf.air = Math.Max(0f, p.Z - (gz > -100f ? gz : p.Z)); } catch { } }
            }
            else if (spd > 5.2f) mf.flags |= 8;                          // sprinting: the stamina rings
            // (2026-11-28) GTA 6: on foot the map is away; a TAP of the key shows it for 6 s, HOLDING it zooms out as before
            bool zk = (GetAsyncKeyState(ZoomKey) & 0x8000) != 0 && Fg();
            if (!zk && PadZoom != 0 && !PhoneUp() && test && (PadFake() & PadZoom) != 0) zk = true;      // (w1631, tests only: P4 D-pad Down)
            if (!zk && PadZoom != 0 && !PhoneUp()) { try { XState st; if (XInputGetState(0, out st) == 0 && (st.buttons & PadZoom) != 0 && st.lt < 40) zk = true;      /* not while aiming: there D-pad Down antagonizes (VI Street) */ } catch { PadZoom = 0; } }
            if (zk) { if (zoomDownAt < 0) zoomDownAt = now; if (now - zoomDownAt > 0.35) mf.flags |= 32; }
            else { if (zoomDownAt >= 0 && now - zoomDownAt <= 0.35) peekUntil = now + 6.0; zoomDownAt = -1; }
            if (now >= nextClock) { nextClock = now + 0.5; Raw("GET_TIME_OF_DAY", 2, P(0), P(1), 0, 0); mf.hour = OutI(0) + OutI(1) / 60f; }
            { Raw("GET_CHAR_HEALTH", 2, ped, P(0), 0, 0); Raw("GET_CHAR_ARMOUR", 2, ped, P(1), 0, 0); mf.health = Math.Max(0f, Math.Min(1f, (OutI(0) - 100) / 100f)); mf.armour = Math.Max(0f, Math.Min(1f, OutI(1) / 100f)); }
            mf.stamina = -1;
            mf.bars = bars; mf.zoomMul = Zoom;
            double q0 = SecT(); secMax[0] = Math.Max(secMax[0], q0 - tick0);
            if (scanAt < 0 && now >= nextScan) { nextScan = now + 1.0; scanAt = 0; scanList.Clear(); shopScan.Clear(); shopSprite.Clear(); safeScan.Clear(); scanWp = 0; }
            if (scanAt >= 0) { ScanStep(p); secMax[1] = Math.Max(secMax[1], SecT() - q0); }
            else if (now >= nextBlips) { nextBlips = now + 0.1; RefreshBlips(p); secMax[2] = Math.Max(secMax[2], SecT() - q0); }
            if(true.Equals(AppDomain.CurrentDomain.GetData("VI.RaceActive"))) mf.flags |= 1024;
            mf.targetKind = Route ? targetKind : 0; mf.tx = target.X; mf.ty = target.Y; mf.tz = target.Z;
            // GTA VI shows the map in a vehicle, with a route or a waypoint, while wanted, and while the zoom key is held;
            // on foot otherwise it stays away (IV's round radar stays hidden too)
            int wl = 0; try { Raw("STORE_WANTED_LEVEL", 2, R0("GET_PLAYER_ID"), P(9), 0, 0); wl = OutI(9); } catch { }
            if (now >= nextProf) { nextProf = now + 1.0; try { SendProfile(car != 0, wl); } catch (Exception pex) { if (profErr++ < 2) Log("NIKO page: " + pex.Message); } }      // (p74)
            bool gameRoute = false; try { gameRoute = GameRouteActive(); } catch { }
            if ((OnFoot || inCar || targetKind > 0 || gameRoute || wl > 0 || (mf.flags & 32) != 0 || zk || now < peekUntil) && !WheelOpen(inCar)) mf.flags |= 128;
            if (testCalm) { try { Function.Call("SET_MAX_WANTED_LEVEL", 0); Function.Call("CLEAR_WANTED_LEVEL", Player); } catch { } }
            double q1 = SecT(); if (Enabled && OwnWanted && !vihudTint) OwnWantedTint(); secMax[3] = Math.Max(secMax[3], SecT() - q1);
            if (searchApi) { try { PoliceSearch(wl, p); } catch (EntryPointNotFoundException) { searchApi = false; Log("MM_Search missing (an older VIMinimap.asi): no police search on the pause map"); } catch { } }      // (p90)
        }
        double q2 = SecT();
        try { MM_Frame(ref mf); }
        catch (Exception ex) { plugin = false; Log("VIMinimap.asi not found (" + ex.Message + ") - the game's radar stays"); if (missAt == 0) missAt = now + 6; }      // (r1202: tell the player, once)
        SaveTrouble();
        ApplyPauseWaypoint();      // the pause map's marker, as the game's own waypoint blip
        try { WaypointCheck(); } catch (Exception ex) { wpOpen = false; Log("waypoint check failed: " + ex.Message); }
        // (p70b, w1519/w1520) ENTER on our map also reaches GTA IV's own hidden map page, which drops ITS waypoint at its own cursor -
        // on Niko - and, unpaused, says "You have reached your destination" and drops it again. (SET_MINIMAP_BLOCK_WAYPOINT is not a
        // GTA IV native.) For two seconds after our map set a destination, that help line is cleared
        if (now < helpGuardUntil)
        {
            try { if (Function.Call<bool>("IS_HELP_MESSAGE_BEING_DISPLAYED")) { Function.Call("CLEAR_HELP"); helpCleared++; if (helpCleared == 1) Log("pause waypoint: the game's own 'reached' help cleared"); } }
            catch (Exception ex) { helpGuardUntil = 0; Log("help guard failed: " + ex.Message); }
        }
        secMax[4] = Math.Max(secMax[4], SecT() - q2); double q3 = SecT();
        if (dbg && now > nextLog && now < 20) { nextLog = now + 2; Log("frame show " + show + " pos " + F(mf.x) + "," + F(mf.y) + " cam " + F(mf.camHeading) + " ped " + F(mf.pedHeading) + " spd " + F(mf.speed) + " hour " + F(mf.hour) + " target " + targetKind + " blips " + blipCount); }
    }

    // (2026-12-08) the pause map's marker has to be a real GTA IV waypoint, not a pink pin that dies with the menu: the
    // ASI queues a set/clear, this mirrors it as the game's own waypoint blip, so the GPS routes to it once the menu closes
    double helpGuardUntil = 0; int helpCleared = 0;
    double saveAskAt; bool saveApi = true;
    void SaveTrouble()
    {   // (1.5, Nexus 1196646) GTA IV only says "check your storage device": Windows' own reason, and what helps
        if (!saveApi || now < saveAskAt) return; saveAskAt = now + 0.5;
        int e; try { e = MM_SaveTrouble(); } catch { saveApi = false; return; }
        if (e == 0) return;
        string t = e == 5 ? "Windows blocks GTA IV from its save folder. Windows Security > Ransomware protection: allow GTAIV.exe" : e == 32 || e == 33 ? "Another program has the save file open (cloud or virus scanner). Close it and save again"
            : e == 112 || e == 39 ? "The drive with your Documents folder is full" : e == 2 || e == 3 ? "GTA IV cannot find its save folder in Documents\\Rockstar Games" : "Windows refused the save file (error " + e + ")";
        try { string q = AppDomain.CurrentDomain.GetData("VI.NoticeQ") as string; AppDomain.CurrentDomain.SetData("VI.NoticeQ", (q ?? "") + "Save failed|" + t + "\n"); } catch { }
        Log("save refused by Windows, error " + e);
    }
    int arrivedBlip;
    bool Arrived()
    {   // (1.5, Nexus TrangTi 23 Dec) a marker set on our map is a script's blip: GTA IV drops only its own on arrival, ours stood at 0 m for ever
        if (waypointBlip == 0 || waypointBlip == arrivedBlip || true.Equals(AppDomain.CurrentDomain.GetData("VI.RaceActive"))) return false;
        Vector3 w = BlipPos(waypointBlip); if (w.X == 0f && w.Y == 0f) return false;
        bool car = false; try { car = Player.Character.isInVehicle(); } catch { return false; }
        float r = car ? 25f : 12f, dx = w.X - mf.x, dy = w.Y - mf.y; return dx * dx + dy * dy < r * r;
    }
    float[] testWp;      // (test word "pausewp x y": the way our map sets a marker)
    static System.Threading.Timer testHeld;
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_CarBalance(int on);
    bool needStay; int needMark = -1; double needT, bustT; Vector3 bustPos; bool bustSeen, bustTwo;
    bool cornerOff; bool CornerSet() { try { Log("corner: models set again: " + MM_CarBalance(cornerOff ? 0 : 1)); } catch (Exception ex) { Log("corner: " + ex.Message); } return true; }
    string cornerModel; float cornerKmh, cornerRoll; double cornerT, cornerLog; bool cornerSped, cornerGo;      // (test word corner)
    // (ORDER 32) the marker's height decides which road GTA IV's GPS takes (it counts the height three times): see MarkerRoad in MapRoads.h
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_MarkerZ(float x, float y, float[] tried, int n, float[] o);
    static bool wpOld;      // (test word "wpold 1": the height from above, as up to 1.4)
    static float wpX, wpY; static float[] wpRoad = new float[5]; static List<float> wpTried = new List<float>();
    static bool wpOpen, wpLong, wpPhone; static double wpNext, wpSet; static float wpBest, wpBestZ;
    static float WaypointZ(float x, float y)
    {
        wpX = x; wpY = y; wpTried.Clear(); wpOpen = true; wpLong = wpPhone = false; wpBest = float.MaxValue; int r = -1; wpRoad = new float[5];
        try { r = MM_MarkerZ(x, y, null, 0, wpRoad); } catch { }
        if (r < 1) wpOpen = false;
        float z = wpRoad[0];
        if (wpOld || r < 0) try { z = World.GetGroundPosition(new Vector3(x, y, 1000f)).Z; } catch { }
        wpTried.Add(z); return z;
    }
    static Blip WaypointBlip(float x, float y, float z)
    {
        Blip nb = Blip.AddBlip(new Vector3(x, y, z)); nb.Icon = BlipIcon.Misc_Waypoint; nb.Display = BlipDisplay.ArrowAndMap; nb.RouteActive = true; return nb;
    }
    static float RouteF(IntPtr s, int o) { return BitConverter.ToSingle(BitConverter.GetBytes(Marshal.ReadInt32(s, o)), 0); }
    // where did the game's route to our marker really end? On another road or level than ours: the next height, three tries, the best stays.
    // Only a route whose own target is our marker is looked at; a mission's is not touched
    void WaypointCheck()
    {
        if (!wpOpen || now < wpNext) return; wpNext = now + 0.5;
        if (pauseWp == null && !wpPhone) { wpOpen = false; return; }
        IntPtr b = GetModuleHandle(null); if (b == IntPtr.Zero) { wpOpen = false; return; }
        for (int i = 0; i < 2; i++)
        {
            IntPtr s = (IntPtr)(b.ToInt32() + 0x11A32C0 - 0x400000 + i * 0xDB0); int st = Marshal.ReadInt32(s, 0xD64), n = Marshal.ReadInt32(s, 0xD60);
            if ((st != 2 && st != 3) || n < 2 || n > 214 || Math.Abs(RouteF(s, 0xD50) - wpX) + Math.Abs(RouteF(s, 0xD54) - wpY) > 2f) continue;
            if (n >= 200) { if (!wpLong) { wpLong = true; Log("waypoint check: " + F(wpX) + "," + F(wpY) + " the route has 200 points, GTA IV's most: its end is on the way, judged when nearer"); } wpNext = now + 3.0; return; }
            int e = 16 * (n - 1); float ex = RouteF(s, e), ey = RouteF(s, e + 4), ez = RouteF(s, e + 8);
            float d = (float)Math.Sqrt((ex - wpRoad[1]) * (ex - wpRoad[1]) + (ey - wpRoad[2]) * (ey - wpRoad[2])), h = Math.Abs(ez - wpRoad[0]), score = d + 3f * h, z = wpTried[wpTried.Count - 1];
            bool ok = d <= 60f && h <= 8f; if (score < wpBest) { wpBest = score; wpBestZ = z; }
            string line = (wpPhone ? "phone " : "") + "waypoint check: marker " + F(wpX) + "," + F(wpY) + " height " + F(z) + (wpOld ? " (old way)" : "") + " try " + wpTried.Count + " | our road " + F(wpRoad[1]) + "," + F(wpRoad[2]) + "," + F(wpRoad[0]) + " " + F(wpRoad[3]) + " m from it | route end " + F(ex) + "," + F(ey) + "," + F(ez) + " " + n + " points: " + F(d) + " m and " + F(h) + " m of height from our road";
            wpOpen = false;
            if (ok || wpOld || wpPhone) { Log(line + (ok ? " - right" : " - WRONG ROAD")); return; }
            float[] o = new float[5]; int r = 0; if (wpTried.Count < 3) try { r = MM_MarkerZ(wpX, wpY, wpTried.ToArray(), wpTried.Count, o); } catch { }
            float nz = r == 1 && o[3] <= wpRoad[3] + 60f ? o[0] : wpBestZ; bool more = r == 1 && o[3] <= wpRoad[3] + 60f;
            Log(line + (more ? " - next height " + F(nz) : " - kept " + F(nz)));
            if (!more && nz == z) return;
            Blip nb = null; try { nb = WaypointBlip(wpX, wpY, nz); } catch (Exception ex2) { Log("waypoint check failed: " + ex2.Message); return; }
            try { pauseWp.Delete(); } catch { } pauseWp = nb; arrivedBlip = 0;
            if (more) { wpTried.Add(nz); wpOpen = true; wpNext = now + 1.0; }
            return;
        }
        if (wpSet > 0 && now > wpSet + 20.0) { wpSet = 0; Log("waypoint check: " + F(wpX) + "," + F(wpY) + " no route after 20 s"); }
    }
    static Blip pauseWp;      // the blip this map made: held by reference, so clear finds it whatever type the API gave it
    void ApplyPauseWaypoint()
    {
        float wx, wy; int cmd;
        try { cmd = MM_PauseWaypoint(out wx, out wy); } catch { return; }
        if (cmd == 0 && testWp != null) { cmd = 2; wx = testWp[0]; wy = testWp[1]; testWp = null; }
        if (cmd == 0 && Arrived()) { cmd = 1; arrivedBlip = waypointBlip; waypointBlip = 0; Log("waypoint: he is there"); }
        if (cmd == 0) return;
        try
        {
            // the player's own waypoint is a game-owned blip (its Position is not settable, and after a load it may already be
            // somewhere else): put a script blip exactly where the map says, with the GPS route on it, and only then retire the
            // old markers - so a failure adding ours can never leave the player with no waypoint at all
            if (cmd == 1)
            {
                int gone = 0, kept = 0;
                wpOpen = false; if (pauseWp != null) { try { pauseWp.Delete(); gone++; } catch { kept++; } pauseWp = null; }
                foreach (BlipType t in new BlipType[] { BlipType.Coordinate, BlipType.Contact })
                {
                    Blip[] old = null; try { old = Blip.GetAllBlipsOfType(t); } catch { }
                    if (old == null) continue;
                    foreach (Blip b in old)
                    {
                        if (b == null) continue;
                        bool isWp = false; try { isWp = b.Icon == BlipIcon.Misc_Waypoint; } catch { }
                        if (!isWp) continue;
                        try { b.Delete(); gone++; } catch { kept++; }
                    }
                }
                Log("pause waypoint: cleared, removed " + gone + " refused " + kept);
                return;
            }
            float wz = WaypointZ(wx, wy);      // (ORDER 32) the height of the road it means, never the first thing under the sky
            Blip nb = WaypointBlip(wx, wy, wz); wpNext = now + 1.0; wpSet = now;
            if (pauseWp != null && pauseWp != nb) { try { pauseWp.Delete(); } catch { } }      // the old marker goes only after ours exists
            pauseWp = nb; arrivedBlip = 0;
            // (p70, w1518) the ENTER that sets the destination on our map also reaches GTA IV's own (hidden) map page, which drops its
            // waypoint at its own cursor - where Niko stands: unpaused, the game said "You have reached your destination". One waypoint:
            // ours. Every other waypoint marker goes
            int others = 0;
            foreach (BlipType t in new BlipType[] { BlipType.Coordinate, BlipType.Contact })
            {
                Blip[] old = null; try { old = Blip.GetAllBlipsOfType(t); } catch { }
                if (old == null) continue;
                foreach (Blip b in old)
                {
                    if (b == null || b == nb) continue;
                    bool isWp = false; try { isWp = b.Icon == BlipIcon.Misc_Waypoint; } catch { }
                    if (!isWp) continue;
                    try { Vector3 bp = b.Position, np = nb.Position; if (Math.Abs(bp.X - np.X) + Math.Abs(bp.Y - np.Y) < 1f) continue; } catch { }      // the same blip, wrapped twice
                    try { b.Delete(); others++; } catch { }
                }
            }
            if (others > 0) { helpGuardUntil = now + 2.0; helpCleared = 0; }      // (p72) only after the game's own marker: the asi keeps ENTER / pad A from GTA IV's hidden map now, and a guard for every destination cleared real help lines (w1527)
            Log("pause waypoint: set " + F(wx) + "," + F(wy) + " height " + F(wz) + (others > 0 ? ", the game's own marker removed (" + others + ")" : ""));
        }
        catch (Exception ex) { Log("pause waypoint failed: " + ex.Message); }
    }
    bool Fg() { try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid == myPid; } catch { return false; } }
    int CamHandle(string native) { Function.Call(native, pI1); return (int)pI1; }
    bool CamHeading(out float h)
    {
        h = 0;
        foreach (string n in new string[] { "GET_GAME_CAM", "GET_ROOT_CAM" })
        {
            try
            {
                int c = CamHandle(n); if (c == 0 || !Function.Call<bool>("DOES_CAM_EXIST", c)) continue;
                Function.Call("GET_CAM_ROT", c, pF1, pF2, pF3);
                h = (float)pF3; return true;
            }
            catch { }
        }
        return false;
    }
    // the game's own GPS route slots (VIMinimap reads them too): 0x11A32C0 + i * 0xDB0, state +0xD64 (2 / 3 = active)
    static bool GameRouteActive()
    {
        IntPtr b = GetModuleHandle(null); if (b == IntPtr.Zero) return false;
        for (int i = 0; i < 2; i++) { int st = Marshal.ReadInt32((IntPtr)(b.ToInt32() + 0x11A32C0 - 0x400000 + i * 0xDB0 + 0xD64)); if (st == 2 || st == 3) return true; }
        return false;
    }
    bool RawCamHeading(out float h)
    {
        h = 0;
        try
        {
            Raw("GET_GAME_CAM", 1, P(4), 0, 0, 0); int c = OutI(4);
            if (c == 0 || R1("DOES_CAM_EXIST", c) == 0) { Raw("GET_ROOT_CAM", 1, P(4), 0, 0, 0); c = OutI(4); if (c == 0 || R1("DOES_CAM_EXIST", c) == 0) return false; }
            Raw("GET_CAM_ROT", 4, c, P(5), P(6), P(7)); h = OutF(7); return true;
        }
        catch { return false; }
    }
    float GroundZ(Vector3 p) { try { Pointer z = typeof(float); Function.Call("GET_GROUND_Z_FOR_3D_COORD", p.X, p.Y, p.Z, z); float g = (float)z; return g > -100f ? g : p.Z; } catch { return p.Z; } }

    // ------------------------------------------------------------------ blips (every sprite the game has; positions
    // through GET_BLIP_COORDS' own handler - SHDN's vector wrapper fails on it)
    static readonly int[] PERSON = { 23, 25, 26, 27, 28, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 53, 55, 63, 64, 69, 74, 76, 80, 93 };
    // GTA IV blip colours (CHANGE_BLIP_COLOUR index -> hudColor.dat HD colours)
    static readonly int[] BLIPRGB = { 0x5FA9B4, 0xCE6464, 0x9FC9A6, 0x97C9CE, 0xE1E1E1, 0xCEA90D, 0xD5B2D8, 0xEAB87D, 0xE2B0D1, 0x787878, 0xE1E1E1 };
    int blipCount, targetKind, lastShops = -1; Vector3 target; readonly List<float> bd = new List<float>(); int colourLogs;
    class KB { public int h, sprite, rgb, kind; public bool edge, objective, pauseOnly; public int colour; }     // kind: 2 vehicle, 4 person
    // GTA VI's "quiet minimap": shop-type places left off the minimap (the pause map keeps them). IV sprites: 21 Burger Shot,
    // 22 Cluckin' Bell, 47 bar, 50 clothes, 57 restaurant, 59 gun shop, 75 spray shop, 91 car wash; GTAMEN00 UVS's 82 fuel,
    // 83 dealer, 84 inspection, 86 repair. Police: 68 chase, 73 heli (station 60 stays).
    static readonly int[] HIDDEN = { 21, 22, 47, 50, 57, 59, 75, 82, 83, 84, 86, 91, 68, 73 };
    static readonly int[] SHOPS = { 21, 22, 50, 57, 59, 75, 82, 83, 84, 86, 91 };
    readonly List<int> shopScan = new List<int>(), shopSprite = new List<int>();
    readonly List<int> safeScan = new List<int>();      // (1209b, Nexus P5 f) safehouse blips (sprite 29): VIRob stashes the robbery bag there ("VI.Safehouses")
    readonly List<KB> known = new List<KB>(); int waypointBlip;
    int scanAt = -1, scanWp; bool spriteOk = true; readonly Dictionary<int, bool> seenPair = new Dictionary<int, bool>(); readonly List<KB> scanList = new List<KB>();
    // (1207, Nexus 1187509) the episodes' own blips (TLAD / TBoGT mission and gang icons) are not all inside IV's 0..94
    // sprite list: the scan stopped at 95, so a DLC icon whose sprite sits above it was never seen and never drawn at all
    const int SCAN_TOP = 128; readonly List<int> highSprite = new List<int>();
    void ScanStep(Vector3 me)
    {
        int end = Math.Min(SCAN_TOP, scanAt + 24);
        for (int sp = scanAt; sp < end; sp++)
        {
            if (sp == 6 || sp == 7) continue;
            int b = 0; try { b = R1("GET_FIRST_BLIP_INFO_ID", sp); } catch { continue; }
            for (int guard = 0; guard < 60 && b != 0; guard++)
            {
                if (R1("DOES_BLIP_EXIST", b) == 0) break;
                int real = sp; if (spriteOk) { try { real = R1("GET_BLIP_SPRITE", b); } catch { spriteOk = false; } }
                int col = 0; try { Raw("GET_BLIP_COLOUR", 2, b, P(8), 0, 0); col = OutI(8); } catch { }
                int btype = 0; try { btype = R1("GET_BLIP_INFO_ID_TYPE", b); } catch { }
                if (dbg && real > 95 && !highSprite.Contains(real)) { highSprite.Add(real); Log("blip above IV's sprite list: list " + sp + " sprite " + real + " colour " + col + " type " + btype + " at " + F(BlipPos(b).X) + " " + F(BlipPos(b).Y)); }      // (1207)
                // (1.5, Nexus 1199863) Vlad's third job sends him to the car wash with the car wash's own icon (91) in the yellow of a goal:
                // kept off the map as a shop it had neither a mark nor a way. A yellow shop icon is where the mission wants him
                bool goal = col == 5 && (real == 47 || Array.IndexOf(SHOPS, real) >= 0);
                bool skip = !goal && Array.IndexOf(HIDDEN, real) >= 0 && !WainkShop(b);      // (WAiNK's car shops stay on the minimap)
                if (Array.IndexOf(SHOPS, real) >= 0) { shopScan.Add(b); shopSprite.Add(real); }
                if (real == 29 && safeScan.Count < 16) safeScan.Add(b);
                if (!skip && (btype == 1 || btype == 2)) skip = IsPolice(b, btype);
                if (dbg && real <= 8 && !copSeen.ContainsKey(b) && copSeen.Count < 300) { copSeen[b] = true; Log("blip " + b + ": sprite " + real + " colour " + col + " type " + btype + " skip " + skip + " | " + CopInfo(b, btype)); }      // (cop dots)
                if (dbg && !seenPair.ContainsKey(real * 1000 + col) && seenPair.Count < 200) { seenPair[real * 1000 + col] = true; Log("blip pair: list " + sp + " sprite " + real + " colour " + col); }
                // (p60, 2026-12-09) shops, food and bars stay off the minimap, but the pause map shows them, as GTA VI's map does
                bool pauseOnly = skip && (Array.IndexOf(SHOPS, real) >= 0 || real == 47);
                if (sp == 8) scanWp = b;
                else if (!skip || pauseOnly)
                {
                    KB k = new KB(); k.h = b; k.sprite = real; k.colour = col; k.rgb = HudRgb(col); k.pauseOnly = pauseOnly;
                    k.edge = goal || real <= 8 || Array.IndexOf(PERSON, real) >= 0; k.objective = goal || (real <= 5 && col == 5); k.kind = btype == 1 ? 2 : btype == 2 ? 4 : 0; scanList.Add(k);
                }
                try { b = R1("GET_NEXT_BLIP_INFO_ID", sp); } catch { break; }
            }
        }
        scanAt = end;
        if (scanAt >= SCAN_TOP)
        {
            scanAt = -1; known.Clear(); known.AddRange(scanList); waypointBlip = scanWp; RefreshBlips(me); nextBlips = now + 0.1;
            float[] sh = new float[shopScan.Count * 4]; int ns = 0;
            for (int i = 0; i < shopScan.Count; i++) { Vector3 c = BlipPos(shopScan[i]); if (c.X == 0f && c.Y == 0f) continue; sh[ns * 4] = c.X; sh[ns * 4 + 1] = c.Y; sh[ns * 4 + 2] = c.Z; sh[ns * 4 + 3] = shopSprite[i]; ns++; }
            if (ns * 4 < sh.Length) Array.Resize(ref sh, ns * 4);
            try { AppDomain.CurrentDomain.SetData("VI.Shops", sh); } catch { }
            float[] sf = new float[safeScan.Count * 3]; int nf = 0;
            for (int i = 0; i < safeScan.Count; i++) { Vector3 c = BlipPos(safeScan[i]); if (c.X == 0f && c.Y == 0f) continue; sf[nf * 3] = c.X; sf[nf * 3 + 1] = c.Y; sf[nf * 3 + 2] = c.Z; nf++; }
            if (nf * 3 < sf.Length) Array.Resize(ref sf, nf * 3);
            try { AppDomain.CurrentDomain.SetData("VI.Safehouses", sf); } catch { }
            List<float> ob = new List<float>(); foreach (KB k in known) if (k.objective) { Vector3 c = BlipPos(k.h); if (c.X != 0f || c.Y != 0f) { ob.Add(c.X); ob.Add(c.Y); ob.Add(c.Z); } }      // (1.5) where a mission sends him: VIGarage keeps clear of it
            try { AppDomain.CurrentDomain.SetData("VI.Objectives", ob.ToArray()); } catch { }
            if (dbg && ns != lastShops) { lastShops = ns; Log("shops: " + ns); }
        }
    }
    // (2026-11-27) WAiNK's car shops - Pay 'n' Spray, chop shop, Exotic Exports - stay on the minimap although their sprites
    // are shop-type ones (the user: "dont forget the icons on the map and minimap"): VIWaink publishes "VI.Waink.ShopPos"
    // = x, y of each shop
    readonly List<int> wkLogged = new List<int>();
    bool WainkShop(int b)
    {
        float[] sp = null; try { sp = AppDomain.CurrentDomain.GetData("VI.Waink.ShopPos") as float[]; } catch { }
        if (sp == null || sp.Length < 2) { if (dbg && !wkLogged.Contains(0)) { wkLogged.Add(0); Log("waink shop check: no VI.Waink.ShopPos yet"); } return false; }
        Vector3 c = BlipPos(b);
        for (int i = 0; i + 1 < sp.Length; i += 2) if (Math.Abs(c.X - sp[i]) < 6f && Math.Abs(c.Y - sp[i + 1]) < 6f) { if (dbg && !wkLogged.Contains(b)) { wkLogged.Add(b); Log("waink shop kept on the minimap: blip " + b + " at " + F(c.X) + " " + F(c.Y)); } return true; }
        if (dbg && !wkLogged.Contains(-b)) { wkLogged.Add(-b); Log("waink shop check: blip " + b + " at " + F(c.X) + " " + F(c.Y) + " - no shop there (" + (sp.Length / 2) + " shops)"); }
        return false;
    }
    int epNow = -1;      // (p92) GET_CURRENT_EPISODE, once: 0 IV, 1 TLAD, 2 TBoGT
    // (1.2, Nexus NlDZ0 "when driving the police blip glitches and appears behind the player arrow", video imgur c65sLxj) a blip on
    // the car he drives (a script's personal-vehicle blip, a mission car's) is read every 0.1 s, so at speed it trailed a car's length
    // behind the arrow, tinted by the wanted flood over it. GTA shows no blip for your own car or yourself: neither does the minimap.
    int myPed, myCar; readonly Dictionary<int, bool> ownSaid = new Dictionary<int, bool>();
    bool OwnBlip(KB k)
    {
        try
        {
            if (k.kind == 2 && myCar != 0) { if (R1("GET_BLIP_INFO_ID_CAR_INDEX", k.h) != myCar) return false; }
            else if (k.kind == 4 && myPed != 0) { if (R1("GET_BLIP_INFO_ID_PED_INDEX", k.h) != myPed) return false; }
            else return false;
            if (!ownSaid.ContainsKey(k.h) && ownSaid.Count < 40) { ownSaid[k.h] = true; Log("blip " + k.h + " (sprite " + k.sprite + ", colour " + k.colour + ") is on " + (k.kind == 2 ? "his own car" : "him") + ": left off the map"); }
            return true;
        }
        catch { return false; }
    }
    int reportedRaceStarts;
    void RefreshBlips(Vector3 me)
    {
        int[] raceStarts = AppDomain.CurrentDomain.GetData("VI.RaceStarts") as int[];
        int staticStarts = 0;
        bd.Clear(); int n = 0; float bestM = 1e9f; Vector3 mPos = new Vector3(0, 0, 0); int mKind = 0;
        for (int i = 0; i < known.Count; i++)
        {
            KB k = known[i]; Vector3 c = BlipPos(k.h);
            if (c.X == 0f && c.Y == 0f) continue;                       // gone since the scan
            if (k.kind != 0 && OwnBlip(k)) continue;                    // (1.2) his own car / himself
            int s2 = k.sprite;
            // (p92) the episodes' own blips (sprites 95..128) are different pictures in TLAD and TBoGT: sent as 1000 * episode + sprite
            if (s2 >= 95 && s2 < 200) { if (epNow < 0) { epNow = 0; try { epNow = Function.Call<int>("GET_CURRENT_EPISODE"); } catch { } } if (epNow > 0) s2 += 1000 * epNow; }
            if (k.sprite <= 3) { float dz = c.Z - me.Z; if (dz > 4f) s2 = 4; else if (dz < -4f) s2 = 5; }     // IV's higher / lower dots
            if (k.objective && MissionRoute) { float d = (c.X - me.X) * (c.X - me.X) + (c.Y - me.Y) * (c.Y - me.Y); if (d < bestM) { bestM = d; mPos = c; mKind = 2; } }
            // short-range blips beyond 500 m and the shops are sent for the pause map only (flags 16 and 8: the minimap skips them)
            int fl = (k.edge ? 1 : 0) | k.kind | (k.pauseOnly ? 8 : 0);
            // Match exact race handles, so blue mission blips and player pins still work.
            if (raceStarts != null && k.h != 0 && Array.IndexOf(raceStarts, k.h) >= 0) {
                fl |= 8;
                staticStarts++;
            }
            if (!k.edge && (c.X - me.X) * (c.X - me.X) + (c.Y - me.Y) * (c.Y - me.Y) > 500f * 500f) fl |= 16;
            bd.Add(c.X); bd.Add(c.Y); bd.Add(c.Z); bd.Add(s2); bd.Add(BitConverter.ToSingle(BitConverter.GetBytes(k.rgb), 0)); bd.Add(fl); bd.Add(1f); bd.Add(0f); n++;
        }
        blipCount = n;
        Vector3 wp = waypointBlip != 0 ? BlipPos(waypointBlip) : new Vector3(0, 0, 0);
        // Keep the player's own pin intact while an event supplies the live GPS destination.
        float[] goal = AppDomain.CurrentDomain.GetData("VI.RaceGoal") as float[];
        if (goal!=null && goal.Length==3 && true.Equals(AppDomain.CurrentDomain.GetData("VI.RaceActive")))
        { targetKind=2; target=new Vector3(goal[0],goal[1],goal[2]); }
        else if (wp.X != 0f || wp.Y != 0f) { targetKind = 1; target = wp; }
        else if (mKind != 0) { targetKind = mKind; target = mPos; }
        else targetKind = 0;
        if (test && staticStarts != reportedRaceStarts) {
            reportedRaceStarts = staticStarts;
            Log("race starts on pause map only: " + staticStarts);
        }
        try { MM_Blips(bd.ToArray(), n); } catch { }
    }
    // GET_BLIP_COLOUR is an index into common\data\hudColor.dat's [HD] list (calibrated in run v7: 0 pure white, 4 red,
    // 18 green dark, 9 blue dark, 3 grey, 10 yellow, 26-31 the NET_PLAYER colours) - IV's own palette, mods included
    int[] hud;
    int HudRgb(int i)
    {
        if (hud == null)
        {
            List<int> l = new List<int>();
            try
            {
                bool hd = false;
                foreach (string raw in File.ReadAllLines(Path.Combine(gameDir, @"common\data\hudColor.dat")))
                {
                    string t = raw.Trim(); if (t.Length == 0 || t[0] == '#') continue;
                    if (t[0] == '[') { if (hd) break; hd = t.StartsWith("[HD]"); continue; }
                    if (!hd) continue;
                    string[] a = t.Split(new char[] { ' ', (char)9 }, StringSplitOptions.RemoveEmptyEntries);
                    if (a.Length >= 4) { int r, g, b; if (int.TryParse(a[1], out r) && int.TryParse(a[2], out g) && int.TryParse(a[3], out b)) l.Add((r << 16) | (g << 8) | b); }
                }
            }
            catch { }
            hud = l.Count > 31 ? l.ToArray() : new int[] { 0xFFFFFF, 0xE1E1E1, 0, 0x646464, 0x994545 };
            Log("hudColor.dat: " + hud.Length + " colours");
        }
        return i >= 0 && i < hud.Length ? hud[i] : 0xE1E1E1;
    }
    // a cop (his model, or ped type 6), a police car, or a car a cop drives, is never drawn (GTA VI: the map's colour is the police information)
    readonly Dictionary<int, bool> copSeen = new Dictionary<int, bool>();
    string CopInfo(int b, int btype)
    {
        try
        {
            int ped = 0, car = 0, pt = -1, mdl = 0;
            if (btype == 2) ped = R1("GET_BLIP_INFO_ID_PED_INDEX", b);
            else if (btype == 1) { car = R1("GET_BLIP_INFO_ID_CAR_INDEX", b); if (car != 0) { Raw("GET_DRIVER_OF_CAR", 2, car, P(10), 0, 0); ped = OutI(10); Raw("GET_CAR_MODEL", 2, car, P(12), 0, 0); mdl = OutI(12); } }
            int cm = 0;
            if (ped != 0) { Raw("GET_PED_TYPE", 2, ped, P(11), 0, 0); pt = OutI(11); Raw("GET_CHAR_MODEL", 2, ped, P(13), 0, 0); cm = OutI(13); }
            return "ped " + ped + " pedtype " + pt + " char model " + cm.ToString("X8") + (CopPeds().ContainsKey(cm) ? " (police)" : "") + " car " + car + " model " + mdl.ToString("X8") + (CopCars().ContainsKey(mdl) ? " (police)" : "");
        }
        catch (Exception ex) { return "info: " + ex.Message; }
    }
    bool IsPolice(int b, int btype)
    {
        try
        {
            int ped = 0;
            if (btype == 2) ped = R1("GET_BLIP_INFO_ID_PED_INDEX", b);
            else
            {
                int car = R1("GET_BLIP_INFO_ID_CAR_INDEX", b); if (car == 0) return false;
                Raw("GET_CAR_MODEL", 2, car, P(12), 0, 0); if (CopCars().ContainsKey(OutI(12))) return true;      // (cop dots) a police car, empty or not
                Raw("GET_DRIVER_OF_CAR", 2, car, P(10), 0, 0); ped = OutI(10);
            }
            if (ped == 0) return false;
            // (cop dots, cp1 2026-12-03) the wanted level's police blips read ped type 2 here, never 6: the cop's MODEL decides
            Raw("GET_CHAR_MODEL", 2, ped, P(13), 0, 0); if (CopPeds().ContainsKey(OutI(13))) return true;
            Raw("GET_PED_TYPE", 2, ped, P(11), 0, 0); return OutI(11) == 6;
        }
        catch { return false; }
    }
    // the LCPD, state troopers, NOOSE, FIB and their cars and boats (IV, TLAD and TBoGT; the police helicopter's own sprite is hidden)
    static Dictionary<int, bool> copPeds, copCars;
    static Dictionary<int, bool> ModelSet(params string[] names)
    {
        Dictionary<int, bool> d = new Dictionary<int, bool>();
        foreach (string n in names) { try { d[new Model(n).Hash] = true; } catch { } }
        return d;
    }
    static Dictionary<int, bool> CopPeds()
    {
        if (copPeds == null) copPeds = ModelSet("M_Y_COP", "M_Y_COP_TRAFFIC", "M_M_FATCOP_01", "M_Y_STROOPER", "M_Y_SWAT", "M_M_FBI", "M_Y_NHELIPILOT");
        return copPeds;
    }
    static Dictionary<int, bool> CopCars()
    {
        if (copCars == null) copCars = ModelSet("POLICE", "POLICE2", "POLICE3", "POLICE4", "POLICEB", "POLICEW", "POLPATRIOT", "NOOSE", "FBI", "NSTOCKADE", "PSTOCKADE", "POLMAV", "PREDATOR");
        return copCars;
    }
    static NativeFn blipCoordsFn; static IntPtr vctx = IntPtr.Zero;
    static NativeFn NativeHandler(string name)
    {
        IntPtr sh = GetModuleHandle("ScriptHook.dll");
        IntPtr obj = Marshal.ReadIntPtr((IntPtr)(sh.ToInt32() + 0x4fe04));
        IntPtr vt = Marshal.ReadIntPtr(obj);
        HashFn hf = (HashFn)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(vt, 0x2c), typeof(HashFn));
        TableFn tf = (TableFn)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(vt, 0x1c), typeof(TableFn));
        IntPtr tab = tf(obj); IntPtr ents = Marshal.ReadIntPtr(tab); uint size = (uint)Marshal.ReadInt32(tab, 4);
        uint h = hf(obj, name), idx = h % size, k = h;
        for (int guard = 0; guard < 400; guard++)
        {
            uint eh = (uint)Marshal.ReadInt32(ents, (int)(idx * 8));
            if (eh <= 1) break;
            if (eh == h) return (NativeFn)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(ents, (int)(idx * 8) + 4), typeof(NativeFn));
            k = (k >> 1) + 1; idx = (k + idx) % size;
        }
        return null;
    }
    static Vector3 BlipPos(int b)
    {
        try
        {
            if (blipCoordsFn == null) blipCoordsFn = NativeHandler("GET_BLIP_COORDS");
            if (blipCoordsFn == null) return new Vector3(0, 0, 0);
            if (vctx == IntPtr.Zero) { vctx = Marshal.AllocHGlobal(0x200); for (int i = 0; i < 0x80; i++) Marshal.WriteInt32(vctx, i * 4, 0); }
            for (int i = 8; i < 12; i++) Marshal.WriteInt32(vctx, i * 4, 0);
            IntPtr ret = (IntPtr)(vctx.ToInt32() + 0x100), args = (IntPtr)(vctx.ToInt32() + 0x120), vec = (IntPtr)(vctx.ToInt32() + 0x140);
            Marshal.WriteInt32(vctx, 0, ret.ToInt32()); Marshal.WriteInt32(vctx, 4, 2); Marshal.WriteInt32(vctx, 8, args.ToInt32()); Marshal.WriteInt32(vctx, 12, 0);
            Marshal.WriteInt32(args, 0, b); Marshal.WriteInt32(args, 4, vec.ToInt32());
            blipCoordsFn(vctx);
            float x = BitConverter.ToSingle(BitConverter.GetBytes(Marshal.ReadInt32(vctx, 0x20)), 0), y = BitConverter.ToSingle(BitConverter.GetBytes(Marshal.ReadInt32(vctx, 0x24)), 0), z = BitConverter.ToSingle(BitConverter.GetBytes(Marshal.ReadInt32(vctx, 0x28)), 0);
            return new Vector3(x, y, z);
        }
        catch { return new Vector3(0, 0, 0); }
    }

    // ------------------------------------------------------------------ raw natives: the handler called with our own call
    // context (return slot +0x100, arguments +0x120, out values +0x160) - no SHDN marshalling, ~1 us a call
    static readonly Dictionary<string, NativeFn> rawFn = new Dictionary<string, NativeFn>(); static IntPtr rc = IntPtr.Zero;
    static NativeFn Fn(string n) { NativeFn f; if (!rawFn.TryGetValue(n, out f)) { f = NativeHandler(n); rawFn[n] = f; } if (f == null) throw new Exception("no native " + n); return f; }
    static IntPtr Out(int i) { return (IntPtr)(rc.ToInt32() + 0x160 + 4 * i); }
    static int Raw(string n, int argc, int a0, int a1, int a2, int a3, int a4=0, int a5=0)
    {
        if (rc == IntPtr.Zero) { rc = Marshal.AllocHGlobal(0x200); for (int i = 0; i < 0x80; i++) Marshal.WriteInt32(rc, i * 4, 0); }
        IntPtr ret = (IntPtr)(rc.ToInt32() + 0x100), args = (IntPtr)(rc.ToInt32() + 0x120);
        Marshal.WriteInt32(rc, 0, ret.ToInt32()); Marshal.WriteInt32(rc, 4, argc); Marshal.WriteInt32(rc, 8, args.ToInt32()); Marshal.WriteInt32(rc, 12, 0);
        Marshal.WriteInt32(ret, 0, 0); Marshal.WriteInt32(args, 0, a0); Marshal.WriteInt32(args, 4, a1); Marshal.WriteInt32(args, 8, a2); Marshal.WriteInt32(args, 12, a3);
        if(argc>4){ Marshal.WriteInt32(args,16,a4); Marshal.WriteInt32(args,20,a5); }
        Fn(n)(rc); return Marshal.ReadInt32(ret);
    }
    static int R0(string n) { return Raw(n, 0, 0, 0, 0, 0); }
    static IntPtr strBuf = IntPtr.Zero;
    static int StrRaw(string n, string a) { if (strBuf == IntPtr.Zero) strBuf = Marshal.AllocHGlobal(256); byte[] b = System.Text.Encoding.ASCII.GetBytes(a + "\0"); Marshal.Copy(b, 0, strBuf, Math.Min(b.Length, 255)); return Raw(n, 1, strBuf.ToInt32(), 0, 0, 0); }
    static int R1(string n, int a) { return Raw(n, 1, a, 0, 0, 0); }
    static int OutI(int i) { return Marshal.ReadInt32(Out(i)); }
    static float OutF(int i) { return BitConverter.ToSingle(BitConverter.GetBytes(Marshal.ReadInt32(Out(i))), 0); }
    static int P(int i) { return Out(i).ToInt32(); }

    // ------------------------------------------------------------------ (p92) the police on the pause map, as GTA 6 draws them
    // (researched frame by frame 2026-12-09: Gtamen's wanted guide yt 7QJWRNYq8qc, a free-roam robbery yt pEK49E0p_aM 57:24):
    //   1 REPORT - a crime phoned in, no cop has seen him yet: a BLUE zone (an outer disc and a stronger inner one)
    //   2 CHASE  - a cop sees him (or did in the last 4 s): both discs flash RED / BLUE; the small one rides on him, the big one
    //              trails after him (so it stops off-centre once they lose him, as GTA 6's do)
    //   3 SEARCH - they lost sight: the discs stop where they last saw him, static RED (dark red inner, lighter red outer)
    //   4 AREA   - he got away: the neighbourhood stays a red WANTED AREA for a few minutes (none after an arrest or a death)
    //   6 stars  - the whole map is the zone (the asi floods it)
    // Hovering the zone shows "The cops are actively looking for you in this area." with what they know (bits: 1 vehicle,
    // 2 appearance, 4 outfit). Sent every tick; the pause stops the script, so the last state before it stands.
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_Police(float ox, float oy, float r, float ix, float iy, int stars, int mode, int known, float left);
    bool searchApi = true, policeApi = true, everSeen; Vector3 srchPos, areaC; int srchStars, peakStars, knownBits, lastPMode = -1; double nextSight, seenAt = -99, areaUntil = -1, lastSrchT;
    bool testCalm;      // (1209, test) "calm 1": the wanted level cleared every tick - the test save puts its 6 stars back after each teleport
    int testSearch = -1, testMode = -1;      // (p91 / p92) test commands "search N" (the stars drawn) and "searchmode M" (1..4; -1 = the real one)
    void PoliceSearch(int wl, Vector3 p)
    {
        double dtS = lastSrchT > 0 ? Math.Min(0.5, now - lastSrchT) : 0.0; lastSrchT = now;
        if (testSearch >= 0) wl = testSearch;
        if (testMode == 4) wl = 0;
        if (wl <= 0)
        {
            if (srchStars > 0)
            {
                bool free = true; try { Ped me = Player.Character; free = me.isAlive && !Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { }
                areaUntil = free && everSeen ? now + 120.0 + 60.0 * Math.Min(4, peakStars) : -1;
                Log("police search: clean" + (areaUntil > now ? ", a wanted area at " + areaC.X.ToString("0") + " " + areaC.Y.ToString("0") + " for " + (areaUntil - now).ToString("0") + " s" : ""));
            }
            if (testMode == 4 && areaUntil < now) { areaC = p; knownBits = 7; areaUntil = now + 600; Log("test: a wanted area at " + p.X.ToString("0") + " " + p.Y.ToString("0")); }
            srchStars = 0; peakStars = 0; everSeen = false; seenAt = -99; lastPMode = -1;
            if (areaUntil > now) SendPolice(areaC.X, areaC.Y, 0f, areaC.X, areaC.Y, 0, 4, knownBits, (float)(areaUntil - now));
            else SendPolice(0f, 0f, 0f, 0f, 0f, 0, 0, 0, 0f);
            return;
        }
        areaUntil = -1;
        if (srchStars <= 0) { srchPos = p; areaC = p; everSeen = false; seenAt = -99; knownBits = 2 | 4; peakStars = wl; }
        if (wl > peakStars) peakStars = wl;
        if (now >= nextSight)
        {
            nextSight = now + 0.5;
            try
            {
                Ped me = Player.Character; Ped[] ps = World.GetPeds(p, 90f);
                if (ps != null) foreach (Ped c in ps)
                {
                    try
                    {
                        if (c == null || !c.Exists() || c == me || !c.isAlive) continue;
                        bool cop = false; try { cop = c.PedType == PedType.Cop; } catch { }
                        if (!cop) cop = CopPeds().ContainsKey(c.Model.Hash);
                        if (cop && Function.Call<bool>("HAS_CHAR_SPOTTED_CHAR", c, me))
                        {
                            seenAt = now; everSeen = true; knownBits = 2 | 4;
                            try { if (me.isInVehicle()) knownBits |= 1; } catch { }
                            break;
                        }
                    }
                    catch { }
                }
            }
            catch { }
        }
        int mode = !everSeen ? 1 : now - seenAt < 4.0 ? 2 : 3;
        if (testMode >= 1 && testMode <= 3) { mode = testMode; knownBits = 7; if (mode >= 2) everSeen = true; if (mode == 2) seenAt = now; }
        float r = 60f + 30f * wl;
        if (mode == 2)
        {
            srchPos = p; float k = (float)(1.0 - Math.Exp(-dtS / 4.0));
            areaC = new Vector3(areaC.X + (p.X - areaC.X) * k, areaC.Y + (p.Y - areaC.Y) * k, p.Z);
            float dx = p.X - areaC.X, dy = p.Y - areaC.Y, d = (float)Math.Sqrt(dx * dx + dy * dy), dm = 0.6f * r;      // the small disc stays inside the big one
            if (d > dm) areaC = new Vector3(p.X - dx / d * dm, p.Y - dy / d * dm, p.Z);
        }
        if (wl != srchStars || mode != lastPMode) Log("police search: " + wl + (wl == 1 ? " star" : " stars") + ", " + (mode == 1 ? "reported" : mode == 2 ? "chase" : "search") + ", last seen at " + srchPos.X.ToString("0") + " " + srchPos.Y.ToString("0"));
        srchStars = wl; lastPMode = mode;
        if (mode == 1) SendPolice(areaC.X, areaC.Y, r, areaC.X, areaC.Y, wl, 1, knownBits, 0f);
        else SendPolice(areaC.X, areaC.Y, r, srchPos.X, srchPos.Y, wl, mode, knownBits, 0f);
    }
    void SendPolice(float ox, float oy, float r, float ix, float iy, int stars, int mode, int known, float left)
    {
        if (policeApi)
        {
            try { MM_Police(ox, oy, r, ix, iy, stars, mode, known, left); return; }
            catch (EntryPointNotFoundException) { policeApi = false; Log("MM_Police missing (an older VIMinimap.asi): the plain search zone"); }
        }
        MM_Search(ix, iy, mode == 4 ? 0 : stars);
    }
    // ------------------------------------------------------------------ wanted colouring when VI HUD does not send it:
    // GTA VI's rule of thumb - blue as the police are told, then red and blue a second each while you have stars
    double wantedSince = -1;
    void OwnWantedTint()
    {
        int w = 0; try { Raw("STORE_WANTED_LEVEL", 2, R0("GET_PLAYER_ID"), P(3), 0, 0); w = OutI(3); } catch { }
        if (w <= 0) { wantedSince = -1; try { MM_Want(0, 0, 0, 0); } catch { } return; }
        if (wantedSince < 0) wantedSince = now;
        double t = now - wantedSince;
        bool chase = t >= 5.0, red = chase && ((int)((t - 5.0) / 1.0) % 2) == 0;
        try { if (red) MM_Want(169, 47, 56, 2f); else MM_Want(21, 86, 200, chase ? 2f : 1f); } catch { }
    }

    // (p74) GTA 6's character page (JASON & LUCIA: CRIMINAL PROFILE, POCKET CASH, ...) for the man in play, sent to the asi once a
    // second while the game runs (scripts stop with the pause menu, so the page shows the moment it opened). GTA IV's stat indices,
    // read against its own stats page (run w1533): float 0 game progress %, 1 Roman like %, int 44 playing time (ms), 274 cars stolen.
    void SendProfile(bool inCar, int wl)
    {
        int ep = 0; try { ep = Function.Call<int>("GET_CURRENT_EPISODE"); } catch { }
        string name = ep == 1 ? "JOHNNY KLEBITZ" : ep == 2 ? "LUIS LOPEZ" : "NIKO BELLIC";
        CultureInfo ci = CultureInfo.InvariantCulture;
        float prog = 0f; try { prog = Function.Call<float>("GET_FLOAT_STAT", 0); } catch { }
        string prof = prog >= 100f ? "LEGEND" : prog >= 75f ? "MADE MAN" : prog >= 45f ? "PROFESSIONAL" : prog >= 20f ? "HIRED GUN" : prog >= 3f || ep != 0 ? "SMALL-TIME" : "FRESH OFF THE BOAT";      // (p92) Johnny and Luis were never off a boat
        int cash = 0; try { cash = Player.Money; } catch { }
        int ped = 0, hp = 200, ar = 0;
        try { Raw("GET_PLAYER_CHAR", 2, R0("GET_PLAYER_ID"), P(0), 0, 0); ped = OutI(0); Raw("GET_CHAR_HEALTH", 2, ped, P(0), 0, 0); hp = OutI(0); Raw("GET_CHAR_ARMOUR", 2, ped, P(1), 0, 0); ar = OutI(1); } catch { }
        float h = Math.Max(0f, Math.Min(1f, (hp - 100) / 100f)), a = Math.Max(0f, Math.Min(1f, ar / 100f));
        string hs = h >= 0.98f ? "MAX" : h >= 0.7f ? "HIGH" : h >= 0.4f ? "MEDIUM" : h >= 0.15f ? "LOW" : "CRITICAL";
        string ars = a <= 0.01f ? "NONE" : a >= 0.98f ? "MAX" : a >= 0.6f ? "HIGH" : a >= 0.3f ? "MEDIUM" : "LOW";
        System.Text.StringBuilder sb = new System.Text.StringBuilder(name);
        ProfRow(sb, "CRIMINAL PROFILE", prof);
        long wal = cash;      // (p92) VI Bank keeps part of the money in the bank: the pocket is its wallet, as on the map (TLAD w1591: $999,999,999 here, $20,000 there)
        try { AppDomain dd = AppDomain.CurrentDomain; object al = dd.GetData("VIBank.Alive");
              if (al is int && Math.Abs(Environment.TickCount - (int)al) < 2000) { object w = dd.GetData("VIBank.Wallet"); if (w is long) wal = (long)w; } } catch { }
        ProfRow(sb, "POCKET CASH", "$" + wal.ToString("N0", ci));
        ProfRow(sb, "HEALTH", hs);
        ProfRow(sb, "ARMOR", ars);
        ProfRow(sb, "WANTED LEVEL", wl <= 0 ? "CLEAN" : wl + (wl == 1 ? " STAR" : " STARS"));
        if (zoneNow.Length > 0) ProfRow(sb, "LOCATION", zoneNow.ToUpperInvariant());
        ProfRow(sb, "VEHICLE", inCar && vehNow.Length > 0 ? vehNow.ToUpperInvariant() : "ON FOOT");
        ProfRow(sb, "GAME PROGRESS", prog.ToString("0.00", ci) + "%");
        if (ep == 0)
        {
            try { int ms = Function.Call<int>("GET_INT_STAT", 44); TimeSpan t = TimeSpan.FromMilliseconds(Math.Max(0, ms)); ProfRow(sb, "PLAYING TIME", ((int)t.TotalHours).ToString("00") + ":" + t.Minutes.ToString("00") + ":" + t.Seconds.ToString("00")); } catch { }
            try { ProfRow(sb, "ROMAN LIKE", Function.Call<float>("GET_FLOAT_STAT", 1).ToString("0", ci) + "%"); } catch { }
            try { ProfRow(sb, "CARS STOLEN", Function.Call<int>("GET_INT_STAT", 274).ToString("N0", ci)); } catch { }
        }
        MM_Text(2, sb.ToString());
    }
    static void ProfRow(System.Text.StringBuilder sb, string l, string v) { sb.Append('|').Append(l).Append(';').Append((v ?? "").Replace('|', ' ').Replace(';', ' ')); }

    // ------------------------------------------------------------------ test hook (minimap_test.txt in the game folder)
    int testLine; Blip testBlip; double nextTestCheck; DateTime testStamp; string carModel; double carUntil; Vehicle testCar; int testCam;
    string pcarModel; double pcarUntil; float pcarF, pcarR, pcarH; int pcarC1 = -1, pcarC2 = -1; Vehicle photoCar;      // (p75, test) the PROGRESS cards' photos
    double tpRoomAt = -1, tpHoldUntil = -1; Vector3 tpHoldAt, markPos; float markHeading;
    void TestTp(Ped me, Vector3 p, float heading)
    {
        // (w1654) a jump of a few hundred metres landed before the ground there had loaded: he fell through the street. Moved first,
        // then the scene and the collision at the new spot, held still until the ground is under him (5 s at most)
        if (me.isInVehicle()) me.CurrentVehicle.Position = p; else me.Position = p;
        try { Function.Call("REQUEST_COLLISION_AT_POSN", p.X, p.Y, p.Z); /* Let normal streaming load the destination during the collision wait. */ } catch (Exception ex) { Log("tp: scene " + ex.Message); }
        tpRoomAt = now + 1.5; tpHoldUntil = now + 5.0; tpHoldAt = p; try { if (!me.isInVehicle()) Function.Call("FREEZE_CHAR_POSITION", me, true); } catch { }
        if (!float.IsNaN(heading)) { if (me.isInVehicle()) me.CurrentVehicle.Heading = heading; else me.Heading = heading; }
    }
    void TestHook()
    {
        // A debug teleport across portals can leave the game viewport outdoors.
        // Resolve the streamed destination once. Normal walking never enters here.
        if (tpRoomAt>0 && now>=tpRoomAt && tpHoldUntil<0) {
            tpRoomAt=-1;
            try {
                Ped roomPed=Player.Character;
                if(roomPed!=null && roomPed.Exists() && !roomPed.isInVehicle() && roomPed.Position.DistanceTo(tpHoldAt)<6f) {
                    Pointer key=typeof(int); Function.Call("GET_KEY_FOR_CHAR_IN_ROOM",roomPed,key);
                    Pointer vp=typeof(int); Function.Call("GET_GAME_VIEWPORT_ID",vp);
                    if((int)key!=0) Function.Call("SET_ROOM_FOR_VIEWPORT_BY_KEY",(int)vp,(int)key);
                    else Function.Call("CLEAR_ROOM_FOR_VIEWPORT",(int)vp);
                    Log("tp: viewport room "+((int)key).ToString("X"));
                }
            } catch(Exception ex){Log("tp viewport failed: "+ex.Message);}
        }
        if (tpHoldUntil > 0)
        {   // (w1656) the test teleport: held where it put him until the ground there has loaded
            Ped me = Player.Character; bool ground = false; float gz = 0f;
            // (w1659: probed from 30 m above it found a ROOF at 880,-330 and put him up there) probed from 2 m above the height asked
            // for, any depth below; held up to 5 s for it; he is lifted onto it only if he already sank under it
            try { Function.Call("REQUEST_COLLISION_AT_POSN", tpHoldAt.X, tpHoldAt.Y, tpHoldAt.Z); Pointer pg = typeof(float); if (Function.Call<bool>("GET_GROUND_Z_FOR_3D_COORD", tpHoldAt.X, tpHoldAt.Y, tpHoldAt.Z + 2f, pg)) { gz = (float)pg; ground = gz != 0f && gz < tpHoldAt.Z + 2f; } } catch { }
            // (w1675) a height given UNDER the street (880,-330 z 14; the street is 30.4): nothing below it for 2.5 s - probed from
            // 20 m above as well (not 30: a roof there, w1659), and the street above him taken; he is lifted onto it
            if (!ground && now > tpHoldUntil - 2.5) { try { Pointer pg2 = typeof(float); if (Function.Call<bool>("GET_GROUND_Z_FOR_3D_COORD", tpHoldAt.X, tpHoldAt.Y, tpHoldAt.Z + 20f, pg2)) { float g2 = (float)pg2; if (g2 > tpHoldAt.Z && g2 < tpHoldAt.Z + 20f) { gz = g2; ground = true; } } } catch { } }
            if (ground || now > tpHoldUntil)
            {
                float was = 0f; try { was = me.Position.Z; } catch { }
                if (ground) { try { if (!me.isInVehicle() && was < gz - 0.3f) me.Position = new Vector3(tpHoldAt.X, tpHoldAt.Y, gz + 1f); } catch { } }
                try { Function.Call("FREEZE_CHAR_POSITION", me, false); } catch { }
                try { if (!me.isInVehicle()) { Function.Call("SET_CAM_BEHIND_PED", me); Function.Call("SET_GAME_CAM_PITCH", 0f); } } catch { }      // (test) never left looking up from his feet
                Log("tp: " + (ground ? "ground at " + F(gz) + " (he was at " + F(was) + ") - let go" : "no ground found in 5 s - let go")); tpHoldUntil = -1;
            }
        }
        if (needMark >= 0)
        {
            KB nk = null; foreach (KB k in known) if (k.sprite == needMark) nk = k;
            if (nk != null) { Vector3 np = BlipPos(nk.h); Log("needmark " + needMark + ": there, at " + F(np.X) + " " + F(np.Y) + " " + F(np.Z)); needMark = -1; }
            else if (now - needT > 20) { needMark = -1; Log("needmark: MISSING" + (needStay ? "" : ", the game ends itself") + ", " + known.Count + " marks known"); if (!needStay) Process.GetCurrentProcess().Kill(); }
        }
        if (bustT > 0)
        {
            Ped bm = Player.Character; bool on = false; try { on = Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { }
            if (on && !bustSeen) { bustSeen = true; Log("bust: he is being arrested, " + F((float)(now - bustT)) + " s after the word, way " + (bustTwo ? 2 : 1)); }
            if (bm.Position.DistanceTo(bustPos) > 40f) { Log("bust: he is somewhere else now (" + F(bm.Position.X) + " " + F(bm.Position.Y) + "), arrest seen " + bustSeen); bustT = 0; }
            else if (!bustSeen && !bustTwo && now - bustT > 25) { bustTwo = true; Log("bust: no arrest in 25 s, second way: two stars, he stands still"); Function.Call("SET_MAX_WANTED_LEVEL", 6); Function.Call("ALTER_WANTED_LEVEL", Player, 2); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", Player); }
            else if (now - bustT > 110) { Log("bust: NO arrest in 110 s"); bustT = 0; }
        }
        if (cornerModel != null)
        {
            Ped me = Player.Character;
            try
            {
                if (testCar == null || !testCar.Exists())
                {
                    Model cm = new Model(cornerModel); Function.Call("REQUEST_MODEL", cm.Hash);
                    if (now - cornerT > 20) { Log("corner: " + cornerModel + " did not load"); cornerModel = null; }
                    else if (Function.Call<bool>("HAS_MODEL_LOADED", cm.Hash) && CornerSet() && (testCar = World.CreateVehicle(cm, new Vector3(2453f, 40f, 6.2f))) != null && testCar.Exists())
                    { testCar.Heading = 0f; me.WarpIntoVehicle(testCar, VehicleSeat.Driver); testCar.EngineRunning = true; cornerT = now; cornerSped = false; }
                }
                else
                {
                    if (!cornerSped && cornerGo) { cornerSped = true; testCar.Speed = cornerKmh / 3.6f; Log("corner: " + cornerModel + " set to " + F(cornerKmh) + " km/h"); }
                    Pointer rp = typeof(float); Function.Call("GET_CAR_ROLL", testCar, rp); float roll = rp; if (Math.Abs(roll) > Math.Abs(cornerRoll)) cornerRoll = roll;
                    if (cornerSped && now > cornerLog) { cornerLog = now + 0.4; Log("corner: " + cornerModel + " t " + F((float)(now - cornerT)) + " speed " + F(testCar.Speed * 3.6f) + " heading " + F(testCar.Heading) + " roll " + F(roll)); }
                    if (now - cornerT > (cornerGo ? 9 : 40)) { Log("corner RESULT: " + cornerModel + " largest roll " + F(cornerRoll) + ", upside down " + Function.Call<bool>("IS_CAR_UPSIDEDOWN", testCar)); cornerModel = null; }
                }
            }
            catch (Exception ex) { Log("corner: " + ex.Message); cornerModel = null; }
        }
        if (carModel != null)
        {
            Ped me = Player.Character;
            try
            {
                if (now > carUntil) { Log("test car: gave up"); carModel = null; }
                else if (me.isInVehicle()) { Log("test car: in"); carModel = null; }
                else if (testCar == null || !testCar.Exists())
                {
                    Model m = new Model(carModel); Function.Call("REQUEST_MODEL", m.Hash);
                    if (Function.Call<bool>("HAS_MODEL_LOADED", m.Hash)) { testCar = World.CreateVehicle(m, me.Position.Around(4f)); if (testCar != null && testCar.Exists()) testCar.Heading = me.Heading; }
                }
                else { try { Function.Call("SET_HAS_BEEN_OWNED_BY_PLAYER", testCar, true); } catch { } me.WarpIntoVehicle(testCar, VehicleSeat.Driver); }
            }
            catch (Exception ex) { Log("test car: " + ex.Message); }
        }
        if (pcarModel != null)      // (p75, test) a parked car for a photo, in Niko's own frame
        {
            try
            {
                Ped me = Player.Character; Model m = new Model(pcarModel); Function.Call("REQUEST_MODEL", m.Hash);
                if (now > pcarUntil) { Log("photo car: gave up on " + pcarModel); pcarModel = null; }
                else if (Function.Call<bool>("HAS_MODEL_LOADED", m.Hash))
                {
                    Vector3 pp = me.Position; float h = me.Heading * (float)Math.PI / 180f;
                    float fx = -(float)Math.Sin(h), fy = (float)Math.Cos(h), rx = (float)Math.Cos(h), ry = (float)Math.Sin(h);
                    photoCar = World.CreateVehicle(m, new Vector3(pp.X + fx * pcarF + rx * pcarR, pp.Y + fy * pcarF + ry * pcarR, pp.Z));
                    if (photoCar != null && photoCar.Exists())
                    {
                        photoCar.Heading = me.Heading + pcarH; Function.Call("SET_CAR_ON_GROUND_PROPERLY", photoCar);
                        if (pcarC1 >= 0) Function.Call("CHANGE_CAR_COLOUR", photoCar, pcarC1, pcarC2 >= 0 ? pcarC2 : pcarC1);
                        Log("photo car: " + pcarModel + " at " + F(photoCar.Position.X) + " " + F(photoCar.Position.Y));
                    }
                    pcarModel = null;
                }
            }
            catch (Exception ex) { Log("photo car: " + ex.Message); pcarModel = null; }
        }
        string p = Path.Combine(gameDir, "minimap_test.txt"); string[] lines;
        if (now < nextTestCheck) return; nextTestCheck = now + 0.25; if (!Disk.There(p)) return;
        try { DateTime wt = File.GetLastWriteTimeUtc(p); if (wt == testStamp) return; testStamp = wt; lines = File.ReadAllLines(p); } catch { return; }
        if (lines.Length < testLine) testLine = 0;      // a new, shorter file in the same session (blocks of one long test)
        for (; testLine < lines.Length; testLine++)
        {
            string[] a = lines[testLine].Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue;
            try
            {
                Ped me = Player.Character;
                switch (a[0])
                {
                    case "dbg": dbg = a.Length < 2 || a[1] != "0"; break;
                    case "god": Player.Character.Invincible = true; Function.Call("ADD_ARMOUR_TO_CHAR", me, 0); break;
                    case "tp": TestTp(me, new Vector3(Fl(a[1]), Fl(a[2]), Fl(a[3])), a.Length > 4 ? Fl(a[4]) : float.NaN); break;
                    // (w1660) a spot the game itself stood him on (the save's start) - the way back to it never falls through the world:
                    // 880,-330 z 14 dropped him into the void, IV put him back on a street with its camera stuck looking up at him
                    case "mark": markPos = me.Position; markHeading = me.Heading; Log("mark: " + F(markPos.X) + " " + F(markPos.Y) + " " + F(markPos.Z) + " heading " + F(markHeading)); break;
                    case "back": if (markPos.Z == 0f) Log("back: no mark"); else TestTp(me, markPos, a.Length > 1 ? Fl(a[1]) : markHeading); break;
                    case "heading": me.Heading = Fl(a[1]); break;
                    case "pedrel": { float ch; if (CamHeading(out ch)) { me.Heading = ch + Fl(a[1]); Log("pedrel: cam " + F(ch) + " ped set " + F(me.Heading)); } break; }
                    case "time": Function.Call("SET_TIME_OF_DAY", int.Parse(a[1]), a.Length > 2 ? int.Parse(a[2]) : 0); break;
                    case "fadeout": Function.Call("DO_SCREEN_FADE_OUT", a.Length > 1 ? int.Parse(a[1]) : 500); break;      // (w1643) a bed-style sleep: fade, clock on, fade in
                    case "fadein": Function.Call("DO_SCREEN_FADE_IN", a.Length > 1 ? int.Parse(a[1]) : 500); break;
                    case "weather": Function.Call("FORCE_WEATHER_NOW", int.Parse(a[1])); break;
                    case "wanted": Function.Call("ALTER_WANTED_LEVEL", Player, int.Parse(a[1])); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", Player); break;
                    case "shop":                                                  // teleport by the nearest shop blip (sprite, or any)
                    {
                        float[] sh = AppDomain.CurrentDomain.GetData("VI.Shops") as float[]; int want = a.Length > 1 ? int.Parse(a[1]) : -1; int best = -1; float bd2 = 1e12f; Vector3 mp = me.Position;
                        if (sh != null) for (int i = 0; i + 3 < sh.Length; i += 4) { if (want >= 0 && (int)sh[i + 3] != want) continue; float d2 = (sh[i] - mp.X) * (sh[i] - mp.X) + (sh[i + 1] - mp.Y) * (sh[i + 1] - mp.Y); if (d2 < bd2) { bd2 = d2; best = i; } }
                        if (best >= 0) { me.Position = new Vector3(sh[best] + 4f, sh[best + 1], sh[best + 2] + 1f); Log("shop tp: sprite " + sh[best + 3] + " at " + F(sh[best]) + " " + F(sh[best + 1])); } else Log("shop tp: none (" + (sh == null ? "no list" : (sh.Length / 4) + " shops") + ")");
                        break;
                    }
                    case "kill": me.Invincible = false; try { me.Die(); } catch { me.Health = -100; } break;
                    case "natives": Log("test: native names " + MM_NativeNames()); break;
                    case "savemenu": Function.Call("ACTIVATE_SAVE_MENU"); break;
                    case "script":      // (1.5 test) script <name> [stack]: starts one of the game's own scripts, a mission for instance
                        {
                            Function.Call("REQUEST_SCRIPT", a[1]); bool there = false; for (int i = 0; i < 40 && !(there = Function.Call<bool>("HAS_SCRIPT_LOADED", a[1])); i++) Wait(50);
                            int sid = there ? Function.Call<int>("START_NEW_SCRIPT", a[1], a.Length > 2 ? int.Parse(a[2]) : 8192) : 0; if (there) Function.Call("MARK_SCRIPT_AS_NO_LONGER_NEEDED", a[1]);
                            Log("test: script " + a[1] + " loaded " + there + " thread " + sid); break;
                        }
                    case "missionflag": Function.Call("SET_MISSION_FLAG", a.Length < 2 || a[1] != "0"); Log("test: mission flag " + Function.Call<bool>("GET_MISSION_FLAG")); break;      // (1209b, B13: VIGarage steps aside for a mission)
                    case "maxwanted": Function.Call("SET_MAX_WANTED_LEVEL", int.Parse(a[1])); break;
                    case "clearwanted": Function.Call("CLEAR_WANTED_LEVEL", Player); break;
                    case "calm": testCalm = a.Length < 2 || a[1] != "0"; if (!testCalm) { try { Function.Call("SET_MAX_WANTED_LEVEL", 6); } catch { } } Log("test: calm " + testCalm); break;      // (w1629) calm 1 set the max to 0: give it back
                    case "search": testSearch = int.Parse(a[1]); Log("test: search zone for " + testSearch + " stars"); break;
                    case "searchmode": testMode = int.Parse(a[1]); Log("test: police zone state " + testMode); break;
                    case "blips": foreach (KB k in known) { Vector3 bp = BlipPos(k.h); Log("test blip: sprite " + k.sprite + " colour " + k.colour + " kind " + k.kind + " at " + F(bp.X) + " " + F(bp.Y) + " " + F(bp.Z) + (k.objective ? " objective" : "")); } break;
                    case "blipgo":      // blipgo SPRITE|person METRES: to the nearest mark of that icon (person = whoever has work for him), 0 = onto it, else to the road beside it
                        {
                            KB hit = null; float hd = 1e12f; foreach (KB k in known) { if (a[1] == "person" ? Array.IndexOf(PERSON, k.sprite) < 0 : k.sprite != int.Parse(a[1])) continue; Vector3 kp = BlipPos(k.h); float kd = (kp.X - me.Position.X) * (kp.X - me.Position.X) + (kp.Y - me.Position.Y) * (kp.Y - me.Position.Y); if (kd < hd) { hd = kd; hit = k; } }
                            if (hit == null) { Log("test blipgo: no such mark"); break; }
                            Vector3 go = BlipPos(hit.h); float off = a.Length > 2 ? Fl(a[2]) : 0f; Log("test blipgo: sprite " + hit.sprite + " at " + F(go.X) + " " + F(go.Y) + " " + F(go.Z));
                            if (off > 0f) { Pointer nx = typeof(float), ny = typeof(float), nz = typeof(float); if (Function.Call<bool>("GET_CLOSEST_CAR_NODE", go.X + off, go.Y, go.Z, nx, ny, nz)) go = new Vector3(nx, ny, nz); }
                            TestTp(me, go, float.NaN); break;
                        }
                    case "newgame": { int ng = 0; try { ng = MM_TestNewGame(); } catch { } Log("test newgame: " + (ng == 1 ? "asked for" : "NOT possible")); break; }      // GTA IV starts a new game (test runs only)
                    case "savefile":      // savefile N ro | lock MS | hash : what Windows can do to a save file, only on slots 5 to 8 (a test run's own, made by "cs save N")
                        {
                            int sn = int.Parse(a[1]); if (sn < 5 || sn > 8) { Log("test savefile: slots 5 to 8 only"); break; }
                            if (a[2] == "copy" || a[2] == "del")
                            {   // savefile N copy M: a copy of slot M's save in slot N, never over one that is there; savefile N del. Test runs only
                                if (string.IsNullOrEmpty(Environment.GetEnvironmentVariable("NF_HEADLESS"))) break;
                                foreach (string sd in Directory.GetDirectories(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Rockstar Games\\GTA IV\\Profiles")))
                                {
                                    string to = Path.Combine(sd, "SGTA40" + sn);
                                    if (a[2] == "del" && File.Exists(to)) { File.Delete(to); Log("test savefile " + sn + ": deleted"); }
                                    if (a[2] == "copy" && File.Exists(Path.Combine(sd, "SGTA40" + int.Parse(a[3])))) { File.Copy(Path.Combine(sd, "SGTA40" + int.Parse(a[3])), to, false); Log("test savefile " + sn + ": copy of " + a[3]); }
                                }
                                break;
                            }
                            if (a[2] == "import")
                            {   // the test's own save (scripts\\test_save.bin of the overlay) into that slot, never over a file that is there
                                foreach (string sd in Directory.GetDirectories(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Rockstar Games\\GTA IV\\Profiles")))
                                    if (File.Exists(Path.Combine(sd, "SGTA400"))) { File.Copy(Path.Combine(gameDir, "scripts\\" + (a.Length > 3 ? a[3] : "test_save.bin")), Path.Combine(sd, "SGTA40" + sn), false); Log("test savefile " + sn + ": imported"); }
                                break;
                            }
                            string sf = null; foreach (string sd in Directory.GetDirectories(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Rockstar Games\\GTA IV\\Profiles"))) if (File.Exists(Path.Combine(sd, "SGTA40" + sn))) sf = Path.Combine(sd, "SGTA40" + sn);
                            if (sf == null) { Log("test savefile " + sn + ": no such file"); break; }
                            if (a[2] == "ro") File.SetAttributes(sf, FileAttributes.ReadOnly);
                            if (a[2] == "lock") { FileStream held = new FileStream(sf, FileMode.Open, FileAccess.Read, FileShare.None); testHeld = new System.Threading.Timer(delegate(object o) { ((FileStream)o).Close(); }, held, int.Parse(a[3]), -1); Log("test savefile " + sn + ": held for " + a[3] + " ms"); break; }
                            using (FileStream fs = new FileStream(sf, FileMode.Open, FileAccess.Read, FileShare.ReadWrite)) using (System.Security.Cryptography.SHA1Managed sha = new System.Security.Cryptography.SHA1Managed()) Log("test savefile " + sn + ": " + a[2] + ", " + fs.Length + " bytes, " + File.GetAttributes(sf) + ", sha1 " + BitConverter.ToString(sha.ComputeHash(fs)).Replace("-", "").Substring(0, 12));
                            break;
                        }
                    case "corner":      // corner MODEL KMH [off] : that car on the airport's runway at that speed, his roll and place logged for 9 s (off = import car balance off for models loaded from now on); steer by keys
                        if (testCar != null && testCar.Exists()) { me.Position = new Vector3(2453f, 34f, 6f); testCar.Delete(); } testCar = null;
                        cornerOff = a.Length > 3 && a[3] == "off";
                        try { Log("corner: balance " + (a.Length > 3 && a[3] == "off" ? "OFF" : "on") + " for " + a[1]); } catch { } cornerModel = a[1]; cornerKmh = Fl(a[2]); cornerT = now; cornerRoll = 0f; cornerLog = 0; cornerGo = false; break;
                    case "cornergo": cornerGo = true; cornerT = now; break;      // now at that speed
                    case "bust":      // a policeman beside him who arrests him
                        {
                            bustT = now; bustPos = me.Position; bustSeen = false; bustTwo = false;
                            Ped cop = World.CreatePed(new Model("M_Y_COP"), me.Position + me.Direction * 3f); if (cop == null || !cop.Exists()) { Log("bust: no policeman"); break; }
                            me.Invincible = true; Function.Call("REMOVE_ALL_CHAR_WEAPONS", me); Function.Call("TASK_CHAR_ARREST_CHAR", cop, me); Log("bust: asked"); break;      // (Snow1429: without it the policeman shot him)
                        }
                    case "needmark": needMark = int.Parse(a[1]); needStay = a.Length > 2; needT = now; break;      // needmark SPRITE: the mark of that icon has to be on the map within 20 s, else the game ends itself (a run without it proves nothing)
                    case "wpold": wpOld = a[1] == "1"; Log("waypoint height: " + (wpOld ? "from above, as in 1.4" : "of the road")); break;
                    case "phonewp":      // phonewp x y : the phone's Maps app sets its route there (test runs); the end is checked like the map's
                        testWp = null; if (pauseWp != null) { try { pauseWp.Delete(); } catch { } pauseWp = null; }
                        AppDomain.CurrentDomain.SetData("VI.TestPhoneGo", a[1] + " " + a[2] + (wpOld ? " old" : "")); WaypointZ(Fl(a[1]), Fl(a[2])); wpPhone = true; if (wpOld) wpTried[0] = 0f; wpNext = now + 1.0; wpSet = now; break;
                    case "phoneend": AppDomain.CurrentDomain.SetData("VI.TestPhoneGo", "end"); wpOpen = false; break;
                    case "pausewp": testWp = new float[] { Fl(a[1]), Fl(a[2]) }; break;
                    case "waypoint":
                        {
                            if (testBlip != null) try { testBlip.Delete(); } catch { }
                            testBlip = Blip.AddBlip(new Vector3(Fl(a[1]), Fl(a[2]), a.Length > 3 ? Fl(a[3]) : 0f));
                            Function.Call("CHANGE_BLIP_SPRITE", testBlip, 8); Function.Call("CHANGE_BLIP_COLOUR", testBlip, 3); break;
                        }
                    case "objective":
                        {
                            Blip b = Blip.AddBlip(new Vector3(Fl(a[1]), Fl(a[2]), a.Length > 3 ? Fl(a[3]) : 0f)); Function.Call("CHANGE_BLIP_COLOUR", b, a.Length > 4 ? int.Parse(a[4]) : 5); if (a.Length > 5) { Function.Call("CHANGE_BLIP_SPRITE", b, int.Parse(a[5])); Function.Call("SET_ROUTE", b, true); Function.Call("CHANGE_BLIP_COLOUR", b, int.Parse(a[4])); } break;
                        }
                    case "gameroute":
                        {
                            Blip b = Blip.AddBlip(new Vector3(Fl(a[1]), Fl(a[2]), a.Length > 3 ? Fl(a[3]) : 0f)); Function.Call("CHANGE_BLIP_COLOUR", b, a.Length > 4 ? int.Parse(a[4]) : 5);
                            Function.Call("SET_ROUTE", b, true); break;
                        }
                    case "colourtest":
                        {
                            Vector3 c0 = me.Position; float hd = a.Length > 1 ? Fl(a[1]) : 0f;
                            for (int i = 0; i < 12; i++) { double an = (hd + i * 30.0) * Math.PI / 180.0; Blip b = Blip.AddBlip(new Vector3(c0.X - (float)Math.Sin(an) * 45f, c0.Y + (float)Math.Cos(an) * 45f, c0.Z)); Function.Call("CHANGE_BLIP_COLOUR", b, i); }
                            Log("colourtest: 12 blips, colour i at heading " + F(hd) + " + 30 i"); break;
                        }
                    case "nowaypoint": wpOpen = false; if (pauseWp != null) { try { pauseWp.Delete(); } catch { } pauseWp = null; } if (testBlip != null) try { testBlip.Delete(); } catch { } testBlip = null; break;
                    case "car": carModel = a.Length > 1 ? a[1] : "SULTAN"; carUntil = now + 8; testCar = null; break;
                    case "blipcar": { Ped mb = Player.Character; if (mb != null && mb.isInVehicle()) { try { mb.CurrentVehicle.AttachBlip(); Log("test: a blip on his own car"); } catch (Exception ex) { Log("test blipcar: " + ex.Message); } } else Log("test blipcar: not in a car"); break; }      // (1.2 test) NlDZ0's blip behind the arrow
                    case "off": Enabled = false; break;
                    case "on": Enabled = true; break;
                    case "hidehud": Function.Call("DISPLAY_HUD", a.Length > 1 && a[1] == "1"); break;
                    case "statdump":      // (p74, test) every stat GTA IV keeps, for the NIKO page: "stat i int f float", non-zero only
                        {
                            int n = a.Length > 1 ? int.Parse(a[1]) : 400;
                            for (int i = 0; i < n; i++)
                            {
                                int iv = 0; float fv = 0f;
                                try { iv = Function.Call<int>("GET_INT_STAT", i); } catch { }
                                try { fv = Function.Call<float>("GET_FLOAT_STAT", i); } catch { }
                                if (iv != 0 || fv != 0f) Log("stat " + i + " int " + iv + " float " + fv.ToString("0.###", CultureInfo.InvariantCulture));
                            }
                            Log("statdump done (" + n + ")");
                            break;
                        }
                    case "pcam":      // (p74, test) a still camera on Niko: pcam fwd right up lookUp fov (metres in his own frame)
                        {
                            Vector3 pp = me.Position; float h = me.Heading * (float)Math.PI / 180f;
                            float fx = -(float)Math.Sin(h), fy = (float)Math.Cos(h), rx = (float)Math.Cos(h), ry = (float)Math.Sin(h);
                            float fw = Fl(a[1]), rt = Fl(a[2]), up = Fl(a[3]), lu = Fl(a[4]), fov = a.Length > 5 ? Fl(a[5]) : 40f;
                            if (testCam == 0) { GTA.Native.Pointer cp = typeof(int); Function.Call("CREATE_CAM", 14, cp); testCam = (int)cp; }
                            Function.Call("SET_CAM_POS", testCam, pp.X + fx * fw + rx * rt, pp.Y + fy * fw + ry * rt, pp.Z + up);
                            Function.Call("POINT_CAM_AT_COORD", testCam, pp.X, pp.Y, pp.Z + lu);
                            Function.Call("SET_CAM_FOV", testCam, fov);
                            Function.Call("SET_CAM_ACTIVE", testCam, true); Function.Call("SET_CAM_PROPAGATE", testCam, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true);
                            Log("pcam " + testCam + " fwd " + F(fw) + " right " + F(rt) + " up " + F(up) + " fov " + F(fov));
                            break;
                        }
                    case "camoff":
                        if (testCam != 0) { try { Function.Call("SET_CAM_ACTIVE", testCam, false); Function.Call("SET_CAM_PROPAGATE", testCam, false); Function.Call("ACTIVATE_SCRIPTED_CAMS", false, false); Function.Call("DESTROY_CAM", testCam); } catch { } testCam = 0; }
                        break;
                    case "freeze": Function.Call("FREEZE_CHAR_POSITION", me, a.Length < 2 || a[1] != "0"); break;
                    case "pvis": Function.Call("SET_CHAR_VISIBLE", me, a.Length < 2 || a[1] != "0"); break;      // (p74, test) a clean plate behind him
                    case "nocops":      // (p74, test) the test save's wanted level keeps coming back: the police leave him alone for the shoot
                        Function.Call("SET_POLICE_IGNORE_PLAYER", Player, true); Function.Call("SET_WANTED_MULTIPLIER", 0.0f); Function.Call("CLEAR_WANTED_LEVEL", Player); break;
                    case "photocheck":      // (w1646, Nexus B6) did the game see a photo of the people round him? (what a mission asks)
                        {
                            int nP = 0, nYes = 0, nCam = 0; System.Text.StringBuilder pb = new System.Text.StringBuilder();
                            foreach (Ped pd in World.GetPeds(me.Position, 25f))
                            {
                                if (pd == null || !pd.Exists() || pd == me) continue; nP++;
                                bool ph = false; try { ph = Function.Call<bool>("HAS_CHAR_BEEN_PHOTOGRAPHED", pd); } catch { }
                                // (1210) what the missions really ask (TLAD stubbs3m1, IV gerry3c): is he in the phone camera's view
                                bool cv = false; try { cv = Function.Call<bool>("CELL_CAM_IS_CHAR_VISIBLE_NO_FACE_CHECK", pd); } catch { }
                                if (ph) nYes++; if (cv) nCam++; if (pb.Length < 600) pb.Append(" " + F(pd.Position.DistanceTo(me.Position)) + "m:" + (ph ? "YES" : "no") + (cv ? "/in-cam" : ""));
                            }
                            Log("photocheck: " + nYes + " of " + nP + " people near him photographed by the game, " + nCam + " in the phone camera's view:" + pb); break;
                        }
                    case "cops": Function.Call("SET_POLICE_IGNORE_PLAYER", Player, false); Function.Call("SET_WANTED_MULTIPLIER", 1.0f); try { Function.Call("SET_MAX_WANTED_LEVEL", 6); } catch { } break;      // (w1645) undo nocops for an arrest test
                    case "cleartasks": Function.Call("CLEAR_CHAR_TASKS_IMMEDIATELY", me); break;
                    // (p75, test) the PROGRESS cards' photos: a parked car, its siren and lights, a cash pickup, a gun, a free camera
                    case "pcar": pcarModel = a[1]; pcarF = Fl(a[2]); pcarR = Fl(a[3]); pcarH = Fl(a[4]); pcarC1 = a.Length > 5 ? int.Parse(a[5]) : -1; pcarC2 = a.Length > 6 ? int.Parse(a[6]) : -1; pcarUntil = now + 8; break;
                    case "siren": if (photoCar != null && photoCar.Exists()) Function.Call("SWITCH_CAR_SIREN", photoCar, a.Length < 2 || a[1] != "0"); break;
                    case "carlights": if (photoCar != null && photoCar.Exists()) Function.Call("FORCE_CAR_LIGHTS", photoCar, int.Parse(a[1])); break;
                    case "delcar": if (photoCar != null && photoCar.Exists()) try { photoCar.Delete(); } catch { } photoCar = null; break;
                    case "phone": Function.Call("TASK_USE_MOBILE_PHONE", me, a.Length < 2 || a[1] != "0"); break;
                    case "cash":
                        {
                            Vector3 pp = me.Position; float h = me.Heading * (float)Math.PI / 180f; float fw = Fl(a[2]), rt = a.Length > 3 ? Fl(a[3]) : 0f;
                            GTA.Native.Pointer pk = typeof(int);
                            Function.Call("CREATE_MONEY_PICKUP", pp.X - (float)Math.Sin(h) * fw + (float)Math.Cos(h) * rt, pp.Y + (float)Math.Cos(h) * fw + (float)Math.Sin(h) * rt, pp.Z - 0.9f, int.Parse(a[1]), true, pk);
                            Log("cash pickup " + (int)pk); break;
                        }
                    case "gun": Function.Call("GIVE_WEAPON_TO_CHAR", me, int.Parse(a[1]), a.Length > 2 ? int.Parse(a[2]) : 300, false); Function.Call("SET_CURRENT_CHAR_WEAPON", me, int.Parse(a[1]), true); break;
                    case "aim":
                        {
                            Vector3 pp = me.Position; float h = me.Heading * (float)Math.PI / 180f; float fw = Fl(a[1]), rt = Fl(a[2]), up = Fl(a[3]);
                            Function.Call("TASK_AIM_GUN_AT_COORD", me, pp.X - (float)Math.Sin(h) * fw + (float)Math.Cos(h) * rt, pp.Y + (float)Math.Cos(h) * fw + (float)Math.Sin(h) * rt, pp.Z + up, a.Length > 4 ? int.Parse(a[4]) : 20000); break;
                        }
                    case "ocam":      // camera and target both in Niko's own frame: ocam cf cr cu tf tr tu [fov]
                        {
                            Vector3 pp = me.Position; float h = me.Heading * (float)Math.PI / 180f;
                            float fx = -(float)Math.Sin(h), fy = (float)Math.Cos(h), rx = (float)Math.Cos(h), ry = (float)Math.Sin(h);
                            float cf = Fl(a[1]), cr = Fl(a[2]), cu = Fl(a[3]), tf = Fl(a[4]), tr = Fl(a[5]), tu = Fl(a[6]), fov = a.Length > 7 ? Fl(a[7]) : 40f;
                            if (testCam == 0) { GTA.Native.Pointer cp = typeof(int); Function.Call("CREATE_CAM", 14, cp); testCam = (int)cp; }
                            Function.Call("SET_CAM_POS", testCam, pp.X + fx * cf + rx * cr, pp.Y + fy * cf + ry * cr, pp.Z + cu);
                            Function.Call("POINT_CAM_AT_COORD", testCam, pp.X + fx * tf + rx * tr, pp.Y + fy * tf + ry * tr, pp.Z + tu);
                            Function.Call("SET_CAM_FOV", testCam, fov);
                            Function.Call("SET_CAM_ACTIVE", testCam, true); Function.Call("SET_CAM_PROPAGATE", testCam, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true);
                            Log("ocam " + F(cf) + " " + F(cr) + " " + F(cu) + " -> " + F(tf) + " " + F(tr) + " " + F(tu) + " fov " + F(fov)); break;
                        }
                    case "camobj":      // (w1636, tests: Nexus B19-3) a still camera on the nearest object of these models within 25 m (a TV)
                        {
                            Vector3 pp = me.Position; GTA.Object best = null; float bd = 25f; string bn = ""; int nAll = 0;
                            Dictionary<int, string> want = new Dictionary<int, string>();
                            float angOff = float.NaN; int w0 = 1;      // (w1636) "camobj @90 MODEL ..": the camera at that angle from the object's own heading (its screen side), not from his side
                            if (a.Length > 1 && a[1].StartsWith("@")) { angOff = Fl(a[1].Substring(1)); w0 = 2; }
                            for (int wi = w0; wi < a.Length; wi++) { try { want[new Model(a[wi]).Hash] = a[wi]; } catch { } }
                            System.Text.StringBuilder near = new System.Text.StringBuilder();
                            foreach (GTA.Object o in World.GetAllObjects())
                            {
                                if (o == null || !o.Exists()) continue; float d = o.Position.DistanceTo(pp); if (d > 25f) continue; nAll++;
                                int mh = 0; try { mh = o.Model.Hash; } catch { }
                                if (d < 9f && near.Length < 1500) near.Append(" " + mh.ToString("X8") + "@" + F(d));
                                string nm; if (want.TryGetValue(mh, out nm) && d < bd) { bd = d; best = o; bn = nm; }
                            }
                            if (best == null) { Log("camobj: none of " + (a.Length - 1) + " models within 25 m (" + nAll + " objects; within 9 m:" + near + ")"); break; }
                            Vector3 op = best.Position; Vector3 dir = pp - op; dir.Z = 0f; float dl = dir.Length(); if (dl < 0.01f) dir = new Vector3(0f, 1f, 0f); else dir = dir * (1f / dl);
                            float oh = 0f; try { oh = best.Heading; } catch { }
                            if (!float.IsNaN(angOff)) { float ra = (oh + angOff) * (float)Math.PI / 180f; dir = new Vector3(-(float)Math.Sin(ra), (float)Math.Cos(ra), 0f); }
                            if (testCam == 0) { GTA.Native.Pointer cp = typeof(int); Function.Call("CREATE_CAM", 14, cp); testCam = (int)cp; }
                            Function.Call("SET_CAM_POS", testCam, op.X + dir.X * 1.9f, op.Y + dir.Y * 1.9f, op.Z + 0.35f);
                            Function.Call("POINT_CAM_AT_COORD", testCam, op.X, op.Y, op.Z);
                            Function.Call("SET_CAM_FOV", testCam, 50f);
                            Function.Call("SET_CAM_ACTIVE", testCam, true); Function.Call("SET_CAM_PROPAGATE", testCam, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true);
                            Log("camobj: " + bn + " " + F(bd) + " m away at " + F(op.X) + " " + F(op.Y) + " " + F(op.Z) + ", its heading " + F(oh) + (float.IsNaN(angOff) ? "" : ", camera at " + F(angOff) + " from it")); break;
                        }
                    case "zoom": Zoom = Fl(a[1]); break;
                    case "drive": if (me.isInVehicle()) Function.Call("TASK_CAR_DRIVE_TO_COORD", me, me.CurrentVehicle, Fl(a[1]), Fl(a[2]), me.Position.Z, a.Length > 3 ? Fl(a[3]) : 14f, 0, 0, 2, 5f, 0); break;
                    case "stopdrive": Function.Call("CLEAR_CHAR_TASKS", me); break;
                    // (2026-12-09 test) walk in through a door: a teleport into an interior never crosses its portal, so GTA IV keeps the
                    // exterior (IS_INTERIOR_SCENE 0) - walking through the door switches it the way a player does
                    case "walk": Function.Call("TASK_GO_STRAIGHT_TO_COORD", me, Fl(a[1]), Fl(a[2]), a.Length > 3 ? Fl(a[3]) : me.Position.Z, 2, 45000); break;
                    case "inside": Log("inside: IS_INTERIOR_SCENE " + R0("IS_INTERIOR_SCENE") + " at " + F(me.Position.X) + " " + F(me.Position.Y) + " " + F(me.Position.Z)); break;
                    case "speed": if (me.isInVehicle()) Function.Call("SET_CAR_FORWARD_SPEED", me.CurrentVehicle, Fl(a[1])); break;
                    case "log": Log("test: " + lines[testLine]); break;
                }
                Log("test cmd: " + lines[testLine]);
            }
            catch (Exception ex) { Log("test cmd failed: " + lines[testLine] + " - " + ex.Message); }
        }
    }
    static float Fl(string s) { return float.Parse(s, CultureInfo.InvariantCulture); }
}
