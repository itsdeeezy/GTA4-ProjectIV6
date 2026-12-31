// VI Trunk for GTA IV (ScriptHookDotNet) - GTA 6's loadout rules and the car trunk (GTA 6 bundle, 2026-11-25):
//   - on you: two sidearms (the pistol and SMG slots) and two long guns (shotgun / rifle / sniper / heavy) at most. A third
//     long gun goes into the trunk of your car (the last car you drove), or into the next car you drive when yours is gone.
//   - at the back of a car you drove, on foot: E (pad: A) opens its trunk. Weapons kept there (take one, stash one, swap the
//     one in that slot), up to five outfits (keep what you wear, put one on). Capacity by car: sports 2, cars 4, SUVs / vans /
//     pickups 6 (GTA 6: a sports car's trunk 2, a pickup bed 6). Up / down choose, E / Enter / A confirm, Backspace / B back.
//   - trunks are kept per car (model + colour) in scripts\VITrunk.state: the car at your safehouse keeps its loadout.
//   - GTA 6's car card: getting in a car shows its name and Speed / Acceleration / Braking / Handling out of 10 (ranked
//     against every car in the game's own handling.dat) and its trunk size, for a few seconds (needs VI HUD's VIMinimap.asi).
// Settings: scripts\VITrunk.ini (Enabled, CarryLimit, LongGuns, UseKey). Test hook: <game>\vitrunk_test.txt.
using System;
using System.IO;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class VITrunk : Script
{
    static int ridPtr = -1, ridLast = -1;
    static int ScreenRid()
    {
        try
        {
            if (ridPtr < 0)
            {
                ridPtr = 0;
                int b = Process.GetCurrentProcess().MainModule.BaseAddress.ToInt32();
                if (Marshal.ReadByte((IntPtr)(b + 0x78286E)) == 0xA1 && Marshal.ReadInt32((IntPtr)(b + 0x78286F)) == b + 0xD8D804) ridPtr = b + 0xD8D804;
            }
            if (ridPtr == 0) return 8;
            int vp = Marshal.ReadInt32((IntPtr)ridPtr); if (vp == 0) return ridLast >= 0 ? ridLast : 8;
            int id = Marshal.ReadInt32((IntPtr)(vp + 0x540));
            if (id < 0 || id > 255) return ridLast >= 0 ? ridLast : 8;
            ridLast = id; return id;
        }
        catch { ridPtr = 0; return 8; }
    }
    // ------------------------------------------------------------------ settings
    bool Enabled = true, CarryLimit = true; int LongGuns = 2, UseKey = 0x45; const int MaxOutfits = 5;
    // long guns (shotgun, rifle, sniper and heavy slots, the episodes' ones too)
    static readonly int[] LONG = { 10, 11, 22, 26, 30, 31, 14, 15, 34, 16, 17, 35, 18, 21 };
    static readonly WeaponSlot[] LSLOT = { WeaponSlot.Shotgun, WeaponSlot.Rifle, WeaponSlot.Sniper, WeaponSlot.Heavy };
    // (1207b, Nexus bug 1187891: "SMG visible to cops but cannot be stowed to a trunk") the sidearms in the SMG slot.
    // They can be stowed in a trunk like a long gun, but they never count against LongGuns (the carry limit must not
    // confiscate the sidearm of an existing save) and they always come back into the SMG slot, never the shotgun one.
    static readonly int[] POCKET = { 12, 13, 32, 33 };

    class Gun { public int type, ammo; }
    class Outfit { public int model; public int[] d = new int[9], t = new int[9]; }
    class Trunk { public List<Gun> guns = new List<Gun>(); public List<Outfit> outfits = new List<Outfit>(); }
    readonly Dictionary<string, Trunk> trunks = new Dictionary<string, Trunk>();
    readonly List<Gun> pending = new List<Gun>();               // stored while no car of yours was around: into the next car
    readonly List<Vehicle> driven = new List<Vehicle>();         // cars driven this session (their trunks open)
    Vehicle lastCar; readonly Dictionary<int, double> gotAt = new Dictionary<int, double>();     // long gun type -> when first carried

    readonly string dir, stateFile, log;
    readonly Stopwatch sw = Stopwatch.StartNew();
    bool open; int page, cursor; Vehicle atCar; string note = ""; double noteUntil, lastScan, lastLimit; bool menuSaid;
    bool[] prev = new bool[4];

    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] static extern IntPtr GetModuleHandleA(string name);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [StructLayout(LayoutKind.Sequential)] struct XPad { public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [StructLayout(LayoutKind.Sequential)] struct XState { public uint packet; public XPad pad; }
    [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetStateRaw(uint index, out XState st);
    static int padSlotAny = -1, padScanTick;
    static uint XInputGetState(out XState st)
    {
        if (padSlotAny >= 0) { if (XInputGetStateRaw((uint)padSlotAny, out st) == 0) return 0; padSlotAny = -1; }
        st = new XState();
        if (padScanTick != 0 && unchecked(Environment.TickCount - padScanTick) < 2000) return 1167;
        padScanTick = Environment.TickCount; if (padScanTick == 0) padScanTick = 1;
        for (uint i = 0; i < 4; i++) if (XInputGetStateRaw(i, out st) == 0) { padSlotAny = (int)i; return 0; }
        return 1167;
    }
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id; bool padBroken;
    [DllImport("user32.dll")] static extern uint MapVirtualKey(uint code, uint type);
    static readonly bool hkRun = File.Exists(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "headless_dell.txt"));
    static int hkAt; static string hkLast;
    static string Hk()
    {   // (patch_trunk_hk) the headless test runner's keys, as scan codes
        if (!hkRun) return null; int hkNow = Environment.TickCount; if (unchecked(hkNow - hkAt) < 30) return hkLast; hkAt = hkNow; hkLast = null;
        try { string f = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "headless_keys.txt"); return hkLast = Disk.Keys(f); } catch { }
        return null;
    }
    static bool HkHas(string hk, int sc) { return hk != null && hk.Contains(" " + sc.ToString("X2") + " "); }
    bool Fg() { try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid == myPid; } catch { return false; } }

    // ------------------------------------------------------------------ the car card (GTA 6)
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)] static extern void MM_UI(int slot, string cmds);
    bool uiOk, Card = true; Vehicle cardCar; double cardAt = -99;
    class HStat { public float vel, force, brake, grip; }
    readonly Dictionary<string, HStat> hstat = new Dictionary<string, HStat>();
    readonly Dictionary<string, string> gameToH = new Dictionary<string, string>();
    float[] sVel = new float[0], sForce = new float[0], sBrake = new float[0], sGrip = new float[0];
    void LoadHandling()
    {
        try
        {
            string d = Path.Combine(dir, @"common\data");
            Dictionary<string, bool> isCar = new Dictionary<string, bool>();
            foreach (string raw in File.ReadAllLines(Path.Combine(d, "vehicles.ide")))
            {
                string[] c = raw.Split(','); if (c.Length < 5) continue;
                string type = c[2].Trim().ToLowerInvariant(), h = c[3].Trim().ToUpperInvariant(), game = c[4].Trim().ToUpperInvariant();
                if (h.Length == 0 || game.Length == 0) continue;
                gameToH[game] = h; gameToH[c[0].Trim().ToUpperInvariant()] = h; if (type == "car") isCar[h] = true;
            }
            List<float> v = new List<float>(), f = new List<float>(), b = new List<float>(), g = new List<float>();
            foreach (string raw in File.ReadAllLines(Path.Combine(d, "handling.dat")))
            {
                if (raw.Length == 0 || raw[0] == ';') continue;
                string[] c = raw.Split(new char[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries); if (c.Length < 30) continue;
                HStat st = new HStat(); CultureInfo ic = CultureInfo.InvariantCulture;
                if (!float.TryParse(c[9], NumberStyles.Float, ic, out st.force) || !float.TryParse(c[11], NumberStyles.Float, ic, out st.vel) || !float.TryParse(c[12], NumberStyles.Float, ic, out st.brake) || !float.TryParse(c[16], NumberStyles.Float, ic, out st.grip)) continue;
                string id = c[0].ToUpperInvariant(); hstat[id] = st;
                if (isCar.ContainsKey(id)) { v.Add(st.vel); f.Add(st.force); b.Add(st.brake); g.Add(st.grip); }
            }
            sVel = v.ToArray(); sForce = f.ToArray(); sBrake = b.ToArray(); sGrip = g.ToArray();
            Array.Sort(sVel); Array.Sort(sForce); Array.Sort(sBrake); Array.Sort(sGrip);
            Log("handling: " + hstat.Count + " rows, " + sVel.Length + " cars ranked");
        }
        catch (Exception ex) { Log("handling: " + ex.Message); }
    }
    static float Rank(float[] sorted, float x) { if (sorted.Length == 0) return 5f; int n = 0; foreach (float y in sorted) if (y <= x) n++; return 1f + 9f * (n - 1) / Math.Max(1, sorted.Length - 1); }
    void CardTick(Ped me, double now)
    {
        if (!Card || !uiOk) return;
        // The entry statistics occupy the race invitation and timer region.
        object panel=AppDomain.CurrentDomain.GetData("VI.RacePresent");
        if(true.Equals(AppDomain.CurrentDomain.GetData("VI.RaceActive")) || (panel is int && unchecked((uint)(Environment.TickCount-(int)panel))<350u))return;
        Vehicle v = null; try { if (me.isInVehicle()) v = me.CurrentVehicle; } catch { }
        if (v == null || cardCar == null || v != cardCar) return;
        double t = now - cardAt; if (t > 6.0) return;
        float a = (float)Math.Min(1.0, Math.Min(t / 0.25, (6.0 - t) / 0.5)); if (a <= 0.01f) return;
        string key = ""; try { key = (Function.Call<string>("GET_DISPLAY_NAME_FROM_VEHICLE_MODEL", v.Model.Hash) ?? "").ToUpperInvariant(); } catch { }
        string name = ""; try { name = Function.Call<string>("GET_STRING_FROM_TEXT_FILE", key); } catch { }
        if (name == null || name.Length == 0 || name == key || name.StartsWith("NULL")) name = key.Length > 0 ? key.Substring(0, 1) + key.Substring(1).ToLowerInvariant() : "Vehicle";
        string hid; HStat st = null; if (gameToH.TryGetValue(key, out hid)) hstat.TryGetValue(hid, out st);
        System.Text.StringBuilder u = new System.Text.StringBuilder(); CultureInfo ic = CultureInfo.InvariantCulture;
        float x = 1012f, y = 470f, w = 248f, h = st != null ? 170f : 70f;
        string A = a.ToString("0.00", ic);
        u.Append("P ").Append(x.ToString(ic)).Append(' ').Append(y.ToString(ic)).Append(' ').Append(w.ToString(ic)).Append(' ').Append(h.ToString(ic)).Append(" 16 16 18 ").Append((0.84f * a).ToString("0.00", ic)).Append(" 10\n");
        u.Append("T ").Append((x + 16).ToString(ic)).Append(' ').Append((y + 24).ToString(ic)).Append(" 13 255 255 255 ").Append(A).Append(" 0|").Append(name.ToUpperInvariant()).Append('\n');
        int cap = Capacity(v);
        u.Append("T ").Append((x + 16).ToString(ic)).Append(' ').Append((y + 46).ToString(ic)).Append(" 8 170 176 186 ").Append(A).Append(" 0|").Append(cap > 0 ? "TRUNK  " + cap + " ITEMS" : "NO TRUNK").Append('\n');
        if (st != null)
        {
            string[] lab = { "SPEED", "ACCELERATION", "BRAKING", "HANDLING" };
            float[] sc = { Rank(sVel, st.vel), Rank(sForce, st.force), Rank(sBrake, st.brake), Rank(sGrip, st.grip) };
            for (int i = 0; i < 4; i++)
            {
                float yy = y + 74 + i * 24;
                u.Append("T ").Append((x + 16).ToString(ic)).Append(' ').Append(yy.ToString(ic)).Append(" 8 220 222 228 ").Append(A).Append(" 0|").Append(lab[i]).Append('\n');
                u.Append("B ").Append((x + 112).ToString(ic)).Append(' ').Append((yy - 3).ToString(ic)).Append(" 98 6 ").Append((sc[i] / 10f).ToString("0.000", ic)).Append(" 245 245 247 ").Append(A).Append('\n');
                u.Append("T ").Append((x + w - 14).ToString(ic)).Append(' ').Append(yy.ToString(ic)).Append(" 8 245 245 247 ").Append(A).Append(" 2|").Append(sc[i].ToString("0.0", ic)).Append('\n');
            }
        }
        try { MM_UI(2, u.ToString()); } catch (Exception ex) { uiOk = false; Log("MM_UI: " + ex.Message); }
    }
    public VITrunk()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory;
        stateFile = Path.Combine(dir, "scripts\\VITrunk.state");
        log = Path.Combine(dir, "scripts\\VITrunk.log");
        try { File.Delete(log); } catch { }
        OptInit(); LoadIni();
        Load();
        uiOk = GetModuleHandleA("VIMinimap.asi") != IntPtr.Zero || File.Exists(Path.Combine(dir, "VIMinimap.asi"));      // (r1202 V20: an ASI loader may load it from scripts\)
        if (uiOk) LoadHandling();
        Interval = Enabled ? 0 : 250;
        Tick += OnTick;
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }

    // ------------------------------------------------------------------ state file
    void Load()
    {
        try
        {
            // (1209) a save cut off half-way (Save writes a .tmp first now) is taken from the .tmp
            string tmp = stateFile + ".tmp";
            if (!File.Exists(stateFile) && File.Exists(tmp)) { try { File.Move(tmp, stateFile); Log("state: taken from " + Path.GetFileName(tmp)); } catch { } }
            if (!File.Exists(stateFile)) return;
            Trunk cur = null; int bad = 0;
            foreach (string raw in File.ReadAllLines(stateFile))
            {
                // (1209, Nexus P3 / P4 "storing weapons doesn't work") one unreadable line used to end the whole load (everything
                // after it was gone for the session, and the next Save wrote the loss to disk); now only that line is skipped
                try
                {
                    string[] a = raw.Trim().Split(' '); if (a.Length < 2) continue;
                    if (a[0] == "car") { cur = new Trunk(); trunks[a[1]] = cur; }
                    else if (a[0] == "gun" && a.Length >= 3) { Gun g = new Gun(); g.type = int.Parse(a[1]); g.ammo = int.Parse(a[2]); if (cur != null) cur.guns.Add(g); }
                    else if (a[0] == "pending" && a.Length >= 3) { Gun g = new Gun(); g.type = int.Parse(a[1]); g.ammo = int.Parse(a[2]); pending.Add(g); }
                    else if (a[0] == "outfit" && a.Length >= 3 && cur != null)
                    {
                        Outfit o = new Outfit(); o.model = int.Parse(a[1], NumberStyles.HexNumber); string[] c = a[2].Split(';');
                        for (int i = 0; i < 9 && i < c.Length; i++) { string[] dt = c[i].Split(','); o.d[i] = int.Parse(dt[0]); o.t[i] = int.Parse(dt[1]); }
                        cur.outfits.Add(o);
                    }
                }
                catch { bad++; }
            }
            Log("state: " + trunks.Count + " trunks, " + pending.Count + " pending" + (bad > 0 ? ", " + bad + " unreadable lines skipped" : ""));
        }
        catch (Exception ex) { Log("load: " + ex.Message); }
    }
    void Save()
    {
        try
        {
            List<string> l = new List<string>();
            foreach (Gun g in pending) l.Add("pending " + g.type + " " + g.ammo);
            foreach (KeyValuePair<string, Trunk> kv in trunks)
            {
                if (kv.Value.guns.Count == 0 && kv.Value.outfits.Count == 0) continue;
                l.Add("car " + kv.Key);
                foreach (Gun g in kv.Value.guns) l.Add("gun " + g.type + " " + g.ammo);
                foreach (Outfit o in kv.Value.outfits)
                {
                    string c = ""; for (int i = 0; i < 9; i++) c += (i > 0 ? ";" : "") + o.d[i] + "," + o.t[i];
                    l.Add("outfit " + o.model.ToString("X8") + " " + c);
                }
            }
            // (1209) written whole to a .tmp, then swapped in: a crash or a full disk mid-write no longer empties every trunk
            string tmp = stateFile + ".tmp";
            File.WriteAllLines(tmp, l.ToArray());
            if (File.Exists(stateFile)) { try { File.Replace(tmp, stateFile, null); } catch { File.Copy(tmp, stateFile, true); try { File.Delete(tmp); } catch { } } }
            else File.Move(tmp, stateFile);
        }
        catch (Exception ex) { Log("save: " + ex.Message); }
    }

    // ------------------------------------------------------------------ cars
    static string CarKey(Vehicle v) { try { return v.Model.Hash.ToString("X8") + "_" + (int)v.Color.Index; } catch { return "?"; } }
    Trunk TrunkOf(Vehicle v) { string k = CarKey(v); Trunk t; if (!trunks.TryGetValue(k, out t)) { t = new Trunk(); trunks[k] = t; } return t; }
    readonly Dictionary<int, Vector3[]> dimCache = new Dictionary<int, Vector3[]>();      // (patch_trunk_dims) per model
    bool Dims(Vehicle v, out Vector3 mn, out Vector3 mx)
    {   // (patch_trunk_dims) SHDN's Model.GetDimensions - the GET_MODEL_DIMENSIONS + Pointer path returned nothing
        mn = Vector3.Zero; mx = Vector3.Zero;
        try
        {
            Model m = v.Model; int h = m.Hash; Vector3[] d;
            if (!dimCache.TryGetValue(h, out d))
            {
                Vector3 a = new Vector3(), b = new Vector3(); m.GetDimensions(ref a, ref b);
                d = new Vector3[] { a, b }; dimCache[h] = d;
                Log("dims " + h.ToString("X8") + ": " + (b.X - a.X).ToString("0.00") + " x " + (b.Y - a.Y).ToString("0.00") + " x " + (b.Z - a.Z).ToString("0.00") + " m");
            }
            mn = d[0]; mx = d[1]; return mx.Y - mn.Y > 1f;
        }
        catch { return false; }
    }
    // GTA 6: a sports car's trunk 2, a pickup bed 6
    int Capacity(Vehicle v)
    {
        try
        {
            int h = v.Model.Hash;
            if (Function.Call<bool>("IS_THIS_MODEL_A_BIKE", h) || Function.Call<bool>("IS_THIS_MODEL_A_HELI", h) || Function.Call<bool>("IS_THIS_MODEL_A_BOAT", h)) return 0;
        }
        catch { }
        Vector3 mn, mx; if (!Dims(v, out mn, out mx)) return 4;
        float ht = mx.Z - mn.Z, len = mx.Y - mn.Y;
        if (ht > 1.85f || len > 5.6f) return 6;
        if (ht < 1.36f) return 2;
        return 4;
    }
    bool HasTrunk(Vehicle v) { return Capacity(v) > 0; }
    Vector3 RearPoint(Vehicle v)
    {
        Vector3 mn, mx; float back = Dims(v, out mn, out mx) ? mn.Y - 0.45f : -2.8f;
        try { return v.GetOffsetPosition(new Vector3(0f, back, 0f)); } catch { return v.Position; }
    }
    static string Name(int t)
    {
        switch (t)
        {
            case 10: return "Pump Shotgun"; case 11: return "Combat Shotgun"; case 22: return "Assault Shotgun"; case 26: return "Sawed-off Shotgun";
            case 30: return "Explosive Shotgun"; case 31: return "Auto Shotgun"; case 14: return "Assault Rifle"; case 15: return "Carbine Rifle";
            case 34: return "Light Machine Gun"; case 16: return "Combat Sniper"; case 17: return "Sniper Rifle"; case 35: return "Advanced Sniper";
            case 18: return "Rocket Launcher"; case 21: return "Grenade Launcher";
            case 12: return "Micro SMG"; case 13: return "SMG"; case 32: return "Assault SMG"; case 33: return "Gold SMG";      // (1209) the stowed SMGs showed as "Weapon 13"
        }
        return "Weapon " + t;
    }
    static WeaponSlot SlotOf(int t)
    {
        switch (t) { case 12: case 13: case 32: case 33: return WeaponSlot.SMG; case 14: case 15: case 34: return WeaponSlot.Rifle; case 16: case 17: case 35: return WeaponSlot.Sniper; case 18: case 21: return WeaponSlot.Heavy; }
        return WeaponSlot.Shotgun;
    }
    // the long guns on him: slot -> (type, ammo)
    List<Gun> Carried(Ped me)
    {
        List<Gun> l = new List<Gun>();
        foreach (WeaponSlot s in LSLOT)
        {
            try { GTA.value.Weapon w = me.Weapons.inSlot(s); if (w != null && w.isPresent && Array.IndexOf(LONG, (int)w.Type) >= 0) { Gun g = new Gun(); g.type = (int)w.Type; g.ammo = w.Ammo; l.Add(g); } } catch { }
        }
        return l;
    }
    void TakeOff(Ped me, Gun g) { try { Function.Call("REMOVE_WEAPON_FROM_CHAR", me, g.type); } catch { } gotAt.Remove(g.type); }
    // (1207b) the SMGs on him (the thigh rig's included): what a trunk can take without touching the long-gun limit
    List<Gun> Sidearms(Ped me)
    {
        List<Gun> l = new List<Gun>();
        try
        {
            GTA.value.Weapon w = me.Weapons.inSlot(WeaponSlot.SMG);
            if (w != null && w.isPresent && Array.IndexOf(POCKET, (int)w.Type) >= 0) { Gun g = new Gun(); g.type = (int)w.Type; g.ammo = w.Ammo; l.Add(g); }
        }
        catch { }
        return l;
    }
    void PutOn(Ped me, Gun g) { try { Function.Call("GIVE_WEAPON_TO_CHAR", me, g.type, Math.Max(1, g.ammo), false); } catch { } gotAt[g.type] = Now(); }
    double Now() { return sw.Elapsed.TotalSeconds; }
    void Say(string s, int ms) { try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", s, ms, 1); } catch { } }
    // GTA 6's notice card through VI HUD (VI.Notice); the game's subtitle when VI HUD is not running
    void Post(string title, string text, int ms)
    {
        try { object al = AppDomain.CurrentDomain.GetData("VIHud.Alive"); if (al is int && Math.Abs(unchecked(Environment.TickCount - (int)al)) < 2000) { string nq0 = AppDomain.CurrentDomain.GetData("VI.NoticeQ") as string; AppDomain.CurrentDomain.SetData("VI.NoticeQ", (nq0 ?? "") + (title + "|" + text).Replace("\n", " ") + "\n"); return; } } catch { }
        Say(text, ms);
    }

    // ------------------------------------------------------------------ frame
    // (opt 2026-12-03) the in-game options (VIOptions: hold V / pad Back, OPTIONS) write scripts\VITrunk.ini: it is read
    // again within 2 s of a change (its write time); Enabled=0 cleans up and the script rests until Enabled=1
    string optIni; DateTime optStamp; int optAt;
    DateTime OptStampNow() { try { if (Disk.Same(optIni, optStamp)) return optStamp; return File.Exists(optIni) ? File.GetLastWriteTimeUtc(optIni) : DateTime.MinValue; } catch { return optStamp; } }
    void OptInit() { optIni = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"scripts\VITrunk.ini"); optStamp = OptStampNow(); optAt = Environment.TickCount; }
    bool OptChanged()
    {
        int t = Environment.TickCount; if (unchecked(t - optAt) < 2000) return false; optAt = t;
        DateTime st = OptStampNow(); if (st == optStamp) return false; optStamp = st; return true;
    }
    void LoadIni()
    {
        try
        {
            string ini = optIni;
            if (File.Exists(ini)) foreach (string ln in File.ReadAllLines(ini))
            {
                string[] kv = ln.Split('='); if (kv.Length != 2) continue; string k = kv[0].Trim().ToLowerInvariant(), v = kv[1].Split(';')[0].Trim();
                bool b = v == "1" || v.ToLowerInvariant() == "true"; int iv;
                if (k == "enabled") Enabled = b;
                if (k == "carrylimit") CarryLimit = b;
                if (k == "carcard") Card = b;      // (opt) the car's stats card
                if (k == "longguns" && int.TryParse(v, out iv)) LongGuns = Math.Max(1, iv);
                if (k == "usekey") { if (v.StartsWith("0x")) int.TryParse(v.Substring(2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out UseKey); else int.TryParse(v, out UseKey); }
            }
        }
        catch { optStamp = DateTime.MinValue; }
    }
    void OptOff()
    {   // (opt) the trunk shut, the menu and its prompts gone, his control back
        if (open) Close();
        PublishOpen(false); loadoutUp = false; atCar = null; cardCar = null;
        if (menuSaid) { menuSaid = false; try { AppDomain.CurrentDomain.SetData("VI.Menu", false); } catch { } }
    }
    void OnTick(object sender, EventArgs e) { try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); } }
    bool[] Pressed()
    {
        bool[] now = new bool[4];
        if (Fg())
        {
            now[0] = (GetAsyncKeyState(UseKey) & 0x8000) != 0 || (GetAsyncKeyState(0x0D) & 0x8000) != 0;
            now[1] = (GetAsyncKeyState(0x08) & 0x8000) != 0;
            now[2] = (GetAsyncKeyState(0x26) & 0x8000) != 0;
            now[3] = (GetAsyncKeyState(0x28) & 0x8000) != 0;
        }
        { string hk = Hk(); if (hk != null) { now[0] |= HkHas(hk, (int)MapVirtualKey((uint)UseKey, 0)) || HkHas(hk, 0x1C); now[1] |= HkHas(hk, 0x0E); now[2] |= HkHas(hk, 0xC8); now[3] |= HkHas(hk, 0xD0); } }      // (patch_trunk_hk)
        if (!padBroken)
        {
            try { XState st; if (XInputGetState(out st) == 0) { ushort b = st.pad.buttons; now[0] |= (b & 0x1000) != 0; now[1] |= (b & 0x2000) != 0; now[2] |= (b & 0x0001) != 0; now[3] |= (b & 0x0002) != 0; } }
            catch { padBroken = true; }
        }
        bool[] edge = new bool[4];
        for (int i = 0; i < 4; i++) { edge[i] = now[i] && !prev[i]; prev[i] = now[i]; }
        return edge;
    }
    // (1210) no world prompt over the WASTED / BUSTED screens or the crash camera (VI Extras sets AppDomain "VI.Cinema"),
    // nor while he is dead or being arrested (w1622: OPEN TRUNK was drawn across the WASTED word)
    bool Hush() { try { object c = AppDomain.CurrentDomain.GetData("VI.Cinema"); if (c is bool && (bool)c) return true; } catch { } try { Ped p = Player.Character; if (p == null || !p.Exists() || !p.isAlive || p.Health <= 0) return true; return Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { return false; } }
    void Frame()
    {
        if (OptChanged())
        {   // (opt)
            bool was = Enabled, wasCard = Card; LoadIni();
            if (was && !Enabled) { OptOff(); Interval = 250; Log("switched off in the options"); }
            else if (!was && Enabled) { Interval = 0; Log("switched on in the options"); }
            if (wasCard && !Card) cardCar = null;
        }
        if (!Enabled) return;
        Ped me = Player.Character; if (me == null || !me.Exists()) return;
        double now = Now();
        bool[] k = Pressed();
        TestHook(me, k);
        if (open != menuSaid) { menuSaid = open; try { AppDomain.CurrentDomain.SetData("VI.Menu", open); } catch { } }
        bool mission = false; try { mission = Function.Call<bool>("GET_MISSION_FLAG"); } catch { }
        // the car he drives: its trunk opens later; what waited for a car goes in
        try
        {
            if (me.isInVehicle())
            {
                Vehicle v = me.CurrentVehicle;
                if (v != null && v.Exists() && v.GetPedOnSeat(VehicleSeat.Driver) == me && HasTrunk(v))
                {
                    if (cardCar == null || cardCar != v) { cardCar = v; cardAt = Now(); }
                    if (lastCar == null || lastCar != v)
                    {
                        lastCar = v; driven.Remove(v); driven.Add(v); if (driven.Count > 6) driven.RemoveAt(0);
                        if (pending.Count > 0)
                        {
                            Trunk t = TrunkOf(v); int cap = Capacity(v), moved = 0;
                            while (pending.Count > 0 && t.guns.Count < cap) { t.guns.Add(pending[0]); pending.RemoveAt(0); moved++; }
                            if (moved > 0) { Save(); Post("TRUNK", moved == 1 ? "Your stored long gun is in this car's trunk." : moved + " stored long guns are in this car's trunk.", 4000); Log("pending -> " + CarKey(v) + ": " + moved); }
                        }
                    }
                }
            }
        }
        catch { }
        CardTick(me, now);
        if (now > rekeyAt) { rekeyAt = now + 1.0; Rekey(); }      // (1209)
        if (CarryLimit && !mission && now - lastLimit > 0.5) { lastLimit = now; Limit(me); }
        LoadoutBridge(me);
        if (Hush()) { if (open) Close(); atCar = null; return; }
        bool[] q = Keys2();
        if (!open)
        {
            PublishOpen(false);
            object bagMove=AppDomain.CurrentDomain.GetData("VI.BagHandling");
            if(bagMove is int && unchecked((uint)(Environment.TickCount-(int)bagMove))<300u){
                if(atCar!=null && uiOk)try{MM_UI(9,"");}catch{}
                atCar=null;return;
            }
            if (now - lastScan > 0.25) { lastScan = now; atCar = NearTrunk(me); }
            if (atCar != null)
            {
                if (!Prompts(atCar, new string[] { "OPEN TRUNK" }, new string[] { padSeen ? "A" : "E" }, new int[] { 1 })) Help("Open the trunk");
                if (k[0] || q[0]) Open(me, atCar);
            }
            return;
        }
        if (atCar == null || !atCar.Exists() || !me.isAlive || me.isInVehicle() || (me.Position - RearPoint(atCar)).Length() > 2.8f) { Close(); return; }
        PublishOpen(true);
        // the storage list (2) and the trunk's own weapon list (1). (1209) page 1 was never drawn: Frame only ran the menu on
        // page 2, so without Gunplay's wheel there was no way to put a gun in a trunk at all
        if (page == 1 || page == 2) { try { Function.Call("SET_PLAYER_CONTROL", Player, false); } catch { } Menu(me, k); return; }
        if (loadoutUp) return;                     // Gunplay's wheel has the screen
        Trunk tr = TrunkOf(atCar);
        if (!Prompts(atCar, new string[] { "LOADOUT", "STORAGE (" + tr.outfits.Count + "/" + MaxOutfits + ")", "CLOSE" },
            new string[] { padSeen ? "LB" : "TAB", padSeen ? "X" : "E", padSeen ? "B" : "BKSP" }, new int[] { 0, 2, 1 }))
            Help(padSeen ? "Storage   (LB loadout, B close)" : "Storage   (Tab loadout, Bksp close)");      // (1209) no prompts drawn (no VIMinimap.asi / off screen): say the keys
        if (q[1]) { loadoutUp = true; loadoutEverOn = false; loadoutAskAt = now; AppDomain.CurrentDomain.SetData("VI.Trunk.LoadoutAt", Environment.TickCount); Log("loadout"); }
        else if (q[0]) { page = 2; cursor = 0; Click(); }
        else if (q[2]) Close();
    }
    Vehicle NearTrunk(Ped me)
    {
        try
        {
            if (me.isInVehicle() || !me.isAlive || Game.isGameKeyPressed(GameKey.Aim)) return null;
            Vector3 p = me.Position;
            for (int i = driven.Count - 1; i >= 0; i--)
            {
                Vehicle v = driven[i];
                if (v == null || !v.Exists()) { driven.RemoveAt(i); continue; }
                if ((v.Position - p).Length() > 8f) continue;
                if ((RearPoint(v) - p).Length() < 1.3f) return v;
            }
            // (1209, Nexus P3 / P4 "can't store weapons" / "storing weapons doesn't work") only cars driven THIS session opened:
            // after loading a save the car parked at the safehouse - the one holding his guns - showed no OPEN TRUNK until he
            // drove it. A car near him whose trunk already holds his things (same model and colour, as saved) opens too.
            double t0 = Now();
            if (t0 - savedScanAt > 1.0)
            {
                savedScanAt = t0; savedNear.Clear();
                bool any = false; foreach (Trunk tk in trunks.Values) if (tk.guns.Count > 0 || tk.outfits.Count > 0) { any = true; break; }
                if (any)
                {
                    Vehicle[] vs = null; try { vs = World.GetVehicles(p, 10f); } catch { }
                    if (vs != null) foreach (Vehicle v in vs)
                    {
                        if (v == null || !v.Exists() || driven.Contains(v)) continue;
                        Ped dr = null; try { dr = v.GetPedOnSeat(VehicleSeat.Driver); } catch { }
                        if (dr != null && dr.Exists() && dr != me) continue;      // someone else's car, being driven
                        Trunk tk; if (!trunks.TryGetValue(CarKey(v), out tk) || (tk.guns.Count == 0 && tk.outfits.Count == 0) || !HasTrunk(v)) continue;
                        savedNear.Add(v);
                        if (savedLogged != CarKey(v)) { savedLogged = CarKey(v); Log("near a car with his things in the trunk: " + CarKey(v) + " (" + tk.guns.Count + " guns, " + tk.outfits.Count + " outfits)"); }
                    }
                }
            }
            foreach (Vehicle v in savedNear) { if (v != null && v.Exists() && (RearPoint(v) - p).Length() < 1.3f) return v; }
        }
        catch { }
        return null;
    }
    readonly List<Vehicle> savedNear = new List<Vehicle>(); double savedScanAt = -9; string savedLogged = "";
    // (1209) a respray (Pay 'n' Spray) changes the car's colour and so its key: what was in the trunk moves with the car
    readonly List<Vehicle> keyCar = new List<Vehicle>(); readonly List<string> keyWas = new List<string>(); double rekeyAt;
    void Rekey()
    {
        try
        {
            foreach (Vehicle v in driven)
            {
                if (v == null || !v.Exists()) continue;
                string k = CarKey(v); if (k == "?") continue;
                int i = keyCar.IndexOf(v);
                if (i < 0) { keyCar.Add(v); keyWas.Add(k); if (keyCar.Count > 12) { keyCar.RemoveAt(0); keyWas.RemoveAt(0); } continue; }
                string was = keyWas[i]; if (was == k) continue;
                keyWas[i] = k;
                Trunk from; if (!trunks.TryGetValue(was, out from) || (from.guns.Count == 0 && from.outfits.Count == 0)) continue;
                Trunk to = TrunkOf(v); to.guns.AddRange(from.guns); to.outfits.AddRange(from.outfits); from.guns.Clear(); from.outfits.Clear();
                Save(); Log("respray: the trunk of " + was + " moved to " + k + " (" + to.guns.Count + " guns, " + to.outfits.Count + " outfits)");
            }
        }
        catch (Exception ex) { Log("rekey: " + ex.Message); }
    }
    // more long guns than he may carry: the one he got last that is not in his hands goes to the trunk
    void Limit(Ped me)
    {
        List<Gun> c = Carried(me);
        double now = Now();
        foreach (Gun g in c) if (!gotAt.ContainsKey(g.type)) gotAt[g.type] = now;
        if (c.Count <= LongGuns) return;
        int cur = -1; try { cur = (int)me.Weapons.Current.Type; } catch { }
        Gun pick = null; double best = -1;
        foreach (Gun g in c) { if (g.type == cur) continue; double t = gotAt[g.type]; if (pick == null || t < best) { pick = g; best = t; } }
        if (pick == null) return;
        // (r1202) every gun over the limit in one go, ONE notice (rs1: a save with two extra long guns stacked two notices)
        Vehicle v = lastCar != null && lastCar.Exists() ? lastCar : null;
        List<string> inTrunk = new List<string>(), nextCar = new List<string>();
        while (pick != null)
        {
            TakeOff(me, pick); c.Remove(pick);
            if (v != null && TrunkOf(v).guns.Count < Capacity(v)) { TrunkOf(v).guns.Add(pick); inTrunk.Add(Name(pick.type)); Log("limit: " + Name(pick.type) + " -> trunk " + CarKey(v)); }
            else { pending.Add(pick); nextCar.Add(Name(pick.type)); Log("limit: " + Name(pick.type) + " -> pending"); }
            pick = null;
            if (c.Count > LongGuns) foreach (Gun g in c) { if (g.type == cur) continue; double t = gotAt[g.type]; if (pick == null || t < best) { pick = g; best = t; } }
        }
        string most = (LongGuns == 2 ? "Two" : LongGuns == 1 ? "One" : LongGuns.ToString()) + " long gun" + (LongGuns == 1 ? "" : "s") + " at most: ";
        if (inTrunk.Count > 0) Post("LOADOUT", most + Names(inTrunk) + (inTrunk.Count == 1 ? " is" : " are") + " in your trunk.", 5000);
        if (nextCar.Count > 0) Post("LOADOUT", most + Names(nextCar) + (nextCar.Count == 1 ? " goes" : " go") + " in your next car.", 5000);
        Save();
    }
    static string Names(List<string> l)
    {
        string s = "";
        for (int i = 0; i < l.Count; i++) s += (i == 0 ? "" : i == l.Count - 1 ? " and " : ", ") + "the " + l[i];
        return s;
    }

    // ------------------------------------------------------------------ the trunk menu
    void Open(Ped me, Vehicle v)
    {
        open = true; page = 0; cursor = 0; atCar = v; loadoutUp = false;
        try { Function.Call("OPEN_CAR_DOOR", v, 5); } catch { }
        try { Vector3 c = v.Position; Function.Call("TASK_TURN_CHAR_TO_FACE_COORD", me, c.X, c.Y, c.Z); } catch { }
        try { Function.Call("PLAY_SOUND_FRONTEND", -1, "FRONTEND_MENU_SELECT_FORWARD"); } catch { }
        Log("open " + CarKey(v) + " (" + TrunkOf(v).guns.Count + "/" + Capacity(v) + " guns, " + TrunkOf(v).outfits.Count + " outfits)");
    }
    void Close()
    {
        open = false; loadoutUp = false; page = 0; PublishOpen(false);
        try { if (atCar != null && atCar.Exists()) Function.Call("SHUT_CAR_DOOR", atCar, 5); } catch { }
        try { Function.Call("SET_PLAYER_CONTROL", Player, true); } catch { }
        Log("close");
    }
    void Note(string s) { note = s; noteUntil = Now() + 2.5; }
    // ---- GTA 6's trunk: the prompts in the world, the loadout handed to Gunplay's wheel
    bool loadoutUp, padSeen, openSaid; bool[] prev2 = new bool[3]; int actSeen;
    void PublishOpen(bool on) { if (on == openSaid) return; openSaid = on; try { AppDomain.CurrentDomain.SetData("VI.Trunk.Open", on); } catch { } }
    // edges: 0 = E / pad A or X (open, storage), 1 = Tab / pad LB (loadout), 2 = Backspace / pad B (close)
    bool[] Keys2()
    {
        bool[] now = new bool[3];
        if (Fg()) { now[0] = (GetAsyncKeyState(UseKey) & 0x8000) != 0; now[1] = (GetAsyncKeyState(0x09) & 0x8000) != 0; now[2] = (GetAsyncKeyState(0x08) & 0x8000) != 0; }
        { string hk = Hk(); if (hk != null) { now[0] |= HkHas(hk, (int)MapVirtualKey((uint)UseKey, 0)); now[1] |= HkHas(hk, 0x0F); now[2] |= HkHas(hk, 0x0E); } }      // (patch_trunk_hk)
        if (!padBroken)
        {
            try
            {
                XState st; if (XInputGetState(out st) == 0)
                {
                    ushort b = st.pad.buttons; if (b != 0) padSeen = true;
                    now[0] |= open ? (b & 0x4000) != 0 : (b & 0x1000) != 0; now[1] |= (b & 0x0100) != 0; now[2] |= (b & 0x2000) != 0;
                }
            }
            catch { padBroken = true; }
        }
        bool[] e = new bool[3]; for (int i = 0; i < 3; i++) { e[i] = now[i] && !prev2[i]; prev2[i] = now[i]; }
        return e;
    }
    // what Gunplay's loadout asks for: take / stow / stow both long guns; the trunk's guns handed back
    void LoadoutBridge(Ped me)
    {
        try
        {
            if (atCar != null && atCar.Exists() && open)
            {
                Trunk t = TrunkOf(atCar); int[] g = new int[t.guns.Count * 2];
                for (int i = 0; i < t.guns.Count; i++) { g[2 * i] = t.guns[i].type; g[2 * i + 1] = t.guns[i].ammo; }
                AppDomain.CurrentDomain.SetData("VI.Trunk.Guns", g);
            }
            object at = AppDomain.CurrentDomain.GetData("VI.Trunk.ActAt"), act = AppDomain.CurrentDomain.GetData("VI.Trunk.Act");
            if (loadoutUp)
            {
                object on = AppDomain.CurrentDomain.GetData("VI.Trunk.LoadoutOn"); bool isOn = on is bool && (bool)on;
                if (isOn) loadoutEverOn = true;
                if (Now() - loadoutAskAt > 0.6 && !isOn)
                {
                    loadoutUp = false;
                    // (1209, Nexus P3 / P4 "can't store weapons") LOADOUT only asked Gunplay's wheel; when the wheel never came up
                    // (Gunplay off or missing, its Wheel = 0, an old Gunplay) the press did nothing at all. The trunk's own list instead.
                    if (!loadoutEverOn && open && atCar != null && atCar.Exists() && page == 0)
                    {
                        page = 1; cursor = 0; Click();
                        Log("loadout: Gunplay's wheel did not come up in 0.6 s - the trunk's own weapon list");
                    }
                }
            }
            if (!(at is int) || (int)at == actSeen || !(act is string)) return;
            actSeen = (int)at;
            if (atCar == null || !atCar.Exists() || !open) return;
            Trunk tr = TrunkOf(atCar); int cap = Capacity(atCar); string[] a = ((string)act).Split(' ');
            List<Gun> carried = Carried(me), pocket = Sidearms(me);
            if (a[0] == "stow" || a[0] == "stowlong")
            {
                // (1209, Nexus B8 "the SMG can't be stowed") one gun from the wheel can be the SMG too: it was looked for among
                // the long guns only, so STOW on the SMG tile did nothing. "stowlong" (X) stays the long guns.
                List<Gun> from = new List<Gun>(carried); if (a[0] == "stow") from.AddRange(pocket);
                bool any = false;
                foreach (Gun c in from)
                {
                    if (a[0] == "stow" && c.type != int.Parse(a[1])) continue;
                    if (tr.guns.Count >= cap) { Post("TRUNK", "The trunk is full (" + cap + ").", 3000); any = true; break; }
                    TakeOff(me, c); tr.guns.Add(c); any = true; Log("stow " + c.type + " " + Name(c.type));
                }
                if (!any) Log("stow " + (a.Length > 1 ? a[1] : "long guns") + ": nothing of that on him");
            }
            else if (a[0] == "take")
            {
                int ty = int.Parse(a[1]); Gun g2 = null; foreach (Gun x in tr.guns) if (x.type == ty) { g2 = x; break; }
                if (g2 != null)
                {
                    // (1209) the gun already in that slot goes into the trunk in its place: GIVE_WEAPON_TO_CHAR replaces a slot, so
                    // taking a second rifle (or a second SMG) silently deleted the one he had. An SMG never counts as a long gun.
                    bool sidearm = Array.IndexOf(POCKET, ty) >= 0; Gun same = null;
                    if (sidearm) { if (pocket.Count > 0) same = pocket[0]; }
                    else foreach (Gun c in carried) if (SlotOf(c.type) == SlotOf(ty)) same = c;
                    if (!sidearm && same == null && carried.Count >= LongGuns) Post("LOADOUT", (LongGuns == 2 ? "Two" : LongGuns.ToString()) + " long guns on you already: stow one first.", 3500);
                    else { tr.guns.Remove(g2); if (same != null) { TakeOff(me, same); tr.guns.Add(same); } PutOn(me, g2); Log("take " + ty + " " + Name(ty) + (same != null ? " (swap " + same.type + ")" : "")); }
                }
            }
            Save();
            { int[] g3 = new int[tr.guns.Count * 2]; for (int i = 0; i < tr.guns.Count; i++) { g3[2 * i] = tr.guns[i].type; g3[2 * i + 1] = tr.guns[i].ammo; } AppDomain.CurrentDomain.SetData("VI.Trunk.Guns", g3); }
            AppDomain.CurrentDomain.SetData("VI.Trunk.DoneAt", Environment.TickCount);
        }
        catch (Exception ex) { Log("loadout: " + ex.Message); }
    }
    double loadoutAskAt; bool loadoutEverOn;
    static Vector3 RightOf(Vehicle v) { Vector3 d = v.Direction; return new Vector3(d.Y, -d.X, 0f); }
    // the game camera, for the prompts' places on screen
    bool CamNow(out Vector3 pos, out Vector3 fwd, out Vector3 right, out Vector3 up, out float fov)
    {
        pos = fwd = right = up = Vector3.Zero; fov = 50f;
        try
        {
            GTA.Native.Pointer c = typeof(int); Function.Call("GET_GAME_CAM", c); int cam = (int)c; if (cam == 0) return false;
            GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float), rx = typeof(float), ry = typeof(float), rz = typeof(float), f = typeof(float);
            Function.Call("GET_CAM_POS", cam, x, y, z); Function.Call("GET_CAM_ROT", cam, rx, ry, rz); Function.Call("GET_CAM_FOV", cam, f);
            pos = new Vector3((float)x, (float)y, (float)z); fov = (float)f; if (fov < 1f) return false;
            double p = (float)rx * Math.PI / 180.0, yw = (float)rz * Math.PI / 180.0;
            fwd = new Vector3((float)(-Math.Sin(yw) * Math.Cos(p)), (float)(Math.Cos(yw) * Math.Cos(p)), (float)Math.Sin(p));
            right = new Vector3(fwd.Y, -fwd.X, 0f); right.Normalize(); up = Vector3.Cross(right, fwd);
            return true;
        }
        catch { return false; }
    }
    float aspectNow = 16f / 9f;
    bool ToScreen(Vector3 w, Vector3 cp, Vector3 f, Vector3 r, Vector3 u, float fov, out float sx, out float sy)
    {
        Vector3 d = w - cp; float depth = Vector3.Dot(d, f); sx = sy = 0f;
        if (depth < 0.3f) return false;
        float th = (float)Math.Tan(fov * Math.PI / 360.0);
        sx = 0.5f + 0.5f * Vector3.Dot(d, r) / (depth * th * aspectNow);
        sy = 0.5f - 0.5f * Vector3.Dot(d, u) / (depth * th);
        return sx > 0.02f && sx < 0.98f && sy > 0.02f && sy < 0.98f;
    }
    // GTA 6's prompts round the trunk: where = 0 left at shoulder height, 1 low at the tailgate, 2 right at shoulder height
    bool Prompts(Vehicle v, string[] words, string[] keys, int[] where)
    {
        if (!uiOk) return false;
        try { System.Drawing.Size res = Game.Resolution; if (res.Height > 0) aspectNow = (float)res.Width / res.Height; } catch { }
        Vector3 cp, f, r, u; float fov; if (!CamNow(out cp, out f, out r, out u, out fov)) return false;
        Vector3 rear = RearPoint(v), lift = new Vector3(0f, 0f, 1f);
        float ax, ay; if (!ToScreen(rear + lift * 0.55f, cp, f, r, u, fov, out ax, out ay)) return false;
        ax *= 1280f; ay *= 720f;
        CultureInfo ic = CultureInfo.InvariantCulture; System.Text.StringBuilder b = new System.Text.StringBuilder();
        for (int i = 0; i < words.Length; i++)
        {
            // GTA 6 (658 s): LOADOUT up left, STORAGE up right, CLOSE under them; one prompt alone sits on the point
            float x = words.Length == 1 ? ax - 20f : where[i] == 0 ? ax - 170f : where[i] == 2 ? ax + 40f : ax - 50f;
            float y = words.Length == 1 ? ay : where[i] == 1 ? ay + 70f : ay - 30f;
            x = Math.Max(20f, Math.Min(1150f, x)); y = Math.Max(30f, Math.Min(690f, y));
            bool round = keys[i].Length <= 2;
            if (round)
            {
                b.Append("P ").Append((x - 14f).ToString("0.#", ic)).Append(' ').Append((y - 14f).ToString("0.#", ic)).Append(" 28 28 18 18 20 0.55 14\n");
                b.Append("P ").Append((x - 12f).ToString("0.#", ic)).Append(' ').Append((y - 12f).ToString("0.#", ic)).Append(" 24 24 245 245 247 0.97 12\n");
                b.Append("T ").Append(x.ToString("0.#", ic)).Append(' ').Append(y.ToString("0.#", ic)).Append(" 9 16 16 18 1 1|").Append(keys[i]).Append('\n');
                b.Append("T ").Append((x + 22f).ToString("0.#", ic)).Append(' ').Append(y.ToString("0.#", ic)).Append(" 12 255 255 255 1 0|").Append(words[i]).Append('\n');
            }
            else
            {
                float kw = keys[i].Length * 7.6f + 14f;
                b.Append("P ").Append((x - kw / 2f).ToString("0.#", ic)).Append(' ').Append((y - 13f).ToString("0.#", ic)).Append(' ').Append(kw.ToString("0.#", ic)).Append(" 26 245 245 247 0.97 6\n");
                b.Append("T ").Append(x.ToString("0.#", ic)).Append(' ').Append(y.ToString("0.#", ic)).Append(" 8.5 16 16 18 1 1|").Append(keys[i]).Append('\n');
                b.Append("T ").Append((x + kw / 2f + 9f).ToString("0.#", ic)).Append(' ').Append(y.ToString("0.#", ic)).Append(" 12 255 255 255 1 0|").Append(words[i]).Append('\n');
            }
        }
        try { MM_UI(9, b.ToString()); return true; } catch { uiOk = false; return false; }
    }
    List<Outfit> MyOutfits(Trunk t, int model) { List<Outfit> l = new List<Outfit>(); foreach (Outfit o in t.outfits) if (o.model == model) l.Add(o); return l; }
    int Model(Ped me) { try { return me.Model.Hash; } catch { return 0; } }
    void Menu(Ped me, bool[] k)
    {
        Trunk t = TrunkOf(atCar); int cap = Capacity(atCar);
        List<string> items = new List<string>(); List<int> act = new List<int>();      // act: 0 back/close, 1 weapons, 2 outfits, 10+i take gun i, 30+j stash carried j, 50 keep outfit, 60+j wear outfit j
        List<Gun> carried = Carried(me); List<Outfit> mine = MyOutfits(t, Model(me));
        List<Gun> pocket = Sidearms(me);      // (1207b) SMGs: stowable, never part of the long-gun count
        string title;
        if (page == 0)
        {
            title = "Trunk";
            items.Add("Weapons   " + t.guns.Count + " / " + cap); act.Add(1);
            items.Add("Outfits   " + mine.Count + " / " + MaxOutfits); act.Add(2);
            items.Add("Close"); act.Add(0);
        }
        else if (page == 1)
        {
            title = "Weapons - " + carried.Count + " of " + LongGuns + " long guns on you";
            for (int i = 0; i < t.guns.Count; i++) { items.Add("Take  " + Name(t.guns[i].type) + "  (" + t.guns[i].ammo + ")"); act.Add(10 + i); }
            for (int j = 0; j < carried.Count; j++) { items.Add("Stash  " + Name(carried[j].type) + "  (" + carried[j].ammo + ")"); act.Add(30 + j); }
            for (int pk = 0; pk < pocket.Count; pk++) { items.Add("Stash  " + Name(pocket[pk].type) + "  (" + pocket[pk].ammo + ", sidearm)"); act.Add(100 + pk); }
            if (t.guns.Count == 0 && carried.Count == 0 && pocket.Count == 0) { items.Add("Nothing to stash or take"); act.Add(-1); }
            items.Add("Back"); act.Add(0);
        }
        else
        {
            title = "Storage - outfits " + mine.Count + " of " + MaxOutfits;
            items.Add("Weapons   " + t.guns.Count + " / " + cap); act.Add(1);      // (1209) the trunk's own weapon list, with or without Gunplay's wheel
            if (mine.Count < MaxOutfits) { items.Add("Keep what I'm wearing"); act.Add(50); }
            for (int j = 0; j < mine.Count; j++) { items.Add("Wear outfit " + (j + 1)); act.Add(60 + j); }
            items.Add("Back"); act.Add(0);
        }
        if (cursor >= items.Count) cursor = items.Count - 1;
        if (k[2]) { cursor = (cursor + items.Count - 1) % items.Count; Click(); }
        if (k[3]) { cursor = (cursor + 1) % items.Count; Click(); }
        if (k[1]) { if (page == 0) Close(); else { page = 0; cursor = 0; try { Function.Call("SET_PLAYER_CONTROL", Player, true); } catch { } } }      // (1209) page 1 too gives his control back
        else if (k[0])
        {
            int a = act[cursor]; Click();
            if (a == 0) { if (page == 0) Close(); else { page = 0; cursor = 0; try { Function.Call("SET_PLAYER_CONTROL", Player, true); } catch { } } }
            else if (a == 1 || a == 2) { page = a; cursor = 0; }
            else if (a >= 10 && a < 30)
            {
                Gun g = t.guns[a - 10]; Gun same = null;
                bool sidearm = Array.IndexOf(POCKET, g.type) >= 0;      // (1207b) a stowed SMG never swaps a long gun away
                if (!sidearm) foreach (Gun c in carried) if (SlotOf(c.type) == SlotOf(g.type)) same = c;
                if (sidearm && pocket.Count > 0) same = pocket[0];      // (1209) ...but the SMG he has goes in its place (it was overwritten and lost)
                if (!sidearm && same == null && carried.Count >= LongGuns) Note("Two long guns on you already: stash one first");
                else
                {
                    t.guns.RemoveAt(a - 10);
                    if (same != null) { TakeOff(me, same); t.guns.Add(same); }
                    PutOn(me, g); try { Function.Call("SET_CURRENT_CHAR_WEAPON", me, g.type, false); } catch { }
                    Note(same != null ? "Swapped for the " + Name(same.type) : "Took the " + Name(g.type)); Save(); Log("take " + g.type + (same != null ? " (swap " + same.type + ")" : ""));
                }
            }
            else if (a >= 30 && a < 50)
            {
                Gun g = carried[a - 30];
                if (t.guns.Count >= cap) Note("The trunk is full (" + cap + ")");
                else { TakeOff(me, g); t.guns.Add(g); Note("Stashed the " + Name(g.type)); Save(); Log("stash " + g.type); }
            }
            else if (a >= 100 && a < 110)
            {   // (1207b) a sidearm into the trunk: the model leaves his thigh with it, and it comes back into the SMG slot
                Gun g = pocket[a - 100];
                if (t.guns.Count >= cap) Note("The trunk is full (" + cap + ")");
                else { TakeOff(me, g); t.guns.Add(g); Note("Stashed the " + Name(g.type)); Save(); Log("stash sidearm " + g.type + " " + Name(g.type)); }
            }
            else if (a == 50)
            {
                Outfit o = new Outfit(); o.model = Model(me);
                for (int c = 0; c < 9; c++) { try { o.d[c] = Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION", me, c); o.t[c] = Function.Call<int>("GET_CHAR_TEXTURE_VARIATION", me, c); } catch { } }
                t.outfits.Add(o); Note("Outfit kept in the trunk"); Save(); Log("keep outfit");
            }
            else if (a >= 60)
            {
                Outfit o = mine[a - 60];
                for (int c = 0; c < 9; c++) { try { Function.Call("SET_CHAR_COMPONENT_VARIATION", me, c, o.d[c], o.t[c]); } catch { } }
                Note("Changed into outfit " + (a - 59)); Log("wear outfit " + (a - 59));
            }
        }
        if (open) Draw(title, items, cap, t);
    }
    void Click() { try { Function.Call("PLAY_SOUND_FRONTEND", -1, "FRONTEND_MENU_NAVIGATE_UP_DOWN"); } catch { } }

    // ------------------------------------------------------------------ drawing (VI family: dark rows, the chosen one white)
    void Txt(string s, float x, float y, float sc, int r, int g, int b, int a, bool right)
    {
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", r, g, b, a);
        Function.Call("SET_TEXT_CENTRE", false); Function.Call("SET_TEXT_RIGHT_JUSTIFY", right); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0);
        Function.Call("SET_TEXT_WRAP", 0.0f, right ? x : 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", right ? 0.0f : x, y, "STRING", s);
    }
    void Rect(float x, float y, float w, float h, int r, int g, int b, int a) { Function.Call("DRAW_RECT", x + w / 2f, y + h / 2f, w, h, r, g, b, a); }
    string CarName(Vehicle v)
    {
        string key = ""; try { key = (Function.Call<string>("GET_DISPLAY_NAME_FROM_VEHICLE_MODEL", v.Model.Hash) ?? "").ToUpperInvariant(); } catch { }
        string name = ""; try { name = Function.Call<string>("GET_STRING_FROM_TEXT_FILE", key); } catch { }
        if (name == null || name.Length == 0 || name == key || name.StartsWith("NULL")) name = key;
        return name.ToUpperInvariant();
    }
    void Help(string what)
    {
        if (uiOk) { try { MM_UI(9, "H 0|E|" + what + "\n"); return; } catch { uiOk = false; } }
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        Rect(0.06f, 0.30f, 0.17f, 0.04f, 12, 14, 18, 215);
        Rect(0.066f, 0.307f, 0.016f, 0.026f, 238, 238, 240, 240);
        Txt("E", 0.0695f, 0.308f, 0.30f, 12, 12, 14, 255, false);
        Txt(what, 0.088f, 0.308f, 0.30f, 238, 238, 240, 255, false);
    }
    void Draw(string title, List<string> items, int cap, Trunk t)
    {
        if (uiOk) { try { DrawUi(title, items, cap); return; } catch (Exception ex) { uiOk = false; Log("MM_UI: " + ex.Message); } }
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        float x = 0.06f, y = 0.30f, w = 0.30f;
        Rect(x, y, w, 0.062f, 12, 14, 18, 235);
        Txt("TRUNK", x + 0.015f, y + 0.010f, 0.40f, 255, 255, 255, 255, false);
        Txt(cap == 2 ? "Small trunk" : cap >= 6 ? "Big trunk" : "Trunk", x + w - 0.015f, y + 0.014f, 0.26f, 170, 176, 186, 255, true);
        float yy = y + 0.062f;
        Rect(x, yy, w, 0.040f, 22, 24, 30, 225);
        Txt(title, x + 0.015f, yy + 0.008f, 0.29f, 200, 204, 212, 255, false);
        yy += 0.040f;
        for (int i = 0; i < items.Count; i++)
        {
            bool on = i == cursor;
            Rect(x, yy, w, 0.038f, on ? 236 : 12, on ? 236 : 14, on ? 238 : 18, on ? 245 : 215);
            Txt(items[i], x + 0.015f, yy + 0.007f, 0.32f, on ? 12 : 238, on ? 12 : 238, on ? 14 : 240, 255, false);
            yy += 0.038f;
        }
        if (Now() < noteUntil) { Rect(x, yy + 0.008f, w, 0.036f, 236, 236, 238, 235); Txt(note, x + 0.015f, yy + 0.014f, 0.30f, 12, 12, 14, 255, false); }
    }

    void DrawUi(string title, List<string> items, int cap)
    {
        CultureInfo ic = CultureInfo.InvariantCulture; System.Text.StringBuilder u = new System.Text.StringBuilder();
        float x = 48f, y = 188f, w = 330f, rowH = 30f;
        bool note = Now() < noteUntil;
        float H = 84f + items.Count * rowH + (note ? 40f : 0f) + 8f;
        u.Append("P ").Append(x.ToString(ic)).Append(' ').Append(y.ToString(ic)).Append(' ').Append(w.ToString(ic)).Append(' ').Append(H.ToString(ic)).Append(" 14 15 18 0.86 14\n");
        u.Append("T ").Append((x + 16).ToString(ic)).Append(' ').Append((y + 24).ToString(ic)).Append(" 12 255 255 255 1 0|TRUNK\n");
        string nm = atCar != null && atCar.Exists() ? CarName(atCar) : "";
        u.Append("T ").Append((x + w - 16).ToString(ic)).Append(' ').Append((y + 24).ToString(ic)).Append(" 7.5 170 176 186 1 2|").Append(nm).Append(nm.Length > 0 ? "  -  " : "").Append(cap).Append(" SPACES\n");
        u.Append("T ").Append((x + 16).ToString(ic)).Append(' ').Append((y + 58).ToString(ic)).Append(" 8 200 204 212 1 0|").Append(title).Append('\n');
        float yy = y + 76f;
        for (int i = 0; i < items.Count; i++)
        {
            bool on = i == cursor;
            u.Append("P ").Append((x + 8).ToString(ic)).Append(' ').Append(yy.ToString(ic)).Append(' ').Append((w - 16).ToString(ic)).Append(" 26 ").Append(on ? "238 238 242 0.97" : "30 32 38 0.80").Append(" 8\n");
            u.Append("T ").Append((x + 20).ToString(ic)).Append(' ').Append((yy + 13).ToString(ic)).Append(" 8.5 ").Append(on ? "16 16 18" : "238 238 240").Append(" 1 0|").Append(items[i]).Append('\n');
            yy += rowH;
        }
        if (note)
        {
            u.Append("P ").Append((x + 8).ToString(ic)).Append(' ').Append((yy + 4).ToString(ic)).Append(' ').Append((w - 16).ToString(ic)).Append(" 28 52 120 214 0.95 8\n");
            u.Append("T ").Append((x + 20).ToString(ic)).Append(' ').Append((yy + 18).ToString(ic)).Append(" 8 255 255 255 1 0|").Append(this.note).Append('\n');
        }
        MM_UI(9, u.ToString());
    }
    // ------------------------------------------------------------------ test hook: lines added to <game>\vitrunk_test.txt
    //   drove = this car / the nearest one counts as driven | open | pick N | back | give T [ammo] | limit N | log
    DateTime testStamp; int testDone;
    int testLook;
    void TestHook(Ped me, bool[] k)
    {
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(dir, "vitrunk_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            string[] all = File.ReadAllLines(p); if (all.Length < testDone) testDone = 0;
            for (int li = testDone; li < all.Length; li++)
            {
                testDone = li + 1; string[] a = all[li].Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue;
                Log("test: " + all[li].Trim());
                if (a[0] == "drove")
                {
                    Vehicle v = me.isInVehicle() ? me.CurrentVehicle : World.GetClosestVehicle(me.Position, 12f);
                    if (v != null && v.Exists()) { lastCar = v; driven.Remove(v); driven.Add(v); Log("test: drove " + CarKey(v) + " cap " + Capacity(v)); }
                }
                if (a[0] == "rear") { Vehicle v = lastCar; if (v != null && v.Exists() && !me.isInVehicle()) { Vector3 r = RearPoint(v); me.Position = r; me.Heading = v.Heading; lastScan = -1; } }
                if (a[0] == "open") { Vehicle v = lastCar; if (v != null && v.Exists()) { atCar = v; Open(me, v); } }
                if (a[0] == "loadout") { loadoutUp = true; loadoutAskAt = Now(); AppDomain.CurrentDomain.SetData("VI.Trunk.LoadoutAt", Environment.TickCount); }
                if (a[0] == "storage") { page = 2; cursor = 0; }
                if (a[0] == "pick") { cursor = int.Parse(a[1]); k[0] = true; }
                if (a[0] == "down") k[3] = true;
                if (a[0] == "back") k[1] = true;
                if (a[0] == "give") { try { Function.Call("GIVE_WEAPON_TO_CHAR", me, int.Parse(a[1]), a.Length > 2 ? int.Parse(a[2]) : 60, false); } catch { } }
                if (a[0] == "limit") LongGuns = int.Parse(a[1]);
                // (1209 tests) weapons = the trunk's own weapon list | act stow T / act take T / act stowlong = what Gunplay's wheel
                // sends | forget = no car driven (as after loading a save) | near = which trunk he stands at | respray C = the
                // last car's colour (its trunk must follow) | state = every trunk in the log | noloadout = LOADOUT with no wheel
                if (a[0] == "weapons") { page = 1; cursor = 0; }
                if (a[0] == "act" && a.Length >= 2) { AppDomain.CurrentDomain.SetData("VI.Trunk.Act", a.Length >= 3 ? a[1] + " " + a[2] : a[1]); AppDomain.CurrentDomain.SetData("VI.Trunk.ActAt", Environment.TickCount); }
                if (a[0] == "forget") { driven.Clear(); lastCar = null; lastScan = -1; savedScanAt = -9; Log("test: no car driven now"); }
                if (a[0] == "near") { savedScanAt = -9; Vehicle nv = NearTrunk(me); Log("test: near " + (nv != null ? CarKey(nv) : "none") + " (driven " + driven.Count + ", saved cars near " + savedNear.Count + ")"); }
                if (a[0] == "respray" && lastCar != null && lastCar.Exists()) { try { int c = int.Parse(a[1]); Function.Call("CHANGE_CAR_COLOUR", lastCar, c, c); } catch (Exception ex) { Log("test: " + ex.Message); } }
                if (a[0] == "state") foreach (KeyValuePair<string, Trunk> kv in trunks) { string gs = ""; foreach (Gun g in kv.Value.guns) gs += " " + g.type + "x" + g.ammo; Log("test: trunk " + kv.Key + ":" + gs + " | outfits " + kv.Value.outfits.Count); }
                if (a[0] == "noloadout") { loadoutUp = true; loadoutEverOn = false; loadoutAskAt = Now(); AppDomain.CurrentDomain.SetData("VI.Trunk.LoadoutOn", false); Log("test: LOADOUT without asking the wheel"); }
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
}
