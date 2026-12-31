// VI Body for GTA IV (ScriptHookDotNet) - the GTA 6 experience bundle, system 7 (gta6_bundle\PLAN_body_food.md).
// GTA 6 (research\gta6\CATALOGUE_transcripts.md 136-149): food / drink top up health and stamina FOR A WHILE, an energy
// drink = a short stamina boost; not sleeping makes him slow, long chases tire; sleeping until morning resets
// it; eating a lot over days puts weight on; the phone's health app shows sleep, fatigue, calories, weight, fat.
// Each character has his own body (Niko / Johnny / Luis: the current episode, Character Switch swaps it live).
//   FATIGUE 0..100: +2.5 an awake game hour (x2.5 while wanted, x1.5 sprinting). >= 60 TIRED: the sprint bar (VI HUD)
//     15 % shorter; >= 85 EXHAUSTED: 30 % shorter and IV's slumped walk (move_m@bum). Sleep = the game clock jumping 5+ hours (IV's save bed):
//     fatigue back to 0 after a full night (a short or dead-tired night leaves some).
//   MEALS: a $1-$25 payment and his health going up within 4 s of each other (food stands, Burger Shot / Cluckin' Bell /
//     cafe counters, vending machines): at a soda machine (bm_vend_soda1/2) a SPRUNK = sprint bar x1.5 for 60 s; at the
//     snack machine a SNACK = 1 minute of health regeneration; anything else a MEAL = 2 minutes (+1 health / 2 s), kcal
//     by price. A soda bought at full health still counts (machine within 3 m).
//   FOCUS: Gunplay owns the bar (its own level + drinks); a meal / snack / Sprunk / a night's sleep puts some back, as
//     GTA 6's thoughtful actions do (published for Gunplay as VIBody.FocusBoost / VIBody.FocusBoostAt).
//   CALORIES / WEIGHT: in = meals; out = ~1730 a game day + walking / running / swimming. Every game midnight the day's
//     balance moves the weight (7700 kcal = 1 kg, 3/4 of it fat); VI Skills Strength above 60 burns fat. 8+ kg over his
//     own weight: sprint bar 10 % shorter.
// Published (AppDomain): VIBody.fatigue / kcalToday / kcalIn / kcalOut / weight / fat / sleepQ / awakeH /
//   buffLeft / sprintMul / who / FocusBoost + FocusBoostAt (for Gunplay's Focus bar). State: scripts\VIBody.state. Test hook: <game>\vibody_test.txt (see TestHook).
using System;
using System.IO;
using System.Globalization;
using GTA;
using GTA.Native;

public class VIBody : Script
{
    class Body { public string who; public float fatigue = 15f, kcalIn, kcalOut, weight, fat, baseWeight, sleepQ = 80f, awakeMin; public int day; }
    readonly Body[] bodies = { new Body { who = "niko", weight = 80f, fat = 17f, baseWeight = 80f }, new Body { who = "johnny", weight = 95f, fat = 24f, baseWeight = 95f }, new Body { who = "luis", weight = 78f, fat = 12f, baseWeight = 78f } };
    Body b; int ep = -1;
    string dir, log, stateFile;
    int lastGameMin = -1; double now, lastRealAtMin, sleepAccAt; int sleepAcc;
    double buffUntil, drinkUntil, regenAt, toastUntil, saveAt, speedLogUntil, speedLogAt; int buffLogged = 1;
    int lastMoney = int.MinValue, lastHp = -1, moneyDrop, hpGain, buffHp0; double moneyDropAt = -1, hpUpAt = -1;
    string toast1 = "", toast2 = ""; int toastR = 245, toastG = 245, toastB = 247;
    int fatigueBand = -1; float sprintMul = 1f; Vector3 lastPos; bool lastPosOk;
    int hSoda1, hSoda2, hSnack; string gpAte = "";
    static readonly CultureInfo IC = CultureInfo.InvariantCulture;

