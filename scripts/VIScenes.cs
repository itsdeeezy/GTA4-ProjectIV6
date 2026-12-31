// VI Scenes for GTA IV (ScriptHookDotNet) - GTA 6's ambient street scenes (GTA 6 bundle, 2026-11-25; GTA 6 notes:
// "Police stop a car, officer commands 'Sir, I need you to focus ... Eyes on me.'", "Police do a roadside sobriety test",
// E:\LivingCity\research\gta6\CATALOGUE_transcripts.md section 3).
//   - TRAFFIC STOP: now and then, ahead of you on the road, a patrol car lights up behind a car and pulls it over; an
//     officer walks to the driver's window, talks, walks back, and both drive off. Watch, or drive past.
// One scene at a time, never while you are wanted or on a mission, only out of your way (40-120 m, ahead of you).
// Settings: scripts\VIScenes.ini (Enabled, MinMinutes, MaxMinutes). Test hook: <game>\viscenes_test.txt ("stop").
using System;
using System.IO;
using System.Diagnostics;
using System.Globalization;
using GTA;
using GTA.Native;

public class VIScenes : Script
{
    bool Enabled = true; float MinMinutes = 3f, MaxMinutes = 7f;
    readonly string dir, log; readonly Stopwatch sw = Stopwatch.StartNew(); readonly Random rnd = new Random();
    double nextScene, stageAt; int stage; Vehicle car, cop; Ped driver, officer, partner; Vector3 stopAt;

