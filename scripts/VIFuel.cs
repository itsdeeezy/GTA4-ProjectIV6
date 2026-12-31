// VI Fuel for GTA IV (ScriptHookDotNet): the GTA VI-Inspired HUD's fuel, replacing GTAMEN00 UVS's fuel module
// (UVS keeps its dealers / garages / workshop; its [Modules] Fuel is switched off). Their numbers (GTA6Hud [FuelStation],
// ViExtras [Nozzle]): a tank lasts 45 minutes of driving, idling burns a quarter of that, a car you find has at least 35 %,
// an empty car stalls, no burning in story missions; a full tank costs $90.
//   In the car at a pump: hold E to fill up (the tank fills on the vehicle card's gauge while you pay).
//   On foot at a pump: E takes the nozzle, E at a car's fuel cap puts it in (the tank fills, you pay as it goes in), E takes
//   it out, E at the pump hangs it up; walk further than the hose (6 m) and it comes off.
// Pumps are the game's own props (BM_gaspump, BM_gaspump2, BM_gaspump3). Gas stations get a short-range fuel blip.
// Other scripts: AppDomain "VIFuel.Level" (float 0..1, the player's vehicle; -1 = none / no fuel) for VI Minimap's card.
using System;
using System.IO;
using System.Diagnostics;
using System.Globalization;
using System.Collections.Generic;
using GTA;
using GTA.Native;

