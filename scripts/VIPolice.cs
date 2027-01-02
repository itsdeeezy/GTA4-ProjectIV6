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

    static readonly string[] CopModels = { "M_Y_COP", "M_M_FATCOP_01", "M_Y_COP_TRAFFIC", "M_Y_STROOPER", "M_Y_SWAT", "M_M_FBI", "M_Y_NHELIPILOT", "M_M_ARMOURED" };
    public VIPolice()
    {
        foreach (string m in CopModels) { try { copHashes.Add(new Model(m).Hash); } catch { } }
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
                    case "vehiclearrests": VehicleArrests = b; break;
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
    void OnTick(object sender, EventArgs e) { costSw.Reset(); costSw.Start(); painted=false; try { Frame(); } catch (Exception ex) {
        try { EndContact(lastClock,1800,"error"); Publish(arrestUntil>0); } catch { }
        Log("err " + ex.Message); } finally { if (shown && !painted) HideFight(); } CostEnd(Log); }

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

    // Timed by the game, independent of render rate. Holding a button through
    // contact is not a tap. Each contest takes a snapshot of available energy.
    internal sealed class Resistance
    {
        public int Goal, Hits, Start, Duration, Last;
        public bool Down;
        public void Begin(int time, float energy, bool down)
        {
            float tired = 1f - Math.Max(0f, Math.Min(1f, energy));
            Goal = 5 + (int)Math.Round(5 * tired);
            Duration = 4100 - (int)Math.Round(650 * tired);
            Start = time; Last = -200; Hits = 0; Down = down;
        }
        public int Step(int time, bool down)
        {
            int age = unchecked(time - Start);
            if (age < 0) return -2;
            if (Hits >= Goal) return 1;
            if (age >= Duration) return -1;
            if (down && !Down && age - Last >= 95) { Hits++; Last = age; }
            Down = down;
            return Hits >= Goal ? 1 : 0;
        }
    }
    enum Contact { None, Approach, Resist, Extract }
    Contact contact;
    readonly Resistance fight = new Resistance();
    Ped officer, skipCop;
    Vehicle stopped;
    int phaseTime, nextContact, stoppedAt = -1, avoidUntil, lastClock, noticeUntil;
    bool sideDoor, rolled, leaveAsked, padUsed;
    float energy, reach=1.28f;
    bool rescued;
    bool VehicleArrests = true;
    float Energy(float spend)
    {
        var use = AppDomain.CurrentDomain.GetData("VI.UseStamina") as Func<float,float>;
        if (use != null) return use(spend);
        object f = AppDomain.CurrentDomain.GetData("VIBody.fatigue");
        return f is int ? Math.Max(0f, Math.Min(1f, 1f - (int)f / 100f)) : 1f;
    }
    readonly bool headless=File.Exists(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"minimap_test.txt"));
    bool ResistKey()
    {
        bool key = !headless && Game.isKeyPressed(System.Windows.Forms.Keys.Space);
        if (headless) {
            string keys = Disk.Keys(Path.Combine(dir,"headless_keys.txt"));
            return keys != null && keys.Contains(" 39 ");
        }
        if (key) { padUsed = false; return true; }
        if (!padBroken) try {
            for (uint i = 0; i < 4; i++) {
                XPad pad;
                if (XGet(i,out pad) != 0) continue;
                if ((pad.buttons & 0x1000) != 0) { padUsed = true; return true; }
                if (fight.Hits==0 && ActivePad(pad)) padUsed=true;
            }
        } catch { padBroken = true; }
        return false;
    }
    // Some police models do not report PedType.Cop. Use the same fallback as VIHud.
    readonly HashSet<int> copHashes=new HashSet<int>();
    bool IsOfficer(Ped c)
    {
        try { if (c.PedType==PedType.Cop) return true; } catch { }
        try { return copHashes.Contains(c.Model.Hash); } catch { return false; }
    }
    bool CanPull(Ped c)
    {
        try { return c != null && c.Exists() && c.isAlive && !c.isInVehicle() &&
            !c.isRequiredForMission && !c.isRagdoll && IsOfficer(c); }
        catch { return false; }
    }
    Vector3 Window(Vehicle car, bool other)
    {
        return car.GetOffsetPosition(new Vector3(other ? reach : -reach, 0.32f, 0f));
    }
    static float Gap(Ped c, Vector3 dest)
    {
        Vector3 a = c.Position - dest;
        if (Math.Abs(a.Z)>1.55f) return 100f;
        return (float)Math.Sqrt(a.X*a.X + a.Y*a.Y);
    }
    // With a car on its roof the wheel-contact flag can stay false even
    // after the chassis settles. Require low speed AND a nearby surface.
    static bool Unsupported(bool inAir,bool inverted,float speed,float dz)
    {
        return inAir && !(inverted && speed<=.36f && dz>=-.15f && dz<=1.65f);
    }
    bool Airborne(Vehicle car)
    {
        if (!Function.Call<bool>("IS_CAR_IN_AIR_PROPER",car)) return false;
        if (!Function.Call<bool>("IS_CAR_UPSIDEDOWN",car)) return true;
        Vector3 point=car.Position;
        float floor=World.GetGroundZ(point+new Vector3(0,0,.5f));
        return Unsupported(true,true,car.Velocity.Length(),point.Z-floor);
    }
    // Keep backup officers from opening the other door in the middle of
    // the contest. Only the lead may grab the driver until the handoff.
    readonly List<Ped> coverTeam = new List<Ped>();
    int coverCheck, coverUntil;
    void DropCover()
    {
        foreach (Ped c in coverTeam) {
            try { if (c.Exists()) Function.Call("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS",c,false); } catch { }
        }
        if (coverTeam.Count!=0) Log("vehicle: released cover "+coverTeam.Count);
        coverTeam.Clear(); coverCheck=coverUntil=0;
    }
    void CoverDriver(Ped me,int time)
    {
        if (time<coverCheck) return;
        coverCheck=time+180;
        foreach (Ped c in cops) {
            if (c==officer || coverTeam.Contains(c) || !CanPull(c)) continue;
            try {
                if ((c.Position-me.Position).Length()>7.5f ||
                    !Function.Call<bool>("HAS_CHAR_SPOTTED_CHAR",c,me)) continue;
                Function.Call("CLEAR_CHAR_TASKS",c);
                Function.Call("TASK_AIM_GUN_AT_CHAR",c,me,coverUntil>0 ? Math.Max(1,coverUntil-time) : 4500);
                coverTeam.Add(c);
                Function.Call("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS",c,true);
            } catch { }
        }
    }
    // Only the lead owns a gesture. Leave feet, the driver and steering
    // to the engine. The real full-body eviction is reserved for timeout.
    const string ReachSet="veh@std";
    bool reachRequested, reaching, sawReach;
    string reachClip;
    void PrepareReach()
    {
        if (rolled || reachRequested) return;
        try { Function.Call("REQUEST_ANIMS",ReachSet); reachRequested=true; } catch { }
    }
    void ReleaseReach()
    {
        if (reaching && officer!=null) try {
            if (officer.Exists() && Function.Call<bool>("IS_CHAR_PLAYING_ANIM",officer,ReachSet,reachClip))
                Function.Call("CLEAR_CHAR_SECONDARY_TASK",officer);
        } catch { }
        if (reachRequested) try { Function.Call("REMOVE_ANIMS",ReachSet); } catch { }
        reaching=sawReach=reachRequested=false;
    }
    void StartReach(Ped me, int duration, float gap)
    {
        if (!rolled && gap<=.63f && reachRequested) try {
            if (Function.Call<bool>("HAVE_ANIMS_LOADED",ReachSet)) {
                reachClip=sideDoor ? "jack_perp_ps" : "jack_perp_ds";
                // Use a bounded secondary task. No root motion or weapon changes.
                Function.Call("TASK_PLAY_ANIM_SECONDARY_UPPER_BODY",officer,reachClip,ReachSet,8f,0,0,0,0,duration);
                reaching=true;
                return;
            }
        } catch { }
        // A pinned door, overturned car or unavailable clip calls for cover.
        try { Function.Call("TASK_AIM_GUN_AT_CHAR",officer,me,duration); } catch { }
    }
    internal static float PullPhase(int age,int sinceTap)
    {
        float enter=Math.Min(1,Math.Max(0,age)/440f);
        float push=sinceTap>=0 && sinceTap<280 ? (float)Math.Sin(Math.PI*sinceTap/280) : 0f;
        float strain=(float)Math.Sin(age*.0085f);
        return .05f+enter*(.21f+.048f*strain-.072f*push);
    }
    void PullStep(Ped me,int time)
    {
        if (!reaching) return;
        int age=time-fight.Start;
        try {
            if (!Function.Call<bool>("IS_CHAR_PLAYING_ANIM",officer,ReachSet,reachClip)) {
                if (age<220) return;
                reaching=false;
                Function.Call("TASK_AIM_GUN_AT_CHAR",officer,me,Math.Max(1,fight.Duration-age));
                return;
            }
            if (!sawReach) {
                Function.Call("SET_CHAR_ANIM_SPEED",officer,ReachSet,reachClip,0f);
                sawReach=true;
                if (headless) Log("vehicle: active reach "+reachClip);
            }
            Function.Call("SET_CHAR_ANIM_CURRENT_TIME",officer,ReachSet,reachClip,PullPhase(age,fight.Hits==0 ? -1 : age-fight.Last));
        } catch { ReleaseReach(); }
    }
    bool pulledDoor;
    void TakeGrip(Ped me,Vehicle car)
    {
        pulledDoor=false;
        try {
            Function.Call("TASK_LOOK_AT_CHAR",officer,me,4100,0);
            // A rolled car may be resting on its door. Never force it into
            // the ground, break a lock, or repair a broken hinge.
            if (sideDoor || rolled || Function.Call<bool>("IS_CAR_DOOR_DAMAGED",car,0)) return;
            GTA.Native.Pointer angle=typeof(float), latch=typeof(int);
            Function.Call("GET_DOOR_ANGLE_RATIO",car,0,angle);
            Function.Call("GET_CAR_DOOR_LOCK_STATUS",car,latch);
            if ((float)angle>.01f || (int)latch>1) return;
            Function.Call("OPEN_CAR_DOOR",car,0);
            pulledDoor=true;
        } catch { }
    }
    void BreakGrip()
    {
        if (!pulledDoor) return;
        pulledDoor=false;
        try {
            if (stopped!=null && stopped.Exists() && !rolled &&
                !Function.Call<bool>("IS_CAR_DOOR_DAMAGED",stopped,0))
                Function.Call("SHUT_CAR_DOOR",stopped,0);
        } catch { }
    }
    void EndContact(int time, int delay, string reason)
    {
        ReleaseReach();
        DropCover();
        if (contact != Contact.None) {
            pulledDoor=false;
            Log("vehicle: " + contact + " -> " + reason);
            if (officer != null) {
                try {
                    if (officer.Exists()) Function.Call("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS",officer,false);
                    if (CanPull(officer) && !Mission() && !Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"))
                        Function.Call("CLEAR_CHAR_TASKS",officer);
                } catch { }
            }
        }
        contact = Contact.None; officer = null; stopped = null;
        stoppedAt = -1; nextContact = time + delay;
    }
    static bool ClearSeat(Vehicle car)
    {
        try { return car.PassengerSeats>0 && Function.Call<bool>("IS_CAR_PASSENGER_SEAT_FREE",car,0); }
        catch { return false; }
    }
    bool WindowOccupied(Vehicle car, Ped me)
    {
        if (!sideDoor || ClearSeat(car)) return false;
        if (contact!=Contact.Extract) return true;
        // The game reserves the passenger seat as the driver shuffles across.
        // Cancel only for another occupant during this native exit task.
        try {
            Ped occupant=car.GetPedOnSeat(VehicleSeat.RightFront);
            return occupant!=null && occupant.Exists() && occupant!=me;
        } catch { return true; }
    }
    bool checkExit;
    Vector3 DoorClearance(Vehicle car)
    {
        // The officer and a standing driver must both fit outside the open door.
        // Walk in from the outer edge of its swing. The officer can squeeze up
        // to the glass beside a wall even when there is no room to pull anyone out.
        return car.GetOffsetPosition(new Vector3(-reach-1.18f,.32f,0));
    }
    void CoverDoor(Ped me, Vehicle car, int time, bool inverted, bool passengerOnly=false)
    {
        float best = 16f;
        Vector3 a=new Vector3(),b=new Vector3();
        car.Model.GetDimensions(ref a,ref b);
        reach=Math.Max(1.18f,Math.Min(1.95f,(b.X-a.X)*0.5f+0.38f));
        // Prefer the driver's window. On a wreck a second officer may reach
        // the other side while the driver's door is against another car.
        bool other = (inverted || passengerOnly) && ClearSeat(car);
        if (passengerOnly && !other) return;
        foreach (Ped c in cops) {
            if (!CanPull(c) || (!passengerOnly && time < avoidUntil && c == skipCop)) continue;
            try {
                if (!Function.Call<bool>("HAS_CHAR_SPOTTED_CHAR",c,me)) continue;
                for (int side=passengerOnly ? 1 : 0;side<(other ? 2 : 1);side++) {
                    float score = Gap(c,Window(car,side==1)) + side*0.65f;
                    if (score >= best) continue;
                    best = score; officer = c; sideDoor = side==1;
                }
            } catch { }
        }
        if (officer == null) { nextContact = time+300; return; }
        stopped = car; rolled = inverted; contact = Contact.Approach; phaseTime = time;
        PrepareReach();
        checkExit = !rolled && !sideDoor && ClearSeat(car);
        Vector3 target = checkExit ? DoorClearance(car) : Window(car,sideDoor);
        target.Z = officer.Position.Z;
        Function.Call("CLEAR_CHAR_TASKS",officer);
        Function.Call("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS",officer,true);
        Function.Call("TASK_FOLLOW_NAV_MESH_TO_COORD",officer,target.X,target.Y,target.Z,3,5500,0.36f);
        Log("vehicle: moving to "+(sideDoor?"passenger":"driver")+" window, overturned="+rolled+" gap="+Gap(officer,target).ToString("0.00"));
    }
    static float WindowReach(bool inverted,bool passenger,int elapsed,bool canCross)
    {
        if (inverted) return 1.16f;
        if (elapsed < 3100) return .48f;
        // At the storefront a cop beside the tail reached from 1.16 m away.
        // Prefer a real path to the other seat over an exit into the wall.
        return !passenger && canCross ? .74f : 1.16f;
    }
    void DoorStep(Player pl, Ped me, int stars, int time)
    {
        if (Game.Paused) return;
        if (time < lastClock) { avoidUntil = noticeUntil = 0; EndContact(time,500,"load"); }
        lastClock = time;
        if (!VehicleArrests || !PoliceArrests || arrestUntil>0 || stars<=0 || !me.isAlive ||
            Mission() || Function.Call<bool>("IS_PLAYER_BEING_ARRESTED") ||
            Function.Call<bool>("IS_SCREEN_FADED_OUT") || Function.Call<bool>("IS_SCREEN_FADING_OUT") ||
            true.Equals(AppDomain.CurrentDomain.GetData("VI.Cinema"))) {
            if (contact != Contact.None || stoppedAt >= 0 || coverUntil!=0) EndContact(time,300,"interrupted");
            noticeUntil=0; return;
        }
        if (contact == Contact.Extract && !me.isInVehicle()) {
            Ped lead = officer;
            bool close = CanPull(lead) && (lead.Position-me.Position).Length()<4.5f;
            EndContact(time,2000,"driver out");
            if (close && pl.WantedLevel>0) {
                StartArrest(pl,me,pl.WantedLevel,"pulled from car");
                arrester=lead; relief=false; reliefAt=0; cuffs=new CuffRoute(); arrestSentAt=-99; handsAt=now+0.6;
                HoldFire(me,"driver out");
            }
            return;
        }
        if (!me.isInVehicle() || (contact != Contact.Extract && (!pl.CanControlCharacter ||
            true.Equals(AppDomain.CurrentDomain.GetData("iFruit.Out"))))) {
            if (contact != Contact.None || stoppedAt>=0 || coverUntil!=0) EndContact(time,500,"left seat or controls");
            return;
        }
        if (coverUntil!=0) {
            Vehicle v=me.CurrentVehicle;
            if (time>=coverUntil || v==null || !v.Exists() || v.GetPedOnSeat(VehicleSeat.Driver)!=me ||
                v.Velocity.Length()>2.5f || v.isOnFire || Function.Call<bool>("IS_CHAR_SHOOTING",me)) DropCover();
            else CoverDriver(me,time);
        }
        if (time < noticeUntil) DrawFight(time,true);
        if (!headless && contact!=Contact.Resist && contact!=Contact.Extract) DetectPad(time);
        if (time < nextContact) return;
        Vehicle car = me.CurrentVehicle;
        if (car==null || !car.Exists() || !car.Model.isCar || (stopped!=null && car!=stopped) ||
            car.Velocity.Length() > (contact==Contact.None ? 0.65f : 1.65f) ||
            (contact!=Contact.Extract && car.GetPedOnSeat(VehicleSeat.Driver)!=me) ||
            car.isOnFire || car.EngineHealth < -350f || Function.Call<bool>("IS_CAR_DEAD",car) ||
            Function.Call<bool>("IS_CAR_IN_WATER",car) || Airborne(car) ||
            Function.Call<bool>("IS_CHAR_SHOOTING",me) || now-lastArmed<ArmedGraceSeconds) {
            EndContact(time,250,"unsafe or moving"); return;
        }
        bool inverted = Function.Call<bool>("IS_CAR_UPSIDEDOWN",car);
        if (contact==Contact.None) {
            if (stoppedAt<0) { stoppedAt=time; stopped=car; return; }
            if (time-stoppedAt>=1250) CoverDoor(me,car,time,inverted);
            return;
        }
        if (rolled!=inverted || !CanPull(officer) || WindowOccupied(car,me)) { EndContact(time,250,"reassign"); return; }
        float gap = Gap(officer,Window(car,sideDoor));
        int elapsed=time-phaseTime;
        if (contact==Contact.Approach) {
            if (checkExit) {
                if (Gap(officer,DoorClearance(car))<=.52f || !ClearSeat(car)) {
                    checkExit=false;
                    Vector3 target=Window(car,false);
                    Function.Call("TASK_FOLLOW_NAV_MESH_TO_COORD",officer,target.X,target.Y,officer.Position.Z,3,3400,.32f);
                    phaseTime=time;
                    Log("vehicle: final step to driver door");
                } else if (elapsed>3900) {
                    bool other=car.Velocity.Length()<=.65f && ClearSeat(car);
                    EndContact(time,200,"no room to open driver door");
                    if (other) CoverDoor(me,car,time,inverted,true);
                }
                return;
            }
            // Let the officer finish the last step before opening the door.
            float closeAt=WindowReach(rolled,sideDoor,elapsed,
                !sideDoor && !rolled && elapsed>=3100 && gap>.74f && gap<=1.16f && ClearSeat(car));
            if (gap>closeAt || !Function.Call<bool>("HAS_CHAR_SPOTTED_CHAR",officer,me)) {
                if (elapsed>5000) {
                    // A second patrol cannot reach the same obstructed door either.
                    // Try the passenger window once, including the original officer
                    // if alone. Recheck movement before issuing any new task.
                    bool alternate = !sideDoor && car.Velocity.Length()<=0.65f && ClearSeat(car);
                    skipCop=officer; avoidUntil=time+4200;
                    EndContact(time,150,alternate ? "blocked, switch windows" : "blocked, next officer");
                    if (alternate) CoverDoor(me,car,time,inverted,true);
                }
                return;
            }
            // The short turn task ends immediately. Without the stand task the
            // engine resumes fleeing or aiming before the player can respond.
            Vector3 facing=me.Position-officer.Position;
            officer.Heading=(float)(Math.Atan2(-facing.X,facing.Y)*180.0/Math.PI);
            Function.Call("TASK_STAND_STILL",officer,4900);
            try { Function.Call("SAY_AMBIENT_SPEECH",officer,"STOP_ON_FOOT",1,1,0); } catch { }
            CoverDriver(me,time);
            TakeGrip(me,car);
            energy=Energy(0);
            havePoint=false;
            fight.Begin(time,energy,ResistKey()); contact=Contact.Resist;
            StartReach(me,fight.Duration,gap);
            Log("vehicle: contact at "+gap.ToString("0.00")+" m, stamina="+energy.ToString("0.00")+" taps="+fight.Goal+" ms="+fight.Duration);
        }
        if (contact==Contact.Resist) {
            if (gap>1.85f) { EndContact(time,400,"lost grip"); return; }
            CoverDriver(me,time);
            int before=fight.Hits, outcome=fight.Step(time,ResistKey());
            if (fight.Hits>before) energy=Energy(0.055f);
            if (outcome==0) { PullStep(me,time); DrawFight(time,false); return; }
            if (outcome==-2) { EndContact(time,500,"load"); return; }
            if (outcome>0) {
                BreakGrip();
                Ped pushed=officer;
                EndContact(time,5600,"broke free");
                noticeUntil=time+285;
                DrawFight(time,true);
                coverUntil=time+2600;
                try { pushed.ForceRagdoll(850,false); } catch { }
                CoverDriver(me,time);
                return;
            }
            if (pl.WantedLevel<=0) { EndContact(time,0,"cleared"); return; }
            ReleaseReach();
            contact=Contact.Extract; phaseTime=time; leaveAsked=rolled || sideDoor; rescued=false;
            Log("vehicle: lost "+fight.Hits+"/"+fight.Goal+", extracting");
            if (leaveAsked) {
                Function.Call("TASK_LEAVE_CAR",me,car);
                if (sideDoor && !rolled) {
                    // Leave room for the passenger door and the departing driver.
                    // Standing at the window let the open door knock the cop over.
                    Vector3 cover=car.GetOffsetPosition(new Vector3(reach+.50f,1.86f,0));
                    Function.Call("TASK_FOLLOW_NAV_MESH_TO_COORD",officer,cover.X,cover.Y,officer.Position.Z,2,2750,0.30f);
                } else Function.Call("TASK_TURN_CHAR_TO_FACE_CHAR",officer,me);
            }
            else Function.Call("TASK_ENTER_CAR_AS_DRIVER",officer,car,3500);
            return;
        }
        if (gap>(sideDoor && leaveAsked ? 4.5f : 3.3f)) { EndContact(time,500,"out of reach"); return; }
        if (elapsed>3100 && elapsed<=6500 && !rolled && !leaveAsked) {
            leaveAsked=true;
            Function.Call("TASK_LEAVE_CAR",me,car);
            Log("vehicle: blocked door, exit task");
        }
        // The other side of an upright vehicle is not a valid driver exit.
        // Cancel gracefully if the native exit task has no route.
        if (sideDoor && !rolled && elapsed>6500) { EndContact(time,900,"passenger exit failed"); return; }
        if (elapsed>(rolled?3500:6500)) {
            if (elapsed>(rolled?5400:8400)) { EndContact(time,900,"exit failed"); return; }
            if (!rescued && leaveAsked && gap<1.5f && car.Velocity.Length()<0.35f && car.GetPedOnSeat(VehicleSeat.Driver)==me) {
                // Last resort only for a trapped driver. Use the ground occupied by
                // the responding officer, never an unverified offset in a wall.
                Vector3 here=officer.Position;
                rescued=true;
                Function.Call("WARP_CHAR_FROM_CAR_TO_COORD",me,here.X,here.Y,here.Z);
                Log("vehicle: trapped driver at responder");
            }
        }
    }
    // Read the device before the first press. A connected idle controller or
    // stick drift must not take the key label away from a keyboard player.
    static bool ActivePad(XPad s)
    {
        return s.buttons!=0 || s.lt>36 || s.rt>36 ||
            Math.Abs((int)s.lx)>12500 || Math.Abs((int)s.ly)>12500 ||
            Math.Abs((int)s.rx)>12500 || Math.Abs((int)s.ry)>12500;
    }
    int lastDevicePoll = -1000;
    void DetectPad(int time)
    {
        if (time>=lastDevicePoll && time-lastDevicePoll<110) return;
        lastDevicePoll=time;
        if (Game.isKeyPressed(System.Windows.Forms.Keys.W) || Game.isKeyPressed(System.Windows.Forms.Keys.S) ||
            Game.isKeyPressed(System.Windows.Forms.Keys.A) || Game.isKeyPressed(System.Windows.Forms.Keys.D) ||
            Game.isKeyPressed(System.Windows.Forms.Keys.Space)) { padUsed=false; return; }
        if (!padBroken) try {
            bool connected=false;
            for (uint i=0;i<4;i++) {
                XPad pad;
                if (XGet(i,out pad)!=0) continue;
                connected=true;
                if (ActivePad(pad)) { padUsed=true; return; }
            }
            if (!connected) padUsed=false;
        } catch { padBroken=true; padUsed=false; }
    }

    [System.Runtime.InteropServices.DllImport("VIMinimap.asi", CallingConvention=System.Runtime.InteropServices.CallingConvention.Cdecl,CharSet=System.Runtime.InteropServices.CharSet.Ansi)]
    static extern void MM_UI(int slot,string commands);
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi", CallingConvention=System.Runtime.InteropServices.CallingConvention.Cdecl)]
    static extern int MM_HudDrawn();
    const int GripSlot=14;
    bool noLayer, shown, painted, havePoint;
    float gripX, gripY;
    void HideFight()
    {
        shown=false;
        try { MM_UI(GripSlot,""); } catch { }
    }
    // Project the actual front window. Use the same back-buffer pixel
    // convention as the race gates. Never put a cue under the minimap.
    void GripPoint()
    {
        float x=640, y=481;
        try {
            Vector3 w=Window(stopped,sideDoor);
            var size=Game.Resolution;
            GTA.Native.Pointer vp=typeof(int),px=typeof(float),py=typeof(float);
            Function.Call("GET_GAME_VIEWPORT_ID",vp);
            Function.Call("GET_VIEWPORT_POSITION_OF_COORD",w.X,w.Y,w.Z+(rolled?.18f:.48f),(int)vp,px,py);
            float a=(float)px/size.Width, b=(float)py/size.Height;
            if (a>.055f && a<.945f && b>.12f && b<.89f && !(a<.24f && b>.68f) && !(a>.78f && b<.30f)) {
                x=a*1280; y=b*720;
            }
        } catch { }
        gripX=x; gripY=y; havePoint=true;
    }

    // One button follows the struggle. White advances on presses. The unfilled
    // part dwindles with the clock, warming only during the last second.
    internal static string GripArt(Resistance f,int time,bool won,int until,bool pad,float x,float y)
    {
        int age=Math.Max(0,time-f.Start);
        float remain=Math.Max(0,f.Duration-age), alpha=won ? Math.Min(1,Math.Max(0,(until-time)/175f)) : Math.Min(1,(age+30)/115f);
        float pulse=Math.Max(0,1-(age-f.Last)/155f);
        float hint=f.Hits==0 ? .045f*(float)Math.Sin(age*.016f) : 0;
        float scale=(1+hint+.10f*pulse*pulse)*(won?1+.12f*(1-alpha):.82f+.18f*alpha);
        float r=(pad ? 15.8f : 23.8f)*scale;
        float progress=won ? 1 : Math.Max(0,(f.Hits-pulse*pulse)/f.Goal);
        float end=360*progress, tail=end+(360-end)*Math.Min(1,remain/f.Duration);
        var cmd=new System.Text.StringBuilder(384);
        var inv=CultureInfo.InvariantCulture;
        // The native arc command uses vertical units on both axes, even on 21:9.
        cmd.AppendFormat(inv,"A {0:0.##} {1:0.##} {2:0.##} {3:0.##} 0 360 7 7 9 {4:0.###}\n",x,y,r*.5f,r,alpha*.90f);
        if (tail>end+.1f) {
            bool urgent=remain<1050;
            cmd.AppendFormat(inv,"A {0:0.##} {1:0.##} {2:0.##} {3:0.##} {4:0.##} {5:0.##} {6} {7:0.###}\n",
                x,y,r*.82f,r*.18f,end,tail,urgent?"255 104 105":"224 224 225",alpha*(urgent?.94f:.46f));
        }
        if (end>.1f)
            cmd.AppendFormat(inv,"A {0:0.##} {1:0.##} {2:0.##} {3:0.##} 0 {4:0.##} 255 255 251 {5:0.###}\n",x,y,r*.82f,r*.18f,end,alpha);
        cmd.AppendFormat(inv,"A {0:0.##} {1:0.##} {2:0.##} {3:0.##} 0 360 255 255 251 {4:0.###}\n",x,y,r*.316f,r*.632f,alpha);
        cmd.AppendFormat(inv,"T {0:0.##} {1:0.##} {2:0.##} 8 8 11 {3:0.###} 11|{4}\n",x,y,(pad?11.7f:7.45f)*scale,alpha,pad?"A":"SPACE");
        return cmd.ToString();
    }
    void DrawFight(int time,bool won)
    {
        if (!won) GripPoint();
        if (!havePoint) return;
        if (!noLayer) try {
            if (MM_HudDrawn()!=0) {
                MM_UI(GripSlot,GripArt(fight,time,won,noticeUntil,padUsed,gripX,gripY));
                painted=shown=true;
                return;
            }
        } catch { noLayer=true; }
        // Standalone police installs also need an actionable control hint.
        if (won) return;
        Function.Call("SET_TEXT_RENDER_ID",ScreenRid());
        float x=gripX/1280f, y=gripY/720f;
        Text(padUsed?"TAP A":"TAP SPACE",x,y-.018f,.26f,1,255,255,255,255);
        Rect(x-.032f,y+.014f,.064f,.004f,10,10,12,195);
        Rect(x-.032f,y+.014f,.064f*fight.Hits/fight.Goal,.004f,255,255,255,255);
    }
    void Rect(float x, float y, float w, float h, int r, int g, int b, int a)
    {
        if (a <= 0 || w <= 0f) return;
        Function.Call("DRAW_RECT", x + w / 2f, y + h / 2f, w, h, r, g, b, a > 255 ? 255 : a);
    }
    // align: 0 left, 1 centre, 2 right (x is the right edge then)
    void Text(string s, float x, float y, float scale, int align, int r, int g, int b, int a)
    {
        if (a <= 0 || s == null || s.Length == 0) return;
        Function.Call("SET_TEXT_FONT", 0);
        Function.Call("SET_TEXT_SCALE", scale*.64f, scale);
        Function.Call("SET_TEXT_COLOUR", r, g, b, a > 255 ? 255 : a);
        Function.Call("SET_TEXT_CENTRE", align == 1);
        Function.Call("SET_TEXT_RIGHT_JUSTIFY", align == 2);
        Function.Call("SET_TEXT_DROPSHADOW", true, 0, 0, 0, a > 255 ? 255 : a);
        Function.Call("SET_TEXT_EDGE", false, 0, 0, 0, 0);
        if (align == 2) Function.Call("SET_TEXT_WRAP", 0.0f, x); else Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", align == 2 ? 0.0f : x, y, "STRING", s);
    }

    void Frame()
    {
        frame++; now = sw.Elapsed.TotalSeconds;
        IniWatch(iniFile ?? (iniFile = Path.Combine(dir, "scripts\\VIExtras.ini")));
        Player pl = Player; Ped me = pl.Character; if (me == null || !me.Exists()) { if(contact!=Contact.None || coverUntil!=0) EndContact(lastClock,0,"unloaded"); Publish(false); ReleaseHeld(); return; }
        TestHook(pl, me);
        if (now >= wantedAt) { wantedAt = now + 0.2; try { wantedQ = pl.WantedLevel; } catch { } }
        int wanted = wantedQ;
        if (wanted <= 0 && arrestUntil < 0 && taseFlash < 0) {
            if (contact!=Contact.None || stoppedAt>=0 || coverUntil!=0) EndContact(Game.GameTime,0,"no stars");
            if (held.Count>0) ReleaseHeld();
            Publish(false); noticeUntil=0; lastHealth = -1; cops.Clear(); stillSince = -1; return; }   // calm: nothing to do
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

        bool seated=me.isInVehicle();
        if (seated) stillSince=-1;
        if (contact!=Contact.None || stoppedAt>=0 || coverUntil!=0 || (seated && PoliceArrests && VehicleArrests && wanted>0))
            DoorStep(pl,me,wanted,Game.GameTime);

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
                else if (seated && VehicleArrests && PoliceArrests) { } // Never start the foot arrest from a car.
                else if (complying && by == arrester) { }
                else if (now < subduedUntil || complying) { if (now > holdFireAt) HoldFire(me, "a hit while " + (complying ? "complying" : "down")); }
                else Tase(pl, me, wanted);
            }
        }
        lastHealth = hp; lastArmour = ar;
        // (1209) "VI.Arrest": true while he is tased / being arrested - other scripts keep their prompts off him (VI Rob's MUG
        // card sat on screen while his hands were up)
        Publish(arrestUntil>0 || now<subduedUntil || contact==Contact.Resist || contact==Contact.Extract);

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
                    nextArrestTask = now + (cuffs != null ? .16 : 1.0); if (cops.Count == 0) ScanCops(me);
                    Vector3 p2 = me.Position;
                    bool keepCop = false; try { keepCop = arrester != null && arrester.Exists() && arrester.isAlive && !arrester.isInVehicle() && (arrester.Position - p2).Length() < 30f; } catch { }
                    if (!keepCop)
                    {
                        Ped best = null; float bd = 45f;
                        foreach (Ped c in cops) { try { if (!CanPull(c)) continue; float d = (c.Position - p2).Length(); if (d < bd) { bd = d; best = c; } } catch { } }
                        if (best!=null && cuffs!=null) {
                            arrester=best; cuffs=new CuffRoute(); CuffDriver(me,p2);
                        }
                        else if (best != null) { arrester = best; arrestSentAt = now; FreeArrester(best); try { Function.Call("TASK_CHAR_ARREST_CHAR", best, me); Log("cop sent to arrest, " + bd.ToString("0") + " m away"); } catch (Exception ex) { Log("arrest task: " + ex.Message); } }
                    }
                    else if (cuffs != null) CuffDriver(me,p2);
                    else if (now - arrestSentAt > 4.0)
                    {
                        arrestSentAt = now; float ad = 0f; try { ad = (arrester.Position - p2).Length(); } catch { } FreeArrester(arrester);
                        try { Function.Call("TASK_CHAR_ARREST_CHAR", arrester, me); Log("the same cop asked again (no arrest yet, " + ad.ToString("0.0") + " m away)"); } catch (Exception ex) { Log("arrest task: " + ex.Message); }
                    }
                }
            }
        }
    }

    void Publish(bool active)
    {
        if (active==arrestPub) return;
        arrestPub=active; AppDomain.CurrentDomain.SetData("VI.Arrest",active);
    }
    void ScanCops(Ped me)
    {
        cops.Clear();
        try
        {
            foreach (Ped c in World.GetPeds(me.Position, 60f))
            {
                if (c == null || !c.Exists() || c == me) continue;
                bool cop = IsOfficer(c);
                if (cop) cops.Add(c);
                if (cops.Count >= 32) break;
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
                if (!CanPull(c) || (c.Position - p).Length() > 50f) continue;
                if (keep && c == arrester || held.Contains(c)) continue;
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
    // A pulled driver can finish the exit several metres beyond the window.
    // Walk round the door first. Reissuing ARREST while the officer was closing
    // the last metre could turn him away from a surrendering driver.
    sealed class CuffRoute
    {
        public enum Action { Wait, Approach, Arrest }
        double walkUntil, sent, progress;
        float best;
        int paths;
        public Action Step(double t, float gap)
        {
            if (float.IsNaN(gap) || gap < 0 || gap >= 30) return Action.Wait;
            if (walkUntil > 0) {
                if (gap > 1.48f && t < walkUntil) return Action.Wait;
                walkUntil = 0;
            }
            else {
                if (paths > 0 || best > 0) {
                    if (gap + .35f < best) { best=gap; progress=t; }
                    // Give a closing officer time to finish. Never restart a grab
                    // just because the four second timer expired at arm's length.
                    if (t-sent < 4.0 || (t-progress < 1.75 && t-sent < 7.5) ||
                        (gap < 1.85f && t-sent < 7.5)) return Action.Wait;
                }
                if (gap > 1.85f && paths < 2) {
                    ++paths; walkUntil = t + 2.8;
                    return Action.Approach;
                }
            }
            sent=progress=t; best=Math.Max(.01f,gap);
            return Action.Arrest;
        }
        public void MissedPath() { walkUntil = .001; }
    }
    CuffRoute cuffs;
    bool relief;
    double reliefAt;
    float reliefGap;
    // Cover officers used to hold their aim for all 15 seconds even with
    // a cruiser between the lead and the driver. Allow one change of lead
    // after a stalled approach, never while closing or within grabbing range.
    void CheckRelief(Ped me, Vector3 p,float gap)
    {
        if (relief) return;
        if (gap<2.1f || reliefAt<=0 || gap+.45f<reliefGap) {
            reliefAt=now+3.4; reliefGap=gap; return;
        }
        if (now<reliefAt) return;
        reliefAt=now+.65;
        Ped pick=null;float best=Math.Min(9f,gap+1f);
        foreach (Ped c in held) {
            if (c==arrester || !CanPull(c)) continue;
            try {
                float d=Gap(c,p);
                if (d<best && Function.Call<bool>("HAS_CHAR_SPOTTED_CHAR",c,me)) {
                    best=d; pick=c;
                }
            } catch {}
        }
        if (pick==null) return;
        relief=true;
        arrester=pick;
        cuffs=new CuffRoute();
        FreeArrester(pick);
        try { Function.Call("CLEAR_CHAR_TASKS",pick); } catch {}
        Log("driver on foot: relief officer at "+best.ToString("0.00")+" m");
    }
    void CuffDriver(Ped me, Vector3 p)
    {
        if (Mission() || me.isInVehicle() || arrester.isRagdoll) return;
        CheckRelief(me,p,(arrester.Position-p).Length());
        float gap=(arrester.Position-p).Length();
        CuffRoute.Action a=cuffs.Step(now,gap);
        nextArrestTask=now+.16;
        if (a==CuffRoute.Action.Wait) return;
        FreeArrester(arrester);
        if (a==CuffRoute.Action.Approach) {
            try {
                Function.Call("TASK_FOLLOW_NAV_MESH_TO_COORD",arrester,p.X,p.Y,p.Z,3,2800,.82f);
                Log("driver on foot: closing from "+gap.ToString("0.00")+" m");
            } catch (Exception ex) { cuffs.MissedPath(); Log("arrest path: "+ex.Message); }
            return;
        }
        arrestSentAt=now;
        try {
            Function.Call("TASK_CHAR_ARREST_CHAR",arrester,me);
            Log("driver on foot: arrest task at "+gap.ToString("0.00")+" m");
        } catch (Exception ex) { Log("arrest task: "+ex.Message); }
    }
    void StartArrest(Player pl, Ped me, int wanted, string why)
    {
        cuffs = null;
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
