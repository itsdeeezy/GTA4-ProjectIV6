// VI Police for GTA IV (ScriptHookDotNet): the GTA VI-Inspired HUD's [PoliceForce] rules.
//   Police only shoot to kill when you're armed (a gun in your hand, or one fired in the last 5 s) and wanted at 3+ stars.
//   Otherwise they carry stun guns: a cop's hit tases you (the damage is undone, your weapon goes away, you drop for a
//   moment) and you are arrested - the game's own arrest, which only happens at 1 star, so you drop to 1 star and put
//   your hands up. Standing still, unarmed, next to a cop at 1-2 stars does the same. Draw a gun, or go 15 s without an
//   arrest, and your stars come back. GTA IV has no stun gun: a hit from a cop in stun mode is turned into a tase.
// Settings: VIExtras.ini [PoliceForce]. Works with VI HUD (its surrender, stars) and VI Extras (BUSTED screen).
using System;
using System.IO;
using System.Diagnostics;
using System.Globalization;
using System.Collections.Generic;
using GTA;
using GTA.Native;

public class VIPolice : Script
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
    bool StunGuns = true, PoliceArrests = true;
    int LethalFromStars = 3; float ArmedGraceSeconds = 5f, ArrestWindowSeconds = 15f, StillSeconds = 2.5f, StillRange = 10f;

    readonly Stopwatch sw = Stopwatch.StartNew(); readonly string dir, log; double now; int frame;
    readonly List<Ped> cops = new List<Ped>(); double nextScan, lastArmed = -99, stillSince = -1;
    int lastHealth = -1, lastArmour = -1; double wantedAt, stillLogAt; int wantedQ;
    // arrest in progress: the level to give back if it never happens
    bool closeSeen, oneHeldSaid; double arrestHardStop = -1, arrestStart = -99, arrestSentAt = -99; int arrestFrom; double arrestUntil = -1, handsAt = -1, taseFlash = -1, retryAt = -99, nextArrestTask; Ped arrester;

    public VIPolice()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory; log = Path.Combine(dir, "scripts\\VIPolice.log");
        try { File.Delete(log); } catch { }
        LoadIni(); Log("started (stun guns " + StunGuns + ", arrests " + PoliceArrests + ", lethal from " + LethalFromStars + " stars)");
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
            bool inSec = false;
            foreach (string raw in File.ReadAllLines(p))
            {
                string ln = raw.Split(';')[0].Trim(); if (ln.StartsWith("[")) { inSec = ln.ToLowerInvariant() == "[policeforce]"; continue; }
                int eq = ln.IndexOf('='); if (!inSec || eq < 0) continue;
                string k = ln.Substring(0, eq).Trim().ToLowerInvariant(), v = ln.Substring(eq + 1).Trim();
                float f; bool hasF = float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f); bool b = v == "1" || v.ToLowerInvariant() == "true";
                switch (k)
                {
                    case "stunguns": StunGuns = b; break;
                    case "policearrests": PoliceArrests = b; break;
                    case "lethalfromstars": if (hasF) LethalFromStars = (int)f; break;
                    case "armedgraceseconds": if (hasF) ArmedGraceSeconds = f; break;
                    case "arrestwindowseconds": if (hasF) ArrestWindowSeconds = f; break;
                    case "stillseconds": if (hasF) StillSeconds = f; break;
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
    void OnTick(object sender, EventArgs e) { costSw.Reset(); costSw.Start(); try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); } CostEnd(Log); }

    static bool GunInHand(Ped me)
    {
        try { int t = (int)me.Weapons.Current.Type; return t >= 7 && t < 45 && t != 41; } catch { return false; }   // 7..44 = firearms; 45 / 46 = the phone (camera / in hand), 41 = the parachute (ph10)
    }
    void SetWanted(Player pl, int level)
    {
        try { Function.Call("CLEAR_WANTED_LEVEL", pl); if (level > 0) { Function.Call("ALTER_WANTED_LEVEL", pl, level); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", pl); } } catch { }
    }
    bool Mission() { try { return Function.Call<bool>("GET_MISSION_FLAG"); } catch { return false; } }
    Vector3 arrestPos; double handsGivenAt = -1;
    [System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential)] struct XPad { public uint packet; public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [System.Runtime.InteropServices.DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XGet(uint i, out XPad s);
    bool padBroken;
    // (w1634, Nexus B4 "pressing Shift -> they all shoot and ragdoll Niko forever") the break-away: the move keys or the stick
    // held for 0.5 s. Sprint alone (Shift) counted as running for it: the stars came back, the next tase, the arrest over again.
    double moveHeldSince = -1;
    bool BreakAwayInput()
    {
        bool mv = false;
        try { mv = Game.isGameKeyPressed(GameKey.MoveForward) || Game.isGameKeyPressed(GameKey.MoveBackward) || Game.isGameKeyPressed(GameKey.MoveLeft) || Game.isGameKeyPressed(GameKey.MoveRight); } catch { }
        if (!mv && !padBroken) { try { for (uint i = 0; i < 4; i++) { XPad s; if (XGet(i, out s) == 0 && (Math.Abs((int)s.lx) > 16000 || Math.Abs((int)s.ly) > 16000)) { mv = true; break; } } } catch { padBroken = true; } }
        if (!mv) { moveHeldSince = -1; return false; }
        if (moveHeldSince < 0) moveHeldSince = now;
        return now - moveHeldSince > 0.5;
    }
    // movement asked for: the move keys, or a pad's left stick (any of the four slots)
    bool MoveInput()
    {
        try { if (Game.isGameKeyPressed(GameKey.MoveForward) || Game.isGameKeyPressed(GameKey.MoveBackward) || Game.isGameKeyPressed(GameKey.MoveLeft) || Game.isGameKeyPressed(GameKey.MoveRight) || Game.isGameKeyPressed(GameKey.Sprint)) return true; } catch { }
        if (padBroken) return false;
        try { for (uint i = 0; i < 4; i++) { XPad s; if (XGet(i, out s) == 0 && (Math.Abs((int)s.lx) > 16000 || Math.Abs((int)s.ly) > 16000)) return true; } } catch { padBroken = true; }
        return false;
    }

    void Frame()
    {
        frame++; now = sw.Elapsed.TotalSeconds;
        IniWatch(iniFile ?? (iniFile = Path.Combine(dir, "scripts\\VIExtras.ini")));
        Player pl = Player; Ped me = pl.Character; if (me == null || !me.Exists()) return;
        TestHook(pl, me);
        if (now >= wantedAt) { wantedAt = now + 0.2; try { wantedQ = pl.WantedLevel; } catch { } }
        int wanted = wantedQ;
        if (wanted <= 0 && arrestUntil < 0 && taseFlash < 0) { lastHealth = -1; cops.Clear(); stillSince = -1; return; }   // calm: nothing to do
        bool alive = me.isAlive;
        int hp = me.Health, ar = 0; try { ar = me.Armor; } catch { }
        if (GunInHand(me)) { bool shooting = false; try { shooting = Function.Call<bool>("IS_CHAR_SHOOTING", me); } catch { } if (shooting) lastArmed = now; }
        bool armed = GunInHand(me) || now - lastArmed < ArmedGraceSeconds;
        bool lethal = armed && wanted >= LethalFromStars;
        if (taseFlash > 0 && now - taseFlash > 0.5) taseFlash = -1;
        if (taseFlash > 0 && now - taseFlash < 0.45) { float a = 1f - (float)((now - taseFlash) / 0.45); Function.Call("SET_TEXT_RENDER_ID", ScreenRid()); Function.Call("DRAW_RECT", 0.5f, 0.5f, 1f, 1f, 220, 235, 255, (int)(150 * a)); }

        if (held.Count > 0 && (now > heldUntil || wanted <= 0 || !alive)) ReleaseHeld();
        if (wanted > 0 && now > nextScan) { nextScan = now + 0.5; ScanCops(me); }
        if (wanted <= 0) { cops.Clear(); stillSince = -1; }

        // a hit from a cop while they carry stun guns: undo the damage and tase
        if (StunGuns && alive && wanted > 0 && !lethal && lastHealth > 0 && (hp < lastHealth || ar < lastArmour) && !Mission())
        {
            Ped by = null;
            foreach (Ped c in cops) { try { if (c.Exists() && Function.Call<bool>("HAS_CHAR_BEEN_DAMAGED_BY_CHAR", me, c)) { by = c; break; } } catch { } }
            if (by != null)
            {
                try { me.Health = lastHealth; me.Armor = lastArmour; Function.Call("CLEAR_CHAR_LAST_DAMAGE_ENTITY", me); } catch { }
                hp = lastHealth; ar = lastArmour;
                // (1209, Nexus "cops ragdoll you to death") a hit while he is already down from a tase, or while he has his
                // hands up for the arrest, is absorbed: every hit used to be a new tase - a new ragdoll, the arrest started
                // over - while the other cops kept shooting, so the arrest never came. Now they are told to hold their aim.
                bool complying = arrestUntil > 0 && (handsGivenAt > 0 || handsAt > 0);
                // (w1649) the game's own BUSTED is on: a hit now only gets undone. A tase here ragdolled him out of the busted
                // scene, the game let him go, and the arrest started over a second time
                bool bustedNow = false; try { bustedNow = Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { }
                if (bustedNow || now - bustedAt < 15) { if (!bustSaid) { bustSaid = true; Log("a hit while busted: undone, no tase"); } }
                else if (complying && by == arrester) { }
                else if (now < subduedUntil || complying) { if (now > holdFireAt) HoldFire(me, "a hit while " + (complying ? "complying" : "down")); }
                else Tase(pl, me, wanted);
            }
        }
        lastHealth = hp; lastArmour = ar;
        // (1209) "VI.Arrest": true while he is tased / being arrested - other scripts keep their prompts off him (VI Rob's MUG
        // card sat on screen while his hands were up)
        { bool ab = arrestUntil > 0 || now < subduedUntil; if (ab != arrestPub) { arrestPub = ab; try { AppDomain.CurrentDomain.SetData("VI.Arrest", ab); } catch { } } }

        // standing still, unarmed, by a cop at 1-2 stars: giving up
        if (PoliceArrests && alive && wanted > 0 && wanted < LethalFromStars && !armed && arrestUntil < 0 && now > retryAt && !me.isInVehicle() && !Mission())
        {
            float speed = 0f; try { speed = me.Velocity.Length(); } catch { }
            bool copNear = false; Vector3 p = me.Position; float nearest = 999f;
            foreach (Ped c in cops) { try { if (c.Exists() && c.isAlive && !c.isInVehicle()) { float d = (c.Position - p).Length(); if (d < nearest) nearest = d; if (d < StillRange) copNear = true; } } catch { } }
            if (now > stillLogAt) { stillLogAt = now + 3; Log("wanted " + wanted + ": speed " + speed.ToString("0.0") + ", nearest cop on foot " + nearest.ToString("0") + " m (" + cops.Count + " cops)"); }
            if (speed < 0.35f && copNear) { if (stillSince < 0) stillSince = now; else if (now - stillSince > StillSeconds) { StartArrest(pl, me, wanted, "stood still by a cop"); stillSince = -1; } }
            else stillSince = -1;
        }

        // an arrest under way: hands up after the tase; drawing a gun or no arrest in time brings the stars back
        if (arrestUntil > 0)
        {
            bool busted = false; try { busted = Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { }
            // (w1629, Nexus B4) the game arrests only at 1 star. Anything that put the stars back up while the arrest was under way
            // (the game's own escalation, a script, the test save's forced 6) left the cop standing by him for the whole window,
            // the window ran out, the stars came back and the tasing started over - the "ragdolled forever" loop. Held at 1.
            int wl2 = 1;
            if (!busted && alive)
            {
                try { wl2 = pl.WantedLevel; } catch { }
                if (wl2 > 1) { SetWanted(pl, 1); wantedQ = 1; if (!oneHeldSaid) { oneHeldSaid = true; Log("arrest: the stars went back up to " + wl2 + " - held at 1 (the game arrests only at 1 star)"); } }
            }
            // (w1629) the stars gone while he waits (the 'remove wanted level' number, a mission, a script): no one is coming to
            // arrest him any more - the hands come down and NO stars come back (the window used to run out and put them back)
            if (!busted && alive && wl2 <= 0 && now - arrestStart > 1.0)
            {
                if (handsGivenAt > 0 || handsAt > 0) { try { Function.Call("CLEAR_CHAR_TASKS", me); } catch { } }
                Log("arrest over (the stars were cleared) - hands down, no stars back");
                arrestUntil = -1; handsAt = -1; handsGivenAt = -1; retryAt = now + 10; ReleaseHeld();
                return;
            }
            // busted, dead, a fade (respawn / cutscene) or far from where it started: the arrest is over and NO stars come
            // back - they used to return at the hospital / police station and start a new hands-up there (Nexus: stonem09,
            // "stuck in an animation" after a respawn, "respawn with a wanted level for no reason")
            bool faded = false; try { faded = Function.Call<bool>("IS_SCREEN_FADED_OUT") || Function.Call<bool>("IS_SCREEN_FADING_OUT"); } catch { }
            float far = 0f; try { far = (me.Position - arrestPos).Length(); } catch { }
            if (busted || !alive || faded || far > 60f)
            {
                Log("arrest over (" + (busted ? "busted" : !alive ? "dead" : faded ? "screen faded" : "moved " + far.ToString("0") + " m") + ") - no stars back");
                arrestUntil = -1; handsAt = -1; handsGivenAt = -1; retryAt = now + 30; if (busted) bustedAt = now;
            }
            else if (handsGivenAt > 0 && now - handsGivenAt > 1.2 && taseN < 2 && BreakAwayInput())
            {
                // the player runs for it: hands down, the stars come back
                try { Function.Call("CLEAR_CHAR_TASKS", me); } catch { }
                Log("broke away from the arrest - stars back to " + arrestFrom);
                if (pl.WantedLevel < arrestFrom) SetWanted(pl, arrestFrom);
                arrestUntil = -1; handsGivenAt = -1; retryAt = now + 20;
            }
            else if ((GunInHand(me) && now - arrestStart > 2.0) || now > arrestUntil || now > arrestHardStop)
            {
                Log((GunInHand(me) && now - arrestStart > 2.0 ? "drew a gun" : "no arrest in " + ArrestWindowSeconds + " s") + " - stars back to " + arrestFrom);
                // (w1629) the hands-up task (15 s, given again after each tase) outlived the arrest: he stood with his hands up,
                // gun in hand, through the next 40 s. Down with it.
                if (handsGivenAt > 0 || handsAt > 0) { try { if (!me.isInVehicle()) Function.Call("CLEAR_CHAR_TASKS", me); } catch { } }
                if (pl.WantedLevel < arrestFrom) SetWanted(pl, arrestFrom);
                arrestUntil = -1; handsAt = -1; handsGivenAt = -1; retryAt = now + 10;
            }
            else
            {
                if (handsAt > 0 && now >= handsAt)
                {
                    handsAt = -1;
                    try { if (!me.isInVehicle()) { Function.Call("TASK_HANDS_UP", me, (int)(ArrestWindowSeconds * 1000)); handsGivenAt = now; } } catch { }
                }
                // the nearest cop comes to make the arrest (the game's own arrest task)
                if (arrester != null) { try { if (!closeSeen) { if (arrester.Exists() && (arrester.Position - me.Position).Length() > 4f) arrestUntil = Math.Max(arrestUntil, now + 1.0); else { closeSeen = true; arrestUntil = now + ArrestWindowSeconds; Log("the cop is here"); } } } catch { } }
                // (w1634, Nexus B4) w1634 took 43 s and three tases to be busted: the arrest was handed to whichever cop stood
                // nearest every 2 s (each new one restarted it), it was sent while he was still getting up from the tase (the
                // task ended at once, the cop stood by him for the whole window), and it was never asked for again. Now: only once
                // he is up with his hands raised, the same cop keeps it, and he is asked again every 4 s until the bust
                bool downNow = false; try { downNow = Function.Call<bool>("IS_PED_RAGDOLL", me); } catch { }
                if (now > nextArrestTask && handsAt < 0 && !downNow && (handsGivenAt < 0 || now - handsGivenAt > 0.8))
                {
                    nextArrestTask = now + 1.0; if (cops.Count == 0) ScanCops(me);
                    Vector3 p2 = me.Position;
                    bool keepCop = false; try { keepCop = arrester != null && arrester.Exists() && arrester.isAlive && !arrester.isInVehicle() && (arrester.Position - p2).Length() < 30f; } catch { }
                    if (!keepCop)
                    {
                        Ped best = null; float bd = 45f;
                        foreach (Ped c in cops) { try { if (!c.Exists() || !c.isAlive || c.isInVehicle()) continue; float d = (c.Position - p2).Length(); if (d < bd) { bd = d; best = c; } } catch { } }
                        if (best != null) { arrester = best; arrestSentAt = now; FreeArrester(best); try { Function.Call("TASK_CHAR_ARREST_CHAR", best, me); Log("cop sent to arrest, " + bd.ToString("0") + " m away"); } catch (Exception ex) { Log("arrest task: " + ex.Message); } }
                    }
                    else if (now - arrestSentAt > 4.0)
                    {
                        arrestSentAt = now; float ad = 0f; try { ad = (arrester.Position - p2).Length(); } catch { } FreeArrester(arrester);
                        try { Function.Call("TASK_CHAR_ARREST_CHAR", arrester, me); Log("the same cop asked again (no arrest yet, " + ad.ToString("0.0") + " m away)"); } catch (Exception ex) { Log("arrest task: " + ex.Message); }
                    }
                }
            }
        }
    }

    void ScanCops(Ped me)
    {
        cops.Clear();
        try
        {
            foreach (Ped c in World.GetPeds(me.Position, 60f))
            {
                if (c == null || !c.Exists() || c == me) continue;
                bool cop = false; try { cop = c.PedType == PedType.Cop; } catch { }
                if (cop) cops.Add(c);
                if (cops.Count >= 12) break;
            }
        }
        catch { }
    }
    // (1209) the tases of one chase: the second one in 90 s ends the running (no break-away from that arrest)
    int taseN; double taseChaseAt = -99, subduedUntil = -1, holdFireAt = -1, bustedAt = -99;
    // (w1603) the cops told to hold their aim: given back to the game's police AI when the arrest window is over
    readonly List<Ped> held = new List<Ped>(); double heldUntil = -1; bool arrestPub;
    // (w1662, Nexus B4) after a tase every cop round him holds his aim with his other events blocked (HoldFire) - and the arresting
    // cop was picked from those same held cops: with his events blocked the game's own BUSTED never came (the cop walked off to
    // 10 m; w1649's quick bust had no tase, so no held cop). The one sent to cuff him is let go of the hold first.
    void FreeArrester(Ped c)
    {
        if (c == null) return;
        try { if (!c.Exists()) return; Function.Call("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", c, false); } catch { }
        if (held.Remove(c)) Log("the arresting cop is out of the hold (his events back)");
    }
    void ReleaseHeld()
    {
        foreach (Ped c in held) { try { if (c.Exists()) Function.Call("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", c, false); } catch { } }
        if (held.Count > 0) Log("hold fire over: " + held.Count + " cops back to the chase");
        held.Clear(); heldUntil = -1;
    }
    // the cops round him stop firing and hold their aim while one comes to make the arrest (GTA IV keeps them shooting
    // otherwise, wanted level or not); the arrester is sent again by the arrest step once his hands are up
    void HoldFire(Ped me, string why)
    {
        holdFireAt = now + 1.5; if (cops.Count == 0) ScanCops(me);
        int n = 0; Vector3 p = me.Position;
        // (w1603) the cop on his way to cuff him keeps his task: clearing it on every hit restarted the arrest every 2-3 s,
        // he never reached him. The others aim, shielded from the game's own combat reactions (a wanted man's police AI
        // overrode the aim within a second and fired again) until the arrest window is over (ReleaseHeld).
        bool keep = false; try { keep = arrester != null && arrester.Exists() && arrester.isAlive && (arrester.Position - p).Length() < 45f; } catch { }
        foreach (Ped c in cops)
        {
            try
            {
                if (!c.Exists() || !c.isAlive || c.isInVehicle() || (c.Position - p).Length() > 50f) continue;
                if (keep && c == arrester) continue;
                Function.Call("CLEAR_CHAR_TASKS", c); Function.Call("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", c, true);
                Function.Call("TASK_AIM_GUN_AT_CHAR", c, me, (int)(ArrestWindowSeconds * 1000)); n++;
                if (!held.Contains(c)) held.Add(c);
            }
            catch { }
        }
        heldUntil = now + ArrestWindowSeconds;
        if (!keep) { arrester = null; nextArrestTask = now + 0.3; }
        Log("hold fire (" + why + "): " + n + " cops aim" + (keep ? ", the arresting cop keeps coming" : ""));
    }
    bool bustSaid;
    // (w1661) no "pinned" arresting cop any more: blocking his other events (SET_BLOCKING_OF_NON_TEMPORARY_EVENTS + KEEP_TASK, w1653)
    // stopped the game's own BUSTED - not one bust in five runs after it, 4.6 s in w1649 before it. The cop of w1653 that walked off
    // was a test that had dropped Niko under the street.
    void Tase(Player pl, Ped me, int wanted)
    {
        if (now - taseChaseAt > 90) taseN = 0;
        taseN++; taseChaseAt = now; subduedUntil = now + 4.5;
        taseFlash = now;
        try { me.Weapons.Select(Weapon.Unarmed); } catch { }
        if (!me.isInVehicle())
        {
            try { me.ForceRagdoll(2600, false); } catch (Exception ex) { Log("ragdoll: " + ex.Message); }
            try { if (!Function.Call<bool>("IS_PED_RAGDOLL", me)) Function.Call("SWITCH_PED_TO_RAGDOLL", me, 2000, 2600, 0, 1, 1, 0); } catch { }
        }
        Log("tased at " + wanted + " stars (" + taseN + " in this chase" + (taseN >= 2 ? ": no running from this arrest" : "") + ")");
        if (PoliceArrests && arrestUntil < 0) StartArrest(pl, me, wanted, "tased");
        else if (arrestUntil > 0) { handsAt = now + 2.8; handsGivenAt = -1; arrestUntil = Math.Max(arrestUntil, now + ArrestWindowSeconds); }
        if (PoliceArrests) HoldFire(me, "tased");
    }
    void StartArrest(Player pl, Ped me, int wanted, string why)
    {
        arrestStart = now; arrestFrom = wanted; arrestUntil = now + ArrestWindowSeconds; arrestHardStop = now + 45.0; closeSeen = false; oneHeldSaid = false; arrester = null; nextArrestTask = now + 0.5;
        try { arrestPos = me.Position; } catch { } handsGivenAt = -1;
        handsAt = why == "tased" ? now + 2.8 : now + 0.1;
        if (wanted > 1) SetWanted(pl, 1);                                  // the game arrests only at 1 star
        try { me.Weapons.Select(Weapon.Unarmed); } catch { }
        Log("arrest: " + why + " (from " + wanted + " stars)");
    }

    // test hook (<game>\vipolice_test.txt, re-read when it changes): "tase", "arrest"
    DateTime testStamp;
    int testLook;
    void TestHook(Player pl, Ped me)
    {
        if (frame % 15 != 0) return;
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(dir, "vipolice_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            foreach (string raw in File.ReadAllLines(p))
            {
                string a = raw.Trim(); if (a.Length == 0) continue; Log("test: " + a);
                if (a == "tase") Tase(pl, me, Math.Max(1, pl.WantedLevel));
                if (a == "arrest") StartArrest(pl, me, Math.Max(1, pl.WantedLevel), "test");
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
}