    public VIScenes()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory; log = Path.Combine(dir, "scripts\\VIScenes.log");
        try { File.Delete(log); } catch { }
        OptInit(); LoadIni();
        nextScene = 60.0 * (MinMinutes + rnd.NextDouble() * (MaxMinutes - MinMinutes));
        Interval = 250;
        Tick += OnTick;
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }
    double Now() { return sw.Elapsed.TotalSeconds; }
    static bool Ok(Ped p) { try { return p != null && p.Exists() && p.isAlive; } catch { return false; } }
    static bool Ok(Vehicle v) { try { return v != null && v.Exists(); } catch { return false; } }

    // (opt 2026-12-03) the in-game options (VIOptions: hold V / pad Back, OPTIONS) write scripts\VIScenes.ini: it is read
    // again within 2 s of a change (its write time); Enabled=0 cleans up and the script rests until Enabled=1
    string optIni; DateTime optStamp; int optAt;
    DateTime OptStampNow() { try { if (Disk.Same(optIni, optStamp)) return optStamp; return File.Exists(optIni) ? File.GetLastWriteTimeUtc(optIni) : DateTime.MinValue; } catch { return optStamp; } }
    void OptInit() { optIni = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"scripts\VIScenes.ini"); optStamp = OptStampNow(); optAt = Environment.TickCount; }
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
                string[] kv = ln.Split('='); if (kv.Length != 2) continue; string k = kv[0].Trim().ToLowerInvariant(), v = kv[1].Split(';')[0].Trim(); float f;
                if (k == "enabled") Enabled = v == "1" || v.ToLowerInvariant() == "true";
                if (k == "minminutes" && float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) MinMinutes = f;
                if (k == "maxminutes" && float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) MaxMinutes = f;
            }
        }
        catch { optStamp = DateTime.MinValue; }
    }
    void OptOff()
    {   // (opt) a stop under way: the siren off, both cars drive on, everyone the game's again
        if (stage == 0 && car == null && cop == null) return;
        try { if (Ok(cop)) Function.Call("SWITCH_CAR_SIREN", cop, false); } catch { }
        try { if (Ok(driver) && Ok(car)) driver.Task.CruiseWithVehicle(car, 10f, true); } catch { }
        try { if (Ok(officer) && Ok(cop)) { if (officer.isInVehicle()) officer.Task.CruiseWithVehicle(cop, 12f, true); else officer.Task.EnterVehicle(cop, VehicleSeat.Driver); } } catch { }
        End("switched off in the options");
    }
    void OnTick(object s, EventArgs e) { try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); End("error"); } }
    void Frame()
    {
        if (OptChanged())
        {   // (opt)
            bool was = Enabled; LoadIni();
            if (was && !Enabled) { OptOff(); Log("switched off in the options"); }
            else if (!was && Enabled) { nextScene = Now() + 60.0 * (MinMinutes + rnd.NextDouble() * (MaxMinutes - MinMinutes)); Log("switched on in the options"); }
        }
        if (!Enabled) return;
        Ped me = Player.Character; if (me == null || !me.Exists()) return;
        double now = Now();
        bool force = TestHook();
        if (stage > 0) { Stop(me, now); return; }
        if (!force && now < nextScene) return;
        nextScene = now + 60.0 * (MinMinutes + rnd.NextDouble() * (MaxMinutes - MinMinutes));
        bool mission = false; try { mission = Function.Call<bool>("GET_MISSION_FLAG"); } catch { }
        if (!force && (mission || Player.WantedLevel > 0 || !me.isAlive)) { Log("scene skipped (mission / wanted)"); return; }
        StartStop(me, force);
    }

    // ------------------------------------------------------------------ the traffic stop
    void StartStop(Ped me, bool force)
    {
        Vector3 mp = me.Position, fwd = me.Direction;
        try { if (me.isInVehicle()) fwd = me.CurrentVehicle.Direction; } catch { }
        Vehicle pick = null; float best = 0f;
        Vehicle[] vs = null; try { vs = World.GetVehicles(mp, 120f); } catch { }
        if (vs == null) return;
        foreach (Vehicle v in vs)
        {
            try
            {
                if (!Ok(v) || (me.isInVehicle() && me.CurrentVehicle == v)) continue;
                Ped d = v.GetPedOnSeat(VehicleSeat.Driver); if (!Ok(d) || d == me || d.PedType == PedType.Cop) continue;
                int h = v.Model.Hash; if (Function.Call<bool>("IS_THIS_MODEL_A_BIKE", h) || Function.Call<bool>("IS_THIS_MODEL_A_HELI", h) || Function.Call<bool>("IS_THIS_MODEL_A_BOAT", h)) continue;
                if (Function.Call<bool>("IS_CAR_SIREN_ON", v)) continue;
                Vector3 to = v.Position - mp; float dist = to.Length(); if (dist < 40f || dist > 120f) continue;
                to.Normalize(); float ahead = Vector3.Dot(to, fwd); if (!force && ahead < 0.3f) continue;
                if (v.Speed < 4f) continue;
                float score = ahead * 2f - Math.Abs(dist - 70f) / 50f;
                if (pick == null || score > best) { pick = v; best = score; }
            }
            catch { }
        }
        if (pick == null) { Log("stop: no car to pull over"); return; }
        car = pick; driver = car.GetPedOnSeat(VehicleSeat.Driver);
        // the patrol car on the road behind it
        Vector3 behind = car.Position - car.Direction * 18f;
        try { GTA.Native.Pointer nx = typeof(float), ny = typeof(float), nz = typeof(float); if (Function.Call<bool>("GET_CLOSEST_CAR_NODE", behind.X, behind.Y, behind.Z, nx, ny, nz)) behind = new Vector3((float)nx, (float)ny, (float)nz); } catch { }
        Model pm = new Model("POLICE"), cm = new Model("M_Y_COP");
        Function.Call("REQUEST_MODEL", pm.Hash); Function.Call("REQUEST_MODEL", cm.Hash);
        for (int i = 0; i < 40 && !(Function.Call<bool>("HAS_MODEL_LOADED", pm.Hash) && Function.Call<bool>("HAS_MODEL_LOADED", cm.Hash)); i++) Wait(50);
        Wait(0); if (!Ok(car) || !Ok(driver)) { Log("stop: the car is gone"); car = null; return; }      // a car and two people in one frame were 60 ms (Snow1520): one a frame
        cop = World.CreateVehicle(pm, behind); if (!Ok(cop)) { Log("stop: no patrol car"); car = null; return; }
        cop.Heading = car.Heading; Wait(0); if (!Ok(cop)) { End("the patrol car is gone"); return; }
        officer = cop.CreatePedOnSeat(VehicleSeat.Driver, cm); Wait(0); if (Ok(cop)) partner = cop.CreatePedOnSeat(VehicleSeat.RightFront, cm);
        Wait(0); if (!Ok(car) || !Ok(driver) || !Ok(cop)) { End("someone is gone"); return; }
        if (!Ok(officer)) { Log("stop: no officer"); End("no officer"); return; }
        try { Function.Call("SWITCH_CAR_SIREN", cop, true); } catch { }
        try { Function.Call("SET_CAR_FORWARD_SPEED", cop, Math.Max(6f, car.Speed)); } catch { }
        try { driver.isRequiredForMission = true; officer.isRequiredForMission = true; if (Ok(partner)) partner.isRequiredForMission = true; car.isRequiredForMission = true; cop.isRequiredForMission = true; } catch { }
        // the car pulls over: a little ahead, to the side of the road, slowly
        stopAt = car.Position + car.Direction * 30f + RightOf(car) * 2.5f;
        try { driver.Task.DriveTo(stopAt, 7f, false); } catch { }
        try { officer.Task.DriveTo(stopAt - car.Direction * 9f, 9f, false); } catch { }
        stage = 1; stageAt = Now();
        Log("stop: " + car.Model.Hash.ToString("X8") + " at " + (car.Position - Player.Character.Position).Length().ToString("0") + " m pulled over");
    }
    static Vector3 RightOf(Vehicle v) { Vector3 d = v.Direction; return new Vector3(d.Y, -d.X, 0f); }
    void Hold(Ped p, Vehicle v, int ms) { try { Function.Call("TASK_CAR_TEMP_ACTION", p, v, 1, ms); } catch { } }      // 1 = wait (stand still)
    void Stop(Ped me, double now)
    {
        double t = now - stageAt;
        if (!Ok(car) || !Ok(cop) || !Ok(driver) || !Ok(officer)) { End("someone is gone"); return; }
        if (Player.WantedLevel > 0 && stage < 5) { End("he is wanted: the patrol leaves it"); return; }
        if ((me.Position - car.Position).Length() > 300f) { End("too far"); return; }
        switch (stage)
        {
            case 1:      // pulling over
                if ((car.Position - stopAt).Length() < 7f || car.Speed < 1.5f && t > 4 || t > 20)
                {
                    Hold(driver, car, 60000); Hold(officer, cop, 60000);
                    try { Function.Call("SET_CAR_FORWARD_SPEED", car, 0f); } catch { }
                    stage = 2; stageAt = now; Log("stop: stopped after " + t.ToString("0") + " s");
                }
                break;
            case 2:      // the officer gets out
                if (t > 2.5) { try { officer.Task.LeaveVehicle(cop, true); } catch { } stage = 3; stageAt = now; }
                break;
            case 3:      // walks to the driver's window
                if (t > 2.0)
                {
                    Vector3 win = car.Position + car.Direction * 0.4f - RightOf(car) * 1.3f;
                    try { Function.Call("TASK_GO_STRAIGHT_TO_COORD", officer, win.X, win.Y, win.Z, 2, 15000); } catch { }
                    stage = 4; stageAt = now;
                }
                break;
            case 4:      // at the window: talk (the game's own voices), the driver answers
                {
                    Vector3 win = car.Position - RightOf(car) * 1.3f;
                    if ((officer.Position - win).Length() < 2.2f || t > 14)
                    {
                        try { Function.Call("TASK_TURN_CHAR_TO_FACE_CHAR", officer, driver); } catch { }
                        Say(officer, "GENERIC_HI"); stage = 5; stageAt = now; Log("stop: at the window");
                    }
                }
                break;
            case 5:
                if (t > 2.5 && t < 2.8) Say(driver, "GENERIC_NO");
                if (t > 7.0 && t < 7.3) Say(officer, "GENERIC_INSULT");
                if (t > 11.0 && t < 11.3) Say(driver, "GENERIC_YES");
                if (t > 15) { try { officer.Task.EnterVehicle(cop, VehicleSeat.Driver); } catch { } stage = 6; stageAt = now; Log("stop: walking back"); }
                break;
            case 6:
                if (officer.isInVehicle() || t > 15)
                {
                    try { Function.Call("SWITCH_CAR_SIREN", cop, false); } catch { }
                    try { driver.Task.CruiseWithVehicle(car, 10f, true); } catch { }
                    stage = 7; stageAt = now;
                }
                break;
            case 7:
                if (t > 3) { try { officer.Task.CruiseWithVehicle(cop, 12f, true); } catch { } End("done"); }
                break;
        }
    }
    void Say(Ped p, string ctx) { try { if (Ok(p)) Function.Call("SAY_AMBIENT_SPEECH", p, ctx, 1, 1, 0); } catch { } }
    void End(string why)
    {
        if (stage == 0 && car == null && cop == null) return;
        Log("stop: end (" + why + ")");
        foreach (Ped p in new Ped[] { driver, officer, partner }) { try { if (p != null && p.Exists()) { p.isRequiredForMission = false; p.NoLongerNeeded(); } } catch { } }
        foreach (Vehicle v in new Vehicle[] { car, cop }) { try { if (v != null && v.Exists()) { v.isRequiredForMission = false; v.NoLongerNeeded(); } } catch { } }
        stage = 0; car = cop = null; driver = officer = partner = null;
    }

    // ------------------------------------------------------------------ test hook: lines added to <game>\viscenes_test.txt ("stop")
    DateTime testStamp; int testDone;
    bool TestHook()
    {
        string p = Path.Combine(dir, "viscenes_test.txt"); bool go = false;
        try
        {
            if (!Disk.There(p)) return false;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return false; testStamp = st;
            string[] all = File.ReadAllLines(p); if (all.Length < testDone) testDone = 0;
            for (int li = testDone; li < all.Length; li++) { testDone = li + 1; string l = all[li].Trim(); if (l.Length == 0) continue; Log("test: " + l); if (l == "stop") { if (stage > 0) End("test"); go = true; } }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
        return go;
    }
}
