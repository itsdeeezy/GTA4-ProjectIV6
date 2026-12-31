// VI Extras for GTA IV (ScriptHookDotNet): the GTA VI-Inspired HUD's WASTED / BUSTED screens and crash camera.
//   WASTED / BUSTED (their vi_wasted, 2.8.2 look): slow motion, a low camera near the body that pulls back and up while it
//   drifts round, a darker red-brown picture with dark edges, GTA VI's flat light-grey word (a third of the screen wide);
//   at the end the picture goes black under the word, the word turns red (BUSTED: blue) on the black, then fades.
//   Crash camera (their vi_crashcam, only for the big ones - the user: "only for actual real big cinematic" crashes): lose
//   70 km/h inside 0.1 s from 110+ km/h AND the car takes a real hit (150+ engine or body damage at once) or goes over /
//   leaves the ground; then the hit plays slowed from your view,
//   then a hard cut to a camera standing back from the car (edges closed in, bars, HUD gone) for 3.4 s, then a hard
//   cut back to your view while time runs back up to normal; one shot per 20 s.
// Settings: scripts\VIExtras.ini. Art: update\pc\textures\viextras.wtd (extras\make_art.py).
// Other scripts: AppDomain "VI.Cinema" = true while a screen or the crash camera plays (VI HUD / VI Minimap hide).
using System;
using System.IO;
using System.Diagnostics;
using System.Globalization;
using GTA;
using GTA.Native;

