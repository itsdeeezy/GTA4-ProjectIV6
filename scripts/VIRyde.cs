// VI Ryde (GTA 6 bundle, 2026-11-26): GTA 6's RydeMe rides for GTA IV - a real driver, no teleport. The user's PS5 (live
// footage gta6ref\live, 45-115 s): Trip Details -> Book Ryde -> "Your driver is on the way" -> "Your driver has arrived" ->
// you get in, the driver takes you there; Cancel Ryde before the pick-up. Standard Ryde = a plain sedan, Premium Ryde = a
// nicer car. The fare is paid with BuckMe (VI Bank) at the end; cash when the bank is not there.
//  - booked: the car comes from ~150 m away on the road network and stops by you (moved there after 90 s if stuck)
//  - E near it: you get in the back; the driver drives to the destination; "skip" fades and puts the car there
//  - arrived: the car stops, then you get out, the driver leaves.
//  - (1.5, Nexus 1199796) a driver who hangs somewhere backs up and drives on, then is put back on the road; no ride ends by the clock
// Phone link: AppDomain "VI.RideCmd" ("book x y z type fare|name|area", "cancel", "skip"), "VI.Ride" (state|fare|type|
// name|area|seconds) - state 0 none, 1 on the way, 2 arrived, 3 riding, 4 there. Log scripts\VIRyde.log.
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;
using GTA;
using GTA.Native;

