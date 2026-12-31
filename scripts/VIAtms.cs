// VI ATMs (GTA 6 bundle, 2026-11-25): ATMs across Liberty City for VI Bank / BuckMe, like GTA 6. The game has 47 ATMs of its
// own (gb_cashmachine02 in the map, read from the WPLs) that nothing could use: VI Bank looked for CJ_NEW_ATM, which the map
// never places. This script publishes all of them (+ 26 of ours: CJ_NEW_ATM kiosks beside the street postboxes the map
// places, one per ~260 m, > 160 m from any game ATM) as AppDomain "VI.Atms" (x, y, z, heading, 1 = the game's / 0 = ours): VI Bank opens its ATM
// menu at any of them, BuckMe's ATM Finder routes to the nearest. Ours are created within 120 m and removed past 160 m.
using System;
using System.Collections.Generic;
using System.IO;
using GTA;
using GTA.Native;

public class VIAtms : Script
{
    static readonly float[] A = {
        1339.34f, 1652.77f, 16.77f, -180.0f, 1,
        573.15f, 1399.79f, 11.08f, -180.0f, 1,
        1177.48f, 146.14f, 32.96f, -180.0f, 1,
        1221.99f, 172.81f, 32.71f, -90.0f, 1,
        1319.29f, -26.71f, 28.08f, -0.3f, 1,
        937.35f, -554.32f, 14.38f, -90.0f, 1,
        896.03f, -308.48f, 18.06f, -180.0f, 1,
        1158.47f, -233.57f, 23.24f, 90.0f, 1,
        1028.49f, -533.21f, 23.61f, -90.0f, 1,
        1031.54f, -533.21f, 23.61f, -90.0f, 1,
        928.41f, -289.37f, 18.44f, 0.0f, 1,
        2297.69f, 453.09f, 6.22f, 90.0f, 1,
        1790.27f, 842.58f, 16.78f, 16.5f, 1,
        1632.69f, 437.65f, 29.36f, -180.0f, 1,
        1820.79f, 554.93f, 29.27f, -0.0f, 1,
        1198.15f, 636.37f, 38.80f, -90.0f, 1,
        -948.01f, 1483.26f, 24.73f, -90.0f, 1,
        -949.33f, 1483.25f, 24.74f, -90.0f, 1,
        -1242.51f, 1126.19f, 19.70f, -0.0f, 1,
        -1242.51f, 1124.69f, 19.71f, -0.0f, 1,
        -1149.52f, 1281.77f, 24.80f, -90.0f, 1,
        -1151.02f, 1281.77f, 24.80f, -90.0f, 1,
        -1220.87f, 1347.69f, 22.28f, -0.0f, 1,
        -1220.87f, 1346.34f, 22.28f, -0.0f, 1,
        -1477.05f, 656.37f, 20.34f, -62.5f, 1,
        -1476.12f, 655.89f, 20.34f, -62.5f, 1,
        11.58f, -622.81f, 15.00f, 5.0f, 1,
        11.84f, -619.82f, 15.00f, 5.0f, 1,
        15.32f, -610.87f, 15.00f, 25.0f, 1,
        16.73f, -607.84f, 15.00f, 25.0f, 1,
        213.08f, -519.87f, 9.07f, -180.0f, 1,
        213.09f, -518.77f, 9.07f, -180.0f, 1,
        -406.68f, 1190.47f, 14.81f, -135.0f, 1,
        -393.81f, 1203.34f, 14.81f, -135.0f, 1,
        -249.54f, 1362.59f, 25.07f, -0.0f, 1,
        -249.54f, 1372.79f, 25.07f, -0.0f, 1,
        53.13f, 514.41f, 14.73f, -0.0f, 1,
        53.13f, 522.31f, 14.73f, -0.0f, 1,
        86.40f, 522.31f, 13.28f, -180.0f, 1,
        86.40f, 514.42f, 13.28f, -180.0f, 1,
        50.61f, 1109.93f, 14.64f, -0.0f, 1,
        50.61f, 1111.07f, 14.64f, -0.0f, 1,
        50.61f, 1112.23f, 14.64f, -0.0f, 1,
        -283.49f, -38.33f, 14.75f, -90.0f, 1,
        -331.72f, 243.84f, 14.79f, 90.0f, 1,
        -330.54f, 243.83f, 14.79f, 90.0f, 1,
        -220.75f, 218.08f, 14.79f, -180.0f, 1,
        -1751.98f, 408.26f, 25.06f, 119.8f, 0,
        -1542.06f, 972.02f, 26.21f, -90.0f, 0,
        -1304.98f, 826.58f, 19.14f, -90.0f, 0,
        -1255.16f, 1607.81f, 30.52f, 92.3f, 0,
        -1039.72f, 882.56f, 22.61f, -27.5f, 0,
        -929.20f, 1240.13f, 23.23f, 87.1f, 0,
        -536.04f, 1027.65f, 10.49f, -0.0f, 0,
        -489.51f, 24.51f, 7.45f, 90.0f, 0,
        -450.13f, -390.74f, 4.51f, -209.6f, 0,
        -445.80f, 519.33f, 9.44f, 4.1f, 0,
        -235.64f, -209.95f, 14.08f, -90.0f, 0,
        -157.85f, -469.54f, 14.30f, -118.7f, 0,
        -36.66f, 890.82f, 14.31f, -90.0f, 0,
        -25.31f, 144.77f, 14.39f, -179.6f, 0,
        147.02f, -284.60f, 14.35f, -90.0f, 0,
        417.30f, 170.11f, 8.31f, -0.0f, 0,
        445.22f, 1681.90f, 15.83f, -180.0f, 0,
        744.93f, 1738.07f, 36.00f, -50.0f, 0,
        771.91f, 137.74f, 5.56f, -106.8f, 0,
        820.21f, 416.04f, 11.74f, -69.0f, 0,
        1137.06f, 842.71f, 35.58f, -45.0f, 0,
        1143.29f, 439.74f, 29.28f, -65.0f, 0,
        1342.57f, -737.42f, 7.92f, -88.2f, 0,
        1383.40f, 140.50f, 28.48f, -155.0f, 0,
        1634.22f, 726.67f, 27.78f, 27.0f, 0,
        742.00f, 1352.52f, 13.25f, 0.0f, 0 };
    readonly Dictionary<int, int> made = new Dictionary<int, int>();
    int hash; bool said;
    public VIAtms()
    {
        Interval = 400;
        try { hash = new Model("CJ_NEW_ATM").Hash; } catch { }
        OptInit(); LoadIni();
        if (Enabled) try { AppDomain.CurrentDomain.SetData("VI.Atms", Kiosks ? A : GameOnly()); } catch { }
        Tick += OnTick;
    }
    // (opt 2026-12-03) the in-game options (VIOptions: hold V / pad Back, OPTIONS) write scripts\VIAtms.ini: it is read
    // again within 2 s of a change (its write time); Enabled=0 cleans up and the script rests until Enabled=1
    string optIni; DateTime optStamp; int optAt;
    DateTime OptStampNow() { try { if (Disk.Same(optIni, optStamp)) return optStamp; return File.Exists(optIni) ? File.GetLastWriteTimeUtc(optIni) : DateTime.MinValue; } catch { return optStamp; } }
    void OptInit() { optIni = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"scripts\VIAtms.ini"); optStamp = OptStampNow(); optAt = Environment.TickCount; }
    bool OptChanged()
    {
        int t = Environment.TickCount; if (unchecked(t - optAt) < 2000) return false; optAt = t;
        DateTime st = OptStampNow(); if (st == optStamp) return false; optStamp = st; return true;
    }
    bool Enabled = true, Kiosks = true;      // (opt) Kiosks: our CJ_NEW_ATM kiosks (0 = only the game's own ATMs)
    void LoadIni()
    {
        try
        {
            if (File.Exists(optIni)) foreach (string ln in File.ReadAllLines(optIni))
            {
                string[] kv = ln.Split('='); if (kv.Length != 2) continue; string k = kv[0].Trim().ToLowerInvariant(), v = kv[1].Split(';')[0].Trim().ToLowerInvariant();
                bool bv = v == "1" || v == "true" || v == "on";
                if (k == "enabled") Enabled = bv;
                if (k == "kiosks") Kiosks = bv;
            }
        }
        catch { optStamp = DateTime.MinValue; }
    }
    float[] gameOnly;
    float[] GameOnly()
    {   // (opt) the game's own ATMs only
        if (gameOnly == null) { List<float> g = new List<float>(); for (int k = 0; k + 4 < A.Length; k += 5) if (A[k + 4] != 0f) for (int j = 0; j < 5; j++) g.Add(A[k + j]); gameOnly = g.ToArray(); }
        return gameOnly;
    }
    void DropOurs()
    {
        foreach (int obj in made.Values) { try { GTA.Native.Pointer o = typeof(int); o.Value = obj; Function.Call("DELETE_OBJECT", o); } catch { } }
        if (made.Count > 0) Log("our kiosks removed (" + made.Count + ")");
        made.Clear();
    }
    void OnTick(object sender, EventArgs e)
    {
        if (OptChanged())
        {   // (opt) off: our kiosks deleted, no ATM list for VI Bank / BuckMe (as without this script)
            bool was = Enabled, wasK = Kiosks; LoadIni();
            if (!Enabled || !Kiosks) DropOurs();
            if (was && !Enabled) { try { AppDomain.CurrentDomain.SetData("VI.Atms", null); AppDomain.CurrentDomain.SetData("VI.AtmsAlive", null); } catch { } Log("switched off in the options"); }
            else if (!was && Enabled) Log("switched on in the options");
            if (wasK != Kiosks) Log("our kiosks " + (Kiosks ? "on" : "off") + " in the options");
        }
        if (!Enabled) return;
        try { AppDomain.CurrentDomain.SetData("VI.Atms", Kiosks ? A : GameOnly()); AppDomain.CurrentDomain.SetData("VI.AtmsAlive", Environment.TickCount); } catch { }
        Ped me; try { me = Player.Character; if (me == null || !me.Exists()) return; } catch { return; }
        if (!Kiosks) return;
        Vector3 p = me.Position;
        for (int k = 0; k + 4 < A.Length; k += 5)
        {
            if (A[k + 4] != 0f) continue;                    // the game's own: already in the map
            float dx = A[k] - p.X, dy = A[k + 1] - p.Y, d = (float)Math.Sqrt(dx * dx + dy * dy);
            int obj;
            if (d < 120f && !made.ContainsKey(k) && hash != 0)
            {
                try
                {
                    Function.Call("REQUEST_MODEL", hash);
                    if (!Function.Call<bool>("HAS_MODEL_LOADED", hash)) continue;
                    GTA.Native.Pointer o = typeof(int);
                    Function.Call("CREATE_OBJECT", hash, A[k], A[k + 1], A[k + 2], o, true);
                    obj = o;
                    if (obj != 0)
                    {
                        Function.Call("SET_OBJECT_HEADING", obj, A[k + 3]);
                        // (1209b) PLACE_OBJECT_ON_GROUND_PROPERLY is not a native of this game (it never ran): the kiosk heights in the table stand
                        Function.Call("FREEZE_OBJECT_POSITION", obj, true);
                        made[k] = obj;
                        if (!said) { said = true; Log("first ATM of ours made at " + A[k] + ", " + A[k + 1]); }
                    }
                }
                catch (Exception ex) { Log("create: " + ex.Message); }
            }
            else if (d > 160f && made.TryGetValue(k, out obj))
            {
                try { GTA.Native.Pointer o = typeof(int); o.Value = obj; Function.Call("DELETE_OBJECT", o); } catch { }
                made.Remove(k);
            }
        }
    }
    static void Log(string s)
    {
        try { System.IO.File.AppendAllText(System.IO.Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"scripts\VIAtms.log"), DateTime.Now.ToString("HH:mm:ss") + " " + s + Environment.NewLine); } catch { }
    }
}