public class VIExtras : Script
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
    // ---- settings (VIExtras.ini)
    bool Wasted = true, Busted = true, CrashCam = true, DeathSound = true, DeathFlash = true;      // (1209 P9) the sound + the red / blue flash
    float DeathVolume = 0.7f;
    float WastedSeconds = 4.0f, BustedSeconds = 5.0f, SlowMo = 0.15f, EndSeconds = 1.4f, WordWidth = 0.333f, WordY = 0.46f;
    int[] WordColour = { 232, 232, 232 }, WastedRed = { 220, 40, 40 }, BustedBlue = { 70, 140, 230 };
    int[] WastedWash = { 70, 20, 14, 120 }, BustedWash = { 14, 22, 44, 120 };
    float CrashMinSpeed = 110f, CrashMinLoss = 70f, CrashMinDamage = 150f, CrashSample = 0.1f, CrashCooldown = 60f, CrashScale = 0.2f;
    float CrashImpact = 0.35f, CrashSeconds = 3.4f, CrashEaseOut = 0.45f, CrashHudBack = 0.8f, CrashBars = 0.032f, CrashShake = 0.25f;

    readonly Stopwatch sw = Stopwatch.StartNew();
    readonly string dir, log; double now, last; float dt; int frame;
    int txd = -1, tWasted, tBusted, tVig, tGlow; bool texTried; float aspect = 16f / 9f;
    readonly Random rng = new Random(); double nextArrestQ, deadAt; bool arrestedQ, deadQ;

    // ------------------------------------------------------------------ radio card (their vi_radio: the song and the artist)
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi", CallingConvention = System.Runtime.InteropServices.CallingConvention.Cdecl, CharSet = System.Runtime.InteropServices.CharSet.Ansi)]
    static extern void MM_Radio(string station, string song, string artist, float alpha);
    static readonly int[] RIndex = { 0, 1, 2, 3, 4, 6, 8, 9, 10, 13, 14, 15, 16, 17, 18, 19, 20, 21, 5 };
    static readonly string[] RName = { "The Vibe 98.8", "Liberty Rock Radio 97.8", "Jazz Nation Radio 108.5", "Massive B Soundsystem 96.9", "K109 The Studio",
        "WKTT", "LCHC", "The Journey", "Fusion FM", "Radio Broker", "Vladivostok FM", "Public Liberty Radio", "San Juan Sounds",
        "Electro-Choc", "The Classics 104.1", "IF99", "Tuff Gong Radio", "Independence FM", "Integrity 2.0" };
    // the game's own station ids (GET_PLAYER_RADIO_STATION_NAME) and their names on air
    static readonly string[] RKey = { "THE_VIBE", "LIBERTY_ROCK", "JAZZ_NATION", "BOBBY_KONDERS", "K109_THE_STUDIO", "WKTT", "HARDCORE", "CLASSICAL_AMBIENT",
        "FUSION_FM", "BEAT_95", "DANCE_ROCK", "DANCE_MIX", "VLADIVOSTOK", "PLR", "SAN_JUAN_SOUNDS", "NY_CLASSICS", "AFRO_BEAT", "BABYLON", "INDEPENDENCE",
        "LAZLOW", "RAMJAMFM", "VCFM", "MEDITATION", "INDEPENDENT", "SELFREALIZATION" };      // (the last two: their real names, test nf3)
    static readonly string[] RKeyName = { "The Vibe 98.8", "Liberty Rock Radio 97.8", "Jazz Nation Radio 108.5", "Massive B Soundsystem 96.9", "K109 The Studio",
        "WKTT", "LCHC", "The Journey", "Fusion FM", "The Beat 102.7", "Radio Broker", "Electro-Choc", "Vladivostok FM", "Public Liberty Radio", "San Juan Sounds",
        "The Classics 104.1", "IF99", "Tuff Gong Radio", "Independence FM", "Integrity 2.0", "RamJam FM", "Vice City FM", "Self-Actualization FM", "Independence FM", "Self-Actualization FM" };
    bool RadioCard = true, radioOk = true; int lastStation = -2, lastTrack = -2; double radioShowUntil = -1, nextRadio; string rSt = "", rSong = "", rArt = "";
    float radioA; int radioLogs;
    static string TitleCase(string s)
    {
        if (s.Length == 0) return s;
        char[] c = s.ToLowerInvariant().ToCharArray(); bool up = true;
        for (int i = 0; i < c.Length; i++) { if (up && char.IsLetter(c[i])) { c[i] = char.ToUpperInvariant(c[i]); up = false; } if (c[i] == ' ' || c[i] == '-' || c[i] == '.' || c[i] == '(') up = true; }
        string r = new string(c);
        // short all-letter words stay capitals (DJ, MC, LL), "feat." / "with" / "and" lower case
        string[] w = r.Split(' '), o = s.Split(' ');
        for (int i = 0; i < w.Length && i < o.Length; i++)
        {
            string ow = o[i].Trim(); bool letters = ow.Length > 0; foreach (char ch in ow) if (!char.IsLetter(ch)) letters = false;
            if (letters && ow.Length <= 2 && ow != "OF" && ow != "IN" && ow != "TO") w[i] = ow;
            else if (i > 0 && (w[i] == "Feat." || w[i] == "With" || w[i] == "And" || w[i] == "Vs.")) w[i] = w[i].ToLowerInvariant();
        }
        return string.Join(" ", w);
    }
    string Gxt(string key) { try { string t = Function.Call<string>("GET_STRING_FROM_TEXT_FILE", key); return t != null && t != key && t.Length > 0 && !t.StartsWith("NULL") ? t : ""; } catch { return ""; } }
    int cycleLeft; double cycleAt, fastUntil, staleUntil, lastPickShown = -99; int pickSeen, staleTrack = -2, shownTrack = -2; string lastKey = "";
    static bool RadioOff(int st, string sk)
    {
        string k = (sk ?? "").ToUpperInvariant(); if (k.StartsWith("RADIO_")) k = k.Substring(6);
        return k == "OFF" || k.EndsWith("_OFF") || k == "NONE";
    }
    int probeStep = -1; double probeAt;
    void RadioNow(string what)
    {
        int s0 = -9, m = -9; string n0 = "?"; bool rt = false;
        try { s0 = Function.Call<int>("GET_PLAYER_RADIO_STATION_INDEX"); } catch { }
        try { n0 = Function.Call<string>("GET_PLAYER_RADIO_STATION_NAME") ?? "(null)"; } catch (Exception ex) { n0 = "ERR " + ex.Message; }
        try { m = Function.Call<int>("GET_PLAYER_RADIO_MODE"); } catch { }
        try { rt = Function.Call<bool>("IS_RADIO_RETUNING"); } catch { }
        Log("radio probe " + what + ": index " + s0 + " name [" + n0 + "] mode " + m + " retuning " + rt);
    }
    // test hook "radioprobe": the game's GET_RADIO_NAME list, tuning by name, and what radio off reports
    void RadioProbe()
    {
        if (probeStep < 0 || now < probeAt) return;
        string[] names = { "BEAT_95", "RADIO_NY_CLASSICS", "LAZLOW", "INDEPENDENT", "OFF" };
        if (probeStep == 0)
        {
            string l = "";
            for (int i = 0; i < 32; i++) { string n = "?"; try { n = Function.Call<string>("GET_RADIO_NAME", i) ?? "(null)"; } catch (Exception ex) { n = "ERR"; if (i == 0) Log("GET_RADIO_NAME: " + ex.Message); } l += i + "=" + n + " "; }
            Log("radio probe GET_RADIO_NAME: " + l);
            RadioNow("start");
        }
        else if (probeStep <= names.Length)
        {
            if (probeStep > 1) RadioNow("after name " + names[probeStep - 2]);
            try { Function.Call("RETUNE_RADIO_TO_STATION_NAME", names[probeStep - 1]); } catch (Exception ex) { Log("retune name " + names[probeStep - 1] + ": " + ex.Message); }
        }
        else if (probeStep == names.Length + 1) { RadioNow("after name " + names[names.Length - 1]); try { Function.Call("RETUNE_RADIO_TO_STATION_INDEX", 255); } catch (Exception ex) { Log("retune 255: " + ex.Message); } }
        else if (probeStep == names.Length + 2) { RadioNow("after index 255"); try { Function.Call("RETUNE_RADIO_TO_STATION_INDEX", 0); } catch { } }
        else { RadioNow("after index 0"); probeStep = -1; return; }
        probeStep++; probeAt = now + 2.5;
    }
    // test hook "radioon": what switches the radio back on after it was switched off
    int onStep = -1; double onAt;
    void RadioOnProbe()
    {
        if (onStep < 0 || now < onAt) return;
        string[] what = { "name OFF", "index 16", "wait", "name SAN_JUAN_SOUNDS", "wait", "name OFF", "up", "wait", "name OFF", "down", "wait", "name OFF", "frontend+name NY_CLASSICS", "wait" };
        if (onStep > 0) RadioNow("after " + what[onStep - 1]);
        if (onStep >= what.Length) { onStep = -1; return; }
        string w = what[onStep];
        try
        {
            if (w == "name OFF") Function.Call("RETUNE_RADIO_TO_STATION_NAME", "OFF");
            else if (w == "index 16") Function.Call("RETUNE_RADIO_TO_STATION_INDEX", 16);
            else if (w == "name SAN_JUAN_SOUNDS") Function.Call("RETUNE_RADIO_TO_STATION_NAME", "SAN_JUAN_SOUNDS");
            else if (w == "up") Function.Call("RETUNE_RADIO_UP");
            else if (w == "down") Function.Call("RETUNE_RADIO_DOWN");
            else if (w == "frontend+name NY_CLASSICS") { Function.Call("ENABLE_FRONTEND_RADIO"); Function.Call("RETUNE_RADIO_TO_STATION_NAME", "NY_CLASSICS"); }
        }
        catch (Exception ex) { Log("radioon " + w + ": " + ex.Message); }
        onStep++; onAt = now + 2.5;
    }
    void Radio(Ped me)
    {
        RadioProbe(); RadioOnProbe();
        if (cycleLeft > 0 && now >= cycleAt)
        {
            cycleLeft--; cycleAt = now + 2.5;
            int s0 = -9; string n0 = "?"; try { s0 = Function.Call<int>("GET_PLAYER_RADIO_STATION_INDEX"); n0 = Function.Call<string>("GET_PLAYER_RADIO_STATION_NAME") ?? "(null)"; } catch { }
            Log("radio cycle: before RETUNE_RADIO_UP station " + s0 + " [" + n0 + "]");
            try { Function.Call("RETUNE_RADIO_UP"); } catch (Exception ex) { Log("retune up: " + ex.Message); cycleLeft = 0; }
        }
        if (!RadioCard || !radioOk) return;
        // VI Radio's wheel says what was picked: the card shows the station at once instead of after the next poll
        // (Nexus, stonem09: "a noticeable delay when switching radio stations")
        try
        {
            object pk = AppDomain.CurrentDomain.GetData("VI.RadioPick"), pt = AppDomain.CurrentDomain.GetData("VI.RadioPickAt");
            if (pk is string && pt is int && (int)pt != pickSeen && Math.Abs(Environment.TickCount - (int)pt) < 1500)
            {
                pickSeen = (int)pt; rSt = (string)pk; rSong = ""; rArt = ""; radioShowUntil = now + 6.0; fastUntil = now + 3.0; nextRadio = now + 0.25; lastPickShown = now; shownTrack = -2;
            }
        }
        catch { }
        if (now >= nextRadio)
        {
            nextRadio = now + (now < fastUntil ? 0.2 : 0.5);
            // Polled by the station's NAME: GET_PLAYER_RADIO_STATION_INDEX does not count like RETUNE_RADIO_TO_STATION_INDEX
            // (test nf1: IF99 and Tuff Gong both came back as 16, which is San Juan Sounds in the retune order), so a name
            // that could not be read fell back to the wrong station (Nexus, stonem09: the radio switched off showed "San Juan
            // Sounds"), and a change between two stations with the same index was missed.
            bool inCar = false; try { inCar = me.isInVehicle(); } catch { }
            int st = -1; try { if (inCar) st = Function.Call<int>("GET_PLAYER_RADIO_STATION_INDEX"); } catch { }
            string sk = ""; try { if (st >= 0 && st < 255) sk = Function.Call<string>("GET_PLAYER_RADIO_STATION_NAME") ?? ""; } catch { }
            int tr = -1; try { if (st >= 0 && st < 255) tr = Function.Call<int>("GET_AUDIBLE_MUSIC_TRACK_TEXT_ID"); } catch { }
            string key = sk.StartsWith("RADIO_") ? sk.Substring(6) : sk;
            if (st < 0 || st >= 255 || key.Length == 0 || RadioOff(st, sk))
            {
                // off, on foot, or not tuned in yet: no card (a card already up for a pick stays until it fades)
                if (lastKey.Length > 0 && radioLogs++ < 80) Log("radio: none (station " + st + " [" + sk + "])");
                if (lastKey.Length > 0 && now - lastPickShown > 1.5) radioShowUntil = -1;
                lastKey = ""; lastTrack = tr;
            }
            else
            {
                string name = ""; int ki = Array.IndexOf(RKey, key);
                if (ki >= 0) name = RKeyName[ki]; else name = Gxt(sk);
                bool changed = key != lastKey;
                if (changed) { staleTrack = lastTrack; staleUntil = now + 2.5; fastUntil = now + 3.0; }
                int song = tr > 1 && !(tr == staleTrack && now < staleUntil) ? tr : 1;      // right after a retune the old station's song is still "audible" (nf1: IF99 with Gang Starr)
                bool newSong = song > 1 && song != shownTrack;
                if (name.Length == 0) { if (changed && radioLogs++ < 80) Log("radio: station " + st + " [" + sk + "] has no name - no card"); }
                else if (changed || newSong)
                {
                    rSt = name; rSong = ""; rArt = "";
                    if (song > 1)
                    {
                        // the game's own ZiT! text (spcellphone.sco): GXT "TM_82_<track id>" = "ZiT! Spotted ARTIST: Song"; id 1 = no track
                        string full = Gxt("TM_82_" + song);
                        int sp = full.ToLowerInvariant().IndexOf("spotted "), co = sp >= 0 ? full.IndexOf(':', sp) : -1;
                        if (sp >= 0 && co > sp) { rArt = TitleCase(full.Substring(sp + 8, co - sp - 8).Trim()); rSong = full.Substring(co + 1).Trim(); }
                        else if (sp >= 0) rSong = full.Substring(sp + 8).Trim();
                    }
                    shownTrack = song;
                    if (changed || rSong.Length > 0) radioShowUntil = now + 6.0;
                    if (radioLogs++ < 80) Log("radio: station " + st + " [" + sk + "] (" + rSt + "), track " + tr + (song != tr ? " (stale, ignored)" : "") + " -> \"" + rSong + "\" / \"" + rArt + "\"");
                }
                lastKey = key; lastTrack = tr;
                // VI Radio's strip shows the song of the station it is on (key, name, song, artist)
                try { AppDomain.CurrentDomain.SetData("VI.RadioNow", new string[] { key, rSt, rSong, rArt }); } catch { }
            }
            lastStation = st;
        }
        bool strip = false; try { object so = AppDomain.CurrentDomain.GetData("VI.RadioOpen"); strip = so is bool && (bool)so; } catch { }
        if (strip) radioShowUntil = -1;      // the strip says it all while it is open; after it, the card shows only for a new song
        float target = now < radioShowUntil && screen == 0 && crash == 0 && !strip ? 1f : 0f;
        radioA += (target - radioA) * Math.Min(1f, dt * 8f);
        if (radioA > 0.01f) { try { MM_Radio(rSt, rSong, rArt, radioA); } catch (Exception ex) { radioOk = false; Log("MM_Radio: " + ex.Message); } }
    }

    public VIExtras()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory; log = Path.Combine(dir, "scripts\\VIExtras.log");
        try { File.Delete(log); } catch { }
        LoadIni(); Log("started");
        Interval = 0; Tick += OnTick;
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss.fff ") + s + "\r\n"); } catch { } }
    static string F(float v) { return v.ToString("0.00", CultureInfo.InvariantCulture); }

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
            foreach (string raw in File.ReadAllLines(p))
            {
                string ln = raw.Split(';')[0].Trim(); int eq = ln.IndexOf('='); if (eq < 0) continue;
                string k = ln.Substring(0, eq).Trim().ToLowerInvariant(), v = ln.Substring(eq + 1).Trim();
                float f; bool hasF = float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f); bool b = v == "1" || v.ToLowerInvariant() == "true";
                switch (k)
                {
                    case "wasted": Wasted = b; break;
                    case "busted": Busted = b; break;
                    case "crashcam": CrashCam = b; break;
                    case "radiocard": RadioCard = b; break;
                    case "binoculars": Binoculars = b; break;
                    case "binokey": try { BinoKey = Convert.ToInt32(v, v.StartsWith("0x") ? 16 : 10); } catch { } break;
                    case "binopad": try { BinoPad = Convert.ToInt32(v, v.StartsWith("0x") ? 16 : 10); } catch { } break;
                    case "wastedseconds": if (hasF) WastedSeconds = f; break;
                    case "bustedseconds": if (hasF) BustedSeconds = f; break;
                    case "slowmotion": if (hasF) SlowMo = f; break;
                    case "wordwidth": if (hasF) WordWidth = f; break;
                    case "deathsound": DeathSound = b; break;
                    case "deathflash": DeathFlash = b; break;
                    case "deathvolume": if (hasF) DeathVolume = Math.Max(0f, Math.Min(1f, f)); break;
                    case "crashminspeed": if (hasF) CrashMinSpeed = f; break;
                    case "crashminspeedloss": if (hasF) CrashMinLoss = f; break;
                    case "crashcooldown": if (hasF) CrashCooldown = f; break;
                    case "crashmindamage": if (hasF) CrashMinDamage = f; break;
                    case "crashtimescale": if (hasF) CrashScale = f; break;
                    case "crashseconds": if (hasF) CrashSeconds = f; break;
                    case "crashbars": if (hasF) CrashBars = f; break;
                    case "crashshake": if (hasF) CrashShake = f; break;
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
        // GTA 6 bundle 2026-11-25: scripts share a small pool of texture handles; while iFruit's phone is out these are
        // released (the phone's pages lost letters / avatars) and loaded again when next needed
        if (texTried) { bool po = false; try { object o = AppDomain.CurrentDomain.GetData("iFruit.Own"); po = o is bool && (bool)o; } catch { } if (po) { if (tWasted > 0) { try { Function.Call("RELEASE_TEXTURE", tWasted); } catch { } tWasted = 0; } if (tBusted > 0) { try { Function.Call("RELEASE_TEXTURE", tBusted); } catch { } tBusted = 0; } if (tVig > 0) { try { Function.Call("RELEASE_TEXTURE", tVig); } catch { } tVig = 0; } if (tGlow > 0) { try { Function.Call("RELEASE_TEXTURE", tGlow); } catch { } tGlow = 0; }  texTried = false; } }
        costSw.Reset(); costSw.Start();
        try { Frame(); } catch (Exception ex) { Log("err " + ex.Message + " " + ex.StackTrace); }
        CostEnd(Log);
    }

    // ------------------------------------------------------------------ helpers
    // (1209) asked again every 2 s until it loads, not once per session; after 3 misses the reason is said on screen once
    double texRetryAt; int texFails; bool texWarned;
    // (1209, Nexus "only the minimap loads" / "the whole HUD is white") why a .wtd did not load, in one short line
    static string TexWhy(string gameDir, string name, string part)
    {
        bool file = false; try { file = File.Exists(Path.Combine(gameDir, "update\\pc\\textures\\" + name + ".wtd")); } catch { }
        bool ff = false; try { foreach (ProcessModule pm in Process.GetCurrentProcess().Modules) if (pm.ModuleName.ToLowerInvariant().Contains("fusionfix")) { ff = true; break; } } catch { }
        if (!file) return part + ": update\\pc\\textures\\" + name + ".wtd is missing - copy the whole package again, keeping its folders.";
        if (!ff) return part + ": its pictures did not load - Fusion Fix is not installed (it reads the update folder).";
        return part + ": its pictures did not load - Fusion Fix is not reading the update folder, or other mods took the texture slots.";
    }
    bool Textures()
    {
        if (texTried && txd > 0 && tWasted > 0) return true;
        if (texTried && now < texRetryAt) return false;
        texTried = true; texRetryAt = now + 2.0;
        try
        {
            if (txd <= 0) txd = Function.Call<int>("LOAD_TXD", "viextras");
            tWasted = Function.Call<int>("GET_TEXTURE", txd, "vx_wasted"); tBusted = Function.Call<int>("GET_TEXTURE", txd, "vx_busted");
            tVig = Function.Call<int>("GET_TEXTURE", txd, "vx_vig"); tGlow = Function.Call<int>("GET_TEXTURE", txd, "vx_glow");
            if (texFails < 3) Log("LOAD_TXD viextras = " + txd + " wasted " + tWasted + " vig " + tVig);
        }
        catch (Exception ex) { Log("textures: " + ex.Message); txd = -1; }
        bool good = txd > 0 && tWasted > 0;
        if (good)      // (1209) blank handles (the dictionary not served) draw white: not loaded - see VIHud's note
        {
            int none = 0; try { none = Function.Call<int>("GET_TEXTURE", txd, "vx_zz_no_such_picture"); } catch { }
            bool blank = (none > 0 && none == tWasted) || (tWasted == tBusted && tBusted == tVig);
            if (none > 0) { try { Function.Call("RELEASE_TEXTURE", none); } catch { } }
            if (blank)
            {
                good = false;
                foreach (int h in new int[] { tWasted, tBusted, tVig, tGlow }) if (h > 0) { try { Function.Call("RELEASE_TEXTURE", h); } catch { } }
                tWasted = tBusted = tVig = tGlow = 0;
                if (texFails < 3) Log("viextras.wtd: blank pictures (the dictionary is not served)");
            }
        }
        if (!good && ++texFails == 3 && !texWarned)
        {
            texWarned = true; string why = TexWhy(dir, "viextras", "VI Extras"); Log("viextras.wtd did not load (3 tries): " + why);
            try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", why, 12000, 1); } catch { }
        }
        if (good && texFails > 0) { Log("textures loaded after " + texFails + " failed tries"); texFails = 0; }
        return good;
    }
    void Spr(int t, float cx, float cy, float w, float h, int r, int g, int b, int a) { if (t != 0 && a > 0) Function.Call("DRAW_SPRITE", t, cx, cy, w, h, 0f, r, g, b, a > 255 ? 255 : a); }
    void Rect(float cx, float cy, float w, float h, int r, int g, int b, int a) { if (a > 0) Function.Call("DRAW_RECT", cx, cy, w, h, r, g, b, a > 255 ? 255 : a); }
    void TimeScale(float s) { try { Function.Call("SET_TIME_SCALE", s); } catch { } }
    void Cinema(bool on) { try { AppDomain.CurrentDomain.SetData("VI.Cinema", on); } catch { } }
    void HideHud() { try { Function.Call("DISPLAY_HUD", false); Function.Call("DISPLAY_RADAR", false); } catch { } }
    void ShowHud() { try { Function.Call("DISPLAY_HUD", true); Function.Call("DISPLAY_RADAR", true); } catch { } }
    static float Clamp01(float v) { return v < 0f ? 0f : v > 1f ? 1f : v; }
    static Vector3 Norm(Vector3 v) { float l = (float)Math.Sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z); return l > 1e-4f ? new Vector3(v.X / l, v.Y / l, v.Z / l) : new Vector3(0, 1, 0); }
    static Vector3 DirToRot(Vector3 d) { return new Vector3((float)(Math.Asin(Math.Max(-1.0, Math.Min(1.0, d.Z))) * 180.0 / Math.PI), 0f, (float)(Math.Atan2(-d.X, d.Y) * 180.0 / Math.PI)); }
    int NewCam() { Pointer p = typeof(int); Function.Call("CREATE_CAM", 14, p); return (int)p; }
    void CamSet(int c, Vector3 pos, Vector3 look, float fov)
    {
        Vector3 rot = DirToRot(Norm(new Vector3(look.X - pos.X, look.Y - pos.Y, look.Z - pos.Z)));
        Function.Call("SET_CAM_POS", c, pos.X, pos.Y, pos.Z); Function.Call("SET_CAM_ROT", c, rot.X, rot.Y, rot.Z); Function.Call("SET_CAM_FOV", c, fov);
    }
    void CamOn(int c) { Function.Call("SET_CAM_ACTIVE", c, true); Function.Call("SET_CAM_PROPAGATE", c, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true); }
    void CamOff(int c) { try { Function.Call("SET_CAM_ACTIVE", c, false); Function.Call("SET_CAM_PROPAGATE", c, false); Function.Call("ACTIVATE_SCRIPTED_CAMS", false, false); } catch { } }
    float GroundZ(float x, float y, float z) { try { Pointer g = typeof(float); Function.Call("GET_GROUND_Z_FOR_3D_COORD", x, y, z, g); float v = (float)g; return v > -100f ? v : z; } catch { return z; } }

    // ------------------------------------------------------------------ frame
    void Frame()
    {
        frame++; now = sw.Elapsed.TotalSeconds; dt = (float)Math.Min(0.1, now - last); last = now;
        IniWatch(iniFile ?? (iniFile = Path.Combine(dir, "scripts\\VIExtras.ini")));
        Player pl = Player; Ped me = pl.Character; if (me == null || !me.Exists()) return;
        try { System.Drawing.Size res = Game.Resolution; if (res.Height > 0) aspect = (float)res.Width / res.Height; } catch { }
        TestHook(me);
        bool dead = false, arrested = false;
        if (now >= deadAt || screen != 0) { deadAt = now + 0.1; try { deadQ = !me.isAlive || me.Health <= 0; } catch { } }
        dead = deadQ;
        if (now > nextArrestQ) { nextArrestQ = now + 0.1; try { arrestedQ = Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { } }
        arrested = arrestedQ;
        if (screen == 0 && crash == 0)
        {
            if (dead && !wasDead && Wasted) StartScreen(1, me);
            else if (arrested && !wasArrested && !dead && Busted) StartScreen(2, me);
        }
        wasDead = dead; wasArrested = arrested;
        if (screen != 0) { UpdateScreen(me, dead, arrested); return; }
        Radio(me);
        BinocularsTick(pl, me);
        if (CrashCam) CrashWatch(pl, me);
        if (crash != 0) UpdateCrash(me);
    }

    // ------------------------------------------------------------------ WASTED / BUSTED
    int screen; double scrStart, scrEnd; int scrCam; Vector3 scrAt; float scrRad; bool wasDead, wasArrested, scrBlack;
    void StartScreen(int kind, Ped me)
    {
        if (!Textures()) return;
        screen = kind; scrStart = now; scrEnd = now + (kind == 1 ? WastedSeconds : BustedSeconds); scrBlack = false;
        scrAt = me.Position; if (me.isInVehicle()) { try { scrAt = me.CurrentVehicle.Position; } catch { } }
        scrRad = (float)((me.Heading + 160f) * Math.PI / 180.0);
        try { if (scrCam == 0) scrCam = NewCam(); CamPath(0f); CamOn(scrCam); } catch (Exception ex) { Log("screen cam: " + ex.Message); scrCam = 0; }
        TimeScale(SlowMo); Cinema(true);
        if (DeathSound) { try { DeathSnd(kind); } catch (Exception ex) { Log("death sound: " + ex.Message); } }
        Log((kind == 1 ? "WASTED" : "BUSTED") + " at " + F(scrAt.X) + " " + F(scrAt.Y));
    }
    // their camera: starts 2 m behind and to one side, 0.8 m up; ends 6 m back, 3 m up, drifted 15 degrees round
    void CamPath(float ease)
    {
        if (scrCam == 0) return;
        float dist = 2f + 4f * ease, z = 0.8f + 2.2f * ease, ang = scrRad + (float)(15.0 * Math.PI / 180.0) * ease;
        bool veh = screen == 1 && Player.Character.isInVehicle(); if (veh) { dist += 3f; z += 0.6f; }
        Vector3 pos = new Vector3(scrAt.X + (float)Math.Sin(ang) * dist, scrAt.Y + (float)Math.Cos(ang) * dist, scrAt.Z + z);
        float gz = GroundZ(pos.X, pos.Y, pos.Z + 1f); if (pos.Z < gz + 0.4f) pos.Z = gz + 0.4f;
        CamSet(scrCam, pos, new Vector3(scrAt.X, scrAt.Y, scrAt.Z + 0.3f), 50f);
    }
    void UpdateScreen(Ped me, bool dead, bool arrested)
    {
        float t = (float)(now - scrStart), dur = (float)(scrEnd - scrStart), p = Clamp01(t / dur), ease = 1f - (1f - p) * (1f - p);
        if (!me.isInVehicle() && screen == 1) { try { Vector3 b = me.Position; scrAt = new Vector3(scrAt.X + (b.X - scrAt.X) * 0.1f, scrAt.Y + (b.Y - scrAt.Y) * 0.1f, scrAt.Z + (b.Z - scrAt.Z) * 0.1f); } catch { } }
        if (t < dur) CamPath(ease);
        HideHud();
        bool fadedOut = false; try { fadedOut = Function.Call<bool>("IS_SCREEN_FADED_OUT"); } catch { }
        int[] wash = screen == 1 ? WastedWash : BustedWash, end = screen == 1 ? WastedRed : BustedBlue;
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        // the picture: darker, tinted, dark edges
        Rect(0.5f, 0.5f, 1f, 1f, wash[0], wash[1], wash[2], wash[3]);
        Spr(tVig, 0.5f, 0.5f, 1f, 1f, 0, 0, 0, 235);
        // (1209 P9, GTA 6: "a red screen flashes with the word Wasted centred") the flash as it happens - red, BUSTED blue
        if (DeathFlash && t < 0.6f) { float fl = 1f - t / 0.6f; fl = fl * fl; if (screen == 1) Rect(0.5f, 0.5f, 1f, 1f, 205, 18, 22, (int)(200 * fl)); else Rect(0.5f, 0.5f, 1f, 1f, 24, 70, 215, (int)(190 * fl)); }
        // the end: black comes up under the word, the word turns red / blue, then fades
        float e = Clamp01((t - dur) / EndSeconds);
        if (t >= dur) { if (!scrBlack) { scrBlack = true; TimeScale(1f); if (scrCam != 0) CamOff(scrCam); Log("screen end"); } }
        float black = Clamp01(e / 0.45f);
        Rect(0.5f, 0.5f, 1f, 1f, 0, 0, 0, (int)(255 * black));
        float toEnd = Clamp01((e - 0.25f) / 0.4f), wordA = 1f - Clamp01((e - 0.7f) / 0.3f);
        int r = (int)(WordColour[0] + (end[0] - WordColour[0]) * toEnd), g = (int)(WordColour[1] + (end[1] - WordColour[1]) * toEnd), b2 = (int)(WordColour[2] + (end[2] - WordColour[2]) * toEnd);
        float wIn = Clamp01(t / 0.35f);
        float w = WordWidth / 0.94f, h = w * aspect * 0.5f;      // (1209: the word art is 1024 x 512, Barlow Condensed Bold)
        Spr(screen == 1 ? tWasted : tBusted, 0.5f, WordY, w * (1.04f - 0.04f * wIn), h * (1.04f - 0.04f * wIn), r, g, b2, (int)(255 * wIn * wordA));
        // done: hold black until the game has faded out or brought the player back
        if (e >= 1f)
        {
            bool back = screen == 1 ? !dead : !arrested;
            if (fadedOut || back || t > dur + 15f)
            {
                Log("screen released (faded " + fadedOut + ", back " + back + ")");
                screen = 0; Cinema(false); ShowHud(); TimeScale(1f);
            }
        }
    }

    // (1209, Nexus P9 "add the audio that plays when it occurs") our own sound, made here in code (no game or GTA 6 audio is
    // copied): WASTED = a deep falling hit, a metal ring and a dark tail; BUSTED = two quick siren chirps, then the hit.
    // Played by Windows (PlaySound from memory), DeathVolume in VIExtras.ini; built once, kept for the session.
    [System.Runtime.InteropServices.DllImport("winmm.dll")] static extern bool PlaySound(IntPtr data, IntPtr mod, uint flags);
    readonly IntPtr[] sndMem = new IntPtr[3]; float sndVol = -1f; string sndOut;
    void DeathSnd(int kind)
    {
        if (sndVol != DeathVolume) { for (int i = 1; i < 3; i++) if (sndMem[i] != IntPtr.Zero) { PlaySound(IntPtr.Zero, IntPtr.Zero, 0); System.Runtime.InteropServices.Marshal.FreeHGlobal(sndMem[i]); sndMem[i] = IntPtr.Zero; } sndVol = DeathVolume; }
        if (DeathVolume <= 0.001f) return;
        if (sndMem[kind] == IntPtr.Zero)
        {
            byte[] w = Synth(kind, DeathVolume);
            IntPtr m = System.Runtime.InteropServices.Marshal.AllocHGlobal(w.Length); System.Runtime.InteropServices.Marshal.Copy(w, 0, m, w.Length); sndMem[kind] = m;
        }
        if (sndOut != null) { try { byte[] w2 = Synth(kind, DeathVolume); File.WriteAllBytes(Path.Combine(sndOut, (kind == 1 ? "wasted" : "busted") + ".wav"), w2); Log("test: death sound written, " + w2.Length + " bytes"); } catch (Exception ex) { Log("test: soundout " + ex.Message); } return; }
        PlaySound(sndMem[kind], IntPtr.Zero, 0x0004 | 0x0001 | 0x0002);      // SND_MEMORY | SND_ASYNC | SND_NODEFAULT
    }
    static byte[] Synth(int kind, float vol)
    {
        const int SR = 44100; double len = kind == 1 ? 2.4 : 2.7; int n = (int)(SR * len);
        double[] o = new double[n]; Random rnd = new Random(kind * 7919);
        double off = kind == 1 ? 0.0 : 0.55;      // BUSTED: the chirps first
        double ph = 0, lp = 0, lp2 = 0, nz = 0;
        double[] bf = { 587.3, 880.0 * 1.004, 1174.7 * 0.996, 1760.0 * 1.002, 2349.3 }, ba = { 0.16, 0.12, 0.09, 0.05, 0.025 }, bt = { 0.95, 0.75, 0.55, 0.38, 0.25 };
        for (int i = 0; i < n; i++)
        {
            double t = i / (double)SR, v = 0;
            if (kind == 2 && t < off)
            {   // two whoops, 600 -> 1150 Hz, 0.22 s each
                double tc = t < 0.27 ? t : t - 0.27; if (tc < 0.22) { double f = 600 + 550 * (tc / 0.22); nz += 2 * Math.PI * f / SR; double env = Math.Sin(Math.PI * tc / 0.22); v += 0.22 * env * (Math.Sin(nz) + 0.3 * Math.Sin(2 * nz)); }
            }
            double u = t - off;
            if (u >= 0)
            {
                double f0 = 36 + 26 * Math.Exp(-u / 0.10); ph += 2 * Math.PI * f0 / SR;
                v += 0.85 * Math.Exp(-u / 0.55) * (Math.Sin(ph) + 0.35 * Math.Sin(2 * ph + 0.4));      // the deep falling hit
                double r = rnd.NextDouble() * 2 - 1; lp += (r - lp) * 0.18; lp2 += (lp - lp2) * 0.05;
                v += 1.6 * lp * Math.Exp(-u / 0.018);                                                // the crack
                v += 0.55 * lp2 * Math.Exp(-u / 0.75);                                               // the dark tail
                if (u > 0.012) { double ub = u - 0.012; for (int k = 0; k < 5; k++) v += ba[k] * Math.Exp(-ub / bt[k]) * Math.Sin(2 * Math.PI * bf[k] * ub + k); }      // the metal ring
            }
            o[i] = v;
        }
        double pk = 1e-9; for (int i = 0; i < n; i++) pk = Math.Max(pk, Math.Abs(o[i]));
        int fade = SR / 20; byte[] w = new byte[44 + n * 2];
        Action<int, string> S4 = (at, str) => { for (int k = 0; k < 4; k++) w[at + k] = (byte)str[k]; };
        Action<int, int> I4 = (at, x) => { w[at] = (byte)x; w[at + 1] = (byte)(x >> 8); w[at + 2] = (byte)(x >> 16); w[at + 3] = (byte)(x >> 24); };
        S4(0, "RIFF"); I4(4, 36 + n * 2); S4(8, "WAVE"); S4(12, "fmt "); I4(16, 16); w[20] = 1; w[22] = 1; I4(24, SR); I4(28, SR * 2); w[32] = 2; w[34] = 16; S4(36, "data"); I4(40, n * 2);
        for (int i = 0; i < n; i++)
        {
            double g = 0.89 * vol / pk; if (i > n - fade) g *= (n - i) / (double)fade;
            int x = (int)Math.Round(o[i] * g * 32767); if (x > 32767) x = 32767; if (x < -32768) x = -32768;
            w[44 + i * 2] = (byte)x; w[45 + i * 2] = (byte)(x >> 8);
        }
        return w;
    }

    // ------------------------------------------------------------------ crash camera
    int crash; double crashT0, crashCutAt, crashBackAt, crashEndAt, crashReady; int crashCam; Vehicle crashVeh; Vector3 crashSpot, crashDir; float crashFov;
    float lastSpeed, lastEngine, lastBody; Vector3 lastPos, lastDir; double nextSample; Vehicle lastVeh;
    static readonly float[][] Shots = { new float[] { 6f, 15f, 1.2f, 40f }, new float[] { 16f, 7f, 1.3f, 36f }, new float[] { 4f, 19f, 7.5f, 42f } };   // ahead, side, height, fov
    readonly float[] hT = new float[32], hS = new float[32]; readonly Vector3[] hD = new Vector3[32]; int hN, hI; double nextDriverCheck, pendUntil = -1; bool isDriver; Vehicle drvVeh;
    float baseEngine = 1000f, baseBody = 1000f; double nextBase;
    void CrashWatch(Player pl, Ped me)
    {
        if (crash != 0) return;
        // (1210) not over the GTA 6 phone: its view is a script camera too, and the crash camera's end switches every script camera
        // off - the phone stayed up with its view gone (w1681 / w1682, VI Drive Cam's dip did the same)
        { bool po = false; try { object o = AppDomain.CurrentDomain.GetData("iFruit.Own"); po = o is bool && (bool)o; } catch { } if (po) { pendUntil = -1; hN = 0; return; } }
        if (now >= nextDriverCheck)
        {
            nextDriverCheck = now + 0.5; Vehicle v0 = null;
            try { if (me.isInVehicle()) v0 = me.CurrentVehicle; } catch { }
            bool d = false; try { d = v0 != null && v0.Exists() && v0.GetPedOnSeat(VehicleSeat.Driver) == me; } catch { }
            if (!d || v0 != drvVeh) { hN = 0; pendUntil = -1; }
            isDriver = d; drvVeh = d ? v0 : null;
        }
        if (!isDriver || drvVeh == null) return;
        Vehicle v = drvVeh; float speed; try { speed = v.Speed * 3.6f; } catch { isDriver = false; return; }
        Vector3 dir = new Vector3(0, 0, 0);
        if (speed > 60f) { try { Vector3 vel = v.Velocity; float l = (float)Math.Sqrt(vel.X * vel.X + vel.Y * vel.Y); if (l > 1f) dir = new Vector3(vel.X / l, vel.Y / l, 0f); } catch { } }
        // the top speed of the last 0.12 s
        float top = speed; Vector3 topDir = dir;
        for (int k = 0; k < hN; k++) { int j = (hI - 1 - k + 32) % 32; if (now - hT[j] > 0.12) break; if (hS[j] > top) { top = hS[j]; topDir = hD[j]; } }
        hT[hI] = (float)now; hS[hI] = speed; hD[hI] = dir; hI = (hI + 1) % 32; if (hN < 32) hN++;
        // Prepare the vignette during steady driving, before the crash threshold.
        // Textures are still released when the phone takes the shared texture slots.
        if (speed > 65f && top - speed < 3f && speed < CrashMinSpeed && !texTried && now >= texRetryAt)
            Textures();
        if (pendUntil < 0)
        {
            if (now >= nextBase && top - speed < CrashMinLoss) { nextBase = now + 0.1; try { baseEngine = v.EngineHealth; baseBody = v.Health; } catch { } }   // calm-time baseline
            if (top >= CrashMinSpeed && top - speed >= CrashMinLoss && now >= crashReady) { pendUntil = now + 0.15; pendTop = top; pendDir = topDir.Length() > 0.5f ? topDir : lastDir; }
            if (dir.Length() > 0.5f) lastDir = dir;
            return;
        }
        // a candidate: was it a real hit?
        float engine = baseEngine, body = baseBody; try { engine = v.EngineHealth; body = v.Health; } catch { }
        bool over = false; try { over = Function.Call<bool>("IS_CAR_UPSIDEDOWN", v) || Function.Call<bool>("IS_CAR_IN_AIR_PROPER", v); } catch { }
        float dmg = Math.Max(baseEngine - engine, baseBody - body);
        if (dmg >= CrashMinDamage || over)
        {
            bool mission = false; try { mission = Function.Call<bool>("GET_MISSION_FLAG"); } catch { }
            if (testStamp != DateTime.MinValue) Log("crash: " + F(pendTop) + " -> " + F(speed) + " km/h, damage " + F(dmg) + (over ? ", over / airborne" : "") + (mission ? " - mission, no shot" : ""));
            pendUntil = -1; hN = 0;
            if (!mission) StartCrash(v, pendDir);
            return;
        }
        if (now > pendUntil) { Log("not a big crash: " + F(pendTop) + " -> " + F(speed) + " km/h, damage " + F(dmg)); pendUntil = -1; hN = 0; }
    }
    float pendTop; Vector3 pendDir;
    void StartCrash(Vehicle v, Vector3 dir)
    {
        // Do not stream the HUD dictionary on the collision frame.
        spotIndex = 0; spotReady = false;
        spotFirst = rng.Next(5) < 2 ? 2 : rng.Next(2);
        spotSign = rng.Next(2) == 0 ? 1f : -1f;
        crash = 1; crashVeh = v; crashDir = dir.Length() > 0.5f ? dir : Norm(new Vector3(v.Direction.X, v.Direction.Y, 0f));
        crashT0 = now; crashCutAt = now + CrashImpact; crashBackAt = crashCutAt + CrashSeconds; crashEndAt = crashBackAt + Math.Max(CrashEaseOut, CrashHudBack);
        TimeScale(CrashScale); Cinema(true);
    }
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi", CallingConvention = System.Runtime.InteropServices.CallingConvention.Cdecl)]
    static extern int MM_Clear(float x1, float y1, float z1, float x2, float y2, float z2);
    bool clearOk = true;
    bool Clear(Vector3 a, Vector3 b)
    {
        if (clearOk) { try { if (MM_Clear(a.X, a.Y, a.Z, b.X, b.Y, b.Z) == 0) return false; } catch { clearOk = false; } }        // buildings (VI Minimap's data)
        // props, poles, cars: small boxes at the camera and along the line (GTA IV has no ray test; IS_AREA_OCCUPIED is a box test)
        for (int i = 0; i <= 4; i++)
        {
            float t = i * 0.18f, h = i == 0 ? 0.45f : 0.3f;
            float x = a.X + (b.X - a.X) * t, y = a.Y + (b.Y - a.Y) * t, z = a.Z + (b.Z - a.Z) * t;
            try { if (Function.Call<bool>("IS_AREA_OCCUPIED", x - h, y - h, z - h, x + h, y + h, z + h, false, true, false, true, false)) return false; } catch { }
        }
        return true;
    }
    int spotIndex, spotFirst;
    float spotSign;
    bool spotReady;
    // Search during the slow-motion lead-in. A frame can try at most two
    // positions, with a fixed upper bound even in a dense street.
    void ProbeSpots()
    {
        Vector3 pos = crashVeh.Position, side = new Vector3(-crashDir.Y, crashDir.X, 0f);
        for (int budget = 2; budget > 0 && spotIndex < Shots.Length * 6; --budget)
        {
            int i = spotIndex++;
            float[] s = Shots[(spotFirst + i / 6) % Shots.Length];
            int r = (i % 6) / 2;
            float scale = r == 0 ? 1f : r == 1 ? 0.65f : 0.4f;
            float sign = i % 2 == 0 ? spotSign : -spotSign;
            float x = pos.X + crashDir.X * s[0] * scale + side.X * s[1] * scale * sign;
            float y = pos.Y + crashDir.Y * s[0] * scale + side.Y * s[1] * scale * sign;
            float gz = GroundZ(x, y, pos.Z + 3f);
            Vector3 spot = new Vector3(x, y, gz + s[2]);
            if (Math.Abs(gz - pos.Z) < 4f && Clear(spot, new Vector3(pos.X, pos.Y, pos.Z + 0.6f)))
            { crashSpot = spot; crashFov = s[3]; spotReady = true; return; }
        }
    }
    void UpdateCrash(Ped me)
    {
        bool gone = crashVeh == null || !crashVeh.Exists();
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        if (crash == 1)
        {
            if (gone) { EndCrash(); return; }
            if (!spotReady && now > crashT0 && now < crashCutAt) ProbeSpots();
            DrawCrashFx(Clamp01((float)((now - crashT0) / CrashImpact)));
            if (now >= crashCutAt)
            {
                Vector3 pos = crashVeh.Position;
                if (!spotReady || !Clear(crashSpot, new Vector3(pos.X, pos.Y, pos.Z + 0.6f))) {
                    Vector3 side = new Vector3(-crashDir.Y, crashDir.X, 0f);
                    crashSpot = new Vector3(pos.X - crashDir.X * 7f + side.X * 2.5f, pos.Y - crashDir.Y * 7f + side.Y * 2.5f, pos.Z + 3.2f);
                    crashFov = 50f;
                }
                if (crashCam == 0) crashCam = NewCam();
                if (crashCam == 0) { EndCrash(); return; }
                CamSet(crashCam, crashSpot, new Vector3(pos.X,pos.Y,pos.Z+0.3f), crashFov); CamOn(crashCam); crash = 2;
                if (testStamp != DateTime.MinValue) Log("crash cam at " + F(crashSpot.X) + " " + F(crashSpot.Y) + " fov " + F(crashFov));
            }
            return;
        }
        if (crash == 2)
        {
            HideHud(); DrawCrashFx(1f);
            if (!gone)
            {
                float k = (float)(now - crashCutAt), sh = CrashShake;
                Vector3 jitter = new Vector3((float)(Math.Sin(k * 1.7) * 0.05 + Math.Sin(k * 3.1) * 0.02) * sh, (float)(Math.Sin(k * 1.3 + 1) * 0.05) * sh, (float)(Math.Sin(k * 2.3 + 2) * 0.04) * sh);
                Vector3 vp = crashVeh.Position;
                CamSet(crashCam, crashSpot + jitter, new Vector3(vp.X, vp.Y, vp.Z + 0.3f), crashFov);
            }
            if (now >= crashBackAt || gone || !me.isAlive) { CamOff(crashCam); crash = 3; if (testStamp != DateTime.MinValue) Log("crash cam back"); }
            return;
        }
        // 3: back on the player's own view, time runs back up, the HUD comes back a moment later
        float e = Clamp01((float)((now - crashBackAt) / Math.Max(0.01f, CrashEaseOut)));
        TimeScale(CrashScale + (1f - CrashScale) * e);
        if (now - crashBackAt < CrashHudBack) HideHud();
        if (now >= crashEndAt) EndCrash();
    }
    // their overlay: the screen's edges closed in (breathing slowly) and thin bars top and bottom
    void DrawCrashFx(float a)
    {
        float breath = 0.85f + 0.15f * (float)Math.Sin(now * 2.2);
        Spr(tVig, 0.5f, 0.5f, 1f, 1f, 0, 0, 0, (int)(255 * a * breath));
        if (CrashBars > 0f) { Rect(0.5f, CrashBars * 0.5f * a, 1f, CrashBars * a, 0, 0, 0, 255); Rect(0.5f, 1f - CrashBars * 0.5f * a, 1f, CrashBars * a, 0, 0, 0, 255); }
    }
    void EndCrash()
    {
        if (crash == 2 && crashCam != 0) CamOff(crashCam);
        crash = 0; TimeScale(1f); Cinema(false); ShowHud(); crashReady = now + CrashCooldown; crashVeh = null;
        Log("crash cam done");
    }

    // ------------------------------------------------------------------ binoculars (their vi_binoculars)
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential)] struct XPad { public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential)] struct XState { public uint packet; public XPad pad; }
    [System.Runtime.InteropServices.DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetStateRaw(uint index, out XState st);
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
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id; bool padBroken;
    bool Binoculars = true; int BinoKey = 0x42, BinoPad = 0x0004;      // B; pad: hold D-pad Left (D-pad Down is Character Switch's)
    float FovWide = 42f, FovNarrow = 4f, WheelStep = 0.12f, Smoothing = 9f, LookMouse = 7f, LookPad = 85f, Sway = 0.35f;
    bool bino, binoKeyWas, backWas, padBWas; double padDownSince = -1; int binoCam; float bHead, bPitch, bZoom, bZoomT, bFov = 42f; int tLens; bool testBino; float testZoom = -1;
    bool Fg() { try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid == myPid; } catch { return false; } }
    bool KeyHeld(int vk) { return Fg() && (GetAsyncKeyState(vk) & 0x8000) != 0; }
    XPad Pad() { XPad z = new XPad(); if (padBroken) return z; try { XState st; if (XInputGetState(0, out st) == 0) return st.pad; } catch { padBroken = true; } return z; }
    bool BinoBlocked(Ped me)
    {
        try { if (!me.isAlive || me.isInVehicle() || me.isRagdoll || Function.Call<bool>("IS_CHAR_IN_WATER", me) || Function.Call<bool>("IS_CHAR_SWIMMING", me)) return true; } catch { }
        try { if (Function.Call<bool>("IS_PAUSE_MENU_ACTIVE") || Function.Call<bool>("IS_PLAYER_BEING_ARRESTED")) return true; } catch { }
        if (screen != 0 || crash != 0) return true;
        try { object o = AppDomain.CurrentDomain.GetData("CS.Picker"); if (o is bool && (bool)o) return true; } catch { }      // Character Switch's picker / a switch
        return false;
    }
    bool CsAlive() { try { object o = AppDomain.CurrentDomain.GetData("CS.Alive"); return o is int && unchecked(Environment.TickCount - (int)o) < 2000; } catch { return false; } }
    void BinocularsTick(Player pl, Ped me)
    {
        if (!Binoculars) return;
        XPad pad = Pad();
        bool key = KeyHeld(BinoKey), keyPress = key && !binoKeyWas; binoKeyWas = key;
        bool padDown = BinoPad != 0 && (pad.buttons & BinoPad) != 0;
        if (padDown && (BinoPad & 0x0002) != 0 && CsAlive()) padDown = false;     // D-pad Down belongs to Character Switch when it runs
        bool padHold = false; if (padDown) { if (padDownSince < 0) padDownSince = now; else if (now - padDownSince > 0.5 && padDownSince > 0) { padHold = true; padDownSince = 1e9; } } else padDownSince = -1;
        if (!bino)
        {
            if ((keyPress || padHold || testBino) && !BinoBlocked(me)) StartBino(pl, me);
            testBino = false; return;
        }
        bool back = KeyHeld(0x08), backPress = back && !backWas; backWas = back;
        bool padB = (pad.buttons & 0x2000) != 0, padBPress = padB && !padBWas; padBWas = padB;
        if (keyPress || backPress || padBPress || testBino || BinoBlocked(me)) { testBino = false; StopBino(pl); return; }
        // look: mouse and the right stick, slower the further in
        float slow = bFov / FovWide;
        try
        {
            Pointer mx = typeof(int), my = typeof(int); Function.Call("GET_MOUSE_INPUT", mx, my);
            bHead -= (int)mx * LookMouse * 0.02f * slow; bPitch -= (int)my * LookMouse * 0.02f * slow;
        }
        catch { }
        if (Math.Abs((int)pad.rx) > 7000) bHead -= pad.rx / 32767f * LookPad * dt * slow;
        if (Math.Abs((int)pad.ry) > 7000) bPitch += pad.ry / 32767f * LookPad * dt * slow;
        bPitch = Math.Max(-55f, Math.Min(55f, bPitch));
        // zoom: the wheel (WheelStep a notch) and D-pad up / down, eased (Smoothing)
        try { Pointer w = typeof(int); Function.Call("GET_MOUSE_WHEEL", w); int wv = (int)w; if (wv != 0) bZoomT += Math.Sign(wv) * WheelStep; } catch { }
        if ((pad.buttons & 0x0001) != 0) bZoomT += dt * 0.6f; if (padDown) bZoomT -= dt * 0.6f;
        if (testZoom >= 0) { bZoomT = testZoom; testZoom = -1; }
        bZoomT = Math.Max(0f, Math.Min(1f, bZoomT)); bZoom += (bZoomT - bZoom) * Math.Min(1f, dt * Smoothing);
        bFov = FovWide * (float)Math.Pow(FovNarrow / FovWide, bZoom);
        // the camera at the eyes; the ped faces where the binoculars point
        try { me.Heading = bHead; } catch { }
        float sw1 = Sway * (0.3f + bZoom) * (float)Math.Sin(now * 1.3), sw2 = Sway * (0.3f + bZoom) * (float)Math.Sin(now * 0.9 + 1.7);
        Vector3 head = me.Position; try { head = me.GetBonePosition(Bone.Head); } catch { head.Z += 0.65f; }
        double hr = bHead * Math.PI / 180.0, pr = bPitch * Math.PI / 180.0;
        Vector3 fwd = new Vector3((float)(-Math.Sin(hr) * Math.Cos(pr)), (float)(Math.Cos(hr) * Math.Cos(pr)), (float)Math.Sin(pr));
        Vector3 eye = new Vector3(head.X + fwd.X * 0.35f, head.Y + fwd.Y * 0.35f, head.Z + 0.05f);
        try { Function.Call("SET_CAM_POS", binoCam, eye.X, eye.Y, eye.Z); Function.Call("SET_CAM_ROT", binoCam, bPitch + sw2, 0f, bHead + sw1); Function.Call("SET_CAM_FOV", binoCam, bFov); } catch { }
        Function.Call("HIDE_HUD_AND_RADAR_THIS_FRAME");
        // the lens, the prompts, the zoom
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        if (tLens != 0) Spr(tLens, 0.5f, 0.5f, 1f, 1f, 0, 0, 0, 255);
        Spr(tVig, 0.5f, 0.5f, 1f, 1f, 0, 0, 0, 120);
        Prompt(0.86f, 0.90f, "Wheel", "Zoom"); Prompt(0.86f, 0.94f, "B", "Exit");
        Label(0.5f, 0.885f, "x" + (FovWide / bFov).ToString("0.0", CultureInfo.InvariantCulture), 0.34f, 235);
    }
    void Prompt(float x, float y, string cap, string label)
    {
        float w = 0.010f + cap.Length * 0.0078f;
        Rect(x + w / 2f, y + 0.012f, w, 0.024f, 236, 236, 238, 235);
        Label(x + w / 2f, y + 0.0015f, cap, 0.24f, 0, true);
        Label(x + w + 0.006f, y + 0.0015f, label, 0.26f, 235, false);
    }
    void Label(float x, float y, string t, float sc, int a, bool dark)
    {
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc);
        if (dark) Function.Call("SET_TEXT_COLOUR", 24, 25, 28, 255); else Function.Call("SET_TEXT_COLOUR", 238, 238, 240, a);
        Function.Call("SET_TEXT_CENTRE", dark || x == 0.5f); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0); Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y, "STRING", t);
    }
    void Label(float x, float y, string t, float sc, int a) { Label(x, y, t, sc, a, false); }
    void StartBino(Player pl, Ped me)
    {
        if (!Textures()) return;
        try { tLens = Function.Call<int>("GET_TEXTURE", txd, "vx_lens"); } catch { }
        bino = true; bHead = me.Heading; bPitch = 0f; bZoom = bZoomT = 0f; bFov = FovWide;
        try { me.Weapons.Select(Weapon.Unarmed); } catch { }
        try { Function.Call("SET_PLAYER_CONTROL", pl, false); } catch { }
        try { if (binoCam == 0) binoCam = NewCam(); CamOn(binoCam); } catch (Exception ex) { Log("bino cam: " + ex.Message); }
        Cinema(true); Log("binoculars up");
    }
    void StopBino(Player pl)
    {
        bino = false; if (binoCam != 0) CamOff(binoCam);
        try { Function.Call("SET_PLAYER_CONTROL", pl, true); } catch { }
        Cinema(false); Log("binoculars down");
    }

    // ------------------------------------------------------------------ test hook (<game>\viextras_test.txt, re-read when it changes)
    DateTime testStamp;
    int testLook;
    void TestHook(Ped me)
    {
        if (frame % 15 != 0) return;
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(dir, "viextras_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            foreach (string raw in File.ReadAllLines(p))
            {
                string[] a = raw.Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue;
                Log("test: " + raw.Trim());
                if (a[0] == "soundout") { sndOut = a.Length > 1 ? raw.Trim().Substring(9).Trim() : null; Log("test: death sounds go to " + sndOut + " (not played)"); }      // (1209 P9 test: never through his speakers)
                if (a[0] == "screens" && a.Length > 1) { Wasted = Busted = a[1] == "1"; Log("test: WASTED / BUSTED " + (Wasted ? "on" : "off")); }      // until the ini is read again or a load
                if (a[0] == "wasted") StartScreen(1, me);
                if (a[0] == "busted") StartScreen(2, me);
                if (a[0] == "gun") { try { Weapon wt = a.Length > 1 ? (Weapon)int.Parse(a[1]) : Weapon.SMG_MP5; me.Weapons.FromType(wt).Ammo = a.Length > 2 ? int.Parse(a[2]) : 300; me.Weapons.Select(wt); } catch (Exception ex) { Log("gun: " + ex.Message); } }
                if (a[0] == "bino") testBino = true;
                if (a[0] == "binozoom") testZoom = float.Parse(a[1], CultureInfo.InvariantCulture);
                if (a[0] == "binoturn") bHead += float.Parse(a[1], CultureInfo.InvariantCulture);
                if (a[0] == "radio") { try { Function.Call("RETUNE_RADIO_TO_STATION_INDEX", int.Parse(a[1])); } catch (Exception ex) { Log("retune: " + ex.Message); } }
                if (a[0] == "radiocycle") { cycleLeft = a.Length > 1 ? int.Parse(a[1]) : 24; cycleAt = now + 0.5; radioLogs = 0; }      // RETUNE_RADIO_UP through every position (radio off too), logged
                if (a[0] == "radiodown") { try { Function.Call("RETUNE_RADIO_DOWN"); } catch (Exception ex) { Log("retune down: " + ex.Message); } }
                if (a[0] == "radioprobe") { probeStep = 0; probeAt = now; }      // GET_RADIO_NAME list, tuning by name, radio off
                if (a[0] == "radioon") { onStep = 0; onAt = now; }      // what switches the radio back on after off
                if (a[0] == "crash" && me.isInVehicle()) { Vehicle v = me.CurrentVehicle; StartCrash(v, Norm(new Vector3(v.Direction.X, v.Direction.Y, 0f))); }
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
}