public class VIRyde : Script
{
    // (round 1207, bug 1187768) the README advertises E / A for getting in, but only the keyboard was read. The same pad scan
    // the bundle's other scripts use: any of the four XInput slots (Steam Input and DS4Windows can put the pad anywhere),
    // empty slots asked again every 2 s.
    [StructLayout(LayoutKind.Sequential)] struct XPad { public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [StructLayout(LayoutKind.Sequential)] struct XState { public uint packet; public XPad pad; }
    [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetStateRaw(uint index, out XState st);
    static int padSlotAny = -1, padScanTick;
    // (1209b, tests only) <game>\pad_test.txt "rx ry buttons [lx ly]" - iFruit's fake pad file, read here too, so a test's A button
    // reaches this script's own XInput read (B12: "can't get in with a controller")
    static int padFakeAt; static bool padFakeOn; static ushort padFakeBtn;
    static bool PadFake(out XState st)
    {
        st = new XState(); int t = Environment.TickCount;
        if (padFakeAt == 0 || unchecked(t - padFakeAt) > 400)
        {
            padFakeAt = t == 0 ? 1 : t; padFakeOn = false;
            try { string f = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "pad_test.txt"); if (Disk.There(f)) { string[] v = File.ReadAllText(f).Trim().Split(new char[] { ' ' }, StringSplitOptions.RemoveEmptyEntries); padFakeBtn = v.Length > 2 ? ushort.Parse(v[2]) : (ushort)0; padFakeOn = true; } } catch { }
        }
        if (!padFakeOn) return false;
        st.pad.buttons = padFakeBtn; return true;
    }
    static uint XInputGetState(out XState st)
    {
        if (PadFake(out st)) return 0;
        if (padSlotAny >= 0) { if (XInputGetStateRaw((uint)padSlotAny, out st) == 0) return 0; padSlotAny = -1; }
        st = new XState();
        if (padScanTick != 0 && unchecked(Environment.TickCount - padScanTick) < 2000) return 1167;
        padScanTick = Environment.TickCount; if (padScanTick == 0) padScanTick = 1;
        for (uint i = 0; i < 4; i++) if (XInputGetStateRaw(i, out st) == 0) { padSlotAny = (int)i; return 0; }
        return 1167;
    }
    static bool PadA()
    {
        try { XState st; if (XInputGetState(out st) == 0) return (st.pad.buttons & 0x1000) != 0; } catch { }
        return false;
    }
    int state, type, fare; Vector3 dest, pickup; string destName = "", destArea = "";
    Vehicle car; Ped driver; Blip blip; DateTime at = DateTime.MinValue, helpAt = DateTime.MinValue; bool eWas; int skipPh; DateTime skipAt; Vector3 skipTo; float skipHead; bool skipDrive;
    // (1.5) is it getting anywhere? moveAt = when it last had moved 4 m; stuckStep 1 = backed up, 2 = put on the road
    Vector3 movePos; DateTime moveAt = DateTime.MinValue, reverseTill = DateTime.MinValue, brakeAt = DateTime.MinValue; int stuckStep, putBack;
    void Moving() { movePos = car.Position; moveAt = DateTime.Now; stuckStep = 0; }
    static float Flat(Vector3 a, Vector3 b) { float x = a.X - b.X, y = a.Y - b.Y; return (float)Math.Sqrt(x * x + y * y); }
    static bool Lane(Vector3 near, float least, float most, Func<Vector3, bool> good, out Vector3 at, out float head)
    {   // a road point round "near" that nobody stands on
        at = near; head = 0f;
        for (int n = 1; n <= 40; n++)
        {
            GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float), h = typeof(float);
            try { if (!Function.Call<bool>("GET_NTH_CLOSEST_CAR_NODE_WITH_HEADING", near.X, near.Y, near.Z, n, x, y, z, h)) continue; } catch { continue; }
            Vector3 p = new Vector3(x, y, z); float d = Flat(p, near); if ((p.X == 0f && p.Y == 0f) || d < least || d > most || Math.Abs(p.Z - near.Z) > 25f || (good != null && !good(p))) continue;
            bool free = true; try { foreach (Vehicle v in World.GetVehicles(p, 5f)) if (v != null && v.Exists()) { free = false; break; } } catch { }
            if (!free) continue;
            at = p; head = h; return true;
        }
        return false;
    }
    bool testJam;
    bool Unseen(Vector3 p)
    {   // behind the camera, so no car appears before his eyes
        try { Vector3 c = Game.CurrentCamera.Position, d = Game.CurrentCamera.Direction; return (p.X - c.X) * d.X + (p.Y - c.Y) * d.Y < 0f; } catch { return true; }
    }
    void DriveTo(Vector3 to, float speed, float stop) { try { Function.Call("TASK_CAR_DRIVE_TO_COORD", driver, car, to.X, to.Y, to.Z, speed, 0, 0, 0, stop, -1); } catch (Exception ex) { Log("drive: " + ex.Message); } }
    void Ride() { DriveTo(Flat(car.Position, dest) < 150f ? Node(dest) : dest, 16f, 6f); }
    void Fetch(Ped me) { pickup = Node(me.Position); DriveTo(pickup, 14f, 6f); }
    bool Hangs(Action again)
    {   // true = it hangs although it has backed up once
        if (Flat(car.Position, movePos) > 4f) { if (stuckStep > 0) Log("drives again"); Moving(); return false; }
        double s = (DateTime.Now - moveAt).TotalSeconds;
        if (reverseTill != DateTime.MinValue && DateTime.Now > reverseTill) { reverseTill = DateTime.MinValue; again(); }
        if (s > 20 && stuckStep == 0) { stuckStep = 1; reverseTill = DateTime.Now.AddSeconds(2.2); try { Function.Call("TASK_CAR_TEMP_ACTION", driver, car, 3, 2000); } catch { } Log("the driver hangs: backing up"); }
        return s > 34 && stuckStep == 1;
    }
    string logPath;
    public VIRyde()
    {
        logPath = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "scripts\\VIRyde.log");
        try { File.WriteAllText(logPath, DateTime.Now.ToString("HH:mm:ss") + " VI Ryde started\r\n"); } catch { }
        OptInit(); LoadIni();
        Interval = Enabled ? 100 : 250; Tick += OnTick;
    }
    void Log(string s) { try { File.AppendAllText(logPath, DateTime.Now.ToString("HH:mm:ss") + " " + s + "\r\n"); } catch { } }
    // (patch_popups 2026-12-02) a prompt for VI HUD's help queue (GTA 6's help box); false = VI HUD is not running
    static bool HudHelp(string lines)
    {
        try
        {
            AppDomain d = AppDomain.CurrentDomain; object al = d.GetData("VIHud.Alive");
            if (!(al is int) || Math.Abs(unchecked(Environment.TickCount - (int)al)) >= 2000) return false;
            string q = d.GetData("VI.HelpQ") as string; d.SetData("VI.HelpQ", (q ?? "") + lines); return true;
        }
        catch { return false; }
    }
    void LoadModel(int hash) { try { Function.Call("REQUEST_MODEL", hash); for (int i = 0; i < 40 && !Function.Call<bool>("HAS_MODEL_LOADED", hash); i++) Wait(50); } catch { } }
    static Vector3 Node(Vector3 p)
    {
        try { GTA.Native.Pointer nx = typeof(float), ny = typeof(float), nz = typeof(float); Function.Call("GET_CLOSEST_CAR_NODE", p.X, p.Y, p.Z, nx, ny, nz); Vector3 n = new Vector3(nx, ny, nz); if (n.Length() > 1f) return n; } catch { }
        return p;
    }
    void Notice(string title, string text)
    {
        try { string nq0 = AppDomain.CurrentDomain.GetData("VI.NoticeQ") as string; AppDomain.CurrentDomain.SetData("VI.NoticeQ", (nq0 ?? "") + (title + "|" + text).Replace("\n", " ") + "\n"); } catch { }
        Log("notice: " + text);
    }
    void Publish()
    {
        int secs = (int)(DateTime.Now - at).TotalSeconds;
        try { AppDomain.CurrentDomain.SetData("VI.Ride", state + "|" + fare + "|" + type + "|" + destName + "|" + destArea + "|" + secs); } catch { }
    }
    bool Pay(int amount)
    {
        try
        {
            AppDomain d = AppDomain.CurrentDomain; object al = d.GetData("VIBank.Alive");
            Func<long, string, bool> ch = d.GetData("VIBank.Charge") as Func<long, string, bool>;
            if (ch != null && al is int && Math.Abs(Environment.TickCount - (int)al) < 3000 && ch(amount, "RydeMe")) { Log("paid $" + amount + " with BuckMe"); return true; }
        }
        catch (Exception ex) { Log("buckme: " + ex.Message); }
        try { Player.Money = Math.Max(0, Player.Money - amount); } catch { }
        Log("paid $" + amount + " cash"); return true;
    }
    // (opt 2026-12-03) the in-game options (VIOptions: hold V / pad Back, OPTIONS) write scripts\VIRyde.ini: it is read
    // again within 2 s of a change (its write time); Enabled=0 cleans up and the script rests until Enabled=1
    string optIni; DateTime optStamp; int optAt;
    DateTime OptStampNow() { try { if (Disk.Same(optIni, optStamp)) return optStamp; return File.Exists(optIni) ? File.GetLastWriteTimeUtc(optIni) : DateTime.MinValue; } catch { return optStamp; } }
    void OptInit() { optIni = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"scripts\VIRyde.ini"); optStamp = OptStampNow(); optAt = Environment.TickCount; }
    bool OptChanged()
    {
        int t = Environment.TickCount; if (unchecked(t - optAt) < 2000) return false; optAt = t;
        DateTime st = OptStampNow(); if (st == optStamp) return false; optStamp = st; return true;
    }
    bool Enabled = true;
    void LoadIni()
    {
        try
        {
            if (File.Exists(optIni)) foreach (string ln in File.ReadAllLines(optIni))
            {
                string[] kv = ln.Split('='); if (kv.Length != 2) continue; string k = kv[0].Trim().ToLowerInvariant(), v = kv[1].Split(';')[0].Trim().ToLowerInvariant();
                bool bv = v == "1" || v == "true" || v == "on";
                if (k == "enabled") Enabled = bv;
            }
        }
        catch { optStamp = DateTime.MinValue; }
    }
    void OptOff(Ped me)
    {   // (opt) a ryde under way ends: riding = the driver stops and lets him out (no fare); else cancelled
        if (skipPh != 0) { try { Function.Call("DO_SCREEN_FADE_IN", 300); } catch { } skipPh = 0; }
        if (state == 0) return;
        bool inIt = false; try { inIt = car != null && car.Exists() && me.isInVehicle() && me.CurrentVehicle == car; } catch { }
        if (inIt)
        {
            try { if (blip != null) blip.Delete(); } catch { } blip = null;
            try { if (driver != null && driver.Exists()) { Function.Call("TASK_CAR_TEMP_ACTION", driver, car, 1, 8000); driver.NoLongerNeeded(); } } catch { }
            try { me.Task.LeaveVehicle(car, true); } catch { }
            try { car.NoLongerNeeded(); } catch { }
            driver = null; car = null; state = 0; Log("ryde over: switched off in the options (no fare)");
            Notice("RydeMe", "RydeMe was switched off - this ryde is free");
        }
        else { Release("switched off in the options"); Notice("RydeMe", "Your ryde was cancelled"); }
    }
    void OnTick(object sender, EventArgs e)
    {
        Ped me; try { me = Player.Character; if (me == null || !me.Exists()) return; } catch { return; }
        if (OptChanged())
        {   // (opt)
            bool was = Enabled; LoadIni();
            if (was && !Enabled) { OptOff(me); Interval = 250; Log("switched off in the options"); }
            else if (!was && Enabled) { Interval = 100; Log("switched on in the options"); }
        }
        if (!Enabled)
        {   // the phone may still ask: no ryde, said so
            string oc = null; try { oc = AppDomain.CurrentDomain.GetData("VI.RideCmd") as string; } catch { }
            if (!string.IsNullOrEmpty(oc)) { try { AppDomain.CurrentDomain.SetData("VI.RideCmd", null); } catch { } Log("cmd while off: " + oc); if (oc.StartsWith("book")) Notice("RydeMe", "RydeMe is switched off in the options"); }
            Publish(); return;
        }
        try
        {   // TEST ONLY: viryde_cmd.txt in the game folder (getin / skip / cancel), read and removed
            string tf = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "viryde_cmd.txt");
            if (Disk.There(tf)) { string t = File.ReadAllText(tf).Trim(); File.Delete(tf); Log("test: " + t);
                if (t == "getin" && car != null && car.Exists()) { try { me.Task.EnterVehicle(car, VehicleSeat.RightRear); } catch { } }
                else if (t == "skip" || t == "cancel" || t.StartsWith("book ")) { try { AppDomain.CurrentDomain.SetData("VI.RideCmd", t); } catch { } }
                else if (t == "arrive" && state == 1 && car != null && car.Exists()) { at = DateTime.Now.AddSeconds(-100); }      // (the 90 s rule moves it to him)
                else if (t == "jam") { testJam = !testJam; if (!testJam && car != null) try { car.FreezePosition = false; } catch { } }      // (it cannot move: what a wall in front of it does)
                else if (t == "state") Log("test: state " + state + ", car " + (car != null && car.Exists() ? (int)car.Position.DistanceTo(me.Position) + " m" : "none") + ", in it " + (car != null && car.Exists() && me.isInVehicle() && me.CurrentVehicle == car) + ", pad A " + PadA()); }
        }
        catch { }
        try { Commands(me); Step(me); } catch (Exception ex) { Log("tick: " + ex.Message); }
        Publish();
    }
    void Commands(Ped me)
    {
        string cmd = null; try { cmd = AppDomain.CurrentDomain.GetData("VI.RideCmd") as string; } catch { }
        if (string.IsNullOrEmpty(cmd)) return;
        try { AppDomain.CurrentDomain.SetData("VI.RideCmd", null); } catch { }
        Log("cmd: " + cmd);
        string[] a = cmd.Split(new char[] { ' ' }, 6);
        if (a[0] == "book" && a.Length >= 6 && state == 0)
        {
            System.Globalization.CultureInfo ci = System.Globalization.CultureInfo.InvariantCulture;
            dest = new Vector3(float.Parse(a[1], ci), float.Parse(a[2], ci), float.Parse(a[3], ci)); type = int.Parse(a[4]);
            string[] r = a[5].Split('|'); int.TryParse(r[0], out fare); destName = r.Length > 1 ? r[1] : ""; destArea = r.Length > 2 ? r[2] : "";
            Book(me);
        }
        else if (a[0] == "cancel" && (state == 1 || state == 2)) { Release("cancelled"); Notice("RydeMe", "Your ryde was cancelled"); }
        else if (a[0] == "skip" && state == 3 && skipPh == 0) { skipPh = 1; skipAt = DateTime.Now; skipDrive = false; Function.Call("DO_SCREEN_FADE_OUT", 600); }
    }
    void Book(Ped me)
    {
        pickup = Node(me.Position);
        double ang = new Random().NextDouble() * Math.PI * 2;
        Vector3 from; float fh = -1f; if (!Lane(me.Position, 90f, 220f, Unseen, out from, out fh)) { fh = -1f; from = Node(me.Position + new Vector3((float)Math.Cos(ang) * 150f, (float)Math.Sin(ang) * 150f, 0f)); }
        Model m = new Model(type == 1 ? "SCHAFTER" : "ORACLE"); LoadModel(m.Hash);
        car = World.CreateVehicle(m, from);
        // (w1634) "No drivers nearby" on a busy street: the car model had not streamed in within 2 s (cops and traffic loading),
        // or the road 150 m off was not loaded. Tried again: up to 3 s more for the model, a road 70 m off, then the other model
        for (int tr = 0; tr < 2 && (car == null || !car.Exists()); tr++)
        {
            if (tr == 1) { m = new Model(type == 1 ? "ORACLE" : "SCHAFTER"); try { Function.Call("REQUEST_MODEL", m.Hash); } catch { } }
            bool ml = false; for (int i = 0; i < 60; i++) { try { ml = Function.Call<bool>("HAS_MODEL_LOADED", m.Hash); } catch { } if (ml) break; Wait(50); }
            from = Node(me.Position + new Vector3((float)Math.Cos(ang) * 70f, (float)Math.Sin(ang) * 70f, 0f));
            car = World.CreateVehicle(m, from);
            Log("book: try " + (tr + 2) + " (" + (tr == 1 ? "other model, " : "") + "model " + (ml ? "loaded" : "NOT loaded") + ", road 70 m off) -> " + (car != null && car.Exists() ? "a car" : "none"));
        }
        if (car == null || !car.Exists()) { Log("no car"); Notice("RydeMe", "No drivers nearby. Try again later."); return; }
        if (fh >= 0f) try { car.Heading = fh; } catch { }
        try { Function.Call("SET_CAR_AS_MISSION_CAR", car); } catch { }
        try { Function.Call("CHANGE_CAR_COLOUR", car, type == 1 ? 0 : 1, type == 1 ? 0 : 1); } catch { }
        Model pm = new Model("M_M_TAXIDRIVER"); LoadModel(pm.Hash);
        try { driver = car.CreatePedOnSeat(VehicleSeat.Driver, pm); } catch { driver = null; }
        if (driver == null || !driver.Exists()) { try { car.Delete(); } catch { } car = null; Log("no driver"); return; }
        try { Function.Call("SET_CHAR_CANT_BE_DRAGGED_OUT", driver, true); Function.Call("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", driver, true); } catch { }
        DriveTo(pickup, 14f, 6f); Moving(); putBack = 0; reverseTill = brakeAt = DateTime.MinValue;
        try { blip = car.AttachBlip(); blip.Color = (BlipColor)17; blip.Name = "RydeMe"; } catch { }
        state = 1; at = DateTime.Now; Log("booked " + (type == 1 ? "Premium" : "Standard") + " to " + destName + " ($" + fare + "), car " + (int)from.DistanceTo(me.Position) + " m away");
    }
    void Release(string why)
    {
        try { if (blip != null) blip.Delete(); } catch { } blip = null;
        if (driver != null && driver.Exists()) { try { driver.Task.CruiseWithVehicle(car, 12f, true); driver.NoLongerNeeded(); } catch { } }
        if (car != null && car.Exists()) { try { car.NoLongerNeeded(); } catch { } }
        if (skipPh != 0) { try { Function.Call("DO_SCREEN_FADE_IN", 300); } catch { } }      // (w1635) a ryde that ends mid-skip never leaves the screen faded out
        driver = null; car = null; state = 0; skipPh = 0; Log("ryde over: " + why);
    }
    DateTime wantedSince = DateTime.MinValue;
    void Step(Ped me)
    {
        if (state == 0) return;
        bool ok = car != null && car.Exists() && driver != null && driver.Exists();
        bool dead = false; try { dead = !ok || Function.Call<bool>("IS_CAR_DEAD", car) || driver.isDead; } catch { dead = true; }
        if (dead) { Release("car or driver gone"); Notice("RydeMe", "Your ryde was cancelled"); return; }
        int wanted = 0; try { wanted = Player.WantedLevel; } catch { }
        // (w1629) only stars that stay: VI HUD drops new stars to 0 for a moment while a witness decides whether to call, and a
        // single frame of them cancelled the ryde ("ryde over: wanted" 3 s after booking)
        if (wanted > 0) { if (wantedSince == DateTime.MinValue) wantedSince = DateTime.Now; } else wantedSince = DateTime.MinValue;
        if (wanted > 0 && state != 3 && (DateTime.Now - wantedSince).TotalSeconds > 1.5) { Release("wanted"); Notice("RydeMe", "Your driver cancelled the ryde"); return; }
        bool inIt = false, asDriver = false; try { inIt = me.isInVehicle() && me.CurrentVehicle == car; asDriver = inIt && car.GetPedOnSeat(VehicleSeat.Driver) == me; } catch { }
        if (asDriver) { Release("he took the car"); return; }
        if (testJam) { if (skipPh == 1 && skipDrive) testJam = false; else try { car.FreezePosition = true; } catch { } if (!testJam) try { car.FreezePosition = false; } catch { } }
        if (state == 1)
        {
            float d = car.Position.DistanceTo(me.Position);
            // (1.5) he hangs, or is not here after 90 s: from a road behind him, 45 to 110 m off - no more out of nowhere at his feet
            bool late = (DateTime.Now - at).TotalSeconds > 90;
            if (d >= 16f && Flat(car.Position, pickup) >= 14f && (Hangs(delegate { Fetch(me); }) || late) && Unseen(car.Position))
            {
                Vector3 q; float qh; if (Lane(me.Position, 45f, 110f, Unseen, out q, out qh)) { car.Position = q; car.Heading = qh; try { car.PlaceOnGroundProperly(); } catch { } Fetch(me); Log("put on the road behind him, " + (int)Flat(q, me.Position) + " m off"); }
                Moving(); at = DateTime.Now;
            }
            else if (late && Flat(pickup, me.Position) > 30f) { Fetch(me); at = DateTime.Now; }      // (he walked on)
            if (d < 16f || Flat(car.Position, pickup) < 14f)
            {
                try { Function.Call("TASK_CAR_TEMP_ACTION", driver, car, 1, 60000); } catch { }      // (stand still)
                state = 2; at = DateTime.Now; Notice("RydeMe", "Your driver has arrived");
            }
            return;
        }
        if (state == 2)
        {
            if (inIt)
            {
                Ride(); Moving(); putBack = 0; reverseTill = brakeAt = DateTime.MinValue;
                state = 3; at = DateTime.Now; Log("riding to " + destName); return;
            }
            float d = car.Position.DistanceTo(me.Position);
            bool eNow = false; try { eNow = Game.isKeyPressed(Keys.E); } catch { } eNow = eNow || PadA();      // (round 1207) pad A as the README says
            // (patch_popups 2026-12-02) near the car: VI HUD's GTA 6 help box (E key cap) every frame while in reach; the plain text without VI HUD
            if (d < 9f && !HudHelp("0.25|E|Get in your ryde\n") && (DateTime.Now - helpAt).TotalSeconds > 3) { helpAt = DateTime.Now; try { Game.DisplayText("Press E to get in your ryde", 3000); } catch { } }
            if (d < 9f && eNow && !eWas) { try { me.Task.EnterVehicle(car, VehicleSeat.RightRear); } catch (Exception ex) { Log("enter: " + ex.Message); } }
            eWas = eNow;
            if ((DateTime.Now - at).TotalSeconds > 180) { Release("he never came"); Notice("RydeMe", "Your driver left"); }
            return;
        }
        if (state == 3)
        {
            if (skipPh == 1 && (DateTime.Now - skipAt).TotalMilliseconds > 800)
            {
                Vector3 n = skipDrive ? skipTo : Node(dest); car.Position = n; skipPh = 2; skipAt = DateTime.Now;
                if (skipDrive) { car.Heading = skipHead; try { car.PlaceOnGroundProperly(); } catch { } Ride(); Moving(); Log("put back on the road"); return; }
                try { Function.Call("LOAD_SCENE", n.X, n.Y, n.Z); } catch { }
                Log("skipped to " + destName); return;
            }
            if (skipPh == 2 && (DateTime.Now - skipAt).TotalMilliseconds > 900) { Function.Call("DO_SCREEN_FADE_IN", 700); skipPh = 0; }
            if (!inIt && skipPh == 0) { Release("he got out early"); Pay(Math.Max(10, fare / 2)); return; }
            if (skipPh != 0) return;      // (w1635) not before the skip has faded back in (it arrived in the same breath and the screen stayed black)
            // (1.5, Nexus 1199796) measured flat, to the road at the place (a map marker has no height: on a hill the ride never arrived and
            // the 300 s clock threw him out half way), the clock is gone, and he gets out once the car stands
            if (brakeAt == DateTime.MinValue)
            {
                float left = Flat(car.Position, dest);
                if (left < 22f || (left < 90f && Flat(car.Position, Node(dest)) < 14f)) { brakeAt = DateTime.Now; try { Function.Call("TASK_CAR_TEMP_ACTION", driver, car, 1, 12000); } catch { } Log("there, stopping (" + (int)left + " m from the place)"); return; }
                if (Hangs(Ride))
                {   // it stays stuck: a short fade, and on from the next free road point nearer the goal - the third time straight to the goal
                    putBack++; Vector3 here = car.Position; skipDrive = putBack < 3 && Lane(here, 14f, 90f, delegate(Vector3 z) { return Flat(z, dest) < Flat(here, dest); }, out skipTo, out skipHead);
                    skipPh = 1; skipAt = DateTime.Now; Moving(); try { Function.Call("DO_SCREEN_FADE_OUT", 600); } catch { }
                    Log("the driver is stuck (" + putBack + "): " + (skipDrive ? "on from the next road point" : "straight to the place"));
                }
                return;
            }
            float going = 0f; try { going = car.Speed; } catch { }
            if (going < 0.6f || (DateTime.Now - brakeAt).TotalSeconds > 7)
            {
                Pay(fare); me.Task.LeaveVehicle(car, true);
                state = 4; at = DateTime.Now; Notice("RydeMe", "You have arrived ($" + fare + ")");
            }
            return;
        }
        if (state == 4 && (!inIt || (DateTime.Now - at).TotalSeconds > 8)) Release("arrived");
    }
}
