// VI Street for GTA IV (ScriptHookDotNet) - GTA 6's greet / antagonize, the root of its street life (GTA 6 bundle,
// 2026-11-25; E:\LivingCity\research\gta6\GTA6_ADAPTATION.md 1-2, CATALOGUE_transcripts.md "Greet / antagonize").
//   - aim at a person with no gun in your hands (right mouse / LT): a small card shows who they are to the street (LOCAL,
//     TOURIST, HOMELESS, LCPD, the gang's name, a job) with GREET (G / D-pad Up) and ANTAGONIZE (H / D-pad Down).
//   - a greet is a short two-way exchange in the game's own voices: Niko says hi, they answer in character (friendly, or
//     rude: tourists and the homeless think you're selling something, gangs tell you to get lost) and say bye.
//   - antagonizing escalates: an insult back -> they square up (tough ones fight, the rest run, some say they will call
//     the cops and do, unless you greet them to calm them down). LCPD: a warning, then a star.
//   - people remember you for the session: greet them after a fight and they won't be friendly.
//   - followed: someone you stay close behind for a while looks back, speeds up, then runs or turns on you.
// Settings: scripts\VIStreet.ini (Enabled, GreetKey, AntagonizeKey). Test hook: <game>\vistreet_test.txt.
using System;
using System.IO;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class VIStreet : Script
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
    bool Enabled = true, Follow = true; int GreetKey = 0x47, AntagonizeKey = 0x48;     // G, H (Red Dead Redemption 2's PC keys)
    const int K_COP = 1, K_GANG = 2, K_HOMELESS = 3, K_TOURIST = 4, K_WORKER = 5, K_LOCAL = 6;
    readonly Dictionary<int, int> kindOf = new Dictionary<int, int>(); readonly Dictionary<int, string> labelOf = new Dictionary<int, string>();
    class Mem { public Ped who; public int model; public int greets, insults; public double last, calmUntil; public bool hostile, fled; public double callAt = -1; }
    readonly Dictionary<int, Mem> mem = new Dictionary<int, Mem>();
    readonly Random rnd = new Random();
    readonly string dir, log;
    readonly Stopwatch sw = Stopwatch.StartNew();
    Ped target; double targetAt, busyUntil, nextSay = -1; Ped sayPed; string sayCtx; bool[] prev = new bool[2];
    Ped follower; double followSince = -1; int followStage;

    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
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
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id; bool padBroken, padSeen;
    bool Fg() { try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid == myPid; } catch { return false; } }

    public VIStreet()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory;
        log = Path.Combine(dir, "scripts\\VIStreet.log");
        try { File.Delete(log); } catch { }
        OptInit(); LoadIni();
        Kinds();
        Interval = Enabled ? 0 : 250;
        Tick += OnTick;
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }
    double Now() { return sw.Elapsed.TotalSeconds; }

    // ------------------------------------------------------------------ who they are to the street (the game's own ped models)
    void K(int kind, string label, params string[] models) { foreach (string m in models) { try { int h = new Model(m).Hash; kindOf[h] = kind; labelOf[h] = label; } catch { } } }
    void Kinds()
    {
        K(K_COP, "LCPD", "M_Y_COP", "M_Y_COP_TRAFFIC", "M_M_FATCOP_01", "M_Y_STROOPER");
        K(K_COP, "FIB", "M_M_FBI"); K(K_COP, "NOOSE", "M_Y_SWAT"); K(K_COP, "SECURITY", "M_M_ARMOURED", "M_M_SECURITYMAN");
        K(K_GANG, "AFRICAN GANG", "M_Y_GAFR_LO_01", "M_Y_GAFR_LO_02", "M_Y_GAFR_HI_01", "M_Y_GAFR_HI_02");
        K(K_GANG, "ALBANIAN MOB", "M_Y_GALB_LO_01", "M_Y_GALB_LO_02", "M_Y_GALB_LO_03", "M_Y_GALB_LO_04");
        K(K_GANG, "BIKER", "M_M_GBIK_LO_03", "M_Y_GBIK_HI_01", "M_Y_GBIK_HI_02", "M_Y_GBIK02_LO_02", "M_Y_GBIK_LO_01", "M_Y_GBIK_LO_02");
        K(K_GANG, "IRISH MOB", "M_Y_GIRI_LO_01", "M_Y_GIRI_LO_02", "M_Y_GIRI_LO_03");
        K(K_GANG, "JAMAICAN GANG", "M_M_GJAM_HI_01", "M_M_GJAM_HI_02", "M_M_GJAM_HI_03", "M_Y_GJAM_LO_01", "M_Y_GJAM_LO_02");
        K(K_GANG, "KOREAN MOB", "M_Y_GKOR_LO_01", "M_Y_GKOR_LO_02");
        K(K_GANG, "SPANISH LORDS", "M_Y_GLAT_LO_01", "M_Y_GLAT_LO_02", "M_Y_GLAT_HI_01", "M_Y_GLAT_HI_02");
        K(K_GANG, "MAFIA", "M_Y_GMAF_HI_01", "M_Y_GMAF_HI_02", "M_Y_GMAF_LO_01", "M_Y_GMAF_LO_02", "M_O_MOBSTER", "M_M_FATMOB_01", "M_O_MPMOBBOSS", "M_Y_GOON_01");
        K(K_GANG, "RUSSIAN MOB", "M_Y_GRUS_LO_01", "M_Y_GRUS_LO_02", "M_Y_GRUS_HI_02", "M_M_GRU2_HI_01", "M_M_GRU2_HI_02", "M_M_GRU2_LO_02", "M_Y_GRU2_LO_01", "M_M_GRUS_HI_01", "M_M_EE_HEAVY_01", "M_M_EE_HEAVY_02", "M_M_ENFORCER");
        K(K_GANG, "TRIAD", "M_Y_GTRI_LO_01", "M_Y_GTRI_LO_02", "M_Y_GTRI_HI_01", "M_Y_GTRI_HI_02");
        K(K_HOMELESS, "HOMELESS", "M_M_TRAMPBLACK", "M_M_GENBUM_01", "M_M_ALCOHOLIC", "M_M_CRACKHEAD", "M_M_LOONYBLACK", "M_M_LOONYWHITE");
        K(K_TOURIST, "TOURIST", "M_Y_TOURIST_02", "F_Y_TOURIST_01");
        K(K_WORKER, "NURSE", "F_Y_NURSE"); K(K_WORKER, "DOCTOR", "F_Y_DOCTOR_01", "M_M_DOCTOR_01", "M_M_DOC_SCRUBS_01");
        K(K_WORKER, "PARAMEDIC", "M_Y_PMEDIC"); K(K_WORKER, "FIREFIGHTER", "M_Y_FIREMAN", "M_M_FIRECHIEF");
        K(K_WORKER, "CONSTRUCTION WORKER", "M_Y_CONSTRUCT_01", "M_Y_CONSTRUCT_02", "M_Y_CONSTRUCT_03");
        K(K_WORKER, "CAB DRIVER", "M_M_TAXIDRIVER", "M_Y_ROMANCAB"); K(K_WORKER, "BUS DRIVER", "M_M_BUSDRIVER"); K(K_WORKER, "TRUCKER", "M_M_TRUCKER_01");
        K(K_WORKER, "MAIL CARRIER", "M_M_POSTAL_01"); K(K_WORKER, "COURIER", "M_Y_COURIER"); K(K_WORKER, "STREET SWEEPER", "M_M_SWEEPER", "M_Y_GARBAGE");
        K(K_WORKER, "FAST FOOD WORKER", "F_Y_FF_BURGER_R", "F_Y_FF_CLUCK_R", "F_Y_FF_RSCAFE", "F_Y_FF_TWCAFE", "F_Y_FF_WSPIZZA_R", "M_Y_FF_BURGER_R", "M_Y_FF_CLUCK_R", "M_Y_FF_RSCAFE", "M_Y_FF_TWCAFE", "M_Y_FF_WSPIZZA_R");
        K(K_WORKER, "STREET VENDOR", "M_M_STREETFOOD_01", "M_Y_CHINVEND_01", "M_Y_VENDOR", "M_M_SELLER_01");
        K(K_WORKER, "SHOP ASSISTANT", "M_Y_SHOPASST_01", "F_Y_SHOP_03", "F_Y_SHOP_04", "F_O_BINCO", "M_Y_MODO", "M_Y_PERSEUS");
        K(K_WORKER, "BARTENDER", "M_Y_BARMAN_01"); K(K_WORKER, "BOUNCER", "M_Y_BOUNCER_01", "M_Y_BOUNCER_02"); K(K_WORKER, "WAITRESS", "F_Y_WAITRESS_01");
        K(K_WORKER, "MECHANIC", "M_Y_MECHANIC_02", "M_Y_CHOPSHOP_01", "M_Y_CHOPSHOP_02"); K(K_WORKER, "DOCK WORKER", "M_M_PINDUS_01", "M_Y_PINDUS_01", "M_Y_PINDUS_02", "M_Y_PINDUS_03", "M_M_PINDUS_02");
        K(K_WORKER, "JANITOR", "M_O_JANITOR"); K(K_WORKER, "MAID", "F_O_MAID_01"); K(K_WORKER, "LAWYER", "M_M_LAWYER_01", "M_M_LAWYER_02");
        K(K_WORKER, "BANK TELLER", "F_Y_BANK_01"); K(K_WORKER, "VALET", "M_Y_VALET"); K(K_WORKER, "DOORMAN", "M_O_HOTEL_FOOT", "M_M_HPORTER_01");
        K(K_WORKER, "SEX WORKER", "F_Y_HOOKER_01", "F_Y_HOOKER_03"); K(K_WORKER, "DEALER", "M_Y_DEALER", "M_Y_DRUG_01"); K(K_WORKER, "STREET MUSICIAN", "M_M_SAXPLAYER_01");
        Log("kinds: " + kindOf.Count + " models");
    }
    int KindOf(Ped p) { try { if (p.PedType == PedType.Cop) return K_COP; int k; if (kindOf.TryGetValue(p.Model.Hash, out k)) return k; } catch { } return K_LOCAL; }
    string LabelOf(Ped p) { try { string l; if (labelOf.TryGetValue(p.Model.Hash, out l)) return l; if (p.PedType == PedType.Cop) return "LCPD"; } catch { } return "LOCAL"; }
    bool Female(Ped p) { try { return !Function.Call<bool>("IS_CHAR_MALE", p); } catch { return false; } }
    bool Tough(Ped p, int kind)
    {
        if (kind == K_GANG || kind == K_COP) return true;
        if (kind == K_TOURIST || kind == K_HOMELESS || Female(p)) return false;
        return Math.Abs(p.GetHashCode()) % 3 == 0;                 // a third of the men will square up
    }
    Mem M(Ped p) {
        // SHDN can hand back a new managed wrapper for the same pedestrian.
        int id=((GTA.@base.iHandleObject)p).Handle;
        int model=p.Model.Hash;
        Mem m;
        if(!mem.TryGetValue(id,out m) || m.model!=model || m.who==null || !m.who.Exists()){
            m=new Mem();m.model=model;mem[id]=m;
        }
        m.who=p;return m;
    }

    // ------------------------------------------------------------------ speech: the game's own voices, one line at a time
    void Say(Ped p, string ctx) { try { if (p != null && p.Exists() && p.isAlive) Function.Call("SAY_AMBIENT_SPEECH", p, ctx, 1, 1, 0); } catch { } }
    // (1209b, w1628) TASK_COMBAT_CHAR is not in this game - every "fight" was a silent no-op. ScriptHookDotNet's FightAgainst
    // is the game's own combat task; KEEP_TASK so the ambient AI does not drop it
    void Fight(Ped p, Ped me)
    {   // (w1630: TASK_COMBAT alone left the tourist squared up, fists at his chest, never swinging - the ambient AI held him back)
        // his ambient reactions blocked, an enemy who hates the player's group, then the combat task, kept
        try { p.BlockPermanentEvents = true; } catch { }
        try { Function.Call("SET_CHAR_AS_ENEMY", p, true); } catch { }
        try { Function.Call("SET_CHAR_RELATIONSHIP", p, 5, 0); } catch { }
        try { p.Task.FightAgainst(me); } catch (Exception ex) { Log("fight: " + ex.Message); }
        try { Function.Call("SET_CHAR_KEEP_TASK", p, true); } catch { }
        fightPed = p; fightCheckAt = DateTime.Now.AddSeconds(3);
    }
    Ped fightPed; DateTime fightCheckAt = DateTime.MaxValue;
    void FightCheck(Ped me)
    {   // (log) 3 s on: is he really fighting?
        if (DateTime.Now < fightCheckAt) return; fightCheckAt = DateTime.MaxValue;
        try
        {
            if (fightPed == null || !fightPed.Exists()) return;
            bool mel = false; try { mel = Function.Call<bool>("IS_CHAR_IN_MELEE_COMBAT", fightPed); } catch { }
            Log("fight check: in melee " + mel + ", " + fightPed.Position.DistanceTo(me.Position).ToString("0.0") + " m from him, alive " + fightPed.isAlive);
        }
        catch { }
    }
    void Later(Ped p, string ctx, double inSec) { sayPed = p; sayCtx = ctx; nextSay = Now() + inSec; }
    // (w1634, Nexus B19 "greet sound doesn't play") GTA IV's speech.dat, read line by line: CHAT_RESP, GENERIC_HOWS_IT_GOING,
    // GENERIC_THANKS, GENERIC_FEAR and GENERIC_WAR_CRY are in NO voice, GENERIC_INSULT only in the players' own (Niko, Johnny,
    // Luis), GENERIC_HI in 316 of the street voices and in no police voice. A reply is now a chain "A|B|C" of lines that exist:
    // the first is said, and if the person is not talking 1.2 s later the next is tried (a voice without A says B)
    string[] replyChain; int replyAt; Ped replyPed; double replySaidAt = -1, replyCheckAt = -1; int replyLogs;
    void SayChain(Ped p, string chain)
    {
        replyChain = chain.Split('|'); replyAt = 0; replyPed = p;
        Say(p, replyChain[0]); replySaidAt = Now(); replyCheckAt = replySaidAt + 0.2;
    }
    void ReplyTick(double now)
    {
        if (replyCheckAt < 0 || now < replyCheckAt) return;
        replyCheckAt = -1;
        if (replyPed == null || !replyPed.Exists()) return;
        if (Speaking(replyPed)) { if (replyLogs++ < 30) Log("reply: " + replyChain[replyAt] + " playing (" + LabelOf(replyPed) + ")"); return; }
        if (now - replySaidAt < 1.2) { replyCheckAt = now + 0.2; return; }
        if (++replyAt >= replyChain.Length) { if (replyLogs++ < 30) Log("reply: none of " + string.Join("|", replyChain) + " heard (" + LabelOf(replyPed) + ")"); return; }
        Say(replyPed, replyChain[replyAt]); replySaidAt = now; replyCheckAt = now + 0.2;
    }

    // ------------------------------------------------------------------ frame
    // (opt 2026-12-03) the in-game options (VIOptions: hold V / pad Back, OPTIONS) write scripts\VIStreet.ini: it is read
    // again within 2 s of a change (its write time); Enabled=0 cleans up and the script rests until Enabled=1
    string optIni; DateTime optStamp; int optAt;
    DateTime OptStampNow() { try { if (Disk.Same(optIni, optStamp)) return optStamp; return File.Exists(optIni) ? File.GetLastWriteTimeUtc(optIni) : DateTime.MinValue; } catch { return optStamp; } }
    void OptInit() { optIni = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"scripts\VIStreet.ini"); optStamp = OptStampNow(); optAt = Environment.TickCount; }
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
                bool b = v == "1" || v.ToLowerInvariant() == "true"; int iv = 0; bool hasI = v.StartsWith("0x") ? int.TryParse(v.Substring(2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out iv) : int.TryParse(v, out iv);
                if (k == "enabled") Enabled = b; if (k == "follow") Follow = b;
                if (k == "greetkey" && hasI) GreetKey = iv; if (k == "antagonizekey" && hasI) AntagonizeKey = iv;
            }
        }
        catch { optStamp = DateTime.MinValue; }
    }
    void OptOff()
    {   // (opt) no card, no answer or police call still to come, a follower back to his own pace
        FollowOff();
        target = null; nextSay = -1; nextSay2 = -1;
        foreach (Mem m in mem.Values) m.callAt = -1;
        try { AppDomain.CurrentDomain.SetData("VI.Targeting", false); } catch { }
    }
    void FollowOff()
    {
        try { if (follower != null && follower.Exists() && followStage >= 2) Function.Call("SET_CHAR_MOVE_ANIM_SPEED_MULTIPLIER", follower, 1.0f); } catch { }
        follower = null; followSince = -1; followStage = 0;
    }
    double gestAskAt; bool gestReady;      // (1209 B19) the hello gesture's set, asked for before the first greet
    void OnTick(object sender, EventArgs e)
    {
        if (!gestReady && Now() >= gestAskAt) { gestAskAt = Now() + 3.0; try { gestReady = Function.Call<bool>("HAVE_ANIMS_LOADED", "gestures@niko"); if (!gestReady) Function.Call("REQUEST_ANIMS", "gestures@niko"); } catch { } }
        try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); }
    }
    bool[] Pressed(bool aimingAt)
    {
        bool[] now = new bool[2];
        if (Fg()) { now[0] = (GetAsyncKeyState(GreetKey) & 0x8000) != 0; now[1] = (GetAsyncKeyState(AntagonizeKey) & 0x8000) != 0; }
        if (!padBroken && aimingAt)
        {
            try { XState st; if (XInputGetState(out st) == 0) { padSeen = true; ushort b = st.pad.buttons; now[0] |= (b & 0x0001) != 0; now[1] |= (b & 0x0002) != 0; } }
            catch { padBroken = true; }
        }
        bool[] edge = new bool[2];
        for (int i = 0; i < 2; i++) { edge[i] = now[i] && !prev[i]; prev[i] = now[i]; }
        return edge;
    }
    void Frame()
    {
        if (OptChanged())
        {   // (opt)
            bool was = Enabled, wasF = Follow; LoadIni();
            if (was && !Enabled) { OptOff(); Interval = 250; Log("switched off in the options"); }
            else if (!was && Enabled) { Interval = 0; Log("switched on in the options"); }
            if (Enabled && wasF && !Follow) FollowOff();
        }
        if (!Enabled) return;
        Ped me = Player.Character; if (me == null || !me.Exists() || !me.isAlive) return;
        double now = Now();
        TestHook(me); ScanTick(me, now);
        if (nextSay > 0 && now >= nextSay) { nextSay = -1; if (sayCtx.IndexOf('|') >= 0 || sayPed != me) SayChain(sayPed, sayCtx); else Say(sayPed, sayCtx); }
        ReplyTick(now);
        if (greetCheckAt > 0 && now >= greetCheckAt) { greetCheckAt = -1; GreetSpeechLog(); }
        if (insultCheckAt > 0 && now >= insultCheckAt) { insultCheckAt = -1; InsultSpeechLog(); }
        bool mission = false; try { mission = Function.Call<bool>("GET_MISSION_FLAG"); } catch { }
        bool inCar = false; try { inCar = me.isInVehicle(); } catch { }
        CallsTick(me, now);
        if (Follow && !inCar && !mission) FollowTick(me, now);
        // the person he aims at, empty-handed
        Ped t = null;
        if (!inCar && !mission && Unarmed(me)) t = AimedPed(me);
        if (t != null) { target = t; targetAt = now; }
        else if (target != null && (mission || inCar || now-targetAt>0.35)) target=null;
        try { AppDomain.CurrentDomain.SetData("VI.Targeting", target != null); } catch { }
        if (target == null && (testGreet || testInsult))
        {   // (w1634, tests only) a greet / insult asked for by the test: the nearest person within 6 m, at once (w1635's greet fired
            // 17 s after it was asked for and its shots missed it)
            float bd = 6f;
            try { foreach (Ped q in World.GetPeds(me.Position, 6f)) { if (q == null || !q.Exists() || q == me || !q.isAlive || q.isInVehicle()) continue; float dq = q.Position.DistanceTo(me.Position); if (dq < bd) { bd = dq; target = q; targetAt = now; } } } catch { }
            if (target != null) Log("test: target " + LabelOf(target) + " " + bd.ToString("0.0") + " m");
        }
        bool[] k = Pressed(target != null);
        if (target == null) return;
        if (!target.Exists() || !target.isAlive) { target = null; return; }
        int kind = KindOf(target);
        Card(target, kind);
        if (now < busyUntil) return;
        if (k[0] || testGreet) { testGreet = false; Greet(me, target, kind); busyUntil = now + 2.5; }
        else if (k[1] || testInsult) { testInsult = false; Antagonize(me, target, kind); busyUntil = now + 2.5; }
    }
    bool Unarmed(Ped me) { try { Weapon w = me.Weapons.Current.Type; return w == Weapon.Unarmed || w == Weapon.None; } catch { return true; } }
    // Prefer the camera centre. A little hysteresis prevents two neighbours
    // swapping places on the card when the camera bobs during a greeting.
    static float StreetScore(float distance,float dot,bool current)
    {
        if(dot<(distance<2.25f?.76f:.90f))return float.MaxValue;
        return (1f-dot)*14f+distance*.115f-(current?.19f:0f);
    }
    Ped AimedPed(Ped me)
    {
        bool aim = false; try { aim = Game.isGameKeyPressed(GameKey.Aim); } catch { }
        // An unarmed conversation should work even if native lock-on is off.
        if (!aim && !testAim) {
            if (Fg()) aim=(GetAsyncKeyState(2)&0x8000)!=0;
            if (!aim && !padBroken) try { XState st; aim=XInputGetState(out st)==0 && st.pad.lt>75; } catch { padBroken=true; }
        }
        if (!aim && !testAim) return null;
        try { if (Function.Call<bool>("IS_PAUSE_MENU_ACTIVE") || !Player.CanControlCharacter) return null; } catch {}
        Ped facing=null;
        float bestScore=float.MaxValue;
        Vector3 look=me.Direction;
        try { look=Game.CurrentCamera.Direction; } catch {}
        look.Z=0;
        if(look.Length()>.05f)look.Normalize();
        Ped best = null; float bd = 999f;
        Ped[] ps = null; try { ps = World.GetPeds(me.Position, 9f); } catch { }
        if (ps == null) return null;
        foreach (Ped p in ps)
        {
            try
            {
                if (p == null || !p.Exists() || p == me || !p.isAlive || p.isInVehicle()) continue;
                bool on = false;
                try { on = Function.Call<bool>("IS_PLAYER_FREE_AIMING_AT_CHAR", Player, p) || Function.Call<bool>("IS_PLAYER_TARGETTING_CHAR", Player, p); } catch { }
                if (!on && !testAim && p.isOnScreen)
                {
                    Vector3 delta=p.Position-me.Position;
                    float dz=Math.Abs(delta.Z);delta.Z=0;
                    float distance=delta.Length();
                    if (distance>.15f && distance<6f && dz<1.85f)
                    {
                        delta.Normalize();
                        float score=StreetScore(distance,Vector3.Dot(delta,look),target==p);
                        if(score<bestScore){bestScore=score;facing=p;}
                    }
                }
                if (!on && testAim)
                {
                    Vector3 d = p.Position - me.Position; float dist = d.Length(); d.Normalize();
                    on = Vector3.Dot(d, me.Direction) > 0.85f && dist < 6f;
                }
                if (!on) continue;
                float dd = (p.Position - me.Position).Length(); if (dd < bd) { bd = dd; best = p; }
            }
            catch { }
        }
        return best ?? facing;
    }

    // ------------------------------------------------------------------ greet / antagonize
    void Face(Ped p, Ped me) { try { Function.Call("TASK_TURN_CHAR_TO_FACE_CHAR", p, me); } catch { } try { Function.Call("TASK_LOOK_AT_CHAR", p, me, 4000, 0); } catch { } }
    void StreetAction(string kind){
        AppDomain d=AppDomain.CurrentDomain;
        d.SetData("VI.StreetKind",kind);d.SetData("VI.StreetAction",Environment.TickCount);
    }
    void Greet(Ped me, Ped p, int kind)
    {
        if (p.isRequiredForMission) return;
        Mem m = M(p); double now = Now();
        if(now-m.last>35) m.greets=0;
        m.greets++; m.last = now; nextSay2=-1;
        if(m.hostile) return;
        if(m.greets>=3 && kind!=K_COP && m.callAt<=0) {
            StreetAction("annoy"); Later(p,"GENERIC_FUCK_OFF|HECKLE|SHIT",.45);
            if(m.greets>=4 && rnd.Next(100)<(Tough(p,kind)?65:30)) {
                m.hostile=true; Fight(p,me);
            } else Face(p,me);
            return;
        }
        if(kind!=K_COP)StreetAction("greet");
        GreetGesture(me);      // (w1634, Nexus B19) his wave: GTA IV gives Niko, Johnny and Luis no hello line at all (their speech.dat tables: curses, insults, THANKS, TAXI_HAIL, fight lines) - the 5 lines tried before were all silent. The person he greets answers out loud
        Face(me, p);      // (1207, Nexus 1187178) he turns to the person he greets as well: with the other ped already facing him the greet read as "nothing happened"
        try { Vector3 gp = p.Position; AppDomain.CurrentDomain.SetData("VI.Greeted", new float[] { gp.X, gp.Y, gp.Z }); AppDomain.CurrentDomain.SetData("VI.GreetedAt", Environment.TickCount); } catch { }      // VI HUD: a greeted witness does not call
        if (!m.hostile) Face(p, me);
        // a greet calms someone who was about to call the police (GTA 6: placate the neighbour and they may not call)
        if (m.callAt > 0) { m.callAt = -1; Later(p, "GENERIC_YES", 1.2); Log("greet: calmed a caller (" + LabelOf(p) + ")"); return; }
        string ans;
        if (m.hostile || m.insults >= 2) ans = "GENERIC_FUCK_OFF";
        else if (kind == K_COP) ans = m.greets > 2 ? "DRAW_GUN" : "GENERIC_HI|GENERIC_YES";      // police voices have no hello: most just look at him
        else if (kind == K_GANG) ans = rnd.Next(3) == 0 ? "GENERIC_HI|GENERIC_YES" : "GENERIC_FUCK_OFF|HECKLE|SHIT";
        else if (kind == K_HOMELESS || kind == K_TOURIST) ans = rnd.Next(2) == 0 ? "GENERIC_NO|FOLLOWED_NO|DIRECTIONS_NO" : "GENERIC_HI|GENERIC_YES|THANKS";       // they think you're selling something
        else if (m.greets > 3) ans = "GENERIC_FUCK_OFF|HECKLE|SHIT";                                                                 // enough already
        else ans = rnd.Next(4) == 0 ? "GENERIC_YES|GENERIC_HI|THANKS" : "GENERIC_HI|GENERIC_YES|THANKS";
        Later(p, ans, 0.7);      // (w1634) sooner: his wave and the answer read as one exchange
        if (ans.StartsWith("GENERIC_HI") || ans.StartsWith("GENERIC_YES")) { bool thanks=Function.Call<int>("GET_CURRENT_EPISODE")==0 && m.greets==1;
            sayPed2 = thanks?me:p; sayCtx2 = thanks?"THANKS":"GENERIC_BYE|THANKS"; nextSay2 = now + 3.6; }
        Log("greet " + LabelOf(p) + " #" + m.greets + " -> " + ans);
    }
    Ped sayPed2; string sayCtx2; double nextSay2 = -1;
    // (1207, Nexus 1187178 "greeting sound doesn't play" while antagonize works) both go through the same SAY_AMBIENT_SPEECH
    // call, so the line is asked for and then the game is asked whether it is playing - one line in the log per greet
    double greetCheckAt = -1; int greetChecks;
    // (1209, Nexus B19 "greet sound + animation don't play") a player voice that has no GENERIC_HI says nothing: the next line
    // is tried until one plays, and the one that played is kept for the session. The hello gesture is gestures@niko's own
    // "hello" / "hey" (both in anim.img: their name hashes are in the dictionary), upper body, so he can walk on.
    static readonly string[] GREET_CTX = { "GENERIC_HI", "GENERIC_HOWS_IT_GOING", "CHAT_RESP", "GENERIC_THANKS", "GENERIC_YES" };
    int greetCtx, greetTries; bool greetCtxKnown;
    // (w1631) one look 0.35 s after the line was asked for was too early: a streamed line starts later than that, and the next
    // context was asked for on top of it (w1623: all five "not playing" inside 1.6 s - each one may have cut the one before off).
    // Now the line gets 1.6 s to start (looked at every 0.2 s) before the next one is tried; the insult is looked at the same way,
    // the control (the report says the insult is heard).
    double greetSaidAt = -1, insultSaidAt = -1, insultCheckAt = -1;
    static bool Speaking(Ped me) { bool amb = false, any = false; try { amb = Function.Call<bool>("IS_AMBIENT_SPEECH_PLAYING", me); } catch { } try { any = Function.Call<bool>("IS_ANY_SPEECH_PLAYING", me); } catch { } return amb || any; }
    void GreetSpeechLog()
    {
        Ped me = Player.Character; double now = Now();
        bool on = Speaking(me);
        if (on) { if (greetChecks++ < 24) Log("greet speech: " + GREET_CTX[greetCtx] + " playing after " + (now - greetSaidAt).ToString("0.0", System.Globalization.CultureInfo.InvariantCulture) + " s"); if (!greetCtxKnown) { greetCtxKnown = true; Log("greet speech: this voice greets with " + GREET_CTX[greetCtx]); } return; }
        if (now - greetSaidAt < 1.6) { greetCheckAt = now + 0.2; return; }
        if (greetChecks++ < 24) Log("greet speech: " + GREET_CTX[greetCtx] + " not heard in 1.6 s");
        if (greetCtxKnown || greetTries >= GREET_CTX.Length - 1) return;
        greetCtx = (greetCtx + 1) % GREET_CTX.Length; greetTries++; Say(me, GREET_CTX[greetCtx]); greetSaidAt = now; greetCheckAt = now + 0.2;
    }
    void InsultSpeechLog()
    {
        Ped me = Player.Character; double now = Now();
        if (Speaking(me)) { Log("insult speech: GENERIC_INSULT playing after " + (now - insultSaidAt).ToString("0.0", System.Globalization.CultureInfo.InvariantCulture) + " s"); return; }
        if (now - insultSaidAt < 1.6) { insultCheckAt = now + 0.2; return; }
        Log("insult speech: GENERIC_INSULT not heard in 1.6 s");
    }
    void GreetGesture(Ped me)
    {
        const string D = "gestures@niko";
        try
        {
            if (!Function.Call<bool>("HAVE_ANIMS_LOADED", D)) { Function.Call("REQUEST_ANIMS", D); Log("greet: gesture set not loaded yet (asked for it)"); return; }
            if (me.isInVehicle()) return;
            string a = rnd.Next(2) == 0 ? "hello" : "hey";
            Function.Call("TASK_PLAY_ANIM_SECONDARY_UPPER_BODY", me, a, D, 8.0f, 0, 0, 0, 0, -1);
            if (greetChecks < 24) Log("greet: gesture " + a);
        }
        catch (Exception ex) { Log("greet gesture: " + ex.Message); }
    }
    void Antagonize(Ped me, Ped p, int kind)
    {
        if(p.isRequiredForMission)return;
        Mem m = M(p); double now = Now(); nextSay2=-1;
        if(m.greets>=3 && now-m.last<=35 && kind!=K_COP) m.insults=Math.Max(1,m.insults);
        m.insults++; m.last = now; if(kind!=K_COP)StreetAction("taunt");
        Say(me, "GENERIC_INSULT"); insultSaidAt = now; insultCheckAt = now + 0.2;
        bool tough = Tough(p, kind);
        if (kind == K_COP)
        {
            if (m.insults == 1) { Face(p, me); Later(p, "DRAW_GUN|GET_DOWN", 1.3); Log("antagonize LCPD: warned"); }
            else { Later(p, "ARREST_PLAYER|DRAW_GUN", 1.0); try { if (Player.WantedLevel < 1) { Function.Call("ALTER_WANTED_LEVEL", Player, 1); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", Player); } } catch { } Log("antagonize LCPD again: a star"); }
            return;
        }
        if (m.insults == 1)
        {
            Face(p, me); Later(p, tough ? "HECKLE|GENERIC_FUCK_OFF|SHIT" : "GENERIC_FUCK_OFF|SHIT|HECKLE", 1.3);
            Log("antagonize " + LabelOf(p) + ": insult back (tough " + tough + ")"); return;
        }
        // (1209, Nexus P5 "make the npcs attack you when antagonizing them too much") pushed too far: a third insult turns anyone
        // on you. (1209b, w1627: the second insult sent most people running, so there never was a third) the second one now has
        // most of them stand their ground and warn him - a third of them swing at once, one in five still runs
        int roll = rnd.Next(100);
        if (!tough && m.insults == 2 && roll >= 35 && roll < 80)
        {
            Face(p, me); Later(p, "GENERIC_FUCK_OFF|INTIMIDATE_RESP|SHIT", 0.9);
            try { Function.Call("TASK_LOOK_AT_CHAR", p, me, 6000, 0); } catch { }
            Log("antagonize " + LabelOf(p) + ": stands his ground - one more and he swings"); return;
        }
        m.hostile = true;
        bool pushed = !tough && (m.insults >= 3 || roll < 35);
        if (tough || pushed)
        {
            if (pushed) Log("antagonize " + LabelOf(p) + ": pushed too far (insult " + m.insults + ")");
            Later(p, "FIGHT|GENERIC_FUCK_OFF|HECKLE", 0.6);
            Fight(p, me);
            // his friends close by back him up (GTA 6: "the two sisters", gangs together)
            try { foreach (Ped f in World.GetPeds(p.Position, 8f)) if (f != null && f.Exists() && f != p && f != me && f.isAlive && !f.isInVehicle() && KindOf(f) == kind && kind == K_GANG) { Fight(f, me); M(f).hostile = true; } } catch { }
            Log("antagonize " + LabelOf(p) + ": fight");
        }
        else
        {
            Later(p, "SHOCKED", 0.5); m.fled = true;
            try { Function.Call("TASK_SMART_FLEE_CHAR", p, me, 120f, 30000); } catch { }
            if (kind != K_HOMELESS && kind != K_GANG && rnd.Next(100) < 60) { m.callAt = now + 9.0; }        // "I'm calling the cops" - a greet now calms them
            Log("antagonize " + LabelOf(p) + ": runs" + (m.callAt > 0 ? ", will call the police" : ""));
        }
    }
    // the ones who said they would call the cops: in time and still alive -> a star (VI HUD's witness rules take it from there)
    void CallsTick(Ped me, double now)
    {
        if (nextSay2 > 0 && now >= nextSay2) { nextSay2 = -1; if (!Function.Call<bool>("GET_MISSION_FLAG") && sayPed2!=null && sayPed2.Exists() && !Speaking(sayPed2)) SayChain(sayPed2, sayCtx2); }
        FightCheck(me);
        if (now - lastCallScan < 0.5) return; lastCallScan = now;
        List<int> gone = null;
        foreach (KeyValuePair<int, Mem> kv in mem)
        {
            Mem m = kv.Value; Ped p = m.who;
            bool alive = false; try { alive = p.Exists() && p.isAlive; } catch { }
            if (!alive || now - m.last > 600) { if (gone == null) gone = new List<int>(); gone.Add(kv.Key); continue; }
            if (m.callAt > 0 && now >= m.callAt)
            {
                m.callAt = -1;
                bool hurt = false; try { hurt = Function.Call<bool>("HAS_CHAR_BEEN_DAMAGED_BY_CHAR", p, me); } catch { }
                if (!hurt) { try { if (Player.WantedLevel < 1) { Function.Call("ALTER_WANTED_LEVEL", Player, 1); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", Player); } } catch { } Log("a " + LabelOf(p) + " called the police"); }
            }
        }
        if (gone != null) foreach (int id in gone) mem.Remove(id);
    }
    double lastCallScan;

    // ------------------------------------------------------------------ followed (GTA 6: a few minutes -> uncomfortable -> faster -> run or confront)
    void FollowTick(Ped me, double now)
    {
        if (now - lastFollowScan < 0.5) return; lastFollowScan = now;
        float speed = 0f; try { speed = me.Velocity.Length(); } catch { }
        Ped cand = null;
        if (speed > 0.6f)
        {
            try
            {
                Vector3 mv = me.Velocity; mv.Normalize();
                foreach (Ped p in World.GetPeds(me.Position, 7f))
                {
                    if (p == null || !p.Exists() || p == me || !p.isAlive || p.isInVehicle()) continue;
                    Vector3 to = p.Position - me.Position; float d = to.Length(); if (d < 1.5f) continue; to.Normalize();
                    Vector3 pv = p.Velocity; if (pv.Length() < 0.5f) continue; pv.Normalize();
                    if (Vector3.Dot(to, mv) > 0.8f && Vector3.Dot(pv, mv) > 0.8f) { cand = p; break; }     // ahead of him, going his way
                }
            }
            catch { }
        }
        if (cand == null || cand != follower) { if (cand != follower) { follower = cand; followSince = cand != null ? now : -1; followStage = 0; } if (cand == null) return; }
        double f = now - followSince;
        if (followStage == 0 && f > 25) { followStage = 1; try { Function.Call("TASK_LOOK_AT_CHAR", follower, me, 3000, 0); } catch { } Log("followed: " + LabelOf(follower) + " looks back"); }
        else if (followStage == 1 && f > 45) { followStage = 2; Say(follower, "GENERIC_FUCK_OFF"); try { Function.Call("SET_CHAR_MOVE_ANIM_SPEED_MULTIPLIER", follower, 1.35f); } catch { } Log("followed: speeds up"); }
        else if (followStage == 2 && f > 65)
        {
            followStage = 3; int kind = KindOf(follower); Mem m = M(follower); m.hostile = true;
            if (Tough(follower, kind)) { SayChain(follower, "GENERIC_FUCK_OFF|FIGHT|HECKLE"); Fight(follower, me); Log("followed: turns on him"); }
            else { Say(follower, "SHOCKED"); try { Function.Call("TASK_SMART_FLEE_CHAR", follower, me, 100f, 20000); } catch { } m.callAt = now + 12.0; Log("followed: runs, may call the police"); }
        }
    }
    double lastFollowScan;

    // ------------------------------------------------------------------ the card (VI family: dark, white text, keys in white caps)
    void Txt(string s, float x, float y, float sc, int r, int g, int b, int a)
    {
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", r, g, b, a);
        Function.Call("SET_TEXT_CENTRE", false); Function.Call("SET_TEXT_RIGHT_JUSTIFY", false); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0);
        Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y, "STRING", s);
    }
    void Rect(float x, float y, float w, float h, int r, int g, int b, int a) { Function.Call("DRAW_RECT", x + w / 2f, y + h / 2f, w, h, r, g, b, a); }
    // (patch_popups 2026-12-02) VI HUD alive: the prompts go to its help queue = GTA 6's top-left help box with key caps
    // (posted every frame with a short life, so they stay while he aims at the person and go 0.25 s after)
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
    void Card(Ped p, int kind)
    {
        Mem m; mem.TryGetValue(((GTA.@base.iHandleObject)p).Handle, out m);
        string who = LabelOf(p) + (m != null && m.hostile ? "  -  HOSTILE" : m != null && m.greets > 0 ? "  -  MET" : "");
        if (HudHelp("0.25||" + who + "\n0.25|" + (padSeen ? "UP" : "G") + "|Greet\n0.25|" + (padSeen ? "DN" : "H") + "|Antagonize\n")) return;
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        float x = 0.70f, y = 0.60f, w = 0.20f;
        Rect(x, y, w, 0.036f, 12, 14, 18, 225);
        int r = kind == K_COP ? 120 : kind == K_GANG ? 226 : 238, g = kind == K_COP ? 170 : kind == K_GANG ? 98 : 238, b = kind == K_COP ? 255 : kind == K_GANG ? 98 : 240;
        Txt(who, x + 0.010f, y + 0.007f, 0.27f, r, g, b, 255);
        string kg = padSeen ? "UP" : "G", ka = padSeen ? "DN" : "H";
        Rect(x, y + 0.036f, w, 0.066f, 12, 14, 18, 200);
        Rect(x + 0.010f, y + 0.043f, 0.018f, 0.022f, 238, 238, 240, 240); Txt(kg, x + 0.012f, y + 0.043f, 0.24f, 12, 12, 14, 255); Txt("Greet", x + 0.034f, y + 0.043f, 0.28f, 238, 238, 240, 255);
        Rect(x + 0.010f, y + 0.073f, 0.018f, 0.022f, 238, 238, 240, 240); Txt(ka, x + 0.012f, y + 0.073f, 0.24f, 12, 12, 14, 255); Txt("Antagonize", x + 0.034f, y + 0.073f, 0.28f, 238, 238, 240, 255);
    }

    // ------------------------------------------------------------------ test hook: lines added to <game>\vistreet_test.txt
    //   aim 1|0 (aim at whoever is in front) | greet | insult | spawn MODEL (a ped 3 m in front) | log
    bool testAim, testGreet, testInsult; DateTime testStamp; int testDone;
    // (w1635, tests only) "speech CTX CTX ...": each line said by him in turn, in silence, and whether it played: w1635 found
    // GENERIC_HI, GENERIC_HOWS_IT_GOING and CHAT_RESP silent for 1.6 s each while GENERIC_INSULT plays in 0.3 s - his voice has no
    // such lines, so the greet said nothing (Nexus B19-2). This finds the ones it has.
    readonly Queue<string> scanQ = new Queue<string>(); string scanCtx; double scanSaid = -1, scanNext = -1;
    void ScanTick(Ped me, double now)
    {
        if (scanCtx != null)
        {
            if (Speaking(me)) { Log("speech scan: " + scanCtx + " PLAYS (after " + (now - scanSaid).ToString("0.0", System.Globalization.CultureInfo.InvariantCulture) + " s)"); scanCtx = null; scanNext = now + 2.5; return; }
            if (now - scanSaid > 1.8) { Log("speech scan: " + scanCtx + " not heard"); scanCtx = null; scanNext = now + 0.3; }
            return;
        }
        if (scanQ.Count == 0 || now < scanNext || Speaking(me)) return;
        scanCtx = scanQ.Dequeue(); Say(me, scanCtx); scanSaid = now;
    }
    int testLook;
    void TestHook(Ped me)
    {
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(dir, "vistreet_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            string[] all = File.ReadAllLines(p); if (all.Length < testDone) testDone = 0;
            for (int li = testDone; li < all.Length; li++)
            {
                testDone = li + 1; string[] a = all[li].Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue;
                Log("test: " + all[li].Trim());
                if (a[0] == "aim") testAim = a.Length > 1 && a[1] == "1";
                if (a[0] == "greet") testGreet = true;
                if (a[0] == "insult") testInsult = true;
                if (a[0] == "speech") for (int si = 1; si < a.Length; si++) scanQ.Enqueue(a[si]);      // (w1635) which lines his voice has
                if (a[0] == "spawn")
                {
                    Model mdl = new Model(a.Length > 1 ? a[1] : "M_Y_TOURIST_02"); Function.Call("REQUEST_MODEL", mdl.Hash);
                    for (int i = 0; i < 40 && !Function.Call<bool>("HAS_MODEL_LOADED", mdl.Hash); i++) Wait(50);
                    Ped np = World.CreatePed(mdl, me.Position + me.Direction * 3f); if (np != null && np.Exists()) { np.Heading = me.Heading + 180f; Log("test: spawned " + LabelOf(np)); }
                }
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
}
