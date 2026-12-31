// VI Safe for GTA IV (ScriptHookDotNet) - GTA 6's store safes (Project IV6 1.2, 2026-12-11).
// His ask: "add actual safe, with the same exact mini game as gta 6 that is either a bomb or you find a notes somewhere in that
// building you can always find the code on a note".
//   - THE SAFE: every shop (the GTA IV interior designs with a till: Russian shop, clothes shops, laundromats, Chinese takeaways,
//     TW@ cafes, Burger Shot, Cluckin' Bell, the diner, the sex shop...) has a safe in the back (scripts\VISafe.txt, baked from
//     the game's own collision by gta6_bundle\safes\bake_safes.py). At its front GTA 6's two prompts:
//       ENTER CODE (R / pad Y)        - a keypad: type the digits (0-9 / D-pad + A), Enter / A on OK; a wrong code flashes red.
//       PLANT EXPLOSIVE (hold E / LB)  - a charge on the door, BombSeconds to get clear, the door is blown, the police come.
//   - THE CODE: always on a note somewhere in the same building (a counter, a desk, a shelf - one of the baked spots, a new one
//     each time the safe is stocked). Walk up to it: READ THE NOTE (R / pad Y). Once found it shows in the box at the bottom
//     right whenever he is at the keypad (GTA 6). FOCUS (Caps Lock / pad L3 + R3, on foot, not aiming) marks the note for a
//     few seconds while he is in the shop.
//   - THE CASH: TakeMin - TakeMax, into VI Rob's bag (stash it like the till's cash) - or the wallet without VI Rob. Opened
//     in view of a clerk: a witness call. A visible explosive makes staff flee. The safe is stocked again after RestockMinutes.
// Settings: scripts\VISafe.ini (read again within 2 s of a change; Enabled = 0 removes every safe and note at once).
// Test hook: <game>\visafe_test.txt - list | go N | gonote | read | open | type 4821 | enter | bomb | take | code | props |
//   safemodel NAME | front +y|-y | door x y z | reset | focus | close | log
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class VISafe : Script
{
    // ------------------------------------------------------------------ settings
    bool Enabled = true, LogOn = true, Prompts = true, FocusOn = true, BagOn = true;
    // Project IV6 cabinet meshes, trim and hardware loaded through VIMinimap.asi's
    // definitions); the stock GB_safe01 stands in the same spot unseen for its collision. Without our models: GB_safe02 (brass wheel).
    string SafeModel = "vis_safe", DoorModel = "vis_safe_door", NoteModel = "GB_notes", BombModel = "EC_BOMB", ProxyModel = "GB_safe01", CashModel = "CJ_CASH_PILE_1";
    float FrontSign = -1f;                                      // which way the model's front faces: -1 = its -y, +1 = its +y
    Vector3 DoorHinge = new Vector3(-0.502160f, -0.505391f, 0f);      // the door's origin in the safe's model space (its hinge)
    float DoorOpenDeg = -100f, SpawnRange = 45f, UseRange = 1.6f, NoteRange = 1.6f;
    int TakeMin = 600, TakeMax = 2800, BombStars = 2, CodeStars = 1, CodeDigits = 4, RestockMinutes = 90;
    float BombSeconds = 5f, StaffRange = 9f;
    int CodeKey = 0x52, CodePad = 0x8000, BombKey = 0x45, BombPad = 0x0100, FocusKey = 0x14, FocusPad = 0x00C0;      // R / Y, E / LB, Caps / L3+R3

    // ------------------------------------------------------------------ the shops
    class Shop
    {
        public string[] noteRooms = new string[0]; public string id, design, room = ""; public int roomKey; public Vector3 safe; public float face; public Vector3[] notes;
        public int obj, door, note, bomb; public bool roomed, staffReacted;
        public int seed; public bool known; public long emptyUntil;      // emptyUntil: UTC ticks
        public bool open, blown; public float doorAng; public int cash;
        // (S3) the design's own spots; the game's transform of the interior he is in places them (placed = done)
        public int proxy; public int[] cashObj = new int[0]; public double flyAt = -1;
        public bool hasLocal, placed, turnChecked, noteChecked; public int fitTries, fitInt, noteSel = -1; public Vector3 origin, lsafe, lface; public Vector3[] lnotes = new Vector3[0], lstands = new Vector3[0], stands = new Vector3[0];
    }
    readonly List<Shop> shops = new List<Shop>();
    readonly Dictionary<string, Shop> byId = new Dictionary<string, Shop>();
    string dir, log, iniPath, stateFile, dataFile; DateTime iniStamp;
    readonly Stopwatch sw = Stopwatch.StartNew();
    double Now() { return sw.Elapsed.TotalSeconds; }
    readonly Random rnd = new Random();

    // ------------------------------------------------------------------ input
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [StructLayout(LayoutKind.Sequential)] struct XPad { public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [StructLayout(LayoutKind.Sequential)] struct XState { public uint packet; public XPad pad; }
    [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetStateRaw(uint index, out XState st);
    static int padSlot = -1, padScanTick;
    static uint XInputGetState(out XState st)
    {
        if (padSlot >= 0) { if (XInputGetStateRaw((uint)padSlot, out st) == 0) return 0; padSlot = -1; }
        st = new XState();
        if (padScanTick != 0 && unchecked(Environment.TickCount - padScanTick) < 2000) return 1167;
        padScanTick = Environment.TickCount; if (padScanTick == 0) padScanTick = 1;
        for (uint i = 0; i < 4; i++) if (XInputGetStateRaw(i, out st) == 0) { padSlot = (int)i; return 0; }
        return 1167;
    }
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id; bool padBroken, padSeen;
    bool Fg() { try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid == myPid; } catch { return false; } }
    ushort padNow, padPrev; readonly bool[] keyPrev = new bool[256], keyNow = new bool[256];
    void ReadInput()
    {
        padPrev = padNow; padNow = 0;
        if (!padBroken) { try { XState st; if (XInputGetState(out st) == 0) { padSeen = true; padNow = st.pad.buttons; } } catch { padBroken = true; } }
        bool fg = Fg();
        for (int k = 0; k < 256; k++) { keyPrev[k] = keyNow[k]; keyNow[k] = false; }
        if (!fg) return;
        foreach (int k in WATCH) keyNow[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
    }
    int[] WATCH = new int[0];
    void Watch() { List<int> l = new List<int> { 0x08, 0x0D, 0x25, 0x26, 0x27, 0x28, CodeKey & 255, BombKey & 255, FocusKey & 255 }; for (int k = 0x30; k <= 0x39; k++) l.Add(k); for (int k = 0x60; k <= 0x69; k++) l.Add(k); WATCH = l.ToArray(); }
    bool KeyHit(int vk) { return keyNow[vk & 255] && !keyPrev[vk & 255]; }
    bool KeyHeld(int vk) { return keyNow[vk & 255]; }
    bool PadHit(int mask) { return mask != 0 && (padNow & mask) == mask && (padPrev & mask) != mask; }
    bool PadDown(int mask) { return mask != 0 && (padNow & mask) == mask; }
    // the test hook's presses, seen as real ones for one frame
    readonly Queue<string> testPress = new Queue<string>(); string testNow = "";

    // ------------------------------------------------------------------ start
    public VISafe()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory;
        log = Path.Combine(dir, "scripts\\VISafe.log"); iniPath = Path.Combine(dir, "scripts\\VISafe.ini");
        stateFile = Path.Combine(dir, "scripts\\VISafe.state"); dataFile = Path.Combine(dir, "scripts\\VISafe.txt");
        try { File.Delete(log); } catch { }
        Log("start");
        LoadIni(); Watch(); LoadData(); LoadState();
        Interval = Enabled ? 0 : 250;
        Tick += OnTick;
    }
    void Log(string s) { if (!LogOn) return; try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }
    static string N(float v) { return v.ToString("0.##", CultureInfo.InvariantCulture); }
    static bool Fl(string s, out float f) { return float.TryParse(s, NumberStyles.Float, CultureInfo.InvariantCulture, out f); }

    void LoadIni()
    {
        try
        {
            iniStamp = File.Exists(iniPath) ? File.GetLastWriteTimeUtc(iniPath) : DateTime.MinValue;
            if (!File.Exists(iniPath)) return;
            foreach (string ln in File.ReadAllLines(iniPath))
            {
                string[] kv = ln.Split('='); if (kv.Length != 2) continue;
                string k = kv[0].Trim().ToLowerInvariant(), v = kv[1].Split(';')[0].Trim(); if (v.Length == 0) continue;
                int iv; float fv; bool b = v == "1" || v.ToLowerInvariant() == "true";
                bool hasI = v.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ? int.TryParse(v.Substring(2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out iv) : int.TryParse(v, out iv);
                bool hasF = Fl(v, out fv);
                switch (k)
                {
                    case "enabled": Enabled = b; break;
                    case "log": LogOn = b; break;
                    case "prompts": Prompts = b; break;
                    case "focus": FocusOn = b; break;
                    case "bag": BagOn = b; break;
                    case "safemodel": SafeModel = v; break;
                    case "doormodel": DoorModel = v; break;
                    case "notemodel": NoteModel = v; break;
                    case "bombmodel": BombModel = v; break;
                    case "proxymodel": ProxyModel = v; break;
                    case "cashmodel": CashModel = v; break;
                    case "takemin": if (hasI) TakeMin = Math.Max(0, iv); break;
                    case "takemax": if (hasI) TakeMax = Math.Max(TakeMin, iv); break;
                    case "bombstars": if (hasI) BombStars = Math.Max(0, Math.Min(6, iv)); break;
                    case "codestars": if (hasI) CodeStars = Math.Max(0, Math.Min(6, iv)); break;
                    case "codedigits": if (hasI) CodeDigits = Math.Max(3, Math.Min(6, iv)); break;
                    case "restockminutes": if (hasI) RestockMinutes = Math.Max(1, iv); break;
                    case "bombseconds": if (hasF) BombSeconds = Math.Max(2f, Math.Min(15f, fv)); break;
                    case "codekey": if (hasI) CodeKey = iv; break;
                    case "codepad": if (hasI) CodePad = iv; break;
                    case "bombkey": if (hasI) BombKey = iv; break;
                    case "bombpad": if (hasI) BombPad = iv; break;
                    case "focuskey": if (hasI) FocusKey = iv; break;
                    case "focuspad": if (hasI) FocusPad = iv; break;
                }
            }
        }
        catch (Exception ex) { Log("ini: " + ex.Message); }
    }
    double iniNext;
    bool IniChanged()
    {
        if (Now() < iniNext) return false; iniNext = Now() + 2.0;
        try { DateTime t = Disk.Same(iniPath, iniStamp) ? iniStamp : File.Exists(iniPath) ? File.GetLastWriteTimeUtc(iniPath) : DateTime.MinValue; if (t == iniStamp) return false; } catch { return false; }
        bool was = Enabled; LoadIni(); Watch();
        if (was && !Enabled) { DropAll(); CloseKeypad(false); Log("off"); }
        else if (!was && Enabled) Log("on");
        return true;
    }

    // ------------------------------------------------------------------ data + state
    void LoadData()
    {
        try
        {
            if (!File.Exists(dataFile)) { Log("no " + dataFile + " - no safes"); return; }
            foreach (string ln in File.ReadAllLines(dataFile))
            {
                if (ln.Length == 0 || ln[0] == '#') continue;
                string[] c = ln.Split('\t'); if (c.Length < 3) continue;
                string[] s = c[2].Split(' '); float x, y, z, h; if (s.Length < 4 || !Fl(s[0], out x) || !Fl(s[1], out y) || !Fl(s[2], out z) || !Fl(s[3], out h)) continue;
                List<Vector3> ns = new List<Vector3>();
                if (c.Length > 3) foreach (string q in c[3].Split(';')) { string[] p = q.Trim().Split(' '); float a, b2, d; if (p.Length == 3 && Fl(p[0], out a) && Fl(p[1], out b2) && Fl(p[2], out d)) ns.Add(new Vector3(a, b2, d)); }
                Shop sh = new Shop { id = c[0] + "#" + c[1], design = c[0], safe = new Vector3(x, y, z), face = h, notes = ns.ToArray(), seed = rnd.Next(1, int.MaxValue), room = c.Length > 4 ? c[4].Trim() : "" };
                if(c.Length>8)sh.noteRooms=c[8].Trim().Split(';');
                if (c.Length > 7)
                {
                    float[] o = Floats(c[5]), l = Floats(c[6]);
                    List<Vector3> lnn = new List<Vector3>(), ls = new List<Vector3>();
                    foreach (string q in c[7].Split(';')) { float[] v = Floats(q); if (v.Length == 5) { lnn.Add(new Vector3(v[0], v[1], v[2])); ls.Add(new Vector3(v[3], v[4], l.Length > 2 ? l[2] : 0f)); } }
                    if (o.Length == 3 && l.Length == 5 && lnn.Count == sh.notes.Length)
                    {
                        sh.hasLocal = true; sh.origin = new Vector3(o[0], o[1], o[2]); sh.lsafe = new Vector3(l[0], l[1], l[2]); sh.lface = new Vector3(l[3], l[4], 0f);
                        sh.lnotes = lnn.ToArray(); sh.lstands = ls.ToArray(); sh.stands = new Vector3[ls.Count];
                        for (int i = 0; i < ls.Count; i++) sh.stands[i] = BakeWorld(sh, ls[i]);
                    }
                }
                // The shared laundry display is a seat at +0.493, not a one-metre counter.
                // Correct both paths before interior resolution. Leave user-edited positions alone.
                if(sh.hasLocal && sh.design=="LAUNDRY_17x6"){
                    for(int j=0;j<sh.lnotes.Length;j++){
                        Vector3 n = sh.lnotes[j];
                        if(Math.Abs(n.X-2.313f)>.005f || Math.Abs(n.Y+7.652f)>.005f || Math.Abs(n.Z-1.054f)>.005f)continue;
                        sh.lnotes[j]=new Vector3(n.X,n.Y,.497f);
                        sh.notes[j]=new Vector3(sh.notes[j].X,sh.notes[j].Y,sh.origin.Z+.497f);
                    }
                }
                shops.Add(sh); byId[sh.id] = sh;
            }
            Log(shops.Count + " shops with a safe");
        }
        catch (Exception ex) { Log("data: " + ex.Message); }
    }
    void LoadState()
    {
        try
        {
            if (!File.Exists(stateFile)) return;
            foreach (string ln in File.ReadAllLines(stateFile))
            {
                string[] c = ln.Split('\t'); Shop sh; if (c.Length < 4 || !byId.TryGetValue(c[0], out sh)) continue;
                int sd; long eu; if (int.TryParse(c[1], out sd)) sh.seed = sd; sh.known = c[2] == "1"; if (long.TryParse(c[3], out eu)) sh.emptyUntil = eu;
            }
        }
        catch (Exception ex) { Log("state: " + ex.Message); }
    }
    void SaveState()
    {
        try
        {
            List<string> l = new List<string>();
            foreach (Shop sh in shops) l.Add(sh.id + "\t" + sh.seed + "\t" + (sh.known ? "1" : "0") + "\t" + sh.emptyUntil);
            File.WriteAllLines(stateFile, l.ToArray());
        }
        catch { }
    }
    bool Empty(Shop sh) { return sh.emptyUntil > DateTime.UtcNow.Ticks; }
    // the code and the note's spot follow the shop's seed (a new seed each restock): "you can always find the code on a note"
    int Code(Shop sh) { int lo = (int)Math.Pow(10, CodeDigits - 1), span = lo * 9; return lo + (int)((uint)(sh.seed * 2654435761u) % (uint)span); }
    int NoteBase(Shop sh) { return sh.notes.Length == 0 ? -1 : (int)((uint)(sh.seed ^ 0x5F3759DF) % (uint)sh.notes.Length); }
    int NoteIdx(Shop sh) { return sh.noteSel >= 0 && sh.noteSel < sh.notes.Length ? sh.noteSel : NoteBase(sh); }
    // (S22) the note on the game's own collision: the bake's furniture can sit a few cm off (or a turn off) in the game - once his
    // part of the city has collision (the floor under the safe is found), the day's spot is probed; on a top within 0.2 m the note
    // snaps onto it, on none the next spot that has one is used. Again after every move of the shop's spots and every restock.
    void CheckNote(Shop sh)
    {
        if (sh.noteChecked || sh.notes.Length == 0) return;
        Vector3 fp = FrontPoint(sh, 0.9f); if (Math.Abs(GroundAt(fp, sh.safe.Z + 1.0f) - sh.safe.Z) > 0.25f) return;      // (no collision here yet - probed in front of the safe: S25, at the safe itself its own top answered once it stood there, the sex shop's and Bada's notes were never checked)
        sh.noteChecked = true; int b = NoteBase(sh), pick = -1; string tried = "";
        for (int k = 0; k < sh.notes.Length; k++)
        {
            int i = (b + k) % sh.notes.Length; Vector3 v = sh.notes[i]; float gz = GroundAt(v, v.Z + 0.3f);
            tried += (tried.Length > 0 ? ", " : "") + i + ":" + N(gz - v.Z);
            if (Math.Abs(gz - v.Z) < 0.2f) { sh.notes[i] = new Vector3(v.X, v.Y, gz + 0.004f); pick = i; break; }
        }
        int was = NoteIdx(sh); sh.noteSel = pick;
        if (Alive(sh.note) && (pick != was || pick >= 0)) Del(ref sh.note);      // (made again next tick, on its top)
        Log("note of " + sh.id + ": " + (pick >= 0 ? "spot " + pick + " on its top" : "no spot on a top - left as baked") + " (top - note z: " + tried + ")");
    }
    void Restock(Shop sh) { sh.noteChecked = false; sh.noteSel = -1; sh.seed = rnd.Next(1, int.MaxValue); sh.known = false; sh.emptyUntil = 0; sh.staffReacted = false; sh.open = sh.blown = false; sh.doorAng = 0f; sh.cash = 0; sh.flyAt = -1; }

    // ------------------------------------------------------------------ objects
    int Hash(string m) { try { return Function.Call<int>("GET_HASH_KEY", m); } catch { return 0; } }
    // The layout reserves a 90 cm square and a full metre for the approach.
    // Scale individual instances, never shared prop models or archive data.
    const float Cabinet = .62f;
    int Make(string model, Vector3 at, float heading)
    {
        int h = Hash(model); if (h == 0) return 0;
        try
        {
            Function.Call("REQUEST_MODEL", h);
            if (!Function.Call<bool>("HAS_MODEL_LOADED", h)) return 0;
            GTA.Native.Pointer o = typeof(int);
            Function.Call("CREATE_OBJECT_NO_OFFSET", h, at.X, at.Y, at.Z, o, true);
            int obj = o; if (obj == 0) return 0;
            Function.Call("SET_OBJECT_HEADING", obj, heading);
            if (model!=NoteModel && !ArtAtWorldScale(model)) {
                try { Function.Call("SET_OBJECT_SCALE",obj,Cabinet); }
                catch(Exception ex) { Log("scale failed "+model+": "+ex.Message); Del(ref obj); return 0; }
            }
            Function.Call("FREEZE_OBJECT_POSITION", obj, true);
            return obj;
        }
        catch (Exception ex) { Log("create " + model + ": " + ex.Message); return 0; }
    }
    // (S3) the charge took the whole safe away (only the door may go): the body stays, whatever hits it
    void Sturdy(int obj)
    {
        if (obj == 0) return;
        try { Function.Call("SET_OBJECT_INVINCIBLE", obj, true); } catch { }
        try { Function.Call("SET_OBJECT_PROOFS", obj, true, true, true, true, true); } catch { }
        try { Function.Call("SET_OBJECT_DYNAMIC", obj, false); } catch { }
    }
    static void Del(ref int obj)
    {
        if (obj == 0) return;
        try { GTA.Native.Pointer o = typeof(int); o.Value = obj; Function.Call("DELETE_OBJECT", o); } catch { }
        obj = 0;
    }
    bool Alive(int obj) { try { return obj != 0 && Function.Call<bool>("DOES_OBJECT_EXIST", obj); } catch { return false; } }
    // the safe's model space -> world: its heading turns the model so that its front faces sh.face
    float ModelHeading(Shop sh) { return FrontSign < 0 ? sh.face + 180f : sh.face; }
    Vector3 Local(Shop sh, Vector3 m)
    {
        double r = ModelHeading(sh) * Math.PI / 180.0; float c = (float)Math.Cos(r), s = (float)Math.Sin(r);
        m*=Cabinet;
        return sh.safe + new Vector3(m.X * c - m.Y * s, m.X * s + m.Y * c, m.Z);
    }
    Vector3 FrontDir(Shop sh) { double r = sh.face * Math.PI / 180.0; return new Vector3(-(float)Math.Sin(r), (float)Math.Cos(r), 0f); }
    Vector3 FrontPoint(Shop sh, float d) { return sh.safe + FrontDir(sh) * d; }
    bool modelsChecked;
    // Project IV6 proprietary cabinet art. Geometry is already authored at the final world scale.
    bool tallArt;
    bool UsesTallArt(Shop sh)
    {
        return tallArt && SafeModel == "vis_safe" && DoorModel == "vis_safe_door"
            && (sh.design == "RUS_RETAIL_18x13" || sh.design == "CLOTH_RETAIL_CORN"
                || sh.design == "Bada" || sh.design == "LAUNDRY_17x6");
    }
    static bool ArtAtWorldScale(string name)
    {
        return name=="vis_safe" || name=="vis_safe_door" || name=="vis_safe_t" || name=="vis_safe_t_door";
    }
    Vector3 DisplayStack(Shop sh, Vector3 spot)
    {
        // Adjust only the visible stack's shelf height, leaving the episode art untouched.
        if (SafeModel == "vis_safe") spot.Z = UsesTallArt(sh) ? .794f : .651f;
        return Local(sh,spot);
    }
    void CheckModels()
    {   // our keypad safe needs VIMinimap.asi's definitions + update\VIModShop\IV\VIModShop.img (GTA IV only): without them (episodes), GTA IV's brass-wheel safe
        if (modelsChecked) return; modelsChecked = true;
        bool ours = SafeModel.ToLowerInvariant() == "vis_safe"; if (!ours) return;
        bool there = false; try { there = Function.Call<bool>("IS_MODEL_IN_CDIMAGE", Hash(SafeModel)) && Function.Call<bool>("IS_MODEL_IN_CDIMAGE", Hash(DoorModel)); } catch { }
        if (there) {
            try { tallArt = Function.Call<bool>("IS_MODEL_IN_CDIMAGE", Hash("vis_safe_t")) &&
                            Function.Call<bool>("IS_MODEL_IN_CDIMAGE", Hash("vis_safe_t_door")); }
            catch { tallArt=false; }
            Log("Cabinet artwork loaded, tall pair available " + tallArt); return;
        }
        SafeModel = "GB_safe02"; DoorModel = "GB_safe02_door"; ProxyModel = ""; DoorHinge = new Vector3(0.43f, -0.56f, 0.95f); DoorOpenDeg = 105f; FrontSign = -1f;
        Log("keypad safe models not found (VIMinimap.asi's definitions or update\\VIModShop missing) - GTA IV's GB_safe02 instead");
    }
    static readonly Vector3[] CashSpots = { new Vector3(-0.22f, 0.02f, 0.145f), new Vector3(0.0f, 0.1f, 0.145f), new Vector3(0.21f, -0.02f, 0.145f), new Vector3(0.05f, -0.12f, 0.145f) };
    void Spawn(Shop sh, Ped me)
    {
        CheckModels();
        if(!Alive(sh.obj)){
            Vector3 use=FrontPoint(sh,.85f);
            if(Math.Abs(GroundAt(use,sh.safe.Z+1.35f)-sh.safe.Z)>.22f)return;
        }
        if (!Alive(sh.obj)) { sh.obj = Make(UsesTallArt(sh) ? "vis_safe_t" : SafeModel, sh.safe, ModelHeading(sh)); sh.roomed = false; Sturdy(sh.obj); if (sh.obj != 0) Log("safe made scale " + N(Cabinet) + " art=" + (UsesTallArt(sh) ? "vis_safe_t" : SafeModel) + ": " + sh.id + " at " + N(sh.safe.X) + " " + N(sh.safe.Y) + " " + N(sh.safe.Z) + " facing " + N(sh.face)); }
        if (ProxyModel.Length > 0 && sh.obj != 0 && !Alive(sh.proxy))
        {   // the stock safe's collision, unseen
            sh.proxy = Make(ProxyModel, sh.safe, ModelHeading(sh)); Sturdy(sh.proxy); sh.roomed = false;
            try { if (sh.proxy != 0) Function.Call("SET_OBJECT_VISIBLE", sh.proxy, false); } catch (Exception ex) { Log("proxy: " + ex.Message); }
        }
        bool stocked = !Empty(sh) || sh.cash > 0;
        if (CashModel.Length > 0 && sh.obj != 0 && stocked && (sh.cashObj.Length == 0 || !Alive(sh.cashObj[0])))
        {   // the stacks inside (seen once the door is open)
            DelCash(sh); List<int> cs = new List<int>(); int n = 2 + (int)((uint)sh.seed % 3u);
            for (int i = 0; i < n && i < CashSpots.Length; i++) { int o = Make(CashModel, DisplayStack(sh, CashSpots[i]), ModelHeading(sh) + ((sh.seed >> i) % 30) - 15); if (o != 0) cs.Add(o); }
            sh.cashObj = cs.ToArray(); sh.roomed = false;
        }
        else if (!stocked && sh.cashObj.Length > 0) DelCash(sh);
        if (DoorModel.Length > 0 && !sh.blown && !Alive(sh.door) && sh.obj != 0)
        {
            sh.door = Make(UsesTallArt(sh) ? "vis_safe_t_door" : DoorModel, Local(sh, DoorHinge), ModelHeading(sh) + (sh.open ? DoorSwing() : 0f)); sh.roomed = false;
        }
        if (!sh.noteChecked && Player.Character.Position.DistanceTo(sh.safe) < 30f) CheckNote(sh);
        int ni = NoteIdx(sh);
        if (!Empty(sh) && ni >= 0 && !Alive(sh.note))
        {
            Vector3 np = sh.notes[ni];
            sh.note = Make(NoteModel, np, (sh.seed % 360)); sh.roomed = false;
        }
        if (!sh.roomed && (sh.obj != 0))
        {   // objects made by a script stay in the street's "room" - inside an interior GTA IV does not draw them: into the safe's
            // own room (its key = the hash of the room's name, baked) once he is inside the building, else into his room
            try
            {
                GTA.Native.Pointer kp = typeof(int); Function.Call("GET_KEY_FOR_CHAR_IN_ROOM", me, kp); int key = kp;
                if (key != 0 && me.Position.DistanceTo(sh.safe) < 25f)
                {
                    int rk = RoomKey(sh); if (rk != 0) key = rk;
                    // A receipt on the counter must still render from the
                    // sales floor when the cabinet is in the staff room.
                    if(sh.note!=0){
                        int nk=ni>=0 && ni<sh.noteRooms.Length?Hash(sh.noteRooms[ni]):0;
                        Function.Call("ADD_OBJECT_TO_INTERIOR_ROOM_BY_KEY",sh.note,nk!=0?nk:key);
                    }
                    List<int> all = new List<int> { sh.obj, sh.door, sh.bomb, sh.proxy }; all.AddRange(sh.cashObj);
                    foreach (int o in all) if (o != 0) Function.Call("ADD_OBJECT_TO_INTERIOR_ROOM_BY_KEY", o, key);
                    sh.roomed = true; Log("objects of " + sh.id + " put in room " + key.ToString("X8") + (rk != 0 ? " (" + sh.room + ")" : " (his room)"));
                }
            }
            catch (Exception ex) { sh.roomed = true; Log("room: " + ex.Message); }
        }
    }
    int RoomKey(Shop sh) { if (sh.roomKey == 0 && sh.room.Length > 0) sh.roomKey = Hash(sh.room); return sh.roomKey; }
    // ------------------------------------------------------------------ (S3) where: the design's spots through the interior's own transform
    // The bake turned each copy with one rotation convention; 12 of 24 copies came out right in the game, the rest stood outside their
    // building. Inside an interior the game says where it is (GET_OFFSET_FROM_INTERIOR_IN_WORLD_COORDS): the copy whose origin it
    // reports gets its safe and notes from that. Until then the baked spots stand (nothing is made before he is in the shop).
    static float[] Floats(string t) { List<float> r = new List<float>(); foreach (string q in t.Trim().Split(' ')) { float f; if (Fl(q, out f)) r.Add(f); } return r.ToArray(); }
    static float HeadingOf(Vector3 v) { return (float)(Math.Atan2(-v.X, v.Y) * 180.0 / Math.PI); }
    static Vector3 Turn(Vector3 l, float deg) { double r = deg * Math.PI / 180.0; float c = (float)Math.Cos(r), s = (float)Math.Sin(r); return new Vector3(l.X * c - l.Y * s, l.X * s + l.Y * c, l.Z); }
    float BakeYaw(Shop sh) { return sh.face - HeadingOf(sh.lface); }
    Vector3 BakeWorld(Shop sh, Vector3 l) { return sh.origin + Turn(l, BakeYaw(sh)); }
    Vector3 IntOff(int it, Vector3 l) { GTA.Native.Pointer v = typeof(Vector3); Function.Call("GET_OFFSET_FROM_INTERIOR_IN_WORLD_COORDS", it, l.X, l.Y, l.Z, v); return (Vector3)v; }
    // These exact shop copies have known world transforms. The object room is sometimes
    // different from the entrance (Bada). Only match a character in this interior.
    static bool MappedRetail(Shop sh)
    {
        switch(sh.id){
            case "RUS_RETAIL_18x13#0": case "K_CHINA_14x11#0": case "CLOTH_RETAIL_CORN#0":
            case "LAUNDRY_17x6#0": case "LAUNDRY_17x6#1": case "LAUNDRY_17x6#2":
            case "intcafe#0": case "intcafe#1": case "intcafe#2": case "Bada#0": return true;
            default:return false;
        }
    }
    int noOriginInterior;
    void CheckRetailRoom(int it, Ped me)
    {
        if(it==0 || it!=noOriginInterior)return;
        int key;
        try{GTA.Native.Pointer kp=typeof(int); Function.Call("GET_KEY_FOR_CHAR_IN_ROOM",me,kp); key=kp;}
        catch{return;}
        if(key==0)return;
        Vector3 player=me.Position;
        foreach(Shop sh in shops){
            if(!sh.hasLocal || !MappedRetail(sh) || sh.placed || sh.turnChecked)continue;
            bool bar=sh.id=="Bada#0";
            if(Math.Abs(player.Z-sh.origin.Z)>2.4f || sh.origin.DistanceTo(player)>(bar?28f:14f))continue;
            if(RoomKey(sh)!=key && !(bar && (uint)key==3760319085u))continue;
            // Spawn independently verifies a streamed floor by the cabinet on each scan.
            // A missing or decorative note surface must not block the room forever.
            sh.turnChecked=true; sh.placed=true; sh.fitInt=it;
            Log("mapped shop "+sh.id+" interior "+it.ToString("X")+" room "+key.ToString("X")+" confirmed, using authored transform");
        }
    }
    bool intOk = true; int lastInt; double intNext;
    void PlaceByGame(Ped me, double now) { PlaceByGame(me, now, false); }
    void PlaceByGame(Ped me, double now, bool force)
    {
        if (!intOk || (!force && now < intNext)) return; intNext = now + 0.5;
        int it = 0;
        try { GTA.Native.Pointer ip = typeof(int); Function.Call("GET_INTERIOR_FROM_CHAR", me, ip); it = ip; }
        catch (Exception ex) { intOk = false; Log("interior: " + ex.Message + " - baked spots only"); return; }
        if (force && it == 0) Log("interior: none for Niko here (GET_INTERIOR_FROM_CHAR 0)");
        if(it==0){lastInt=0;noOriginInterior=0;return;}
        if(!force && it==lastInt){CheckRetailRoom(it,me);return;}
        lastInt=it;noOriginInterior=0;
        Vector3 o;
        try { o = IntOff(it, Vector3.Zero); }
        catch (Exception ex) { intOk = false; Log("interior offset: " + ex.Message + " - baked spots only"); return; }
        Shop best = null; float bd = 1e9f; foreach (Shop q in shops) if (q.hasLocal && q.origin.DistanceTo(o) < bd) { bd = q.origin.DistanceTo(o); best = q; }
        if (best == null || bd > 2f) {
            if(Math.Abs(o.X)<.01f && Math.Abs(o.Y)<.01f && Math.Abs(o.Z)<.01f){
                noOriginInterior=it;
                CheckRetailRoom(it,me);
            }
            FitByCoords(it,me);
        }
        if (best == null || bd > 2f) Log("interior " + it.ToString("X") + ": its origin " + N(o.X) + " " + N(o.Y) + " " + N(o.Z) + " - the nearest shop's (" + (best != null ? best.id : "none") + ") is " + N(bd) + " m away" + (best != null ? " at " + N(best.origin.X) + " " + N(best.origin.Y) + " " + N(best.origin.Z) : ""));
        foreach (Shop sh in shops)
        {
            if (!sh.hasLocal || sh.origin.DistanceTo(o) > 2f) continue;
            Vector3 ws = IntOff(it, sh.lsafe), wf = IntOff(it, sh.lsafe + sh.lface) - ws;
            float moved = ws.DistanceTo(sh.safe);
            sh.safe = ws; sh.face = HeadingOf(wf);
            for (int i = 0; i < sh.notes.Length; i++) { sh.notes[i] = IntOff(it, sh.lnotes[i]); sh.stands[i] = IntOff(it, sh.lstands[i]); }
            sh.noteChecked = false; sh.noteSel = -1;
            if (!sh.placed || moved > 0.25f) { Drop(sh); Log("placed by the game: " + sh.id + " in interior " + it.ToString("X") + ", safe " + N(moved) + " m from the bake, facing " + N(sh.face)); }
            sh.placed = true;
        }
    }
    float DoorSwing() { return DoorOpenDeg; }
    // (S17/S18) the diner: the game gives no origin for its interior (0 0 0), and the bake's turn put both its notes - and where he
    // stands to read them - on the sidewalk behind the counter wall. So the copy's turn is asked of the game's own collision: four
    // turns, plain and mirrored, each scored by probing the ground (GET_GROUND_Z_FOR_3D_COORD) - a note must rest on a top at its
    // baked height, a stand point on the floor, the safe's square clear floor up to 1.5 m - and by GET_INTERIOR_AT_COORDS. The best
    // wins if it beats the bake clearly. Only once the probes reach collision (a few tries per visit), never from another interior.
    static Vector3 Mir(Vector3 l, bool m) { return m ? new Vector3(-l.X, l.Y, l.Z) : l; }
    Vector3 FitW(Shop sh, Vector3 l, float yaw, bool m) { return sh.origin + Turn(Mir(l, m), yaw); }
    float GroundAt(Vector3 q, float from)
    {
        try { Function.Call("REQUEST_COLLISION_AT_POSN", q.X, q.Y, q.Z); GTA.Native.Pointer gz = typeof(float); Function.Call("GET_GROUND_Z_FOR_3D_COORD", q.X, q.Y, from, gz); return gz; } catch { return -999f; }
    }
    bool InInterior(int it, Vector3 q)
    {
        try { GTA.Native.Pointer ip = typeof(int); Function.Call("GET_INTERIOR_AT_COORDS", q.X, q.Y, q.Z, ip); return (int)ip == it; } catch { return false; }
    }
    int FitScore(int it, Shop sh, float yaw, bool m, out int onTop)
    {
        int sc = 0; onTop = 0; float fz = sh.origin.Z + sh.lsafe.Z;
        Vector3 c = FitW(sh, sh.lsafe, yaw, m), fx = Turn(Mir(new Vector3(0.28f, 0f, 0f), m), yaw), fy = Turn(Mir(new Vector3(0f, 0.28f, 0f), m), yaw);
        Vector3[] sq = { c, c + fx + fy, c + fx - fy, c - fx + fy, c - fx - fy };
        foreach (Vector3 q in sq) if (Math.Abs(GroundAt(q, fz + 1.5f) - fz) < 0.2f) sc++;
        if (InInterior(it, c + new Vector3(0f, 0f, 0.6f))) sc++;
        for (int i = 0; i < sh.lnotes.Length; i++)
        {
            Vector3 n = FitW(sh, sh.lnotes[i], yaw, m);
            if (Math.Abs(GroundAt(n, n.Z + 0.3f) - n.Z) < 0.12f) { sc += 3; onTop++; }
            if (InInterior(it, n + new Vector3(0f, 0f, 0.2f))) sc++;
            if (i < sh.lstands.Length) { Vector3 st = FitW(sh, sh.lstands[i], yaw, m); if (Math.Abs(GroundAt(st, fz + 1.2f) - fz) < 0.25f) sc++; }
        }
        return sc;
    }
    void FitByCoords(int it, Ped me)
    {
        foreach (Shop sh in shops)
        {
            if (!sh.hasLocal || sh.turnChecked || sh.safe.DistanceTo(me.Position) > 30f) continue;
            if (noOriginInterior==it && MappedRetail(sh)) continue; // wait for exact room, never mirror a different copy
            float y0 = BakeYaw(sh); int top0, a = FitScore(it, sh, y0, false, out top0);
            float by = y0; bool bm = false; int bs = a, btop = top0; string all = "baked " + a;
            // (S19) the bake's turn is off by 180 for some copies (diner, Russian shop) and is the other way round (-yaw) for others
            // (laundry at 80, internet cafe at 72.5): every turn of both families, plain and mirrored
            for (int k = 1; k < 16; k++)
            {
                bool m = (k & 1) == 1; float yaw = ((k & 8) == 8 ? -y0 : y0) + 90f * ((k >> 1) & 3);
                int tp, sc = FitScore(it, sh, yaw, m, out tp); all += ", " + ((k & 8) == 8 ? "-" : "+") + (90 * ((k >> 1) & 3)) + (m ? "m" : "") + " " + sc;
                if (sc > bs || (sc == bs && tp > btop)) { bs = sc; by = yaw; bm = m; btop = tp; }
            }
            bool reached = top0 > 0 || btop > 0 || a > 0;
            if (sh.fitInt != it) { sh.fitInt = it; sh.fitTries = 0; }
            if (!reached) { if (++sh.fitTries < 6) lastInt = 0; continue; }      // (no collision under the probes yet: again in 0.5 s; given up for this visit after 6)
            // A clear patch of pavement alone is insufficient evidence.
            if(btop==0 || (top0==0 && bs<a+3)){
                if(++sh.fitTries<6)lastInt=0;
                continue;
            }
            sh.turnChecked = true;
            Log("interior " + it.ToString("X") + " (no origin): " + sh.id + " - scores " + all + (reached ? "" : " (no collision reached)"));
            if (bs < a + 3 || btop == 0) continue;
            Vector3 ws = FitW(sh, sh.lsafe, by, bm); float moved = ws.DistanceTo(sh.safe);
            sh.safe = ws; sh.face = HeadingOf(Turn(Mir(sh.lface, bm), by));
            for (int i = 0; i < sh.notes.Length && i < sh.lnotes.Length; i++) { sh.notes[i] = FitW(sh, sh.lnotes[i], by, bm); if (i < sh.lstands.Length && i < sh.stands.Length) sh.stands[i] = FitW(sh, sh.lstands[i], by, bm); }
            Drop(sh); sh.placed = true; sh.noteChecked = false; sh.noteSel = -1;
            Log("placed by its collision: " + sh.id + " yaw " + N(by) + " (baked " + N(y0) + ")" + (bm ? " mirrored" : "") + ", " + btop + " notes on a top, safe " + N(moved) + " m from the bake at " + N(ws.X) + " " + N(ws.Y) + " " + N(ws.Z) + ", facing " + N(sh.face));
        }
    }
    void Drop(Shop sh) { Del(ref sh.obj); Del(ref sh.door); Del(ref sh.note); Del(ref sh.bomb); Del(ref sh.proxy); DelCash(sh); sh.roomed = false; }
    void DelCash(Shop sh) { for (int i = 0; i < sh.cashObj.Length; i++) { int o = sh.cashObj[i]; Del(ref o); } sh.cashObj = new int[0]; }
    void DropAll() { foreach (Shop sh in shops) Drop(sh); }

    // ------------------------------------------------------------------ the frame
    enum Mode { Walk, Keypad, Planting, Fuse, Reading }
    Mode mode = Mode.Walk; Shop cur, near, noteShop; double modeAt, focusUntil, bombAt, holdStart = -1, feedUntil; string feed = "";
    string entry = ""; int sel = 1; double flashUntil; bool flashOk; int camId;
    void OnTick(object sender, EventArgs e) { try { Frame(); } catch (Exception ex) { Log("err " + ex.Message + " " + ex.StackTrace); } }
    bool lampReported;
    double scanNext, animNext;
    void Frame()
    {
        IniChanged();
        if (!Enabled) return;
        Ped me = Player.Character; if (me == null || !me.Exists()) return;
        ReadInput(); TestHook(me);
        testNow = testPress.Count > 0 ? testPress.Dequeue() : "";
        double now = Now();
        StaffTick(me,now);
        if (now >= scanNext)
        {   // spawn / drop by distance, restock the empty ones
            ReleaseOldRoom(me);
            scanNext = now + 0.5; PlaceByGame(me, now); Vector3 p = me.Position;
            foreach (Shop sh in shops)
            {
                float d = sh.safe.DistanceTo(p);
                // Wait for the actual room transform or the interior collision fit.
                // Never put a cabinet out in the street on a provisional rotation.
                if (d < SpawnRange && (sh.placed || sh.turnChecked || !sh.hasLocal)) Spawn(sh, me); else if (d > SpawnRange + 25f && (sh.obj != 0 || sh.note != 0)) Drop(sh);
                if (sh.emptyUntil != 0 && !Empty(sh) && d > SpawnRange) { Restock(sh); SaveState(); Log("restocked " + sh.id); }
            }
        }
        if (!me.isAlive || me.isInVehicle()) { if (mode != Mode.Walk) CloseKeypad(false); mode = Mode.Walk; UiClear(); return; }
        // the door swings open
        foreach (Shop sh in shops)
        {
            if (sh.open && !sh.blown && sh.door != 0 && Math.Abs(sh.doorAng) < Math.Abs(DoorSwing()))
            {   // (either way round: our door's hinge is on its left, GB_safe02's on its right)
                float step = 120f * 0.016f * 2f * Math.Sign(DoorSwing());
                sh.doorAng = Math.Abs(sh.doorAng + step) > Math.Abs(DoorSwing()) ? DoorSwing() : sh.doorAng + step;
                try { Function.Call("SET_OBJECT_HEADING", sh.door, ModelHeading(sh) + sh.doorAng); } catch { }
            }
            if (sh.flyAt >= 0 && sh.door != 0) DoorFly(sh, now);
        }
        near = Nearest(me); noteShop = NearNote(me);
        // The club's separate interior has almost no ambient fill. Give the
        // metalwork one warm local pool while facing it, including keypad view.
        Shop lit = mode == Mode.Keypad ? cur : near;
        if (lit != null && lit.id == "Bada#0" && lit.obj != 0 &&
            me.Position.DistanceTo(lit.safe) < 2.6f)
        {
            Vector3 face = FrontDir(lit);
            Vector3 lamp = FrontPoint(lit, .72f) + new Vector3(face.Y*.14f, -face.X*.14f, .94f);
            try { Function.Call("DRAW_LIGHT_WITH_RANGE", lamp.X, lamp.Y, lamp.Z, 255, 222, 188, 2.30f, 16f); }
            catch (Exception e) { if(!lampReported){lampReported=true;Log("Cabinet light failed "+e.Message);} }
        }
        if ((near != null || noteShop != null) && now >= animNext) { animNext = now + 3.0; try { Function.Call("REQUEST_ANIMS", "car_bomb"); Function.Call("REQUEST_ANIMS", "pickup_object"); } catch { } }
        switch (mode)
        {
            case Mode.Walk: Walk(me, now); break;
            case Mode.Keypad: KeypadTick(me, now); break;
            case Mode.Planting: if (now - modeAt > 1.6) { mode = Mode.Fuse; bombAt = now + BombSeconds; Log("charge planted, " + BombSeconds + " s"); } DrawUi(me, now); break;
            case Mode.Fuse: FuseTick(me, now); break;
            case Mode.Reading: if (now - modeAt > 3.2 || Act(CodeKey, CodePad, "read")) mode = Mode.Walk; DrawUi(me, now); break;
        }

        // the blast's shield off again
        if (proofUntil > 0 && now >= proofUntil) { proofUntil = -1; try { Function.Call("SET_CHAR_PROOFS", me, false, false, false, false, false); } catch { } }
    }
    double proofUntil = -1;
    bool Act(int key, int pad, string test) { return KeyHit(key) || PadHit(pad) || testNow == test; }
    Shop Nearest(Ped me)
    {
        Shop best = null; float bd = UseRange + 0.4f; Vector3 p = me.Position;
        foreach (Shop sh in shops)
        {
            if (sh.obj == 0) continue;
            Vector3 n=FrontDir(sh), delta=p-sh.safe;
            float depth=n.X*delta.X+n.Y*delta.Y;
            if(depth<0.22f || depth>2.0f || Math.Abs(n.X*delta.Y-n.Y*delta.X)>1.0f)continue;
            Vector3 f = FrontPoint(sh, 0.85f); float d = (float)Math.Sqrt((f.X - p.X) * (f.X - p.X) + (f.Y - p.Y) * (f.Y - p.Y));
            if (d < bd && Math.Abs(f.Z - p.Z) < 1.8f) { bd = d; best = sh; }
        }
        return best;
    }
    Shop NearNote(Ped me)
    {
        Vector3 p = me.Position;
        foreach (Shop sh in shops)
        {
            if (sh.note == 0 || Empty(sh)) continue; int ni = NoteIdx(sh); if (ni < 0) continue;
            Vector3 n = sh.notes[ni]; float d = (float)Math.Sqrt((n.X - p.X) * (n.X - p.X) + (n.Y - p.Y) * (n.Y - p.Y));
            if (d < NoteRange && Math.Abs(n.Z - p.Z) < 1.8f) return sh;
        }
        return null;
    }
    Shop InShop(Ped me) { foreach (Shop sh in shops) if (sh.obj != 0 && sh.safe.DistanceTo(me.Position) < 16f) return sh; return null; }

    void Walk(Ped me, double now)
    {
        bool aiming = false; try { aiming = Function.Call<bool>("IS_CHAR_SHOOTING", me) || Game.isGameKeyPressed(GameKey.Aim); } catch { }
        // focus: the note marked for a few seconds
        if (FocusOn && !aiming && (KeyHit(FocusKey) || PadHit(FocusPad) || testNow == "focus"))
        {
            Shop s = InShop(me); if (s != null && !s.known && !Empty(s)) { focusUntil = now + 6.0; Log("focus: the note of " + s.id + " marked"); }
        }
        if (noteShop != null && !noteShop.known)
        {
            Prompt("SAFE CODE", "READ THE NOTE", padSeen ? "Y" : "R", null, null);
            if (Act(CodeKey, CodePad, "read")) { try { Function.Call("TASK_PLAY_ANIM", me, "pickup_med", "pickup_object", 4.0f, 0, 0, 0, 0, 900); } catch { } noteShop.known = true; SaveState(); mode = Mode.Reading; modeAt = now; cur = noteShop; Feed("Safe code found: " + Code(noteShop)); Log("note read: " + noteShop.id + " code " + Code(noteShop)); try { Function.Call("PLAY_SOUND_FRONTEND", -1, "FRONTEND_MENU_SELECT_FORWARD"); } catch { } }
        }
        else if (near != null)
        {
            Shop sh = near;
            if (Empty(sh) && !sh.open) Prompt("SAFE", "EMPTY", "", null, null);
            else if (sh.open && sh.cash > 0) { Prompt("SAFE", "TAKE THE CASH", padSeen ? "Y" : "R", null, null); if (Act(CodeKey, CodePad, "take")) Take(me, sh); }
            else if (!sh.open)
            {
                Prompt("SAFE", "ENTER CODE", padSeen ? "Y" : "R", "PLANT EXPLOSIVE", padSeen ? "LB" : "E");
                if (Act(CodeKey, CodePad, "open")) OpenKeypad(me, sh, now);
                else
                {
                    bool hold = KeyHeld(BombKey) || PadDown(BombPad) || testNow == "bomb";
                    if (testNow == "bomb") holdStart = now - 1.0;
                    if (hold) { if (holdStart < 0) holdStart = now; if (now - holdStart > 0.8) { Plant(me, sh, now); holdStart = -1; } }
                    else holdStart = -1;
                }
            }
        }
        else holdStart = -1;
        DrawUi(me, now);
    }

    // ------------------------------------------------------------------ the keypad (GTA 6: the keys on the door, the code found in the box at the bottom right)
    static readonly string[] KEYS = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "DEL", "0", "OK" };
    void OpenKeypad(Ped me, Shop sh, double now)
    {
        cur = sh; mode = Mode.Keypad; modeAt = now; entry = ""; sel = 0; flashUntil = 0;
        try { Function.Call("SET_PLAYER_CONTROL", Player, false); } catch { }
        HudQuiet(true);
        try
        {   // face the door, the camera close on it
            Vector3 f = FrontPoint(sh, 0.85f); Function.Call("SET_CHAR_COORDINATES_NO_OFFSET", me, f.X, f.Y, me.Position.Z); me.Heading = sh.face + 180f;
            GTA.Native.Pointer cp = typeof(int); Function.Call("CREATE_CAM", 14, cp); camId = cp;
            if (camId != 0)
            {   // (S3: from 1.15 m the camera stood behind him - his jacket filled the view) GTA 6: the door square on, close, Niko out of
                // the frame (hidden while the keys are up, back on close)
                try { Function.Call("SET_CHAR_VISIBLE", me, false); hidMe = true; } catch { }
                Vector3 side = new Vector3(FrontDir(sh).Y, -FrontDir(sh).X, 0f);
                Vector3 cpos = FrontPoint(sh, 1.25f*Cabinet) + side * (0.12f*Cabinet) + new Vector3(0f, 0f, 0.95f*Cabinet), look = FrontPoint(sh, 0.45f*Cabinet) + new Vector3(0f, 0f, 0.55f*Cabinet);
                if(SafeModel=="vis_safe" && DoorModel=="vis_safe_door"){
                    // Frame the physical keypad and handle together. Leave the right
                    // side open for the interactive controls and the recovered note.
                    float panel=(UsesTallArt(sh)?1.0875f:1.235f)*Cabinet;
                    cpos=FrontPoint(sh,.836f)-side*.030f+new Vector3(0,0,panel+.078f);
                    look=FrontPoint(sh,.332f)-side*.151f+new Vector3(0,0,panel);
                }
                Function.Call("SET_CAM_POS", camId, cpos.X, cpos.Y, cpos.Z); Function.Call("POINT_CAM_AT_COORD", camId, look.X, look.Y, look.Z);
                CamRoom(me, sh, true);      // (S18: inside the diner the keypad camera showed the street through the wall - no room for its viewport)
                Function.Call("SET_CAM_FOV", camId, 50f); Function.Call("SET_CAM_ACTIVE", camId, true); Function.Call("SET_CAM_PROPAGATE", camId, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true);
            }
        }
        catch (Exception ex) { Log("keypad cam: " + ex.Message); }
        Log("keypad open at " + sh.id + (sh.known ? " (code known)" : " (no code)"));
    }
    bool hidMe;
    void CloseKeypad(bool keepMode)
    {
        if (hidMe) { try { Function.Call("SET_CHAR_VISIBLE", Player.Character, true); } catch { } hidMe = false; }
        if (camId != 0) CamRoom(Player.Character, null, false);
        if (camId != 0) { try { Function.Call("SET_CAM_ACTIVE", camId, false); Function.Call("SET_CAM_PROPAGATE", camId, false); Function.Call("ACTIVATE_SCRIPTED_CAMS", false, false); Function.Call("DESTROY_CAM", camId); } catch { } camId = 0; }
        try { Function.Call("SET_PLAYER_CONTROL", Player, true); } catch { }
        HudQuiet(false);
        if (!keepMode) mode = Mode.Walk;
    }
    // the keypad view is the door and the keys only (GTA 6): VI HUD steps aside (VI.Cinema), GTA IV's area / street names and cash too
    bool hudQuiet;
    void HudQuiet(bool on)
    {
        if (on == hudQuiet) return; hudQuiet = on;
        try { AppDomain.CurrentDomain.SetData("VI.Cinema", on); } catch { }
        try { Function.Call("DISPLAY_AREA_NAME", !on); } catch { }
        try { Function.Call("DISPLAY_CASH", !on); } catch { }
    }
    void KeypadTick(Ped me, double now)
    {
        Shop sh = cur; if (sh == null) { CloseKeypad(false); return; }
        if (flashUntil > 0 && now < flashUntil) { DrawUi(me, now); return; }
        if (flashUntil > 0) { flashUntil = 0; if (flashOk) { CloseKeypad(false); Opened(me, sh, false, now); return; } entry = ""; }
        string typed = null;
        for (int k = 0; k <= 9; k++) if (KeyHit(0x30 + k) || KeyHit(0x60 + k)) typed = k.ToString();
        if (testNow.StartsWith("key ")) typed = testNow.Substring(4);
        int r = sel / 3, c = sel % 3;
        if (KeyHit(0x26) || PadHit(0x0001)) r = (r + 3) % 4; if (KeyHit(0x28) || PadHit(0x0002)) r = (r + 1) % 4;
        if (KeyHit(0x25) || PadHit(0x0004)) c = (c + 2) % 3; if (KeyHit(0x27) || PadHit(0x0008)) c = (c + 1) % 3;
        if (r * 3 + c != sel) { sel = r * 3 + c; Click(); }
        if (PadHit(0x1000)) typed = KEYS[sel] == "DEL" ? "DEL" : KEYS[sel] == "OK" ? "OK" : KEYS[sel];
        if (KeyHit(0x0D) || testNow == "enter") typed = "OK";
        if (KeyHit(0x08)) typed = entry.Length == 0 ? "BACK" : "DEL";
        if (PadHit(0x2000) || testNow == "close") typed = "BACK";
        if (typed != null)
        {
            if (typed == "BACK") { CloseKeypad(false); Log("keypad closed"); return; }
            if (typed == "DEL") { if (entry.Length > 0) entry = entry.Substring(0, entry.Length - 1); Click(); }
            else if (typed == "OK") Check(sh, now);
            else if (entry.Length < CodeDigits) { entry += typed; Beep(); for (int i = 0; i < KEYS.Length; i++) if (KEYS[i] == typed) sel = i; if (entry.Length == CodeDigits) Check(sh, now); }
        }
        DrawUi(me, now);
    }
    void Check(Shop sh, double now)
    {
        flashOk = entry == Code(sh).ToString(); flashUntil = now + (flashOk ? 1.1 : 0.9);
        Log("code " + entry + (flashOk ? " - right, the safe opens" : " - wrong (it is " + Code(sh) + ")"));
        try { Function.Call("PLAY_SOUND_FRONTEND", -1, flashOk ? "FRONTEND_MENU_SELECT_FORWARD" : "FRONTEND_MENU_ERROR"); } catch { }
    }
    void Click() { try { Function.Call("PLAY_SOUND_FRONTEND", -1, "FRONTEND_MENU_NAVIGATE_UP_DOWN"); } catch { } }
    void Beep() { try { Function.Call("PLAY_SOUND_FRONTEND", -1, "FRONTEND_MENU_NAVIGATE_UP_DOWN"); } catch { } }

    // ------------------------------------------------------------------ the explosive
    void Plant(Ped me, Shop sh, double now)
    {
        cur = sh; mode = Mode.Planting; modeAt = now;
        ReactToSafe(me,sh,true,now);
        try { Vector3 f = FrontPoint(sh, 0.8f); me.Heading = sh.face + 180f; Function.Call("TASK_PLAY_ANIM", me, "car_set_bomb", "car_bomb", 4.0f, 0, 0, 0, 0, 1600); } catch { }      // GTA IV's own car-bomb planting
        Del(ref sh.bomb);
        Vector3 b = FrontPoint(sh, 0.62f*Cabinet) + new Vector3(0f, 0f, 0.95f*Cabinet);
        sh.bomb = Make(BombModel, b, sh.face); sh.roomed = false;
        if (sh.bomb != 0) { try { Function.Call("SET_OBJECT_ROTATION", sh.bomb, 90f, 0f, sh.face); } catch { } }
        Log("planting at " + sh.id);
    }
    double beepNext;
    void DoorFly(Shop sh, double now)
    {   // 0.7 s: off the hinge, out 1.6 m and up, tumbling, then flat on the floor in front of the safe
        float t = (float)Math.Min(1.0, (now - sh.flyAt) / 0.7);
        Vector3 h = Local(sh, DoorHinge); Vector3 f = FrontDir(sh);
        Vector3 p = h + f * (0.15f + 1.45f * t) + new Vector3(0f, 0f, 0.55f * (float)Math.Sin(Math.PI * t) + 0.04f * t);
        try { Function.Call("SET_OBJECT_COORDINATES", sh.door, p.X, p.Y, p.Z); Function.Call("SET_OBJECT_ROTATION", sh.door, -90f * t, 25f * (float)Math.Sin(Math.PI * t), ModelHeading(sh) + DoorSwing() * 0.4f * t); } catch { }
        if (t >= 1f) sh.flyAt = -1;
    }
    void FuseTick(Ped me, double now)
    {
        Shop sh = cur; if (sh == null) { mode = Mode.Walk; return; }
        double left = bombAt - now;
        if (now >= beepNext) { beepNext = now + Math.Max(0.15, Math.Min(1.0, left / 4.0)); try { Function.Call("PLAY_SOUND_FRONTEND", -1, "FRONTEND_MENU_NAVIGATE_UP_DOWN"); } catch { } }
        if (left <= 0)
        {
            Vector3 b = FrontPoint(sh, 0.6f*Cabinet) + new Vector3(0f, 0f, 0.9f*Cabinet);
            // (S1: GTA IV's grenade blast killed him 3.9 m away, behind the "GET CLEAR" card) clear of it = safe from it: a short
            // shield when he stepped back 2.4 m or more; next to the charge it hurts as it should
            float pd = me.Position.DistanceTo(b);
            if (pd > 2.4f) { try { Function.Call("SET_CHAR_PROOFS", me, true, true, true, true, true); proofUntil = now + 1.5; } catch { } }
            Log("boom, he is " + N(pd) + " m from the charge" + (pd > 2.4f ? " (clear)" : " (too close)"));
            try { Function.Call("ADD_EXPLOSION", b.X, b.Y, b.Z, 0, 2.5f, true, false, 0.6f); } catch (Exception ex) { Log("explosion: " + ex.Message); }
            Del(ref sh.bomb);
            if (sh.door != 0 && ProxyModel.Length > 0) { sh.flyAt = now; }      // our door: thrown by the script (no physics of its own)
            else if (sh.door != 0)
            {   // the door comes off
                try { Function.Call("FREEZE_OBJECT_POSITION", sh.door, false); Function.Call("SET_OBJECT_DYNAMIC", sh.door, true); Vector3 f = FrontDir(sh) * 9f; Function.Call("APPLY_FORCE_TO_OBJECT", sh.door, 1, f.X, f.Y, 2.5f, 0f, 0f, 0f, 0, 1, 1, 1); }
                catch (Exception ex) { Log("door off: " + ex.Message); Del(ref sh.door); }
            }
            sh.blown = true; mode = Mode.Walk;
            Opened(me, sh, true, now);
            Stars(BombStars); Log("blown: " + sh.id + ", " + BombStars + " stars");
            return;
        }
        DrawUi(me, now);
    }

    // ------------------------------------------------------------------ open, take
    void Opened(Ped me, Shop sh, bool bomb, double now)
    {
        sh.open = true; sh.cash = TakeMin + rnd.Next(Math.Max(1, TakeMax - TakeMin + 1));
        sh.emptyUntil = DateTime.UtcNow.AddMinutes(RestockMinutes).Ticks; SaveState();
        if (!bomb) ReactToSafe(me,sh,false,now);
        Feed(bomb ? "The safe is blown open" : "The safe is open");
    }
    static readonly string[] CLERKS = {
        "F_Y_FF_BURGER_R", "F_Y_FF_CLUCK_R", "F_Y_FF_RSCAFE", "F_Y_FF_TWCAFE", "F_Y_FF_WSPIZZA_R",
        "M_Y_FF_BURGER_R", "M_Y_FF_CLUCK_R", "M_Y_FF_RSCAFE", "M_Y_FF_TWCAFE", "M_Y_FF_WSPIZZA_R",
        "M_Y_SHOPASST_01", "F_Y_SHOP_03", "F_Y_SHOP_04", "F_O_BINCO", "M_Y_MODO", "M_Y_PERSEUS",
        "M_Y_VENDOR", "M_M_SELLER_01", "M_Y_CHINVEND_01", "M_M_STREETFOOD_01", "F_Y_BANK_01" };
    readonly List<int> staffModels = new List<int>();
    Ped caller;
    double phoneAt=-1, fallbackAt=-1;
    static int StaffRoom(Ped p) {
        GTA.Native.Pointer kp=typeof(int);
        Function.Call("GET_KEY_FOR_CHAR_IN_ROOM",p,kp);
        return (int)kp;
    }
    void ReactToSafe(Ped me, Shop sh, bool bomb, double now) {
        if (sh.staffReacted) return;
        try {
            if (Function.Call<bool>("GET_MISSION_FLAG")) return;
            if (staffModels.Count==0) foreach(string model in CLERKS) staffModels.Add(new Model(model).Hash);
            var staff=AppDomain.CurrentDomain.GetData("VI.IsShopClerk") as Converter<Ped,bool>;
            int room=StaffRoom(me);
            foreach (Ped p in World.GetPeds(sh.safe,StaffRange)) {
                if(p==null || !p.Exists() || p==me || !p.isAlive || p.isInVehicle())continue;
                if(!staffModels.Contains(p.Model.Hash) && (staff==null || !staff(p)))continue;
                if(room==0 || StaffRoom(p)!=room || !Function.Call<bool>("HAS_CHAR_SPOTTED_CHAR",p,me)) {
                    Log("clerk did not see safe theft at "+sh.id); continue;
                }
                if(bomb) {
                    Function.Call("TASK_SMART_FLEE_CHAR",p,me,65f,13000);
                    Log("clerk fleeing explosive at "+sh.id);
                } else {
                    Function.Call("TASK_TURN_CHAR_TO_FACE_CHAR",p,me);
                    if(CodeStars>0 && caller==null && Player.WantedLevel==0) {
                        caller=p; phoneAt=now+.7;
                        Log("clerk saw safe theft at "+sh.id+" - turning to call");
                    } else {
                        Function.Call("TASK_HANDS_UP",p,4500);
                        Log("clerk surrendering at "+sh.id);
                    }
                }
                sh.staffReacted=true;
            }
        }catch(Exception ex){Log("clerk reaction: "+ex.Message);}
    }
    void StaffTick(Ped me,double now) {
        if(caller==null)return;
        try {
            if(!me.isAlive || Function.Call<bool>("GET_MISSION_FLAG") || Function.Call<bool>("IS_PLAYER_BEING_ARRESTED")
                || !caller.Exists() || !caller.isAlive || Function.Call<bool>("HAS_CHAR_BEEN_DAMAGED_BY_CHAR",caller,me)) {
                caller=null;phoneAt=fallbackAt=-1;return;
            }
            if(phoneAt>=0 && now>=phoneAt) {
                phoneAt=-1;
                var report=AppDomain.CurrentDomain.GetData("VI.ShopCall") as Func<Ped,int,bool>;
                if(report!=null && report(caller,CodeStars)){caller=null;return;}
                Function.Call("TASK_USE_MOBILE_PHONE_TIMED",caller,6000);
                fallbackAt=now+6;
            }
            if(fallbackAt>=0 && now>=fallbackAt) {
                fallbackAt=-1; caller=null; Stars(CodeStars);Log("clerk completed call");
            }
        }catch(Exception ex){caller=null;phoneAt=fallbackAt=-1;Log("clerk call: "+ex.Message);}
    }
    void Take(Ped me, Shop sh)
    {
        if(sh.cash>0 && !sh.blown) ReactToSafe(me,sh,false,Now());
        int cash = sh.cash; sh.cash = 0;
        if(cash>0) try {
            var local=AppDomain.CurrentDomain.GetData("VI.SafeRecording") as Action<Ped>;
            if(local!=null) local(me);
        } catch {}
        DelCash(sh);
        try { Function.Call("TASK_PLAY_ANIM", me, "pickup_med", "pickup_object", 4.0f, 0, 0, 0, 0, 900); } catch { }
        bool bagged = false, handled = false;
        if (BagOn)
        {
            try { Converter<int, int> f = AppDomain.CurrentDomain.GetData("VI.BagAdd") as Converter<int, int>; if (f != null) { bagged = f(cash)>0; handled = true; } } catch { }
        }
        if (!handled) { try { Function.Call("ADD_SCORE", Player, cash); } catch { } }
        Feed("+$" + cash.ToString("N0", CultureInfo.InvariantCulture) + (bagged ? " in the bag" : ""));
        try { Function.Call("PLAY_SOUND_FRONTEND", -1, "FRONTEND_MENU_SELECT_FORWARD"); } catch { }
        Log("took $" + cash + " from " + sh.id + (bagged ? " (bag)" : " (wallet)"));
    }
    void Stars(int n)
    {
        if (n <= 0) return;
        try { if (Player.WantedLevel < n) { Function.Call("ALTER_WANTED_LEVEL", Player, n); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", Player); } } catch { }
    }
    void Feed(string s)
    {
        feed = s; feedUntil = Now() + 2.5;
        try
        {
            AppDomain d = AppDomain.CurrentDomain; object al = d.GetData("VIHud.Alive");
            if (al is int && Math.Abs(unchecked(Environment.TickCount - (int)al)) < 2000)
            { string q = d.GetData("VI.NoticeQ") as string; d.SetData("VI.NoticeQ", (q ?? "") + "SAFE|" + s.Replace("|", " ") + "\n"); d.SetData("VI.NoticeAt", Environment.TickCount); feedUntil = 0; }
        }
        catch { }
    }

    // ------------------------------------------------------------------ drawing (VI Minimap's renderer, layer 17)
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_UI(int slot, string cmds);
    // (S27) VI HUD's help box rides on the HUD pass: in a room where the game hides the radar (Bada's private room) it never
    // showed - our own prompt card then (an older VI Minimap without the export: trust VI HUD as before)
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_HudDrawn();
    static bool hdOk = true;
    static bool HudDrawn() { if (!hdOk) return true; try { return MM_HudDrawn() != 0; } catch { hdOk = false; return true; } }
    readonly System.Text.StringBuilder ui = new System.Text.StringBuilder(); bool uiOk = true, uiSent;
    void UP(float x, float y, float w, float h, int r, int g, int b, float a, float rad) { ui.Append("P ").Append(N(x)).Append(' ').Append(N(y)).Append(' ').Append(N(w)).Append(' ').Append(N(h)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(N(a)).Append(' ').Append(N(rad)).Append('\n'); }
    void UT(float x, float y, float cap, int r, int g, int b, float a, int align, string t) { ui.Append("T ").Append(N(x)).Append(' ').Append(N(y)).Append(' ').Append(N(cap)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(N(a)).Append(' ').Append(align).Append('|').Append(t.Replace('\n', ' ')).Append('\n'); }
    void UA(float cx, float cy, float rad, float th, float a0, float a1, int r, int g, int b, float a) { ui.Append("A ").Append(N(cx)).Append(' ').Append(N(cy)).Append(' ').Append(N(rad)).Append(' ').Append(N(th)).Append(' ').Append(N(a0)).Append(' ').Append(N(a1)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(N(a)).Append('\n'); }
    void UQ(int r, int g, int b, float a, float[] xy) { ui.Append("Q ").Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(N(a)).Append(' ').Append(xy.Length / 2); for (int i = 0; i < xy.Length; i++) ui.Append(' ').Append(N(xy[i])); ui.Append('\n'); }
    void UiClear() { if (uiSent && uiOk) { try { MM_UI(17, ""); } catch { } } uiSent = false; ui.Length = 0; }
    bool Hush() { if (hudQuiet) return false; try { object c = AppDomain.CurrentDomain.GetData("VI.Cinema"); if (c is bool && (bool)c) return true; } catch { } return false; }      // (our own keypad view sets it)
    string pTitle, pA, pAk, pB, pBk;
    void Prompt(string title, string a, string ak, string b, string bk) { pTitle = title; pA = a; pAk = ak; pB = b; pBk = bk; }
    static bool HudAlive() { try { object al = AppDomain.CurrentDomain.GetData("VIHud.Alive"); return al is int && Math.Abs(unchecked(Environment.TickCount - (int)al)) < 2000; } catch { return false; } }
    void DrawUi(Ped me, double now)
    {
        ui.Length = 0;
        // the prompts: GTA 6's help box (VI HUD) - two options on two lines, like the game's ENTER CODE / PLANT EXPLOSIVE
        if (pTitle != null && Prompts && mode == Mode.Walk)
        {
            bool held = holdStart > 0;
            string lines = "0.30||" + pTitle + "\n0.25|" + pAk + "|" + pA + "\n" + (pB != null ? "0.25|" + pBk + "|" + (held ? "KEEP HOLDING" : "HOLD TO " + pB) + "\n" : "");
            bool viaHud = false;
            if (HudAlive() && HudDrawn()) { try { AppDomain d = AppDomain.CurrentDomain; string q = d.GetData("VI.HelpQ") as string; d.SetData("VI.HelpQ", (q ?? "") + lines); viaHud = true; } catch { } }
            if (!viaHud) PromptCard();
        }
        pTitle = null;
        if (mode == Mode.Keypad && cur != null) DrawKeypad(now);
        if (mode == Mode.Reading && cur != null) DrawNote(cur, now);
        if (mode == Mode.Fuse || mode == Mode.Planting) DrawFuse(now);
        if (focusUntil > now) DrawFocus(me, now);
        if (feedUntil > now && feed.Length > 0) { UP(640f - 160f, 96f, 320f, 34f, 14, 14, 18, 0.80f, 9f); UT(640f, 113f, 10f, 245, 245, 247, 1f, 11, feed); }
        if (ui.Length == 0) { UiClear(); return; }
        if (!uiOk) { ui.Length = 0; return; }
        try { MM_UI(17, Hush() ? "" : ui.ToString()); uiSent = true; } catch (Exception ex) { uiOk = false; Log("MM_UI: " + ex.Message + " - no VI Minimap, game text only"); }
        ui.Length = 0;
    }
    void PromptCard()
    {
        float x = 900f, y = 470f, w = 240f;
        UP(x, y, w, 30f, 12, 14, 18, 0.86f, 8f); UT(x + 12f, y + 15f, 9f, 240, 240, 244, 1f, 10, pTitle);
        float yy = y + 34f;
        foreach (string[] o in new string[][] { new string[] { pAk, pA }, new string[] { pBk, pB } })
        {
            if (o[1] == null) continue;
            UP(x, yy, w, 28f, 12, 14, 18, 0.74f, 8f);
            if (o[0].Length > 0) { UP(x + 10f, yy + 6f, 8f + 7f * o[0].Length, 16f, 238, 238, 240, 0.96f, 4f); UT(x + 14f + 3.5f * o[0].Length, yy + 14f, 7.5f, 14, 14, 16, 1f, 1, o[0]); }
            UT(x + 26f + 7f * o[0].Length, yy + 14f, 8.5f, 232, 232, 236, 1f, 10, o[1]); yy += 32f;
        }
    }
    void DrawKeypad(double now)
    {
        Shop sh = cur;
        float px = 860f, py = 140f, pw = 250f, ph = 420f;
        UP(px, py, pw, ph, 12, 13, 16, 0.86f, 16f);
        UT(px + 20f, py + 24f, 9f, 150, 152, 160, 1f, 10, "SAFE");
        UT(px + 20f, py + 42f, 12f, 245, 245, 247, 1f, 10, "ENTER CODE");
        // the display
        bool fl = flashUntil > now; int dr = fl ? (flashOk ? 92 : 232) : 245, dg = fl ? (flashOk ? 214 : 84) : 245, db = fl ? (flashOk ? 120 : 84) : 247;
        UP(px + 18f, py + 62f, pw - 36f, 58f, 4, 5, 7, 0.95f, 10f);
        if (fl && !flashOk) UT(px + pw / 2f, py + 91f, 17f, dr, dg, db, 1f, 11, "ERROR");
        else if (fl && flashOk) UT(px + pw / 2f, py + 91f, 17f, dr, dg, db, 1f, 11, "OPEN");
        else
        {
            float sp = (pw - 60f) / CodeDigits;
            for (int i = 0; i < CodeDigits; i++)
            {
                float cx = px + 30f + sp * (i + 0.5f);
                if (i < entry.Length) UT(cx, py + 91f, 20f, 245, 245, 247, 1f, 11, entry[i].ToString());
                else UP(cx - 9f, py + 98f, 18f, 3f, 110, 112, 120, 1f, 1f);
            }
        }
        // the keys, 3 x 4
        float ks = 56f, gap = 14f, gx = px + (pw - (3 * ks + 2 * gap)) / 2f, gy = py + 138f;
        for (int i = 0; i < 12; i++)
        {
            int r = i / 3, c = i % 3; float x = gx + c * (ks + gap), y = gy + r * (ks + gap);
            bool on = i == sel; string k = KEYS[i];
            bool ok = k == "OK", del = k == "DEL";
            if (on) UP(x, y, ks, ks, 245, 245, 247, 0.97f, ks / 2f);
            else UP(x, y, ks, ks, 255, 255, 255, ok ? 0.16f : 0.09f, ks / 2f);
            int tr = on ? 16 : 245, tg = on ? 16 : 245, tb = on ? 18 : 247;
            if (ok && !on) { tr = 120; tg = 214; tb = 140; }
            UT(x + ks / 2f, y + ks / 2f, ok || del ? 9.5f : 15f, tr, tg, tb, 1f, ok || del ? 11 : 11, k);
        }
        // the keys he presses
        float hy = py + ph - 22f;
        UT(px + pw / 2f, hy, 7.5f, 160, 162, 170, 1f, 11, padSeen ? "D-PAD  SELECT    A  PRESS    B  BACK" : "0-9  TYPE    ENTER  OK    BACKSPACE  BACK");
        // GTA 6: the code he found on its note, right under the keys (S2: at the screen's corner GTA IV's area name wrote over it)
        float by = py + ph + 14f;
        if (sh.known) StickyBox(px + (pw - 190f) / 2f, by, 190f, 92f, Code(sh).ToString());
        else { float bx = px + (pw - 230f) / 2f; UP(bx, by, 230f, 52f, 12, 13, 16, 0.84f, 10f); UT(bx + 115f, by + 18f, 8f, 150, 152, 160, 1f, 11, "NO CODE FOUND"); UT(bx + 115f, by + 36f, 8.5f, 232, 232, 236, 1f, 11, "It is on a note in this building"); }
    }
    void StickyBox(float x, float y, float w, float h, string code)
    {   // a yellow sticky note, the digits written large
        UQ(0, 0, 0, 0.35f, new float[] { x + 4f, y + 6f, x + w + 4f, y + 2f, x + w + 6f, y + h + 4f, x + 6f, y + h + 8f });
        UQ(250, 216, 82, 1f, new float[] { x, y + 4f, x + w, y, x + w + 2f, y + h, x + 2f, y + h + 4f });
        UQ(236, 196, 60, 1f, new float[] { x, y + 4f, x + w, y, x + w, y + 14f, x, y + 18f });
        UT(x + 14f, y + 30f, 8f, 120, 92, 24, 1f, 10, "SAFE CODE");
        string sp = ""; foreach (char ch in code) sp += ch + " ";
        UT(x + w / 2f, y + 62f, 22f, 32, 44, 110, 1f, 11, sp.Trim());
    }
    void DrawNote(Shop sh, double now)
    {
        float a = (float)Math.Min(1.0, (now - modeAt) / 0.2);
        float w = 300f, h = 230f, x = 640f - w / 2f, y = 200f;
        UQ(0, 0, 0, 0.35f * a, new float[] { x + 6f, y + 10f, x + w + 6f, y + 2f, x + w + 10f, y + h + 6f, x + 10f, y + h + 14f });
        UQ(250, 216, 82, a, new float[] { x, y + 8f, x + w, y, x + w + 4f, y + h, x + 4f, y + h + 8f });
        UQ(236, 196, 60, a, new float[] { x, y + 8f, x + w, y, x + w, y + 26f, x, y + 34f });
        UT(x + 22f, y + 62f, 11f, 120, 92, 24, a, 10, "SAFE");
        string sp = ""; foreach (char ch in Code(sh).ToString()) sp += ch + " ";
        UT(x + w / 2f + 2f, y + 132f, 42f, 32, 44, 110, a, 11, sp.Trim());
        UT(x + w - 22f, y + 196f, 8.5f, 120, 92, 24, a, 12, "don't lose it again");
        UT(640f, y + h + 40f, 9f, 245, 245, 247, a, 11, "SAFE CODE FOUND");
    }
    void DrawFuse(double now)
    {
        double left = mode == Mode.Fuse ? Math.Max(0.0, bombAt - now) : BombSeconds;
        float cx = 640f, cy = 470f;
        UP(cx - 110f, cy - 34f, 220f, 68f, 12, 13, 16, 0.84f, 12f);
        UA(cx - 70f, cy, 20f, 4f, 0f, 360f, 70, 70, 76, 0.9f);
        UA(cx - 70f, cy, 20f, 4f, 0f, (float)(360.0 * left / BombSeconds) + 0.01f, 232, 84, 84, 1f);
        UT(cx - 70f, cy, 11f, 245, 245, 247, 1f, 11, ((int)Math.Ceiling(left)).ToString());
        UT(cx - 38f, cy - 9f, 12f, 245, 245, 247, 1f, 10, mode == Mode.Fuse ? "GET CLEAR" : "PLANTING");
        UT(cx - 38f, cy + 12f, 8f, 170, 172, 180, 1f, 10, "The police will come");
    }
    void DrawFocus(Ped me, double now)
    {   // the note marked: a white diamond over it, on screen
        Shop s = InShop(me); if (s == null || s.known) return; int ni = NoteIdx(s); if (ni < 0) return;
        Vector3 n = s.notes[ni] + new Vector3(0f, 0f, 0.25f);
        float sx, sy; if (!Project(n, out sx, out sy)) { FocusArrow(n, now); return; }
        float x = sx * 1280f, y = sy * 720f, r = 9f + 2f * (float)Math.Sin(now * 6.0);
        UQ(245, 245, 247, 0.95f, new float[] { x, y - r, x + r, y, x, y + r, x - r, y });
        UQ(232, 196, 60, 1f, new float[] { x, y - r * 0.55f, x + r * 0.55f, y, x, y + r * 0.55f, x - r * 0.55f, y });
        float ly = y - r - 12f;      // (S21: the white label alone was lost on light walls - a dark pill under it, the arrow's look)
        UQ(14, 14, 16, 0.66f, new float[] { x - 29f, ly - 8f, x + 29f, ly - 8f, x + 29f, ly + 8f, x - 29f, ly + 8f });
        UT(x, ly, 7f, 232, 196, 60, 1f, 11, "SAFE CODE");
    }
    // (1.2 polish) the note behind him or off to a side: an arrowhead at the edge of the screen, turned toward it (GTA 6's focus)
    void FocusArrow(Vector3 n, double now)
    {
        try
        {
            GTA.Native.Pointer c = typeof(int); Function.Call("GET_GAME_CAM", c); int cam = (int)c; if (cam == 0) return;
            GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float), rx = typeof(float), ry = typeof(float), rz = typeof(float);
            Function.Call("GET_CAM_POS", cam, x, y, z); Function.Call("GET_CAM_ROT", cam, rx, ry, rz);
            Vector3 d = n - new Vector3((float)x, (float)y, (float)z);
            double rel = HeadingOf(d) - (float)rz; while (rel > 180.0) rel -= 360.0; while (rel < -180.0) rel += 360.0;
            double a = rel * Math.PI / 180.0; float dx = -(float)Math.Sin(a), dy = -(float)Math.Cos(a);      // (screen: x right, y down; 0 = ahead = up)
            // (S21: the bare yellow head and its white label were lost on the diner's light walls) a dark disc with a white head in
            // it, and the label in a dark pill on the side toward the middle of the screen
            float cx = 640f + dx * 552f, cy = 360f + dy * 292f, px = -dy, py = dx, k = 1f + 0.08f * (float)Math.Sin(now * 6.0);
            float[] disc = new float[32]; for (int q = 0; q < 16; q++) { double t = q * Math.PI / 8.0; disc[q * 2] = cx + 17f * (float)Math.Cos(t); disc[q * 2 + 1] = cy + 17f * (float)Math.Sin(t); }
            UQ(14, 14, 16, 0.66f, disc);
            float[] head = { cx + dx * 10f * k, cy + dy * 10f * k, cx - dx * 6f * k + px * 9f * k, cy - dy * 6f * k + py * 9f * k, cx - dx * 2f * k, cy - dy * 2f * k, cx - dx * 6f * k - px * 9f * k, cy - dy * 6f * k - py * 9f * k };
            UQ(245, 245, 247, 1f, head);
            float lx = cx - dx * 10f, ly = dy > 0.55f ? cy - 30f : cy + 30f;      // (under the disc; over it when the arrow sits at the bottom)
            lx = Math.Max(40f, Math.Min(1240f, lx));
            UQ(14, 14, 16, 0.66f, new float[] { lx - 29f, ly - 8f, lx + 29f, ly - 8f, lx + 29f, ly + 8f, lx - 29f, ly + 8f });
            UT(lx, ly, 7f, 232, 196, 60, 1f, 11, "SAFE CODE");
        }
        catch { }
    }
    bool Project(Vector3 w, out float sx, out float sy)
    {
        sx = sy = 0f;
        try
        {
            GTA.Native.Pointer px = typeof(float), py = typeof(float);
            Function.Call("GET_VIEWPORT_POSITION_OF_COORD", w.X, w.Y, w.Z, 2, px, py);
            float a = px, b = py; if (a <= 0f || b <= 0f || a >= 1f || b >= 1f) return false;
            sx = a; sy = b; return true;
        }
        catch { return false; }
    }

    // ------------------------------------------------------------------ test hook
    double testNext; Vector3 propsAt;
    // ------------------------------------------------------------------ test helpers
    readonly List<Vector3> propPos = new List<Vector3>(); readonly List<float> propFace = new List<float>(); int lookCam;
    // (S9: a still camera in the diner showed only the sea - a script camera starts with no room, and while he is inside an
    // interior the streets around are not drawn) the camera gets his room (his own, else the shop's)
    void CamRoom(Ped me, Shop sh, bool on)
    {
        try
        {
            GTA.Native.Pointer vp = typeof(int); Function.Call("GET_GAME_VIEWPORT_ID", vp); int v = vp;
            GTA.Native.Pointer kp = typeof(int); Function.Call("GET_KEY_FOR_CHAR_IN_ROOM", me, kp); int key = kp;
            if (!on)
            {   // (S19: clearing it left the game camera in no room - the street showed through the diner walls behind the note card)
                if (key != 0) Function.Call("SET_ROOM_FOR_VIEWPORT_BY_KEY", v, key); else Function.Call("CLEAR_ROOM_FOR_VIEWPORT", v);
                restoredRoom=key;
                if (camRoomSaid++ < 6) Log("camera room back: viewport " + v + ", his room " + key.ToString("X")); return;
            }
            if (key == 0 && sh != null) key = RoomKey(sh);
            if (key != 0) Function.Call("SET_ROOM_FOR_VIEWPORT_BY_KEY", v, key);
            if (camRoomSaid++ < 6) Log("camera room: viewport " + v + ", room " + key.ToString("X"));
        }
        catch (Exception ex) { if (camRoomSaid++ < 6) Log("camera room: " + ex.Message); }
    }
    int camRoomSaid, restoredRoom;
    // The game normally follows room portals. After a scripted camera, a
    // direct move to another interior may keep the previous viewport room.
    // Release our override on exit. Never force a room during normal entry.
    void ReleaseOldRoom(Ped me)
    {
        if(restoredRoom==0 || camId!=0 || lookCam!=0) return;
        try {
            int current=StaffRoom(me);
            if(current==restoredRoom)return;
            restoredRoom=0;
            if(Function.Call<bool>("GET_MISSION_FLAG") || !Player.CanControlCharacter)return;
            GTA.Native.Pointer vp=typeof(int);
            Function.Call("GET_GAME_VIEWPORT_ID",vp);
            if(current==0) Function.Call("CLEAR_ROOM_FOR_VIEWPORT",(int)vp);
            else Function.Call("SET_ROOM_FOR_VIEWPORT_BY_KEY",(int)vp,current);
            restoredRoom=current;
            Log("keypad camera released on room change: "+current.ToString("X"));
        } catch(Exception ex){ restoredRoom=0; Log("camera release: "+ex.Message); }
    }
    void LookOff()
    {
        if (lookCam == 0) return;
        CamRoom(Player.Character, null, false);
        try { Function.Call("SET_CAM_ACTIVE", lookCam, false); Function.Call("SET_CAM_PROPAGATE", lookCam, false); Function.Call("ACTIVATE_SCRIPTED_CAMS", false, false); Function.Call("DESTROY_CAM", lookCam); } catch { }
        lookCam = 0;
    }
    // (S1: a straight teleport into the Russian shop dropped him through its floor twice - a shop floor that is only in the
    // interior's own collision is not there until the interior streams in) held still at the spot, the interior switched on,
    // the scene loaded, waiting for the floor; then his room set
    void TestTp(Ped me, Vector3 p, float heading, Shop sh)
    {
        try { Function.Call("FREEZE_CHAR_POSITION", me, true); } catch { }
        Function.Call("SET_CHAR_COORDINATES", me, p.X, p.Y, p.Z + 0.1f);
        int interior = 0;
        try { GTA.Native.Pointer ip = typeof(int); Function.Call("GET_INTERIOR_AT_COORDS", p.X, p.Y, p.Z + 0.6f, ip); interior = ip; if (interior != 0) Function.Call("ACTIVATE_INTERIOR", interior, true); } catch (Exception ex) { Log("tp interior: " + ex.Message); }
        // Test jumps use normal streaming. The loop below requests collision while the player is frozen.
        float gzv = 0f; int tr;
        for (tr = 0; tr < 50; tr++)
        {
            try { Function.Call("REQUEST_COLLISION_AT_POSN", p.X, p.Y, p.Z); GTA.Native.Pointer gz = typeof(float); Function.Call("GET_GROUND_Z_FOR_3D_COORD", p.X, p.Y, p.Z + 1.0f, gz); gzv = gz; } catch { }
            if (Math.Abs(gzv - p.Z) < 0.5f) break;
            Wait(100);
        }
        Function.Call("SET_CHAR_COORDINATES", me, p.X, p.Y, p.Z + 0.1f); me.Heading = heading;
        // Test-only: a jump skips the door that normally moves the camera into this room.
        if (sh != null && RoomKey(sh) != 0) { try { Function.Call("SET_ROOM_FOR_CHAR_BY_KEY", me, RoomKey(sh)); CamRoom(me,sh,false); } catch (Exception ex) { Log("tp room: " + ex.Message); } }
        if (tr >= 50) { for (int k = 0; k < 15; k++) { try { Function.Call("REQUEST_COLLISION_AT_POSN", p.X, p.Y, p.Z); } catch { } Wait(100); } Function.Call("SET_CHAR_COORDINATES", me, p.X, p.Y, p.Z + 0.1f); }      // (no floor found yet: held 1.5 s more for the room's collision - S6 fell out of the diner)
        try { Function.Call("FREEZE_CHAR_POSITION", me, false); } catch { }
        try { Function.Call("SET_CAM_BEHIND_PED", me); Function.Call("SET_GAME_CAM_PITCH", -8f); } catch { }      // (S25: the note card was shot over his chest - after a tp the game camera faced him; a player walks up with it behind)
        Log("test: tp - interior " + interior.ToString("X") + ", floor " + N(gzv) + " for " + N(p.Z) + " after " + tr + " tries" + (sh != null ? ", room " + sh.room : ""));
    }
    void TestHook(Ped me)
    {
        if (Now() < testNext) return; testNext = Now() + 0.25;
        string f = Path.Combine(dir, "visafe_test.txt"); if (!Disk.There(f)) return;
        string[] lines; try { lines = File.ReadAllLines(f); File.Delete(f); } catch { return; }
        foreach (string raw in lines)
        {
            string[] a = raw.Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue;
            Log("test: " + raw.Trim());
            switch (a[0])
            {
                case "list": for (int i = 0; i < shops.Count; i++) Log("  " + i + " " + shops[i].id + " safe " + N(shops[i].safe.X) + " " + N(shops[i].safe.Y) + " " + N(shops[i].safe.Z) + " face " + N(shops[i].face) + ", " + shops[i].notes.Length + " notes, code " + Code(shops[i]) + (shops[i].known ? " known" : "") + (Empty(shops[i]) ? " EMPTY" : "")); break;
                case "go":
                case "stepto":      // (S25 test) straight back from the safe, no floor search: goid into a no-origin room takes ~10 s,
                {                   // and the charge's countdown stood still for it (the shots caught the street, not the blast)
                    Shop sh = cur; if (sh == null) break; float d = a.Length > 1 && Fl(a[1], out d) ? d : 3f; Vector3 p = FrontPoint(sh, d);
                    Function.Call("SET_CHAR_COORDINATES", me, p.X, p.Y, sh.safe.Z + 0.1f); me.Heading = sh.face + 180f;
                    Log("test: stepped to " + N(d) + " m in front of the safe of " + sh.id); break;
                }
                case "goid":
                {
                    Shop sh = null; int gi;
                    if (a[0] == "go" && a.Length > 1 && int.TryParse(a[1], out gi) && gi >= 0 && gi < shops.Count) sh = shops[gi];
                    if (a[0] == "goid" && a.Length > 1) byId.TryGetValue(a[1], out sh);
                    if (sh == null) break; cur = sh;
                    float d = a.Length > 2 && Fl(a[2], out d) ? d : 1.4f;
                    Vector3 p = FrontPoint(sh, d);
                    TestTp(me, p, sh.face + 180f, sh);
                    if (!sh.placed && sh.hasLocal && intOk)
                    {   // inside? the game places the shop's spots; not inside: the baked turn was the wrong one - the other way round
                        lastInt = 0; intNext = 0; Wait(600); PlaceByGame(me, Now(), true);
                        if (!sh.placed)
                        {
                            float yaw = -BakeYaw(sh); Vector3 alt = sh.origin + Turn(sh.lsafe, yaw) + Turn(sh.lface, yaw) * d;
                            Log("test: not inside at the baked spot - trying the copy turned the other way"); TestTp(me, alt, HeadingOf(Turn(sh.lface, yaw)) + 180f, sh);
                            lastInt = 0; intNext = 0; Wait(600); PlaceByGame(me, Now(), true);
                        }
                        p = FrontPoint(sh, d); TestTp(me, p, sh.face + 180f, sh);      // (placed or not: back in front of the safe that is there - S6 left him at the turned copy, out of reach)
                        Log("test: " + sh.id + (sh.placed ? " placed by the game" : " NOT placed (no interior here)"));
                    }
                    Log("test: at " + sh.id + ", " + N(d) + " m in front of its safe (code " + Code(sh) + ")"); break;
                }
                case "gonote":
                {
                    Shop sh = cur; if (sh == null) break; int ni = NoteIdx(sh); if (ni < 0) { Log("test: no note spot"); break; }
                    Vector3 n = sh.notes[ni]; Vector3 p = me.Position; Vector3 dlt = new Vector3(p.X - n.X, p.Y - n.Y, 0f); float l = dlt.Length(); if (l < 0.01f) dlt = new Vector3(0f, -1f, 0f); else dlt *= 1f / l;
                    float back = a.Length > 1 && Fl(a[1], out back) ? back : 1.0f;
                    Vector3 s = n + dlt * back; s.Z = sh.safe.Z;
                    if (sh.hasLocal && ni < sh.stands.Length) { s = sh.stands[ni]; s.Z = sh.safe.Z; }      // (S3: "back from the note" stood him outside the diner)
                    TestTp(me, s, (float)(Math.Atan2(-(n.X - s.X), n.Y - s.Y) * 180.0 / Math.PI), sh);
                    Log("test: by the note of " + sh.id + " at " + N(n.X) + " " + N(n.Y) + " " + N(n.Z)); break;
                }
                case "read": case "open": case "enter": case "take": case "bomb": case "focus": case "close": testPress.Enqueue(a[0]); break;
                case "look":
                {   // look safe|note|prop N [dist] [height] [angle] [fov] : a still camera on it (angle 0 = straight in front of it); look off
                    if (a.Length < 2 || a[1] == "off") { LookOff(); break; }
                    int o = 2; Vector3 t; float fwdH;
                    if (a[1] == "safe" && cur != null) { t = cur.safe + new Vector3(0f, 0f, 0.49f*Cabinet); fwdH = cur.face; }
                    else if (a[1] == "note" && cur != null && NoteIdx(cur) >= 0)
                    {   // (S7) angle 0 = on the side he reads it from (its stand point; else the safe's side) - the safe's own facing put the
                        // camera outside the diner, and so did the safe's side (S8: the note is on a booth table by the window)
                        int nix = NoteIdx(cur); t = cur.notes[nix];
                        Vector3 frm = cur.hasLocal && nix < cur.stands.Length ? cur.stands[nix] : cur.safe; float dx = frm.X - t.X, dy = frm.Y - t.Y;
                        fwdH = (float)(Math.Atan2(-dx, dy) * 180.0 / Math.PI);
                    }
                    else if (a[1] == "prop" && a.Length > 2) { int pi; if (!int.TryParse(a[2], out pi) || pi < 0 || pi >= propPos.Count) break; t = propPos[pi] + new Vector3(0f, 0f, 0.6f); fwdH = propFace[pi]; o = 3; }
                    else break;
                    float dist, hgt, ang, fov;
                    if (!(a.Length > o && Fl(a[o], out dist))) dist = 2.0f; if (!(a.Length > o + 1 && Fl(a[o + 1], out hgt))) hgt = 0.6f;
                    if (!(a.Length > o + 2 && Fl(a[o + 2], out ang))) ang = 0f; if (!(a.Length > o + 3 && Fl(a[o + 3], out fov))) fov = 50f;
                    double r = (fwdH + ang) * Math.PI / 180.0; Vector3 cp = t + new Vector3(-(float)Math.Sin(r) * dist, (float)Math.Cos(r) * dist, hgt);
                    try
                    {
                        if (lookCam == 0) { GTA.Native.Pointer cq = typeof(int); Function.Call("CREATE_CAM", 14, cq); lookCam = cq; }
                        if (lookCam != 0)
                        {
                            Function.Call("SET_CAM_POS", lookCam, cp.X, cp.Y, cp.Z); Function.Call("POINT_CAM_AT_COORD", lookCam, t.X, t.Y, t.Z); CamRoom(me, cur, true);
                            Function.Call("SET_CAM_FOV", lookCam, fov); Function.Call("SET_CAM_ACTIVE", lookCam, true); Function.Call("SET_CAM_PROPAGATE", lookCam, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true);
                        }
                    }
                    catch (Exception ex) { Log("look: " + ex.Message); }
                    break;
                }
                case "type": if (a.Length > 1) foreach (char ch in (a[1] == "code" && cur != null ? Code(cur).ToString() : a[1])) testPress.Enqueue("key " + ch); break;
                case "code": if (cur != null) Log("test: code of " + cur.id + " = " + Code(cur) + (cur.known ? " (known)" : "")); break;
                case "know": if (cur != null) { cur.known = true; SaveState(); } break;
                case "reset": foreach (Shop sh in shops) { Drop(sh); Restock(sh); } SaveState(); Log("test: every safe stocked again"); break;
                case "safemodel": if (a.Length > 1) { SafeModel = a[1]; DoorModel = a.Length > 2 ? (a[2] == "-" ? "" : a[2]) : ""; DropAll(); } break;
                case "front": FrontSign = a.Length > 1 && a[1] == "+y" ? 1f : -1f; DropAll(); break;
                case "door": { float x, y, z; if (a.Length > 3 && Fl(a[1], out x) && Fl(a[2], out y) && Fl(a[3], out z)) { DoorHinge = new Vector3(x, y, z); foreach (Shop sh in shops) Del(ref sh.door); } break; }
                case "notemodel": if (a.Length > 1) { NoteModel = a[1]; foreach (Shop sh in shops) Del(ref sh.note); } break;
                case "props":
                {   // the candidate models in a row in front of him, each 1.6 m apart
                    string[] ms = a.Length > 1 ? raw.Trim().Substring(6).Split(' ') : new string[] { "GB_safe01", "GB_safe02", "GB_notes", "KM_NoteBookA", "EC_BOMB", "CJ_MINI_BOMB" };
                    Vector3 fw = me.Direction; Vector3 rt = new Vector3(fw.Y, -fw.X, 0f); Vector3 o = me.Position + fw * 3.0f;
                    o.Z = me.Position.Z - 1.0f; propsAt = o;
                    for (int i = 0; i < ms.Length; i++)
                    {
                        Vector3 at = o + rt * ((i - (ms.Length - 1) / 2f) * 1.6f);
                        int h = Hash(ms[i]); Function.Call("REQUEST_MODEL", h);
                        for (int t = 0; t < 40 && !Function.Call<bool>("HAS_MODEL_LOADED", h); t++) Wait(50);
                        int obj = Make(ms[i], at, me.Heading + 180f); Log("test: prop " + ms[i] + (obj != 0 ? " made" : " NOT made"));
                        propPos.Add(at); propFace.Add(me.Heading + 180f);
                    }
                    break;
                }
                case "log": LogOn = true; break;
            }
        }
    }
}