    public VIBody()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory; log = Path.Combine(dir, "scripts\\VIBody.log"); stateFile = Path.Combine(dir, "scripts\\VIBody.state");
        try { File.Delete(log); } catch { }
        Load(); b = bodies[0];
        try { hSoda1 = Function.Call<int>("GET_HASH_KEY", "bm_vend_soda1"); hSoda2 = Function.Call<int>("GET_HASH_KEY", "bm_vend_soda2"); hSnack = Function.Call<int>("GET_HASH_KEY", "bm_vend_snak"); } catch (Exception ex) { Log("hashes: " + ex.Message); }
        OptInit(); LoadIni();
        Log("started" + (Enabled ? "" : " - switched off in the options"));
        Interval = Enabled ? 0 : 250; Tick += OnTick;
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss.fff ") + s + "\r\n"); } catch { } }
    static string F(float v) { return v.ToString("0.0", IC); }
    string Dump() { return b.who + ": fatigue " + F(b.fatigue) + ", kcal +" + b.kcalIn.ToString("0") + " -" + b.kcalOut.ToString("0") + ", " + b.weight.ToString("0.00", IC) + " kg, fat " + F(b.fat) + " %, sleep " + b.sleepQ.ToString("0") + " %, awake " + F(b.awakeMin / 60f) + " h, day " + b.day; }
    void Load()
    {
        try
        {
            if (!File.Exists(stateFile)) return;
            foreach (string l in File.ReadAllLines(stateFile))
            {
                string[] kv = l.Split('='); if (kv.Length != 2) continue; string[] k = kv[0].Split('.'); if (k.Length != 2) continue;
                float v; if (!float.TryParse(kv[1], NumberStyles.Float, IC, out v)) continue;
                foreach (Body x in bodies)
                {
                    if (x.who != k[0]) continue;
                    switch (k[1]) { case "fatigue": x.fatigue = v; break; case "kcalin": x.kcalIn = v; break; case "kcalout": x.kcalOut = v; break; case "weight": x.weight = v; break; case "fat": x.fat = v; break; case "sleepq": x.sleepQ = v; break; case "awake": x.awakeMin = v; break; case "day": x.day = (int)v; break; }
                }
            }
        }
        catch (Exception ex) { Log("state: " + ex.Message); }
    }
    void Save()
    {
        try
        {
            System.Collections.Generic.List<string> o = new System.Collections.Generic.List<string>();
            foreach (Body x in bodies)
            {
                string p = x.who + ".";
                o.Add(p + "fatigue=" + x.fatigue.ToString("0.00", IC)); o.Add(p + "kcalin=" + x.kcalIn.ToString("0", IC)); o.Add(p + "kcalout=" + x.kcalOut.ToString("0", IC));
                o.Add(p + "weight=" + x.weight.ToString("0.000", IC)); o.Add(p + "fat=" + x.fat.ToString("0.000", IC)); o.Add(p + "sleepq=" + x.sleepQ.ToString("0", IC)); o.Add(p + "awake=" + x.awakeMin.ToString("0", IC)); o.Add(p + "day=" + x.day);
            }
            File.WriteAllLines(stateFile, o.ToArray());
        }
        catch { }
    }
    // (25 Dec) eleven values were handed out anew in every frame, each a box and a lock: now only when one of them is another one (and once a second in any case)
    readonly double[] pubNow = new double[12], pubLast = new double[12]; int pubAt;
    void Publish()
    {
        try
        {
            pubNow[0] = b.kcalIn; pubNow[1] = b.kcalOut; pubNow[2] = b.weight; pubNow[3] = b.fat; pubNow[4] = b.sleepQ; pubNow[5] = b.awakeMin; pubNow[6] = Math.Max(0, Math.Max(buffUntil, drinkUntil) - now);
            pubNow[7] = sprintMul; pubNow[8] = Fatigue ? 1 : 0; pubNow[9] = b.fatigue; pubNow[10] = ep; pubNow[11] = 1;
            bool same = unchecked((uint)(Environment.TickCount - pubAt)) < 1000u; for (int i = 0; same && i < pubNow.Length; i++) same = pubNow[i] == pubLast[i];
            if (same) return; pubAt = Environment.TickCount; Array.Copy(pubNow, pubLast, pubNow.Length);
            AppDomain d = AppDomain.CurrentDomain;
            d.SetData("VIBody.who", b.who); d.SetData("VIBody.fatigue", Fatigue ? (object)(int)Math.Round(b.fatigue) : null);
            d.SetData("VIBody.kcalIn", (int)b.kcalIn); d.SetData("VIBody.kcalOut", (int)b.kcalOut); d.SetData("VIBody.kcalToday", (int)(b.kcalIn - b.kcalOut));
            d.SetData("VIBody.weight", b.weight); d.SetData("VIBody.fat", b.fat); d.SetData("VIBody.sleepQ", (int)b.sleepQ); d.SetData("VIBody.awakeH", b.awakeMin / 60f);
            d.SetData("VIBody.buffLeft", (float)Math.Max(0, Math.Max(buffUntil, drinkUntil) - now)); d.SetData("VIBody.sprintMul", sprintMul);
        }
        catch { }
    }
    int GameMin() { try { Pointer h = typeof(int), m = typeof(int); Function.Call("GET_TIME_OF_DAY", h, m); return (int)h * 60 + (int)m; } catch { return -1; } }
    int Hp(Ped me) { try { Pointer p = typeof(int); Function.Call("GET_CHAR_HEALTH", me, p); return (int)p; } catch { return -1; } }
    int MaxHp(Player pl)
    {
        int bm = 200; try { Pointer p = typeof(int); Function.Call("GET_PLAYER_MAX_HEALTH", pl, p); if ((int)p > 0) bm = (int)p; } catch { }
        try { object o = AppDomain.CurrentDomain.GetData("VISkills.health"); if (o is int) bm += (int)(60f * Math.Max(0, (int)o - 50) / 50f); } catch { }
        return bm;
    }
    bool Near(Vector3 p, int h, float r) { try { return h != 0 && Function.Call<bool>("DOES_OBJECT_OF_TYPE_EXIST_AT_COORDS", p.X, p.Y, p.Z, r, h); } catch { return false; } }
    bool NearSoda(Vector3 p) { return Near(p, hSoda1, 3f) || Near(p, hSoda2, 3f); }
    void Toast(string a, string c, int r, int g, int bl) { toast1 = a; toast2 = c; toastR = r; toastG = g; toastB = bl; toastUntil = now + 4.0; }
    // (patch_popups 2026-12-02) GTA 6's way: VI HUD's buff lines ("{buff:st_health}Health buffed") and the Fitness app's dark
    // system card; pops = title, body pairs for VI HUD's notice queue. Without VI HUD the old centred toast stays.
    void Pop6(string a, string c, int r, int g, int bl, params string[] pops)
    {
        try
        {
            AppDomain d = AppDomain.CurrentDomain; object al = d.GetData("VIHud.Alive");
            if (pops.Length >= 2 && al is int && Math.Abs(unchecked(Environment.TickCount - (int)al)) < 2000)
            {
                string q = d.GetData("VI.NoticeQ") as string ?? "";
                for (int k = 0; k + 1 < pops.Length; k += 2) q += (pops[k] + "|" + pops[k + 1]).Replace("\n", " ") + "\n";
                d.SetData("VI.NoticeQ", q); Log("pop: " + pops[0]); return;
            }
        }
        catch { }
        Toast(a, c, r, g, bl);
    }
    // (2026-12-01) GTA 6's thoughtful actions feed Gunplay's Focus bar. One publish per act; the tick makes it happen once.
    void PublishFocus(float amt)
    {
        try { AppDomain d = AppDomain.CurrentDomain; d.SetData("VIBody.FocusBoost", amt); d.SetData("VIBody.FocusBoostAt", Environment.TickCount); } catch { }
        Log("thoughtful: focus +" + F(amt * 100f) + " %");
    }

