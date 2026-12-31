// VI Drive Cam for GTA IV (ScriptHookDotNet) - a driving camera with weight, as in GTA 6: land a jump, take a hard bump
// or crash, and the camera dips with the car, as hard as the hit, then eases back to the view you had.
// GTA 6 bundle, 2026-11-25. Ported to GTA IV from Geckomacabre's GTA VI-Inspired HUD (ViExtras WeightedCam.cs,
// https://github.com/Geckomacabre/GTA-VI-Inspired-HUD, GTA VI-Inspired HUD License - see LICENSE_GTA-VI-Inspired-HUD.txt):
// its hit measure (over the last 200 ms: the fall speed a landing stops, the ground speed a crash changes), its dip
// (a critically damped kick: peak * (t / T) * e^(1 - t / T), hits adding up, capped) and its tuning are kept; the
// camera work is GTA IV's: a scripted camera copies the game's own car camera every frame (where it is, where it looks,
// its field of view) and is nodded down by the dip only while a dip lasts. The game's camera is never touched.
// Left alone: on foot, boats / helicopters, missions, while another script camera is on (the phone - iFruit.Own, crash cam).
// Settings: scripts\VIDriveCam.ini (Enabled, Strength, LandMin, LandFull, LandDip, LandMs, CrashMin, CrashFull,
// CrashDip, CrashMs, Debug).
using System;
using System.IO;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using GTA;
using GTA.Native;

public class VIDriveCam : Script
{
    bool Enabled = true, Debug; float Strength = 1f;
    float LandMin = 9f, LandFull = 45f, LandDip = 4.5f, LandMs = 110f, CrashMin = 20f, CrashFull = 80f, CrashDip = 3.5f, CrashMs = 75f;
    const float Kmh = 3.6f, WindowMs = 200f, QuietMs = 250f;
    class Meter { public float taken, loudest, lastLoud; }
    struct Dip { public float start, peak, tau; }
    struct Sample { public float at; public Vector3 vel; }
    readonly Meter land = new Meter(), crash = new Meter();
    readonly List<Dip> dips = new List<Dip>(16); readonly List<Sample> samples = new List<Sample>(32);
    readonly Stopwatch sw = Stopwatch.StartNew(); readonly string log;
    Vehicle veh; Vector3 lastPos; float clock, lastClock; int cam;

