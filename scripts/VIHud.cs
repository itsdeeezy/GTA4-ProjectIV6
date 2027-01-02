// VI HUD for GTA IV (ScriptHookDotNet script): a GTA VI style wanted system and top-right HUD.
//   - wanted stars with four states: WHITE while police see you, FLASHING once they lost sight but still chase,
//     HOLLOW when a crime was reported and nobody has seen you yet, RED once you have shaken them (search only)
//   - "what the police know" tells under the stars (camera, gun, outfit, face, plate) and the wanted box on the left
//   - police lights glowing in from the screen edge towards every siren, and an arrow ring to the nearest one
//   - the minimap tinted blue / red-blue / red by the wanted state
//   - witnesses: a crime no cop saw is only reported after a witness phoned it in (12-20 s) - stop them and nothing happens
//   - surrender: hold E near a cop who can see you
//   - stamina bar with a soft edge fade when you are nearly out of breath
// Files: scripts\VIHud.cs (+ optional VIHud.ini), update\pc\textures\vihud.wtd. Rules after Geckomacabre's "GTA VI-Inspired HUD" (GTA V).
using System;
using System.IO;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class VIHud : Script
{
    // The screen's render id. GTA IV hands render ids out as its viewports are made (the screen's is the script viewport's,
    // [0x118D804] + 0x540 in 1.2.0.59), so it is not always 8: it can differ on other setups and change when a load rebuilds
    // the viewports (Nexus 2026-11: everything drawn by the scripts invisible, or gone after a save load / an episode switch).
    static int ridPtr = -1, ridLast = -1;
    // The optional legacy text fallback runs in GTA IV CE only. An unloaded
    // viewport can become invalid during a scene transition. Use checked reads
    // of our own process and keep the previous render target when unavailable.
    [DllImport("kernel32.dll",EntryPoint="ReadProcessMemory")]
    static extern bool ReadLocal(IntPtr process,IntPtr address,out int value,UIntPtr size,out UIntPtr read);
    static bool ReadRenderWord(int address,out int value){
        UIntPtr got;
        value=0;
        return (uint)address>=65536U && ReadLocal(new IntPtr(-1),new IntPtr(address),out value,new UIntPtr(4u),out got) && got.ToUInt64()==4;
    }
    static int ScreenRid(){
        int fallback=ridLast>=0?ridLast:8;
        try {
            if(ridPtr==-1){
                ridPtr=0;
                if(IntPtr.Size!=4)return fallback;
                using(Process process=Process.GetCurrentProcess()){
                    var image=process.MainModule;
                    if(image==null || !String.Equals(image.ModuleName,"GTAIV.exe",StringComparison.OrdinalIgnoreCase) ||
                       image.ModuleMemorySize<0xD8D808)return fallback;
                    int b=image.BaseAddress.ToInt32(),code,target;
                    if(ReadRenderWord(b+0x78286E,out code) && (code&255)==0xA1 &&
                       ReadRenderWord(b+0x78286F,out target) && target==b+0xD8D804)ridPtr=target;
                }
            }
            int vp,id;
            if(ridPtr==0 || !ReadRenderWord(ridPtr,out vp) || (uint)vp<65536U || (uint)vp>0xFFFFFABC ||
                !ReadRenderWord(vp+0x540,out id) || id<0 || id>255)return fallback;
            return ridLast=id;
        } catch { ridPtr=0;return fallback; }
    }


    // ------------------------------------------------------------------ settings (scripts\VIHud.ini overrides)
    bool Enabled = true, StockHud = false, Stars = true, Tells = true, WantedBox = true, PoliceLights = false, PoliceArrow = false;
    bool RadarTint = true, Witnesses = true, Surrender = true, Stamina = true, MoneyAmmo = true, AmmoFade = true;
    float SightHold = 2.0f;                 // stars stay white this long after the last sighting
    float WitnessRange = 25f, WitnessMin = 12f, WitnessMax = 20f, WitnessChance = 0.5f;
    float GunMemory = 12f, BoxSeconds = 7f;
    bool Memory = true, HiddenEscape = true, Cctv = true;
    // GTA 6 bundle: police zones on the minimap, busted = carried cash lost, sleep clears heat, open carry warned first
    bool Zones = true, BustedCash = true, SleepClears = true, OpenCarry = true;
    float ZoneBase = 60f, ZonePerStar = 30f, HeatZoneBase = 200f, HeatZonePerStar = 30f, ZoneEscape = 6f, CarrySeconds = 6f, CarryRange = 22f;
    float EscapeBase = 10f, EscapePerStar = 5f, EscapeKnownFactor = 2f;   // seconds hidden before the police give up (x factor while they have your description)
    float MemoryBaseMinutes = 6f, MemoryMinutesPerStar = 6f;              // real minutes the police remember an escaped suspect (3 game hours + 3 per star)
    float RecogniseRange = 20f, RecogniseSeconds = 3f, RecogniseCooldown = 20f;
    float LightRange = 110f, ArrowFull = 15f, ArrowGone = 8f;
    float StaminaSeconds = 12f, StaminaRefill = 9f, StaminaDelay = 1.1f, SprintSpeed = 5.2f, WindedUntil = 0.25f, JogTop = 6.2f;
    float RadarX = 0.1078f, RadarY = 0.849f, RadarR = 0.100f;   // minimap circle: centre (screen fractions), radius (fraction of the height)
    int SurrenderKey = 0x45;                // E
    // (police stop 2026-12-03) a cop on foot who sees a gun on his body (VI Sling: a rifle / shotgun on the back, an SMG on the
    // thigh, the RPG across the back) walks up and stops him; see CopStop()
    bool CopStops = true; float StopRange = 16f, StopSeeSecs = 1.2f, StopCooldown = 240f, StopComplySecs = 9f;
    int Font = 0; float TextScale = 0.30f;

    // ------------------------------------------------------------------ state
    readonly Stopwatch sw = Stopwatch.StartNew();
    readonly Random rng = new Random();
    readonly string gameDir, logFile;
    double now, last; float dt; int frame, errs;
    float aspect = 16f / 9f;
    int txd = -1; bool texTried;
    int tStar, tStarH, tDisc, tGlow, tBeam, tVig, tBox, tLine, tArrow, tCam, tGun, tShirt, tFace, tPlate, tBolt, tPhone;
    bool hudHidden;

    // wanted
    int wanted, lastWanted; bool everSeen, seenNow; double lastSeen = -99, lastScan = -99, wantedSince = -99, starsShownUntil = -99;
    float nearestCop = 999f; bool greyed;
    int state;                               // 0 none, 1 white, 2 flashing, 3 hollow, 4 red
    int lastState;
    // tells
    bool tellOutfit, tellFace, tellCam; int plateCar; double gunTime = -99; bool tellPlateSeen;
    bool[] tellLit = new bool[5];
    int outfitSeen, outfitNow; double outfitCheck = -99; double unseenSince = -1; int peakWanted;
    // police memory of an escaped suspect
    bool memOn; int memOutfit, memCar; bool memFace; double memUntil = -99, recogMeter, recogCooldown = -99; string recogWhy = "";
    string boxLine1 = null, boxLine2 = null;
    double boxUntil = -99;
    // witness
    int pending; Ped witness; double witnessCallAt = -1, witnessStart; Blip witnessBlip; double holdOffUntil = -99; int applying;
    // (1209, Nexus: "too easy to avoid stars, even in crowded areas only one witness calls the police") the others who saw it:
    // silence the caller and the next one still near and unhurt picks up the phone (a shorter call)
    readonly List<Ped> backups = new List<Ped>();
    // surrender
    double eDown = -1, arrestedAt = -99, surrenderCooldown = -99; bool surrendering; double surrenderAt = -99; int surrenderLevel;
    // stamina
    float stamina = 1f; double lastSprint = -99; bool winded;
    // money / ammo
    int lastMoney = -1; double moneyUntil = -99; int moneyDelta; double deltaUntil = -99;
    // police lights
    struct Siren { public float ang, dist; public int id; }
    readonly List<Siren> sirens = new List<Siren>();
    float arrowAng, arrowDist = 999f; bool arrowOn;
    // test
    bool test, testSurrender; int forceState; float fakeAng = 999f, fakeDist; DateTime testStamp;

    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_Want(float r, float g, float b, float a);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_Stars(int n, int state, float top720, float alpha);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_Money(float wallet, float bank, float top720, float alpha, float delta, float deltaAlpha);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_Zone(float x, float y, float r, int kind, float alpha);
    bool HeatPatrols = true; int PatrolMax = 2; float PatrolStill = 8f;
    class Patrol { public Vehicle car; public Ped driver, mate; public double stillSince = -1; public int tries; }
    readonly List<Patrol> patrols = new List<Patrol>(); double patrolCheckAt, patrolSpawnAt; readonly Random prnd = new Random();
    void PatrolsTick(Ped me)
    {
        if (now < patrolCheckAt) return; patrolCheckAt = now + 1.0;
        bool heat = HeatPatrols && memOn && wanted <= 0 && pending <= 0 && heatR > 0f && !gMission;
        for (int i = patrols.Count - 1; i >= 0; i--)
        {
            Patrol p = patrols[i]; string why = null;
            try
            {
                if (!heat) why = "heat over";
                else if (p.car == null || !p.car.Exists() || !p.car.isDriveable) why = "car gone";
                else if (p.driver == null || !p.driver.Exists() || !p.driver.isAlive || !p.driver.isInVehicle(p.car)) why = "driver out";
                else if ((p.car.Position - me.Position).Length() > heatR + 250f) why = "far off";
                else if (p.car.Speed < 1f) { if (p.stillSince < 0) p.stillSince = now; else if (now - p.stillSince > PatrolStill) { p.stillSince = -1; if (++p.tries > 3) why = "stuck"; else Function.Call("TASK_CAR_DRIVE_WANDER", p.driver, p.car, 10f, 1); } }
                else p.stillSince = -1;
            }
            catch { why = "error"; }
            if (why != null) { RetirePatrol(p); patrols.RemoveAt(i); Log("heat patrol let go (" + why + ")"); }
        }
        if (!heat || now < patrolSpawnAt) return;
        int want = Math.Min(PatrolMax, peakWanted >= 3 ? 2 : 1);
        if (patrols.Count >= want) return;
        patrolSpawnAt = now + 25.0;
        try
        {
            // on a road 90-170 m from him, inside the zone, behind the camera
            Vector3 mp = me.Position, fwd = Vector3.Zero; try { fwd = Game.CurrentCamera.Direction; } catch { }
            for (int t = 0; t < 6; t++)
            {
                double a = prnd.NextDouble() * Math.PI * 2; float d = 90f + (float)prnd.NextDouble() * 80f;
                Vector3 q = mp + new Vector3((float)Math.Cos(a) * d, (float)Math.Sin(a) * d, 0f);
                if (Vector3.Dot(Vector3.Normalize(q - mp), fwd) > 0.2f) continue;
                if ((q - heatC).Length() > heatR) continue;
                GTA.Native.Pointer nx = typeof(float), ny = typeof(float), nz = typeof(float);
                if (!Function.Call<bool>("GET_CLOSEST_CAR_NODE", q.X, q.Y, q.Z, nx, ny, nz)) continue;
                Vector3 at = new Vector3((float)nx, (float)ny, (float)nz);
                Model pm = new Model("POLICE"), cm = new Model("M_Y_COP");
                Function.Call("REQUEST_MODEL", pm.Hash); Function.Call("REQUEST_MODEL", cm.Hash);
                if (!Function.Call<bool>("HAS_MODEL_LOADED", pm.Hash) || !Function.Call<bool>("HAS_MODEL_LOADED", cm.Hash)) { patrolSpawnAt = now + 1.0; return; }
                Patrol p = new Patrol(); p.car = World.CreateVehicle(pm, at); if (p.car == null || !p.car.Exists()) return;
                p.driver = p.car.CreatePedOnSeat(VehicleSeat.Driver, cm); p.mate = p.car.CreatePedOnSeat(VehicleSeat.RightFront, cm);
                if (p.driver == null || !p.driver.Exists()) { RetirePatrol(p); return; }
                Function.Call("TASK_CAR_DRIVE_WANDER", p.driver, p.car, 10f, 1);
                patrols.Add(p); Log("heat patrol out (" + (at - mp).Length().ToString("0") + " m away, " + patrols.Count + "/" + want + ")");
                return;
            }
        }
        catch (Exception ex) { Log("heat patrol: " + ex.Message); }
    }
    void RetirePatrol(Patrol p)
    {
        foreach (Ped x in new Ped[] { p.driver, p.mate }) { try { if (x != null && x.Exists()) x.NoLongerNeeded(); } catch { } }
        try { if (p.car != null && p.car.Exists()) p.car.NoLongerNeeded(); } catch { }
    }
    // (patch_popups 2026-12-02) three kinds, as GTA 6 draws them (measured on its 1080p frames):
    //   0 message - the light card with the sender's head / app letter (patch_notices8)
    //   1 system  - "{sys:<atlas icon>}Title|body": the dark translucent card, 62 px app icon, bold title over a regular
    //               two-line body (GTA 6's "Fitness / Protein reduced your recovery time", "Focus Leveled Up / Max focus increased")
    //   2 buff    - "{buff:<atlas icon>}Health buffed": a right-edge line, outlined white text + a 30 px ring icon,
    //               rows 40 px apart from y 429 (GTA 6's "Health buffed" / "Stamina buffed")
    //   3 ring    - "{ring:<glyph>:<r>,<g>,<b>:<from>:<to>}Title|value" (2026-12-09): GTA 6's progress toast ("Strength
    //               Workout / +11%"): the progress is a ring round the glyph, the gain fills in white (fractions 0..1)
    class Notice { public string title, text, av, icon; public int kind; public double at, dur = 6.0; public float y = -1f, f0, f1; public int cr = 255, cg = 255, cb = 255; }
    readonly List<Notice> notices = new List<Notice>(); readonly List<Notice> buffs = new List<Notice>(); int noticeSeen;
    void NoticeAdd(string title, string text)
    {
        Notice n = new Notice(); n.title = title; n.text = text; n.at = now;
        if (title.StartsWith("{av:")) { int e = title.IndexOf('}'); if (e > 4) { n.av = title.Substring(4, e - 4); n.title = title.Substring(e + 1); n.dur = 8.0; } }      // (patch_notices8: a person's text)
        else if (title.StartsWith("{sys:")) { int e = title.IndexOf('}'); if (e > 5) { n.icon = title.Substring(5, e - 5); n.title = title.Substring(e + 1); n.kind = 1; n.dur = 5.5; } }
        else if (title.StartsWith("{ring:"))
        {
            int e = title.IndexOf('}'); if (e <= 6) return;
            string[] p = title.Substring(6, e - 6).Split(':'); n.title = title.Substring(e + 1); n.kind = 3; n.dur = 4.5;
            n.icon = p[0];
            if (p.Length > 1) { string[] c = p[1].Split(','); if (c.Length == 3) { int.TryParse(c[0], out n.cr); int.TryParse(c[1], out n.cg); int.TryParse(c[2], out n.cb); } }
            if (p.Length > 2) float.TryParse(p[2], NumberStyles.Float, CultureInfo.InvariantCulture, out n.f0);
            if (p.Length > 3) float.TryParse(p[3], NumberStyles.Float, CultureInfo.InvariantCulture, out n.f1); else n.f1 = n.f0;
        }
        else if (title.StartsWith("{buff:"))
        {
            int e = title.IndexOf('}'); if (e <= 6) return;
            n.icon = title.Substring(6, e - 6); n.title = title.Substring(e + 1); n.kind = 2; n.dur = 4.0;
            foreach (Notice o in buffs) if (o.title == n.title) { o.dur = (now - o.at) + 4.0; Log("buff again: " + n.title); return; }      // the same buff again: it stays up
            buffs.Add(n); while (buffs.Count > 4) buffs.RemoveAt(0);
            Log("buff: " + n.title); return;
        }
        // Retire superseded captions without swallowing a phone message or another payment.
        if(title=="ROBBERY"){
            string obsolete=text=="Bag retrieved"?"Bag stowed in this car":text=="Bag stowed in this car"?"Bag retrieved":"";
            string collected=text.StartsWith("+ $")?text.Substring(2).Split(' ')[0]+" on the counter":"";
            for(int i=notices.Count-1;i>=0;i--){
                Notice old=notices[i];if(old.title!="ROBBERY" || old.text==null)continue;
                if((obsolete!="" && old.text==obsolete) || (collected!="" && old.text.StartsWith(collected)))notices.RemoveAt(i);
            }
        }
        notices.Add(n);
        while (notices.Count > 3) notices.RemoveAt(0);
        Log("notice: " + title + "|" + text);
    }
    double lastPollAt=-1;
    bool pauseCards;
    void NoticePoll()
    {
        try
        {
            // A text can arrive while trading. Pause its visible lifetime along with
            // the rest of the normal card stack. A lost peer releases us automatically.
            object panel=AppDomain.CurrentDomain.GetData("VI.DealerPanel");
            pauseCards=panel is int && unchecked((uint)(Environment.TickCount-(int)panel))<350u;
            object results=AppDomain.CurrentDomain.GetData("VI.RaceResults");
            if(results is int && unchecked((uint)(Environment.TickCount-(int)results))<350u)pauseCards=true;
            if(pauseCards && lastPollAt>=0 && now>lastPollAt)
                foreach(Notice n in notices)n.at+=now-lastPollAt;
            lastPollAt=now;
            AppDomain.CurrentDomain.SetData("VIHud.Alive", Environment.TickCount);
            object at = AppDomain.CurrentDomain.GetData("VI.NoticeAt"), tx = AppDomain.CurrentDomain.GetData("VI.Notice");
            if (at is int && (int)at != noticeSeen && tx is string)
            {
                noticeSeen = (int)at; string[] p = ((string)tx).Split(new char[] { '|' }, 2);
                NoticeAdd(p[0], p.Length > 1 ? p[1] : "");
            }
            string q = AppDomain.CurrentDomain.GetData("VI.NoticeQ") as string;      // (the queue: any number a frame)
            if (!string.IsNullOrEmpty(q))
            {
                AppDomain.CurrentDomain.SetData("VI.NoticeQ", null);
                foreach (string l in q.Split('\n')) { if (l.Length == 0) continue; string[] p = l.Split(new char[] { '|' }, 2); NoticeAdd(p[0], p.Length > 1 ? p[1] : ""); }
            }
        }
        catch { }
        for (int i = notices.Count - 1; i >= 0; i--) if (now - notices[i].at > notices[i].dur) notices.RemoveAt(i);
        for (int i = buffs.Count - 1; i >= 0; i--) if (now - buffs[i].at > buffs[i].dur) buffs.RemoveAt(i);
        // (patch_popups) other scripts' help prompts ("VI.HelpQ" lines "seconds|key|text"): GTA 6's top-left help box (VI
        // Minimap's H column) instead of the game's plain subtitle text. The same text again only extends it, so a script
        // may post every frame (a prompt that stays while you aim at someone) or once (a hint for a few seconds).
        try
        {
            string hq = AppDomain.CurrentDomain.GetData("VI.HelpQ") as string;
            if (!string.IsNullOrEmpty(hq))
            {
                AppDomain.CurrentDomain.SetData("VI.HelpQ", null);
                foreach (string l in hq.Split('\n'))
                {
                    string[] p = l.Split(new char[] { '|' }, 3); if (p.Length < 3 || p[2].Length == 0) continue;
                    double secs; if (!double.TryParse(p[0], NumberStyles.Float, CultureInfo.InvariantCulture, out secs)) secs = 3.0;
                    HelpMsg hm = null; foreach (HelpMsg o in helpMsgs) if (o.text == p[2] && o.key == p[1]) hm = o;
                    if (hm == null) { hm = new HelpMsg(); hm.key = p[1]; hm.text = p[2]; helpMsgs.Add(hm); if (secs > 0.5) Log("help: " + p[1] + " " + p[2]); while (helpMsgs.Count > 4) helpMsgs.RemoveAt(0); }
                    hm.until = Math.Max(hm.until, now + Math.Max(0.1, Math.Min(15.0, secs)));
                }
            }
        }
        catch { }
        for (int i = helpMsgs.Count - 1; i >= 0; i--) if (now > helpMsgs[i].until) helpMsgs.RemoveAt(i);
    }
    // (1209b, w1626: the robbery's "DESTROY THE FOOTAGE" sat under a tutorial's help box) GTA IV's own help box is at the top left
    // too - (95, 55) .. (525, 55 + lines) at 1080p. While it shows, the other scripts' prompts start under it (1280 x 720 units):
    // its height from GET_HELP_MESSAGE_BOX_SIZE when the game has it, else room for its tallest (5 lines, bottom 152).
    int ghbState; double ghbLogAt;
    float GameHelpBottom()
    {
        bool on = false; try { on = Function.Call<bool>("IS_HELP_MESSAGE_BEING_DISPLAYED"); } catch { }
        if (!on) return 0f;
        float bottom = 160f;
        if (ghbState >= 0)
        {
            try
            {
                GTA.Native.Pointer pw = typeof(float), ph = typeof(float);
                Function.Call("GET_HELP_MESSAGE_BOX_SIZE", pw, ph); float w = pw, h = ph;
                if (h > 0.01f && h < 0.6f) { bottom = (55f / 1080f + h) * 720f + 8f; if (ghbState == 0) { ghbState = 1; Log("game help box: " + w.ToString("0.000", CultureInfo.InvariantCulture) + " x " + h.ToString("0.000", CultureInfo.InvariantCulture) + " - prompts from y " + bottom.ToString("0") + " (of 720)"); } }
                else if (ghbState == 0 && Environment.TickCount - ghbLogAt > 30000) { ghbLogAt = Environment.TickCount; Log("game help box: size " + w + " x " + h + " - not usable, prompts from y 160"); }
            }
            catch (Exception ex) { ghbState = -1; Log("game help box: no GET_HELP_MESSAGE_BOX_SIZE (" + ex.GetType().Name + ") - prompts from y 160 while it shows"); }
        }
        return bottom;
    }
    class HelpMsg { public string key, text; public double until; }
    readonly List<HelpMsg> helpMsgs = new List<HelpMsg>();
    static int[] NoticeColor(string t)
    {   // the round avatar's colour by the app
        string u = t.ToUpperInvariant();
        if (u.Contains("WAINK")) return new int[] { 150, 90, 230 };
        if (u.Contains("SPRAY") || u.Contains("CHOP") || u.Contains("EXPORT")) return new int[] { 232, 118, 34 };
        if (u.Contains("MESSAGE")) return new int[] { 52, 199, 89 };
        if (u.Contains("BANK") || u.Contains("BUCKME")) return new int[] { 128, 86, 230 };
        if (u.Contains("SCOOTER") || u.Contains("RYDE")) return new int[] { 52, 196, 170 };
        if (u.Contains("GARAGE") || u.Contains("TRUNK")) return new int[] { 70, 130, 220 };
        if (u.Contains("FOOD")) return new int[] { 230, 160, 40 };
        return new int[] { 92, 98, 112 };
    }
    static float NoticeW(string t)
    {   // (patch_notices7) the line's width in "letter units" (Inter Regular; ~11.3 px each at the card's size)
        float w = 0f;
        foreach (char ch in t)
        {
            if (ch == ' ') w += 0.55f;
            else if ("il.,:;!'|j".IndexOf(ch) >= 0) w += 0.5f;
            else if ("ftrI()-".IndexOf(ch) >= 0) w += 0.65f;
            else if ("mwMW".IndexOf(ch) >= 0) w += 1.55f;
            else if (char.IsUpper(ch)) w += 1.25f;
            else if (char.IsDigit(ch)) w += 1.1f;
            else w += 1f;
        }
        return w;
    }
    static List<string> NoticeLines(string t) { return NoticeLines(t, 29.5f); }
    static List<string> NoticeLines(string t, float MAXW)
    {   // GTA 6: the card's width a line, four lines at most ("..." after)
        List<string> l = new List<string>(); string line = "";
        if (string.IsNullOrEmpty(t)) return l;
        foreach (string w in t.Split(' '))
        {
            string tryL = line.Length > 0 ? line + " " + w : w;
            if (line.Length > 0 && NoticeW(tryL) > MAXW) { l.Add(line); line = w; } else line = tryL;
        }
        if (line.Length > 0) l.Add(line);
        if (l.Count > 4) { l = l.GetRange(0, 4); string z = l[3]; while (z.Length > 1 && NoticeW(z + "...") > MAXW) z = z.Substring(0, z.Length - 1); l[3] = z.TrimEnd() + "..."; }
        return l;
    }
    // The dealer owns the receipt. Only replace a wallet popup when the
    // balance actually moved by the exact value of the announced sale(s).
    bool counterExpected,counterGain,previousCounter;
    void CounterCredit(int amount){
        if(!Enabled || !miniMap || amount<=0)return;
        ExpectSale(amount);counterExpected=true;
    }
    long expectedSales,latestSale;
    double salesDue;
    long recentGain,earlierGain;
    double recentAt=-99,earlierAt=-99;
    void ResetSales(){
        counterExpected=counterGain=previousCounter=false;
        payments.Clear();expectedSales=latestSale=recentGain=earlierGain=0;
        salesDue=recentAt=earlierAt=-99;
    }
    void ExpectSale(int amount){
        counterExpected=false;
        if(now>salesDue)expectedSales=0;
        latestSale=amount;expectedSales+=amount;salesDue=now+.8;
    }
    void ObserveChange(long dlt){
        bool dealer=now<=salesDue && dlt>0 && dlt==expectedSales;
        expectedSales=0;
        moneyUntil=now+3.5;
        if(dealer){
            long prior=dlt-latestSale;
            if(now-recentAt<3.4)prior+=recentGain;
            if(now-earlierAt<3.4)prior+=earlierGain;
            bool merged=dlt>latestSale || (earlierGain>0 && now-earlierAt<3.4);
            earlierAt=merged?now:recentAt;
            previousCounter=counterGain;
            counterGain=counterExpected;counterExpected=false;
            earlierGain=prior;recentGain=latestSale;recentAt=now+(counterGain ? .42 : 0);
            deltaUntil=-99;moneyDelta=0;
            return;
        }
        // A different wallet event always gets the normal, single HUD slot.
        recentGain=earlierGain=0;
        long combined=now<deltaUntil && Math.Sign(dlt)==Math.Sign(moneyDelta)?dlt+moneyDelta:dlt;
        moneyDelta=(int)Math.Max(-2147483647L,Math.Min(2147483647L,combined));
        deltaUntil=now+3.4;
    }
    bool GainRow(long amount,double at,float y,bool wallet=false){
        double t=now-at;
        if(amount<=0||t<0||t>=3.4)return false;
        float a=(float)Math.Min(1,Math.Min((t+.025)/.13,(3.4-t)/.32));
        string line="+ $"+amount.ToString("N0",CultureInfo.InvariantCulture);
        // The native R convention is relative to the right safe edge at x1258.
        for(int k=0;k<5;k++){
            bool white=k==4;
            float x=k==0?29.4f:k==1?28:28.7f;
            float v=k==2?y-.7f:k==3?y+.7f:y;
            hudUi.Append("T R").Append(Nf(x)).Append(' ').Append(Nf(v)).Append(" 12 ").Append(white?"255 255 255 ":"10 9 15 ").Append(Nf(white?a:a*.84f)).Append(" 22|").Append(line).Append('\n');
        }
        hudUi.Append("S R10.7 ").Append(Nf(y)).Append(" 21 22 22 30 ").Append(Nf(a*.89f)).Append("|disc\n");
        if(wallet)hudUi.Append("S R10.7 ").Append(Nf(y)).Append(" 13.2 138 223 152 ").Append(Nf(a)).Append("|wallet\n");
        else hudUi.Append("T R10.7 ").Append(Nf(y)).Append(" 10.6 119 231 199 ").Append(Nf(a)).Append(" 1|$\n");
        return true;
    }
    bool DrawDealerGains(){
        bool top=GainRow(recentGain,recentAt,285.33f,counterGain);
        bool second=GainRow(earlierGain,earlierAt,top?312:285.33f,previousCounter);
        return top || second;
    }

    // BEGIN PAYMENT CARDS
    // One post-trade receipt at a time. Wallet credits and the gain feed
    // have already happened. Keep at most three cards after a long exchange.
    sealed class PaymentCard {
        public string shop,item;
        public int count;
        public long value;
    }
    readonly List<PaymentCard> payments=new List<PaymentCard>(3);
    double paymentTime;
    bool paymentShown;
    void QueuePayment(string shop,string item,int paid){
        if(!Enabled || !miniMap || paid<=0 || String.IsNullOrEmpty(shop) || String.IsNullOrEmpty(item))return;
        ExpectSale(paid);
        if(payments.Count==3){
            var tail=payments[2];
            if(tail.shop!=shop)tail.shop="Dealers";
            tail.count++;tail.value+=paid;
        }else{
            if(payments.Count==0)paymentTime=-.18;
            payments.Add(new PaymentCard{shop=shop,item=item,count=1,value=paid});
        }
    }
    void PayBox(float x,float y,float w,float h,string rgb,float alpha,float r){
        float scale=aspect>.8f && aspect<6f?16f/(9f*aspect):1;
        hudUi.Append("P R").Append(Nf(1258-x)).Append(' ').Append(Nf(y)).Append(' ').Append(Nf(w*scale)).Append(' ').Append(Nf(h)).Append(' ').Append(rgb).Append(' ').Append(Nf(alpha)).Append(' ').Append(Nf(r)).Append('\n');
    }
    void PayText(float x,float y,float size,string rgb,float alpha,int align,string text){
        hudUi.Append("T R").Append(Nf(1258-x)).Append(' ').Append(Nf(y)).Append(' ').Append(Nf(size)).Append(' ').Append(rgb).Append(' ').Append(Nf(alpha)).Append(' ').Append(align).Append('|').Append(text).Append('\n');
    }
    float PaymentSlot(float floor){
        paymentShown=false;
        if(payments.Count==0 || menuOpen || scopeHud || floor<380 ||
           true.Equals(AppDomain.CurrentDomain.GetData("VI.RaceActive")))return floor;
        paymentTime+=Math.Max(0,Math.Min(.1,dt));
        if(paymentTime>=4){
            payments.RemoveAt(0);paymentTime=-.4;
            return floor;
        }
        if(paymentTime<=0)return floor;
        var p=payments[0];
        float a=(float)Math.Min(1,Math.Min(paymentTime/.16,(4-paymentTime)/.25));
        float x=996+12*(float)Math.Pow(Math.Max(0,1-paymentTime/.18),2);
        float y=Math.Min(floor,696)-54;
        PayBox(x,y+1.2f,260,54,"6 6 11",a*.25f,10);
        PayBox(x,y,260,54,"22 22 30",a*.86f,10);
        // Match the initials on the offer rail. No portrait assets required.
        int space=p.shop.LastIndexOf(' ');
        string letters=(p.shop.Substring(0,1)+(space>0 && space+1<p.shop.Length?p.shop.Substring(space+1,1):"")).ToUpperInvariant();
        PayBox(x+6,y+6,42,42,"232 116 158",a,21);
        PayText(x+27,y+27,letters.Length>1?13:16,"25 18 29",a,11,letters);
        if(paymentTime>.12){
            float m=a*(float)Math.Min(1,(paymentTime-.12)/.1);
            PayBox(x+34,y+32,19,19,"22 22 30",m,9.5f);
            PayBox(x+35.5f,y+33.5f,16,16,"119 231 199",m,8);
            PayText(x+43.5f,y+41.5f,8.4f,"18 40 40",m,1,"$");
        }
        PayText(x+60,y+17,10,"251 251 253",a,0,p.shop);
        PayText(x+60,y+37,10,"239 239 243",a,20,"Paid $"+p.value.ToString("N0",CultureInfo.InvariantCulture));
        PayText(x+248,y+17,8.5f,"201 198 211",a,22,p.count==1?p.item:p.count+" sales");
        paymentShown=true;
        return y-8;
    }
    // END PAYMENT CARDS
    bool staffPrompt;
    void DrawNotices()
    {
        // units: 1280 x 720 (px / 1.5). The stack's floor: GTA 6's 1052 px, or above iFruit's bottom-right card
        float floor = 1052f / 1.5f;
        try { int[] fl = AppDomain.CurrentDomain.GetData("VI.NoticeFloor") as int[]; if (fl != null && fl.Length > 1 && Math.Abs(unchecked(Environment.TickCount - fl[0])) < 400) floor = Math.Min(floor, (fl[1] - 14f) / 1.5f); } catch { }
        object staff=AppDomain.CurrentDomain.GetData("VI.StaffPrompt");
        staffPrompt=staff is int && unchecked((uint)(Environment.TickCount-(int)staff))<350u;
        if(staffPrompt)floor=Math.Min(floor,619);
        float y = PaymentSlot(floor);
        for (int i = notices.Count - 1; i >= 0; i--)
        {
            Notice n = notices[i];
            double t = now - n.at; float a = (float)Math.Max(0.0, Math.Min(1.0, Math.Min(t / 0.25, (n.dur - t) / 0.4))); if (a <= 0.01f) continue;
            if (n.kind == 1) { y = DrawSysCard(n, t, a, y); continue; }
            if (n.kind == 3) { y = DrawRingCard(n, t, a, y); continue; }
            List<string> ls = NoticeLines(n.text);
            float h = (72f + 29f * Math.Max(0, ls.Count - 1) + 27f) / 1.5f, w = 384f / 1.5f;
            float slide = (float)Math.Max(0.0, 1.0 - t / 0.25); slide = slide * slide * 26f;
            float top = y - h; if (n.y < 0f || ((paymentShown || staffPrompt) && n.y>top)) n.y = top; n.y += (top - n.y) * 0.25f;      // (older cards glide up when a new one comes)
            float x = 1883f / 1.5f - w + slide, cy = n.y;
            int[] c = NoticeColor(n.title);
            hudUi.Append("P ").Append(Nf(x)).Append(' ').Append(Nf(cy)).Append(' ').Append(Nf(w)).Append(' ').Append(Nf(h)).Append(" 220 222 226 ").Append(Nf(0.9f * a)).Append(" 8\n");
            if (n.av != null)      // (patch_notices8) the sender's head (38 of the atlas rect's 42 px are the picture)
                hudUi.Append("S ").Append(Nf(x + 32f / 1.5f)).Append(' ').Append(Nf(cy + 32f / 1.5f)).Append(' ').Append(Nf(40f / 1.5f / 0.905f * 0.94f)).Append(" 255 255 255 ").Append(Nf(a)).Append('|').Append(n.av).Append('\n');
            else
            {
                hudUi.Append("P ").Append(Nf(x + 16f / 1.5f)).Append(' ').Append(Nf(cy + 16f / 1.5f)).Append(' ').Append(Nf(32f / 1.5f)).Append(' ').Append(Nf(32f / 1.5f)).Append(' ').Append(c[0]).Append(' ').Append(c[1]).Append(' ').Append(c[2]).Append(' ').Append(Nf(a)).Append(' ').Append(Nf(16f / 1.5f)).Append('\n');
                hudUi.Append("T ").Append(Nf(x + 32f / 1.5f)).Append(' ').Append(Nf(cy + 32f / 1.5f)).Append(" 9 255 255 255 ").Append(Nf(a)).Append(" 11|").Append(n.title.Length > 0 ? n.title.Substring(0, 1).ToUpperInvariant() : "!").Append('\n');
            }
            hudUi.Append("T ").Append(Nf(x + 62f / 1.5f)).Append(' ').Append(Nf(cy + 32f / 1.5f)).Append(" 10 20 20 22 ").Append(Nf(a)).Append(" 0|").Append(n.title).Append('\n');
            for (int k = 0; k < ls.Count; k++)
                hudUi.Append("T ").Append(Nf(x + 17f / 1.5f)).Append(' ').Append(Nf(cy + (72f + 29f * k) / 1.5f)).Append(" 9.7 38 38 42 ").Append(Nf(a)).Append(" 20|").Append(ls[k]).Append('\n');
            y = top - 12f / 1.5f;
        }
    }
    // (patch_popups) GTA 6's system card, measured on its Fitness card (1080p): x 1484..1884, 105 px tall with two body
    // lines (75 with one); app icon 62 px, centre 49 px in, mid-height; title (bold, cap 15 px) at x +98, cap centre +22;
    // body (regular, cap 15 px) from +52, 30 px a line, wrapped to 280 px; dark warm-grey glass ~50 %, corners 12 px.
    float DrawSysCard(Notice n, double t, float a, float y)
    {
        List<string> ls = NoticeLines(n.text, 24.6f); if (ls.Count > 3) ls = ls.GetRange(0, 3);
        float h = (ls.Count == 0 ? 62f : 52f + 30f * (ls.Count - 1) + 23f) / 1.5f, w = 400f / 1.5f;
        float slide = (float)Math.Max(0.0, 1.0 - t / 0.25); slide = slide * slide * 26f;
        float top = y - h; if (n.y < 0f || ((paymentShown || staffPrompt) && n.y>top)) n.y = top; n.y += (top - n.y) * 0.25f;
        float x = 1884f / 1.5f - w + slide, cy = n.y;
        hudUi.Append("P ").Append(Nf(x)).Append(' ').Append(Nf(cy)).Append(' ').Append(Nf(w)).Append(' ').Append(Nf(h)).Append(" 30 30 36 ").Append(Nf(0.56f * a)).Append(' ').Append(Nf(12f / 1.5f)).Append('\n');
        if (!string.IsNullOrEmpty(n.icon))      // the atlas icons fill ~97 % of their cell: 62 px disc = size 40 units
            hudUi.Append("S ").Append(Nf(x + 49f / 1.5f)).Append(' ').Append(Nf(cy + h * 0.5f)).Append(" 40 255 255 255 ").Append(Nf(a)).Append('|').Append(n.icon).Append('\n');
        float tx = x + 98f / 1.5f;
        // the title twice, half a pixel apart: GTA 6's title is a heavier weight than our bold face (measured side by side)
        float tyy = ls.Count == 0 ? cy + h * 0.5f : cy + 22f / 1.5f;
        for (int k = 0; k < 2; k++) hudUi.Append("T ").Append(Nf(tx + k * 0.33f)).Append(' ').Append(Nf(tyy)).Append(" 10 232 232 234 ").Append(Nf(a)).Append(" 0|").Append(n.title).Append('\n');
        for (int k = 0; k < ls.Count; k++)
            hudUi.Append("T ").Append(Nf(tx)).Append(' ').Append(Nf(cy + (52f + 30f * k) / 1.5f)).Append(" 10 244 244 246 ").Append(Nf(a)).Append(" 20|").Append(ls[k]).Append('\n');
        return top - 12f / 1.5f;
    }
    // (2026-12-09) GTA 6's progress toast, measured on its "Strength Workout / +11%" card (walkthrough p1 2:03:40, 1080p):
    // x 1493..1883, 86 px tall, the same glass as the system card; a 68 px ring (4 px wide) centred 43 px in, mid-height -
    // the progress in the stat's colour, the new part filling in white after the card has slid in - and the glyph inside
    // (~22 px); bold title (cap 15 px) at x +89, cap centre +28; the value (regular) under it at +59. ~4 s on screen.
    float DrawRingCard(Notice n, double t, float a, float y)
    {
        float h = 86f / 1.5f, w = 400f / 1.5f;      // (w1642) as wide as the system card, the ring and text on its columns: one neat stack
        float slide = (float)Math.Max(0.0, 1.0 - t / 0.25); slide = slide * slide * 26f;
        float top = y - h; if (n.y < 0f || ((paymentShown || staffPrompt) && n.y>top)) n.y = top; n.y += (top - n.y) * 0.25f;
        float x = 1884f / 1.5f - w + slide, cy = n.y, rcx = x + 49f / 1.5f, rcy = cy + h * 0.5f, R = 32f / 1.5f, th = 4f / 1.5f;
        hudUi.Append("P ").Append(Nf(x)).Append(' ').Append(Nf(cy)).Append(' ').Append(Nf(w)).Append(' ').Append(Nf(h)).Append(" 30 30 36 ").Append(Nf(0.56f * a)).Append(' ').Append(Nf(12f / 1.5f)).Append('\n');
        RingArc(rcx, rcy, R, th, 0f, 1f, 255, 255, 255, 0.16f * a);                                  // the track
        float f0 = Math.Max(0f, Math.Min(1f, n.f0)), f1 = Math.Max(0f, Math.Min(1f, n.f1));
        float k = (float)Math.Max(0.0, Math.Min(1.0, (t - 0.3) / 0.8)); k = 1f - (1f - k) * (1f - k);  // eased, after the slide
        if (f1 >= f0) { RingArc(rcx, rcy, R, th, 0f, f0, n.cr, n.cg, n.cb, a); RingArc(rcx, rcy, R, th, f0, f0 + (f1 - f0) * k, 255, 255, 255, a); }
        else { RingArc(rcx, rcy, R, th, 0f, f1, n.cr, n.cg, n.cb, a); RingArc(rcx, rcy, R, th, f1 + (f0 - f1) * k, f0, 255, 255, 255, a * (1f - k)); }   // a drop drains away
        if (!string.IsNullOrEmpty(n.icon))
        {   // a criminal profile face (sg_cp_*) keeps its own colours and fills the ring; a stat glyph takes the stat's colour
            bool face = n.icon.StartsWith("sg_cp_");
            hudUi.Append("S ").Append(Nf(rcx)).Append(' ').Append(Nf(rcy)).Append(face ? " 40 255 255 255 " : (" 34 " + n.cr + " " + n.cg + " " + n.cb + " ")).Append(Nf(a)).Append('|').Append(n.icon).Append('\n');
        }
        float tx = x + 98f / 1.5f;
        for (int q = 0; q < 2; q++) hudUi.Append("T ").Append(Nf(tx + q * 0.33f)).Append(' ').Append(Nf(cy + 28f / 1.5f)).Append(" 10 232 232 234 ").Append(Nf(a)).Append(" 0|").Append(n.title).Append('\n');
        if (!string.IsNullOrEmpty(n.text))
            hudUi.Append("T ").Append(Nf(tx)).Append(' ').Append(Nf(cy + 59f / 1.5f)).Append(" 10 244 244 246 ").Append(Nf(a)).Append(" 20|").Append(n.text).Append('\n');
        return top - 12f / 1.5f;
    }
    void RingArc(float cx, float cy, float r, float th, float fa, float fb, int cr, int cg, int cb, float a)
    {   // the A op: degrees clockwise from 12 o'clock
        if (fb - fa < 0.002f || a <= 0.01f) return;
        hudUi.Append("A ").Append(Nf(cx)).Append(' ').Append(Nf(cy)).Append(' ').Append(Nf(r)).Append(' ').Append(Nf(th)).Append(' ').Append(Nf(fa * 360f)).Append(' ').Append(Nf(Math.Min(359.9f, fb * 360f)))
             .Append(' ').Append(cr).Append(' ').Append(cg).Append(' ').Append(cb).Append(' ').Append(Nf(a)).Append('\n');
    }
    // (patch_popups) GTA 6's buff lines: right-aligned white text with a dark outline (the N op), the ring icon at x 1871,
    // rows 40 px apart from y 429 (1080p); each slides in 0.25 s from the right and fades over its last 0.4 s.
    void DrawBuffs()
    {
        float by = 429f / 1.5f;
        for (int i = 0; i < buffs.Count; i++)
        {
            Notice n = buffs[i]; double t = now - n.at;
            float a = (float)Math.Max(0.0, Math.Min(1.0, Math.Min(t / 0.25, (n.dur - t) / 0.4))); if (a <= 0.01f) continue;
            float slide = (float)Math.Max(0.0, 1.0 - t / 0.25); slide = slide * slide * 18f;
            if (n.y < 0f) n.y = by; n.y += (by - n.y) * 0.25f;      // (the rows close up when an older one ends)
            hudUi.Append("N ").Append(Nf(1844f / 1.5f + slide)).Append(' ').Append(Nf(n.y)).Append(" 10 255 255 255 ").Append(Nf(a)).Append(" 10 255 255 255 ").Append(Nf(a)).Append('|').Append(n.title).Append("|\n");
            if (!string.IsNullOrEmpty(n.icon))
                hudUi.Append("S ").Append(Nf(1871f / 1.5f + slide)).Append(' ').Append(Nf(n.y)).Append(" 19.4 255 255 255 ").Append(Nf(a)).Append('|').Append(n.icon).Append('\n');
            by += 40f / 1.5f;
        }
    }
    bool zoneApi = true; Vector3 seenPos, heatC, crimePos, arrestPos; float heatR, seerDist = 999f; double outsideSince = -1, crimeAt = -99; int zoneKindLog = -1, rawLast;
    double arrestSeen = -1, arrestOffAt = -1; int cashAtArrest = -1; int clockLast = -1; double clockAt, carryWarnAt = -999, carrySeenSince = -1;
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)]
    static extern void MM_Money64(double wallet, double bank, float top, float alpha, float delta, float popup);
    bool legacyMoney;
    void SendMoney(long wallet, long bank, float top, float alpha, float delta, float popup)
    {
        // Above 2^24 the old float interface rounds whole dollars away.
        if (!legacyMoney)
        {
            try { MM_Money64(wallet, bank, top, alpha, delta, popup); return; }
            catch (EntryPointNotFoundException) { legacyMoney = true; }
        }
        MM_Money(wallet, bank, top, alpha, delta, popup);
    }
    long bankBal; double bankReadAt, stockBalanceAt; long lastTotal = -1; float moneyA; bool inShop;
    // VI Bank publishes its numbers every tick (AppDomain data); without it, the balance comes from its state file
    long BankBalance(int cash, out long wallet)
    {
        wallet = cash; inShop = false;
        try
        {
            AppDomain d = AppDomain.CurrentDomain; object al = d.GetData("VIBank.Alive");
            if (al is int && Math.Abs(Environment.TickCount - (int)al) < 2000)
            {
                object b = d.GetData("VIBank.Balance"), w = d.GetData("VIBank.Wallet"), sh = d.GetData("VIBank.InShop");
                if (b is long) bankBal = (long)b; if (w is long) wallet = (long)w; if (sh is bool) inShop = (bool)sh;
                return bankBal;
            }
        }
        catch { }
        if (now > bankReadAt) { bankReadAt = now + 1.0; try { string bf = Path.Combine(gameDir, @"scripts\VIBank_now.state"); if (!File.Exists(bf)) bf = Path.Combine(gameDir, @"scripts\VIBank.state"); foreach (string ln in File.ReadAllLines(bf)) if (ln.StartsWith("balance=")) long.TryParse(ln.Substring(8), out bankBal); } catch { } }
        return bankBal;
    }
    bool menuOpen; double shotCheckAt, lastShotAt = -99;
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)] static extern void MM_UI(int slot, string cmds);
    bool miniMap, testNoTint; double resAt, gateAt; bool gHudOk = true, gArrested, gMission, gControl = true; int lastGate = -1; double moneyLogAt;      // VIMinimap.asi is in the game folder: the wanted colouring goes to it, the stamina bar sits above it
    bool MiniWant(float r, float g, float b, float a) { if (!miniMap) return false; try { MM_Want(r, g, b, a); return true; } catch { miniMap = false; return false; } }
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] static extern IntPtr GetModuleHandleA(string name);      // (r1202)
    bool PluginLoaded() { try { return GetModuleHandleA("VIMinimap.asi") != IntPtr.Zero; } catch { return false; } }
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id;

    static readonly string[] CopModels = { "M_Y_COP", "M_M_FATCOP_01", "M_Y_COP_TRAFFIC", "M_Y_STROOPER", "M_Y_SWAT", "M_M_FBI", "M_Y_NHELIPILOT", "M_M_ARMOURED" };
    readonly List<int> copHashes = new List<int>();
    // (cams 2026-12-03) the user: "the cctv need to be when there is actually camera around, witness same thing ... like it need
    // to be realistic". GTA IV's own security cameras (minimap\tools\bake_cams.py -> VIMinimap\cams.txt: 228 from the map, 54
    // inside banks / shops / lobbies / police stations / the prison, 174 on buildings). One sees him only when he is in its
    // room (indoors) or within CamRangeOut of it outdoors, on its level. No camera, no footage.
    struct Cam { public Vector3 p; public float fx, fy; public uint room; public string model; }
    // outdoors a camera films only what is in front of its lens (cams.txt fx fy = the lens direction): CamCone = the cosine of
    // half its view, 0.25 = 150 degrees wide (a wide-angle security lens); one with no horizontal lens axis looks straight down
    readonly List<Cam> cams = new List<Cam>(); float CamRangeOut = 15f, CamRangeIn = 30f, CamCone = 0.25f; bool camSaw; string camWhy = ""; double camCheckAt, camBackLogAt, camLogAt = -99; int camLogged = -1;
    void LoadCams()
    {
        string p = Path.Combine(gameDir, "VIMinimap\\cams.txt");
        try
        {
            if (!File.Exists(p)) { Log("cams: no VIMinimap\\cams.txt - CCTV off"); return; }
            foreach (string l in File.ReadAllLines(p))
            {
                if (l.StartsWith("#")) continue; string[] a = l.Split(' '); if (a.Length < 8) continue;
                Cam c; c.p = new Vector3(float.Parse(a[0], CultureInfo.InvariantCulture), float.Parse(a[1], CultureInfo.InvariantCulture), float.Parse(a[2], CultureInfo.InvariantCulture));
                c.fx = float.Parse(a[3], CultureInfo.InvariantCulture); c.fy = float.Parse(a[4], CultureInfo.InvariantCulture);
                c.room = uint.Parse(a[6], CultureInfo.InvariantCulture); c.model = a[7]; cams.Add(c);
            }
            Log("cams: " + cams.Count + " security cameras");
        }
        catch (Exception ex) { Log("cams: " + ex.Message); }
    }
    uint RoomKey(Ped me)
    {
        try { GTA.Native.Pointer rk = typeof(int); Function.Call("GET_KEY_FOR_CHAR_IN_ROOM", me, rk); return unchecked((uint)(int)rk); } catch { return 0; }
    }
    // the camera that sees him right now, or -1
    int CamSees(Ped me)
    {
        if (cams.Count == 0) return -1;
        Vector3 mp; try { mp = me.Position; } catch { return -1; }
        uint room = RoomKey(me); int best = -1; float bd = 999f;
        // Short heartbeat from VIRob. A stopped script cannot disable the cameras.
        if(room==95416941u){
            object stamp=AppDomain.CurrentDomain.GetData("VI.BankLoop");
            if(stamp is int && unchecked((uint)(Environment.TickCount-(int)stamp))<600u)return -1;
        }
        for (int i = 0; i < cams.Count; i++)
        {
            Cam c = cams[i]; float dx = c.p.X - mp.X, dy = c.p.Y - mp.Y; if (Math.Abs(dx) > CamRangeIn || Math.Abs(dy) > CamRangeIn) continue;
            float d = (float)Math.Sqrt(dx * dx + dy * dy), dz = c.p.Z - mp.Z;
            bool sees = c.room != 0 ? room != 0 && room == c.room && d < CamRangeIn : room == 0 && d < CamRangeOut && dz > -2f && dz < 8f;
            if (sees && (c.room == 0 || c.room == 95416941u) && d > 1.5f)
            {   // outdoors: in front of the lens only (behind a wall camera, or past its side, it films nothing)
                float fl = (float)Math.Sqrt(c.fx * c.fx + c.fy * c.fy);
                if (fl > 0.3f)
                {
                    float cs = (-dx * c.fx - dy * c.fy) / (d * fl);
                    if (cs < CamCone)
                    {
                        sees = false;
                        if (now - camBackLogAt > 5.0) { camBackLogAt = now; Log("cctv: " + c.model + " " + d.ToString("0") + " m away looks elsewhere (" + (Math.Acos(Math.Max(-1f, Math.Min(1f, cs))) * 180.0 / Math.PI).ToString("0") + " deg off its lens)"); }
                    }
                }
            }
            if (sees && d < bd) { bd = d; best = i; }
        }
        return best;
    }

    // The arrest contest shares the sprint bar and its normal refill delay.
    float UseStamina(float cost)
    {
        if (!Enabled || !Stamina) return 1f;
        if (cost>0f) { stamina=Clamp01(stamina-cost); lastSprint=now; }
        return stamina;
    }
    public VIHud()
    {
        AppDomain.CurrentDomain.SetData("VI.UseStamina",new Func<float,float>(UseStamina));
        AppDomain.CurrentDomain.SetData("VI.CounterCredit",new Action<int>(CounterCredit));
        AppDomain.CurrentDomain.SetData("VI.DealerPaid",new Action<string,string,int>(QueuePayment));
        gameDir = AppDomain.CurrentDomain.BaseDirectory;
        logFile = Path.Combine(gameDir, "scripts\\VIHud.log");
        try { if (File.Exists(logFile)) File.Delete(logFile); } catch { }
        LoadIni();
        foreach (string m in CopModels) { try { copHashes.Add(new Model(m).Hash); } catch { } }
        LoadCams();
        AppDomain.CurrentDomain.SetData("VI.StationCCTV",new Func<bool>(delegate(){return Cctv;}));
        AppDomain.CurrentDomain.SetData("VI.ShopCall",new Func<Ped,int,bool>(ClerkCall));
        AppDomain.CurrentDomain.SetData("VI.CaptureDescription",new Func<Ped,int,Action>(CaptureDescription));
        AppDomain.CurrentDomain.SetData("VI.RetailCamera",new Converter<Ped,bool>(
            delegate(Ped p) { return Cctv && CamSees(p)>=0; }));
        test = File.Exists(Path.Combine(gameDir, "vihud_test.txt"));
        miniMap = PluginLoaded() || File.Exists(Path.Combine(gameDir, "VIMinimap.asi"));      // (r1202: loaded from scripts\ by the ASI loader counts too)
        if (!File.Exists(Path.Combine(gameDir, "VIMinimap.asi")) && miniMap) Log("VIMinimap.asi is loaded from another folder (not next to GTAIV.exe) - using it");
        Interval = 0;
        Tick += new EventHandler(OnTick);
        Log("started" + (test ? " (test file present)" : ""));
    }

    void Log(string s) { try { File.AppendAllText(logFile, DateTime.Now.ToString("HH:mm:ss.fff ") + s + "\r\n"); } catch { } }
    bool Fg() { try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid == myPid; } catch { return false; } }
    bool KeyHeld(int vk) { return vk != 0 && (GetAsyncKeyState(vk) & 0x8000) != 0 && Fg(); }
    static float Clamp01(float v) { return v < 0f ? 0f : (v > 1f ? 1f : v); }
    static float Lerp(float a, float b, float t) { return a + (b - a) * Clamp01(t); }

    DateTime iniStamp; double iniCheckAt;
    string iniFile;
    void IniWatch(string path)
    {
        if (now < iniCheckAt) return; iniCheckAt = now + 2.0;
        try { DateTime st = Disk.Same(path, iniStamp) ? iniStamp : File.Exists(path) ? File.GetLastWriteTimeUtc(path) : DateTime.MinValue; if (st != iniStamp) { bool first = iniStamp == DateTime.MinValue && st != DateTime.MinValue; iniStamp = st; if (!first) { LoadIni(); Log("ini reloaded"); } } } catch { }
    }
    void LoadIni()
    {
        string p = Path.Combine(gameDir, "scripts\\VIHud.ini");
        if (!File.Exists(p)) return;
        try
        {
            foreach (string raw in File.ReadAllLines(p))
            {
                string ln = raw; int c = ln.IndexOf(';'); if (c >= 0) ln = ln.Substring(0, c);
                int eq = ln.IndexOf('='); if (eq < 1) continue;
                string k = ln.Substring(0, eq).Trim().ToLowerInvariant(), v = ln.Substring(eq + 1).Trim();
                float f; bool hasF = float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out f);
                int iv = 0; bool hasI = v.StartsWith("0x") ? int.TryParse(v.Substring(2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out iv) : int.TryParse(v, out iv);
                bool b = v == "1" || v.ToLowerInvariant() == "true";
                switch (k)
                {
                    case "enabled": Enabled = b; break;
                    case "stockhud": StockHud = b; break;
                    case "crosshair": Crosshair = b; break;
                    case "sniperscope": SniperScope = b; break;
                    case "stars": Stars = b; break;
                    case "tells": Tells = b; break;
                    case "wantedbox": WantedBox = b; break;
                    case "policelights": PoliceLights = b; break;
                    case "policearrow": PoliceArrow = b; break;
                    case "radartint": RadarTint = b; break;
                    case "witnesses": Witnesses = b; break;
                    case "surrender": Surrender = b; break;
                    case "stamina": Stamina = b; break;
                    case "moneyammo": MoneyAmmo = b; break;
                    case "ammofade": AmmoFade = b; break;
                    case "memory": Memory = b; break;
                    case "hiddenescape": HiddenEscape = b; break;
                    case "cctv": Cctv = b; break;
                    case "zones": Zones = b; break;
                    case "bustedcash": BustedCash = b; break;
                    case "sleepclears": SleepClears = b; break;
                    case "opencarry": OpenCarry = b; break;
                    case "copstops": CopStops = b; break;      // (police stop)
                    case "heatpatrols": HeatPatrols = b; break;
                    case "patrolmax": if (hasI) PatrolMax = iv; break;
                    case "zonebase": if (hasF) ZoneBase = f; break;
                    case "zoneperstar": if (hasF) ZonePerStar = f; break;
                    case "heatforgetoutside": if (hasF) HeatForgetOutside = f; break;
                    case "heatforgetinside": if (hasF) HeatForgetInside = f; break;
                    case "heatzonebase": if (hasF) HeatZoneBase = f; break;
                    case "heatzoneperstar": if (hasF) HeatZonePerStar = f; break;
                    case "zoneescape": if (hasF) ZoneEscape = f; break;
                    case "carryseconds": if (hasF) CarrySeconds = f; break;
                    case "carryrange": if (hasF) CarryRange = f; break;
                    case "stoprange": if (hasF) StopRange = f; break;      // (police stop)
                    case "stopcooldown": if (hasF) StopCooldown = f; break;
                    case "escapebase": if (hasF) EscapeBase = f; break;
                    case "escapeperstar": if (hasF) EscapePerStar = f; break;
                    case "escapeknownfactor": if (hasF) EscapeKnownFactor = f; break;
                    case "memorybaseminutes": if (hasF) MemoryBaseMinutes = f; break;
                    case "memoryminutesperstar": if (hasF) MemoryMinutesPerStar = f; break;
                    case "recogniserange": if (hasF) RecogniseRange = f; break;
                    case "recogniseseconds": if (hasF) RecogniseSeconds = f; break;
                    case "sighthold": if (hasF) SightHold = f; break;
                    case "witnessrange": if (hasF) WitnessRange = f; break;
                    case "witnessmin": if (hasF) WitnessMin = f; break;
                    case "witnessmax": if (hasF) WitnessMax = f; break;
                    case "witnesschance": if (hasF) WitnessChance = f; break;
                    case "staminaseconds": if (hasF) StaminaSeconds = f; break;
                    case "staminarefill": if (hasF) StaminaRefill = f; break;
                    case "radarx": if (hasF) RadarX = f; break;
                    case "radary": if (hasF) RadarY = f; break;
                    case "radarr": if (hasF) RadarR = f; break;
                    case "surrenderkey": if (hasI) SurrenderKey = iv; break;
                    case "font": if (hasI) Font = iv; break;
                    case "textscale": if (hasF) TextScale = f; break;
                }
            }
        }
        catch (Exception ex) { Log("ini: " + ex.Message); }
    }

    // ------------------------------------------------------------------ drawing helpers
    // (1209, Nexus "no UI other than the minimap loads") one try only: a first frame before the dictionary was there meant
    // the stock HUD for the whole session. Now asked again every 2 s until it loads (Gunplay's rule); after 3 misses the
    // reason is said on screen once.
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
        if (texTried && txd > 0 && tStar > 0) return true;
        if (texTried && now < texRetryAt) return false;
        texTried = true; texRetryAt = now + 2.0;
        try
        {
            if (txd <= 0) txd = Function.Call<int>("LOAD_TXD", "vihud");
            tStar = Tex("vh_star"); tStarH = Tex("vh_starh"); tDisc = Tex("vh_disc"); tGlow = Tex("vh_glow"); tBeam = Tex("vh_beam");
            tVig = Tex("vh_vig"); tBox = Tex("vh_box"); tLine = Tex("vh_line"); tArrow = Tex("vh_arrow");
            tCam = Tex("vh_cam"); tGun = Tex("vh_gun"); tShirt = Tex("vh_shirt"); tFace = Tex("vh_face"); tPlate = Tex("vh_plate");
            tBolt = Tex("vh_bolt"); tPhone = Tex("vh_phone");
            if (texFails < 3) Log("LOAD_TXD vihud = " + txd + " star " + tStar + " beam " + tBeam + " box " + tBox);
        }
        catch (Exception ex) { Log("textures: " + ex.Message); txd = -1; }
        bool good = txd > 0 && tStar > 0;
        // (1209, with Gunplay's rule) where the update folder is not served, LOAD_TXD still gives a slot and GET_TEXTURE a
        // non-zero handle for every name - one blank picture DRAW_SPRITE paints white (the "whole HUD is white" reports).
        // Real only if the star is not the handle a made-up name gets, and not one handle shared by the star, beam and box.
        if (good)
        {
            int none = 0; try { none = Tex("vh_zz_no_such_picture"); } catch { }
            bool blank = (none > 0 && none == tStar) || (tStar == tBeam && tBeam == tBox);
            if (none > 0) { try { Function.Call("RELEASE_TEXTURE", none); } catch { } }
            if (blank) { good = false; ReleaseTex(); if (texFails < 3) Log("vihud.wtd: blank pictures (the dictionary is not served) - the stock HUD meanwhile"); }
        }
        if (!good && ++texFails == 3 && !texWarned)
        {
            texWarned = true; string why = TexWhy(gameDir, "vihud", "VI HUD"); Log("vihud.wtd did not load (3 tries): " + why);
            try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", why, 12000, 1); } catch { }
        }
        if (good && texFails > 0) { Log("textures loaded after " + texFails + " failed tries"); texFails = 0; }
        return good;
    }
    int Tex(string n) { return Function.Call<int>("GET_TEXTURE", txd, n); }
    void ReleaseTex()
    {
        int[] all = { tStar, tStarH, tDisc, tGlow, tBeam, tVig, tBox, tLine, tArrow, tCam, tGun, tShirt, tFace, tPlate, tBolt, tPhone };
        foreach (int h in all) if (h > 0) { try { Function.Call("RELEASE_TEXTURE", h); } catch { } }
        tStar = tStarH = tDisc = tGlow = tBeam = tVig = tBox = tLine = tArrow = tCam = tGun = tShirt = tFace = tPlate = tBolt = tPhone = 0;
    }

    // sprite: centre and size in screen fractions (w already aspect corrected by the caller), rotation in degrees
    void Spr(int t, float cx, float cy, float w, float h, float rot, int r, int g, int b, int a)
    {
        if (t <= 0 || a <= 0) return;
        Function.Call("DRAW_SPRITE", t, cx, cy, w, h, rot, r, g, b, a > 255 ? 255 : a);
    }
    // square sprite: h = fraction of the screen height
    void Sq(int t, float cx, float cy, float h, int r, int g, int b, int a) { Spr(t, cx, cy, h / aspect, h, 0f, r, g, b, a); }
    void Rect(float x, float y, float w, float h, int r, int g, int b, int a)
    {
        if (a <= 0 || w <= 0f) return;
        Function.Call("DRAW_RECT", x + w / 2f, y + h / 2f, w, h, r, g, b, a > 255 ? 255 : a);
    }
    // align: 0 left, 1 centre, 2 right (x is the right edge then)
    void Text(string s, float x, float y, float scale, int align, int r, int g, int b, int a)
    {
        if (a <= 0 || s == null || s.Length == 0) return;
        Function.Call("SET_TEXT_FONT", Font);
        Function.Call("SET_TEXT_SCALE", scale, scale);
        Function.Call("SET_TEXT_COLOUR", r, g, b, a > 255 ? 255 : a);
        Function.Call("SET_TEXT_CENTRE", align == 1);
        Function.Call("SET_TEXT_RIGHT_JUSTIFY", align == 2);
        Function.Call("SET_TEXT_DROPSHADOW", true, 0, 0, 0, a > 255 ? 255 : a);
        Function.Call("SET_TEXT_EDGE", false, 0, 0, 0, 0);
        if (align == 2) Function.Call("SET_TEXT_WRAP", 0.0f, x); else Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", align == 2 ? 0.0f : x, y, "STRING", s);
    }

    // ------------------------------------------------------------------ frame
    readonly System.Diagnostics.Stopwatch costSw = new System.Diagnostics.Stopwatch(), costClock = System.Diagnostics.Stopwatch.StartNew(); double costSum, costMax, costLogAt; int costN;
    void CostEnd()
    {
        costSw.Stop(); double ms = costSw.Elapsed.TotalMilliseconds; costSum += ms; if (ms > costMax) costMax = ms; costN++;
        if (costClock.Elapsed.TotalSeconds > costLogAt) { costLogAt = costClock.Elapsed.TotalSeconds + 10; if (costN > 0 && Disk.Tests) Log("cost: avg " + (costSum / costN).ToString("0.000", CultureInfo.InvariantCulture) + " ms, max " + costMax.ToString("0.00", CultureInfo.InvariantCulture) + " ms over " + costN + " frames"); costSum = costMax = 0; costN = 0; }
    }
    void OnTick(object sender, EventArgs e)
    {
        costSw.Reset(); costSw.Start();
        try { Frame(); }
        catch (Exception ex) { if (errs++ < 20) Log("frame " + frame + ": " + ex); }
        CostEnd();
    }

    void Frame()
    {
        frame++;
        now = sw.Elapsed.TotalSeconds; dt = (float)Math.Min(0.1, now - last); last = now;
        IniWatch(iniFile ?? (iniFile = Path.Combine(gameDir, @"scripts\VIHud.ini")));
        if (!Enabled)
        {
            ResetSales(); ShowStock(true);
            // The pause map reads these values even when GTA draws its own HUD.
            // Zero opacity leaves gameplay money and popups entirely with GTA.
            if (miniMap && now >= stockBalanceAt)
            {
                stockBalanceAt = now + .25;
                try
                {
                    long wallet;
                    long account = BankBalance(Player.Money, out wallet);
                    SendMoney(wallet, account, 22f, 0f, 0f, 0f);
                }
                catch (EntryPointNotFoundException) { miniMap = false; }
                catch (DllNotFoundException) { miniMap = false; }
                catch { } // the player can be absent during a save load
            }
            return;
        }
        if (test && frame % 20 == 0) TestHook();

        Player pl = Player; Ped me = pl.Character;
        if (me == null || !me.Exists()) return;
        if (now >= resAt) { resAt = now + 1.0; try { System.Drawing.Size res = Game.Resolution; if (res.Height > 0) aspect = (float)res.Width / res.Height; } catch { } }
        // slow-changing game state: 5 times a second (each native call costs ~0.1 ms)
        if (now >= gateAt)
        {
            gateAt = now + 0.2;
            gHudOk = true; try { gHudOk = Function.Call<bool>("IS_HUD_PREFERENCE_SWITCHED_ON") && !Function.Call<bool>("IS_SCREEN_FADED_OUT") && !Function.Call<bool>("IS_PAUSE_MENU_ACTIVE"); } catch { }
            gArrested = false; try { gArrested = Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { }
            gMission = false; try { gMission = Function.Call<bool>("GET_MISSION_FLAG"); } catch { }
            gControl = true; try { gControl = pl.CanControlCharacter; } catch { }
        }
        bool hudOk = gHudOk; if (gArrested) { arrestedAt = now; hudOk = false; }
        bool mission = gMission;
        menuOpen = false; try { object mo = AppDomain.CurrentDomain.GetData("VI.Menu"); menuOpen = mo is bool && (bool)mo; } catch { }
        bool control = gControl || menuOpen;                                 // an ATM menu (VI Bank) is not a cutscene

        wanted = forceState > 0 ? Math.Max(1, pl.WantedLevel) : pl.WantedLevel;
        // dead or busted: a call still being made, a crime held back and the police memory end there - nothing carries
        // over to the hospital / police station (Nexus: stonem09 respawned with stars "for no apparent reason")
        bool downNow = gArrested; try { downNow = downNow || !me.isAlive; } catch { }
        if (downNow)
        {
            ResetSales();
            if (witnessCallAt > 0 || pending > 0) { ClearWitness(); pending = 0; Log("witness call dropped (dead / busted)"); }
            if (memOn) { memOn = false; Log("police memory dropped (dead / busted)"); }
            holdOffUntil = Math.Max(holdOffUntil, now + 6.0);
        }
        try { if (Shooting(me)) lastShotAt = now; } catch { }      // (realism) gunfire: heard by everyone around
        if (now - lastScan > 0.3) { lastScan = now; ScanPolice(pl, me); }
        Witness(pl, me, mission);
        // the game puts a star on the moment a crime happens and Witness() takes it off again in the same frame: read it
        // again so that frame shows no stars (Nexus: "white stars appear out of nowhere and then vanish")
        if (forceState == 0) wanted = pl.WantedLevel;
        WantedState(pl, me);
        NoticePoll(); PoliceZone(pl, me); if (SleepClears) SleepCheck(); if (BustedCash) BustedCashCheck(pl, me); PatrolsTick(me);
        Surrendering(pl, me);
        CopStop(pl, me);      // (police stop)
        Breath(pl, me);

        { int gate = (hudOk ? 1 : 0) | (control ? 2 : 0); if (gate != lastGate) { lastGate = gate; Log("hud gate: hudOk " + hudOk + ", control " + control); } }
        bool cinema = false; try { object c = AppDomain.CurrentDomain.GetData("VI.Cinema"); cinema = c is bool && (bool)c; } catch { }
        if (cinema) { lastWanted = wanted; hudHidden = false; return; }      // VI Extras' WASTED / BUSTED / crash camera (its HUD state is re-applied after)
        if (!hudOk || (!control && !surrendering)) { ShowStock(true); lastWanted = wanted; return; }
        ShowStock(StockHud);
        if (!Textures()) { ShowStock(true); return; }
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        if (!StockHud) AimAids(pl, me);

        if (RadarTint) DrawRadarTint(me);
        if (Stamina) DrawStamina(); else breathShade=0;
        if (PoliceLights && wanted > 0) DrawLights();
        if (PoliceArrow && wanted > 0) DrawArrow();
        float y = 22f / 720f;
        if (Stars && !scopeHud) y = DrawStars(y);
        if (miniMap && memOn && recogMeter > 0.02 && wanted <= 0 && !scopeHud)
            y = Math.Max(y, 45.5f / 720f);
        // Merge a local recording into the camera slot without changing any police memory.
        bool policeRow = wanted > 0 || (memOn && pending <= 0);
        bool localCamera = Tells && Cctv && miniMap && !scopeHud && CameraActive();
        if (Tells && (policeRow || localCamera) && !scopeHud) y = DrawTells(y, policeRow, localCamera);
        if (now - heatClearedAt < 2.6 && wanted <= 0 && !scopeHud) DrawHeatCleared();
        if (miniMap && !pauseCards && (notices.Count>0 || payments.Count>0)) DrawNotices();
        if (miniMap && buffs.Count > 0) DrawBuffs();
        if (miniMap && helpMsgs.Count > 0 && !menuOpen) { float ht = GameHelpBottom(); if (ht > 0f) hudUi.Append("Y ").Append(ht.ToString("0.0", CultureInfo.InvariantCulture)).Append('\n'); foreach (HelpMsg hm in helpMsgs) hudUi.Append("H -1|").Append(hm.key).Append('|').Append(hm.text).Append('\n'); }
        robTop = y * 720f;
        robLayout[2] = 0;
        weaponDrawn = false;
        if (MoneyAmmo && !StockHud && !scopeHud) DrawMoneyAmmo(pl, me, y);
        // MM_UI retains a slot for 300 ms. Clear on the first hidden frame.
        if (miniMap && hadWeapon && !weaponDrawn) try { MM_UI(3, ""); } catch { }
        hadWeapon = weaponDrawn;
        PublishRobLayout();
        if (WantedBox && !menuOpen) DrawBox();                               // the VI menu / an ATM sits over the same corner
        if (witnessCallAt > 0 && !menuOpen) DrawWitness();
        if (miniMap && memOn && recogMeter > 0.02 && wanted <= 0)
        {
            // a hollow star filling up as someone places your face, where the first star sits
            float rk = (float)Math.Min(1.0, recogMeter);
            hudUi.Append("S R7.8 31.5 17.5 245 245 247 0.92|starh\n");
            hudUi.Append("S R7.8 31.5 ").Append(Nf(17.5f * rk)).Append(" 245 245 247 0.95|star\n");
            hudUi.Append("T R22 31.5 8 238 238 240 0.9 2|RECOGNISING\n");
        }
        if (miniMap) UiFlush4();
        if (!miniMap && memOn && recogMeter > 0.02 && wanted <= 0)
        {
            float cx = 1170f / 1280f, cy = 22f / 720f + 9.5f / 720f, size = 19f / 720f;
            Sq(tStarH, cx, cy, size, 245, 245, 245, 235);
            Sq(tStar, cx, cy, size * (float)Math.Min(1.0, recogMeter), 245, 245, 245, 235);
            Text("RECOGNISING", cx - 16f / 1280f, cy - 0.011f, TextScale * 0.7f, 2, 238, 238, 240, 220);
        }
        lastWanted = wanted;
    }

    // ---- aiming. The game's crosshair and its sniper scope belong to the HUD that DISPLAY_HUD(false) hides (Nexus:
    // rell7thirty "I have no crosshair and sniper scope is also missing", stonem09 "when I equip the sniper rifle, the scope
    // doesn't appear"). The scope is asked back from the game every frame while a sniper rifle is aimed; for the other guns
    // VI HUD draws a GTA VI-style dot where the shot goes while aiming, unless Gunplay draws its own reticle.
    bool Crosshair = true, SniperScope = true; int scopeMode = 2; bool scopeHud; bool lastScoped, aimLog, gpSeen, gpOld; double gpFileAt, lockScanAt;
    float dotA; Ped lockPed; bool lockAny;
    bool AimHeld()
    {
        bool k = false; try { k = Game.isGameKeyPressed(GameKey.Aim); } catch { }
        if (k || padBroken) return k;
        try
        {
            XState st;
            if (padSlot < 0 && now >= padScanAt) { padScanAt = now + 2.0; for (uint i = 0; i < 4; i++) if (XInputGetState(i, out st) == 0) { padSlot = (int)i; break; } }
            if (padSlot >= 0) { if (XInputGetState((uint)padSlot, out st) == 0) return st.pad.lt > 70; padSlot = -1; }
        }
        catch { padBroken = true; }
        return false;
    }
    // Gunplay 1.4+ says it owns the reticles (AppDomain "Gunplay.Ret", a tick every frame); older Gunplay is found by its files
    bool GunplayReticle()
    {
        try { object o = AppDomain.CurrentDomain.GetData("Gunplay.Ret"); if (o is int) { gpSeen = true; return Math.Abs(Environment.TickCount - (int)o) < 600; } } catch { }
        if (gpSeen) return false;
        if (now >= gpFileAt)
        {
            gpFileAt = now + 5.0; gpOld = false;
            try
            {
                string sd = Path.Combine(gameDir, "scripts");
                if (File.Exists(Path.Combine(sd, "Gunplay.cs")) || File.Exists(Path.Combine(sd, "Gunplay.net.dll")))
                {
                    gpOld = true; string ini = Path.Combine(sd, "Gunplay.ini");
                    if (File.Exists(ini)) foreach (string raw in File.ReadAllLines(ini)) { string l = raw; int c = l.IndexOf(';'); if (c >= 0) l = l.Substring(0, c); l = l.Replace(" ", "").ToLowerInvariant(); if (l == "reticle=0" || l == "reticle=false") gpOld = false; }
                }
            }
            catch { }
        }
        return gpOld;
    }
    void AimAids(Player pl, Ped me)
    {
        bool inCar = false; try { inCar = InCar(me); } catch { }
        WeaponSlot sl = WeaponSlot.Unarmed; try { sl = InHand(me).Slot; } catch { }
        bool aim = AimHeld();
        bool scoped = !inCar && aim && sl == WeaponSlot.Sniper;
        // the scope is part of the game's HUD: DISPLAY_SNIPER_SCOPE_THIS_FRAME alone does not bring it back (test nf1), so
        // the game's HUD is on while the scope is up, and VI HUD's own top-right steps back for that time (no two of anything)
        scopeHud = scoped && SniperScope && scopeMode == 2;
        if (scoped && SniperScope)
        {
            if (scopeMode == 1) { try { Function.Call("DISPLAY_SNIPER_SCOPE_THIS_FRAME"); } catch { } }
            else if (scopeMode == 2)
            {
                try { Function.Call("DISPLAY_HUD", true); hudHidden = false; } catch { }
                if (miniMap) { try { MM_Stars(0, 0, 22f, 0f); MM_Money(0f, 0f, 22f, 0f, 0f, 0f); } catch { } }
            }
        }
        if (scoped != lastScoped) { lastScoped = scoped; Log("sniper scope " + (scoped ? "up" : "down") + " (mode " + scopeMode + ")"); }

        bool gun = sl == WeaponSlot.Handgun || sl == WeaponSlot.SMG || sl == WeaponSlot.Rifle || sl == WeaponSlot.Shotgun || sl == WeaponSlot.Heavy || sl == WeaponSlot.Thrown;
        bool driveBy = inCar && (sl == WeaponSlot.Handgun || sl == WeaponSlot.SMG) && aim;
        bool want = Crosshair && gun && (aim || driveBy) && !me.isRagdoll;
        bool gp = want && sl != WeaponSlot.Thrown && GunplayReticle();
        // the controller's lock-on puts the shot on the locked man, and the game still draws its own marker on him (nf1)
        float x = 0.5f, y = driveBy ? 0.5f - 0.0403f : 0.5f; bool locked = false;
        if (want && !gp && !inCar)
        {
            if (now >= lockScanAt)
            {
                lockScanAt = now + 0.2; lockPed = null; lockAny = false;
                try { lockAny = Function.Call<bool>("IS_PLAYER_TARGETTING_ANYTHING", pl); } catch { }
                try { foreach (Ped p in World.GetPeds(me.Position, 60f)) if (p != null && p.Exists() && p != me && Function.Call<bool>("IS_PLAYER_TARGETTING_CHAR", pl, p)) { lockPed = p; break; } } catch { }
            }
            locked = lockPed != null;
            if (locked) want = false;      // the game's own lock marker sits on him
        }
        else lockPed = null;
        dotA += ((want && !gp ? 1f : 0f) - dotA) * Math.Min(1f, dt * 18f);
        if (aimLog && aim && now > aimLogAt) { aimLogAt = now + 0.5; Log("aim: slot " + sl + " aim " + aim + " car " + inCar + " gunplay " + gp + " locked " + locked + " (anything " + lockAny + ") dot " + F(x) + "," + F(y) + " a " + F(dotA) + (scopeHud ? " scope: game HUD" : "")); }
        if (dotA < 0.02f) return;
        int a = (int)(255 * dotA);
        Sq(tDisc, x, y, 8.5f / 1080f, 0, 0, 0, (int)(a * 0.55f));
        Sq(tDisc, x, y, 4.6f / 1080f, 255, 255, 255, a);
    }
    double aimLogAt;
    static string F(float v) { return v.ToString("0.000", CultureInfo.InvariantCulture); }

    void ShowStock(bool show)
    {
        if (show && !hudHidden) return;      // hiding is re-applied every frame: the iFruit camera, a mission or another mod can switch the HUD back on (Roforme: the game's stars next to ours)
        try { Function.Call("DISPLAY_HUD", show); hudHidden = !show; if (!show) stockHides++; } catch { }
    }

    bool IsCop(Ped p)
    {
        try { if (p.PedType == PedType.Cop) return true; } catch { }
        try { int h = p.Model.Hash; for (int i = 0; i < copHashes.Count; i++) if (copHashes[i] == h) return true; } catch { }
        return false;
    }

    // every 0.3 s: who can see the player, where are the sirens
    void ScanPolice(Player pl, Ped me)
    {
        Vector3 mp = me.Position;
        seenNow = false; nearestCop = 999f;
        Vector3 fwd = new Vector3(0f, 1f, 0f);
        try { fwd = Game.CurrentCamera.Direction; } catch { try { fwd = me.Direction; } catch { } }
        float camAng = (float)Math.Atan2(fwd.X, fwd.Y);

        sirens.Clear(); arrowOn = false; arrowDist = 999f;
        if (fakeAng < 900f) { Siren s; s.ang = fakeAng; s.dist = fakeDist; s.id = 1; sirens.Add(s); arrowOn = true; arrowAng = fakeAng; arrowDist = fakeDist; }
        seerDist = 999f; stopCand = null; float candD = StopRange;
        if (wanted <= 0 && pending <= 0 && !memOn && !(OpenCarry && Armed(me)) && !(CopStops && (stopSt > 0 || SlungCount() > 0))) { carrySeenSince = -1; return; }

        Ped[] ps = null;
        try { ps = World.GetPeds(mp, 70f); } catch { }
        if (ps != null)
        {
            foreach (Ped p in ps)
            {
                try
                {
                    if (p == null || !p.Exists() || p == me || !p.isAlive || !IsCop(p)) continue;
                    float d = p.Position.DistanceTo(mp);
                    if (d < nearestCop) nearestCop = d;
                    if (d < 60f && Function.Call<bool>("HAS_CHAR_SPOTTED_CHAR", p, me))
                    {
                        seenNow = true; if (d < seerDist) seerDist = d;
                        if (d < candD && !p.isInVehicle()) { candD = d; stopCand = p; }      // (police stop) the closest cop on foot who sees him
                    }
                    if (!p.isInVehicle() && d < arrowDist && wanted > 0)
                    {
                        Vector3 dd = p.Position - mp;
                        arrowDist = d; arrowOn = true; arrowAng = Wrap((float)Math.Atan2(dd.X, dd.Y) - camAng);
                    }
                }
                catch { }
            }
        }
        if (wanted > 0)
        {
            Vehicle[] vs = null;
            try { vs = World.GetVehicles(mp, LightRange); } catch { }
            if (vs != null)
            {
                foreach (Vehicle v in vs)
                {
                    try
                    {
                        if (v == null || !v.Exists() || sirens.Count >= 6) continue;
                        if (!Function.Call<bool>("IS_CAR_SIREN_ON", v)) continue;
                        if (InCar(me) && me.CurrentVehicle == v) continue;
                        Vector3 dd = v.Position - mp; float d = dd.Length();
                        Siren s; s.ang = Wrap((float)Math.Atan2(dd.X, dd.Y) - camAng); s.dist = d; s.id = v.GetHashCode();
                        sirens.Add(s);
                        if (d < arrowDist) { arrowDist = d; arrowOn = true; arrowAng = s.ang; }
                    }
                    catch { }
                }
            }
        }
        if (wanted <= 0 && pending <= 0) { if (stopSt == 0) OpenCarryCheck(pl, me, seenNow && seerDist < CarryRange); Recognise(pl, me, seenNow, nearestCop); seenNow = false; return; }
        if (seenNow) { lastSeen = now; everSeen = true; seenPos = mp; NoteTells(pl, me); }
        greyed = false;      // (1209b) ARE_PLAYER_STARS_GREYED_OUT is not a native of this game (an error line per call in scripthook.log): the stars grey by the cops' line of sight (lastSeen) alone
    }
    static float Wrap(float a) { while (a > Math.PI) a -= (float)(2 * Math.PI); while (a < -Math.PI) a += (float)(2 * Math.PI); return a; }

    // (25 Dec) asked once a tick, however many parts want to know. me = always the player.
    int carTick = -1, shootTick = -1, handTick = -1; bool carNow, shootNow; GTA.value.Weapon handNow;
    bool InCar(Ped me) { if (carTick != frame) { carNow = me.isInVehicle(); carTick = frame; } return carNow; }
    bool Shooting(Ped me) { if (shootTick != frame) { shootNow = Function.Call<bool>("IS_CHAR_SHOOTING", me); shootTick = frame; } return shootNow; }
    GTA.value.Weapon InHand(Ped me) { if (handTick != frame) { handNow = me.Weapons.Current; handTick = frame; } return handNow; }
    bool Armed(Ped me)
    {
        try { Weapon w = InHand(me).Type; int t = (int)w; return t > 3 && t < 45 && t != 41; } catch { return false; }      // (ph10) 45 / 46 = the phone (camera / in hand), 41 = the parachute: not weapons
    }

    // what the player wears right now: model + drawable / texture of every clothing slot
    int OutfitSig(Ped me)
    {
        if (now - outfitCheck < 1.0) return outfitNow;
        outfitCheck = now;
        int sig = 17;
        try { sig = sig * 31 + me.Model.Hash; } catch { }
        for (int c = 0; c < 9; c++)
        {
            try
            {
                sig = sig * 31 + Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION", me, c);
                sig = sig * 31 + Function.Call<int>("GET_CHAR_TEXTURE_VARIATION", me, c);
            }
            catch { }
        }
        outfitNow = sig; return sig;
    }
    // heat: does the player still match the description the police remember? (no: GTA 6's red-outline "area alert")
    double alertSince = -1; float HeatForgetOutside = 15f, HeatForgetInside = 75f;      // seconds; 0 = only when their memory runs out, as up to 1.4
    bool HeatMatches(Ped me)
    {
        bool outfit = memOutfit != 0 && OutfitSig(me) == memOutfit, car = memCar != 0 && CarId(me) == memCar;
        return outfit || car || (memFace && memOutfit == 0 && memCar == 0);
    }
    double heatClearedAt = -99; const double LoseFlashSeconds = 3.0;
    void DrawHeatCleared()
    {
        float a = (float)Math.Min(1.0, (2.6 - (now - heatClearedAt)) / 0.6);
        if (a <= 0.01f) return;
        if (miniMap) { hudUi.Append("T R7.8 31.5 10 245 245 247 ").Append(Nf(0.95f * a)).Append(" 2|Heat cleared.\n"); return; }
        Text("Heat cleared.", 1180f / 1280f, 22f / 720f, TextScale * 0.8f, 2, 245, 245, 247, (int)(235 * a));
    }
    int CarId(Ped me) { try { if (InCar(me)) { Vehicle v = me.CurrentVehicle; return v.Model.Hash * 31 + (int)v.Color.Index; } } catch { } return 0; }

    // no stars, but the police still have a description: a cop who gets a good look puts a star back on
    static double RecognitionRate(bool vehicle,bool hat,bool glasses) {
        return vehicle ? 1.0 : (hat?.72:1.0)*(glasses?.78:1.0);
    }
    bool Worn(Ped me,int slot) {
        try {
            GTA.Native.Pointer index=typeof(int);
            Function.Call("GET_CHAR_PROP_INDEX",me,slot,index);
            return (int)index>=0 && (int)index<255;
        } catch { return false; }
    }
    // Capture the clothes and location when filmed. The terminal can still erase
    // this evidence. Only a confirmed recording left behind commits it.
    Action CaptureDescription(Ped subject, int minutes)
    {
        if (!Enabled || !Cctv || !Memory || subject == null || !subject.Exists()) return null;
        int clothes = OutfitSig(subject);
        Vector3 origin = subject.Position;
        if (clothes == 0) return null;
        return delegate {
            if (!Enabled || !Cctv || !Memory || !Player.Character.isAlive ||
                Function.Call<bool>("IS_PLAYER_BEING_ARRESTED") || Function.Call<bool>("GET_MISSION_FLAG")) return;
            if (wanted > 0 || Player.WantedLevel > 0) {
                // A live pursuit already has a description. Never replace
                // newer eyewitness evidence with an older video frame.
                tellCam = true;
                if (!tellOutfit) { tellOutfit = true; outfitSeen = clothes; }
            } else {
                bool active = memOn && now < memUntil;
                if (!active) {
                    memCar = 0; memFace = false;
                    heatC = origin; heatR = HeatZoneBase + HeatZonePerStar;
                    memUntil = now; recogMeter = 0;
                }
                memOn = true; memOutfit = clothes;
                memUntil = Math.Max(memUntil, now + Math.Max(1,minutes)*60.0);
                recogCooldown = Math.Max(recogCooldown, now + RecogniseCooldown);
            }
            Log("CCTV description received: outfit, wanted " + wanted);
        };
    }
    void Recognise(Player pl, Ped me, bool copSees, float copDist)
    {
        if (!memOn) return;
        if (now > memUntil) { memOn = false; heatClearedAt = now; Log("police memory expired (heat cleared)"); return; }
        // (1.5, Nexus 1196390) other clothes, the car gone: nothing they know fits him any more, and the outlined star still hung there for up to
        // 12 minutes and more. It goes HeatForgetOutside s after he is out of the zone, HeatForgetInside s after inside it (back in the old clothes before that: still wanted)
        if (wanted > 0 || pending > 0 || HeatMatches(me)) alertSince = -1;
        else
        {
            if (alertSince < 0) alertSince = now;
            Vector3 hp = me.Position; float hx = hp.X - heatC.X, hy = hp.Y - heatC.Y; bool outside = heatR <= 0f || hx * hx + hy * hy > heatR * heatR;
            float wait = outside ? HeatForgetOutside : HeatForgetInside;
            if (wait > 0f && now - alertSince > wait) { memOn = false; heatClearedAt = now; alertSince = -1; Log("heat cleared: nothing the police know fits him any more (" + (outside ? "out of" : "in") + " the zone)"); return; }
        }
        if (wanted > 0 || pending > 0 || now < recogCooldown) { recogMeter = 0; return; }
        bool outfit = memOutfit != 0 && OutfitSig(me) == memOutfit;
        int car = CarId(me); bool sameCar = memCar != 0 && car == memCar;
        bool match = copSees && InHeatZone(me) && ((sameCar && copDist < RecogniseRange * 1.5f) || (outfit && !InCar(me) && copDist < RecogniseRange) || (memFace && !InCar(me) && copDist < 8f));
        if (match) { recogMeter += 0.3 * RecognitionRate(sameCar,Worn(me,0),Worn(me,1)) / RecogniseSeconds; recogWhy = sameCar ? "vehicle" : (outfit ? "outfit" : "face"); }
        else recogMeter = Math.Max(0, recogMeter - 0.3 / (RecogniseSeconds * 2));
        if (recogMeter >= 1.0)
        {
            recogMeter = 0; recogCooldown = now + RecogniseCooldown; holdOffUntil = now + 2.0; applying = 1;
            SetWanted(pl, 1); lastSeen = now; everSeen = true;
            tellOutfit = outfit; outfitSeen = memOutfit; tellFace = memFace || recogWhy == "face"; if (sameCar) { plateCar = car; tellPlateSeen = true; }
            boxLine1 = "The police recognised your " + recogWhy; boxLine2 = "from an earlier description"; boxUntil = now + BoxSeconds;
            Log("recognised by " + recogWhy);
        }
    }

    // a cop has line of sight: what do they learn
    void NoteTells(Player pl, Ped me)
    {
        if (wanted <= 0) return;
        tellOutfit = true; outfitSeen = OutfitSig(me);
        if (!InCar(me) && nearestCop < 30f) tellFace = true;
        if (InCar(me)) { plateCar = CarId(me); tellPlateSeen = plateCar != 0; }
        if (Armed(me)) gunTime = now;
    }

    void WantedState(Player pl, Ped me)
    {
        if (wanted > 0)
        {
            try { if (Shooting(me)) { if (seenNow || now - lastSeen < 4) gunTime = now; } } catch { }
            if (Cctv && !tellCam && now >= camCheckAt) { camCheckAt = now + 0.5; int ci = CamSees(me); if (ci >= 0) { tellCam = true; tellOutfit = true; outfitSeen = OutfitSig(me); if (ci != camLogged || now - camLogAt > 15.0) { camLogged = ci; camLogAt = now; Log("cctv: on camera while wanted (" + cams[ci].model + " " + cams[ci].p.DistanceTo(me.Position).ToString("0") + " m" + (cams[ci].room != 0 ? ", same room" : "") + ")"); } } }      // (cams) a real camera, not any interior
        }
        if (wanted > 0 && lastWanted <= 0) { seenPos = now - crimeAt < 90 ? crimePos : me.Position; wantedSince = now; peakWanted = wanted; unseenSince = -1; if (applying <= 0) everSeen = now - lastSeen < SightHold; }
        if (wanted > peakWanted) peakWanted = wanted;
        if (wanted <= 0)
        {
            if (lastWanted > 0)
            {
                starsShownUntil = now + 1.5;
                bool free = false; try { free = me.isAlive && !Function.Call<bool>("IS_PLAYER_BEING_ARRESTED") && !surrendering && now - arrestedAt > 15 && now - surrenderAt > 20; } catch { }
                if (Memory && free && (tellOutfit || tellPlateSeen || tellFace))
                {
                    heatC = seenPos; heatR = HeatZoneBase + HeatZonePerStar * Math.Max(1, peakWanted);
                    memOn = true; memOutfit = tellOutfit ? outfitSeen : 0; memCar = tellPlateSeen ? plateCar : 0; memFace = tellFace;
                    memUntil = now + 60.0 * (MemoryBaseMinutes + MemoryMinutesPerStar * Math.Max(1, peakWanted)); recogMeter = 0; recogCooldown = now + RecogniseCooldown;
                    Log("police memory: outfit " + (memOutfit != 0) + " car " + (memCar != 0) + " face " + memFace + " for " + ((memUntil - now) / 60.0).ToString("0") + " min");
                }
                else if (!free) memOn = false;
            }
            // a star being put on right now (witness call, recognition) shows up a frame later: keep its box text and tells
            if (now >= holdOffUntil)
            {
                unseenSince = -1; boxLine1 = boxLine2 = null;
                tellOutfit = tellFace = tellCam = tellPlateSeen = false; gunTime = -99; everSeen = false; applying = 0;
            }
        }
        // GTA 6's star states (launch footage + the GTA 6 user guide, 2026-11-24): solid white = in pursuit (they see you),
        // flashing = losing them, solid grey = visual lost, white outline = crime reported but the suspect is unknown,
        // one solid red star = HEAT (you got away, they still have your description), red outline = area alert (you no
        // longer match it). The plugin draws 4 / 5 / 6 as red / grey / red outline.
        int st = 0;
        if (wanted > 0)
        {
            if (seenNow || now - lastSeen < SightHold) st = 1;
            else if (!everSeen) st = 3;
            else if (greyed || now - lastSeen > SightHold + LoseFlashSeconds) st = 5;
            else st = 2;
        }
        else if (memOn && pending <= 0) st = HeatMatches(me) ? 4 : 6;
        if (forceState > 0) st = forceState;
        state = st;

        // tells that are lit right now (during heat: what the police memory still matches)
        bool plate = tellPlateSeen && InCar(me) && CarId(me) == plateCar;
        bool outfitLit = tellOutfit && OutfitSig(me) == outfitSeen;
        bool[] lit = { tellCam, now - gunTime < GunMemory, outfitLit, tellFace, plate };
        if (wanted <= 0 && memOn && pending <= 0) { lit[0] = false; lit[1] = false; lit[2] = memOutfit != 0 && OutfitSig(me) == memOutfit; lit[3] = memFace; lit[4] = memCar != 0 && CarId(me) == memCar; }

        // hidden long enough: the police give up (twice as long while what they know still matches you)
        if (HiddenEscape && wanted > 0 && forceState == 0 && !surrendering)
        {
            // only after the police have seen you (white / flashing / red stars); a crime nobody saw is the game's own search
            if (st == 1 || st == 3) unseenSince = -1; else if (unseenSince < 0) unseenSince = now;
            bool known = outfitLit || plate;
            float need = (EscapeBase + EscapePerStar * wanted) * (known ? EscapeKnownFactor : 1f);
            bool mission2 = false; try { mission2 = Function.Call<bool>("GET_MISSION_FLAG"); } catch { }
            if (unseenSince > 0 && now - unseenSince > need && !mission2 && nearestCop > 35f)
            {
                Log("lost them after " + (now - unseenSince).ToString("0") + " s hidden (known " + known + ")");
                unseenSince = -1; SetWanted(Player, 0);
            }
        }
        if (forceState > 0) { lit[1] = lit[2] = lit[3] = true; }
        bool newTell = false;
        for (int i = 0; i < 5; i++) { if (lit[i] && !tellLit[i]) newTell = true; tellLit[i] = lit[i]; }
        bool anyTell = lit[0] || lit[1] || lit[2] || lit[3] || lit[4];
        if (wanted > 0 && anyTell && (newTell || wanted > lastWanted || (st != lastState && st != 0))) boxUntil = now + BoxSeconds;
        if (wanted <= 0) boxUntil = -99;
        lastState = st;
    }

    // a crime nobody in uniform saw is held back until a witness has phoned it in
    // Use the same interruptible witness call, including the regular phone
    // animation, as street crimes. Do not make a second report for a pursuit.
    bool ClerkCall(Ped clerk,int level)
    {
        if (!Enabled || !Witnesses || forceState>0) return false;
        if (witnessCallAt>0 || Player.WantedLevel>0 || pending>0) return true;
        crimePos=Player.Character.Position; crimeAt=now;
        pending=level; backups.Clear(); camSaw=false;
        witness=clerk; witnessStart=now; witnessCallAt=now+6;
        try { witnessBlip=clerk.AttachBlip(); witnessBlip.Color=BlipColor.Yellow; witnessBlip.Scale=.7f; } catch {}
        try { Function.Call("TASK_USE_MOBILE_PHONE",clerk,true); } catch {}
        Log("safe clerk calling, level "+level);
        return true;
    }
    void Witness(Player pl, Ped me, bool mission)
    {
        if (!Witnesses || forceState > 0) return;
        int w = pl.WantedLevel;
        if (w > 0 && rawLast <= 0 && applying <= 0) { crimePos = me.Position; crimeAt = now; }
        rawLast = w;
        if (w > 0 && applying <= 0)
        {   // (patch_wanteddirect) VI WAiNK's tracker ping / a car alarm call it already made: the police know - no witness
            try
            {
                int[] wd = AppDomain.CurrentDomain.GetData("VI.WantedDirect") as int[];
                if (wd != null && wd.Length > 1 && Math.Abs(unchecked(Environment.TickCount - wd[0])) < 2500)
                {
                    AppDomain.CurrentDomain.SetData("VI.WantedDirect", null);
                    if (witnessCallAt > 0) ClearWitness();
                    pending = 0; applying = w; holdOffUntil = now + 30.0;
                    Log("wanted " + w + " from tracker or alarm - no witness");
                    return;
                }
            }
            catch { }
        }
        if (applying > 0) { if (w >= applying || now > holdOffUntil) applying = 0; else return; }

        if (witnessCallAt > 0)
        {
            // only YOU stop a call: kill the witness or hurt them. A witness who trips, ducks or runs off out of sight (the game
            // can delete a ped far away) still makes it (Nexus: "the call is simply canceled for no apparent reason")
            bool stopped = false;
            try { if (witness != null && witness.Exists()) stopped = !witness.isAlive || Function.Call<bool>("HAS_CHAR_BEEN_DAMAGED_BY_CHAR", witness, me); } catch { }
            if (seenNow) { Report(pl, "seen by police"); return; }
            if (stopped && NextWitness(me)) return;
            if (stopped) { ClearWitness(); pending = 0; Say("The witness never made the call", 3500); Log("witness stopped"); return; }
            if (Placated(witness)) { ClearWitness(); pending = 0; Say("You calmed the witness down. No call", 3500); Log("witness placated by a greet"); return; }
            if (w > 0) { pending = Math.Max(pending, w); SetWanted(pl, 0); }
            if (now >= witnessCallAt) { Report(pl, "witness called"); }
            return;
        }

        if (w > 0 && lastWanted <= 0 && !mission && now > holdOffUntil)
        {
            // (w1652) nearestCop is only measured while he is wanted (ScanPolice returns early when calm): at the frame the stars
            // come it was still 999 - three cops 2 m away, "crime unseen", the star taken off, and the cops (already told to
            // attack by the game) shot a man with no stars dead. The cops round him are counted now, at the crime itself.
            float copNow = nearestCop;
            try { foreach (Ped cp in World.GetPeds(me.Position, 25f)) { if (cp == null || !cp.Exists() || cp == me || !cp.isAlive || !IsCop(cp)) continue; float cd = cp.Position.DistanceTo(me.Position); if (cd < copNow) copNow = cd; } } catch { }
            if (seenNow || now - lastSeen < 3.0 || copNow < 25f) { Log("crime seen by the police themselves (cop " + copNow.ToString("0") + " m)"); return; }      // the police saw it themselves
            // (cams) a real security camera saw it: inside (a bank, a shop, a lobby, a police station: watched cameras) the
            // police are on their way with your description; outside it is footage - your description goes with a witness's call
            int ci = Cctv ? CamSees(me) : -1; camSaw = false;
            if (ci >= 0 && cams[ci].room != 0)
            {
                tellCam = true; tellOutfit = true; outfitSeen = OutfitSig(me); tellFace = true;
                boxLine1 = "You were caught on camera"; boxLine2 = "the police have your description"; boxUntil = now + BoxSeconds;
                Log("crime on camera (" + cams[ci].model + " in this room, " + cams[ci].p.DistanceTo(me.Position).ToString("0") + " m), level " + w); return;
            }
            if (ci >= 0) { camSaw = true; camWhy = cams[ci].model + " " + cams[ci].p.DistanceTo(me.Position).ToString("0") + " m"; Log("crime filmed outside (" + camWhy + ") - the footage goes with a call"); }
            // who really saw it may call: a person who has him in sight, or anyone right next to it; gunfire is heard further
            // (WitnessRange) - through walls too. The more of them, the surer the call (Nexus: "10 NPCs might watch ... yet no
            // one seems to call the police"). (realism 2026-12-03: no more "anyone within 9 m saw it" behind a wall)
            Ped best = null; float bd = WitnessRange; int seen = 0; bool shots = now - lastShotAt < 3.0;
            List<Ped> sawIt = new List<Ped>(); List<float> sawD = new List<float>();
            try
            {
                foreach (Ped p in World.GetPeds(me.Position, WitnessRange))
                {
                    if (p == null || !p.Exists() || p == me || !p.isAlive || IsCop(p) || p.isInVehicle()) continue;
                    float d = p.Position.DistanceTo(me.Position);
                    bool saw = d < 3.5f || shots || Function.Call<bool>("HAS_CHAR_SPOTTED_CHAR", p, me);
                    if (!saw) continue;
                    seen++; if (d < bd) { bd = d; best = p; }
                    sawIt.Add(p); sawD.Add(d);
                }
            }
            catch { }
            if (seen > 0) Log("witnesses: " + seen + (shots ? " (gunshots heard)" : " saw it"));
            pending = w; SetWanted(pl, 0);
            double each = Math.Min(0.95, WitnessChance + 0.25 * (w - 1)), call = 1.0 - Math.Pow(1.0 - each, Math.Max(0, seen));
            if (best == null || rng.NextDouble() > call)
            {
                // (2026-11-28) the game itself putting the same stars straight back (a restricted area, a script): the 3rd time
                // in a row within 3 s of the last drop it is not a crime nobody saw - keep it (else the stars, the minimap's
                // police colour and the search zone blinked every second, run mm1)
                if (now - unseenAt < 3.0 && w == unseenLevel) unseenRepeat++; else unseenRepeat = 1;
                unseenAt = now; unseenLevel = w;
                if (unseenRepeat >= 3) { unseenRepeat = 0; pending = 0; applying = w; holdOffUntil = now + 30.0; SetWanted(pl, w); Log("crime unseen x3 at level " + w + " - the game's own wanted level, kept"); return; }
                pending = 0; holdOffUntil = now + 1.0; Log("crime unseen (level " + w + ", " + seen + " saw it)");
                return;
            }
            // (1209) the nearest calls; up to three more who saw it wait to take over. A crowd calls sooner (4+ people: x0.75, 8+: x0.6)
            backups.Clear();
            for (int k = 0; k < 3; k++) { int bi = -1; for (int i = 0; i < sawIt.Count; i++) if (sawIt[i] != best && !backups.Contains(sawIt[i]) && (bi < 0 || sawD[i] < sawD[bi])) bi = i; if (bi >= 0) backups.Add(sawIt[bi]); }
            double crowd = seen >= 8 ? 0.6 : seen >= 4 ? 0.75 : 1.0;
            witness = best; witnessStart = now; witnessCallAt = now + (WitnessMin + rng.NextDouble() * (WitnessMax - WitnessMin)) * crowd;
            try { witnessBlip = witness.AttachBlip(); witnessBlip.Color = BlipColor.Yellow; witnessBlip.Scale = 0.7f; } catch { }
            try { Function.Call("TASK_USE_MOBILE_PHONE", witness, true); } catch { }
            Log("witness calling, level " + w + ", in " + (witnessCallAt - now).ToString("0.0") + " s (" + backups.Count + " more saw it)");
        }
    }
    void SetWanted(Player pl, int level)
    {
        try
        {
            if (level <= 0) Function.Call("CLEAR_WANTED_LEVEL", pl);
            else { Function.Call("ALTER_WANTED_LEVEL", pl, level); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", pl); }
        } catch (Exception ex) { if (errs++ < 20) Log("wanted: " + ex.Message); }
    }
    void Report(Player pl, string why)
    {
        int lv = Math.Max(1, pending);
        ClearWitness(); pending = 0; applying = lv; holdOffUntil = now + 2.0;
        if (camSaw) { camSaw = false; tellCam = true; tellOutfit = true; try { outfitSeen = OutfitSig(pl.Character); } catch { } tellFace = true; boxLine1 = "Reported, with camera footage"; boxLine2 = "the police have your description"; boxUntil = now + BoxSeconds; Log("the call comes with camera footage (" + camWhy + ")"); }      // (cams)
        SetWanted(pl, lv);
        Log("crime reported (" + why + "), level " + lv);
    }
    // (1209) the caller was silenced: the next witness still near and unhurt takes over with a shorter call
    bool NextWitness(Ped me)
    {
        Ped next = null;
        foreach (Ped b in backups)
        {
            try { if (b != null && b.Exists() && b.isAlive && !b.isInVehicle() && b.Position.DistanceTo(me.Position) < 45f && !Function.Call<bool>("HAS_CHAR_BEEN_DAMAGED_BY_CHAR", b, me)) { next = b; break; } } catch { }
        }
        if (next == null) return false;
        List<Ped> rest = new List<Ped>(backups); rest.Remove(next);
        double left = Math.Max(5.0, Math.Min(10.0, witnessCallAt - now));
        ClearWitness(); backups.AddRange(rest);
        witness = next; witnessStart = now; witnessCallAt = now + left;
        try { witnessBlip = witness.AttachBlip(); witnessBlip.Color = BlipColor.Yellow; witnessBlip.Scale = 0.7f; } catch { }
        try { Function.Call("TASK_USE_MOBILE_PHONE", witness, true); } catch { }
        Say("Another witness is calling the police", 3500); Log("witness stopped - another one takes the call, in " + left.ToString("0.0") + " s (" + rest.Count + " left)");
        return true;
    }
    void ClearWitness()
    {
        backups.Clear();
        try { if (witnessBlip != null && witnessBlip.Exists()) witnessBlip.Delete(); } catch { }
        try { if (witness != null && witness.Exists()) Function.Call("TASK_USE_MOBILE_PHONE", witness, false); } catch { }
        witnessBlip = null; witness = null; witnessCallAt = -1;
    }
    bool Placated(Ped w)
    {
        try
        {
            if (w == null || !w.Exists()) return false;
            object at = AppDomain.CurrentDomain.GetData("VI.GreetedAt"), pos = AppDomain.CurrentDomain.GetData("VI.Greeted");
            if (!(at is int) || !(pos is float[])) return false;
            if (Math.Abs(unchecked(Environment.TickCount - (int)at)) > 3000) return false;
            float[] g = (float[])pos; Vector3 p = w.Position; float dx = p.X - g[0], dy = p.Y - g[1], dz = p.Z - g[2];
            return dx * dx + dy * dy + dz * dz < 4f;
        }
        catch { return false; }
    }
    void Post(string title, string text) { if (miniMap) { try { AppDomain.CurrentDomain.SetData("VI.Notice", title + "|" + text); AppDomain.CurrentDomain.SetData("VI.NoticeAt", Environment.TickCount); return; } catch { } } Say(title + ": " + text, 4500); }
    bool InHeatZone(Ped me)
    {
        if (!Zones || heatR <= 0f) return true;
        try { Vector3 p = me.Position; float dx = p.X - heatC.X, dy = p.Y - heatC.Y; return dx * dx + dy * dy < heatR * heatR; } catch { return true; }
    }
    // GTA 6's police zones: while they search, a white ring round where they last saw you - out of it unseen and they lose
    // you; after you got away, the red HEAT zone where cops know your description (a red ring once you no longer match)
    void PoliceZone(Player pl, Ped me)
    {
        int kind = 0; float r = 0f; Vector3 c = Vector3.Zero;
        if (Zones && forceState == 0)
        {
            if (wanted > 0 && (state == 2 || state == 3 || state == 5))
            {
                c = seenPos; r = ZoneBase + ZonePerStar * wanted; kind = 1;
                Vector3 mp = me.Position; float dx = mp.X - c.X, dy = mp.Y - c.Y; bool outside = dx * dx + dy * dy > r * r;
                if (outside && !seenNow && !surrendering && !gMission && nearestCop > 35f) { if (outsideSince < 0) outsideSince = now; }
                else outsideSince = -1;
                if (outsideSince > 0 && now - outsideSince > ZoneEscape)
                {
                    Log("left the search area unseen (" + r.ToString("0") + " m zone)"); outsideSince = -1; unseenSince = -1; SetWanted(pl, 0);
                }
            }
            else
            {
                outsideSince = -1;
                if (wanted <= 0 && memOn && pending <= 0 && heatR > 0f) { c = heatC; r = heatR; kind = state == 6 ? 3 : 2; }
            }
        }
        if (kind != zoneKindLog) { zoneKindLog = kind; Log("police zone: " + (kind == 0 ? "none" : kind == 1 ? "search" : kind == 2 ? "heat" : "area alert") + (kind > 0 ? " r " + r.ToString("0") + " m at " + c.X.ToString("0") + " " + c.Y.ToString("0") : "")); }
        if (miniMap && zoneApi) { try { MM_Zone(c.X, c.Y, r, kind, kind > 0 ? 1f : 0f); } catch (Exception ex) { zoneApi = false; Log("MM_Zone: " + ex.Message); } }
    }
    // a save at a safehouse skips hours (GTA 6: "after going to bed, the cops weren't looking for me anymore")
    void SleepCheck()
    {
        if (now - clockAt < 1.0) return; clockAt = now;
        int m;
        try { GTA.Native.Pointer h = typeof(int), mi = typeof(int); Function.Call("GET_TIME_OF_DAY", h, mi); m = (int)h * 60 + (int)mi; } catch { return; }
        if (clockLast >= 0)
        {
            int d = (m - clockLast + 1440) % 1440;
            if (d >= 120 && d < 1380 && memOn) { memOn = false; heatClearedAt = now; Log("slept (" + d + " game min skipped): heat cleared"); }
        }
        clockLast = m;
    }
    // GTA 6: busted = every dollar you carry is gone; the bank keeps its money. Only once the arrest really happened
    // (he is moved to the station or the game took money), not while VI Bank's card holds bank money in the wallet
    void BustedCashCheck(Player pl, Ped me)
    {
        if (gArrested) { if (arrestSeen < 0) { arrestSeen = now; try { cashAtArrest = pl.Money; arrestPos = me.Position; } catch { cashAtArrest = -1; } } arrestOffAt = -1; return; }
        if (arrestSeen < 0) return;
        bool alive = false; try { alive = me.isAlive; } catch { }
        if (!alive || !gControl) { arrestOffAt = -1; if (now - arrestSeen > 180) arrestSeen = -1; return; }
        if (arrestOffAt < 0) { arrestOffAt = now; return; }
        if (now - arrestOffAt < 3.0) return;
        arrestSeen = -1; arrestOffAt = -1;
        int cash = 0; try { cash = pl.Money; } catch { return; }
        float moved = 0f; try { moved = (me.Position - arrestPos).Length(); } catch { }
        bool done = moved > 40f || (cashAtArrest >= 0 && cash < cashAtArrest);
        bool card = false; try { object cd = AppDomain.CurrentDomain.GetData("VIBank.Card"); card = cd is long && (long)cd > 0; } catch { }
        if (!done || cash <= 0 || card) { Log("arrest ended: moved " + moved.ToString("0") + " m, cash " + cash + (card ? " (card in use)" : "") + " - nothing taken"); return; }
        try { pl.Money = 0; } catch { return; }
        Post("{sys:g6_police}Busted", "You lost $" + cash.ToString("N0", CultureInfo.InvariantCulture) + " cash. Your bank balance is safe");      // (patch_popups) GTA 6 system card
        Log("busted: lost $" + cash + " carried (had $" + cashAtArrest + " at the arrest, moved " + moved.ToString("0") + " m)");
    }
    // GTA 6: openly carrying a gun in front of the police gets a warning first; still out CarrySeconds later, or drawn
    // again in front of them within a minute, and it is a star
    void OpenCarryCheck(Player pl, Ped me, bool copClose)
    {
        if (!OpenCarry || wanted > 0 || pending > 0 || forceState > 0) { carrySeenSince = -1; return; }
        bool inCar = false; try { inCar = InCar(me); } catch { }
        if (!copClose || inCar || gMission || !Armed(me)) { carrySeenSince = -1; return; }
        if (carrySeenSince < 0) carrySeenSince = now;
        if (now - carryWarnAt > 60)
        {
            carryWarnAt = now; carrySeenSince = now; Say("A cop saw your weapon. Put it away", 3500); Log("open carry: warned (cop " + seerDist.ToString("0") + " m)"); return;
        }
        float need = carrySeenSince <= carryWarnAt + 0.01 ? CarrySeconds : 1.5f;
        if (now - carrySeenSince < need) return;
        carrySeenSince = -1; carryWarnAt = -999; recogCooldown = now + RecogniseCooldown; holdOffUntil = now + 2.0; applying = 1;
        SetWanted(pl, 1); lastSeen = now; everSeen = true; gunTime = now; seenPos = me.Position;
        boxLine1 = "You ignored a police warning"; boxLine2 = "armed in public"; boxUntil = now + BoxSeconds;
        Log("open carry: one star");
    }
    // (police stop 2026-12-03) the user: "when we got guns on our back or the one in the leg, if we walk pass by cops they notice
    // and start interrogating and try to arrest you if you resist". A cop on foot who has seen a gun on his body (VI Sling's
    // "VISling.Seen") for StopSeeSecs walks up: "Stop right there". By him he asks about it: hold E (hands up) and he checks
    // you - a rifle, shotgun or SMG: a warning, move along; a rocket launcher: under arrest (the game's own arrest). Walking
    // off, running, getting in a car, drawing a gun or ignoring him for StopComplySecs is resisting: a star, the game's police
    // then come to arrest you. One stop every StopCooldown seconds. A gun in his HAND is OpenCarryCheck's warning.
    Ped stopCop, stopCand; int stopSt; bool stopHeavy, testComply; double stopAt, stopSeenSince = -1, stopNextAt, stopTaskAt, stopHoldAt = -1, stopHelpAt;
    Vector3 stopPos; string stopWhat = ""; string[] sayQ; int sayI; Ped sayP;
    int SlungCount() { int l, s, h; Slung(out l, out s, out h); return l + s + h; }
    void Slung(out int lg, out int sm, out int hv)
    {
        lg = sm = hv = 0;
        try { int[] a = AppDomain.CurrentDomain.GetData("VISling.Seen") as int[]; if (a != null && a.Length > 3 && Math.Abs(unchecked(Environment.TickCount - a[0])) < 1000) { lg = a[1]; sm = a[2]; hv = a[3]; } } catch { }
    }
    static bool Ok(Ped p) { try { return p != null && p.Exists(); } catch { return false; } }
    // the cop's own voice: the first of these speech contexts his voice has (logged, so a run shows which ones IV knows)
    void CopSay(Ped p, params string[] ctx) { sayP = p; sayQ = ctx; sayI = 0; }
    void SayTick()
    {
        if (sayQ == null) return;
        if (!Ok(sayP)) { sayQ = null; return; }
        bool playing = false; try { playing = Function.Call<bool>("IS_AMBIENT_SPEECH_PLAYING", sayP); } catch { }
        if (playing && sayI > 0) { Log("police stop: the cop says " + sayQ[sayI - 1]); sayQ = null; return; }
        if (sayI >= sayQ.Length) { Log("police stop: no speech for " + string.Join("/", sayQ)); sayQ = null; return; }
        try { Function.Call("SAY_AMBIENT_SPEECH", sayP, sayQ[sayI], 1, 1, 0); } catch { }
        sayI++;
    }
    void HelpQ(double secs, string key, string text)
    {
        try { string q = AppDomain.CurrentDomain.GetData("VI.HelpQ") as string; AppDomain.CurrentDomain.SetData("VI.HelpQ", (q ?? "") + secs.ToString("0.0", CultureInfo.InvariantCulture) + "|" + key + "|" + text + "\n"); } catch { }
    }
    void CopTo(Ped cop, Ped me, bool hurry)
    {      // a step short of him, on his side of the cop
        Vector3 mp = me.Position, cp = cop.Position, dv = cp - mp; float dl = dv.Length();
        Vector3 t = dl > 0.1f ? mp + dv * (1.6f / dl) : mp;
        try { Function.Call("TASK_GO_STRAIGHT_TO_COORD", cop, t.X, t.Y, t.Z, hurry ? 3 : 2, 4000); } catch { }
        stopTaskAt = now;
    }
    void CopRelease()
    {
        if (Ok(stopCop)) { try { Function.Call("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", stopCop, false); } catch { } }
    }
    void StopEnd(string why, double cooldown)
    {
        CopRelease();
        if (Ok(stopCop) && stopSt < 4) { try { Function.Call("CLEAR_CHAR_TASKS", stopCop); } catch { } }
        stopSt = 0; stopCop = null; stopSeenSince = -1; stopHoldAt = -1; testComply = false; stopNextAt = now + cooldown;
        Log("police stop: ended - " + why);
    }
    void StopResist(Player pl, Ped me, string why, int level)
    {
        CopRelease(); sayQ = null;
        if (Ok(stopCop)) { try { Function.Call("CLEAR_CHAR_TASKS", stopCop); } catch { } CopSay(stopCop, "CHASE_IN_FOOT", "CHASED", "GENERIC_INSULT"); }
        stopSt = 0; stopCop = null; stopSeenSince = -1; stopHoldAt = -1; testComply = false; stopNextAt = now + StopCooldown;
        recogCooldown = now + RecogniseCooldown; holdOffUntil = now + 2.0; applying = level; carrySeenSince = -1; carryWarnAt = -999;
        SetWanted(pl, level); lastSeen = now; everSeen = true; seenPos = me.Position;
        boxLine1 = "You resisted the police"; boxLine2 = why; boxUntil = now + BoxSeconds;
        Log("police stop: resisted (" + why + ") - " + level + " star" + (level > 1 ? "s" : ""));
    }
    void CopStop(Player pl, Ped me)
    {
        SayTick();
        if (stopSt == 0)
        {
            if (!CopStops || wanted > 0 || pending > 0 || forceState > 0 || gMission || gArrested || surrendering || now < stopNextAt || witnessCallAt > 0) { stopSeenSince = -1; return; }
            int lg, sm, hv; Slung(out lg, out sm, out hv);
            bool inCar = true; try { inCar = InCar(me); } catch { }
            if (lg + sm + hv == 0 || inCar || !Ok(stopCand) || Armed(me)) { stopSeenSince = -1; return; }
            if (stopSeenSince < 0) { stopSeenSince = now; return; }
            if (now - stopSeenSince < StopSeeSecs) return;
            stopCop = stopCand; stopSt = 1; stopAt = now; stopPos = me.Position; stopHeavy = hv > 0;
            stopWhat = hv > 0 ? "the rocket launcher" : lg > 1 ? "the rifles" : lg > 0 ? "the rifle" : "the SMG";
            try { Function.Call("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", stopCop, true); } catch { }
            CopTo(stopCop, me, false);
            CopSay(stopCop, "SPOT_SUSPECT", "SUSPECT_SPOTTED", "COP_SEES_WEAPON", "STOP_ON_FOOT", "GENERIC_HI");
            Say("Police: Hey! You there, stop right there.", 3500);
            Log("police stop: a cop " + stopCop.Position.DistanceTo(me.Position).ToString("0.0") + " m away saw " + stopWhat + " (" + lg + " long, " + sm + " SMG, " + hv + " RPG)");
            return;
        }
        bool copOk = Ok(stopCop); try { copOk = copOk && stopCop.isAlive && !stopCop.isInVehicle(); } catch { copOk = false; }
        if (!copOk || gMission || (gArrested && stopSt < 4)) { StopEnd(copOk ? "a mission / an arrest" : "the cop is gone", 30); return; }
        if (stopSt == 4) { if (gArrested || wanted <= 0 || now - stopAt > 25) StopEnd("arrest", StopCooldown); return; }
        float d = 99f, sp = 0f; bool inV = false;
        try { d = stopCop.Position.DistanceTo(me.Position); sp = me.Velocity.Length(); inV = InCar(me); } catch { }
        if (wanted > 0) { StopEnd("wanted for something else", StopCooldown); return; }
        // resisting
        if (inV) { StopResist(pl, me, "drove off from a police stop", 1); return; }
        if (Armed(me)) { StopResist(pl, me, "pulled a gun on the police", 2); return; }
        if (sp > 4.6f && now - stopAt > 0.8 && stopSt != 3) { StopResist(pl, me, "ran from the police", 1); return; }
        if (me.Position.DistanceTo(stopPos) > 14f) { StopResist(pl, me, "walked away from a police stop", 1); return; }
        switch (stopSt)
        {
            case 1:      // he walks up (he follows if you keep walking; he jogs once you are 6 m off)
                if (d < 2.8f)
                {
                    stopSt = 2; stopAt = now; stopPos = me.Position;
                    try { Function.Call("TASK_TURN_CHAR_TO_FACE_CHAR", stopCop, me); } catch { }
                    CopSay(stopCop, "COP_SEES_WEAPON", "DRAW_GUN", "GENERIC_INSULT");
                    Say("Police: What's with " + stopWhat + "? Keep your hands where I can see them.", 4500);
                    Log("police stop: questioning");
                }
                else if (now - stopAt > 25) StopEnd("the cop never got to him", 60);
                else if (now - stopTaskAt > 1.2) CopTo(stopCop, me, d > 6f);
                break;
            case 2:      // the order: hands up (hold E) within StopComplySecs
                if (now - stopHelpAt > 0.25) { stopHelpAt = now; HelpQ(0.5, "E", "Hold to put your hands up for the police"); }
                if (KeyHeld(SurrenderKey) || testComply)
                {
                    if (stopHoldAt < 0) stopHoldAt = now;
                    if (now - stopHoldAt >= 0.6 || testComply)
                    {
                        testComply = false; stopHoldAt = -1; stopSt = 3; stopAt = now;
                        try { Function.Call("TASK_HANDS_UP", me, 9000); } catch { }
                        try { Function.Call("TASK_TURN_CHAR_TO_FACE_CHAR", stopCop, me); } catch { }
                        Say("Police: Stay still. I'm going to check you.", 3500);
                        Log("police stop: hands up");
                    }
                }
                else
                {
                    stopHoldAt = -1;
                    if (now - stopAt > StopComplySecs) { StopResist(pl, me, "ignored a police order", 1); return; }
                    if (now - stopTaskAt > 1.5 && d > 2.6f) CopTo(stopCop, me, d > 6f);
                }
                break;
            case 3:      // the check: a few seconds with his hands up
                if (sp > 2.8f && now - stopAt > 1.0) { StopResist(pl, me, "bolted during a police check", 1); return; }
                if (now - stopAt < 5.5) break;
                if (stopHeavy)
                {      // a rocket launcher in the street: under arrest - the game's own arrest takes it from here
                    CopRelease(); stopSt = 4; stopAt = now;
                    CopSay(stopCop, "ARREST_PLAYER", "SURRENDER", "GENERIC_INSULT");
                    Say("Police: A rocket launcher? You're under arrest.", 4000);
                    recogCooldown = now + RecogniseCooldown; holdOffUntil = now + 2.0; applying = 1;
                    SetWanted(pl, 1); lastSeen = now; everSeen = true; seenPos = me.Position;
                    surrendering = true; surrenderAt = now; surrenderLevel = 1; surrenderCooldown = now + 10;
                    try { Function.Call("TASK_HANDS_UP", me, 12000); } catch { }
                    boxLine1 = "Under arrest"; boxLine2 = "carrying a rocket launcher"; boxUntil = now + BoxSeconds;
                    Log("police stop: rocket launcher - arrest");
                }
                else
                {
                    CopSay(stopCop, "GENERIC_BYE", "GENERIC_HI");
                    Say("Police: Alright, you're clear. Keep it slung and move along.", 4000);
                    StopEnd("let go with a warning", StopCooldown);
                }
                break;
        }
    }
    // (patch_popups) with VI Minimap: GTA 6's top-left help box for the time asked; the game's subtitle line without it
    void Say(string s, int ms)
    {
        if (miniMap) { HelpMsg hm = new HelpMsg(); hm.key = ""; hm.text = s; hm.until = now + ms / 1000.0; helpMsgs.Add(hm); while (helpMsgs.Count > 4) helpMsgs.RemoveAt(0); Log("help: " + s); return; }
        try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", s, ms, 1); } catch { }
    }

    // hold E near a cop who can see you: hands up, the game's own arrest follows at one star
    void Surrendering(Player pl, Ped me)
    {
        if (!Surrender) return;
        if (surrendering)
        {
            bool busted = false; try { busted = Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { }
            float sp = 0f; try { sp = me.Velocity.Length(); } catch { }
            if (busted || pl.WantedLevel <= 0) { surrendering = false; return; }
            if (now - surrenderAt > 1.5 && sp > 3.5f) { surrendering = false; SetWanted(pl, surrenderLevel); Say("You bolted", 2500); return; }
            if (now - surrenderAt > 15) { surrendering = false; SetWanted(pl, surrenderLevel); }
            return;
        }
        bool can = wanted > 0 && !InCar(me) && (seenNow || now - lastSeen < SightHold) && nearestCop < 18f;
        if (!can || now < surrenderCooldown || !(KeyHeld(SurrenderKey) || testSurrender)) { eDown = -1; return; }
        if (eDown < 0) eDown = now;
        if (now - eDown < 0.8) return;
        // (2026-12-09) GTA 6's criminal profile: from Psycho on, the cops do not let you surrender (VI Skills publishes the tier)
        int prof = 0; try { object po = AppDomain.CurrentDomain.GetData("VISkills.profile"); if (po is int) prof = (int)po; } catch { }
        if (prof >= 3) { eDown = -1; surrenderCooldown = now + 4; testSurrender = false; Say(prof >= 4 ? "Irredeemable: the cops won't take your surrender" : "Psycho: the cops won't take your surrender", 3000); Log("surrender refused: criminal profile " + prof); return; }
        eDown = -1; surrendering = true; surrenderAt = now; surrenderLevel = pl.WantedLevel; surrenderCooldown = now + 10; testSurrender = false;
        try { Function.Call("TASK_HANDS_UP", me, 12000); } catch { }
        if (surrenderLevel > 1) SetWanted(pl, 1);
        Log("surrender at level " + surrenderLevel);
    }

    // VI Skills' Stamina level: 7 + 16 x level / 100 seconds of sprint (their StaminaBaseSeconds / StaminaBonusSeconds)
    // with VI Skills the stamina skill sets the length (7 s untrained .. 23 s maxed at the default StaminaSeconds = 12), scaled
    // by the player's own StaminaSeconds (Nexus: Roforme's StaminaSeconds = 30 was ignored while VI Skills was installed)
    float SprintSeconds()
    {
        float s = StaminaSeconds;
        try { object o = AppDomain.CurrentDomain.GetData("VISkills.stamina"); if (o is int) s = (7f + 16f * (int)o / 100f) * StaminaSeconds / 12f; } catch { }
        try { object m = AppDomain.CurrentDomain.GetData("VIBody.sprintMul"); if (m is float) s *= Math.Max(0.5f, Math.Min(2f, (float)m)); } catch { }      // GTA 6 bundle VI Body: tired / a soda / overweight
        return s;
    }
    [StructLayout(LayoutKind.Sequential)] struct XPad { public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [StructLayout(LayoutKind.Sequential)] struct XState { public uint packet; public XPad pad; }
    [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetState(uint index, out XState st);
    bool padBroken; int padSlot = -1; double padScanAt, sprintIntentAt = -99;
    // the Sprint key, or A on the first connected controller (an empty slot is slow to ask: the others are scanned every 2 s)
    bool SprintHeld()
    {
        bool k = false; try { k = Game.isGameKeyPressed(GameKey.Sprint); } catch { }
        if (k || padBroken) return k;
        try
        {
            XState st;
            if (padSlot >= 0 && XInputGetState((uint)padSlot, out st) == 0) return (st.pad.buttons & 0x1000) != 0;
            padSlot = -1;
            if (now >= padScanAt) { padScanAt = now + 2.0; for (uint i = 0; i < 4; i++) if (XInputGetState(i, out st) == 0) { padSlot = (int)i; return (st.pad.buttons & 0x1000) != 0; } }
        }
        catch { padBroken = true; }
        return false;
    }
    int stockHides; double windAt; bool neverTired, tiredErr, sprintLog; double tiredAt, sprintLogAt;
    void Breath(Player pl, Ped me)
    {
        // the game keeps its own hidden sprint energy (slower to refill): with two clocks Niko slowed down while the bar
        // was still full (Roforme). While the bar is on it is the only one: the game never tires him, the bar does.
        if (Stamina && Enabled) { if (now >= tiredAt) { tiredAt = now + 1.0; try { Function.Call("SET_PLAYER_NEVER_GETS_TIRED", pl, true); if (!neverTired) { Log("sprint: the bar owns it (game tiredness off)"); if (!winded) Function.Call("DISABLE_PLAYER_SPRINT", pl, false); } neverTired = true; } catch (Exception ex) { if (!tiredErr) { tiredErr = true; Log("never-tired: " + ex.Message); } } } }
        else if (neverTired) { neverTired = false; try { Function.Call("SET_PLAYER_NEVER_GETS_TIRED", pl, false); if (winded) { winded = false; Function.Call("DISABLE_PLAYER_SPRINT", pl, false); } } catch { } Log("sprint: back to the game's own tiredness"); }
        if (!Stamina) return;
        // a held sprint runs at ~5.1 m/s, under SprintSpeed (tests rf4/rf5, 2026-11-17): the bar never drained while the game
        // tired him (Roforme). Sprinting = the Sprint key or the pad's A (latched 0.35 s, for tapping) while moving faster
        // than a walk; the old speed rule stays for anything faster. Winded, the game blocks sprint: that is not a sprint.
        if (SprintHeld()) sprintIntentAt = now;
        bool running = false;
        try { float sp = me.Velocity.Length(); running = !winded && !InCar(me) && !me.isRagdoll && me.isAlive && sp > JogTop && !Function.Call<bool>("IS_CHAR_IN_AIR", me); } catch { }
        // (1209, Nexus P4 'jogging drains the stamina') a held Sprint key is GTA IV's jog (~5.1 m/s): it drained the bar like a
        // sprint. GTA 6 (and V) tire you only on a real sprint (tapped: ~7.4 m/s). The game's own tiredness is off while the bar
        // owns it (above), so the jog cannot be tired by a second clock either. JogTop = the fastest a jog goes (6.2 m/s).
        if (running) { stamina -= dt / SprintSeconds(); lastSprint = now; }
        else if (now - lastSprint > StaminaDelay) stamina += dt / StaminaRefill;
        stamina = Clamp01(stamina);
        bool was = winded;
        if (stamina <= 0.001f) winded = true; else if (stamina >= WindedUntil) winded = false;
        if (winded != was || (winded && now >= windAt)) { windAt = now + 1.0; try { Function.Call("DISABLE_PLAYER_SPRINT", pl, winded); } catch { } }     // held while winded (another script could switch sprint back on)
        if (sprintLog && now >= sprintLogAt) { sprintLogAt = now + 0.5; float sp = -1f; try { sp = me.Velocity.Length(); } catch { } Log("sprint: bar " + stamina.ToString("0.00", CultureInfo.InvariantCulture) + " speed " + sp.ToString("0.0", CultureInfo.InvariantCulture) + (running ? " running" : "") + (winded ? " WINDED" : "") + " hides " + stockHides); }
    }

    // ------------------------------------------------------------------ drawing
    float DrawStars(float top)
    {
        // GTA 6: no stars while a witness is still on the phone; after an escape one red HEAT star while the police still
        // have a description (police memory)
        int n = wanted > 0 ? wanted : (memOn && pending <= 0 ? 1 : 0);
        float size = (miniMap ? 16.5f : 19f) / 720f, pitch = 22.6f / 1280f, x0 = 1170f / 1280f, cy = top + size * 0.5f;
        if (miniMap)
        {
            float fd = n > 0 ? 1f : Clamp01((float)(starsShownUntil - now) / 0.6f);
            try { MM_Stars(n, state, top * 720f, fd); } catch (Exception ex) { miniMap = false; Log("MM_Stars: " + ex.Message); }
            return fd > 0.01f ? top + (16.5f + 7f) / 720f : top;
        }
        if (n <= 0 && now > starsShownUntil) return top;
        float fade = n > 0 ? 1f : Clamp01((float)(starsShownUntil - now) / 0.6f);
        for (int i = 0; i < 6; i++)
        {
            float cx = x0 - i * pitch;
            bool lit = i < n;
            if (!lit) { Sq(tStar, cx, cy, size, 138, 138, 138, (int)(120 * fade)); continue; }
            int r = 245, g = 245, b = 245, a = 255; int tex = tStar;
            if (state == 2) { a = ((int)(now * 2.5) & 1) == 0 ? 255 : 70; }
            else if (state == 3) { tex = tStarH; }
            else if (state == 4) { r = 178; g = 44; b = 50; }                       // heat: solid dark red
            else if (state == 5) { r = 150; g = 150; b = 154; }                     // visual lost: solid grey
            else if (state == 6) { r = 190; g = 52; b = 58; tex = tStarH; }        // area alert: red outline
            Sq(tStar, cx + 0.0007f, cy + 0.0012f, size, 0, 0, 0, (int)(a * 0.45f * fade));
            Sq(tex, cx, cy, size, r, g, b, (int)(a * fade));
        }
        return top + size + 7f / 720f;
    }

    static readonly string[] TellIcon = { "ic_cam", "ic_gun", "sg_hanger", "ic_face", "sg_car" };      // (w1643) GTA 6: a hanger for the outfit, a car for the vehicle
    readonly System.Text.StringBuilder hudUi = new System.Text.StringBuilder();
    static string Nf(float v) { return v.ToString("0.##", CultureInfo.InvariantCulture); }
    bool hadUi4;
    void UiFlush4() {
        // When the final chip vanishes, do not leave its 300 ms native copy over the next row.
        if (hudUi.Length == 0 && !hadUi4) return;
        hadUi4 = hudUi.Length != 0;
        try { MM_UI(4, hudUi.ToString()); } catch { miniMap = false; }
        hudUi.Length = 0;
    }
    float robTop;
    bool weaponDrawn, hadWeapon;
    readonly int[] robLayout = new int[4];
    static bool CameraActive()
    {
        object stamp = AppDomain.CurrentDomain.GetData("VI.RobCamera");
        return stamp is int && unchecked((uint)(Environment.TickCount - (int)stamp)) < 300u;
    }
    void PublishRobLayout()
    {
        // [heartbeat, first free row in height-scaled 720 units, native wallet delta, aspect correction x1000]. Expires on script reload.
        robLayout[1] = scopeHud || menuOpen ? -1 : StockHud ? Math.Max(159,(int)Math.Ceiling(robTop)) : (int)Math.Ceiling(robTop);
        robLayout[3] = aspect > .8f && aspect < 6f ? (int)Math.Round(16000.0 / (9.0 * aspect)) : 1000;
        robLayout[0] = Environment.TickCount;
        AppDomain.CurrentDomain.SetData("VI.RobLayout", robLayout);
    }
    float DrawTells(float top, bool policeRow, bool localCamera)
    {
        if (miniMap)
        {
            // red discs with white icons under the stars, right-aligned with them (their tells row)
            float td = 21f, tpitch = 22f, tx = 10.5f, tcy = top * 720f + td * 0.5f; bool tany = false;      // tx: units in from the edge
            for (int i = 4; i >= 0; i--)
            {
                if (!(policeRow && tellLit[i]) && !(i == 0 && localCamera)) continue; tany = true;
                hudUi.Append("S R").Append(Nf(tx)).Append(' ').Append(Nf(tcy)).Append(' ').Append(Nf(td)).Append(" 150 30 38 0.92|disc\n");
                hudUi.Append("S R").Append(Nf(tx)).Append(' ').Append(Nf(tcy)).Append(' ').Append(Nf(td * 0.62f)).Append(" 255 255 255 0.95|").Append(TellIcon[i]).Append("\n");
                tx += tpitch;
            }
            return tany ? top + (td + 6f) / 720f : top;
        }
        int[] icons = { tCam, tGun, tShirt, tFace, tPlate };
        float d = 21f / 720f, pitch = 22f / 1280f, x = 1180f / 1280f, cy = top + d * 0.5f; bool any = false;
        for (int i = 4; i >= 0; i--)
        {
            if (!tellLit[i]) continue;
            any = true;
            Sq(tDisc, x, cy, d, 150, 30, 38, 235);
            Sq(icons[i], x, cy, d * 0.66f, 255, 255, 255, 240);
            x -= pitch;
        }
        return any ? top + d + 6f / 720f : top;
    }

    void DrawMoneyAmmo(Player pl, Ped me, float top)
    {
        int money; try { money = pl.Money; } catch { return; }
        long walletNow = money, bankNow = 0;
        if (miniMap) bankNow = BankBalance(money, out walletNow);
        if (miniMap)
        {
            long total = walletNow + bankNow;                                   // shown wallet + shown bank (VI Bank counts a card visit's float in the bank row)
            if (now < 5) lastTotal = -1;                                    // the scripts are still starting: no popups
            if (lastTotal >= 0 && total != lastTotal)
            {
                ObserveChange(total-lastTotal);
            }
            lastTotal = total;
        }
        else if (lastMoney >= 0 && money != lastMoney) { moneyDelta = money - lastMoney; deltaUntil = now + 2.6; moneyUntil = now + 4.5; }
        lastMoney = money;
        float right = 1188f / 1280f, y = top;
        bool armed = Armed(me);
        if (miniMap)
        {
            float al = now < moneyUntil || inShop || menuOpen || KeyHeld(0x5A) ? 1f : 0f; moneyA += (al - moneyA) * 0.18f;
            float da = now < deltaUntil ? Clamp01((float)(deltaUntil - now) / 0.8f) : 0f;
            try { SendMoney(walletNow, bankNow, top * 720f, moneyA, moneyDelta, da); } catch (Exception ex) { miniMap = false; Log("MM_Money: " + ex.Message); }
            if ((moneyA > 0.05f || da > 0f) && now > moneyLogAt) { moneyLogAt = now + 2; Log("money rows: wallet " + walletNow + ", bank " + bankNow + ", a " + moneyA.ToString("0.00") + ", popup " + moneyDelta + " " + da.ToString("0.00") + (inShop ? ", in a shop" : "")); }
            if ((da > 0.01f && moneyDelta != 0) || (miniMap && DrawDealerGains())) robLayout[2] = 1;
            if (moneyA > 0.01f) robTop = top * 720f + 59f;
            if (moneyA > 0.05f) y += (52f + 7f) / 720f * moneyA;
        }
        else if (now < moneyUntil || armed || wanted > 0)
        {
            Text("$" + money.ToString("N0", CultureInfo.InvariantCulture), right, y, TextScale * 1.05f, 2, 139, 224, 154, 235);
            y += 0.030f;
            if (now < deltaUntil)
            {
                bool plus = moneyDelta > 0;
                Text((plus ? "+$" : "-$") + Math.Abs(moneyDelta).ToString("N0", CultureInfo.InvariantCulture), right, y, TextScale * 0.9f, 2, plus ? 139 : 232, plus ? 224 : 90, plus ? 154 : 90, 230);
                y += 0.027f;
            }
        }
        if (miniMap) DrawWeapon(me, y);
        else if (armed)
        {
            try
            {
                GTA.value.Weapon cw = InHand(me);
                int clip = cw.AmmoInClip, total = cw.Ammo;
                string s = total > 20000 ? clip.ToString() : clip + "  " + Math.Max(0, total - clip);
                Text(s, right, y, TextScale * 1.25f, 2, 245, 245, 245, 240);
                y += 0.036f;
                Text(cw.Type.ToString().Replace('_', ' ').ToUpperInvariant(), right, y, TextScale * 0.72f, 2, 200, 200, 204, 200);
            }
            catch { }
        }
    }

    // ---- the weapon: GTA IV's own picture of it (atlas wpn_*) under its ammo, on the column's edge
    static readonly int[] WpnBase = { 1, 2, 3, 4, 5, 7, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18 };
    static readonly int[] WpnE1 = { 2, 11, 21, 22, 24, 26, 27, 28 };           // The Lost and Damned's own
    static readonly int[] WpnE2 = { 9, 21, 29, 30, 31, 32, 33, 34, 35, 36 };   // The Ballad of Gay Tony's own
    int wType = -99, wClip = -1, episodeNow; double wShowUntil, episodeAt, wLogAt; float wA;
    string WpnPic(int t)
    {
        if (now >= episodeAt) { episodeAt = now + 5; try { episodeNow = Function.Call<int>("GET_CURRENT_EPISODE"); } catch { episodeNow = 0; } }
        if (episodeNow == 1 && Array.IndexOf(WpnE1, t) >= 0) return "wpn_e1w" + t;
        if (episodeNow == 2 && Array.IndexOf(WpnE2, t) >= 0) return "wpn_e2w" + t;
        return Array.IndexOf(WpnBase, t) >= 0 ? "wpn_w" + t : null;
    }
    void DrawWeapon(Ped me, float top)
    {
        int t = 0, clip = 0, total = 0; string nm = "";
        try { GTA.value.Weapon cw = InHand(me); t = (int)cw.Type; if (t > 0 && t < 60) { clip = cw.AmmoInClip; total = cw.Ammo; nm = cw.Type.ToString(); } } catch { t = 0; }
        if (t <= 0 || t >= 60 || nm.StartsWith("Misc_")) { wType = t; wA = 0f; return; }      // fists / nothing / (w1649) the phone in his hand - type 46 Misc_Object showed "1 0 MISC OBJECT": no readout
        bool inCar = false; try { inCar = InCar(me); } catch { }
        if (t != wType) { wType = t; wClip = clip; if (!inCar) wShowUntil = now + 3.0; }   // a switch
        if (clip != wClip) { wClip = clip; wShowUntil = now + 3.0; }                // a shot or a reload
        if (inCar)
        {
            if (now >= shotCheckAt) { shotCheckAt = now + 0.2; try { if (Shooting(me)) wShowUntil = now + 3.0; } catch { } }
        }
        else
        {
            bool use = false; try { use = Game.isGameKeyPressed(GameKey.Aim) || Game.isGameKeyPressed(GameKey.Attack); } catch { }
            if (use) wShowUntil = now + 3.0; else if (!AmmoFade || wanted > 0) wShowUntil = Math.Max(wShowUntil, now + 0.3);
        }
        float target = now < wShowUntil ? 1f : 0f; wA += (target - wA) * (target > wA ? 0.30f : 0.10f);
        if (wA < 0.02f) return;
        bool melee = t == 1 || t == 2 || t == 3 || t == 24, thrown = t == 4 || t == 5 || t == 28 || t == 36;
        string pic = WpnPic(t), A = Nf(wA);
        float y0 = top * 720f + 6f;                                      // the slot's top (units)
        var b = new System.Text.StringBuilder();
        if (!melee)
        {
            int reserve = Math.Max(0, total - clip), main = thrown ? total : clip;
            string small = thrown || total > 20000 ? "" : reserve.ToString();
            b.Append("N R0 ").Append(Nf(y0 + 8.5f)).Append(" 17 ").Append(main <= 0 ? "236 96 96 " : "245 245 247 ").Append(A)
             .Append(" 11 ").Append(reserve <= 0 ? "226 104 104 " : "204 206 214 ").Append(A).Append('|').Append(main).Append('|').Append(small).Append('\n');
            y0 += 17f + 9f;
        }
        if (pic != null) b.Append("W R0 ").Append(Nf(y0 + 21f)).Append(" 42 255 255 255 ").Append(A).Append(" 2|").Append(pic).Append('\n');
        else b.Append("T R0 ").Append(Nf(y0 + 5f)).Append(" 8 200 202 210 ").Append(A).Append(" 2|").Append(nm.Replace('_', ' ').ToUpperInvariant()).Append('\n');
        robTop = Math.Max(robTop, y0 + (pic == null ? 10f : 42f) + 5f);
        weaponDrawn = true;
        try { MM_UI(3, b.ToString()); } catch (Exception ex) { if (errs++ < 20) Log("ammo ui: " + ex.Message); }
        if (now > wLogAt) { wLogAt = now + 3; Log("weapon: type " + t + " " + (pic ?? nm) + ", clip " + clip + ", total " + total + ", a " + wA.ToString("0.00")); }
    }

    void DrawBox()
    {
        if (now > boxUntil || wanted <= 0) return;
        float t = (float)(boxUntil - now); float a = Clamp01(t / 0.6f) * Clamp01((float)(BoxSeconds - t) / 0.35f + 0.01f);
        if (miniMap)
        {
            // (2026-12-09) GTA 6's own box (walkthrough p1 1:23:10-1:23:30): VI Minimap's info box (X) - two lines in its words,
            // a star after the first, and under them a dark-red disc for each thing the police know about you
            bool descU = tellLit[2] || tellLit[3] || tellLit[4];
            string m1 = state == 1 || descU ? "The cops are searching for you" : "The police are searching the area";
            string m2 = state == 1 || descU ? "and they have your description" : "for a suspect";
            if (boxLine1 != null) { m1 = boxLine1; m2 = boxLine2; if (t < 0.7f) { boxLine1 = boxLine2 = null; } }
            string st = "{star:108,11,30}";                                              // seen: GTA 6's dark red
            if (state == 2) st = ((int)(now * 2.5) & 1) == 0 ? "{star:58,96,196}" : "{star:30,48,98}";   // lost sight, searching: blue, blinking
            else if (state == 3) st = "{starh:150,152,160}";                             // not called in yet: grey, hollow
            string icx = ""; for (int i = 0; i < 5; i++) if (tellLit[i]) icx += (icx.Length > 0 ? "," : "") + TellIcon[i];
            hudUi.Append("X 14 180 ").Append(Nf(a)).Append('|').Append(icx).Append('|').Append(m1).Append(' ').Append(st);
            if (!string.IsNullOrEmpty(m2)) hudUi.Append('|').Append(m2);
            hudUi.Append('\n');
            return;
        }
        float x = 14f / 1280f, y = 180f / 720f, w = 360f / 1280f, h = 62f / 720f;
        Spr(tBox, x + w * 0.5f, y + h * 0.5f, w, h, 0f, 10, 10, 14, (int)(215 * a));
        Rect(x, y, w * 0.8f, 0.0014f, 255, 255, 255, (int)(40 * a));
        int r = 245, g = 245, b = 245; int tex = tStar; int sa = 255;
        if (state == 2) sa = ((int)(now * 2.5) & 1) == 0 ? 255 : 80; else if (state == 3) tex = tStarH; else if (state == 4) { r = 214; g = 52; b = 58; }
        Sq(tex, x + 22f / 1280f, y + 18f / 720f, 20f / 720f, r, g, b, (int)(sa * a));
        bool desc = tellLit[2] || tellLit[3] || tellLit[4];
        string l1 = state == 1 || desc ? "The cops are searching for you" : "The police are searching the area";
        string l2 = state == 1 || desc ? "and they have your description" : "for a suspect";
        if (boxLine1 != null) { l1 = boxLine1; l2 = boxLine2; if (t < 0.7f) { boxLine1 = boxLine2 = null; } }
        Text(l1, x + 40f / 1280f, y + 5f / 720f, TextScale * 0.92f, 0, 238, 238, 240, (int)(245 * a));
        Text(l2, x + 40f / 1280f, y + 24f / 720f, TextScale * 0.92f, 0, 238, 238, 240, (int)(245 * a));
        int[] icons = { tCam, tGun, tShirt, tFace, tPlate };
        float d = 15f / 720f, cx = x + 46f / 1280f, cy = y + 50f / 720f;
        for (int i = 0; i < 5; i++)
        {
            if (!tellLit[i]) continue;
            Sq(tDisc, cx, cy, d, 150, 30, 38, (int)(235 * a)); Sq(icons[i], cx, cy, d * 0.66f, 255, 255, 255, (int)(240 * a));
            cx += 18f / 1280f;
        }
    }

    void DrawWitness()
    {
        float left = (float)(witnessCallAt - now), total = (float)(witnessCallAt - witnessStart);
        if (miniMap)
        {
            // (2026-12-09) the same GTA 6 info box: the line, and under it the call's progress
            hudUi.Append("X 14 180 1|bar:").Append(Nf(Clamp01(1f - left / Math.Max(1f, total)))).Append(":226,184,74|A witness is calling the police\n");
            return;
        }
        float x = 14f / 1280f, y = 180f / 720f, w = 300f / 1280f, h = 40f / 720f;
        Spr(tBox, x + w * 0.5f, y + h * 0.5f, w, h, 0f, 10, 10, 14, 215);
        Sq(tPhone, x + 20f / 1280f, y + h * 0.5f, 24f / 720f, 255, 214, 90, 255);
        Text("A witness is calling the police", x + 40f / 1280f, y + 4f / 720f, TextScale * 0.92f, 0, 238, 238, 240, 245);
        float bw = 200f / 1280f; Rect(x + 40f / 1280f, y + 28f / 720f, bw, 0.005f, 60, 60, 66, 220);
        Rect(x + 40f / 1280f, y + 28f / 720f, bw * Clamp01(1f - left / Math.Max(1f, total)), 0.005f, 255, 214, 90, 240);
    }

    float breathShade;
    internal static float WindedShade(float previous,float level,float seconds)
    {
        float t=Math.Max(0,Math.Min(1,(.18f-level)/.18f));
        float target=t*t*(3-2*t);
        float rate=target>previous ? 4.2f : 3.2f;
        return previous+(target-previous)*(1-(float)Math.Exp(-rate*Math.Max(0,Math.Min(.1f,seconds))));
    }
    void DrawStamina()
    {
        breathShade=WindedShade(breathShade,stamina,dt);
        if (stamina > 0.995f && now - lastSprint > 2.0) { breathShade=0; return; }
        float w = 0.085f, h = 0.0085f, x = RadarX - w * 0.5f + 0.008f, y = RadarY + RadarR + 0.022f;
        if (miniMap) { x = 46f / 1920f; y = 868f / 1080f; }
        // Keep the warning at the meter. No red/white strobe or green screen flash.
        float low=winded ? Math.Max(breathShade,.65f) : breathShade;
        Sq(tBolt,x-.010f,y+h*.5f,.022f,245,245-(int)(97*low),245-(int)(133*low),240);
        Rect(x - 0.001f, y - 0.0015f, w + 0.002f, h + 0.003f, 11, 10, 13, 220);
        Rect(x, y, w, h, 30, 69, 57, 235);
        Rect(x, y, w * stamina, h, 120, 228, 190, 245);
        // A quiet, desaturated falloff confined to the outer edges.
        int opacity=(int)Math.Round(breathShade*(22+2*Math.Sin(now*2.5)));
        if(opacity>0) Spr(tVig,.5f,.5f,1.10f,1.10f,0f,65,88,85,opacity);
    }

    void DrawRadarTint(Ped me)
    {
        if (state == 0 || state == 4 || testNoTint) { MiniWant(0, 0, 0, 0); return; }
        int r, g, b; float a = 0.34f;
        bool shooting = false; try { shooting = wanted > 0 && Shooting(me); } catch { }
        if (shooting) gunFlash = now + 0.8;
        if (now < gunFlash) { r = 226; g = 46; b = 58; }
        else if (state == 3 || (wanted > 0 && now - wantedSince < 2.5)) { r = 52; g = 116; b = 238; }
        else
        {
            double ph = (now - wantedSince) % 2.0; bool red = ph < 1.0; float f = (float)(ph < 1.0 ? ph : ph - 1.0);
            float mix = Clamp01(f / 0.18f);
            int r0 = red ? 52 : 226, g0 = red ? 116 : 46, b0 = red ? 238 : 58, r1 = red ? 226 : 52, g1 = red ? 46 : 116, b1 = red ? 58 : 238;
            r = (int)Lerp(r0, r1, mix); g = (int)Lerp(g0, g1, mix); b = (int)Lerp(b0, b1, mix);
        }
        bool chaseNow = !(now < gunFlash) && !(state == 3 || (wanted > 0 && now - wantedSince < 2.5));
        if (MiniWant(r, g, b, chaseNow ? 2f : 1f)) return;
        Sq(tDisc, RadarX, RadarY, RadarR * 2f, r, g, b, (int)(255 * a));
    }
    double gunFlash = -99;
    double unseenAt = -99; int unseenLevel, unseenRepeat;      // (2026-11-28) the game re-raising an "unseen" crime

    // screen edge point for a bearing (0 = straight ahead = top of the screen, clockwise)
    void EdgePoint(float ang, out float ex, out float ey, out float rot)
    {
        float sx = (float)Math.Sin(ang), sy = -(float)Math.Cos(ang);
        float kx = Math.Abs(sx) < 1e-4f ? 1e9f : 0.5f / Math.Abs(sx), ky = Math.Abs(sy) < 1e-4f ? 1e9f : 0.5f / Math.Abs(sy);
        float k = Math.Min(kx, ky);
        ex = 0.5f + sx * k; ey = 0.5f + sy * k;
        if (kx < ky) rot = sx > 0 ? 270f : 90f; else rot = sy > 0 ? 0f : 180f;      // the beam texture rises from its bottom edge
    }

    void DrawLights()
    {
        for (int i = 0; i < sirens.Count; i++)
        {
            Siren s = sirens[i];
            float k = Clamp01((s.dist - 5f) / 55f); float size = Lerp(0.30f, 0.11f, k);
            float fade = Clamp01((LightRange - s.dist) / 25f);
            double ph = ((now * 1000.0) + (Math.Abs(s.id) % 7) * 137.0) % 900.0;
            // red double tap, white pop, blue double tap, white pop
            float red = (ph < 110 || (ph > 180 && ph < 290)) ? 1f : 0.22f;
            float blue = ((ph > 450 && ph < 560) || (ph > 630 && ph < 740)) ? 1f : 0.22f;
            float white = ((ph > 300 && ph < 400) || (ph > 760 && ph < 860)) ? 1f : 0f;
            float ex, ey, rot; EdgePoint(s.ang, out ex, out ey, out rot);
            bool side = rot == 90f || rot == 270f;
            float w = side ? size : size * 1.5f / aspect, h = side ? size * 1.5f : size;        // on screen: wide along the edge
            float ox = side ? 0f : size * 0.42f / aspect, oy = side ? size * 0.42f : 0f;
            float inx = side ? (rot == 270f ? -size * 0.5f / aspect : size * 0.5f / aspect) : 0f, iny = side ? 0f : (rot == 0f ? -size * 0.5f : size * 0.5f);
            // DRAW_SPRITE takes the unrotated size: swap for the side edges
            float sw2 = side ? h / aspect * 1.0f : w, sh2 = side ? w * aspect : h;
            if (side) { sw2 = size * 1.5f / aspect; sh2 = size * aspect / aspect; sw2 = size * 1.5f * 0.5625f; sh2 = size; }
            Spr(tBeam, ex + inx - ox, ey + iny - oy, sw2, sh2, rot, 226, 46, 58, (int)(235 * red * fade));
            Spr(tBeam, ex + inx + ox, ey + iny + oy, sw2, sh2, rot, 52, 116, 238, (int)(235 * blue * fade));
            if (white > 0f) Spr(tBeam, ex + inx, ey + iny, sw2 * 0.55f, sh2 * 0.7f, rot, 255, 255, 255, (int)(170 * white * fade));
        }
    }

    bool arrowOld;      // (1209, test only: "arrowold 1" draws the 1.0 arc for a before / after)
    void DrawArrow()
    {
        if (!arrowOn || arrowDist < ArrowGone || arrowDist > 120f) return;
        float R = 210f / 720f;                    // ring radius, fraction of the height
        float blue = Clamp01((60f - arrowDist) / (60f - ArrowFull));
        int segs = 9; float span = 0.42f;         // radians
        if (!arrowOld)
        {   // (1209, Nexus P5 "the arrows that point where the cops are with the bar ... it's jagged") the arc was nine straight
            // rotated strips: GTA IV turns a sprite in the stretched 0..1 screen, so each strip sheared and the joins stepped.
            // Now a run of small round dots (never turned), close enough to read as one smooth line, thinning to points at its ends.
            int n = 44;
            for (int i = 0; i <= n; i++)
            {
                float t = i / (float)n - 0.5f, a = arrowAng + t * span;
                float cx = 0.5f + (float)Math.Sin(a) * R / aspect, cy = 0.5f - (float)Math.Cos(a) * R;
                bool isBlue = Math.Abs(t) * 2f <= blue;
                float taper = Clamp01((0.5f - Math.Abs(t)) / 0.16f); float d = 0.0052f * (0.35f + 0.65f * (float)Math.Sqrt(taper));
                Sq(tDisc, cx, cy, d, isBlue ? 76 : 240, isBlue ? 123 : 240, isBlue ? 255 : 240, 255);
            }
        }
        else for (int i = 0; i < segs; i++)
        {
            float t = (i / (float)(segs - 1) - 0.5f); float a = arrowAng + t * span;
            float cx = 0.5f + (float)Math.Sin(a) * R / aspect, cy = 0.5f - (float)Math.Cos(a) * R;
            bool isBlue = Math.Abs(t) * 2f <= blue;
            int r = isBlue ? 76 : 240, g = isBlue ? 123 : 240, b = isBlue ? 255 : 240;
            Spr(tLine, cx, cy, 0.030f / aspect, 0.0045f, (float)(a * 180.0 / Math.PI), r, g, b, 215);
        }
        float px = 0.5f + (float)Math.Sin(arrowAng) * (R + 0.022f) / aspect, py = 0.5f - (float)Math.Cos(arrowAng) * (R + 0.022f);
        bool tip = blue > 0.02f;
        Spr(tArrow, px, py, 0.026f / aspect, 0.026f, (float)(arrowAng * 180.0 / Math.PI), tip ? 76 : 240, tip ? 123 : 240, tip ? 255 : 240, 235);
    }

    // ------------------------------------------------------------------ test hook: lines in <game>\vihud_test.txt, re-read when the file changes
    //   state N (0 = real, 1 white, 2 flashing, 3 hollow, 4 red) | wanted N | fake <bearing degrees> <metres> | nofake | stamina 0.1 | box | god
    int testDone;
    int testLook;
    void TestHook()
    {
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(gameDir, "vihud_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            string[] all = File.ReadAllLines(p); if (all.Length < testDone) testDone = 0;
            for (int li = testDone; li < all.Length; li++)
            {
                string raw = all[li]; testDone = li + 1;
                string[] a = raw.Trim().Split(new char[] { ' ' }, StringSplitOptions.RemoveEmptyEntries); if (a.Length == 0) continue;
                switch (a[0].ToLowerInvariant())
                {
                    case "state": forceState = int.Parse(a[1]); break;
                    case "wanted": Witnesses = false; SetWanted(Player, int.Parse(a[1])); break;
                    case "fake": fakeAng = float.Parse(a[1], CultureInfo.InvariantCulture) * (float)Math.PI / 180f; fakeDist = float.Parse(a[2], CultureInfo.InvariantCulture); break;
                    case "nofake": fakeAng = 999f; break;
                    case "arrowold": arrowOld = a.Length > 1 && a[1] == "1"; Log("test: arrow " + (arrowOld ? "1.0 strips" : "dots")); break;
                    case "policearrow": PoliceArrow = a.Length < 2 || a[1] == "1"; Log("test: PoliceArrow " + PoliceArrow); break;
                    case "stamina": stamina = float.Parse(a[1], CultureInfo.InvariantCulture); lastSprint = now; break;
                    case "stockhud": StockHud = a[1] == "1"; Log("test: StockHud " + StockHud); break;
                    case "scope": scopeMode = int.Parse(a[1]); Log("test: scope mode " + scopeMode); break;
                    case "aimlog": aimLog = a[1] == "1"; break;
                    case "control": try { Function.Call("SET_PLAYER_CONTROL", Player, a[1] == "1"); } catch (Exception ex) { Log("test control: " + ex.Message); } Log("test: control " + a[1]); break;      // a shop purchase takes control like this
                    case "pay": try { Player.Money -= int.Parse(a[1]); } catch { } Log("test: paid " + a[1]); break;
                    case "stockon": try { Function.Call("DISPLAY_HUD", true); } catch { } Log("test: DISPLAY_HUD true (as a shop script does)"); break;
                    case "sprintlog": sprintLog = a[1] == "1"; break;
                    case "sprintfree": Function.Call("DISABLE_PLAYER_SPRINT", Player, false); Log("test: sprint enabled"); break;
                    case "box": boxUntil = now + BoxSeconds; break;
                    case "notice": { string r0 = raw.Trim(); r0 = (r0.Length > 7 ? r0.Substring(7) : "").Replace('~', '|'); string[] p2 = r0.Split(new char[] { '|' }, 2); NoticeAdd(p2[0], p2.Length > 1 ? p2[1] : ""); } break;      // (patch_popups) notice {sys:st_focus}Focus Leveled Up|Max focus increased
                    case "help": { string r0 = raw.Trim(); r0 = (r0.Length > 5 ? r0.Substring(5) : "").Replace('~', '|'); string hq0 = AppDomain.CurrentDomain.GetData("VI.HelpQ") as string; AppDomain.CurrentDomain.SetData("VI.HelpQ", (hq0 ?? "") + r0 + "\n"); } break;      // (patch_popups) help 4~E~Get in your ryde
                    case "money": moneyUntil = now + 30; break;
                    case "heat": { Ped hp = Player.Character; memOn = true; memOutfit = OutfitSig(hp); memCar = CarId(hp); memFace = true; memUntil = now + 600; recogCooldown = now + 999; heatC = hp.Position; heatR = a.Length > 1 ? float.Parse(a[1], CultureInfo.InvariantCulture) : 230f; Log("test: heat zone " + heatR + " m here"); } break;
                    case "away": { Ped hp = Player.Character; Vector3 t = hp.Position + hp.Direction * float.Parse(a[1], CultureInfo.InvariantCulture); GTA.Native.Pointer nx = typeof(float), ny = typeof(float), nz = typeof(float); if (Function.Call<bool>("GET_CLOSEST_CAR_NODE", t.X, t.Y, t.Z, nx, ny, nz)) { hp.Position = new Vector3((float)nx, (float)ny, (float)nz + 1f); Log("test: away to " + ((float)nx).ToString("0") + " " + ((float)ny).ToString("0")); } } break;
                    case "zonebase": ZoneBase = float.Parse(a[1], CultureInfo.InvariantCulture); ZonePerStar = 0f; Log("test: search zone " + ZoneBase + " m"); break;
                    case "forget": memUntil = now - 1; Log("test: police memory ends now"); break;
                    case "remember": memOn = true; memOutfit = OutfitSig(Player.Character); memCar = CarId(Player.Character); memFace = true; memUntil = now + 600; recogCooldown = now; break;
                    case "tp": try { Player.Character.Position = new Vector3(float.Parse(a[1], CultureInfo.InvariantCulture), float.Parse(a[2], CultureInfo.InvariantCulture), float.Parse(a[3], CultureInfo.InvariantCulture)); } catch { } break;
                    case "font": Font = int.Parse(a[1]); break;
                    case "crime": try { Function.Call("ALTER_WANTED_LEVEL", Player, int.Parse(a[1])); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", Player); } catch { } break;
                    case "surrender": testSurrender = true; break;
                    case "comply": testComply = true; break;      // (police stop) as if E were held
                    case "stopnow": stopNextAt = 0; Log("test: police stops allowed again now"); break;
                    case "witness": Witnesses = a[1] == "1"; break;
                    case "god": try { Player.Character.Invincible = true; } catch { } break;
                    case "witchance": WitnessChance = float.Parse(a[1], CultureInfo.InvariantCulture); break;
                    case "silence": try { if (witness != null && witness.Exists()) { witness.Invincible = false; witness.Die(); Log("test: the calling witness silenced"); } } catch { } break;      // (1209) the next witness takes the call
                    case "tint": testNoTint = a.Length > 1 && a[1] == "0"; break;
                    case "bystander": TestSpawn(false, a.Length > 1 ? float.Parse(a[1], CultureInfo.InvariantCulture) : 4f); break;
                    case "cop": TestSpawn(true, a.Length > 1 ? float.Parse(a[1], CultureInfo.InvariantCulture) : 10f); break;
                }
                Log("test: " + raw.Trim());
            }
        }
        catch (Exception ex) { Log("test hook: " + ex.Message); }
    }

    // test only: a pedestrian or a cop a few metres in front of the player, turned to look at him
    void TestSpawn(bool cop, float dist)
    {
        Ped me = Player.Character; Vector3 pos = me.Position + me.Direction * dist;
        string[] models = cop ? new string[] { "M_Y_COP", "M_M_FATCOP_01" } : new string[] { "M_Y_PMANHAT_01", "M_M_PMANHAT_01", "M_Y_BUSINESS_01", "M_M_BUSINESS_02" };
        foreach (string m in models)
        {
            Ped p = null;
            try { p = World.CreatePed(new Model(m), pos); } catch { }
            if (p == null || !p.Exists()) continue;
            float dx = me.Position.X - pos.X, dy = me.Position.Y - pos.Y;
            try { p.Heading = (float)(Math.Atan2(-dx, dy) * 180.0 / Math.PI); } catch { }
            try { Function.Call("TASK_TURN_CHAR_TO_FACE_CHAR", p, me); } catch { }
            Log("test spawn " + m + " at " + dist + " m");
            return;
        }
        Log("test spawn failed (" + (cop ? "cop" : "bystander") + ")");
    }
}