    // (opt 2026-12-03) the in-game options (VIOptions: hold V / pad Back, OPTIONS) write scripts\VIBody.ini: it is read
    // again within 2 s of a change (its write time); Enabled=0 cleans up and the script rests until Enabled=1
    string optIni; DateTime optStamp; int optAt;
    DateTime OptStampNow() { try { if (Disk.Same(optIni, optStamp)) return optStamp; return File.Exists(optIni) ? File.GetLastWriteTimeUtc(optIni) : DateTime.MinValue; } catch { return optStamp; } }
    void OptInit() { optIni = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"scripts\VIBody.ini"); optStamp = OptStampNow(); optAt = Environment.TickCount; }
    bool OptChanged()
    {
        int t = Environment.TickCount; if (unchecked(t - optAt) < 2000) return false; optAt = t;
        DateTime st = OptStampNow(); if (st == optStamp) return false; optStamp = st; return true;
    }
    bool Enabled = true, Fatigue = true, MealBuffs = true;      // (opt) Fatigue=0: never tired; MealBuffs=0: meals count calories only
    void LoadIni()
    {
        try
        {
            if (File.Exists(optIni)) foreach (string ln in File.ReadAllLines(optIni))
            {
                string[] kv = ln.Split('='); if (kv.Length != 2) continue; string k = kv[0].Trim().ToLowerInvariant(), v = kv[1].Split(';')[0].Trim().ToLowerInvariant();
                bool bv = v == "1" || v == "true" || v == "on";
                if (k == "enabled") Enabled = bv;
                if (k == "fatigue") Fatigue = bv;
                if (k == "mealbuffs") MealBuffs = bv;
            }
        }
        catch { optStamp = DateTime.MinValue; }
    }
    void OptOff(Ped me)
    {   // (opt) his own walk, no buff left, the sprint bar his own, nothing published (as without this script); the state kept
        TiredWalk(me, false);
        buffUntil = 0; drinkUntil = 0; toastUntil = 0; sprintMul = 1f; fatigueBand = -1;
        Save();
        try
        {
            AppDomain d = AppDomain.CurrentDomain;
            foreach (string k in new string[] { "who", "fatigue", "kcalIn", "kcalOut", "kcalToday", "weight", "fat", "sleepQ", "awakeH", "buffLeft", "sprintMul" }) d.SetData("VIBody." + k, null);
        }
        catch { }
    }
    void OnTick(object sender, EventArgs e)
    {
        now = Game.GameTime / 1000.0;
        Player pl = Game.LocalPlayer; Ped me = pl != null ? pl.Character : null;
        if (me == null || !me.Exists()) return;
        if (OptChanged())
        {   // (opt) back on: the clock, money and health watched afresh (time off is neither awake time nor sleep)
            bool was = Enabled, wasF = Fatigue, wasM = MealBuffs; LoadIni();
            if (was && !Enabled) { OptOff(me); Interval = 250; Log("switched off in the options"); }
            else if (!was && Enabled) { lastGameMin = -1; lastMoney = int.MinValue; lastHp = -1; lastPosOk = false; sleepAcc = 0; moneyDropAt = -1; hpUpAt = -1; fatigueBand = -1; Interval = 0; Log("switched on in the options"); }
            if (Enabled && wasM && !MealBuffs) { buffUntil = 0; drinkUntil = 0; Log("meal buffs off in the options"); }
            if (Enabled && wasF != Fatigue) { fatigueBand = -1; Log("fatigue " + (Fatigue ? "on" : "off") + " in the options"); }
        }
        if (!Enabled) return;
        // ---- whose body: the episode (Character Switch swaps it live)
        int e2 = 0; try { e2 = Function.Call<int>("GET_CURRENT_EPISODE"); } catch { }
        if (e2 < 0 || e2 > 2) e2 = 0;
        if (e2 != ep) { if (ep >= 0) Save(); ep = e2; b = bodies[ep]; fatigueBand = -1; lastMoney = int.MinValue; lastHp = -1; lastPosOk = false; Log("body: " + Dump()); }
        TestHook(me, pl);
        try { if (!me.isAlive || Function.Call<bool>("IS_PLAYER_BEING_ARRESTED", pl)) downAt = now; } catch { }
        // (w1642) a safehouse bed fades the screen out before the clock moves on; a trainer / test clock jump does not
        try { if (Function.Call<bool>("IS_SCREEN_FADED_OUT") || Function.Call<bool>("IS_SCREEN_FADING_OUT")) fadeAt = now; } catch { }
        // ---- the game clock: awake time, sleep (a jump, or a fast-forward), the day's calories
        int gm = GameMin();
        if (gm >= 0)
        {
            if (lastGameMin < 0) { lastGameMin = gm; lastRealAtMin = now; }
            int d = gm - lastGameMin; if (d < 0) d += 1440;
            if (d > 0)
            {
                double realDt = now - lastRealAtMin; lastRealAtMin = now; lastGameMin = gm;
                bool midnight = gm < d;
                if (d >= 300 && realDt < 30) { if (CanSleep(me) && JumpWasSleep()) Slept(d, "jump"); else Log("clock jumped " + d + " min - " + whyNot + ", not sleep"); }
                else if (d >= 3 && d / Math.Max(0.05, realDt) > 20) { sleepAcc += d; sleepAccAt = now; }      // the clock racing (10x+ the game's pace)
                else Awake(d, me, pl);
                if (midnight) NewDay();
            }
            if (sleepAcc > 0 && now - sleepAccAt > 4) { if (sleepAcc >= 300 && CanSleep(me)) Slept(sleepAcc, "fast-forward"); else if (sleepAcc >= 300) Log("clock raced " + sleepAcc + " min - " + whyNot + ", not sleep"); else Awake(sleepAcc, me, pl); sleepAcc = 0; }
        }
        Meals(me, pl);
        // (2026-12-01) the wheel's snack fills a little of the Focus bar (the drink gives half itself, in Gunplay)
        try { object ga = AppDomain.CurrentDomain.GetData("Gunplay.Ate"); string gs = ga as string; if (gs != null && gs != gpAte) { if (gpAte != null) { float kc = gs.StartsWith("drink") ? 140f : 260f; b.kcalIn += kc; Log("Gunplay " + gs.Split('@')[0] + ": +" + kc.ToString("0") + " kcal"); if (!gs.StartsWith("drink")) PublishFocus(0.10f); } gpAte = gs; } } catch { }
        // ---- a meal's buff: health regeneration while it lasts
        if (now < buffUntil)
        {
            if (now >= regenAt) { regenAt = now + 2.0; int hp = Hp(me), mx = MaxHp(pl); if (hp > 0 && hp < mx) { try { Function.Call("SET_CHAR_HEALTH", me, hp + 1); lastHp = hp + 1; } catch { } } }
        }
        else if (buffLogged == 0) { buffLogged = 1; Log("buff over: health " + buffHp0 + " -> " + Hp(me)); }
        // ---- fatigue: the band's card, how fast he walks, how long he sprints
        int band = !Fatigue ? 0 : b.fatigue >= 85 ? 2 : b.fatigue >= 60 ? 1 : 0;      // (opt) Fatigue=0: never tired
        if (band != fatigueBand)
        {
            if (fatigueBand >= 0 && band > fatigueBand) Pop6(band == 2 ? "EXHAUSTED" : "TIRED", band == 2 ? "Slowing down - sleep at a safehouse" : "Sleep at a safehouse", 236, 178, 84,
                "{sys:app_fitness}Fitness", band == 2 ? "You're exhausted. Sleep at a safehouse" : "You're tired. Sleep at a safehouse");
            fatigueBand = band; Log("fatigue band " + band + " (" + F(b.fatigue) + ")");
        }
        float sm = band == 2 ? 0.7f : band == 1 ? 0.85f : 1f;
        if (b.weight > b.baseWeight + 8f) sm *= 0.9f;
        if (now < drinkUntil) sm *= 1.5f;
        if (Math.Abs(sm - sprintMul) > 0.001f) { sprintMul = sm; Log("sprint bar x" + sprintMul.ToString("0.00", IC)); }
        // exhausted: IV's slumped walk (move_m@bum) instead of his own (move_player). (x41 / x42: the move-anim speed
        // multiplier does nothing on the player - 1.74 m/s walking and 7.4 sprinting either way)
        // (x44: with the slumped set his phone hold tilted ~35 deg - while iFruit's phone is out he walks his own way)
        bool phoneOut = false; try { object po = AppDomain.CurrentDomain.GetData("iFruit.Out"); phoneOut = po is bool && (bool)po; } catch { }
        TiredWalk(me, band == 2 && !phoneOut);
        if (now < speedLogUntil && now >= speedLogAt) { speedLogAt = now + 0.5; try { Log("speed " + me.Velocity.Length().ToString("0.00", IC) + " m/s"); } catch { } }
        if (speedLogUntil > 0 && now >= speedLogUntil) { speedLogUntil = 0; try { Vector3 q = me.Position; q.Z = 0f; Vector3 q0 = speedLogPos; q0.Z = 0f; Log("moved " + (q - q0).Length().ToString("0.00", IC) + " m in " + (now - speedLogT0).ToString("0.00", IC) + " s"); } catch { } }
        if (now > saveAt) { saveAt = now + 10; Save(); }
        Publish();
        Draw();
    }
    // a clock jump is sleep only off a mission (cutscene time skips), not after a death / arrest (hospital, police station)
    // and not in a vehicle
    double downAt = -100, fadeAt = -100; string whyNot = "";
    // a clock jump is sleep only if the screen went dark for it (the bed / save): set the clock in a trainer and he did not sleep
    bool JumpWasSleep() { if (now - fadeAt < 10) return true;      // (w1643: 40 s also took a clock set 10 s after a sleep; game time stops in the save menu)
    whyNot = "no fade-out (the clock was set, not slept)"; return false; }
    bool CanSleep(Ped me)
    {
        bool mission = false; try { mission = Function.Call<bool>("GET_MISSION_FLAG"); } catch { }
        bool inCar = false; try { inCar = me.isInVehicle(); } catch { }
        whyNot = mission ? "on a mission" : now - downAt < 60 ? "after a death / arrest" : inCar ? "in a vehicle" : "";
        return whyNot == "";
    }
    const string TIRED_SET = "move_m@bum";
    bool tiredWalk; Ped tiredPed; double tiredAt;
    void TiredWalk(Ped me, bool want)
    {
        if (want)
        {
            bool same = false; try { same = tiredWalk && tiredPed != null && tiredPed.Exists() && me.Equals(tiredPed); } catch { }
            if (same || now < tiredAt) return;
            tiredAt = now + 0.5;
            try
            {
                Function.Call("REQUEST_ANIMS", TIRED_SET);
                if (!Function.Call<bool>("HAVE_ANIMS_LOADED", TIRED_SET)) return;
                Function.Call("SET_ANIM_GROUP_FOR_CHAR", me, TIRED_SET); tiredWalk = true; tiredPed = me; tiredAt = now + 10.0; Log("walk: tired (" + TIRED_SET + ")");
            }
            catch (Exception ex) { tiredAt = now + 30.0; Log("tired walk: " + ex.Message); }
        }
        else if (tiredWalk)
        {
            tiredWalk = false; tiredPed = null;
            try { Function.Call("SET_ANIM_GROUP_FOR_CHAR", me, "move_player"); Log("walk: his own again"); } catch (Exception ex) { Log("own walk: " + ex.Message); }
        }
    }
    void Awake(int dMin, Ped me, Player pl)
    {
        b.awakeMin += dMin;
        bool wanted = false; try { wanted = Function.Call<bool>("IS_WANTED_LEVEL_GREATER", pl, 0); } catch { }
        bool onFoot = true, sprint = false, swim = false;
        // (1209, P4 "jogging drains my energy, only sprinting should") the sprint line was 5.0 m/s and IV's held run (the jog,
        // 5.1 m/s measured in rf6) is just over it: every jog counted as a sprint. A full sprint is 7.4 m/s (x41/x42) - the line
        // is 6.2 now, between the two; the jog tires and burns like walking
        try { onFoot = !me.isInVehicle(); sprint = onFoot && me.Velocity.Length() > 6.2f; swim = onFoot && Function.Call<bool>("IS_CHAR_SWIMMING", me); } catch { }
        float rate = 2.5f / 60f * (wanted ? 2.5f : sprint ? 1.5f : 1f);
        if (Fatigue) b.fatigue = Math.Min(100f, b.fatigue + rate * dMin);      // (opt)
        float burn = 1.2f * dMin + (swim ? 3f * dMin : 0f);
        try { if (onFoot) { Vector3 p = me.Position; if (lastPosOk) { float m = (p - lastPos).Length(); if (m < 60f * dMin) burn += m * (sprint ? 0.9f : 0.5f); } lastPos = p; lastPosOk = true; } else lastPosOk = false; } catch { }
        b.kcalOut += burn;
    }
    void Slept(int dMin, string how)
    {
        float before = b.fatigue, hours = dMin / 60f;
        b.sleepQ = Math.Max(30f, Math.Min(100f, hours / 8f * 100f - Math.Max(0f, before - 70f) * 0.5f));
        b.fatigue = b.sleepQ >= 70f ? 0f : (100f - b.sleepQ) * 0.5f;
        b.awakeMin = 0f;
        b.kcalOut += 1.0f * dMin;      // asleep: a lower burn
        PublishFocus(0.40f);
        Pop6("RESTED", "Slept " + hours.ToString("0.#", IC) + " h - sleep quality " + b.sleepQ.ToString("0") + " %", 139, 224, 154,
            "{sys:app_fitness}Fitness", "You slept " + hours.ToString("0.#", IC) + " hours. Sleep quality " + b.sleepQ.ToString("0") + "%");
        Log("slept (" + how + ") " + dMin + " game minutes: fatigue " + F(before) + " -> " + F(b.fatigue) + ", sleep quality " + b.sleepQ.ToString("0"));
        Save();
    }
    void NewDay()
    {
        float bal = b.kcalIn - b.kcalOut, kg = bal / 7700f;
        float fatKg = b.fat / 100f * b.weight + kg * 0.75f;
        b.weight = Math.Max(50f, Math.Min(140f, b.weight + kg));
        int str = 50; try { object o = AppDomain.CurrentDomain.GetData("VISkills.strength"); if (o is int) str = (int)o; } catch { }
        if (str > 60) fatKg -= 0.04f * (str - 60) / 40f;      // the gym: up to 40 g of fat a day into muscle
        b.fat = Math.Max(6f, Math.Min(45f, fatKg / b.weight * 100f));
        b.day++;
        Log("new day " + b.day + ": +" + b.kcalIn.ToString("0") + " -" + b.kcalOut.ToString("0") + " = " + bal.ToString("0") + " kcal -> " + b.weight.ToString("0.000", IC) + " kg, fat " + b.fat.ToString("0.00", IC) + " %");
        b.kcalIn = 0f; b.kcalOut = 0f; Save();
    }
    void Meals(Ped me, Player pl)
    {
        int money, hp = Hp(me);
        try { money = pl.Money; } catch { return; }
        if (hp < 0) return;
        if (lastMoney != int.MinValue && money < lastMoney && lastMoney - money <= 25) { moneyDrop = lastMoney - money; moneyDropAt = now; Log("paid $" + moneyDrop + " (health " + hp + ")"); }
        if (lastHp > 0 && hp - lastHp >= 2) { hpGain = hp - lastHp; hpUpAt = now; Log("health +" + hpGain + " (" + hp + ")"); }      // (our own regeneration is +1)
        bool fresh = moneyDropAt > 0 && now - moneyDropAt < 4.0 && now - downAt > 60;      // (the hospital's bill + full health after a death is no meal)
        if (fresh && hpUpAt > 0 && Math.Abs(hpUpAt - moneyDropAt) < 4.0) { Ate(moneyDrop, hpGain, me); moneyDropAt = -1; hpUpAt = -1; }
        else if (fresh && now - moneyDropAt > 1.5 && moneyDrop <= 5 && NearSoda(me.Position)) { Ate(moneyDrop, 0, me); moneyDropAt = -1; }      // a soda at full health
        if (moneyDropAt > 0 && now - moneyDropAt >= 4.0) { Log("payment $" + moneyDrop + " was not food"); moneyDropAt = -1; }
        if (hpUpAt > 0 && now - hpUpAt >= 4.0) hpUpAt = -1;
        lastMoney = money; lastHp = hp;
    }
    void Ate(int price, int gain, Ped me) { Ate(price, gain, me, null); }
    void Ate(int price, int gain, Ped me, string kind)
    {
        Vector3 p = me.Position;
        // a machine sells for $1-3: a dearer payment next to one is food from a stand / counter beside it
        if (kind == null) kind = price <= 3 && NearSoda(p) ? "soda" : price <= 3 && Near(p, hSnack, 3f) ? "snack" : "meal";
        if (!MealBuffs)
        {   // (opt) MealBuffs=0: the calories count, no buff
            b.kcalIn += kind == "soda" ? 140f : kind == "snack" ? 260f : Math.Max(300f, Math.Min(1400f, 200f + price * 110f));
            Log(kind + " ($" + price + ") - buffs off in the options, calories only - " + Dump()); Save(); return;
        }
        if (kind == "soda")
        {
            drinkUntil = now + 60; b.kcalIn += 140;
            Pop6("SPRUNK", "Sprint boost for a minute", 120, 205, 120, "{buff:st_stamina}Stamina buffed", "");
            PublishFocus(0.10f);
        }
        else
        {
            float kcal = kind == "snack" ? 260f : Math.Max(300f, Math.Min(1400f, 200f + price * 110f));
            b.kcalIn += kcal;
            buffUntil = now + (kind == "snack" ? 60 : 120); regenAt = now + 2.0; buffHp0 = Hp(me); buffLogged = 0;
            if (kind == "snack") Pop6("SNACK", "Health regenerating for a minute", 139, 224, 154, "{buff:st_health}Health buffed", "");
            else Pop6("WELL FED", "Health regenerating for 2 minutes", 139, 224, 154, "{buff:st_health}Health buffed", "", "{sys:app_fitness}Fitness", "A full meal is restoring your health for 2 minutes");
            PublishFocus(kind == "snack" ? 0.15f : 0.25f);
        }
        Log(kind + " ($" + price + ", health +" + gain + ") - " + Dump());
        Save();
    }
    void Draw()
    {
        if (now >= toastUntil) return;
        try { object c = AppDomain.CurrentDomain.GetData("VI.Cinema"); if (c is bool && (bool)c) return; object mo = AppDomain.CurrentDomain.GetData("VI.Menu"); if (mo is bool && (bool)mo) return; } catch { }
        float a = Math.Min(1f, (float)(toastUntil - now) / 0.5f);
        // under VI Skills' card (0.17) so the two never cover each other
        // the box fits the longer line (x40: a 0.2 box was narrower than the tired card's line; ~0.0087 a character)
        float bw = Math.Max(0.17f, Math.Max(toast1.Length * 0.0075f, toast2.Length * 0.0087f) + 0.035f);
        Rect(0.5f, 0.245f, bw, 0.062f, 12, 14, 18, (int)(215 * a));
        Txt(toast1, 0.5f, 0.218f, 0.22f, toastR, toastG, toastB, (int)(255 * a), true);
        Txt(toast2, 0.5f, 0.237f, 0.30f, 245, 245, 247, (int)(255 * a), true);
    }
    void Rect(float cx, float cy, float w, float h, int r, int g, int bl, int a) { if (a > 0) Function.Call("DRAW_RECT", cx, cy, w, h, r, g, bl, Math.Min(255, a)); }
    void Txt(string s, float x, float y, float sc, int r, int g, int bl, int a, bool centre)
    {
        if (a <= 0) return;
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", r, g, bl, Math.Min(255, a));
        Function.Call("SET_TEXT_CENTRE", centre); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0); Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y, "STRING", s);
    }
    // test hook: <game>\vibody_test.txt, read again when it changes. fatigue N | weight N | meal PRICE | soda | sleep |
    // money N | hurt N (health) | speedlog SECONDS | newday | dump
    DateTime testStamp; double testCheckAt, speedLogT0; Vector3 speedLogPos;
    void TestHook(Ped me, Player pl)
    {
        if (now < testCheckAt) return; testCheckAt = now + 0.3;
        string path = Path.Combine(dir, "vibody_test.txt");
        try
        {
            if (!Disk.There(path)) return; DateTime st = File.GetLastWriteTimeUtc(path); if (st == testStamp) return; testStamp = st;
            foreach (string l in File.ReadAllLines(path))
            {
                string[] a = l.Trim().Split(' '); if (a[0] == "") continue; float v = 0; if (a.Length > 1) float.TryParse(a[1], NumberStyles.Float, IC, out v);
                Log("test: " + l.Trim());
                switch (a[0])
                {
                    case "fatigue": b.fatigue = v; break; case "weight": b.weight = v; break;
                    case "meal": Ate((int)v, 0, me, a.Length > 2 ? a[2] : "meal"); break; case "soda": drinkUntil = now + 60; Pop6("SPRUNK", "Sprint boost for a minute", 120, 205, 120, "{buff:st_stamina}Stamina buffed", ""); break;
                    case "sleep": Slept(480, "test"); break; case "newday": NewDay(); break;
                    case "focus": PublishFocus(Math.Max(0f, Math.Min(0.5f, v))); break;      // (2026-12-01) Gunplay's bar
                    case "money": pl.Money = (int)v; lastMoney = (int)v; break;
                    case "hurt": Function.Call("SET_CHAR_HEALTH", me, (int)v); lastHp = (int)v; break;
                    case "speedlog": speedLogUntil = now + v; speedLogAt = now; speedLogT0 = now; speedLogPos = me.Position; break;
                    case "dump": Log(Dump() + ", health " + Hp(me) + "/" + MaxHp(pl) + ", money $" + pl.Money + ", tired walk " + tiredWalk + ", sprint x" + sprintMul.ToString("0.00", IC)); break;
                }
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
}