    public VIDriveCam()
    {
        string dir = AppDomain.CurrentDomain.BaseDirectory; log = Path.Combine(dir, "scripts\\VIDriveCam.log");
        try { File.Delete(log); } catch { }
        OptInit(); LoadIni();
        Interval = Enabled ? 0 : 250;
        Tick += OnTick;
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss.fff ") + s + "\r\n"); } catch { } }

    // (opt 2026-12-03) the in-game options (VIOptions: hold V / pad Back, OPTIONS) write scripts\VIDriveCam.ini: it is read
    // again within 2 s of a change (its write time); Enabled=0 cleans up and the script rests until Enabled=1
    string optIni; DateTime optStamp; int optAt;
    DateTime OptStampNow() { try { if (Disk.Same(optIni, optStamp)) return optStamp; return File.Exists(optIni) ? File.GetLastWriteTimeUtc(optIni) : DateTime.MinValue; } catch { return optStamp; } }
    void OptInit() { optIni = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"scripts\VIDriveCam.ini"); optStamp = OptStampNow(); optAt = Environment.TickCount; }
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
                bool hf = float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f), b = v == "1" || v.ToLowerInvariant() == "true";
                switch (k)
                {
                    case "enabled": Enabled = b; break; case "debug": Debug = b; break; case "strength": if (hf) Strength = f; break;
                    case "landmin": if (hf) LandMin = f; break; case "landfull": if (hf) LandFull = f; break; case "landdip": if (hf) LandDip = f; break; case "landms": if (hf) LandMs = f; break;
                    case "crashmin": if (hf) CrashMin = f; break; case "crashfull": if (hf) CrashFull = f; break; case "crashdip": if (hf) CrashDip = f; break; case "crashms": if (hf) CrashMs = f; break;
                }
            }
        }
        catch { optStamp = DateTime.MinValue; }
    }
    void OnTick(object s, EventArgs e) { try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); EndCam(); } }
    void Forget() { dips.Clear(); samples.Clear(); land.taken = land.loudest = 0f; crash.taken = crash.loudest = 0f; }
    void Frame()
    {
        clock = (float)sw.Elapsed.TotalMilliseconds; float dt = Math.Min(100f, clock - lastClock); lastClock = clock;
        if (OptChanged())
        {   // (opt) off: the script camera gone (the game's own again), no dip left to play
            bool was = Enabled; LoadIni();
            if (was && !Enabled) { EndCam(); dips.Clear(); Forget(); veh = null; Interval = 250; Log("switched off in the options"); }
            else if (!was && Enabled) { Interval = 0; Log("switched on in the options"); }
        }
        if (!Enabled) { EndCam(); return; }
        Ped me = Player.Character;
        Vehicle v = null; try { if (me != null && me.Exists() && me.isInVehicle()) v = me.CurrentVehicle; } catch { }
        if (v == null || !Weighted(v) || v.GetPedOnSeat(VehicleSeat.Driver) != me) { EndCam(); Forget(); veh = null; return; }
        if (veh != v) { EndCam(); Forget(); veh = v; }
        Vector3 pos = v.Position, vel = v.Velocity;
        if (samples.Count > 0 && (pos - lastPos).Length() > 3f + vel.Length() * dt / 1000f * 2f) samples.Clear();      // a teleport
        lastPos = pos;
        Sample sm; sm.at = clock; sm.vel = vel; samples.Add(sm);
        while (samples.Count > 0 && clock - samples[0].at > WindowMs) samples.RemoveAt(0);
        float lowest = 0f, jolt = 0f;
        foreach (Sample x in samples) { if (x.vel.Z < lowest) lowest = x.vel.Z; float dx = vel.X - x.vel.X, dy = vel.Y - x.vel.Y; jolt = Math.Max(jolt, dx * dx + dy * dy); }
        float fall = (Math.Min(vel.Z, 0f) - lowest) * Kmh; jolt = (float)Math.Sqrt(jolt) * Kmh;
        string why = NotOurs();
        if (why != null) { if (cam != 0 && Debug) Log("left alone: " + why); EndCam(); Forget(); return; }
        Register(land, fall, LandMin, LandFull, LandDip, LandMs, "landing / bump, falling at ");
        Register(crash, jolt, CrashMin, CrashFull, CrashDip, CrashMs, "crash, speed lost ");
        Show();
    }
    bool Weighted(Vehicle v)
    {
        try { int h = v.Model.Hash; return !Function.Call<bool>("IS_THIS_MODEL_A_BOAT", h) && !Function.Call<bool>("IS_THIS_MODEL_A_HELI", h); } catch { return false; }
    }
    string NotOurs()
    {
        try { if (Function.Call<bool>("GET_MISSION_FLAG")) return "mission"; } catch { }
        try { object c = AppDomain.CurrentDomain.GetData("VI.Cinema"); if (c is bool && (bool)c) return "crash cam"; } catch { }
        if (PhoneUp()) return "the phone";      // (1210) its view is a script camera too: w1681 / w1682, a crash or a hard stop with the phone
                                                // up took the view, and the dip's end switched every script camera off - the phone stayed up, its view gone
        try { if (!Player.CanControlCharacter) return "no control"; } catch { }
        if (GameCam() == 0) return "no game camera";
        return null;
    }
    void Register(Meter m, float value, float min, float full, float dip, float tau, string what)
    {
        if (value < min) { if (m.loudest > 0f && clock - m.lastLoud > QuietMs) Finish(m, dip, what); return; }
        m.lastLoud = clock; m.loudest = Math.Max(m.loudest, value);
        float s = Math.Max(0f, Math.Min(1f, (value - min) / Math.Max(full - min, 0.01f)));
        // A tiny kick used to take the camera away from the game for up to 880 ms.
        // Leave small knocks to the normal chase camera. Keep accumulating larger hits.
        if (s < m.taken + 0.02f || s * dip * Strength < 0.8f && m.taken == 0f) return;
        Dip d = new Dip(); d.start = clock; d.peak = (s - m.taken) * dip * Strength; d.tau = Math.Max(tau, 10f); dips.Add(d);
        m.taken = s;
    }
    void Finish(Meter m, float dip, string what)
    {
        if (Debug && m.taken > 0f) Log(what + m.loudest.ToString("0") + " km/h: dipped " + (m.taken * dip * Strength).ToString("0.0") + " deg");
        m.taken = 0f; m.loudest = 0f;
    }
    // ------------------------------------------------------------------ the camera
    int GameCam() { try { GTA.Native.Pointer p = typeof(int); Function.Call("GET_GAME_CAM", p); int c = (int)p; return c != cam ? c : 0; } catch { return 0; } }
    void Show()
    {
        float dip = 0f;
        for (int i = dips.Count - 1; i >= 0; i--)
        {
            float x = (clock - dips[i].start) / dips[i].tau;
            if (x >= 8f || (x > 1f && dips[i].peak * x * (float)Math.Exp(1f - x) < 0.035f)) { dips.RemoveAt(i); continue; }
            dip += dips[i].peak * x * (float)Math.Exp(1f - x);
        }
        if (dips.Count == 0) { EndCam(); return; }
        if (cam == 0 && dip < 0.05f) return; // no switch on the impact frame
        dip = Math.Min(dip, Math.Max(LandDip, CrashDip) * Strength * 1.5f);
        int g = GameCam(); if (g == 0) { EndCam(); return; }
        GTA.Native.Pointer px = typeof(float), py = typeof(float), pz = typeof(float), rx = typeof(float), ry = typeof(float), rz = typeof(float), fv = typeof(float);
        Function.Call("GET_CAM_POS", g, px, py, pz); Function.Call("GET_CAM_ROT", g, rx, ry, rz); Function.Call("GET_CAM_FOV", g, fv);
        float fov = (float)fv; if (fov < 1f) { EndCam(); return; }
        bool start = cam == 0;
        if (start)
        {
            GTA.Native.Pointer c = typeof(int); Function.Call("CREATE_CAM", 14, c); cam = (int)c; if (cam == 0) return;
        }
        Function.Call("SET_CAM_POS", cam, (float)px, (float)py, (float)pz);
        Function.Call("SET_CAM_ROT", cam, (float)rx - dip, (float)ry, (float)rz);
        Function.Call("SET_CAM_FOV", cam, fov);
        // Never present a frame at the new camera default pose.
        if (start) {
            Function.Call("SET_CAM_ACTIVE", cam, true); Function.Call("SET_CAM_PROPAGATE", cam, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true);
            if (Debug) Log("dip camera on");
        }
    }
    static bool PhoneUp() { try { object o = AppDomain.CurrentDomain.GetData("iFruit.Own"); return o is bool && (bool)o; } catch { return false; } }
    void EndCam()
    {
        if (cam == 0) return;
        // (1210) script cameras are switched off for everyone only when no other one is up: the phone taken out during a dip keeps its view
        bool other = PhoneUp(); try { object c = AppDomain.CurrentDomain.GetData("VI.Cinema"); if (c is bool && (bool)c) other = true; } catch { }
        try { Function.Call("SET_CAM_ACTIVE", cam, false); Function.Call("SET_CAM_PROPAGATE", cam, false); if (!other) Function.Call("ACTIVATE_SCRIPTED_CAMS", false, false); Function.Call("DESTROY_CAM", cam); } catch { }
        cam = 0; if (Debug) Log("dip camera off");
    }
}