public class VIFuel : Script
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
    bool FuelOn = true, BurnFuel = true, StallWhenEmpty = true, HoldInMissions = true, Nozzle = false, Blips = true;   // Nozzle: experimental (stand-in prop)
    Vehicle engineOffBy;                                                // the car whose engine VI Fuel switched off (filling / empty)
    float MinutesPerTank = 45f, IdleShare = 0.25f, FoundCarMinimum = 0.35f, FullTankCost = 90f, InCarRange = 6f, OnFootRange = 3.5f;
    float SecondsPerTank = 20f, HoseLength = 6f; string NozzleModel = "BM_drill";       // IV has no nozzle model: the closest prop
    int UseKey = 0x45;

    readonly Stopwatch sw = Stopwatch.StartNew(); readonly string dir, log; double now, last; float dt; int frame;
    readonly Dictionary<int, float> tank = new Dictionary<int, float>(); readonly Random rng = new Random();
    int[] pumpHash = new int[0]; bool nearPump; double nextPumpCheck, nextStall, nextMission; bool mission;
    double nextEngine, carTickAt, lastCarTick; bool engineOn = true; string lastPrompt = ""; float lastShown = -1f;
    float payOwed; int nozState; GTA.Object nozObj; Vector3 nozAnchor; Vehicle nozCar; string note = ""; double noteUntil;
    readonly List<Blip> blips = new List<Blip>();
    // gas stations (GTAMEN00 UVS's station list: TerrOil, RON, Globe Oil)
    static readonly float[] STATIONS = { 108.61f, 1136.13f, 13.80f, -1312.78f, 1735.26f, 26.90f, -1390.74f, 29.49f, 6.11f, -434.83f, -19.16f, 9.20f,
        -479.82f, -209.48f, 7.00f, 1454.15f, 1711.66f, 15.89f, 1771.47f, 837.28f, 15.63f, 1124.02f, 329.54f, 28.85f, 1129.32f, -359.83f, 17.98f,
        774.12f, 195.45f, 5.18f, 1331.34f, 899.72f, 12.87f, -1316.57f, 273.35f, 9.78f };

    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id; bool keyWas, testKey;

    public VIFuel()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory; log = Path.Combine(dir, "scripts\\VIFuel.log");
        try { File.Delete(log); } catch { }
        LoadIni();
        try { pumpHash = new int[] { new Model("BM_gaspump").Hash, new Model("BM_gaspump2").Hash, new Model("BM_gaspump3").Hash }; } catch { }
        AppDomain.CurrentDomain.SetData("VI.Fuel.Get",new Func<Vehicle,float>(Level)); AppDomain.CurrentDomain.SetData("VI.Fuel.Set",new Action<Vehicle,float>(SetLevel));      // (1.5) VIGarage: his car keeps its petrol
        AppDomain.CurrentDomain.SetData("VI.Fuel.Film",new Action<Vehicle,Vehicle>(delegate(Vehicle old,Vehicle fresh){SetLevel(fresh,Level(old));}));
        Log("started, pumps " + pumpHash.Length);
        Interval = 0; Tick += OnTick;
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss.fff ") + s + "\r\n"); } catch { } }
    DateTime iniStamp; double iniCheckAt;
    string iniFile;
    void IniWatch(string path)
    {
        if (now < iniCheckAt) return; iniCheckAt = now + 2.0;
        try { DateTime st = Disk.Same(path, iniStamp) ? iniStamp : File.Exists(path) ? File.GetLastWriteTimeUtc(path) : DateTime.MinValue; if (st != iniStamp) { bool first = iniStamp == DateTime.MinValue && st != DateTime.MinValue; iniStamp = st; if (!first) { LoadIni(); Log("ini reloaded"); } } } catch { }
    }
    void LoadIni()
    {
        string p = Path.Combine(dir, "scripts\\VIExtras.ini"); if (!File.Exists(p)) return;
        try
        {
            bool inFuel = false;
            foreach (string raw in File.ReadAllLines(p))
            {
                string ln = raw.Split(';')[0].Trim(); if (ln.StartsWith("[")) { inFuel = ln.ToLowerInvariant() == "[fuel]"; continue; }
                int eq = ln.IndexOf('='); if (!inFuel || eq < 0) continue;
                string k = ln.Substring(0, eq).Trim().ToLowerInvariant(), v = ln.Substring(eq + 1).Trim();
                float f; bool hasF = float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f); bool b = v == "1" || v.ToLowerInvariant() == "true";
                switch (k)
                {
                    case "fuel": FuelOn = b; break;
                    case "burnfuel": BurnFuel = b; break;
                    case "stallwhenempty": StallWhenEmpty = b; break;
                    case "holdinmissions": HoldInMissions = b; break;
                    case "nozzle": Nozzle = b; break;
                    case "blips": Blips = b; break;
                    case "minutespertank": if (hasF) MinutesPerTank = Math.Max(1f, f); break;
                    case "idleshare": if (hasF) IdleShare = f; break;
                    case "foundcarminimum": if (hasF) FoundCarMinimum = f; break;
                    case "fulltankcost": if (hasF) FullTankCost = f; break;
                    case "secondspertank": if (hasF) SecondsPerTank = Math.Max(2f, f); break;
                    case "nozzlemodel": if (v.Length > 0) NozzleModel = v; break;
                    case "hoselength": if (hasF) HoseLength = Math.Max(2f, Math.Min(12f, f)); break;
                }
            }
        }
        catch (Exception ex) { Log("ini: " + ex.Message); }
    }

    readonly Stopwatch costSw = new Stopwatch(); double costSum, costMax, costLogAt; int costN;
    void CostEnd(Action<string> log)
    {
        costSw.Stop(); double ms = costSw.Elapsed.TotalMilliseconds; costSum += ms; if (ms > costMax) costMax = ms; costN++;
        if (sw.Elapsed.TotalSeconds > costLogAt) { costLogAt = sw.Elapsed.TotalSeconds + 10; if (costN > 0 && Disk.Tests) log("cost: avg " + (costSum / costN).ToString("0.000", CultureInfo.InvariantCulture) + " ms, max " + costMax.ToString("0.00", CultureInfo.InvariantCulture) + " ms over " + costN + " frames"); costSum = costMax = 0; costN = 0; }
    }
    void OnTick(object sender, EventArgs e)
    {
        costSw.Reset(); costSw.Start(); promptRow = 0;
        try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); }
        if (ui.Length > 0) { try { MM_UI(1, ui.ToString()); } catch (Exception ex) { uiOk = false; Log("MM_UI: " + ex.Message); } ui.Length = 0; }
        CostEnd(Log);
    }

    static readonly Dictionary<int, bool> usesFuel = new Dictionary<int, bool>();
    static bool UsesFuel(Vehicle v)
    {
        try
        {
            int m = v.Model.Hash; bool r;
            if (usesFuel.TryGetValue(m, out r)) return r;
            r = !(Function.Call<bool>("IS_THIS_MODEL_A_BOAT", m) || Function.Call<bool>("IS_THIS_MODEL_A_HELI", m) || Function.Call<bool>("IS_THIS_MODEL_A_PLANE", m) || Function.Call<bool>("IS_THIS_MODEL_A_TRAIN", m));
            usesFuel[m] = r; return r;
        }
        catch { return true; }
    }
    float Level(Vehicle v)
    {
        int k = v.GetHashCode(); float f;
        if (!tank.TryGetValue(k, out f)) { f = FoundCarMinimum + (float)rng.NextDouble() * (1f - FoundCarMinimum); tank[k] = f; if (tank.Count > 300) tank.Clear(); }
        return f;
    }
    void SetLevel(Vehicle v, float f) { tank[v.GetHashCode()] = Math.Max(0f, Math.Min(1f, f)); }
    bool KeyDown() { if (testKey) return true; try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); if (pid != myPid) return false; } catch { } return (GetAsyncKeyState(UseKey) & 0x8000) != 0; }
    void Note(string s, double secs) { note = s; noteUntil = now + secs; }
    bool PumpNear(Vector3 p, float r)
    {
        foreach (int h in pumpHash) { try { if (Function.Call<bool>("DOES_OBJECT_OF_TYPE_EXIST_AT_COORDS", p.X, p.Y, p.Z, r, h)) return true; } catch { } }
        return false;
    }
    bool Pay(float dollars)
    {
        payOwed += dollars; int whole = (int)payOwed; if (whole <= 0) return true;
        int cash = Player.Money; if (cash < whole) return false;
        Player.Money = cash - whole; payOwed -= whole; return true;
    }

    void Frame()
    {
        frame++; now = sw.Elapsed.TotalSeconds; dt = (float)Math.Min(0.1, now - last); last = now;
        IniWatch(iniFile ?? (iniFile = Path.Combine(dir, "scripts\\VIExtras.ini")));
        Ped me = Player.Character; if (me == null || !me.Exists()) return;
        if (!FuelOn || !Blips) { if (blips.Count > 0) { foreach (Blip b in blips) { try { b.Delete(); } catch { } } blips.Clear(); } }
        if (!FuelOn) { if (nozState != 0) DropNozzle(""); try { AppDomain.CurrentDomain.SetData("VIFuel.Level", -1f); } catch { } return; }
        if (Blips && blips.Count == 0 && now > 3) MakeBlips();
        TestHook();
        if (now > nextMission) { nextMission = now + 1; try { mission = Function.Call<bool>("GET_MISSION_FLAG"); } catch { } }
        bool key = KeyDown(), pressed = key && !keyWas; keyWas = key; testKey = false;
        Vehicle v = null; try { if (me.isInVehicle()) v = me.CurrentVehicle; } catch { }
        float shown = -1f;
        bool filling = nearPump && key;
        if (engineOffBy != null && (v == null || v != engineOffBy)) engineOffBy = null;   // got out: the game restarts it on entry
        if (v != null && now < carTickAt && !filling)                       // between the 5-a-second samples: only the prompt
        {
            if (nearPump && now >= noteUntil) Prompt(lastPrompt, -1f);
            try { AppDomain.CurrentDomain.SetData("VIFuel.Level", lastShown); } catch { }
            if (now < noteUntil) Prompt(note, -1f);
            return;
        }
        float stepDt = v != null ? (float)Math.Min(1.0, now - lastCarTick) : dt; if (v != null) { lastCarTick = now; carTickAt = now + 0.2; }
        if (filling) stepDt = dt;
        if (v != null && v.Exists() && UsesFuel(v))
        {
            if (nozState != 0) DropNozzle("");
            float f = Level(v); shown = f;
            bool driver = false; try { driver = v.GetPedOnSeat(VehicleSeat.Driver) == me; } catch { }
            float speed = 0f; try { speed = v.Speed; } catch { }
            if (driver && BurnFuel && !(HoldInMissions && mission))
            {
                // GTA IV 1.2 has no IS_CAR_ENGINE_ON: a car the player drives runs, unless it is empty (stalled by us)
                bool engine = f > 0.0005f;
                if (engine) { f -= stepDt * (speed > 1.5f ? 1f : IdleShare) / (MinutesPerTank * 60f); SetLevel(v, f); }
            }
            if (driver && StallWhenEmpty && f <= 0.0005f && now > nextStall) { nextStall = now + 0.25; try { Function.Call("SET_CAR_ENGINE_ON", v, false, true); engineOffBy = v; } catch { } if (now > noteUntil) Note("Out of fuel", 2.5); }
            // the engine back on once we stop holding it off (Roforme's softlock: the car stayed dead until you got out and in)
            if (driver && engineOffBy == v && !(nearPump && key && f < 0.999f) && f > 0.0005f)
            {
                try { Function.Call("SET_CAR_ENGINE_ON", v, true, false); } catch { }
                engineOffBy = null; Log("engine back on (fuel " + (int)(f * 100f + 0.5f) + "%)");
            }
            // at a pump: hold E to fill up
            if (now > nextPumpCheck) { nextPumpCheck = now + 0.4; nearPump = driver && speed < 1.5f && PumpNear(v.Position, InCarRange); }
            if (nearPump)
            {
                if (key && f < 0.999f)
                {
                    float add = Math.Min(1f - f, dt / SecondsPerTank);
                    if (Pay(add * FullTankCost)) { SetLevel(v, f + add); shown = f + add; try { Function.Call("SET_CAR_ENGINE_ON", v, false, false); engineOffBy = v; } catch { } }
                    else Note("You can't pay for more fuel", 2.0);
                    Prompt("Filling up  " + (int)(Math.Min(1f, f) * 100f + 0.5f) + "%", f);
                }
                else { lastPrompt = f >= 0.999f ? "The tank is full" : "Hold E to fill up  ($" + (int)Math.Ceiling((1f - f) * FullTankCost) + " for a full tank)"; Prompt(lastPrompt, -1f); }
            }
        }
        else if (Nozzle) OnFoot(me, pressed, key);
        lastShown = shown;
        try { AppDomain.CurrentDomain.SetData("VIFuel.Level", shown); } catch { }
        if (now < noteUntil) Prompt(note, -1f);
    }

    // ------------------------------------------------------------------ the nozzle (on foot)
    Vehicle CapCar(Ped me, out Vector3 cap)
    {
        cap = new Vector3(0, 0, 0);
        try
        {
            Vehicle best = null; float bd = 1.7f; Vector3 p = me.Position;
            foreach (Vehicle c in World.GetVehicles(p, 6f))
            {
                if (c == null || !c.Exists() || !UsesFuel(c)) continue;
                foreach (float side in new float[] { -1f, 1f })
                {
                    Vector3 q = c.GetOffsetPosition(new Vector3(side * 1.0f, -1.3f, 0.35f)); float d = (q - p).Length();
                    if (d < bd) { bd = d; best = c; cap = q; }
                }
            }
            return best;
        }
        catch { return null; }
    }
    void OnFoot(Ped me, bool pressed, bool key)
    {
        if (now > nextPumpCheck) { nextPumpCheck = now + 0.3; nearPump = me.isAlive && PumpNear(me.Position, OnFootRange); }
        if (nozState == 0)
        {
            if (!nearPump || mission) return;
            Prompt("Press E to take the nozzle", -1f);
            if (pressed) TakeNozzle(me);
            return;
        }
        if (!me.isAlive) { DropNozzle(""); return; }
        float hose = (me.Position - nozAnchor).Length();
        if (hose > HoseLength + 1.0f) { DropNozzle("The hose came off the pump"); return; }
        if (nozState == 1)
        {
            Vector3 cap; Vehicle c = CapCar(me, out cap);
            if (c != null) { float f = Level(c); Prompt(f >= 0.999f ? "The tank is full" : "Press E to put the nozzle in", f); if (pressed && f < 0.999f) { nozCar = c; nozState = 2; Log("nozzle in"); } }
            else if (nearPump) { Prompt("Press E to hang up the nozzle", -1f); if (pressed) DropNozzle(""); }
            else Prompt("Take the nozzle to the car's fuel cap", -1f);
            Hose(me);
            return;
        }
        // 2: filling
        Vector3 cap2; Vehicle c2 = CapCar(me, out cap2);
        if (nozCar == null || !nozCar.Exists() || c2 != nozCar) { nozState = 1; nozCar = null; return; }
        float lv = Level(nozCar);
        if (lv < 0.999f)
        {
            float add = Math.Min(1f - lv, dt / SecondsPerTank);
            if (Pay(add * FullTankCost)) { lv += add; SetLevel(nozCar, lv); } else Note("You can't pay for more fuel", 2.0);
        }
        Prompt((lv >= 0.999f ? "Full - " : "Filling  ") + (int)(lv * 100f + 0.5f) + "%   Press E to take the nozzle out", lv);
        if (pressed) { nozState = 1; nozCar = null; Log("nozzle out at " + (int)(lv * 100) + "%"); }
        Hose(me);
    }
    void TakeNozzle(Ped me)
    {
        nozAnchor = me.Position; nozState = 1; nozCar = null;
        try
        {
            Model m = new Model(NozzleModel);
            try { Function.Call("REQUEST_MODEL", m.Hash); for (int i = 0; i < 40 && !Function.Call<bool>("HAS_MODEL_LOADED", m.Hash); i++) Wait(25); } catch { }
            nozObj = World.CreateObject(m, me.Position + new Vector3(0, 0, 1f));
            bool ok = nozObj != null && nozObj.Exists();
            if (ok) { nozObj.Collision = false; nozObj.AttachToPed(me, Bone.RightHand, new Vector3(0.08f, 0.03f, -0.03f), new Vector3(0f, 0f, 0f)); nozObj.Visible = true; }
            Log("nozzle prop " + NozzleModel + (ok ? " in the hand" : " NOT created (model valid " + m.isValid + ")"));
        }
        catch (Exception ex) { Log("nozzle prop: " + ex.Message); }
        Log("nozzle taken");
    }
    void DropNozzle(string why)
    {
        try { if (nozObj != null && nozObj.Exists()) nozObj.Delete(); } catch { }
        nozObj = null; nozState = 0; nozCar = null; if (why.Length > 0) Note(why, 2.5);
        Log("nozzle back" + (why.Length > 0 ? " (" + why + ")" : ""));
    }
    void Hose(Ped me)
    {
        try { Vector3 h = me.GetBonePosition(Bone.RightHand); Function.Call("LINE", nozAnchor.X, nozAnchor.Y, nozAnchor.Z + 0.6f, h.X, h.Y, h.Z); } catch { }
    }

    // ------------------------------------------------------------------ prompt: VI Bank's box (top left), with a fill bar
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi", CallingConvention = System.Runtime.InteropServices.CallingConvention.Cdecl, CharSet = System.Runtime.InteropServices.CharSet.Ansi)]
    static extern void MM_UI(int slot, string cmds);
    bool uiOk = true; readonly System.Text.StringBuilder ui = new System.Text.StringBuilder(); int promptRow;
    static string N(float v) { return v.ToString("0.##", CultureInfo.InvariantCulture); }
    void UiPrompt(string text, float fill)
    {
        // "Hold E to fill up ..." -> key E, "Hold to fill up ..."; "Press E to take the nozzle" -> key E, "Take the nozzle"
        string key = "", t = text;
        if (t.StartsWith("Hold E to ")) { key = "E"; t = "Hold to " + t.Substring(10); }
        else if (t.StartsWith("Press E to ")) { key = "E"; t = t.Substring(11); t = char.ToUpperInvariant(t[0]) + t.Substring(1); }
        else { int i = t.IndexOf("Press E to "); if (i > 0) { key = "E"; string rest = t.Substring(i + 11); t = t.Substring(0, i).TrimEnd() + "  " + char.ToUpperInvariant(rest[0]) + rest.Substring(1); } }
        ui.Append("H ").Append(N(fill)).Append('|').Append(key).Append('|').Append(t.Replace('\n', ' ')).Append('\n');
        promptRow++;
    }
    void Prompt(string s, float fill)
    {
        if (uiOk) { UiPrompt(s, fill); return; }
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        float x = 0.06f, y = 0.30f, w = 0.24f, h = fill >= 0f ? 0.052f : 0.04f;
        Function.Call("DRAW_RECT", x + w / 2f, y + h / 2f, w, h, 12, 14, 18, 215);
        Function.Call("DRAW_RECT", x + 0.014f, y + 0.020f, 0.016f, 0.026f, 238, 238, 240, 240);
        Txt("E", x + 0.0095f, y + 0.008f, 0.30f, 12, 12, 14);
        Txt(s, x + 0.028f, y + 0.008f, 0.28f, 238, 238, 240);
        if (fill >= 0f)
        {
            float bw = w - 0.036f; Function.Call("DRAW_RECT", x + 0.028f + bw / 2f, y + 0.043f, bw, 0.005f, 60, 60, 66, 220);
            int r = fill > 0.25f ? 120 : fill > 0.10f ? 226 : 214, g = fill > 0.25f ? 200 : fill > 0.10f ? 184 : 70, b = fill > 0.25f ? 132 : fill > 0.10f ? 74 : 70;
            Function.Call("DRAW_RECT", x + 0.028f + bw * Math.Min(1f, fill) / 2f, y + 0.043f, bw * Math.Min(1f, fill), 0.005f, r, g, b, 240);
        }
    }
    void Txt(string s, float x, float y, float sc, int r, int g, int b)
    {
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", r, g, b, 255);
        Function.Call("SET_TEXT_CENTRE", false); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0); Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y, "STRING", s);
    }

    void MakeBlips()
    {
        for (int i = 0; i + 2 < STATIONS.Length; i += 3)
        {
            try
            {
                Blip b = Blip.AddBlip(new Vector3(STATIONS[i], STATIONS[i + 1], STATIONS[i + 2]));
                if (b == null) continue;
                b.Icon = (BlipIcon)82; b.ShowOnlyWhenNear = true; b.Name = "Gas Station"; blips.Add(b);
            }
            catch (Exception ex) { Log("blip: " + ex.Message); break; }
        }
        Log("station blips " + blips.Count);
    }

    // test hook (<game>\vifuel_test.txt, re-read when it changes): "level N" (0..1, this car), "e" (one E press), "hold S"
    DateTime testStamp; double holdUntil;
    int testLook;
    void TestHook()
    {
        if (now < holdUntil) testKey = true;
        if (frame % 15 != 0) return;
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(dir, "vifuel_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            foreach (string raw in File.ReadAllLines(p))
            {
                string[] a = raw.Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue;
                Log("test: " + raw.Trim()); Ped me = Player.Character;
                if (a[0] == "level" && me.isInVehicle()) SetLevel(me.CurrentVehicle, float.Parse(a[1], CultureInfo.InvariantCulture));
                if (a[0] == "spd") { float sp = -1f; try { if (me.isInVehicle()) sp = me.CurrentVehicle.Speed; } catch { } Log("test spd " + sp.ToString("0.0", CultureInfo.InvariantCulture) + " m/s"); }
                if (a[0] == "e") { testKey = true; keyWas = false; }
                if (a[0] == "hold") holdUntil = now + float.Parse(a[1], CultureInfo.InvariantCulture);
                if (a[0] == "atcap")                                          // stand at the fuel cap of the nearest car
                {
                    Vehicle best = null; float bd = 25f;
                    foreach (Vehicle c in World.GetVehicles(me.Position, 25f)) { if (c == null || !c.Exists()) continue; float d = (c.Position - me.Position).Length(); if (d < bd) { bd = d; best = c; } }
                    if (best != null) { Vector3 q = best.GetOffsetPosition(new Vector3(-1.05f, -1.3f, 0f)); me.Position = new Vector3(q.X, q.Y, q.Z); me.Heading = best.Heading - 90f; Log("test: at the cap of a car " + bd.ToString("0.0") + " m away"); }
                    else Log("test: no car near");
                }
                if (a[0] == "pump") { me.Position = new Vector3(112.5f, 1133.5f, 14.5f); }
                if (a[0] == "exit" && me.isInVehicle()) { try { Function.Call("TASK_LEAVE_CAR", me, me.CurrentVehicle); } catch (Exception ex) { Log("exit: " + ex.Message); } }
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
}
