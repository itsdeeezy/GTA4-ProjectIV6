// Gunplay for GTA IV (ScriptHookDotNet script): a tight over-the-shoulder aim camera, per-weapon reticles, a Focus
// ability (slow motion, vitals on the people you could shoot, vital shots), health / Focus bars and a kill camera.
// Files: scripts\Gunplay.cs (+ optional Gunplay.ini), update\pc\textures\gunplay.wtd, update\pc\textures\hud.wtd.
// The camera only ever moves ALONG the game's own aim ray (and changes the field of view), so the centre of the
// screen stays exactly where the game shoots.
using System;
using System.IO;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class Gunplay : Script
{
    // ------------------------------------------------------------------ settings (scripts\Gunplay.ini overrides)
    bool EnableCamera = true, EnableReticle = true, EnableBars = true, EnableFocus = true, EnableVitals = true;
    bool EnableKillCam = true, VitalShots = true, EnemyLight = false, HitMarkers = true, MissionVitals = false;      // (12-11) MissionVitals: limb shots disarm a mission's people too
    float KeepBehind = 0.5f;         // metres the camera always stays behind Niko's head (along the aim ray)
    const float AimCamBehind = 0.69f;   // where the game's own aim camera sits behind his head (measured: pistol, shotgun, rifle)
    float AimDolly = -0.75f; bool aimSide, dbgDraw = true, testNoHelp; float RifleDolly = -0.30f; bool IdleDot = true, LockOn = false, lockErr; double nextLockSet; const double HitMarkTime = 0.24;         // metres the camera moves along the aim ray while aiming (+ in, - back)
    float FocusDolly = -0.21f;       // ... and in Focus
    float AimFov = 1.0f, FocusFov = 0.92f;           // field-of-view multipliers (above 1 = wider)
    float FocusScale = 0.35f;        // game speed in Focus
    float FocusSeconds = 7.0f;       // a full bar lasts this long (real seconds)
    float FocusShotCost = 0.06f;     // each shot in Focus costs this share of the bar
    float FocusRefillSeconds = 30f;  // empty -> full when left alone
    float FocusKillGain = 0.12f, FocusVitalGain = 0.10f;
    // (2026-12-01) GTA 6's Focus level (the phone's Fitness app): VI Skills' Shooting, +6 XP a shot on target. It stretches
    // the bar and speeds the refill by FocusSkillGain either way from the level-50 start; FocusSkill = 0 keeps the numbers above.
    bool FocusSkill = true; float FocusSkillGain = 0.30f;
    int focusSkill = 50; double focusSkillAt; int bodyFocusAt = int.MinValue; bool testFocus; int headshots;
    int FocusKey = 0x14;             // Caps Lock
    int FocusKey2 = 0;               // a second key (0 = none)
    int PadFocus = 0x0080;           // XInput button mask: right stick click
    float KillCamChance = 0.25f, KillCamCooldown = 25f, KillCamSeconds = 1.9f, KillCamScale = 0.22f, KillCamMinDist = 4.5f;
    float ReticleScale = 1.0f, BarsX = 0.0328f, BarsY = 0.0333f;
    bool SimpleDot; float DotSize = 1.0f, DotAlpha = 1.0f; int ridLogged = -2;      // SimpleDot: one plain dot instead of the GTA 6 reticles (Nexus: Nekoblah)

    // The screen's render id. GTA IV hands render ids out as its viewports are made (the screen's is the script viewport's,
    // [0x118D804] + 0x540 in 1.2.0.59), so it is not always 8: it can differ on other setups and change when a load rebuilds
    // the viewports (Nexus 2026-11: wheel / reticle gone after a save load or an episode switch, or never visible at all).
    static int ridPtr = -1, ridLast = -1;
    static int ScreenRid()
    {
        try
        {
            if (ridPtr < 0)
            {
                ridPtr = 0;
                int b = System.Diagnostics.Process.GetCurrentProcess().MainModule.BaseAddress.ToInt32();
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
    bool EnableWheel = true, EnableItems = true, WheelForce;      // WheelForce (Wheel = 2): keep this wheel even when another wheel mod is loaded
    int WheelKey = 0x09;             // Tab
    int PadWheel = 0x0100;           // XInput mask: LB
    float WheelScale = 0.12f;        // game speed while the wheel is open
    float WheelHold = 0.25f;         // seconds the button is held before it opens (a shorter tap holsters)
    bool WheelBlur = true, WheelRing = false, WheelHidesMap = true;      // GTA 6: the world blurred behind the wheel (with VI HUD), no ring line
    int WheelFont = 4; float WheelText = 1.0f, WheelTextUp = 0.0f;

    // ------------------------------------------------------------------ state
    readonly Stopwatch sw = Stopwatch.StartNew();
    readonly Random rng = new Random();
    readonly string gameDir, logFile;
    double now, last; int frame, errs;
    float aspect = 16f / 9f;
    int txd = -1; bool texTried;
    int tDot, tRing, tBrk, tCross, tGlow, tVig, tHeart, tEye;
    // (1209 white HUD) texBad: the dictionary's pictures are the engine's blank (white) texture - plain shapes are drawn
    // instead; PlainHud (ini) forces that; TexCheck (ini) lets GET_TEXTURE_RESOLUTION judge a picture (see TexValidate)
    bool texBad, texFake, dotOk = true, PlainHud, TexCheck, resTrusted; int texNone = -1, texCalRes = -2, texRechecks; double texRecheckAt; string texWhy = "";

    float aimT, focusT, barsT, dolly, zoom = 1f, punch, timeScale = 1f;
    bool focus; float meter = 1f; double focusCooldown, focusAimLost = -1, emptyFlash = -99, showBarsUntil = -99;
    bool fkPrev, focusPadPress, toggleByPad;
    int lastClip = -1, lastWeapon = -1; double lastShot = -99, lastHealthDrop = -99; int lastHealth = -1;

    int aimCam, killCam; bool aimCamOn;
    // (r1202) a mission's scripted camera while he still has control ("gameplay cutscenes"): ours stand down
    bool otherCam, otherCamWas, dbWas; int otherCamH, testCam; double otherCamAt;
    bool ocJunkLogged;
    bool OtherCam()
    {
        int c = 0; try { c = CamHandle("GET_SCRIPT_DRAW_CAM"); } catch { return false; }
        if (c == 0 || c == aimCam || c == killCam) { otherCamH = 0; return false; }
        // (r1203) in a car GET_SCRIPT_DRAW_CAM gives a value that is no camera handle (bf9: -142459392); DOES_CAM_EXIST on it
        // read outside the camera pool every frame - the script hook's AccessViolation flood in cars. Handles are small.
        if (c < 0 || c > 0xFFFFF) { if (!ocJunkLogged) { ocJunkLogged = true; Log("GET_SCRIPT_DRAW_CAM gave " + c + " (no camera handle - in a car): no other script's camera"); } otherCamH = 0; return false; }
        try { if (c == CamHandle("GET_GAME_CAM") || c == CamHandle("GET_ROOT_CAM") || c == CamHandle("GET_GAME_CAM_CHILD") || !Function.Call<bool>("DOES_CAM_EXIST", c)) { otherCamH = 0; return false; } } catch { return false; }
        otherCamH = c; return true;
    }
    Vector3 viewPos, viewDir, viewRight, viewUp; float viewFov = 45f;
    Vector3 gamePos, gameDir2, gameRot; float gameFov = 45f; int camSrc; string stage = "";

    class Trk
    {
        public bool placed,noDeck; public int unsupported; public double lastProbe;
        public Ped ped; public int key; public double seen, hitTime = -99, fleeAt = -1, armedSeen = -99; public bool focusVital, dead, armed, hostile, incap, cop, mission, protectedHit;
        public float dist; public int zone; public Vector3 at;
    }
    readonly Dictionary<int, Trk> trk = new Dictionary<int, Trk>();
    readonly List<Trk> live = new List<Trk>(); readonly List<Trk> pending = new List<Trk>(); bool onPed, onPedPrev, smg, ducking; float ringT, bloom, moveT; int tRing2, tBrk2, tRing3, tRing4, tArcL, tArcR, tCross2, style, resW = 1920, resH = 1080; double onPedAt = -99;
    static readonly Bone[] AB = { Bone.Head, Bone.Spine3, Bone.Spine, Bone.Pelvis, Bone.LeftThigh, Bone.RightThigh, Bone.LeftCalf, Bone.RightCalf, Bone.LeftFoot, Bone.RightFoot, Bone.LeftUpperarm, Bone.RightUpperarm, Bone.LeftForearm, Bone.RightForearm };
    double nextScan; int myKey;

    const int Z_NONE = 0, Z_KILL = 1, Z_ARM = 2, Z_LEG = 3;
    int shotKey; int shotZone; double shotTime = -99; bool shotFocus;
    int aimZone; int aimKey;

    double hitMarkAt = -99; int hitMarkKind;        // 0 = hit (white), 1 = incapacitated (yellow), 2 = killed (red)

    bool kcOn; double kcEnd, lastKillCam = -99; Vector3 kcPos, kcDrift, kcLook; Ped kcVictim; bool kcSetInv;

    bool test, dbg, testGod, testAim; int testLines; float backOk;

    // weapon wheel: eight slots, clockwise from the top
    static readonly WeaponSlot[] WSlot = { WeaponSlot.Handgun, WeaponSlot.SMG, WeaponSlot.Rifle, WeaponSlot.Sniper, WeaponSlot.Heavy, WeaponSlot.Thrown, WeaponSlot.Melee, WeaponSlot.Shotgun };
    static readonly string[] WCat = { "SIDEARM", "SMG", "RIFLE", "SNIPER", "HEAVY", "THROWN", "MELEE", "SHOTGUN" };
    // the word under the name: what kind of gun it is (not only the wheel slot it sits in: the M249 is a rifle-slot machine gun)
    static string WKind(int t, int slot)
    {
        switch (t)
        {
            case 0: case 1: case 2: case 3: case 24: return "MELEE";
            case 7: case 9: case 27: case 29: return "SIDEARM";
            case 10: case 11: case 22: case 26: case 30: case 31: return "SHOTGUN";
            case 12: case 13: case 32: case 33: return "SMG";
            case 14: case 15: return "RIFLE";
            case 34: return "MACHINE GUN";
            case 16: case 17: case 35: return "SNIPER";
            case 18: case 21: return "HEAVY";
            case 4: case 5: case 28: case 36: return "THROWN";
        }
        return WCat[slot];
    }
    // (1207, Nexus bug 1187792: TLAD's sawn-off showed no reticle and never got the aim camera) ScriptHookDotNet's own
    // Weapon.Slot is IV's table: an episode weapon can come back as Unarmed / Melee there, which made style and kind 0 -
    // no reticle, no aim camera, no Focus (the shot then went wherever the game's own aim pointed). Classify by the weapon
    // type number first (7..44 are guns, 21..44 the episode ones; 41 is TBoGT's parachute, never a gun) and keep the
    // API's slot only for an id this table does not know.
    static WeaponSlot WSlotOf(int t, WeaponSlot api)
    {
        switch (t)
        {
            case 0: case 1: case 2: case 3: case 24: return WeaponSlot.Melee;
            case 4: case 5: case 28: case 36: return WeaponSlot.Thrown;
            case 7: case 9: case 27: case 29: return WeaponSlot.Handgun;
            case 10: case 11: case 22: case 26: case 30: case 31: return WeaponSlot.Shotgun;
            case 12: case 13: case 32: case 33: return WeaponSlot.SMG;
            case 14: case 15: case 34: return WeaponSlot.Rifle;
            case 16: case 17: case 35: return WeaponSlot.Sniper;
            case 18: case 21: return WeaponSlot.Heavy;
            case 41: return WeaponSlot.Unarmed;      // a parachute never drives gun aim, even with a mismatched API slot
        }
        if (api == WeaponSlot.Unarmed && t >= 21 && t <= 44) return WeaponSlot.Rifle;      // an episode gun the table does not list: still a gun (IV's own 7..20 keep the API's slot)
        return api;
    }
    static readonly float[] WX = { 0f, 0.213f, 0.2685f, 0.213f, 0f, -0.213f, -0.2685f, -0.213f };      // slot centres, fractions of the screen height
    static readonly float[] WY = { -0.252f, -0.157f, 0f, 0.157f, 0.252f, 0.157f, 0f, -0.157f };
    readonly int[] wType = new int[8], wClip = new int[8], wAmmo = new int[8], wTex = new int[8];
    bool wheelOn, wkPrev, wheelCamOff, testWheel, fontPage; double wkDownAt = -1; float wheelT, wvx, wvy; int wheelSel = -1, wheelCur = -1, lastGunType = -1, tGrad, tCircle;
    XPad pad; bool padOk; int swapMode = 2; bool mcam; bool swapHold, swapLeft; double swapAt; Vector3 holdPos, holdDir, holdRot; float holdFov; double nextDbgLog; readonly List<Ped> testPeds = new List<Ped>();

    // ------------------------------------------------------------------ input (keyboard key state + pad, read directly)
    // (further down)

    // the ITEMS tab: what Niko carries besides guns
    const int IT_ARMOUR = 0, IT_MED = 1, IT_HAT = 2, IT_GLASSES = 3, IT_TORCH = 4, IT_GLOVES = 5, IT_SNACK = 6, IT_DRINK = 7;
    static readonly int[] ISlot = { IT_ARMOUR, IT_MED, IT_HAT, IT_SNACK, IT_TORCH, IT_DRINK, IT_GLASSES, IT_GLOVES };      // per wheel slot, clockwise from the top
    static readonly string[] IName = { "BODY ARMOUR", "MED KIT", "HEADWEAR", "EYEWEAR", "FLASHLIGHT", "GLOVES", "SNACK", "ENERGY DRINK" };
    static readonly string[] ICat = { "PROTECTION", "HEALTH", "CLOTHING", "CLOTHING", "EQUIPMENT", "CLOTHING", "FOOD", "DRINK" };
    // food (GTA 6 bundle): carried snacks / drinks, eaten from the wheel; bought the game's way, restocked by a safehouse save
    int snacks = 1, drinks = 1, FoodMax = 3; float foodHeal, healFrac; double drinkUntil = -99, buyWatchUntil = -99; int buyMoney = -1, buyHealth = -1, buyPaid, hpLow = -1, hpPrevTick = -1; double hpLowAt; bool Food = true;
    readonly int[] iTex = new int[8]; int glovesWanted = -1; bool glovesApplied;
    int wheelTab, armourKits = 2, medKits = 2, hatIdx = -1, glassIdx = -1; bool torchOn, tabPrev, q1Prev, q2Prev, savePrev, saveInit; double nextSaveCheck;
    int ItemMax = 2;                 // kits carried at most (restocked by saving at a safehouse)
    int TabKey = 0x51;               // Q: WEAPONS <-> ITEMS while the wheel is open
    int PadTab = 0x0200;             // RB
    float TorchRange = 10f, TorchPower = 10f;
    double focusOnAt = -99; float aimBaseFov; bool camLog, ShotKick; double focusToggleAt = -99; Vehicle testCar; Bone steerBone = Bone.Head; Ped steerPed; float steerSx = 1f, steerSy = 1f, steerEx, steerEy; double steerCheck;
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [StructLayout(LayoutKind.Sequential)] struct XPad { public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [StructLayout(LayoutKind.Sequential)] struct XState { public uint packet; public XPad pad; }
    [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetState(uint index, out XState st);
    // the first connected controller in any XInput slot. Only slot 0 was read: a pad that Windows, Steam Input or DS4Windows
    // put in slot 2-4 gave no aim (no reticle), no Focus and no wheel (Nexus, Roforme: "the gun reticle sometimes does not
    // appear"). An empty slot is slow to ask, so the others are scanned every 2 s.
    int padSlot = -1; double padScanAt;
    bool PadRead(out XState st)
    {
        st = new XState();
        if (padSlot >= 0) { if (XInputGetState((uint)padSlot, out st) == 0) return true; Log("controller in XInput slot " + padSlot + " gone"); padSlot = -1; }
        if (now < padScanAt) return false;
        padScanAt = now + 2.0;
        for (uint i = 0; i < 4; i++) if (XInputGetState(i, out st) == 0) { padSlot = (int)i; Log("controller in XInput slot " + i); return true; }
        return false;
    }
    [DllImport("kernel32.dll")] static extern IntPtr GetProcAddress(IntPtr m, string n);
    [DllImport("GunplayMirror.asi", CallingConvention = CallingConvention.Cdecl)] static extern int GM_Set(int on, int ped, int flags, float px, float py, float pz);
    bool mirBroken, mirLeft, mirWas, wasOnFoot = true, hudOff, hudOffWas, phoneUp; int mirMode = 1, mirDbg, mirState; float camSide, retUp, DriveByUp = 0.0403f; double nextHudCheck;      // mirMode: 0 off, 1 with the left-shoulder camera, 2 always (tests)
    [DllImport("kernel32.dll")] static extern bool VirtualProtect(IntPtr a, UIntPtr size, uint prot, out uint old);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate uint XGetFn(uint idx, IntPtr state);
    static XGetFn fakeFn; static readonly List<IntPtr> fakeAt = new List<IntPtr>(); static readonly List<byte[]> fakeOld = new List<byte[]>();
    static ushort fkButtons; static byte fkLt, fkRt; static short fkRx, fkRy, fkLy; static int fkPacket; double padTapEnd = -1, rtTapEnd = -1; ushort padTapMask;
    static uint FakePad(uint idx, IntPtr st)
    {
        if (idx != 0) return 1167;          // not connected
        Marshal.WriteInt32(st, 0, ++fkPacket); Marshal.WriteInt16(st, 4, (short)fkButtons); Marshal.WriteByte(st, 6, fkLt); Marshal.WriteByte(st, 7, fkRt);
        Marshal.WriteInt16(st, 8, 0); Marshal.WriteInt16(st, 10, fkLy); Marshal.WriteInt16(st, 12, fkRx); Marshal.WriteInt16(st, 14, fkRy);
        return 0;
    }
    void FakePadOn()            // the function's first bytes become a jump to FakePad; FakePadOff puts them back
    {
        if (fakeAt.Count > 0) return;
        fakeFn = FakePad; int target = Marshal.GetFunctionPointerForDelegate(fakeFn).ToInt32();
        foreach (ProcessModule pm in Process.GetCurrentProcess().Modules)
        {
            if (!pm.ModuleName.ToLower().StartsWith("xinput")) continue;
            IntPtr fn = GetProcAddress(pm.BaseAddress, "XInputGetState");
            if (fn == IntPtr.Zero || fakeAt.Contains(fn)) continue;
            byte[] old = new byte[5]; Marshal.Copy(fn, old, 0, 5);
            uint prot; VirtualProtect(fn, (UIntPtr)5u, 0x40, out prot);
            Marshal.WriteByte(fn, 0, 0xE9); Marshal.WriteInt32(fn, 1, target - (fn.ToInt32() + 5));
            VirtualProtect(fn, (UIntPtr)5u, prot, out prot);
            fakeAt.Add(fn); fakeOld.Add(old); Log("test controller in " + pm.ModuleName);
        }
        if (fakeAt.Count == 0) Log("test controller: no xinput module loaded");
    }
    void FakePadOff()
    {
        for (int i = fakeAt.Count - 1; i >= 0; i--)
        {
            uint prot; VirtualProtect(fakeAt[i], (UIntPtr)5u, 0x40, out prot); Marshal.Copy(fakeOld[i], 0, fakeAt[i], 5); VirtualProtect(fakeAt[i], (UIntPtr)5u, prot, out prot);
        }
        if (fakeAt.Count > 0) Log("test controller off"); fakeAt.Clear(); fakeOld.Clear();
    }
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id; bool padBroken;

    public Gunplay()
    {
        gameDir = AppDomain.CurrentDomain.BaseDirectory;
        logFile = Path.Combine(gameDir, "scripts\\Gunplay.log");
        try { if (File.Exists(logFile)) File.Delete(logFile); } catch { }
        LoadIni(); try { iniStamp = File.GetLastWriteTimeUtc(Path.Combine(gameDir, "scripts\\Gunplay.ini")); } catch { }      // (live ini)
        LoadState();
        test = File.Exists(Path.Combine(gameDir, "gunplay_test.txt"));
        Interval = 0;
        Tick += new EventHandler(OnTick);
        Log("started" + (test ? " (test file present)" : ""));
        bodyFocusAt = Environment.TickCount;      // (2026-12-01) older boosts are not ours (see BodyFocus)
        PublishFocusBar();
    }

    void Log(string s) { try { File.AppendAllText(logFile, DateTime.Now.ToString("HH:mm:ss.fff ") + s + "\r\n"); } catch { } }
    int trace;          // test: log every stage of the next <trace> frames
    void St(string s) { stage = s; if (trace > 0) Log("  @" + frame + " " + s); }
    int fgFrame = -1; bool fgVal;
    bool Fg() { if (fgFrame != frame) { fgFrame = frame; fgVal = false; try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); fgVal = pid == myPid; } catch { } } return fgVal; }
    bool KeyHeld(int vk) { return vk != 0 && Fg() && (GetAsyncKeyState(vk) & 0x8000) != 0; }

    static string F(float v) { return v.ToString("0.###", CultureInfo.InvariantCulture); }

    void LoadIni()
    {
        string p = Path.Combine(gameDir, "scripts\\Gunplay.ini");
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
                    case "camera": EnableCamera = b; break;
                    case "footcam": FootCam = b; break;      /* (footcam) GTA 6's on-foot camera */
                    case "reticle": EnableReticle = b; break;
                    case "bars": EnableBars = b; break;
                    case "focus": EnableFocus = b; break;
                    case "vitals": EnableVitals = b; break;
                    case "killcam": EnableKillCam = b; break;
                    case "vitalshots": VitalShots = b; break;
                    case "missionvitals": MissionVitals = b; break;
                    case "enemylight": EnemyLight = b; break;
                    case "hitmarkers": HitMarkers = b; break;
                    case "shotkick": ShotKick = b; break;
                    case "recoil": RecOn = b; break;
                    case "recup0": if (hasF) RecUp[0] = f; break; case "recup1": if (hasF) RecUp[1] = f; break; case "recup2": if (hasF) RecUp[2] = f; break; case "recup3": if (hasF) RecUp[3] = f; break;
                    case "recside0": if (hasF) RecSide[0] = f; break; case "recside1": if (hasF) RecSide[1] = f; break; case "recside2": if (hasF) RecSide[2] = f; break; case "recside3": if (hasF) RecSide[3] = f; break;
                    case "reccam0": if (hasF) RecCam[0] = f; break; case "reccam1": if (hasF) RecCam[1] = f; break; case "reccam2": if (hasF) RecCam[2] = f; break; case "reccam3": if (hasF) RecCam[3] = f; break;
                    case "recrec0": if (hasF) RecRecover[0] = f; break; case "recrec1": if (hasF) RecRecover[1] = f; break; case "recrec2": if (hasF) RecRecover[2] = f; break; case "recrec3": if (hasF) RecRecover[3] = f; break;
                    case "recads": if (hasF) RecAds = Math.Max(0f, Math.Min(0.95f, f)); break;
                    case "recfirst": if (hasF) RecFirst = Math.Max(1f, f); break;
                    case "keepbehind": if (hasF) KeepBehind = f; break;
                    case "aimdolly": if (hasF) AimDolly = f; break; case "rifledolly": if (hasF) RifleDolly = f; break; case "idledot": IdleDot = b; break; case "drivebyup": if (hasF) DriveByUp = f; break; case "shouldermirror": mirMode = b ? 1 : 0; break; case "lockon": LockOn = b; break;
                    case "focusdolly": if (hasF) FocusDolly = f; break;
                    case "aimfov": if (hasF) AimFov = f; break;
                    case "focusfov": if (hasF) FocusFov = f; break;
                    case "focusspeed": if (hasF) FocusScale = f; break;
                    case "focusseconds": if (hasF) FocusSeconds = f; break;
                    case "focusshotcost": if (hasF) FocusShotCost = f; break;
                    case "focusrefillseconds": if (hasF) FocusRefillSeconds = f; break;
                    case "focusskill": FocusSkill = b; break;
                    case "focusskillgain": if (hasF) FocusSkillGain = Math.Max(0f, Math.Min(1f, f)); break;
                    case "focuskey": if (hasI) FocusKey = iv; break;
                    case "focuskey2": if (hasI) FocusKey2 = iv; break;
                    case "padfocus": if (hasI) PadFocus = iv; break;
                    case "killcamchance": if (hasF) KillCamChance = f; break;
                    case "killcamcooldown": if (hasF) KillCamCooldown = f; break;
                    case "killcamseconds": if (hasF) KillCamSeconds = f; break;
                    case "killcamspeed": if (hasF) KillCamScale = f; break;
                    case "reticlescale": if (hasF) ReticleScale = f; break;
                    case "simpledot": SimpleDot = b; break;
                    case "dotsize": if (hasF) DotSize = f; break;
                    case "dotalpha": if (hasF) DotAlpha = Math.Max(0f, Math.Min(1f, f)); break;
                    case "nearray": NearRay = b; break;      /* 0 = every person around is asked for his place in every frame, as up to 1.4 */
                    case "reticleonaim": ReticleOnAim = b; break;      /* (1209 B10) the reticle where the shots go; 0 = always the screen centre */
                    case "plainhud": PlainHud = b; break;      /* (1209) plain shapes instead of the HUD pictures */
                    case "texcheck": TexCheck = b; break;      /* (1209) GET_TEXTURE_RESOLUTION judges the pictures */
                    case "wheel": EnableWheel = b || v == "2"; WheelForce = v == "2"; break;
                    case "items": EnableItems = b; break;
                    case "wheelkey": if (hasI) WheelKey = iv; break;
                    case "padwheel": if (hasI) PadWheel = iv; break;
                    case "wheelspeed": if (hasF) WheelScale = f; break;
                    case "wheelhold": if (hasF) WheelHold = f; break;
                    case "wheelblur": WheelBlur = b; break;
                    case "wheelring": WheelRing = b; break;
                    case "wheelhidesminimap": WheelHidesMap = b; break;      /* (1.2) the minimap goes while the wheel is open */
                    case "food": Food = b; break;
                    case "foodmax": if (hasI) FoodMax = iv; break;
                    case "itemmax": if (hasI) ItemMax = iv; break;
                    case "tabkey": if (hasI) TabKey = iv; break;
                    case "padtab": if (hasI) PadTab = iv; break;
                    case "torchrange": if (hasF) TorchRange = f; break;
                    case "torchpower": if (hasF) TorchPower = f; break;
                }
            }
        }
        catch (Exception ex) { Log("ini: " + ex.Message); }
    }

    // ------------------------------------------------------------------ small maths
    static float Ease(float cur, float target, float rate, float dt) { return cur + (target - cur) * (1f - (float)Math.Exp(-rate * dt)); }
    static float Clamp01(float v) { return v < 0f ? 0f : (v > 1f ? 1f : v); }
    static float Smooth(float a, float b, float v) { float t = Clamp01((v - a) / (b - a)); return t * t * (3f - 2f * t); }
    static Vector3 V(float x, float y, float z) { return new Vector3(x, y, z); }
    static float Dot(Vector3 a, Vector3 b) { return a.X * b.X + a.Y * b.Y + a.Z * b.Z; }
    static float Len(Vector3 a) { return (float)Math.Sqrt(a.X * a.X + a.Y * a.Y + a.Z * a.Z); }
    static Vector3 Sub(Vector3 a, Vector3 b) { return new Vector3(a.X - b.X, a.Y - b.Y, a.Z - b.Z); }
    // (1209b, w1627) a tracked ped the game had just removed threw an access violation out of GET_CHAR_COORDINATES; under .NET 4
    // that passes through a plain catch and SHDN stopped Gunplay's tick. Read it here, guarded, and drop that ped.
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions, System.Security.SecurityCritical]
    static bool PedPos(Trk t, out Vector3 p) { p = Vector3.Zero; try { if (t.ped == null || !t.ped.Exists()) return false; p = t.ped.Position; return true; } catch { t.dead = true; return false; } }
    static Vector3 Add(Vector3 a, Vector3 b, float k) { return new Vector3(a.X + b.X * k, a.Y + b.Y * k, a.Z + b.Z * k); }
    static Vector3 Cross(Vector3 a, Vector3 b) { return new Vector3(a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X); }
    static Vector3 Norm(Vector3 a) { float l = Len(a); return l < 1e-6f ? new Vector3(0f, 0f, 0f) : new Vector3(a.X / l, a.Y / l, a.Z / l); }

    void SetView(Vector3 pos, Vector3 dir, float fov)
    {
        viewPos = pos; viewDir = dir; viewFov = fov;
        Vector3 r = Norm(new Vector3(dir.Y, -dir.X, 0f));
        if (Len(r) < 0.5f) r = new Vector3(1f, 0f, 0f);
        viewRight = r; viewUp = Cross(r, dir);
    }

    // world point -> screen fractions; size1m = how tall one metre is at that depth (fraction of the screen height)
    bool Project(Vector3 p, out float sx, out float sy, out float size1m)
    {
        Vector3 d = Sub(p, viewPos); float depth = Dot(d, viewDir);
        sx = sy = size1m = 0f;
        if (depth < 0.35f) return false;
        float th = (float)Math.Tan(viewFov * Math.PI / 360.0);
        sx = 0.5f + 0.5f * Dot(d, viewRight) / (depth * th * aspect);
        sy = 0.5f - 0.5f * Dot(d, viewUp) / (depth * th);
        size1m = 0.5f / (depth * th);
        return sx > -0.05f && sx < 1.05f && sy > -0.05f && sy < 1.05f;
    }

    // ------------------------------------------------------------------ drawing
    double texRetryAt;
    bool hudFreed;
    bool PhoneOut() { try { object o = AppDomain.CurrentDomain.GetData("iFruit.Own"); return o is bool && (bool)o; } catch { return false; } }
    void ReleaseHud()
    {
        // tDot stays: with every handle of the "gunplay" dictionary released the game dropped the dictionary under our id,
        // and launching its phone book closed the game (n95-n102); one held handle keeps it loaded
        int[] all = { tRing, tBrk, tCross, tGlow, tVig, tHeart, tEye, tGrad, tCircle, tRing2, tBrk2, tRing3, tRing4, tArcL, tArcR, tCross2 };
        foreach (int t in all) if (t > 0) { try { Function.Call("RELEASE_TEXTURE", t); } catch { } }
        tRing = tBrk = tCross = tGlow = tVig = tHeart = tEye = tGrad = tCircle = tRing2 = tBrk2 = tRing3 = tRing4 = tArcL = tArcR = tCross2 = 0;
        if (texNone > 0) { try { Function.Call("RELEASE_TEXTURE", texNone); } catch { } } texNone = -1;      // (1209) the blank-picture probe too; asked again when the phone is away
        hudFreed = true; hudRetry = false;
    }
    bool Textures()
    {
        if (PhoneOut()) return false;      // (released at the start of the tick, never mid-frame: n95-n100 crash)
        if ((hudFreed || (hudRetry && Environment.TickCount - hudRetryAt >= 0)) && txd > 0 && tDot > 0)
        {
            bool first = hudFreed; hudFreed = false; hudRetry = false; texMissing = 0;
            try { tRing = TexM(tRing, "gp_ring"); tBrk = TexM(tBrk, "gp_brk"); tCross = TexM(tCross, "gp_cross"); tGlow = TexM(tGlow, "gp_glow"); tVig = TexM(tVig, "gp_vig"); tHeart = TexM(tHeart, "gp_heart"); tEye = TexM(tEye, "gp_eye");
                  tGrad = TexM(tGrad, "gp_grad"); tCircle = TexM(tCircle, "gp_circle"); tRing2 = TexM(tRing2, "gp_ring2"); tBrk2 = TexM(tBrk2, "gp_brk2"); tRing3 = TexM(tRing3, "gp_ring3"); tRing4 = TexM(tRing4, "gp_ring4"); tArcL = TexM(tArcL, "gp_arcl"); tArcR = TexM(tArcR, "gp_arcr"); tCross2 = TexM(tCross2, "gp_cross2");
                  if (first || texMissing == 0) Log("phone away: HUD textures back " + tRing + " " + tVig + " " + tCross2 + (texMissing > 0 ? " (" + texMissing + " missing - asked again every 0.5 s)" : ""));
                  TexValidate("phone away");      /* (1209) a picture handed back blank is dropped, not drawn white */
                  if (texMissing > 0) { hudRetry = true; hudRetryAt = Environment.TickCount + 500; } } catch (Exception ex) { Log("textures back: " + ex.Message); }
        }
        if (texTried && txd > 0 && tDot > 0)
        {
            // (1209) blank pictures: asked again every 5 s (every 25 s the dictionary itself), plain shapes meanwhile
            if (texBad && now >= texRecheckAt) { texRecheckAt = now + 5.0; TexAgain(); }
            return true;
        }
        if (texTried && now < texRetryAt) return false;      // not there (yet): try again every 2 s instead of giving up for good
        texTried = true; texRetryAt = now + 2.0;
        try
        {
            if (txd <= 0) txd = Function.Call<int>("LOAD_TXD", "gunplay");      // once per world (a retry only asks again for the pictures)
            tDot = Tex("gp_dot"); tRing = Tex("gp_ring"); tBrk = Tex("gp_brk"); tCross = Tex("gp_cross");
            tGlow = Tex("gp_glow"); tVig = Tex("gp_vig"); tHeart = Tex("gp_heart"); tEye = Tex("gp_eye");
            tGrad = Tex("gp_grad"); tCircle = Tex("gp_circle"); tRing2 = Tex("gp_ring2"); tBrk2 = Tex("gp_brk2"); tRing3 = Tex("gp_ring3"); tRing4 = Tex("gp_ring4"); tArcL = Tex("gp_arcl"); tArcR = Tex("gp_arcr"); tCross2 = Tex("gp_cross2");
            Log("LOAD_TXD gunplay = " + txd + " textures " + tDot + " " + tRing + " " + tBrk + " " + tCross + " " + tGlow + " " + tVig + " " + tHeart + " " + tEye);
            if (txd > 0 && tDot > 0) TexValidate("loaded");
        }
        catch (Exception ex) { Log("textures: " + ex.Message); }
        bool good = txd > 0 && tDot > 0;
        if (!good && ++texFails == 3 && !texWarned)
        {
            // Nexus report (1.2): "none of the textures show up in-game" - say so on screen once instead of a silent HUD
            texWarned = true;
            Log("gunplay.wtd did not load (3 tries): FusionFix's update folder is not being read, or every texture slot is taken" + TexSetup());
            try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", TexAdvice(), 12000, 1); } catch { }
        }
        if (good && texFails > 0) { Log("textures loaded after " + texFails + " failed tries"); texFails = 0; }
        return good;
    }
    int texFails; bool texWarned;
    int Tex(string n) { return Function.Call<int>("GET_TEXTURE", txd, n); }
    int texMissing, hudRetryAt; bool hudRetry;
    // (2026-11-26) only a handle not held yet is asked for: a held one stays (asking again would hold it twice)
    int TexM(int have, string n) { if (have > 0) return have; int t = Tex(n); if (t <= 0) texMissing++; return t; }

    // (1209, Nexus P15 / P7 / B5: "my entire HUD is white - the crosshair, the weapon wheel, everything", "crosshairs a
    // white dot", Fusion Fix + RTX Remix setups; not reproduced on this PC - the reasoning, not a capture) GET_TEXTURE does
    // not give 0 for a picture the dictionary does not have: it hands back a handle that DRAW_SPRITE paints as a solid white
    // quad (the wheel's note below says so for one missing name). Where update\pc\textures\gunplay.wtd is not served (Fusion
    // Fix's update folder not read on that setup), LOAD_TXD still gives a slot and every handle is non-zero, so the old check
    // (tDot > 0) passed and the whole HUD would draw white. A picture now counts only if
    //   - it is not the handle a made-up name gets (handles are shared per texture - note n32 - so the blank one should be
    //     the same for every missing name), nor shared by 3+ of our names (all blank alike), and
    //   - with TexCheck = 1 (off by default: asking the size of a BLANK picture was never tried in a test run and could read
    //     through nothing), GET_TEXTURE_RESOLUTION gives it a real size - trusted only once the game's own hud_target
    //     (pc\textures\hud.wtd, 32 px) reads right through it, so a native that reads nothing can never blank the HUD.
    // Otherwise it is released and left at 0 (never drawn). No dot, or half the pictures blank = texBad: plain shapes
    // (rects) stand in, one line on screen says what to check, and the pictures are asked for again every 5 s.
    static readonly string[] HudNames = { "gp_dot", "gp_ring", "gp_brk", "gp_cross", "gp_glow", "gp_vig", "gp_heart", "gp_eye", "gp_grad", "gp_circle", "gp_ring2", "gp_brk2", "gp_ring3", "gp_ring4", "gp_arcl", "gp_arcr", "gp_cross2" };
    int[] HudTex() { return new int[] { tDot, tRing, tBrk, tCross, tGlow, tVig, tHeart, tEye, tGrad, tCircle, tRing2, tBrk2, tRing3, tRing4, tArcL, tArcR, tCross2 }; }
    void SetHudTex(int[] h) { tDot = h[0]; tRing = h[1]; tBrk = h[2]; tCross = h[3]; tGlow = h[4]; tVig = h[5]; tHeart = h[6]; tEye = h[7]; tGrad = h[8]; tCircle = h[9]; tRing2 = h[10]; tBrk2 = h[11]; tRing3 = h[12]; tRing4 = h[13]; tArcL = h[14]; tArcR = h[15]; tCross2 = h[16]; }
    bool Pics() { return !texBad && !PlainHud; }      // pictures may be drawn (else plain shapes)
    // the width the engine reports for a texture: >= 0 read (0 = none), -1 the native failed. Read as float first (its
    // documented form), as int if that is no size (the signature is not certain for this build)
    int TexRes(int h)
    {
        if (h <= 0) return -1;
        try
        {
            Pointer pw = typeof(float), ph = typeof(float); Function.Call("GET_TEXTURE_RESOLUTION", h, pw, ph); float w = (float)pw;
            if (w >= 1f && w <= 16384f) return (int)w;
            Pointer iw = typeof(int), ih = typeof(int); Function.Call("GET_TEXTURE_RESOLUTION", h, iw, ih); int wi = (int)iw;
            return wi >= 1 && wi <= 16384 ? wi : 0;
        }
        catch { return -1; }
    }
    // once per world: does GET_TEXTURE_RESOLUTION read a picture we know? (the game's own hud_target is 32 px)
    void TexCalibrate()
    {
        if (texCalRes != -2) return; texCalRes = -1;
        try
        {
            int ht = Function.Call<int>("LOAD_TXD", "hud"); int t = ht > 0 ? Function.Call<int>("GET_TEXTURE", ht, "hud_target") : 0;
            if (t > 0) { texCalRes = TexRes(t); if (t == texNone) texCalRes = 0; try { Function.Call("RELEASE_TEXTURE", t); } catch { } }
            Log("texture check: the game's hud_target reads " + texCalRes + " px wide (" + (texCalRes >= 8 ? "the size check is trusted" : "the size check is not used") + ")");
        }
        catch (Exception ex) { Log("texture check: " + ex.Message); }
    }
    // a picture held now: is it real? (h is released by the caller if not)
    bool TexReal(int h, int[] all)
    {
        if (h <= 0 || texFake) return false;
        if (texNone > 0 && h == texNone) return false;
        int same = 0; if (all != null) foreach (int o in all) if (o == h) same++;
        if (same >= 3) return false;
        if (resTrusted) { int w = TexRes(h); if (w >= 0 && w < 8) return false; }
        return true;
    }
    void TexValidate(string when)
    {
        try
        {
            if (texNone <= 0) texNone = Tex("gp__no_such_picture");      // held for good: a blank picture's handle to compare with
            if (TexCheck) TexCalibrate(); resTrusted = TexCheck && texCalRes >= 8;      // (off by default: the size of a blank picture was never asked in a test run)
            int[] h = HudTex(), orig = HudTex(); int bad = 0; string badN = "";
            for (int i = 0; i < h.Length; i++)
            {
                if (TexReal(h[i], orig)) continue;
                bad++; if (badN.Length < 120) badN += " " + HudNames[i];
                if (i == 0) continue;      // the dot stays held (one held handle keeps the dictionary loaded for the phone)
                if (h[i] > 0) { try { Function.Call("RELEASE_TEXTURE", h[i]); } catch { } } h[i] = 0;
            }
            dotOk = TexReal(orig[0], orig); SetHudTex(h);
            bool was = texBad; texBad = !dotOk || bad * 2 >= h.Length;
            string res = ""; if (resTrusted && dotOk && tDot > 0) res = ", gp_dot reads " + TexRes(tDot) + " px";
            if (bad > 0 || was != texBad || when == "loaded") Log("textures (" + when + "): " + (h.Length - bad) + "/" + h.Length + " pictures real" + (bad > 0 ? " - blank:" + badN : "") + " (blank handle " + texNone + res + ")" + (texBad ? " -> plain shapes" + TexSetup() : was ? " -> pictures back" : ""));
            if (texBad && !texWarned) { texWarned = true; try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", TexAdvice(), 12000, 1); } catch { } }
        }
        catch (Exception ex) { Log("texture check: " + ex.Message); }
    }
    // texBad: the pictures again (every 5 s), the dictionary too every fifth time
    void TexAgain()
    {
        try
        {
            texRechecks++;
            if (texRechecks % 5 == 0) { int t2 = Function.Call<int>("LOAD_TXD", "gunplay"); if (t2 > 0 && t2 != txd) { Log("textures: LOAD_TXD gave a new slot " + t2 + " (was " + txd + ")"); txd = t2; } }
            int d2 = Tex("gp_dot"); if (d2 > 0 && d2 != tDot) { try { Function.Call("RELEASE_TEXTURE", tDot); } catch { } tDot = d2; } else if (d2 > 0) { try { Function.Call("RELEASE_TEXTURE", d2); } catch { } }
            int[] h = HudTex(); for (int i = 1; i < h.Length; i++) if (h[i] <= 0) h[i] = Tex(HudNames[i]); SetHudTex(h);
            TexValidate("again " + texRechecks);
        }
        catch (Exception ex) { Log("textures again: " + ex.Message); }
    }
    // what the log says about this setup: the file where Fusion Fix serves it from, and whether Fusion Fix is loaded
    string texSetup;
    string TexSetup()
    {
        if (texSetup != null) return texSetup;
        bool file = false; try { file = File.Exists(Path.Combine(gameDir, "update\\pc\\textures\\gunplay.wtd")); } catch { }
        string ff = null; try { foreach (ProcessModule pm in Process.GetCurrentProcess().Modules) if (pm.ModuleName.ToLowerInvariant().Contains("fusionfix")) { ff = pm.ModuleName; break; } } catch { }
        texWhy = !file ? "nofile" : ff == null ? "noff" : "notread";
        texSetup = " | update\\pc\\textures\\gunplay.wtd " + (file ? "is there" : "is MISSING") + ", Fusion Fix " + (ff != null ? "loaded (" + ff + ")" : "not found among the loaded modules");
        return texSetup;
    }
    // one line on screen, short enough for the game's subtitle, saying what to check
    string TexAdvice()
    {
        TexSetup();
        if (texWhy == "nofile") return "Gunplay: update\\pc\\textures\\gunplay.wtd is missing - install it next to GTAIV.exe. Plain shapes meanwhile.";
        if (texWhy == "noff") return "Gunplay: its HUD pictures did not load and Fusion Fix was not found (it reads the update folder). Plain shapes meanwhile.";
        return "Gunplay: update\\pc\\textures\\gunplay.wtd is there but Fusion Fix did not load it (white HUD) - update Fusion Fix. Plain shapes meanwhile.";
    }
    // a picture for the wheel / an icon: 0 when the pictures are off, not loaded, or this one is blank
    int TexChecked(string n)
    {
        if (!Pics() || txd <= 0 || n == null) return 0;
        int h = 0; try { h = Tex(n); } catch { return 0; }
        if (h > 0 && !TexReal(h, null)) { try { Function.Call("RELEASE_TEXTURE", h); } catch { } return 0; }
        return h;
    }
    // the reticle's dot: the picture, or (no pictures) a small square of the same size
    void DotAt(float cx, float cy, float h, int r, int g, int b, int a)
    {
        if (a <= 0) return;
        if (Pics() && tDot > 0) { Spr(tDot, cx, cy, h, r, g, b, a); return; }
        float s = h * 0.5f; Rect(cx - s / (2f * aspect), cy - s / 2f, s / aspect, s, r, g, b, a);
    }

    // the ped's address in memory (the shoulder mirror and the per-ped bookkeeping). Priler's ScriptHookDotNet 1.7.1.9 has a
    // public Ped.MemoryAddress; the public 1.7.1.8 keeps the same property internal, so a plain "p.MemoryAddress" did not
    // build there at all (Nexus: "'GTA.Ped' does not contain a definition for 'MemoryAddress'"). Read through reflection
    // it works on both.
    static System.Reflection.PropertyInfo pedAddrProp; static bool pedAddrTried;
    delegate int PedInt(Ped p); PedInt pedAddrFn;      // (25 Dec) the same property without reflection: asked twice a frame and for everybody around
    int PedAddr(Ped p)
    {
        if (p == null) return 0;
        if (!pedAddrTried)
        {
            pedAddrTried = true;
            try { pedAddrProp = typeof(Ped).GetProperty("MemoryAddress", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic); } catch (Exception ex) { Log("ped address: " + ex.Message); }
            Log("ped address: " + (pedAddrProp == null ? "not available (shoulder mirror off)" : pedAddrProp.GetGetMethod() != null ? "public" : "internal, read through reflection"));
        }
        if (pedAddrProp == null) return 0;
        if (pedAddrFn == null) try { pedAddrFn = (PedInt)Delegate.CreateDelegate(typeof(PedInt), pedAddrProp.GetGetMethod(true)); } catch { pedAddrProp = null; return 0; }
        try { return pedAddrFn(p); } catch { return 0; }
    }

    // another weapon wheel mod on the same buttons (Nexus: Simple Weapon and Radio Wheel = IV_Weapon_Wheel.asi, Tab / LB):
    // both wheels opened at once and fought over the pick, so neither took the weapon. Gunplay's wheel steps aside and says
    // so once; Wheel = 2 in Gunplay.ini keeps it anyway.
    bool otherWheelChecked;
    // (live ini, 2026-12-03) the in-game options menu (or a hand edit) changed Gunplay.ini: hand everything back, read it again
    DateTime iniStamp; int iniCheckTick;
    void CheckIniChange()
    {
        try
        {
            string p = Path.Combine(gameDir, "scripts\\Gunplay.ini"); if (Disk.Same(p, iniStamp) || !File.Exists(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == iniStamp) return;
            try { File.ReadAllLines(p); } catch { return; }      // still being written: next check
            iniStamp = st;
            try { Release(); } catch { }
            LoadIni(); otherWheelChecked = false;
            Log("Gunplay.ini changed: settings read again (camera " + EnableCamera + ", walking camera " + FootCam + ", reticle " + EnableReticle + ", Focus " + EnableFocus + ", kill cam " + EnableKillCam + ", wheel " + EnableWheel + ", bars " + EnableBars + ")");
        }
        catch (Exception ex) { Log("ini reload: " + ex.Message); }
    }
    [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] static extern IntPtr GetModuleHandleA(string name);
    void CheckOtherWheel()
    {
        otherWheelChecked = true;
        bool other = false; try { other = GetModuleHandleA("IV_Weapon_Wheel.asi") != IntPtr.Zero; } catch { }
        if (!other) return;
        Log("IV_Weapon_Wheel.asi (Simple Weapon and Radio Wheel) is loaded" + (EnableWheel && !WheelForce ? ": Gunplay's wheel steps aside (Wheel = 2 keeps it)" : ""));
        if (!EnableWheel || WheelForce) return;
        EnableWheel = false; otherWheelNote = true;      // (said the first time the wheel button is pressed)
    }
    // GTA 6's loadout wheel blurs the world behind it (gta6ref\focus\T4IytG-UD5k.mp4 2:15): with VI HUD installed its
    // VIMinimap.asi has the blurred backdrop (MM_Backdrop); VI HUD also hides its minimap while the wheel is open, so the
    // quick slots go bottom left as in GTA 6. Without it: the darkened world and the slots bottom right, as before.
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern void MM_Backdrop(float alpha);
    int viHud = -1;      // -1 not checked, 0 no, 1 VIMinimap.asi is loaded
    // (1.2 theme v2) VIMinimap.ini [Look] Theme: 0 GTA 6, 1 GTA IV, 2 TLAD, 3 TBoGT - GTA 6's wheel in every look, its glow and
    // in-hand arc in the episode's colours (hudColor.dat: IV's menu orange, TLAD's red, TBoGT's pink and blue)
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_Theme();
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_Episodes();
    static bool themeOk = true; int theme;
    static int ThemeNow() { if (!themeOk) return 0; try { return MM_Theme(); } catch { themeOk = false; return 0; } }
    bool ViHud() { if (viHud < 0) { try { viHud = GetModuleHandleA("VIMinimap.asi") != IntPtr.Zero ? 1 : 0; } catch { viHud = 0; } Log("VI HUD " + (viHud == 1 ? "found: blurred wheel backdrop, quick slots bottom left" : "not found")); } return viHud == 1; }
    bool Backdrop(float a) { if (!WheelBlur || !ViHud()) return false; try { MM_Backdrop(a); return true; } catch (Exception ex) { viHud = 0; Log("MM_Backdrop: " + ex.Message); return false; } }
    bool otherWheelNote;
    void OtherWheelNote()
    {
        bool fg = false; try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); fg = pid == myPid; } catch { }
        bool press = (fg && WheelKey != 0 && (GetAsyncKeyState(WheelKey) & 0x8000) != 0) || (padOk && PadWheel != 0 && (pad.buttons & PadWheel) != 0);
        if (!press) return;
        otherWheelNote = false; Log("wheel button pressed: the other wheel mod has it (notice shown)");
        try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", "Gunplay: Simple Weapon and Radio Wheel is installed, so its weapon wheel is used. For Gunplay's wheel remove IV_Weapon_Wheel.asi, or set Wheel = 2 in Gunplay.ini.", 9000, 1); } catch { }
    }

    // square sprite: centre (fractions), height as a fraction of the screen height
    void Spr(int t, float cx, float cy, float h, int r, int g, int b, int a)
    {
        if (t <= 0 || a <= 0 || !Pics()) return;      // (1209) never a 0 or blank handle: that is the white quad
        Function.Call("DRAW_SPRITE", t, cx, cy, h / aspect, h, 0.0f, r, g, b, a > 255 ? 255 : a);
    }
    void Rect(float x, float y, float w, float h, int r, int g, int b, int a)
    {
        if (a <= 0 || w <= 0f) return;
        Function.Call("DRAW_RECT", x + w / 2f, y + h / 2f, w, h, r, g, b, a > 255 ? 255 : a);
    }

    // ------------------------------------------------------------------ frame
    void OnTick(object s, EventArgs e)
    {
        // GTA 6 bundle: free the HUD textures for iFruit's phone at the START of the tick, before anything here draws
        // (released inside a draw call, a handle already queued this frame was freed: the game closed, runs n95-n100)
        if (!hudFreed && tDot > 0 && PhoneOut()) { ReleaseHud(); Log("phone out: HUD textures released for the phone (dot kept)"); }
        if (unchecked(Environment.TickCount - iniCheckTick) > 2000) { iniCheckTick = Environment.TickCount; CheckIniChange(); }      // (live ini)
        try { Frame(); }
        catch (Exception ex) { if (errs++ < 25) Log("ERR at '" + stage + "' " + ex); try { Release(); } catch { } }
    }

    // The Complete Edition switches episodes (and loads saves) inside one session: the game then throws away the script
    // cameras and texture dictionaries it gave us, and the old camera number can come back as the GAME's own camera
    // (Nexus report, 1.2: "when u switch from episode to episode in the same gameplay session the script stops working").
    // Checked each time play resumes after a pause, a fade or a loading screen.
    double okSince = -1, offSince = -1; int lastEp = -2, lastTimer = -1;
    void CheckReload(double offFor)
    {
        int ep = Episode(), tm = -1;
        try { Pointer pt = typeof(int); Function.Call("GET_GAME_TIMER", pt); tm = (int)pt; } catch { }
        bool fresh = lastEp != -2 && ep != lastEp;
        bool reset = lastTimer > 0 && tm >= 0 && tm < lastTimer - 1000;      // the game's clock went back: a new session
        bool camGone = false;
        try { camGone = (aimCam != 0 && !Function.Call<bool>("DOES_CAM_EXIST", aimCam)) || (killCam != 0 && !Function.Call<bool>("DOES_CAM_EXIST", killCam)); } catch { }
        if (fresh || reset || camGone || offFor > 3.0)
            Log("resume after " + F((float)offFor) + " s: episode " + lastEp + " -> " + ep + ", game timer " + lastTimer + " -> " + tm + ", cams game " + CamHandle("GET_GAME_CAM") + " root " + CamHandle("GET_ROOT_CAM") + " mine " + aimCam + "/" + killCam + (camGone ? " (gone)" : "") + ", txd " + txd);
        lastEp = ep; if (tm >= 0) lastTimer = tm;
        if (fresh || reset || camGone) StartFresh(fresh ? "episode changed" : reset ? "game reloaded" : "camera gone");
    }
    void StartFresh(string why)
    {
        Log("start fresh: " + why);
        // nothing of the old world is ours any more: forget it without touching it (the numbers may be someone else's now)
        aimCamOn = false; aimCam = 0; kcOn = false; kcSetInv = false; killCam = 0; kcVictim = null;
        // A type number can point to a different weapon after an episode change.
        // Forget the old locker and texture IDs without releasing the new world's handles.
        lastGunType = wheelSel = wheelCur = episode = -1;
        wheelOn = wheelCamOff = testWheel = wkPrev = tabPrev = false;
        lockerOn = lockerInit = lkSel = lkBack = lkStow = false;
        lockerSeenAt = lockerDone = wheelTab = 0;
        for (int i = 0; i < 8; i++)
        {
            wType[i] = lockType[i] = -1;
            wClip[i] = wAmmo[i] = lockAmmo[i] = wTex[i] = iTex[i] = lockTex[i] = 0;
        }
        try { AppDomain.CurrentDomain.SetData("VI.Trunk.LoadoutOn", false); AppDomain.CurrentDomain.SetData("VI.WheelOpen", 0); } catch { }
        live.Clear(); pending.Clear(); trk.Clear();
        lastClip = -1; lastWeapon = -1; lastHealth = -1; glovesApplied = false;
        texTried = false; txd = -1; texRetryAt = 0;
        texNone = -1; texCalRes = -2; texBad = false; dotOk = true; texRechecks = 0;      // (1209) the blank handle and the size check are measured again in the new world
        Release();
    }

    void Release()          // hand everything back to the game
    {
        if (aimCamOn) { try { CamOff(aimCam); } catch { } aimCamOn = false; }
        if (kcOn) EndKillCam();
        if (dbg && (focus || wheelOn || timeScale != 1f)) Log("release: focus " + focus + " wheel " + wheelOn + " speed " + F(timeScale));  if (wheelOn || wheelCamOff) { try { CloseWheel(null, false); } catch { } }
        wheelT = 0f; wkDownAt = -1;
        focus = false; aimT = 0f; focusT = 0f; dolly = 0f; zoom = 1f;
        if (timeScale != 1f) { timeScale = 1f; Function.Call("SET_TIME_SCALE", 1.0f); }
        if (duckBlocked) { try { DuckAllow(Player.Character, "release"); } catch { duckBlocked = false; } }      // (1209) never leave him unable to crouch
        retDX = 0f; retDY = 0f;
    }

    // ------------------------------------------------------------------ cameras (the game's own functions; the script
    // API's Game.DefaultCamera is null while the game is in its aim camera)
    int CamHandle(string native) { Pointer p = typeof(int); Function.Call(native, p); return (int)p; }
    bool ReadCam(int c, out Vector3 pos, out Vector3 rot, out float fov)
    {
        pos = new Vector3(0f, 0f, 0f); rot = pos; fov = 0f;
        if (c == 0 || !Function.Call<bool>("DOES_CAM_EXIST", c)) return false;
        Pointer x = typeof(float), y = typeof(float), z = typeof(float);
        Function.Call("GET_CAM_POS", c, x, y, z); pos = new Vector3((float)x, (float)y, (float)z);
        Pointer rx = typeof(float), ry = typeof(float), rz = typeof(float);
        Function.Call("GET_CAM_ROT", c, rx, ry, rz); rot = new Vector3((float)rx, (float)ry, (float)rz);
        Pointer f = typeof(float); Function.Call("GET_CAM_FOV", c, f); fov = (float)f;
        return fov > 1f && (pos.X != 0f || pos.Y != 0f);
    }
    static Vector3 RotToDir(Vector3 rot)
    {
        double p = rot.X * Math.PI / 180.0, yw = rot.Z * Math.PI / 180.0;
        return new Vector3((float)(-Math.Sin(yw) * Math.Cos(p)), (float)(Math.Cos(yw) * Math.Cos(p)), (float)Math.Sin(p));
    }
    static Vector3 DirToRot(Vector3 d)
    {
        return new Vector3((float)(Math.Asin(Math.Max(-1.0, Math.Min(1.0, d.Z))) * 180.0 / Math.PI), 0f, (float)(Math.Atan2(-d.X, d.Y) * 180.0 / Math.PI));
    }
    bool ReadGameCam()
    {
        string[] src = { "GET_GAME_CAM", "GET_GAME_CAM_CHILD", "GET_ROOT_CAM" };
        Vector3 p, r; float f; bool got = false;
        for (int i = 0; i < src.Length; i++)
        {
            int c = CamHandle(src[i]);
            if (c != 0 && c == aimCam && !aimCamOn) { Log("camera " + c + " is the game's now: a new one for the aim view"); aimCam = 0; }
            if (c != 0 && c == killCam && !kcOn) { killCam = 0; }
            if (c == 0 || c == aimCam || c == killCam) continue;
            if (!ReadCam(c, out p, out r, out f)) continue;
            if (!got) { gamePos = p; gameRot = r; gameFov = f; gameDir2 = RotToDir(r); camSrc = i; got = true; if (!dbg) break; }
            if (dbg && now > nextCamLog) Log("  cam " + src[i] + " h " + c + " pos " + F(p.X) + "," + F(p.Y) + "," + F(p.Z) + " rot " + F(r.X) + "," + F(r.Z) + " fov " + F(f));
        }
        if (dbg && now > nextCamLog)
        {
            Log("  cams: game " + CamHandle("GET_GAME_CAM") + " child " + CamHandle("GET_GAME_CAM_CHILD") + " root " + CamHandle("GET_ROOT_CAM") + " mine " + aimCam + " used " + (got ? src[camSrc] : "none") + " aimT " + F(aimT));
            nextCamLog = now + 0.5;
        }
        return got;
    }
    double nextCamLog;
    // (footcam) GTA 6's on-foot camera. Per setting (0 near, 1 medium - the default, 2 far), GTA 6 scaled to Niko:
    bool FootCam = true; int footMode = 1, footForce = -1, ivMode = -1, ivSeen = -1; float footT, footShare = 1f;
    double ivSeenAt, footLogAt, footPressAt = -99; bool footPressWas; double footSettleAt; float ivMin, ivMax; float footHeadRel = -1f, footRun; const float FootHeadRest = 0.586f, FootRunBack = 0.15f; float fD = -1f, fH, fS, fR, fPitch;
    double shotHoldAt = -99; bool shotNow; double shotSimUntil = -99;      // (1207c, test only: 'gp firesim' drives the firing path in a headless run)
    // (1207e, GTA 6 recoil) a real gun kicks the view up, walks it sideways and settles; ADS takes most of it away.
    // style 1 pistol / 2 SMG / 3 rifle / 4 shotgun (the exact table the reticles use), so the kick always matches the gun drawn.
    bool RecOn = true, recLog; float recPitch, recYaw, recVelP, recVelY; double recLast = -99; readonly System.Random recRnd = new System.Random();
    static readonly string[] RecNames = { "pistol", "smg", "rifle", "shotgun" };
    float[] RecUp = { 0.52f, 0.78f, 1.15f, 1.95f };        // deg of climb per shot
    float[] RecSide = { 0.20f, 0.30f, 0.34f, 0.52f };      // deg of walk per shot (random sign)
    float[] RecCam = { 1.00f, 1.00f, 1.00f, 1.00f };       // how much of the climb the camera takes (1 = the whole kick)
    float[] RecRecover = { 11.0f, 9.0f, 8.0f, 5.5f };      // settle rate: SMG climbs fast and comes back fast, the shotgun lumbers
    float RecAds = 0.6f;                                   // aimed shots keep 40 % of the kick
    float RecFirst = 1.30f;                                // the first shot out of a sprint is the wild one      // (1207b, Nexus post: "shooting without aiming centres the camera on Niko") a flat shot must not move the camera
    float[] FootDist = { 1.72f, 2.46f, 3.08f };      // horizontal metres, the camera to his spine
    float[] FootHigh = { 1.545f, 1.63f, 1.70f };     // the camera's height over the ground (about his head height; fc2: Near's head top 0.296 -> 0.305)
    float[] FootSide = { 0.32f, 0.31f, 0.39f };      // the camera to his right (he stands left of the centre; fc1 + fc2 averages: body x 0.360 / 0.408 / 0.406 -> 0.375 / 0.415 / 0.415)
    float[] FootRest = { -4.3f, -4.8f, -5.3f };      // GTA 6's resting pitch (deg, - = down)
    float[] IvRest = { -0.29f, -4.01f, -5.73f };     // the game's own resting pitch per setting
    float[] IvAlong = { 1.66f, 4.40f, 5.30f };       // the game's own camera: his head's distance along the view, per setting
    // Smooth alternating game/child FOV samples, including low frame rates.
    // Reset on a camera handoff. Never filter a vehicle or scoped view.
    float stableFov; double extendAfter,clearBackAfter;
    static float CombatLens(float before,float sample,float dt) {
        if (before<=1f || sample<=1f) return sample;
        float step=Math.Min(.05f,Math.Max(0f,dt));
        float change=(sample-before)*(1f-(float)Math.Exp(-9f*step));
        return before+Math.Max(-52f*step,Math.Min(52f*step,change));
    }
    float FootFov = 50f, FootRootUp = 1.005f;        // GTA 6's vertical fov; his root's height over the ground
    static bool FlagOn(string k) { try { object o = AppDomain.CurrentDomain.GetData(k); return o is bool && (bool)o; } catch { return false; } }
    // which of the game's three distances is on: the one whose head distance is closest, taken once it has held for
    // 0.3 s - at the start, after the button, or (to a FARTHER one, which no wall can fake) after 2 s. The button itself
    // moves ours on at once in the game's own order (medium -> far -> near -> medium); the game's distance confirms it.
    // (fc1: a key the game takes from its window never reached GetAsyncKeyState - now the game's own keyboard state too)
    bool footPend, scopeUp; static string ViewName(int i) { return i == 0 ? "Near" : i == 1 ? "Medium" : "Far"; }
    void FootMode(float along, bool pressed)
    {
        if (pressed && ivMode >= 0)
        {
            ivMode = (ivMode + 1) % 3; footPend = true;
            Log("foot cam: the camera button - GTA 6's " + ViewName(ivMode) + " view (the game's distance to confirm it)");
        }
        // the game's distance by the midpoints between its three (fc2: its Far ran 5.06 - 5.93 m after a walk, its
        // Medium 4.1 - 4.7, its Near 1.5 - 1.7)
        int best = along < (IvAlong[0] + IvAlong[1]) / 2f ? 0 : along < (IvAlong[1] + IvAlong[2]) / 2f ? 1 : 2;
        if (best != ivSeen) { ivSeen = best; ivSeenAt = now; ivMin = ivMax = along; return; }
        ivMin = Math.Min(ivMin, along); ivMax = Math.Max(ivMax, along); bool steady = ivMax - ivMin < 0.3f;      // (rel3: a camera still catching up after a teleport sat at 5.5 m for 2 s)
        if (now - ivSeenAt < 0.3) return;
        if (footPend && best == ivMode) { footPend = false; Log("foot cam: confirmed (head " + F(along) + " m along the game's view)"); try { Function.Call("SET_GAME_CAM_PITCH", 0f); } catch { } }
        bool farther = ivMode >= 0 && IvAlong[best] > IvAlong[ivMode];
        // a press waits for the game to arrive at the view it predicted (rx1: its camera passes Medium on the way from Far
        // to Near - nothing else is taken meanwhile), or 2.5 s (the game did not take the press: a menu, a cutscene)
        if (footPend) { if (now - footPressAt < 2.5) return; footPend = false; if (best != ivMode) { ivMode = best; Log("foot cam: the game kept its distance " + best + " (GTA 6's " + ViewName(best) + " view)"); } return; }
        bool afterPress = false;
        bool ignored = false;
        if (best != ivMode && ((ivMode < 0 && steady && now - ivSeenAt > 1.0) || afterPress || ignored || (farther && steady && now - ivSeenAt > 4.0)))
        {
            bool first = ivMode < 0; ivMode = best; footPend = false;
            Log("foot cam: the game's camera distance " + (first ? "is " : "changed to ") + best + " (head " + F(along) + " m along the view): GTA 6's " + ViewName(best) + " view");
            if (!first) { try { Function.Call("SET_GAME_CAM_PITCH", 0f); } catch { } }      // its resting pitch for the new distance: ours is GTA 6's
        }
    }
    // (footcam, test log) where his head top, body and feet land on screen from this camera, and the horizon - the numbers
    // the on-foot camera spec (gta6ref, ONFOOT_CAMERA.md) gives for each GTA 6 view
    string FootScr(Ped me, Vector3 cp, Vector3 crot, float fov)
    {
        Vector3 d = RotToDir(crot), r = Norm(new Vector3(d.Y, -d.X, 0f)), u = Cross(r, d);
        float th = (float)Math.Tan(fov * Math.PI / 360.0);
        Vector3 head = me.GetBonePosition(Bone.Head), root = me.Position;
        Vector3 top = new Vector3(head.X, head.Y, head.Z + 0.13f), spine = me.GetBonePosition(Bone.Spine3);
        float gz = root.Z - 1f; try { Pointer pg = typeof(float); if (Function.Call<bool>("GET_GROUND_Z_FOR_3D_COORD", root.X, root.Y, root.Z + 0.5f, pg)) gz = (float)pg; } catch { }
        Vector3 feet = new Vector3(root.X, root.Y, gz);
        string o = "";
        Vector3[] pts = { top, spine, feet }; string[] nm = { " | top", " body", " feet" };
        for (int i = 0; i < 3; i++)
        {
            Vector3 q = Sub(pts[i], cp); float dep = Dot(q, d); if (dep < 0.2f) { o += nm[i] + " behind"; continue; }
            float sx = 0.5f + 0.5f * Dot(q, r) / (dep * th * aspect), sy = 0.5f - 0.5f * Dot(q, u) / (dep * th);
            o += nm[i] + " " + F(sx) + "," + F(sy);
        }
        float hz = 0.5f - 0.5f * (float)Math.Tan(-crot.X * Math.PI / 180.0) / th;      // a level line far away
        return o + " horizon " + F(hz) + " aspect " + F(aspect) + " h " + F(head.Z + 0.13f - gz);
    }

    // (footcam) where GTA 6's camera is this frame; returns its weight
    double floorLogAt = -9;
    float FootPose(Ped me, float along, float dt, out Vector3 fp, out Vector3 frot, out float ffov)
    {
        fp = gamePos; frot = gameRot; ffov = gameFov;
        bool inCar = me.isInVehicle();
        bool press = false;      // V / the pad's Back: the game's camera button (on foot only: in a car it is the car's)
        try { press = Fg() && (GetAsyncKeyState(0x56) & 0x8000) != 0; } catch { }
        try { press = press || Function.Call<bool>("IS_GAME_KEYBOARD_KEY_PRESSED", 47); } catch { }      // (DIK_V, as the game reads it)
        try { press = press || (padOk && (pad.buttons & 0x0020) != 0); } catch { }
        bool edge = press && !footPressWas && !inCar && !scopeUp && aimT < 0.05f; footPressWas = press;
        if (edge) footPressAt = now;
        // the game's distance is read on foot only, settled 1.5 s (rx1: in a vehicle, or right after a teleport, it is the
        // vehicle's or a camera still catching up - 10 m was taken for Far)
        bool settled = !inCar && !scopeUp && Player.CanControlCharacter;      /* (1.6.1) the scope's camera at his head is no distance of the game's */ if (!settled) footSettleAt = now;
        if (edge || (now - footSettleAt > 1.5 && aimT < .05f && now-shotTime>.65)) FootMode(along, edge);
        else ivSeenAt=now;
        footMode = footForce >= 0 ? footForce : ivMode >= 0 ? ivMode : 1;
        bool ok = FootCam && EnableCamera && !inCar && !scopeUp && !PhoneOut() && !FlagOn("VI.Cinema") && !FlagOn("CS.Picker") && !FlagOn("VI.Menu");
        try { ok = ok && Player.CanControlCharacter && !me.isRagdoll && !Function.Call<bool>("IS_CHAR_GETTING_IN_TO_A_CAR", me); } catch { }
        if (inCar || scopeUp) footT = 0f; else footT = Ease(footT, ok ? 1f : 0f, ok ? 5f : 12f, dt);
        if (footT < 0.002f) { footT = ok ? footT : 0f; fD = -1f; return 0f; }
        int m = footMode, ivb = ivMode >= 0 ? ivMode : 1;
        // the views glide into each other (~0.4 s), never cut
        if (fD < 0f) { fD = FootDist[m]; fH = FootHigh[m]; fS = FootSide[m]; fR = FootRest[m]; }
        // (1207b, Nexus post: firing without aiming pulled the camera onto him and blocked the view) the game's own camera
        // twitches on a flat shot (distance, pitch) and ours followed it frame by frame. While a shot goes off and he is not
        // aiming, every distance / height / side / share / pitch stays where it was for 0.4 s - the shot changes nothing.
        bool firing = shotNow || now < shotSimUntil; try { firing = firing || Function.Call<bool>("IS_CHAR_SHOOTING", me); } catch { }
        if (firing && aimT < 0.05f) { if (now - shotHoldAt > 0.4) Log("foot cam: held through an un-aimed shot (dolly " + F(fD) + " share " + F(footShare) + " pitch " + F(fPitch) + ")"); shotHoldAt = now; }
        bool shotHold = now - shotHoldAt < 0.4 && aimT < 0.05f;
        if (!shotHold) { fD = Ease(fD, FootDist[m], 7f, dt); fH = Ease(fH, FootHigh[m], 7f, dt); fS = Ease(fS, FootSide[m], 7f, dt); fR = Ease(fR, FootRest[m], 7f, dt); }
        float pTarget = Math.Max(-70f, Math.Min(70f, gameRot.X - IvRest[ivb] + fR));
        if (!shotHold) fPitch = now - footPressAt < 1.5 ? Ease(fPitch, pTarget, 12f, dt) : pTarget;      // (the game's own pitch jumps when its distance changes)
        float pitch = fPitch;
        Vector3 rot = new Vector3(pitch, gameRot.Y, gameRot.Z), dir = RotToDir(rot);
        double rest = -fR * Math.PI / 180.0;
        // GTA 6 frames him the same standing and walking (ONFOOT_CAMERA.md 4): his head drops ~4 cm in the game's walk, so
        // the camera follows his head height slowly (no bob: the steps stay his, not the camera's)
        float hr = me.GetBonePosition(Bone.Head).Z - me.Position.Z; if (footHeadRel < 0f) footHeadRel = hr;
        footHeadRel = Ease(footHeadRel, Math.Max(FootHeadRest - 0.06f, Math.Min(FootHeadRest + 0.03f, hr)), 1f, dt);      // (fc4: the sprint's start lean is his, not a camera dip)
        // running: GTA 6's camera trails and he shrinks ~10 - 20 % (the research's run clip; the sprint was not measured)
        float spd = 0f; try { Pointer ps = typeof(float); Function.Call("GET_CHAR_SPEED", me, ps); spd = (float)ps; } catch { }
        footRun = Ease(footRun, Clamp01((spd - 3.0f) / 2.5f), footRun < Clamp01((spd - 3.0f) / 2.5f) ? 1.2f : 2f, dt);
        float dRun = fD * (1f + FootRunBack * footRun);
        float R = (float)(dRun / Math.Cos(rest)), up = (float)(fH - fD * Math.Tan(rest)) - FootRootUp + (footHeadRel - FootHeadRest);      // an orbit round a point at his neck: at rest it gives GTA 6's distance and height
        // a wall behind him pulled the game's camera in: ours comes in by the same share (fast in, slowly out); held
        // still for 1 s after the button (the game's distance is changing then, not a wall)
        float want = now - footPressAt < 1.0 ? footShare : along < IvAlong[ivb] * 0.85f ? Clamp01(along / IvAlong[ivb]) : 1f;
        if (spd > 2.5f && want > 0.6f) want = 1f;      // (fc4: the game's camera closes in to 72 % as he speeds up into a sprint - not a wall)
        // When the stock camera switches to aim, its shoulder distance is
        // no longer a wall test. Let obstructions shorten the boom immediately,
        // require a sustained opening before extending it again.
        if (aimT>.05f || want<footShare-.025f) extendAfter=now+.22;
        if (!shotHold && aimT<=.05f && (want<footShare || now>=extendAfter)) footShare = want < footShare ? Ease(footShare, want, 20f, dt) : Ease(footShare, want, 2.5f, dt);      // (1207b) a shot keeps the share it had
        Vector3 root = me.Position, rgt = Norm(new Vector3(dir.Y, -dir.X, 0f));
        Vector3 pivot = Add(new Vector3(root.X, root.Y, root.Z + up), rgt, fS * footShare);
        fp = Add(pivot, dir, -Math.Max(0.5f, R * footShare)); frot = rot; ffov = FootFov;
        // (w1659) looking far up, the orbit went under his feet: the view from beneath the street, the ground not drawn from below
        // (IV's own camera meets the ground and comes in). Ours stops 0.3 m above the ground he stands on and comes in along the view
        {
            float dd = Math.Max(0.5f, R * footShare), minZ = root.Z - 0.7f;
            if (dir.Z > 0.05f && pivot.Z - dd * dir.Z < minZ)
            {
                float dm = Math.Max(0.35f, (pivot.Z - minZ) / dir.Z);
                if (dm < dd) { fp = Add(pivot, dir, -dm); if (now - floorLogAt > 2.0) { floorLogAt = now; Log("foot cam: kept above the ground (pitch " + F(pitch) + ", in to " + F(dm) + " m)"); } }
            }
        }
        if (footLog && now > footLogAt) { footLogAt = now + 0.25; Vector3 h = me.GetBonePosition(Bone.Head); Log("foot cam: mode " + m + " w " + F(footT) + " share " + F(footShare) + " R " + F(R) + " pitch " + F(pitch) + " game along " + F(along) + " cam-root " + F(fp.X - root.X) + "," + F(fp.Y - root.Y) + "," + F(fp.Z - root.Z) + " camZ-head " + F(fp.Z - h.Z) + FootScr(me, fp, rot, ffov)); }
        return footT;
    }
    // (2026-12-02, test only) the game's own on-foot camera against the player, for the GTA 6 camera
    bool footLog; double nextFootLog;
    void FootLog(Ped me, Vector3 head, float along)
    {
        Vector3 p = me.Position; float dx = gamePos.X - p.X, dy = gamePos.Y - p.Y; float hd = (float)Math.Sqrt(dx * dx + dy * dy);
        float spd = 0f; try { Pointer ps = typeof(float); Function.Call("GET_CHAR_SPEED", me, ps); spd = (float)ps; } catch { }
        float gz = p.Z - 1f; try { Pointer pg = typeof(float); if (Function.Call<bool>("GET_GROUND_Z_FOR_3D_COORD", p.X, p.Y, p.Z + 0.5f, pg)) gz = (float)pg; } catch { }
        Log("foot cam: along " + F(along) + " side " + F(camSide) + " hdist " + F(hd) + " camZ-head " + F(gamePos.Z - head.Z) + " camZ-ground " + F(gamePos.Z - gz) + " head-ground " + F(head.Z - gz) + " root-ground " + F(p.Z - gz) + " pitch " + F(gameRot.X) + " yaw " + F(gameRot.Z) + " heading " + F(me.Heading) + " fov " + F(gameFov) + " speed " + F(spd) + " src " + camSrc + (aimCamOn ? " (our cam on)" : ""));
    }
    int NewCam() { Pointer p = typeof(int); Function.Call("CREATE_CAM", 14, p); return (int)p; }
    void CamSet(int c, Vector3 pos, Vector3 rot, float fov)
    {
        Function.Call("SET_CAM_POS", c, pos.X, pos.Y, pos.Z); Function.Call("SET_CAM_ROT", c, rot.X, rot.Y, rot.Z); Function.Call("SET_CAM_FOV", c, fov);
    }
    void CamOn(int c) { Function.Call("SET_CAM_ACTIVE", c, true); Function.Call("SET_CAM_PROPAGATE", c, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true); }
    void CamOff(int c) { Function.Call("SET_CAM_ACTIVE", c, false); Function.Call("SET_CAM_PROPAGATE", c, false); if (!OtherCam()) Function.Call("ACTIVATE_SCRIPTED_CAMS", false, false); else Log("camera " + c + " off; scripted cameras stay on (another script's camera " + otherCamH + " is drawn)"); }      // (r1202: never switch a mission's camera off)

    void Frame()
    {
        now = sw.Elapsed.TotalSeconds; float dt = (float)Math.Min(0.1, now - last); last = now; frame++;
        if (trace > 0) trace--;
        St("test"); if (test) TestHook();
        St("player");
        Ped me = Player.Character;
        bool ok = me != null && me.Exists() && me.isAlive && Player.CanControlCharacter
                  && !Function.Call<bool>("IS_PAUSE_MENU_ACTIVE") && !Function.Call<bool>("IS_SCREEN_FADED_OUT");
        if (!ok) { Release(); barsT = 0f; if (okSince >= 0) { okSince = -1; offSince = now; } return; }
        if (okSince < 0) { okSince = now; CheckReload(now - offSince); }
        if (now >= resAt) try { resAt = now + 1.0; System.Drawing.Size rs = Game.Resolution; if (rs.Height > 0) { aspect = (float)rs.Width / rs.Height; resW = rs.Width; resH = rs.Height; } } catch { }
        myKey = PedAddr(me);
        if (!otherWheelChecked && frame > 60) CheckOtherWheel();

        // the controller's lock-on sends the shot to the game's own lock point, not to the reticle: off unless LockOn = 1
        // ...except at arm's length while not aiming: the game's melee with a gun in hand (pistol whip, rifle butt) goes
        // through its lock-on (Nexus: nesamasa, "I can't use melee attacks while holding a gun")
        bool lockWant = LockOn || (MeleeLock && MeleeNear(me));
        if (now > nextLockSet || lockWant != lockWas) { nextLockSet = now + 1.0; if (dbg && lockWant != lockWas) Log("lock-on " + (lockWant ? "on (someone at arm's length)" : "off")); lockWas = lockWant; try { Function.Call("DISABLE_PLAYER_LOCKON", Player, !lockWant); } catch (Exception ex) { if (!lockErr) { lockErr = true; Log("lock-on switch: " + ex.Message); } } }
        // --- weapon, aim, shots
        if (!glovesApplied && EnableItems && glovesWanted >= 0 && frame > 30) { glovesApplied = true; try { if (GloveCount(me) > glovesWanted && GloveOn(me) != (glovesWanted == 1)) Function.Call("SET_CHAR_COMPONENT_VARIATION", me, 4, glovesWanted, 0); } catch { } }
        St("weapon");
        int clip = 0, wtype = 0, kind = 0; style = 0; bool throwable = false;      // kind: 1 dot, 2 brackets, 3 scope; style: the reticle (1 handgun, 2 SMG, 3 rifle, 4 shotgun)
        try
        {
            GTA.value.Weapon w = me.Weapons.Current; wtype = (int)w.Type; WeaponSlot sl = WSlotOf(wtype, w.Slot); throwable = sl == WeaponSlot.Thrown;
            style = sl == WeaponSlot.Handgun ? 1 : sl == WeaponSlot.SMG ? 2 : (sl == WeaponSlot.Rifle || sl == WeaponSlot.Heavy) ? 3 : sl == WeaponSlot.Shotgun ? 4 : 0; smg = sl == WeaponSlot.SMG; if (sl == WeaponSlot.Handgun || sl == WeaponSlot.SMG || sl == WeaponSlot.Rifle || sl == WeaponSlot.Heavy) kind = 1;
            else if (sl == WeaponSlot.Shotgun) kind = 2;
            else if (sl == WeaponSlot.Sniper) kind = 3;
            if (kind != 0) clip = w.AmmoInClip;
        }
        catch { kind = 0; }
        bool onFoot = !me.isInVehicle();
        padOk = false; if (!padBroken) { try { XState st0; if (PadRead(out st0)) { pad = st0.pad; padOk = true; } } catch { padBroken = true; } }   /* the script API's game keys are keyboard / mouse only: the triggers are read here */ bool aimKeyDown = Game.isGameKeyPressed(GameKey.Aim) || (padOk && pad.lt > 70), fireKeyDown = Game.isGameKeyPressed(GameKey.Attack) || (padOk && pad.rt > 70);
        bool gun = (kind == 1 || kind == 2) && onFoot && !me.isRagdoll && !me.isSwimming;
        if (testAim) aimKeyDown = true;
        bool aiming = gun && aimKeyDown;
        scopeUp = kind == 3 && aimKeyDown && onFoot && !me.isRagdoll && !me.isSwimming;      // (1.6.1, Nexus MaleBIg) the game's sniper scope is up: its camera, never ours
        // Focus works with every weapon you aim, sniper rifles and thrown ones too (Nexus: stonem09); not melee
        bool focusAim = aiming || (aimKeyDown && onFoot && !me.isRagdoll && !me.isSwimming && (kind == 3 || throwable));
        bool shot = kind != 0 && wtype == lastWeapon && lastClip >= 0 && clip < lastClip; if (onFoot != wasOnFoot) { shot = false; wasOnFoot = onFoot; }      /* getting into a car changes the clip count: not a shot */
        lastClip = clip; lastWeapon = wtype;
        St("gamecam");
        if (!ReadGameCam()) { if (aimCamOn) { CamOff(aimCam); aimCamOn = false; } if (duckBlocked) DuckAllow(me, "no camera"); return; }
        St("wheel");
        padOk = false;
        if (!padBroken) { try { XState st; if (PadRead(out st)) { pad = st.pad; padOk = true; } } catch { padBroken = true; } }
        if (dbg && frame % 240 == 1) Log("pad " + (padOk ? "connected, buttons " + pad.buttons.ToString("X4") + " lt " + pad.lt + " rt " + pad.rt + " rs " + pad.rx + "," + pad.ry : "not connected"));
        UpdateWheel(me, onFoot, wtype, dt); if (otherWheelNote) OtherWheelNote();

        St("scan"); ScanPeds(me);
        St("shot"); if (shot) OnShot(me);
        if (shot && dbg) AimScreenLog();      // (1207b) measures the reticle against the game's own aim ray, one line a shot
        aimZone = Z_NONE; aimKey = 0;
        St("zone"); if (focus && !kcOn) aimZone = ZoneOnRay(gamePos, gameDir2, out aimKey);
        St("hits"); WatchHits(me); CheckPending(me);

        // --- Focus
        St("focus"); ReadFocusSkill();
        focusPadPress = false; bool fk = FocusInput();
        DuckGuard(me, onFoot, fk && !fkPrev, focusPadPress);
        if (EnableFocus && fk && !fkPrev && !wheelOn)
        {
            toggleByPad = focusPadPress;      // (the pad's Focus button is also the game's zoom click; a key is not)
            if (focus) EndFocus();
            else if (focusAim && meter > 0.06f && !kcOn) { focus = true; focusAimLost = -1; focusOnAt = now; focusToggleAt = now; Log("focus on, meter " + F(meter)); }
        }
        fkPrev = fk;
        if (focus)
        {
            meter -= dt / EffFocusSeconds(); if (shot) meter -= FocusShotCost;
            if (!focusAim) { if (focusAimLost < 0) focusAimLost = now; if (now - focusAimLost > 0.6) EndFocus(); } else focusAimLost = -1;
            if (meter <= 0f) { meter = 0f; emptyFlash = now; EndFocus(); }
        }
        else if (now > focusCooldown && meter < 1f) meter = Math.Min(1f, meter + dt / EffFocusRefillSeconds() * (now < drinkUntil ? 3f : 1f));
        BodyFocus();
        if (Food) FoodTick(me, dt);
        aimT = Ease(aimT, aiming ? 1f : 0f, 9f, dt);
        focusT = Ease(focusT, focus ? 1f : 0f, 8f, dt);
        if (shot) { punch = 1f; lastShot = now; }
        RecoilTick(me, shot, dt);      // (1207e) the kick itself: climb, walk, settle
        shotNow = shot;      // (1207b) FootPose holds the view through a shot while he is not aiming
        punch = Ease(punch, 0f, 14f, dt);
        if (shot) bloom = Math.Min(style == 3 ? 2f : style == 4 ? 1.6f : 1.35f, bloom + (style == 3 ? 0.7f : style == 2 ? 0.45f : 1f)); if (now - lastShot > (style >= 3 ? 0.10 : 0.06)) bloom = Ease(bloom, 0f, style == 3 ? 3f : style == 4 ? 4.5f : 8f, dt);      /* builds up over a burst */ float spd = 0f; try { spd = Len(me.Velocity); } catch { } moveT = Ease(moveT, Clamp01(spd / 1.6f), 7f, dt);      /* and the reticle opens as he moves */
        onPed = gun && aimKeyDown && AimOnPed(); if (onPed && !onPedPrev) onPedAt = now; onPedPrev = onPed; ringT = Ease(ringT, onPed ? 1f : 0f, 14f, dt); ducking = false; if (onFoot && duckInit && now >= duckFixUntil) ducking = duckNow; /* DuckGuard has just asked */ else try { ducking = Function.Call<bool>("IS_CHAR_DUCKING", me); } catch { } if (dbg && shot) Log("ret shot bloom " + F(bloom) + " kind " + kind); if (dbg && frame % 20 == 0 && aimKeyDown) { bool lk = false; try { lk = Function.Call<bool>("IS_PLAYER_TARGETTING_ANYTHING", Player); } catch { } Log("ret onPed " + onPed + " ringT " + F(ringT) + " bloom " + F(bloom) + " move " + F(moveT) + " duck " + ducking + " lock " + lk + " style " + style); }

        // --- kill camera, game speed, cameras
        St("camera");
        otherCam = OtherCam();
        if (otherCam != otherCamWas) { otherCamWas = otherCam; otherCamAt = now; Log(otherCam ? "another script's camera " + otherCamH + " is drawn (a gameplay cutscene): Gunplay's cameras stand down" : "the other script's camera is gone: Gunplay's cameras are back"); }
        if (otherCam) { if (kcOn) EndKillCam(); if (aimCamOn) { CamOff(aimCam); aimCamOn = false; } dolly = 0f; zoom = 1f; swapHold = false; footT = 0f; SetView(gamePos, gameDir2, gameFov); }      /* (r1202) (footcam: blends back in after) */
        else if (kcOn) { footT = 0f; UpdateKillCam(me, dt); } else UpdateAimCamera(me, dt); UpdateMirror(me, onFoot);
        St("speed");
        float want = kcOn ? KillCamScale : (wheelOn ? WheelScale : (focus ? FocusScale : 1f));
        if (Math.Abs(want - timeScale) > 0.002f || want != 1f)
        {
            float rate = kcOn || wheelOn || wheelT > 0.05f ? 16f : (want < timeScale ? 9f : 5f);      // into Focus quickly, out of it gently
            timeScale = Math.Abs(want - timeScale) < 0.01f ? want : Ease(timeScale, want, rate, dt);
            Function.Call("SET_TIME_SCALE", timeScale);
        }
        else if (timeScale != 1f) { timeScale = 1f; Function.Call("SET_TIME_SCALE", 1.0f); }

        // --- health bookkeeping for the bars
        St("bars");
        if (now > nextSaveCheck) { nextSaveCheck = now + 1.0; CheckRestock(); }
        int hp = 200; try { Pointer ph = typeof(int); Function.Call("GET_CHAR_HEALTH", me, ph); hp = (int)ph; } catch { }
        if (lastHealth >= 0 && hp < lastHealth) lastHealthDrop = now;
        lastHealth = hp;
        if (aiming || focus || wheelOn || now - lastShot < 3.0 || now - lastHealthDrop < 4.0 || now - emptyFlash < 1.0) showBarsUntil = now + 2.0;
        wheelT = Ease(wheelT, wheelOn ? 1f : 0f, 16f, dt);
        barsT = Ease(barsT, now < showBarsUntil ? 1f : 0f, 7f, dt);

        // --- draw
        St("draw");
        if (!Textures())
        {
            // n95-n103: with the HUD released Gunplay drew NOTHING while the phone was out (it returned here before its keep-alive
            // sprite), and launching the game's phone book closed the game. The kept dot still draws the invisible keep-alive.
            if (hudFreed && tDot > 0) { try { Function.Call("SET_TEXT_RENDER_ID", ScreenRid()); KeepAlive(); } catch { } }
            return;
        }
        AimOffset(onFoot, dt);      // (1209 B10) where the game's aim ray lands on the screen we draw
        if (EnableReticle) { try { AppDomain.CurrentDomain.SetData("Gunplay.Ret", Environment.TickCount); } catch { } }      // VI HUD: Gunplay draws the reticles, no second dot
        // one (invisible) sprite every frame: under the RTX mod a script that drew and then draws nothing can stall
        int rid = ScreenRid(); if (rid != ridLogged) { Log("screen render id " + rid + (ridLogged >= 0 ? " (was " + ridLogged + ")" : "")); ridLogged = rid; }
        Function.Call("SET_TEXT_RENDER_ID", rid);      /* the display: another script (the phone) can leave drawing pointed at its own screen */ KeepAlive();
        if (torchOn && onFoot) DrawTorch(me);
        if (kcOn)
        {
            // (HIDE_HUD_AND_RADAR_THIS_FRAME would hide these sprites too: the vignette's dark corners cover the HUD instead)
            Rect(0f, 0f, 1f, 1f, 6, 4, 10, 46);
            Spr2(tVig, 0.5f, 0.5f, 1.06f, 1.06f, 0, 0, 0, 245); if (HitMarkers) DrawHitMarker();
            return;
        }
        if (focusT > 0.01f)
        {
            // a dark, cool grade in IV's own palette; the vignette closes in as Focus starts, with one bright pulse
            float since = (float)(now - focusOnAt), open = focus ? 1f - Smooth(0f, 0.45f, since) : 0f;
            Rect(0f, 0f, 1f, 1f, 16, 18, 24, (int)(84 * focusT));
            float vs = 1.04f + 0.34f * open;
            Spr2(tVig, 0.5f, 0.5f, vs, vs, 3, 4, 7, (int)(196 * focusT));
            if (focus && since < 0.30f) { float p = 1f - since / 0.30f; Rect(0f, 0f, 1f, 1f, 225, 225, 225, (int)(28 * p * p)); }
            if (EnableVitals) DrawVitals(me);
        }
        if (EnableBars && barsT > 0.01f && !Function.Call<bool>("IS_HELP_MESSAGE_BEING_DISPLAYED")) DrawBars(me, hp);
        if (wheelT > 0.01f) { DrawWheel(me, hp); return; }
        if (fontPage) { DrawFontPage(); return; }
        if (iconPage > 0) { DrawIconPage(); return; }
        bool showRet = EnableReticle && gun && (aimKeyDown || fireKeyDown || now - lastShot < 0.6 || aimT > 0.02f);
        // drive-bys: the game's own reticle is blanked there too, so the dot stands in while he shoots from a vehicle.
        // (1209, Nexus B10 LukasPcz 12-06: "aim reticle missing in TLAD for the sawed-off") kind 2 too: the sawn-off is the
        // one shotgun the game lets him fire from a bike, and kind 1 alone left those drive-bys without any reticle
        bool dbAim = !onFoot && ((padOk && (pad.buttons & 0x0100) != 0) || (Game.isGameKeyPressed(GameKey.Aim) && !(padOk && pad.lt > 30))); CheckHud();      /* (r1202) in a vehicle the triggers are brake / accelerate, and the game reports them as Aim / Attack too */
        bool driveBy = EnableReticle && !onFoot && (kind == 1 || kind == 2) && (dbAim || (Game.isGameKeyPressed(GameKey.Attack) && !(padOk && pad.rt > 30)) || now - lastShot < 1.5); retUp = driveBy ? DriveByUp * 1080f : 0f;
        if (!onFoot && driveBy != dbWas) { dbWas = driveBy; Log("drive-by reticle " + (driveBy ? "on" : "off") + " (LB " + (padOk && (pad.buttons & 0x0100) != 0) + ", aim key " + Game.isGameKeyPressed(GameKey.Aim) + ", attack key " + Game.isGameKeyPressed(GameKey.Attack) + ", lt " + (padOk ? pad.lt : 0) + ", rt " + (padOk ? pad.rt : 0) + ", shot " + F((float)(now - lastShot)) + " s ago)"); }      // (the triggers drive the car)
        if (hudOff) { } else if (showRet || driveBy) DrawReticle(driveBy ? 2 : style, driveBy);
        else if (EnableReticle && IdleDot && gun && !InCover(me)) DotAt(RetX(), RetY(), 0.0112f * ReticleScale * (SimpleDot ? DotSize : 1f), 255, 255, 255, (int)(190 * (SimpleDot ? DotAlpha : 1f)));      // in cover only while he peeks / aims (Nexus: Bekbobek)
        if (HitMarkers && !hudOff) DrawHitMarker(); retUp = 0f;
        if (dbg && dbgDraw) DrawDebug(me);
    }

    void Spr2(int t, float cx, float cy, float w, float h, int r, int g, int b, int a)
    {
        if (t <= 0 || a <= 0 || !Pics()) return;      // (1209) see Spr
        Function.Call("DRAW_SPRITE", t, cx, cy, w, h, 0.0f, r, g, b, a > 255 ? 255 : a);
    }

    bool MeleeLock = false, lockWas; double meleeCheckAt; bool meleeNow;      // MeleeLock off: in tests (n1, n3, n4) no melee came out with or without it, so it is not shipped switched on
    // someone within reach in front of him while he is not aiming (checked 6 times a second)
    bool MeleeNear(Ped me)
    {
        if (now < meleeCheckAt) return meleeNow;
        meleeCheckAt = now + 0.16; meleeNow = false;
        try
        {
            if (me.isInVehicle() || Game.isGameKeyPressed(GameKey.Aim) || (padOk && pad.lt > 70)) return false;
            Vector3 mp = me.Position; float h = (float)(me.Heading * Math.PI / 180.0); Vector3 fw = new Vector3(-(float)Math.Sin(h), (float)Math.Cos(h), 0f);
            foreach (Ped p in World.GetPeds(mp, 2.6f))
            {
                if (p == null || !p.Exists() || p == me || !p.isAlive || p.isInVehicle()) continue;
                Vector3 d = Sub(p.Position, mp); d.Z = 0f; float l = Len(d); if (l < 0.01f || l > 2.4f) continue;
                if (Dot(d, fw) / l > 0.35f) { meleeNow = true; break; }
            }
        }
        catch { }
        return meleeNow;
    }
    bool focusTestPress;
    // GTA 6's Focus is both sticks (PadFocus = 0x00C0). L3 is also IV's crouch, so the same press crouched him.
    // (1209, Nexus P4 Ohmnik 12-07: "Focus also crouches") The 11-25 guard only acted on the pad, toggled once (TASK_TOGGLE_DUCK,
    // which the player's own task can ignore) and only if the crouch showed within 0.7 s, and only the state at the moment
    // the chord was complete was compared - when L3 landed first the crouch was already in that "before" state and stayed.
    // Now:
    //  - the stand / crouch state is remembered from the moment the FIRST chord button went down (not the full chord);
    //  - while R3 (any chord button but L3) is held and he stood, ducking is switched off (SET_CHAR_ALLOWED_TO_DUCK), so an
    //    L3 that comes second does not crouch at all; it is switched back on 0.3 s after the chord is let go;
    //  - after a Focus press - the sticks, or the Focus key (Caps Lock, or a key he also has crouch on) - the state from
    //    before the press is put back: a change that shows within 0.6 s of the chord (0.35 s of the key) is undone with
    //    SET_CHAR_DUCKING twice 0.3 s apart, then one TASK_TOGGLE_DUCK. A Focus mask without L3 (R3 alone) is left alone,
    //    and a crouch pressed after that short window is his own. Every undo is logged.
    bool duckNow, duckBefore, duckPrev, duckInit, duckAtStart, duckBlocked, duckFixTo; double duckChangedAt = -99, duckFixUntil = -99, duckFixStartBy = -99, duckFixNextAt, chordStartAt = -99, chordUpAt = -99; int duckFixTries; ushort chordHeldPrev;
    double resAt;      // (25 Dec) the size of the screen once a second
    void DuckGuard(Ped me, bool onFoot, bool edge, bool byPad)
    {
        bool padL3 = (PadFocus & 0x0040) != 0 && (PadFocus & ~0x0040) != 0;
        if (!onFoot) { DuckAllow(me, "not on foot"); duckInit = false; duckFixUntil = -99; chordHeldPrev = 0; return; }
        bool d; try { d = Function.Call<bool>("IS_CHAR_DUCKING", me); } catch { return; }
        if (!duckInit) { duckInit = true; duckPrev = d; duckNow = d; duckBefore = d; }
        if (d != duckNow) { duckBefore = duckNow; duckNow = d; duckChangedAt = now; }
        // the chord's buttons as held now
        ushort held = padL3 && padOk && !wheelOn ? (ushort)(pad.buttons & PadFocus) : (ushort)0;
        if (held != 0 && chordHeldPrev == 0) { chordStartAt = now; duckAtStart = duckPrev; }
        if (held != 0) chordUpAt = now;
        if (EnableFocus && held != 0 && (held & ~0x0040) != 0 && !duckAtStart && !duckBlocked)
        {
            try { Function.Call("SET_CHAR_ALLOWED_TO_DUCK", me, false); duckBlocked = true; } catch { }
            if (dbg) Log("focus: crouch held off while the chord is down (buttons " + held.ToString("X4") + ", crouched " + d + ")");
        }
        if (duckBlocked && held == 0 && now - chordUpAt > 0.3) DuckAllow(me, "chord let go");
        chordHeldPrev = held;
        // a Focus press: what he was before it is what he stays
        if (edge && EnableFocus && (!byPad || padL3))      // (R3 alone crouches nothing: no guard)
        {
            double win;
            if (byPad) { duckFixTo = now - chordStartAt < 0.6 ? duckAtStart : duckPrev; win = 0.6; }
            else { duckFixTo = now - duckChangedAt < 0.25 ? duckBefore : duckPrev; win = 0.35; }      // a key: the crouch it toggled shows this frame or the next
            duckFixStartBy = now + win; duckFixUntil = now + win + 0.8; duckFixTries = 0; duckFixNextAt = now;
            Log("focus press (" + (byPad ? "pad" : "key") + "): " + (duckFixTo ? "crouched" : "standing") + " before it, " + (d ? "crouched" : "standing") + " now");
        }
        if (now < duckFixUntil && d != duckFixTo && now >= duckFixNextAt && (duckFixTries > 0 || now < duckFixStartBy))
        {
            duckFixNextAt = now + 0.3;
            if (duckFixTries < 2) { try { Function.Call("SET_CHAR_DUCKING", me, duckFixTo); } catch { } Log("focus: the crouch the Focus press caused is undone (SET_CHAR_DUCKING " + duckFixTo + ", try " + (duckFixTries + 1) + ")"); }
            else { try { Function.Call("TASK_TOGGLE_DUCK", me, true); } catch { } duckFixUntil = -99; Log("focus: still " + (d ? "crouched" : "standing") + " - TASK_TOGGLE_DUCK"); }
            duckFixTries++;
        }
        else if (now < duckFixUntil && d == duckFixTo && duckFixTries > 0) { duckFixUntil = -99; Log("focus: crouch state back to " + (d ? "crouched" : "standing") + " after " + duckFixTries + " tries"); }
        duckPrev = d;
    }
    // (1209 test) the chord: the first stick, the second after chordGap, both let go 0.15 s later, the left trigger held through
    // it (Focus needs aim); the crouch state is logged before and 1 s after
    double chordAt = -1, chordGap; bool chordR3First, chordAim, chordDuck0; int chordStep;
    void ChordTick(Ped me)
    {
        if (chordAt < 0 || me == null || !me.Exists()) return;
        double t = now - chordAt; ushort first = chordR3First ? (ushort)0x0080 : (ushort)0x0040, second = chordR3First ? (ushort)0x0040 : (ushort)0x0080;
        bool d = false; try { d = Function.Call<bool>("IS_CHAR_DUCKING", me); } catch { }
        if (chordStep == 0) { chordDuck0 = d; if (chordAim) fkLt = 255; fkButtons |= first; chordStep = 1; Log("chord test: " + (chordR3First ? "R3" : "L3") + " down (crouched " + d + ", focus " + focus + ")"); }
        if (chordStep == 1 && t >= chordGap) { fkButtons |= second; chordStep = 2; Log("chord test: " + (chordR3First ? "L3" : "R3") + " down after " + (int)(t * 1000) + " ms (crouched " + d + ")"); }
        if (chordStep == 2 && t >= chordGap + 0.15) { fkButtons = (ushort)(fkButtons & ~0x00C0); chordStep = 3; }
        if (chordStep == 3 && t >= chordGap + 0.9) { if (chordAim) fkLt = 0; chordStep = 4; }
        if (chordStep == 4 && t >= chordGap + 1.15) { chordAt = -1; Log("chord test: crouched " + chordDuck0 + " before, " + d + " after (" + (chordDuck0 == d ? "PASS" : "FAIL") + "), focus " + focus); }
    }
    void DuckAllow(Ped me, string why)
    {
        if (!duckBlocked) return;
        duckBlocked = false;
        try { if (me != null && me.Exists()) Function.Call("SET_CHAR_ALLOWED_TO_DUCK", me, true); } catch { }
        if (dbg) Log("focus: crouch allowed again (" + why + ")");
    }
    bool FocusInput()
    {
        if (focusTestPress) { focusTestPress = false; return true; }
        bool fg = false;
        try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); fg = pid == myPid; } catch { }
        if (!fg) return false;
        if (FocusKey != 0 && (GetAsyncKeyState(FocusKey) & 0x8000) != 0) return true;
        if (FocusKey2 != 0 && (GetAsyncKeyState(FocusKey2) & 0x8000) != 0) return true;
        bool byPad = PadFocus != 0 && padOk && (pad.buttons & PadFocus) == PadFocus;      // every button of the mask (GTA 6: L3 + R3 = 0x00C0)
        if (byPad) focusPadPress = true;
        return byPad;
    }

    // (2026-12-01) the bar the Fitness app promises: a full Focus level lasts longer and refills faster. Level 50 (where
    // everyone starts) gives exactly the configured FocusSeconds / FocusRefillSeconds, so nothing changes for a new game.
    float EffFocusSeconds() { float sk = focusSkill / 100f; return Math.Max(1.5f, FocusSeconds * (1f + FocusSkillGain * (2f * sk - 1f))); }
    float EffFocusRefillSeconds() { float sk = focusSkill / 100f; return Math.Max(3f, FocusRefillSeconds * (1f - FocusSkillGain * (2f * sk - 1f))); }
    void PublishFocusBar()
    {
        try { AppDomain.CurrentDomain.SetData("Gunplay.FocusBar", EffFocusSeconds()); } catch { }      // the phone's Fitness card
    }
    void ReadFocusSkill()
    {
        if (testFocus || now < focusSkillAt) return; focusSkillAt = now + 2.0;
        int v = 50;      // no VI Skills (off, or not installed): the configured numbers, as if the level were 50
        if (FocusSkill) { try { object o = AppDomain.CurrentDomain.GetData("VISkills.shooting"); if (o is int) v = (int)o; } catch { } }
        if (v == focusSkill) return;
        focusSkill = v; PublishFocusBar();
        Log("focus level " + v + ": bar " + F(EffFocusSeconds()) + " s, refill " + F(EffFocusRefillSeconds()) + " s");
    }
    // VI Body's thoughtful acts (a meal, a snack, a Sprunk, a night's sleep): GTA 6's food and rest fill the bar up again.
    // The tick is a one-shot latch (seeded in the constructor): a boost published while this script is paused still lands.
    void BodyFocus()
    {
        try
        {
            object at = AppDomain.CurrentDomain.GetData("VIBody.FocusBoostAt"); if (!(at is int)) return;
            // (2026-12-01) a stamp is taken only when it is newer than this script's load, so a reload cannot replay a
            // meal, and the first meal / sleep after a load does land (the old first-read discard lost it)
            int t = (int)at; if (unchecked(t - bodyFocusAt) <= 0) return; bodyFocusAt = t;
            object am = AppDomain.CurrentDomain.GetData("VIBody.FocusBoost"); if (!(am is float)) return;
            float add = (float)am; if (add <= 0f) return;
            meter = Math.Min(1f, meter + add); showBarsUntil = now + 2.5;      // the bars come up for a moment: the player sees it
            Log("VI Body: focus +" + F(add) + " (" + F(meter) + ")");
        }
        catch { }
    }
    void EndFocus()
    {
        if (!focus) return;
        focus = false; focusCooldown = now + 1.5; focusToggleAt = now; Log("focus off, meter " + F(meter));
    }

    // ------------------------------------------------------------------ aim camera
    void UpdateAimCamera(Ped me, float dt)
    {
        // the player's own aim zoom (mouse wheel / right-stick click) is followed. Only when Focus was switched with the pad
        // (its Focus button is also the game's zoom click) does the field of view stay where it was, around the toggle and
        // during Focus. Switched with the key, the mouse wheel zooms in Focus too (Nexus: "when using Dead-Eye it should be
        // possible to zoom in using the mouse wheel")
        bool holdZoom = toggleByPad && (focus || now - focusToggleAt < 0.8);
        if (aimT < 0.05f) aimBaseFov = 0f; else if (aimBaseFov < 1f || !holdZoom) aimBaseFov = gameFov;
        float gfov = aimT > 0.3f && aimBaseFov > 1f ? aimBaseFov : gameFov;
        Vector3 head = me.GetBonePosition(Bone.Head);
        Vector3 h = Sub(head, gamePos); float along = Dot(h, gameDir2);
        float lateral = Len(Sub(h, new Vector3(gameDir2.X * along, gameDir2.Y * along, gameDir2.Z * along))); camSide = Dot(h, new Vector3(gameDir2.Y, -gameDir2.X, 0f));      /* + = the camera is over his left shoulder */ if (footLog && now > nextFootLog) { nextFootLog = now + 0.25; FootLog(me, head, along); }
        // the game's own aim camera sits about 0.7 m behind his head; while it is still the follow camera (4 m back, the
        // first moments of an aim, or aim held while he cannot aim) nothing is changed
        if (swapHold)
        {
            // a weapon change restarted the aim: hold the view until the game's camera is back over the shoulder
            double st = now - swapAt; bool back = along < 1.2f && lateral > 0.38f;
            if (!back) swapLeft = true;
            if (dbg) Log("swap hold " + F((float)st) + " along " + F(along) + " lateral " + F(lateral) + " side " + F(camSide));
            if (aimT < 0.5f || st > 1.2 || (back && (swapLeft || st > 0.3))) { swapHold = false; if (dbg) Log("swap hold end " + F((float)st)); }
            else
            {
                if (aimCam == 0 || !Function.Call<bool>("DOES_CAM_EXIST", aimCam)) aimCam = NewCam();
                CamSet(aimCam, holdPos, holdRot, holdFov);
                if (!aimCamOn) { CamOn(aimCam); aimCamOn = true; }
                SetView(holdPos, holdDir, holdFov);
                return;
            }
        }
        float baseDolly = style == 3 ? RifleDolly : AimDolly; if (aimT < 0.05f || along > 2.0f) aimSide = false; float want = baseDolly + (FocusDolly - baseDolly) * focusT, dTarget = 0f;
        if (EnableCamera && aimT > 0.001f)
        {
            if (want < 0f)
            {
                // moving back: as the game's camera comes in from the follow view it is simply stopped at the looser
                // distance (and let go the same way on the way out), so there is no tight frame first; never into a building
                float safe = SafeBack(head, -want, along, dt);
                if (lateral > 0.38f && along < 1.2f) aimSide = true;      /* once it is the aim camera it stays so: the shoulder swap carries it across behind his head */ dTarget = -Math.Max(0f, Math.Min(safe, AimCamBehind + safe - along)) * (aimSide ? 1f : Smooth(0.26f, 0.38f, lateral));
            }
            else if (want > 0f) dTarget = aimT * (1f - Smooth(0.95f, 1.7f, along)) * Math.Min(want, Math.Max(0f, along - KeepBehind));   // moving in: stay behind his head
        }
        float inAim = aimT * (1f - Smooth(2.0f, 4.0f, along));
        float zTarget = EnableCamera ? 1f + inAim * ((AimFov - 1f) + (FocusFov - AimFov) * focusT) : 1f;
        dolly = Ease(dolly, dTarget, 30f, dt);
        zoom = Ease(zoom, zTarget, 9f, dt);
        Vector3 fPos = gamePos, fRot = gameRot; float fFov = gameFov, fw = 0f;
        try { fw = FootPose(me, along, dt, out fPos, out fRot, out fFov) * (1f - aimT); } catch (Exception fx) { fw = 0f; if (now > footLogAt) { footLogAt = now + 5; Log("foot cam: " + fx.Message); } }      /* (footcam) */
        camFootW = fw;
        if (EnableCamera && aimT>.05f && !scopeUp && !me.isInVehicle()) {
            stableFov=CombatLens(aimCamOn ? stableFov : 0f,gfov,dt);
            gfov=stableFov;
        } else stableFov=0f;
        bool camWanted = Math.Abs(dolly) > 0.004f || Math.Abs(zoom - 1f) > 0.003f || fw > 0.002f;      // (a shot alone never switches it on)
        float kick = ShotKick && camWanted ? punch : 0f;
        float fov = (fw > 0f ? gfov + (fFov - gfov) * fw : gfov) * zoom * (1f + kick * 0.022f);      /* (footcam) GTA 6's fov on foot */
        if (camWanted)
        {
            if (aimCam == 0 || !Function.Call<bool>("DOES_CAM_EXIST", aimCam)) aimCam = NewCam();
            Vector3 pos = Add(gamePos, gameDir2, dolly - kick * 0.02f);
            Vector3 camRot = gameRot;
            if (fw > 0f) { pos = new Vector3(pos.X + (fPos.X - pos.X) * fw, pos.Y + (fPos.Y - pos.Y) * fw, pos.Z + (fPos.Z - pos.Z) * fw); camRot = new Vector3(gameRot.X + (fRot.X - gameRot.X) * fw, gameRot.Y, gameRot.Z); }      /* (footcam) */
            // (1207e) the recoil rides on top of whichever view is live: the climb is the camera, so the crosshair stays true
            if (RecOn && (Math.Abs(recPitch) > 0.0005f || Math.Abs(recYaw) > 0.0005f))
            {
                int ri = Math.Max(0, Math.Min(3, style - 1));
                camRot = new Vector3(camRot.X + recPitch * RecCam[ri], camRot.Y + recYaw * RecCam[ri], camRot.Z);
            }
            CamSet(aimCam, pos, camRot, fov);
            if (!aimCamOn) { CamOn(aimCam); aimCamOn = true; }
            SetView(pos, RotToDir(camRot), fov);      // (1209 B10) the view drawn, the recoil's climb included (the reticle is placed through it)
            holdPos = pos; holdFov = fov;
        }
        else
        {
            if (aimCamOn) { CamOff(aimCam); aimCamOn = false; }
            SetView(gamePos, gameDir2, gfov);
            holdPos = gamePos; holdFov = gfov;
        }
        if (camLog && aimT > 0.05f) Log("camf game " + F(gameFov) + " used " + F(aimCamOn ? fov : gfov) + " on " + (aimCamOn ? 1 : 0) + " dolly " + F(dolly) + " punch " + F(punch) + " along " + F(along) + " base " + F(aimBaseFov));
        {
        }
        holdDir = gameDir2; holdRot = gameRot;
        if (mcam)
        {
            float hd = me.Heading * (float)Math.PI / 180f; Vector3 rr = new Vector3((float)Math.Cos(hd), (float)Math.Sin(hd), 0f);
            float dd = 2f * Dot(Sub(holdPos, head), rr);
            Vector3 mp = new Vector3(holdPos.X - dd * rr.X, holdPos.Y - dd * rr.Y, holdPos.Z - dd * rr.Z);
            if (aimCam == 0 || !Function.Call<bool>("DOES_CAM_EXIST", aimCam)) aimCam = NewCam();
            CamSet(aimCam, mp, new Vector3(gameRot.X, -gameRot.Y, 2f * me.Heading - gameRot.Z), holdFov);
            if (!aimCamOn) { CamOn(aimCam); aimCamOn = true; }
        }
        if (dbg && now > nextDbgLog && aimT > 0.5f)
        {
            nextDbgLog = now + 0.5;
            Log("cam along " + F(along) + " lateral " + F(lateral) + " gfov " + F(gfov) + " dolly " + F(dolly) + " backOk " + F(backOk) + " zoom " + F(zoom) + " src " + camSrc + " rot " + F(gameRot.X) + "," + F(gameRot.Y) + "," + F(gameRot.Z) + " headZ-camZ " + F(head.Z - gamePos.Z) + " side " + F(Dot(h, new Vector3(gameDir2.Y, -gameDir2.X, 0f))));
        }
    }

    // Is there open sky over this point, and ground under it? One probe straight down from 25 m above: under a roof (or
    // inside a building's shell) it stops above the point.
    bool OpenAbove(Vector3 p)
    {
        Pointer gz = typeof(float);
        bool found = Function.Call<bool>("GET_GROUND_Z_FOR_3D_COORD", p.X, p.Y, p.Z + 25f, gz);
        return !found || (float)gz < p.Z - 0.25f;
    }

    // How far the camera may back away along the aim ray. The script has no way to ask the game about walls, so it
    // backs away only under open sky and only as far as every point on the way is under open sky too; indoors, under
    // bridges and against a facade the camera stays where the game put it.
    float SafeBack(Vector3 head, float want, float along, float dt)
    {
        float ok = 0f;
        if (along > 0.55f && OpenAbove(head))                    // (along < 0.55: the game already pulled its camera in)
        {
            for (float t = 0.15f; t <= want + 0.14f; t += 0.15f)
            {
                if (!OpenAbove(Add(gamePos, gameDir2, -(t + 0.15f)))) break;      // keep 0.15 m of air behind the camera
                ok = Math.Min(want, t);
            }
        }
        if (ok<backOk-.025f) clearBackAfter=now+.22;
        if (ok<backOk || now>=clearBackAfter) backOk = ok < backOk ? Ease(backOk, ok, 18f, dt) : Ease(backOk, ok, 5f, dt);   // give way fast, return slowly
        return Math.Min(want, backOk);
    }

    // ------------------------------------------------------------------ people around
    // Hostile Negotiation. The guards' scripted stop points sit on the lip
    // of a sloping duct. A root probe can say "grounded" while one boot is
    // over a two-metre drop. Check both feet against the local slope.
    static bool OnDuct(float x,float y,float z)
    {
        return x>=1209.02f && x<=1209.51f &&
            (Math.Abs(y-1440.21f)<.39f || Math.Abs(y-1441.41f)<.42f || Math.Abs(y-1446.43f)<.28f) &&
            Math.Abs(z-(32.33f-.111f*(y-1440f)))<.14f;
    }
    static bool Deck(float root,float surface)
    {
        float dist=root-surface;
        return dist>=.84f && dist<=1.17f;
    }
    static float DeckZ(Vector3 at,float dx)
    {
        GTA.Native.Pointer z=typeof(float);
        if(!Function.Call<bool>("GET_GROUND_Z_FOR_3D_COORD",at.X+dx,at.Y,at.Z+.38f,z)) return float.NaN;
        return (float)z;
    }
    static bool OverEdge(float root,float l,float r)
    {
        // Unknown collision is not evidence of a drop.
        return l>28f && r>28f && l<root && r<root && (root-l>1.55f || root-r>1.55f);
    }
    void CheckFooting(Trk t,Ped me,bool combat)
    {
        Ped p=t.ped; Vector3 pos=t.at;
        if(t.placed || !OnDuct(pos.X,pos.Y,pos.Z))return;
        try {
            if(combat || Game.Paused || !Player.CanControlCharacter || !me.isAlive || me.isInVehicle() ||
               Function.Call<int>("GET_CURRENT_EPISODE")!=0 || !Function.Call<bool>("GET_MISSION_FLAG") ||
               Function.Call<bool>("IS_MOBILE_PHONE_CALL_ONGOING") ||
               !p.isRequiredForMission || !p.isAlive || p.isInVehicle() || p.isRagdoll ||
               p.Velocity.Length()>.055f || Function.Call<bool>("IS_CHAR_IN_AIR",p) ||
               Function.Call<bool>("IS_CHAR_SHOOTING",p)) { t.unsupported=0;return; }
            GTA.Native.Pointer room=typeof(int),gun=typeof(int);
            Function.Call("GET_KEY_FOR_CHAR_IN_ROOM",p,room);
            Function.Call("GET_CURRENT_CHAR_WEAPON",p,gun);
            if((int)room!=unchecked((int)0xA8F0856F) || (int)gun!=12){t.unsupported=0;return;}
            Vector3 l=p.GetBonePosition(Bone.LeftFoot),r=p.GetBonePosition(Bone.RightFoot);
            if((l-pos).Length()>1.4f || (r-pos).Length()>1.4f ||
               pos.Z-Math.Min(l.Z,r.Z)<.66f || pos.Z-Math.Max(l.Z,r.Z)<.27f ||
               !OverEdge(pos.Z,DeckZ(l,0),DeckZ(r,0))) {t.unsupported=0;return;}
            if(now-t.lastProbe>.45)t.unsupported=0;
            t.lastProbe=now;
            if(++t.unsupported<6)return;
            t.unsupported=0;
            // Inside is west. Check both boots plus a margin under the toes.
            // Only one adjustment, no change in Z, tasks, collision, or AI.
            for(int step=4;step<=8;step++){
                float dx=-.05f*step;
                if(!Deck(pos.Z,DeckZ(pos,dx)) || !Deck(pos.Z,DeckZ(l,dx)) ||
                   !Deck(pos.Z,DeckZ(r,dx)) || !Deck(pos.Z,DeckZ(l,dx+.15f)) ||
                   !Deck(pos.Z,DeckZ(r,dx+.15f)))continue;
                t.placed=true;
                Function.Call("SET_CHAR_COORDINATES_NO_OFFSET",p,pos.X+dx,pos.Y,pos.Z);
                Log("duct footing "+pos+" dx="+dx.ToString("F3",CultureInfo.InvariantCulture));
                return;
            }
            if(!t.noDeck){Log("duct footing no confirmed surface at "+pos);t.noDeck=true;}
        } catch(Exception ex) { t.placed=true;Log("duct footing skipped "+ex.Message); }
    }
    void ScanPeds(Ped me)
    {
        if (now < nextScan) return;
        nextScan = now + 0.15;
        Vector3 mp = me.Position;
        Ped[] ps = World.GetPeds(mp, 60f);
        live.Clear();
        foreach (Ped p in ps)
        {
            if (p == null || !p.Exists()) continue;
            int k = PedAddr(p); if (k == 0) k = p.GetHashCode(); if ((myKey != 0 && k == myKey) || p == me) continue;
            Trk t;
            if (!trk.TryGetValue(k, out t))
            {
                t = new Trk(); t.ped = p; t.key = k; t.dead = p.isDead; trk[k] = t;
                try { t.cop = p.PedType == PedType.Cop; } catch { }
                try { t.mission = p.isRequiredForMission; } catch { }
            }
            t.ped = p; t.seen = now; t.at = p.Position; t.dist = Len(Sub(t.at, mp));
            if (!t.dead && !p.isDead)          // (a dying man has already dropped his gun: keep what he was while alive)
            {
                bool armed = false;
                try { WeaponSlot s = p.Weapons.Current.Slot; armed = s == WeaponSlot.Handgun || s == WeaponSlot.Shotgun || s == WeaponSlot.SMG || s == WeaponSlot.Rifle || s == WeaponSlot.Sniper || s == WeaponSlot.Heavy; } catch { }
                t.armed = armed; if (armed) t.armedSeen = now;
                bool combat = false; try { combat = p.isInCombat; } catch { }
                t.hostile = armed || combat;
                if(t.mission && t.dist<32f && mp.X>1175 && mp.X<1245 && mp.Y>1420 && mp.Y<1490 && mp.Z>10 && mp.Z<40)
                    CheckFooting(t,me,combat);
            }
            live.Add(t);
        }
        if (frame % 64 == 0)
        {
            List<int> old = null;
            foreach (KeyValuePair<int, Trk> kv in trk) if (now - kv.Value.seen > 6.0) { if (old == null) old = new List<int>(); old.Add(kv.Key); }
            if (old != null) foreach (int k in old) trk.Remove(k);
        }
    }

    // the vitals of one person: where a shot counts as what, and how big each zone is (metres)
    static readonly Bone[] VB = { Bone.Head, Bone.Spine3, Bone.LeftHand, Bone.RightHand, Bone.LeftForearm, Bone.RightForearm, Bone.LeftCalf, Bone.RightCalf, Bone.LeftFoot, Bone.RightFoot };
    static readonly int[] VZ = { Z_KILL, Z_KILL, Z_ARM, Z_ARM, Z_ARM, Z_ARM, Z_LEG, Z_LEG, Z_LEG, Z_LEG };
    static readonly float[] VR = { 0.15f, 0.13f, 0.10f, 0.10f, 0.09f, 0.09f, 0.12f, 0.12f, 0.10f, 0.10f };
    static readonly bool[] VDraw = { true, true, true, true, false, false, true, true, false, false };

    Vector3 VitalPos(Ped p, int i)
    {
        Vector3 b = p.GetBonePosition(VB[i]);
        if (i == 0) b.Z += 0.07f;          // the head bone sits at the base of the skull
        return b;
    }

    // which vital zone (of whom) the aim ray passes through
    int ZoneOnRay(Vector3 o, Vector3 d, out int key)
    {
        key = 0; int zone = Z_NONE; float best = 1.0f, bestT = 1e9f;
        foreach (Trk t in live)
        {
            Vector3 tp0; if (t.dead || t.dist > 70f || !PedPos(t, out tp0)) continue;
            Vector3 c = Sub(tp0, o); float tc = Dot(c, d);
            if (tc < 0.5f) continue;
            if (Len(Sub(c, new Vector3(d.X * tc, d.Y * tc, d.Z * tc))) > 1.6f) continue;      // not near this person at all
            for (int i = 0; i < VB.Length; i++)
            {
                Vector3 v = Sub(VitalPos(t.ped, i), o); float tv = Dot(v, d); if (tv < 0.5f) continue;
                float q = Len(Sub(v, new Vector3(d.X * tv, d.Y * tv, d.Z * tv))) / VR[i];
                if (q < 1f && (tv < bestT - 0.6f || (Math.Abs(tv - bestT) <= 0.6f && q < best))) { best = q; bestT = tv; zone = VZ[i]; key = t.key; }
            }
        }
        return zone;
    }

    static int ZoneOfBone(int b)
    {
        string n = ((Bone)b).ToString();
        if (n.StartsWith("Head") || n.StartsWith("Neck") || n.Contains("Face") || n == "Spine3") return Z_KILL;      // head, heart
        if (n.Contains("Hand") || n.Contains("Finger") || n.Contains("Forearm") || n.Contains("Upperarm") || n.Contains("ArmRoll")) return Z_ARM;
        if (n.Contains("Thigh") || n.Contains("Calf") || n.Contains("Foot") || n.Contains("Toe")) return Z_LEG;
        return Z_NONE;
    }

    void OnShot(Ped me)
    {
        shotTime = now; shotFocus = focus;
        shotZone = ZoneOnRay(gamePos, gameDir2, out shotKey);
        if (dbg) Log("shot zone " + shotZone + " key " + shotKey + " focus " + focus);
    }

    static bool StoryActive()
    {
        try { return Function.Call<bool>("GET_MISSION_FLAG"); } catch { return true; }
    }
    static bool StoryActor(Trk t)
    {
        if (t.mission || StoryActive()) return true;
        try { return t.ped.isRequiredForMission; } catch { return true; }
    }

    void WatchHits(Ped me)
    {
        if (now - shotTime > 3.0) { CheckFlee(me); return; }
        foreach (Trk t in live)
        {
            if (!t.ped.Exists()) continue;
            bool hit = false, protect = false;
            try
            {
                if (Function.Call<bool>("HAS_CHAR_BEEN_DAMAGED_BY_CHAR", t.ped, me, false))
                {
                    // The story may consume this marker to advance its own encounter.
                    // Count it once until it clears. Never erase the mission's evidence.
                    protect = !MissionVitals && StoryActor(t);
                    hit = !t.protectedHit;
                    t.protectedHit = protect;
                    if (!protect) Function.Call("CLEAR_CHAR_LAST_DAMAGE_ENTITY", t.ped);
                }
                else t.protectedHit = false;
            }
            catch { }
            if (hit)
            {
                t.hitTime = now; if (!pending.Contains(t)) pending.Add(t); if (!Down(t.ped) && !(now - hitMarkAt < 0.2 && hitMarkKind > 0)) { hitMarkAt = now; hitMarkKind = 0; }
                // the game says which bone the bullet hit; the aim line through the vitals is the fallback
                int bone = 0; try { Pointer pb = typeof(int); Function.Call("GET_CHAR_LAST_DAMAGE_BONE", t.ped, pb); bone = (int)pb; if (!protect) Function.Call("CLEAR_CHAR_LAST_DAMAGE_BONE", t.ped); } catch { }
                if (bone > 0) { try { string bn = ((Bone)bone).ToString(); if (bn.StartsWith("Head") || bn.Contains("Face")) { headshots++; AppDomain.CurrentDomain.SetData("Gunplay.Headshots", headshots); } } catch { } }      // (2026-12-09) VI Skills: GTA 6's profile Focus from headshots
                int zone = bone > 0 ? ZoneOfBone(bone) : ((t.key == shotKey && now - shotTime < 0.8) ? shotZone : Z_NONE);
                if (zone == Z_NONE && t.key == shotKey && now - shotTime < 0.8) zone = shotZone;      /* a bone the table does not class (torso ids): what the reticle was on */ t.zone = zone;
                if (dbg) Log("hit key " + t.key + " zone " + zone + " bone " + bone + " focus " + shotFocus + " dist " + F(t.dist));
                if (!protect && shotFocus && zone != Z_NONE) Gore(t.ped, bone, zone);      /* the game's own blood effects at the spot that was hit */ if (!protect && shotFocus && VitalShots && zone != Z_NONE && !t.ped.isDead)
                {
                    if (zone == Z_KILL) {
                        if (!t.mission && !t.ped.isRequiredForMission && !t.focusVital) {
                            Function.Call("SET_CHAR_HEALTH", t.ped, 0);
                            t.focusVital = true; t.fleeAt=-1;
                        }
                    }
                    else Incapacitate(t, me, zone == Z_LEG);
                }
            }
            if (!t.dead && now - t.hitTime < 2.5 && Down(t.ped))
            {
                t.dead = true;
                int zone = t.zone;
                hitMarkAt = now; hitMarkKind = 2;
                meter = Math.Min(1f, meter + FocusKillGain + (t.focusVital ? FocusVitalGain : 0f));
                Log("kill key " + t.key + " zone " + zone + " armed " + t.armed + " dist " + F(t.dist));
                MaybeKillCam(t, me, zone);
            }
        }
        CheckFlee(me);
    }

    bool Down(Ped p) // An injury or a disappearing handle is not a death.
    {
        try { return p.Exists() && Function.Call<bool>("IS_CHAR_DEAD", p); } catch { return false; }
    }

    void Incapacitate(Trk t, Ped me, bool leg)
    {
        if (t.incap) return;
        // MissionVitals = 1 explicitly allows the old limb reactions.
        if (!MissionVitals && StoryActor(t)) return;
        t.incap = true; hitMarkAt = now; hitMarkKind = 1; meter = Math.Min(1f, meter + FocusVitalGain);
        try { t.ped.DropCurrentWeapon(); } catch { }
        try { t.ped.ForceRagdoll(leg ? 4500 : 1400, false); } catch { }
        if (!t.cop && !t.mission) t.fleeAt = now + (leg ? 3.0 : 1.2);
        Log("incapacitated key " + t.key + (leg ? " leg" : " arm"));
    }

    void CheckFlee(Ped me)
    {
        foreach (Trk t in live)
        {
            if (t.fleeAt < 0 || now < t.fleeAt) continue;
            if (t.dead || t.focusVital || !t.ped.Exists() || t.ped.isDead || StoryActor(t)) { t.fleeAt = -1; continue; }
            if (t.ped.isRagdoll) { t.fleeAt = now + 0.4; continue; }
            t.fleeAt = -1;
            try { t.ped.Task.ClearAll(); t.ped.Task.FleeFromChar(me); } catch { }
        }
    }

    // ------------------------------------------------------------------ kill camera
    void MaybeKillCam(Trk t, Ped me, int zone)
    {
        if (!EnableKillCam || kcOn || otherCam || !t.ped.Exists() || me.isInVehicle()) return;      // (r1202: not over a mission's camera)
        if (now - lastKillCam < KillCamCooldown) return;
        if (now - t.armedSeen > 4.0 && !t.hostile) return;     // only people who were a threat
        if (t.dist < KillCamMinDist || t.dist > 70f) return;
        bool lastOne = true;
        foreach (Trk o in live) if (o != t && !o.dead && o.hostile && o.dist < 45f && o.ped.Exists() && !o.ped.isDead) { lastOne = false; break; }
        if (!lastOne && zone != Z_KILL && !shotFocus) return;   // mid-fight: only the clean ones
        if (!lastOne && rng.NextDouble() > KillCamChance) return;
        StartKillCam(t.ped, me);
    }

    void StartKillCam(Ped victim, Ped me)
    {
        Vector3 v = victim.GetBonePosition(Bone.Spine3); v.Z += 0.18f;
        Vector3 c = gamePos; Vector3 n = Sub(v, c); float dist = Len(n);
        if (dist < 2.5f) return;
        n = Norm(n);
        Vector3 side = Norm(new Vector3(n.Y, -n.X, 0f)); float sgn = rng.Next(2) == 0 ? 1f : -1f;
        float back = Math.Min(3.2f, dist * 0.5f);
        // on the line the shot travelled (known to be clear), a little off to one side
        kcPos = Add(Add(v, n, -back), side, sgn * 0.42f); kcPos.Z += 0.08f;
        kcDrift = new Vector3(side.X * sgn * 0.16f, side.Y * sgn * 0.16f, 0.03f);
        kcLook = v; kcVictim = victim; kcEnd = now + KillCamSeconds; kcOn = true; lastKillCam = now;
        if (aimCamOn) { CamOff(aimCam); aimCamOn = false; }
        if (killCam == 0 || !Function.Call<bool>("DOES_CAM_EXIST", killCam)) killCam = NewCam();
        CamSet(killCam, kcPos, DirToRot(Norm(Sub(kcLook, kcPos))), 40f); CamOn(killCam);
        kcSetInv = false; try { if (!testGod) { me.Invincible = true; kcSetInv = true; } } catch { }   // nobody shoots Niko dead while the camera is away
        Log("killcam on, dist " + F(dist));
    }

    void UpdateKillCam(Ped me, float dt)
    {
        if (now >= kcEnd || kcVictim == null || !kcVictim.Exists()) { EndKillCam(); return; }
        kcPos = Add(kcPos, kcDrift, dt);
        Vector3 v = kcVictim.GetBonePosition(Bone.Spine3); v.Z += 0.18f;
        kcLook = new Vector3(Ease(kcLook.X, v.X, 5f, dt), Ease(kcLook.Y, v.Y, 5f, dt), Ease(kcLook.Z, v.Z, 5f, dt));
        CamSet(killCam, kcPos, DirToRot(Norm(Sub(kcLook, kcPos))), 40f - 4f * (float)(1.0 - (kcEnd - now) / KillCamSeconds));
    }

    void EndKillCam()
    {
        if (!kcOn) return;
        kcOn = false; lastKillCam = now;
        try { if (killCam != 0) CamOff(killCam); } catch { }
        if (kcSetInv) { try { Player.Character.Invincible = false; } catch { } kcSetInv = false; }
        dolly = 0f; zoom = 1f;
        Log("killcam off");
    }

    // ------------------------------------------------------------------ weapon wheel
    // the weapon pictures packed in gunplay.wtd (tools\make_art.py): the base game's, and the episodes' own ones
    // (type numbers = 20 + EPISODIC_n of their WeaponInfo.xml). Anything else is drawn as its name, never as a texture
    // the file does not have (GET_TEXTURE then gives a white square).
    static readonly int[] IconsBase = { 0, 1, 2, 3, 4, 5, 7, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18 };
    static readonly int[] IconsE1 = { 2, 11, 21, 22, 24, 26, 27, 28 };           // The Lost and Damned
    static readonly int[] IconsE2 = { 9, 21, 29, 30, 31, 32, 33, 34, 35, 36 };   // The Ballad of Gay Tony
    int episode = -1, epForce = -1, iconPage; int[] pageTex; string[] pageName; Dictionary<int, int> wfake = new Dictionary<int, int>();
    int Episode()
    {
        if (epForce >= 0) return epForce;
        try { return Function.Call<int>("GET_CURRENT_EPISODE"); } catch { return 0; }
    }
    static string IconName(int ep, int t)
    {
        if (ep == 1 && Array.IndexOf(IconsE1, t) >= 0) return "gp_e1w" + t;
        if (ep == 2 && Array.IndexOf(IconsE2, t) >= 0) return "gp_e2w" + t;
        return Array.IndexOf(IconsBase, t) >= 0 ? "gp_w" + t : null;
    }
    // IV6 shared weapons. An EPISODIC number alone is ambiguous. Query only a known
    // wheel/trunk type and only when its model is installed. No streaming requests.
    static string SharedWeaponModel(int t)
    {
        switch (t)
        {
            case 21: return "w_e1_glauncher";      // both episodes have a type 21
            case 22: return "w_e1_sweeper";
            case 24: return "w_e1_cuehalf";
            case 26: return "w_e1_sawnoff";
            case 27: return "w_e1_cz75";
            case 28: return "w_e1_pipebomb";
            case 29: return "w_e2_44amag";
            case 30: return "w_e2_aa12_exp";
            case 31: return "w_e2_aa12";
            case 32: return "w_e2_p90";
            case 33: return "w_e2_uzi";
            case 34: return "w_e2_m249";
            case 35: return "w_e2_dsr1";
            case 36: return "w_e2_stickybomb";
            default: return null;
        }
    }
    static string EquippedIcon(int ep, int t)
    {
        string standard = IconName(ep, t);
        if (t != 21 && standard != null) return standard;
        string expected = SharedWeaponModel(t);
        if (expected == null) return standard;
        try
        {
            // Stored trunk entries may outlive the loader or a campaign change.
            // Never query a donor weapon until this campaign has been registered.
            if (ep < 0 || ep > 2 || MM_Episodes() != ep) return standard;
            int a = new Model(expected).Hash;
            int b = t == 21 ? new Model("w_e2_glauncher").Hash : 0;
            bool hasA = a != 0 && Function.Call<bool>("IS_MODEL_IN_CDIMAGE", a);
            bool hasB = b != 0 && Function.Call<bool>("IS_MODEL_IN_CDIMAGE", b);
            if (!hasA && !hasB) return standard;
            GTA.Native.Pointer pm = typeof(int);
            Function.Call("GET_WEAPONTYPE_MODEL", t, pm);
            int actual = (int)pm;
            if (hasB && actual == b) return IconName(2, t);
            if (hasA && actual == a) return IconName(t <= 28 ? 1 : 2, t);
        }
        catch { }      // unavailable native: retain the active episode's original behavior
        return standard;
    }
    int WTex(int t)
    {
        string n = epForce >= 0 ? IconName(episode, t) : EquippedIcon(episode, t);
        int h = n == null ? 0 : TexChecked(n);      // blank picture falls back to the name
        if (test && t >= 21) Log("wheel icon ep " + episode + " type " + t + " " + (n ?? "text") + " handle " + h);
        return h;
    }

    static string WName(int t)
    {
        switch (t)
        {
            case 21: return "GRENADE LAUNCHER"; case 22: return "ASSAULT SHOTGUN"; case 24: return "BROKEN POOL CUE";
            case 26: return "SAWED-OFF SHOTGUN"; case 27: return "AUTOMATIC 9MM"; case 28: return "PIPE BOMBS"; case 29: return ".44 PISTOL";
            case 30: return "EXPLOSIVE SHOTGUN"; case 31: return "AUTO SHOTGUN"; case 32: return "ASSAULT SMG"; case 33: return "GOLD SMG";
            case 34: return "LIGHT MACHINE GUN"; case 35: return "ADVANCED SNIPER"; case 36: return "STICKY BOMBS";
            case 0: return "UNARMED"; case 1: return "BASEBALL BAT"; case 2: return "POOL CUE"; case 3: return "KNIFE";
            case 4: return "GRENADES"; case 5: return "MOLOTOVS"; case 7: return "PISTOL"; case 9: return "COMBAT PISTOL";
            case 10: return "PUMP SHOTGUN"; case 11: return "COMBAT SHOTGUN"; case 12: return "MICRO-SMG"; case 13: return "SMG";
            case 14: return "ASSAULT RIFLE"; case 15: return "CARBINE RIFLE"; case 16: return "COMBAT SNIPER"; case 17: return "SNIPER RIFLE";
            case 18: return "ROCKET LAUNCHER";
        }
        return "WEAPON";
    }

    bool WheelInput()
    {
        if (testWheel) return true;
        if (!wheelOn && FlagOn("VI.Menu")) { wkDownAt = -1; return false; }
        bool fg = false;
        try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); fg = pid == myPid; } catch { }
        if (!fg) { wkDownAt = -1; return false; }
        if (WheelKey != 0 && (GetAsyncKeyState(WheelKey) & 0x8000) != 0) return true;
        return PadWheel != 0 && padOk && (pad.buttons & PadWheel) != 0;
    }

    void Tick2(string sound) { try { Function.Call("PLAY_SOUND_FRONTEND", -1, sound); } catch { } }

    // ---- GTA 6's loadout at the trunk (VI Trunk)
    bool lockerOn, lockerInit, lkSel, lkBack, lkStow; int lockerSeenAt, lockerDone; readonly int[] lockType = new int[8], lockAmmo = new int[8], lockTex = new int[8];
    static bool TrunkOpen() { try { object o = AppDomain.CurrentDomain.GetData("VI.Trunk.Open"); return o is bool && (bool)o; } catch { return false; } }
    static void TrunkAct(string act) { try { AppDomain.CurrentDomain.SetData("VI.Trunk.Act", act); AppDomain.CurrentDomain.SetData("VI.Trunk.ActAt", Environment.TickCount); } catch { } }
    // the wheel slot (WSlot order) a gun the trunk takes sits in. (1209, Nexus B8 bannerlordPikeAndShot 12-06: "the SMG is visible
    // to cops but can't be stowed in a trunk or removed") the SMGs (Micro SMG, SMG, TBoGT's Assault / Gold SMG) are stowed too:
    // slot 1. VITrunk keeps them as its "pocket" guns; a stowed SMG leaves his hands, his thigh strap and VI HUD's open carry.
    static int SlotOfType(int t)
    {
        switch (t) { case 12: case 13: case 32: case 33: return 1; case 14: case 15: case 34: return 2; case 16: case 17: case 35: return 3; case 18: case 21: return 4; case 10: case 11: case 22: case 26: case 30: case 31: return 7; }
        return -1;
    }
    void LockerTiles()
    {
        for (int i = 0; i < 8; i++) { lockType[i] = -1; lockAmmo[i] = 0; if (lockTex[i] > 0) { try { Function.Call("RELEASE_TEXTURE", lockTex[i]); } catch { } } lockTex[i] = 0; }
        int[] g = null; try { g = AppDomain.CurrentDomain.GetData("VI.Trunk.Guns") as int[]; } catch { }
        if (g == null) return;
        for (int k = 0; k + 1 < g.Length; k += 2)
        {
            int sl = SlotOfType(g[k]); if (sl < 0 || wType[sl] >= 0 || lockType[sl] >= 0) continue;
            lockType[sl] = g[k]; lockAmmo[sl] = g[k + 1]; lockTex[sl] = WTex(g[k]);
        }
    }
    void LockerKeys(Ped me, bool onFoot, int curType)
    {
        bool sel = KeyHeld(0x0D) || KeyHeld(0x45) || (padOk && (pad.buttons & 0x1000) != 0);
        bool back = KeyHeld(0x08) || KeyHeld(0x1B) || (padOk && (pad.buttons & 0x2000) != 0);
        bool stow = KeyHeld(0x58) || (padOk && (pad.buttons & 0x4000) != 0);
        if (sel && !lkSel && wheelTab == 0 && wheelSel >= 0)
        {
            int t = wType[wheelSel];
            if (t >= 0 && SlotOfType(t) >= 0) { TrunkAct("stow " + t); Tick2("FRONTEND_MENU_SELECT_FORWARD"); }
            else if (t < 0 && lockType[wheelSel] >= 0) { TrunkAct("take " + lockType[wheelSel]); Tick2("FRONTEND_MENU_SELECT_FORWARD"); }
        }
        if (stow && !lkStow) { TrunkAct("stowlong"); Tick2("FRONTEND_MENU_SELECT_FORWARD"); }
        bool leave = (back && !lkBack) || !onFoot || kcOn || !TrunkOpen();
        lkSel = sel; lkBack = back; lkStow = stow;
        if (leave) { lockerOn = false; CloseWheel(me, false); Log("trunk loadout closed"); return; }
        try
        {
            object at = AppDomain.CurrentDomain.GetData("VI.Trunk.DoneAt");
            if (at is int && (int)at != lockerDone)
            {
                // n32: the taken gun's picture and the "in trunk" one were the same texture handle - release every picture first, then load them again
                lockerDone = (int)at; int keep = wheelSel, tab = wheelTab;
                for (int i = 0; i < 8; i++) { if (wTex[i] > 0) { try { Function.Call("RELEASE_TEXTURE", wTex[i]); } catch { } } wTex[i] = 0; if (lockTex[i] > 0) { try { Function.Call("RELEASE_TEXTURE", lockTex[i]); } catch { } } lockTex[i] = 0; }
                OpenWheel(me, curType); wheelSel = keep; wheelTab = tab; LockerTiles();
            }
        }
        catch { }
    }
    void UpdateWheel(Ped me, bool onFoot, int curType, float dt)
    {
        if (!EnableWheel) return;
        try
        {
            object o = AppDomain.CurrentDomain.GetData("VI.Trunk.LoadoutAt");
            if (!lockerInit) { lockerInit = true; lockerSeenAt = o is int ? (int)o : 0; }      // (a request from before this script started is old)
            else if (o is int && (int)o != lockerSeenAt)
            {
                lockerSeenAt = (int)o;
                if (!wheelOn && onFoot && !kcOn) { OpenWheel(me, curType); lockerOn = true; wheelTab = 0; lkSel = lkBack = lkStow = true; LockerTiles(); Log("trunk loadout open"); }
            }
            AppDomain.CurrentDomain.SetData("VI.Trunk.LoadoutOn", lockerOn && wheelOn);
        }
        catch { }
        if (curType > 0 && curType != 41) lastGunType = curType;
        bool wk = WheelInput();
        if (!wheelOn)
        {
            if (wk && !wkPrev) wkDownAt = now;
            if (wk && wkDownAt >= 0 && now - wkDownAt >= WheelHold && onFoot && !kcOn && !TrunkOpen()) { wkDownAt = -1; OpenWheel(me, curType); }
            if (!wk && wkPrev && wkDownAt >= 0)
            {
                // a short tap: put the weapon away, or take the last one out again
                wkDownAt = -1;
                if (curType != 41 && onFoot && !TrunkOpen() && !Game.isGameKeyPressed(GameKey.Aim) && !(padOk && pad.lt > 70))     // (LB is also the shoulder swap while aiming; LOADOUT at a trunk)
                {
                    if (curType > 0) Function.Call("SET_CURRENT_CHAR_WEAPON", me, 0, true);
                    else if (lastGunType > 0 && Function.Call<bool>("HAS_CHAR_GOT_WEAPON", me, lastGunType)) Function.Call("SET_CURRENT_CHAR_WEAPON", me, lastGunType, true);
                }
            }
        }
        else
        {
            int dx = 0, dy = 0;
            try { Pointer mx = typeof(int), my = typeof(int); Function.Call("GET_MOUSE_INPUT", mx, my); dx = (int)mx; dy = (int)my; } catch { }
            wvx += dx / 110f; wvy += dy / 110f;
            if (padOk) { float sx = pad.rx / 32767f, sy = -pad.ry / 32767f; if (sx * sx + sy * sy > 0.2f) { wvx = sx; wvy = sy; } }
            float mag = (float)Math.Sqrt(wvx * wvx + wvy * wvy);
            if (mag > 1f) { wvx /= mag; wvy /= mag; mag = 1f; }
            if (mag > 0.38f)
            {
                int best = -1; float bd = -9f;
                for (int i = 0; i < 8; i++)
                {
                    float l = (float)Math.Sqrt(WX[i] * WX[i] + WY[i] * WY[i]);
                    float d = (wvx * WX[i] + wvy * WY[i]) / l;
                    if (d > bd) { bd = d; best = i; }
                }
                if (best != wheelSel) { wheelSel = best; Tick2("FRONTEND_MENU_HIGHLIGHT_DOWN_UP"); }
            }
            bool tb = EnableItems && (KeyHeld(TabKey) || (PadTab != 0 && padOk && (pad.buttons & PadTab) != 0));
            if (tb && !tabPrev) { wheelTab ^= 1; wheelSel = -1; wvx = wvy = 0f; Tick2("FRONTEND_MENU_HIGHLIGHT_DOWN_UP"); }
            tabPrev = tb;
            bool k1 = EnableItems && KeyHeld(0x31), k2 = EnableItems && KeyHeld(0x32);            // quick slots: 1 = med kit, 2 = body armour
            if (k1 && !q1Prev) UseItem(me, IT_MED);
            if (k2 && !q2Prev) UseItem(me, IT_ARMOUR);
            q1Prev = k1; q2Prev = k2;
            if (lockerOn) LockerKeys(me, onFoot, curType);
            else if (!wk || !onFoot || kcOn) CloseWheel(me, wk ? false : true);
        }
        wkPrev = wk;
    }

    void OpenWheel(Ped me, int curType)
    {
        wheelOn = true; wvx = wvy = 0f; wheelSel = -1; wheelTab = 0; episode = Episode(); theme = ThemeNow();
        for (int i = 0; i < 8; i++) iTex[i] = TexChecked("gp_i" + i);      // (1209) never a blank (white) picture
        for (int i = 0; i < 8; i++)
        {
            wType[i] = -1; wClip[i] = 0; wAmmo[i] = 0; wTex[i] = 0;
            try
            {
                GTA.value.Weapon w = me.Weapons.inSlot(WSlot[i]);
                if (w != null && w.isPresent && (int)w.Type != 41) { wType[i] = (int)w.Type; wAmmo[i] = w.Ammo; if (i != 5 && i != 6) wClip[i] = w.AmmoInClip; }
            }
            catch { }
            if (i == 6 && wType[i] < 0) wType[i] = 0;                 // nothing in the melee slot: his fists
            if (wfake.ContainsKey(i)) { wType[i] = wfake[i]; wAmmo[i] = 99; wClip[i] = 9; }      // (test: any type number in a slot)
            if (wType[i] >= 0) { wTex[i] = WTex(wType[i]); if (wType[i] == curType) wheelSel = i; }
        }
        if (wheelSel < 0 && curType == 0) wheelSel = wType[6] == 0 ? 6 : -1;
        wheelCur = wheelSel;      // the weapon in his hands: its tile keeps a soft glow (GTA 6)
        // cover is switched off while the wheel is open (Q / RB switch its tabs and are the cover buttons too) - but not when
        // he is already in cover: that pulled him out of it (Nexus: stonem09, "selecting a weapon from the weapon menu causes
        // you to leave cover")
        bool inCov = false; try { inCov = Function.Call<bool>("IS_PED_IN_COVER", me); } catch { }
        try { Function.Call("SET_GAME_CAMERA_CONTROLS_ACTIVE", false); if (!inCov) Function.Call("SET_PLAYER_CAN_USE_COVER", Player, false); wheelCamOff = true; } catch { }
        if (dbg && inCov) Log("wheel opened in cover");
        Tick2("FRONTEND_MENU_SELECT_FORWARD");
        if (dbg) Log("wheel open, episode " + episode + ": " + wType[0] + " " + wType[1] + " " + wType[2] + " " + wType[3] + " " + wType[4] + " " + wType[5] + " " + wType[6] + " " + wType[7] + " sel " + wheelSel);
    }

    // a weapon change: forcing the new gun into the hand while the aim task runs leaves the old gun's aim pose (a
    // rifle held out one-armed like a pistol), so while aiming the game makes the change itself
    void PickWeapon(Ped me, int type)
    {
        bool aiming = Game.isGameKeyPressed(GameKey.Aim) || (padOk && pad.lt > 70);
        bool cover = false; try { cover = Function.Call<bool>("IS_PED_IN_COVER", me); } catch { }
        if (dbg) Log("pick weapon " + type + " aiming " + aiming + " cover " + cover + " mode " + swapMode);
        if (cover) Function.Call("SET_CURRENT_CHAR_WEAPON", me, type, false);      // in cover never forced (forcing it, or clearing his tasks, pulls him out of cover)
        else if (!aiming || swapMode == 0) Function.Call("SET_CURRENT_CHAR_WEAPON", me, type, true);
        else if (swapMode == 1 || StoryActive()) Function.Call("SET_CURRENT_CHAR_WEAPON", me, type, false);
        else
        {
            // the new gun in his hand and his tasks cleared: the game takes the aim again at once with the new gun's
            // own aim animations; for the few frames the aim is gone this camera (and the mirror) stay where they were
            Function.Call("SET_CURRENT_CHAR_WEAPON", me, type, true); Function.Call("CLEAR_CHAR_TASKS_IMMEDIATELY", me);
            if ((aimCamOn && aimT > 0.05f) || aimT > 0.5f) { swapHold = true; swapLeft = false; swapAt = now; }      /* (footcam) not for the foot camera alone */
        }
    }

    void CloseWheel(Ped me, bool apply)
    {
        if (apply && me != null && wheelSel >= 0 && wheelTab == 0 && wType[wheelSel] >= 0)
        {
            PickWeapon(me, wType[wheelSel]);
            if (dbg) Log("wheel pick slot " + wheelSel + " type " + wType[wheelSel]);
        }
        else if (apply && me != null && wheelSel >= 0 && wheelTab == 1 && ISlot[wheelSel] >= 0) UseItem(me, ISlot[wheelSel]);
        for (int i = 0; i < 8; i++) { if (iTex[i] > 0) { try { Function.Call("RELEASE_TEXTURE", iTex[i]); } catch { } iTex[i] = 0; } }
        for (int i = 0; i < 8; i++) { if (wTex[i] > 0) { try { Function.Call("RELEASE_TEXTURE", wTex[i]); } catch { } wTex[i] = 0; } }
        for (int i = 0; i < 8; i++) { if (lockTex[i] > 0) { try { Function.Call("RELEASE_TEXTURE", lockTex[i]); } catch { } lockTex[i] = 0; } lockType[i] = -1; }
        wheelOn = false; testWheel = false; lockerOn = false;
        if (wheelCamOff) { try { Function.Call("SET_GAME_CAMERA_CONTROLS_ACTIVE", true); Function.Call("SET_PLAYER_CAN_USE_COVER", Player, true); } catch { } wheelCamOff = false; }
    }

    // text: centre x, the line's vertical middle y (fractions), size = cap height as a fraction of the screen height
    void Box(float cx, float cy, float w, float h, float t, int r, int g, int b, int a)      // an outline, t = line thickness (fraction of height)
    {
        float tw = t / aspect;
        Rect(cx - w / 2f, cy - h / 2f, w, t, r, g, b, a); Rect(cx - w / 2f, cy + h / 2f - t, w, t, r, g, b, a);
        Rect(cx - w / 2f, cy - h / 2f + t, tw, h - 2f * t, r, g, b, a); Rect(cx + w / 2f - tw, cy - h / 2f + t, tw, h - 2f * t, r, g, b, a);
    }

    // words in the game's bold caps face (font 6), numbers in its HUD numerals (font 4)
    void Txt(string s, float x, float y, float size, int r, int g, int b, int a) { TxtF(6, s, x, y, size, r, g, b, a); }
    // the width (fraction of the screen width) the game will draw this text at, in font 6 at this size; -1 if unknown
    float TxtWidth(string s, float size)
    {
        try
        {
            float sc = size * WheelText / 0.0463f;
            Function.Call("SET_TEXT_FONT", 6); Function.Call("SET_TEXT_SCALE", sc, sc);
            float w = Function.Call<float>("GET_STRING_WIDTH_WITH_STRING", "STRING", s);
            return w > 0f && w < 2f ? w : -1f;
        }
        catch { return -1f; }
    }
    readonly Dictionary<string, float> widthCache = new Dictionary<string, float>();
    float Width(string s, float size)        // measured once per text, size and episode (the episodes have their own fonts)
    {
        string k = s + "|" + size + "|" + episode; float w;
        if (widthCache.TryGetValue(k, out w)) return w;
        w = TxtWidth(s, size);
        if (w < 0f) w = s.Length * size * 0.80f / aspect;      // (no measure: font 6 caps are about 0.8 of their height wide)
        widthCache[k] = w; return w;
    }
    // s in one line if it fits maxW, else two lines split between words (the split that makes the wider line narrowest)
    string[] Wrap(string s, float size, float maxW)
    {
        if (Width(s, size) <= maxW) return new string[] { s };
        string[] best = null; float bw = 9f;
        for (int i = 0; i < s.Length; i++)
        {
            if (s[i] != ' ') continue;
            string l1 = s.Substring(0, i), l2 = s.Substring(i + 1); float m = Math.Max(Width(l1, size), Width(l2, size));
            if (m < bw) { bw = m; best = new string[] { l1, l2 }; }
        }
        return best ?? new string[] { s };
    }
    // the short forms used only when a name cannot fit its slot in two lines
    static string ShortName(string s)
    {
        switch (s)
        {
            case "EXPLOSIVE SHOTGUN": return "EXPL. SHOTGUN"; case "SAWED-OFF SHOTGUN": return "SAWED-OFF"; case "LIGHT MACHINE GUN": return "LMG";
            case "GRENADE LAUNCHER": return "GRENADE L."; case "ADVANCED SNIPER": return "ADV. SNIPER"; case "ROCKET LAUNCHER": return "RPG";
        }
        return s.Length > 10 ? s.Substring(0, 9) + "." : s;
    }
    const float LineGap = 1.45f;      // line pitch, in cap heights
    // centred lines at one fixed size around y; returns how many lines it drew
    int TxtLines(string[] ls, float x, float y, float size, int r, int g, int b, int a)
    {
        float lh = size * LineGap, y0 = y - lh * (ls.Length - 1) * 0.5f;
        for (int i = 0; i < ls.Length; i++) Txt(ls[i], x, y0 + lh * i, size, r, g, b, a);
        return ls.Length;
    }
    // a name inside a slot: fixed size, at most two lines; a short form if even two lines are too wide
    void TxtBox(string s, float x, float y, float size, float maxW, int r, int g, int b, int a)
    {
        string[] ls = Wrap(s, size, maxW); bool fits = true; foreach (string l in ls) if (Width(l, size) > maxW) fits = false;
        if (!fits) ls = Wrap(ShortName(s), size, maxW);
        TxtLines(ls, x, y, size, r, g, b, a);
    }
    void Num(string s, float x, float y, float size, int r, int g, int b, int a) { TxtF(4, s, x, y, size, r, g, b, a); }
    void TxtF(int font, string s, float x, float y, float size, int r, int g, int b, int a)
    {
        if (a <= 0 || s == null || s.Length == 0) return;
        // measured in game: font 6 caps are 0.0463 of the screen height per unit of scale and start 0.19 of their height
        // below the y given; the HUD numerals: 0.0397 and 0.28
        float per = font == 6 ? 0.0463f : 0.0397f, top = font == 6 ? 0.19f : 0.28f;
        float sc = size * WheelText / per;
        Function.Call("SET_TEXT_FONT", font);
        Function.Call("SET_TEXT_SCALE", sc, sc);
        Function.Call("SET_TEXT_COLOUR", r, g, b, a > 255 ? 255 : a);
        Function.Call("SET_TEXT_CENTRE", true);
        Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0);
        Function.Call("SET_TEXT_EDGE", false, 0, 0, 0, 0);
        Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y - size * (0.5f + top) - WheelTextUp, "STRING", s);
    }

    int PropIndex(Ped me, int slot) { try { Pointer p = typeof(int); Function.Call("GET_CHAR_PROP_INDEX", me, slot, p); return (int)p; } catch { return -1; } }

    void UseItem(Ped me, int it)
    {
        try
        {
            if (it == IT_SNACK)
            {
                if (snacks <= 0) return;
                snacks--; foodHeal += 40f; Tick2("FRONTEND_MENU_SELECT_FORWARD");
                try { AppDomain.CurrentDomain.SetData("Gunplay.Ate", "snack@" + DateTime.Now.Ticks); } catch { }      // (GTA 6 bundle: VI Body counts the calories)
            }
            else if (it == IT_DRINK)
            {
                if (drinks <= 0) return;
                drinks--; meter = Math.Min(1f, meter + 0.5f); drinkUntil = now + 90.0; Tick2("FRONTEND_MENU_SELECT_FORWARD");
                try { AppDomain.CurrentDomain.SetData("Gunplay.Ate", "drink@" + DateTime.Now.Ticks); } catch { }
            }
            else if (it == IT_ARMOUR)
            {
                if (armourKits <= 0 || me.Armor >= 100) return;
                Function.Call("ADD_ARMOUR_TO_CHAR", me, 100); armourKits--;
            }
            else if (it == IT_MED)
            {
                Pointer ph = typeof(int); Function.Call("GET_CHAR_HEALTH", me, ph); int h = (int)ph;
                if (medKits <= 0 || h >= 200) return;
                Function.Call("SET_CHAR_HEALTH", me, Math.Min(200, h + 60)); medKits--;
            }
            else if (it == IT_HAT || it == IT_GLASSES)
            {
                int slot = it == IT_HAT ? 0 : 1, cur = PropIndex(me, slot);
                if (cur >= 0) { if (it == IT_HAT) hatIdx = cur; else glassIdx = cur; Function.Call("CLEAR_CHAR_PROP", me, slot); }
                else { int want = it == IT_HAT ? hatIdx : glassIdx; Function.Call("SET_CHAR_PROP_INDEX", me, slot, want >= 0 ? want : 0); }
            }
            else if (it == IT_TORCH) torchOn = !torchOn;
            else if (it == IT_GLOVES)
            {
                if (GloveCount(me) < 2) { Log("item GLOVES: this character has no gloves"); return; }
                int g = GloveOn(me) ? 0 : 1; Function.Call("SET_CHAR_COMPONENT_VARIATION", me, 4, g, 0); glovesWanted = g;
            }
            Tick2("FRONTEND_MENU_SELECT_FORWARD"); SaveState();
            Log("item " + IName[it] + ": kits " + armourKits + "/" + medKits + " hat " + PropIndex(me, 0) + " glasses " + PropIndex(me, 1) + " torch " + torchOn);
        }
        catch (Exception ex) { Log("item: " + ex.Message); }
    }

    // the gloves: the hand component (4) of the player's model; Niko has two (bare hands, fingerless gloves)
    static int GloveCount(Ped me) { try { return Function.Call<int>("GET_NUMBER_OF_CHAR_DRAWABLE_VARIATIONS", me, 4); } catch { return 0; } }
    static bool GloveOn(Ped me) { try { return Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION", me, 4) == 1; } catch { return false; } }

    void DrawTorch(Ped me)          // a light held out in front of him (where he aims, when he aims)
    {
        Vector3 c = me.GetBonePosition(Bone.Spine3); Vector3 d = aimT > 0.5f ? gameDir2 : me.Direction;
        Function.Call("DRAW_LIGHT_WITH_RANGE", c.X + d.X * 1.8f, c.Y + d.Y * 1.8f, c.Z + d.Z * 1.8f + 0.25f, 255, 244, 214, TorchRange, TorchPower);
    }

    string StateFile { get { return Path.Combine(gameDir, "scripts\\Gunplay.state"); } }
    void LoadState()
    {
        try
        {
            if (!File.Exists(StateFile)) return;
            foreach (string ln in File.ReadAllLines(StateFile))
            {
                int eq = ln.IndexOf('='); if (eq < 1) continue; int v; if (!int.TryParse(ln.Substring(eq + 1).Trim(), out v)) continue;
                switch (ln.Substring(0, eq).Trim()) { case "armour": armourKits = v; break; case "med": medKits = v; break; case "hat": hatIdx = v; break; case "glasses": glassIdx = v; break; case "gloves": glovesWanted = v; break; case "snack": snacks = v; break; case "drink": drinks = v; break; }
            }
        }
        catch { }
    }
    void SaveState() { try { File.WriteAllText(StateFile, "armour=" + armourKits + "\r\nmed=" + medKits + "\r\nhat=" + hatIdx + "\r\nglasses=" + glassIdx + "\r\ngloves=" + glovesWanted + "\r\nsnack=" + snacks + "\r\ndrink=" + drinks + "\r\n"); } catch { } }

    void FoodTick(Ped me, float dt)
    {
        if (foodHeal > 0f)
        {
            float add = Math.Min(foodHeal, 7f * dt); foodHeal -= add; healFrac += add;
            int whole = (int)healFrac;
            if (whole > 0)
            {
                healFrac -= whole;
                try { Pointer ph = typeof(int); Function.Call("GET_CHAR_HEALTH", me, ph); int h = (int)ph; if (h >= 200) foodHeal = 0f; else Function.Call("SET_CHAR_HEALTH", me, Math.Min(200, h + whole)); } catch { foodHeal = 0f; }
            }
        }
        // the game's own food: a small price paid and his health going up at once = he bought something to eat / drink
        int money = -1, hp = -1;
        try { money = Player.Money; Pointer ph = typeof(int); Function.Call("GET_CHAR_HEALTH", me, ph); hp = (int)ph; } catch { return; }
        bool inCar = false; try { inCar = me.isInVehicle(); } catch { }
        // (health can go up just before or just after the money goes: compare with the lowest health of the last 2 s)
        // (2026-11-29 x48: the purchase animation takes the controls ~3 s and this tick stops (Frame: CanControlCharacter);
        // the window had then run out and started again AT the new health - no purchase was ever seen. The health of the
        // tick before stays in the window)
        int hpBefore = hpPrevTick; hpPrevTick = hp;
        if (hpLow < 0 || hp < hpLow || now - hpLowAt > 2.0) { hpLow = hpBefore >= 0 ? Math.Min(hp, hpBefore) : hp; hpLowAt = now; }
        if (buyMoney >= 0 && !inCar)
        {
            int paid = buyMoney - money;
            if (paid >= 1 && paid <= 20) { buyPaid = paid; buyWatchUntil = now + 2.0; buyHealth = hpLow; }
            if (now < buyWatchUntil && buyHealth >= 0 && hp > buyHealth + 4 && foodHeal <= 0f)
            {
                buyWatchUntil = -99;
                if (buyPaid <= 1) { if (drinks < FoodMax) { drinks++; Say2("+1 energy drink (" + drinks + " on you)"); } }
                else if (snacks < FoodMax) { snacks++; Say2("+1 snack (" + snacks + " on you)"); }
                SaveState(); Log("bought food the game's way: paid $" + buyPaid + ", health " + buyHealth + " -> " + hp + " (snacks " + snacks + ", drinks " + drinks + ")");
            }
        }
        buyMoney = money;
    }
    void Say2(string s)
    {
        try { object al = AppDomain.CurrentDomain.GetData("VIHud.Alive"); if (al is int && Math.Abs(unchecked(Environment.TickCount - (int)al)) < 2000) { AppDomain.CurrentDomain.SetData("VI.Notice", "FOOD|" + s); AppDomain.CurrentDomain.SetData("VI.NoticeAt", Environment.TickCount); return; } } catch { }
        try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", s, 2500, 1); } catch { }
    }
    void CheckRestock()             // saving at a safehouse refills what he carries
    {
        bool sv = false; try { sv = Function.Call<bool>("DID_SAVE_COMPLETE_SUCCESSFULLY"); } catch { }
        if (!saveInit) { saveInit = true; savePrev = sv; return; }
        if (sv && !savePrev && (armourKits < ItemMax || medKits < ItemMax)) { armourKits = Math.Max(armourKits, ItemMax); medKits = Math.Max(medKits, ItemMax); SaveState(); Log("kits restocked (game saved)"); }
        if (Food && sv && !savePrev && (snacks < 2 || drinks < 2)) { snacks = Math.Max(snacks, 2); drinks = Math.Max(drinks, 2); SaveState(); Log("food restocked from the fridge (game saved)"); }
        savePrev = sv;
    }

    bool wheelDbg, wheelRidSaid; double wheelDbgAt;
    void DrawWheel(Ped me, int hp)
    {
        float a = wheelT; int A = (int)(255 * a);
        // (1.2, his note: "when you open the weapon wheel, the minimap should be hidden by default to stop the items from overlapping")
        // VI HUD's minimap reads this (VIMinimap.cs WheelOpen): the wheel as drawn, however it was opened - Tab, LB, in a car, a toggle.
        // It guessed from the keys before, and missed every way but a held Tab / LB on foot. 0 = the wheel is open, keep the map.
        try { AppDomain.CurrentDomain.SetData("VI.WheelOpen", WheelHidesMap ? (Environment.TickCount | 1) : 0); } catch { }
        if (wheelDbg && now > wheelDbgAt) { wheelDbgAt = now + 0.4; Log("wheel draw: a " + F(a) + " rid " + ScreenRid() + " aspect " + F(aspect) + " dot " + tDot + " grad " + tGrad + " vig " + tVig + " tab " + wheelTab + " sel " + wheelSel + " blur " + WheelBlur + " vihud " + viHud + " phone " + PhoneOut() + " freed " + hudFreed + " help " + Function.Call<bool>("IS_HELP_MESSAGE_BEING_DISPLAYED")); }
        const float cx = 0.5f, cy = 0.49f, px = 1f / 1080f;
        if (!Backdrop(a))      // GTA 6 blurs the world (VI HUD's backdrop); without VI HUD it is darkened
        {
            Rect(0f, 0f, 1f, 1f, 10, 10, 12, (int)(150 * a));
            Spr2(tVig, 0.5f, 0.5f, 1.04f, 1.04f, 0, 0, 0, (int)(190 * a));
        }
        // (1207, Nexus: "the wheel does not appear after I load another save - the slow motion and its sound are there") the
        // backdrop is a native call (MM_Backdrop) that binds VI HUD's own render target for its pass; after a save load the
        // target it leaves bound is a stale one, and every sprite drawn after it went nowhere. Ask for the screen again
        // once the backdrop is done, and say so the first time the wheel opens so a log proves where it drew.
        try { Function.Call("SET_TEXT_RENDER_ID", ScreenRid()); } catch { }
        if (!wheelRidSaid) { wheelRidSaid = true; Log("wheel open: drawing on screen render id " + ScreenRid() + ", backdrop " + (WheelBlur && ViHud())); }
        if (EnableBars && !Function.Call<bool>("IS_HELP_MESSAGE_BEING_DISPLAYED")) { float keep = barsT; barsT = a; DrawBars(me, hp); barsT = keep; }
        if (WheelRing) Spr(tCircle, cx, cy, 0.530f, 255, 255, 255, (int)(44 * a));      // (GTA 6 has no ring line)

        // the two tabs, and above them the button that switches between them
        float th = 0.036f, ty = 0.104f, w0 = 0.090f, w1 = 0.066f, gap = 0.002f, x0 = cx - (w0 + w1 + gap) / 2f;
        if (!EnableItems) x0 = cx - w0 / 2f;
        for (int t = 0; t < (EnableItems ? 2 : 1); t++)
        {
            float tx = t == 0 ? x0 : x0 + w0 + gap, twd = t == 0 ? w0 : w1; bool on = wheelTab == t;
            Rect(tx, ty - th / 2f, twd, th, on ? 255 : 26, on ? 255 : 26, on ? 255 : 30, (int)((on ? 245 : 175) * a));
            Txt(t == 0 ? "WEAPONS" : "ITEMS", tx + twd / 2f, ty, 0.0165f, on ? 16 : 255, on ? 16 : 255, on ? 18 : 255, A);
        }
        bool onPad = padOk && (pad.buttons & PadWheel) != 0;
        float kw = 0.022f, kh = 0.026f, ky = 0.064f;
        if (EnableItems) { Rect(cx - kw / 2f, ky - kh / 2f, kw, kh, 235, 235, 235, (int)(230 * a)); Txt(onPad ? "RB" : "Q", cx, ky, 0.0125f, 16, 16, 18, A); }

        float sw = 0.176f / aspect, sh = 0.111f, strip = 0.030f;
        int hat = -1, glasses = -1;
        if (wheelTab == 1) { hat = PropIndex(me, 0); glasses = PropIndex(me, 1); }
        for (int i = 0; i < 8; i++)
        {
            bool sel = i == wheelSel; float k = sel ? 1.05f : 1f;
            float x = cx + WX[i] / aspect, y = cy + WY[i], w = sw * k, h = sh * k;
            int tex = 0; string label = null; bool digits = false, has, spent = false;
            if (wheelTab == 0)
            {
                has = wType[i] >= 0; tex = wTex[i];
                if (has && wType[i] >= 4 && i != 6) { digits = true; label = i == 5 ? wAmmo[i].ToString() : wClip[i] + "  " + Math.Max(0, wAmmo[i] - wClip[i]); }
                if (!has && lockerOn && lockType[i] >= 0) { has = true; tex = lockTex[i]; label = "IN TRUNK"; spent = true; }
            }
            else
            {
                int it = ISlot[i]; has = it >= 0;
                if (has)
                {
                    tex = iTex[it];
                    if (it == IT_SNACK) { label = snacks.ToString(); digits = true; spent = snacks <= 0; }
                    else if (it == IT_DRINK) { label = drinks.ToString(); digits = true; spent = drinks <= 0; }
                    else if (it == IT_ARMOUR) { label = armourKits.ToString(); digits = true; spent = armourKits <= 0; }
                    else if (it == IT_MED) { label = medKits.ToString(); digits = true; spent = medKits <= 0; }
                    else if (it == IT_HAT) label = hat >= 0 ? "ON" : "OFF";
                    else if (it == IT_GLASSES) label = glasses >= 0 ? "ON" : "OFF";
                    else if (it == IT_GLOVES) { if (GloveCount(me) < 2) { label = "N/A"; spent = true; } else label = GloveOn(me) ? "ON" : "OFF"; }
                    else label = torchOn ? "ON" : "OFF";
                }
            }
            if (sel)
            {
                Rect(x - w / 2f, y - h / 2f, w, h, 222, 222, 222, (int)(38 * a));      // (1207d) GTA 6 keeps the selected tile frosted (w_145), just lighter than the rest - not a white block
                Spr2(tGrad, x, y, w, h, 255, 255, 255, (int)(52 * a));
                int[] gc = theme == 1 ? new int[] { 240, 160, 0 } : theme == 2 ? new int[] { 176, 30, 32 } : theme == 3 ? new int[] { 215, 17, 110 } : episode == 1 ? new int[] { 222, 142, 72 } : episode == 2 ? new int[] { 236, 120, 172 } : new int[] { 159, 201, 166 };      // (1.2 theme v2)
                for (int gi = 0; gi < 5; gi++) Rect(x - w / 2f, y - h / 2f + gi * h * 0.035f, w, h * 0.035f, gc[0], gc[1], gc[2], (int)(a * (110 - gi * 22)));      // GTA 6's glow along the top (pink there, GTA IV's health green here)
            }
            else Rect(x - w / 2f, y - h / 2f, w, h, 54, 54, 58, (int)(122 * a));
            if (has)
            {
                float ih = h * 0.60f, iy = y - (label != null ? strip * k * 0.5f : 0f);
                int tt = wType[i] >= 0 ? wType[i] : lockType[i];
                if (tex > 0 && Pics()) Spr2(tex, x, iy, ih * 2f / aspect, ih, 255, 255, 255, (int)((spent ? 95 : 245) * a));
                else if (wheelTab == 0 && tt >= 0) TxtBox(WName(tt), x, iy, 0.0118f, w * 0.86f, sel ? 22 : 235, sel ? 22 : 235, sel ? 24 : 235, (int)(245 * a));      // no picture for it (or the pictures are blank, 1209): its name      // no picture for it: its name
                if (label != null)
                {
                    float sy = y + h / 2f - strip * k;
                    Rect(x - w / 2f, sy, w, strip * k, 18, 18, 20, (int)(215 * a));
                    if (digits) Num(label, x, sy + strip * k * 0.5f, 0.0150f, 255, 255, 255, A); else Txt(label, x, sy + strip * k * 0.5f, 0.0140f, 255, 255, 255, A);
                }
            }
            // (1207d, w_145) GTA 6 shows empty slots as a plain faint frosted tile - no plus sign
            else Rect(x - w / 2f, y - h / 2f, w, h, 62, 62, 68, (int)(38 * a));
            // (1207d) in his hands: GTA 6's teal arc on the tile's BOTTOM edge (w_145) - drawn here, after the ammo row, or the row covers it
            if (wheelTab == 0 && i == wheelCur && wType[i] >= 0)
            {
                float gb = y + h / 2f;
                for (int gi = 0; gi < 6; gi++) Rect(x - w / 2f, gb - (gi + 1) * h * 0.035f, w, h * 0.035f, theme == 3 ? 81 : 151, theme == 3 ? 109 : 201, theme == 3 ? 162 : 206, (int)(a * (130 - gi * 21)));      // ((1.2 theme v2) TBoGT's BLUE)
            }
            if (sel) Box(x, y, w, h, px * 3f, 255, 255, 255, A); else Box(x, y, w, h, px, 215, 215, 215, (int)(64 * a));
        }

        // centre: what the chosen slot holds
        int s = wheelSel;
        if (s >= 0)
        {
            string n1, n2; bool dim = false;
            // (1207d, GTA 6 frame w_145: the second line is where the item IS - the one he is holding reads IN HAND, not its category)
            if (wheelTab == 0) { if (wType[s] >= 0) { n1 = WName(wType[s]); n2 = s == wheelCur ? "IN HAND" : WKind(wType[s], s); } else if (lockerOn && lockType[s] >= 0) { n1 = WName(lockType[s]); n2 = "IN TRUNK"; } else { n1 = "EMPTY"; dim = true; n2 = WCat[s]; } }
            else { int it = ISlot[s]; if (it >= 0) { n1 = IName[it]; n2 = ICat[it]; } else { n1 = "EMPTY"; n2 = ""; dim = true; } }
            float midW = 2f * ((WX[2] - 0.176f * 0.5f * 1.05f) / aspect - 0.012f);      // between the left and right slots (a chosen one is 5 % bigger), 0.012 clear of each
            // one size for every name: a long one goes onto two lines and the category line moves down with it
            const float NameSize = 0.0240f; string[] nl = Wrap(n1, NameSize, midW);
            float lift = (nl.Length - 1) * NameSize * LineGap * 0.5f;
            TxtLines(nl, cx, cy - 0.008f - lift * 0.4f, NameSize, dim ? 205 : 255, dim ? 205 : 255, dim ? 205 : 255, A);
            Txt(n2, cx, cy + 0.030f + lift * 1.6f, 0.0165f, 200, 200, 200, (int)(230 * a));
        }

        if (lockerOn) DrawLockerHints(a);
        // quick slots (bottom right; the radar has the bottom left): 1 = med kit, 2 = body armour
        float qw = 0.100f / aspect, qh = 0.096f, qy = 0.862f;
        for (int q = 0; q < 2; q++)
        {
            float qx = ViHud() ? (0.084f + q * 0.114f) / aspect : 0.886f + q * (qw + 0.008f); int it = q == 0 ? IT_MED : IT_ARMOUR, n = q == 0 ? medKits : armourKits;
            Rect(qx - qw / 2f, qy - qh / 2f, qw, qh, 54, 54, 58, (int)(122 * a));
            if (iTex[it] > 0) Spr2(iTex[it], qx, qy - strip * 0.5f, qh * 0.56f * 2f / aspect, qh * 0.56f, 255, 255, 255, (int)((n > 0 ? 245 : 95) * a));
            Rect(qx - qw / 2f, qy + qh / 2f - strip, qw, strip, 18, 18, 20, (int)(215 * a));
            Num(n.ToString(), qx, qy + qh / 2f - strip * 0.5f, 0.0150f, 255, 255, 255, A);
            Box(qx, qy, qw, qh, px, 215, 215, 215, (int)(64 * a));
            float hk = 0.026f, hy = qy + qh / 2f + 0.026f;
            Rect(qx - hk / (2f * aspect), hy - hk / 2f, hk / aspect, hk, 235, 235, 235, (int)(230 * a));
            Txt(q == 0 ? "1" : "2", qx, hy, 0.0135f, 16, 16, 18, A);
        }
    }

    void DrawLockerHints(float a)
    {
        int A = (int)(255 * a);
        Txt("Leave when ready", 0.5f, 0.952f, 0.0150f, 235, 235, 235, A);
        bool pad = padOk;
        string act = null;
        if (wheelTab == 0 && wheelSel >= 0) { int t = wType[wheelSel]; if (t >= 0 && SlotOfType(t) >= 0) act = "STOW"; else if (t < 0 && lockType[wheelSel] >= 0) act = "TAKE"; }
        string[] words = { "STOW LONGARMS", act, "BACK" }; string[] keys = { pad ? "X" : "X", pad ? "A" : "E", pad ? "B" : "BKSP" };
        float right = 0.975f, y = 0.952f;
        for (int i = words.Length - 1; i >= 0; i--)
        {
            if (words[i] == null) continue;
            float kh = 0.026f, kw = Math.Max(kh / aspect, Math.Max(0.012f, TxtWidth(keys[i], 0.0120f)) + 0.008f);
            Rect(right - kw, y - kh / 2f, kw, kh, 235, 235, 235, (int)(230 * a)); Txt(keys[i], right - kw / 2f, y, 0.0120f, 16, 16, 18, A);
            float tw = Math.Max(0.03f, TxtWidth(words[i], 0.0150f)); Txt(words[i], right - kw - 0.008f - tw / 2f, y, 0.0150f, 255, 255, 255, A);
            right -= kw + 0.008f + tw + 0.022f;
        }
    }
    void DrawIconPage()          // test: every weapon picture in gunplay.wtd with its name, and one missing one
    {
        if (pageTex == null)
        {
            List<string> ns = new List<string>();
            foreach (int t in IconsBase) ns.Add("gp_w" + t); foreach (int t in IconsE1) ns.Add("gp_e1w" + t); foreach (int t in IconsE2) ns.Add("gp_e2w" + t);
            pageName = ns.ToArray(); pageTex = new int[pageName.Length];
            for (int i = 0; i < pageName.Length; i++) pageTex[i] = Tex(pageName[i]);
        }
        Rect(0f, 0f, 1f, 1f, 40, 44, 52, 255);
        int cols = 7; float cw = 1f / cols, ch = 0.155f;
        for (int i = 0; i <= pageName.Length; i++)
        {
            float x = cw * (i % cols + 0.5f), y = 0.06f + ch * (i / cols + 0.5f);
            Rect(x - cw * 0.46f, y - ch * 0.45f, cw * 0.92f, ch * 0.9f, 60, 64, 74, 255);
            if (i < pageName.Length) { Spr2(pageTex[i], x, y + 0.01f, 0.11f * 2f / aspect, 0.11f, 255, 255, 255, 255); Txt(pageName[i], x, y - ch * 0.38f, 0.0140f, 255, 220, 40, 255); }
            else { Txt("NO PICTURE (TYPE 99)", x, y - ch * 0.38f, 0.0140f, 255, 220, 40, 255); Txt(WName(99), x, y + 0.01f, 0.0118f, 235, 235, 235, 245); }
        }
    }

    void DrawFontPage()          // test: every font at two sizes with reference lines, to measure them
    {
        Rect(0f, 0f, 1f, 1f, 30, 30, 34, 235);
        for (int f = 0; f < 8; f++)
        {
            float y = 0.06f + f * 0.115f;
            Rect(0.02f, y, 0.96f, 1f / 1080f, 255, 0, 0, 255);
            for (int k = 0; k < 2; k++)
            {
                float sc = k == 0 ? 0.35f : 0.70f;
                Function.Call("SET_TEXT_FONT", f); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", 255, 255, 255, 255);
                Function.Call("SET_TEXT_CENTRE", false); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0); Function.Call("SET_TEXT_EDGE", false, 0, 0, 0, 0);
                Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
                Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", k == 0 ? 0.03f : 0.40f, y, "STRING", "F" + f + " WEAPONS Pistol 17 383");
            }
        }
    }

    // ------------------------------------------------------------------ HUD
    // The shoulder swap (ProperCoverandDrive-By) only moves the camera. GunplayMirror.asi mirrors his drawn pose and the gun
    // while this says so; without the plugin (file deleted) the call fails once and that is the end of it.
    void UpdateMirror(Ped me, bool onFoot)
    {
        if (mirBroken) return;
        bool aimCam = aimSide && aimT > 0.5f && onFoot && !kcOn;
        if (aimCam) try { aimCam = !Function.Call<bool>("IS_PED_IN_COVER", me); } catch { }      // cover poses belong to their side of the wall: never mirrored
        if (swapHold) { } else if (!aimCam) mirLeft = false; else if (camSide > 0.06f) mirLeft = true; else if (camSide < -0.06f) mirLeft = false;
        bool on = mirMode == 2 || (mirMode == 1 && mirLeft);
        try
        {
            int addr = PedAddr(me); if (addr == 0) on = false;
            Vector3 p = me.Position; mirState = GM_Set(on ? 1 : 0, addr, mirDbg, p.X, p.Y, p.Z);
            if (dbg && on != mirWas) Log("mirror " + on + " side " + F(camSide) + " state " + mirState.ToString("X")); mirWas = on;
        }
        catch (Exception e) { mirBroken = true; Log("shoulder mirror plugin not loaded (" + e.GetType().Name + "): camera-only swap"); }
    }

    // the game hides its HUD (the setting, a scripted scene with the black borders): no reticle, idle dot or hit ticks either
    void CheckHud()
    {
        if (now < nextHudCheck) return; nextHudCheck = now + 0.1;
        bool off = false, ph = false;
        try { off = !Function.Call<bool>("IS_HUD_PREFERENCE_SWITCHED_ON") || Function.Call<bool>("ARE_WIDESCREEN_BORDERS_ACTIVE"); } catch { }
        if (FlagOn("VI.Cinema")) off = true;      // (2026-12-04) a film camera (IV6Film / FilmKit "hud 0"): no reticle, idle dot or hit ticks in the shot

        hudOff = off; phoneUp = ph;
        if (dbg && off != hudOffWas) Log("hud hidden " + off); hudOffWas = off;
    }

    void DrawHitMarker()         // four ticks over the reticle, for a moment: white = hit, yellow = put down alive, red = killed
    {
        double age = now - hitMarkAt; if (age < 0 || age > HitMarkTime) return;
        float t = (float)(age / HitMarkTime); int a = (int)(255 * (1f - Smooth(0.6f, 1f, t)));
        float size = 64f / 1080f * (1.14f - 0.14f * Clamp01(t * 5f)) * ReticleScale; int tx = tCross2 > 0 ? tCross2 : tCross;
        int cr = hitMarkKind == 2 ? 224 : hitMarkKind == 1 ? 238 : 246, cg = hitMarkKind == 2 ? 44 : hitMarkKind == 1 ? 208 : 246, cb = hitMarkKind == 2 ? 44 : hitMarkKind == 1 ? 52 : 246;
        if (Pics() && tx > 0) { Spr(tx, RetX(), RetY(), size, cr, cg, cb, a); return; }
        // (1209) no picture: four short ticks round the reticle, plain rects
        float o = size * 1080f * 0.22f, l = size * 1080f * 0.12f, w = 1.2f * ReticleScale;
        Dash(-o - l, -w, -o, w, cr, cg, cb, a); Dash(o, -w, o + l, w, cr, cg, cb, a); Dash(-w, -o - l, w, -o, cr, cg, cb, a); Dash(-w, o, w, o + l, cr, cg, cb, a);
    }

    // a kill that completes a few frames after the hit (the people scan drops the dead): watched here until it does
    void CheckPending(Ped me)
    {
        for (int i = pending.Count - 1; i >= 0; i--)
        {
            Trk t = pending[i];
            if (t.dead || now - t.hitTime > 3.5) { t.focusVital=false; pending.RemoveAt(i); continue; }
            bool gone = !t.ped.Exists();
            if (gone) { pending.RemoveAt(i); continue; }
            if (!Down(t.ped)) continue;
            t.dead = true; pending.RemoveAt(i);
            hitMarkAt = now; hitMarkKind = 2; meter = Math.Min(1f, meter + FocusKillGain + (t.focusVital ? FocusVitalGain : 0f));
            Log("kill (after the hit) key " + t.key + " zone " + t.zone);
            if (!gone) MaybeKillCam(t, me, t.zone);
        }
    }

    bool AimOnPed()              // is the aim line on somebody's body?
    {
        foreach (Trk t in live)
        {
            if (t.dead || t.dist > 70f || !t.ped.Exists()) continue;
            try { if (Function.Call<bool>("IS_PLAYER_FREE_AIMING_AT_CHAR", Player, t.ped) || Function.Call<bool>("IS_PLAYER_TARGETTING_CHAR", Player, t.ped)) return true; } catch { }      /* the game's own answer first */ Vector3 c = Sub(t.ped.Position, gamePos); float tc = Dot(c, gameDir2); if (tc < 0.5f) continue;
            if (Len(Sub(c, new Vector3(gameDir2.X * tc, gameDir2.Y * tc, gameDir2.Z * tc))) > 1.3f) continue;
            for (int i = 0; i < AB.Length; i++)
            {
                Vector3 v = Sub(t.ped.GetBonePosition(AB[i]), gamePos); float tv = Dot(v, gameDir2); if (tv < 0.3f) continue;
                if (Len(Sub(v, new Vector3(gameDir2.X * tv, gameDir2.Y * tv, gameDir2.Z * tv))) < 0.30f) return true;
            }
        }
        return false;
    }

    void RectPx(float x0, float y0, float x1, float y1, int r, int g, int b, int a)      // a rectangle given in pixels of a 1080-line screen around the screen centre, snapped to this screen's pixels
    {
        float sc = resH / 1080f, cx = resW / 2f, cy = resH / 2f;
        float ax = (float)Math.Round(cx + x0 * sc), bx = (float)Math.Round(cx + x1 * sc), ay = (float)Math.Round(cy + y0 * sc), by = (float)Math.Round(cy + y1 * sc);
        if (bx <= ax) bx = ax + 1f; if (by <= ay) by = ay + 1f;
        Rect(ax / resW, ay / resH, (bx - ax) / resW, (by - ay) / resH, r, g, b, a);
    }
    void Dash(float x0, float y0, float x1, float y1, int r, int g, int b, int al)       // a dash with its dark edge
    {
        x0 += retDX; x1 += retDX; y0 += retDY - retUp; y1 += retDY - retUp;      /* (1209 B10) on the game's aim ray */ RectPx(x0 - 1f, y0 - 1f, x1 + 1f, y1 + 1f, 12, 12, 16, (int)(al * 0.6f));
        RectPx(x0, y0, x1, y1, r, g, b, al);
    }

    // The reticles of GTA 6, measured frame by frame in the 4K footage (sizes in pixels of a 1080-line screen):
    //   handguns   three dashes - left, right and below. The gap is the spread: wide and faint as the gun comes up, thrown
    //              open by every shot and closed again in a quarter of a second, wider on the move, tighter crouched
    //   SMGs       the same with a centre dot (also the drive-by reticle)
    //   rifles     a dot. Over a person a ring drops in around it, large and faint, and closes to a tight circle;
    //              automatic fire pushes the ring out and it drifts back. In Focus: the dot in a tight ring
    //   shotguns   two arcs, thrown apart by the shot (faint for a moment) and drifting back over half a second
    // While the hit ticks show, the reticle steps back; a yellow tick runs its colour through it.
    bool InCover(Ped me) { if (now < coverCheckAt) return coverNow; coverCheckAt = now + 0.2; coverNow = false; try { coverNow = Function.Call<bool>("IS_PED_IN_COVER", me); } catch { } return coverNow; }
    double coverCheckAt; bool coverNow;
    // (1207b measured, 1209 drawn - Nexus B10 12-06: "with other weapons the shots go in another direction when the reticle
    // appears") The game fires along its OWN camera's aim ray. The picture is OUR camera: GTA 6's walking camera (behind,
    // beside and pitched differently from the game's: Near is 4 deg lower), the blend from it into the aim view while aim
    // comes up (the moment the reticle appears - aimT eases in over ~0.3 s), and the recoil's climb, which turns our camera
    // and not the game's aim (1207e: up to 7 deg under automatic fire). The screen centre is where the bullets go only once
    // the aim view has fully taken over and the recoil has settled. So the reticle, its idle dot and the hit ticks are drawn
    // where the game's aim ray lands on our picture: at the first person on that ray (0.8 m), else 30 m down it.
    float retDX, retDY, retDepth = 30f, camFootW; bool retLog, ReticleOnAim = true, NearRay = true; double retLogAt;      // px of a 1080-line screen, + = right / down
    void AimOffset(bool onFoot, float dt)
    {
        retDX = 0f; retDY = 0f;
        if (!ReticleOnAim || !onFoot || otherCam || kcOn) return;      // a mission's camera / the kill cam: their picture is not ours to correct
        try
        {
            float depth = 30f;
            foreach (Trk t in live)
            {
                Vector3 tp0; if (t.dead || t.dist > 90f) continue;
                if (NearRay && now - t.seen < 0.25)
                {   // (25 Dec) where the look round saw him, a moment ago: more than 12 m off the ray or its depth = he cannot be on it now, no need to ask the game for his place
                    Vector3 c0 = Sub(t.at, gamePos); float t0 = Dot(c0, gameDir2); if (t0 < -11f || t0 > depth + 12f || c0.X * c0.X + c0.Y * c0.Y + c0.Z * c0.Z - t0 * t0 > 144f) continue;
                }
                if (!PedPos(t, out tp0)) continue;
                Vector3 c = Sub(tp0, gamePos); float tc = Dot(c, gameDir2); if (tc < 1f || tc >= depth) continue;
                if (Len(Sub(c, new Vector3(gameDir2.X * tc, gameDir2.Y * tc, gameDir2.Z * tc))) < 0.8f) depth = tc;
            }
            // the depth eases (a person crossing the ray would make the walking camera's parallax jump the reticle)
            retDepth = Math.Abs(retDepth - depth) < 0.05f ? depth : Ease(retDepth, depth, 12f, dt); depth = retDepth;
            float sx, sy, s1; if (!Project(Add(gamePos, gameDir2, depth), out sx, out sy, out s1)) return;
            float dx = (sx - 0.5f) * 1080f * aspect, dy = (sy - 0.5f) * 1080f;
            if (Math.Abs(dx) > 240f || Math.Abs(dy) > 240f) { if (retLog) Log("reticle: the aim ray lands " + F(dx) + " x " + F(dy) + " px off - not our picture, centre kept"); return; }
            if (Math.Abs(dx) < 0.5f) dx = 0f;
            if (Math.Abs(dy) < 0.5f) dy = 0f;
            retDX = dx; retDY = dy;
            if (retLog && now > retLogAt && (aimT > 0.02f || now - lastShot < 0.6)) { retLogAt = now + 0.25; Log("reticle: " + F(dx) + " x " + F(dy) + " px from the centre (aim ray at " + F(depth) + " m, aim " + F(aimT) + ", walking cam " + F(camFootW) + ", recoil " + F(recPitch) + " deg, style " + style + ")"); }
        }
        catch { retDX = 0f; retDY = 0f; }
    }
    void AimScreenLog()
    {
        Log("reticle at the shot: " + F(retDX) + " x " + F(retDY) + " px from the centre (the game's aim ray at " + F(retDepth) + " m, aim " + F(aimT) + ", walking cam " + F(camFootW) + ", recoil " + F(recPitch) + " deg, style " + style + ")");
    }
    float RetX() { return 0.5f + retDX / (1080f * aspect); }
    float RetY() { return 0.5f + (retDY - retUp) / 1080f; }
    // one invisible draw every frame (under the RTX mod a script that drew and then draws nothing can stall): the dot picture
    // while it is real, else a rect of alpha 1 - never a blank picture (1209)
    void KeepAlive()
    {
        if (Pics() && tDot > 0) Function.Call("DRAW_SPRITE", tDot, 0.0005f, 0.0005f, 0.0004f, 0.0004f, 0.0f, 0, 0, 0, 1);
        else Function.Call("DRAW_RECT", 0.0005f, 0.0005f, 0.0004f, 0.0004f, 0, 0, 0, 1);
    }
    // (1207e, GTA 6 recoil) the kick is an impulse into a critically damped spring: the view climbs, walks and settles.
    // ADS keeps 40 % of it (RecAds), a shot out of a sprint is heavier (RecFirst), every value is live from Gunplay.ini.
    void RecoilTick(Ped me, bool shot, float dt)
    {
        if (!RecOn) { recPitch = 0f; recYaw = 0f; recVelP = 0f; recVelY = 0f; return; }
        int i = Math.Max(0, Math.Min(3, style - 1));
        if (shot)
        {
            float speed = 0f; try { speed = Len(me.Velocity); } catch { }
            float ads = 1f - RecAds * Clamp01(aimT);
            bool sprint = speed > 1.6f && now - recLast > 0.6;      // the first shot out of a run is the wild one
            float first = sprint ? RecFirst : 1f;
            float up = RecUp[i] * ads * first;
            float side = RecSide[i] * ads * first * (float)(recRnd.NextDouble() * 2.0 - 1.0);
            recVelP += up * 26f; recVelY += side * 22f;
            recLast = now;
            if (recLog) Log("recoil: " + RecNames[i] + " up " + F(up) + " side " + F(side) + " pitch " + F(recPitch) + " aim " + F(aimT) + " sprint " + sprint);
        }
        float rate = RecRecover[i];
        recVelP += (-recPitch * rate * rate - 2f * rate * recVelP) * dt;
        recVelY += (-recYaw * rate * rate - 2f * rate * recVelY) * dt;
        recPitch += recVelP * dt; recYaw += recVelY * dt;
        if (recPitch > 7f) { recPitch = 7f; if (recVelP > 0f) recVelP = 0f; }
        if (recPitch < -2f) { recPitch = -2f; if (recVelP < 0f) recVelP = 0f; }
        if (recYaw > 5f) recYaw = 5f; if (recYaw < -5f) recYaw = -5f;
        if (Math.Abs(recPitch) < 0.0008f && Math.Abs(recVelP) < 0.05f) { recPitch = 0f; recVelP = 0f; }
        if (Math.Abs(recYaw) < 0.0008f && Math.Abs(recVelY) < 0.05f) { recYaw = 0f; recVelY = 0f; }
    }

    void DrawReticle(int style, bool always)
    {
        float a = always ? 1f : Clamp01(Math.Max(aimT * 1.6f, now - lastShot < 0.6 ? 1f : 0f));
        float k = ReticleScale, PX = 1f / 1080f, since = (float)(now - lastShot);
        if (SimpleDot)
        {
            // one plain dot, its size and strength from Gunplay.ini; turns yellow / red with the hit ticks as the others do
            double hm0 = now - hitMarkAt; bool mk = hm0 >= 0 && hm0 < HitMarkTime;
            int dr = 255, dg = 255, db = 255; if (mk && hitMarkKind == 1) { dr = 238; dg = 208; db = 52; } else if (mk && hitMarkKind == 2) { dr = 226; dg = 58; db = 58; }
            float da = always ? 1f : Math.Max(a, IdleDot ? 0.75f : 0f);
            DotAt(RetX(), RetY(), 0.0112f * k * DotSize, dr, dg, db, (int)(255 * da * DotAlpha));
            return;
        }
        // (1209 B10) every part of the reticle sits where the game's aim ray lands (RetX / RetY, Dash), not at the fixed centre;
        // (1209 white HUD) a part whose picture is not there is drawn as plain rects (DotAt, the arcs' bars) or left out (rings)
        float cx = RetX(), cy = RetY();
        if (IdleDot && !always && a < 1f && style != 3) DotAt(cx, cy, 0.0112f * k, 255, 255, 255, (int)(190 * (1f - a)));
        int al = (int)(255 * a); if (al <= 0 && style != 3) return;
        int r = 255, g = 255, b = 255; double hm = now - hitMarkAt; bool mark = hm >= 0 && hm < HitMarkTime;
        if (mark && hitMarkKind == 1) { r = 238; g = 208; b = 52; }
        float back = mark && hitMarkKind != 1 ? 0.5f : 1f;                           // steps back under the white / red ticks
        float kick = 0.45f + 0.55f * Smooth(0.03f, 0.13f, since);                   // faint for a moment as the shot throws it open
        float aimIn = always ? 0f : 1f - Clamp01(aimT);
        if (style == 4)
        {
            float gap = 29f + 14f * Math.Min(bloom, 1.6f) + 6f * moveT + 9f * aimIn + (mark && hitMarkKind == 1 ? 4f : 0f);
            int aa = (int)(al * kick * back * (0.45f + 0.55f * (1f - aimIn)));
            if (Pics() && tArcL > 0 && tArcR > 0)
            {
                Spr(tArcL, cx - gap * PX * k / aspect, cy, 64f * PX * k, r, g, b, aa);
                Spr(tArcR, cx + gap * PX * k / aspect, cy, 64f * PX * k, r, g, b, aa);
            }
            else { float hb = 10f * k, wb = 1.5f * k, gk = gap * k; Dash(-gk - wb, -hb, -gk + wb, hb, r, g, b, aa); Dash(gk - wb, -hb, gk + wb, hb, r, g, b, aa); }
            return;
        }
        if (style == 3)
        {
            if (focus)
            {
                Spr(tRing, cx, cy, 0.0165f * k, r, g, b, (int)(al * back)); DotAt(cx, cy, 0.0112f * k, r, g, b, al);
                return;
            }
            float drop = onPed ? 19.5f * (float)Math.Exp(-(now - onPedAt) * 9.0) : 0f;         // drops in from 30 px
            float rr = 10.5f + drop + 14.5f * bloom;
            float pres = Math.Max(ringT * Clamp01((float)(now - onPedAt) * 12f + (onPed ? 0f : 1f)), Clamp01(bloom * 2.5f)), ra = pres;
            ra *= 0.5f + 0.5f * (1f - Clamp01((rr - 10.5f) / 22f));                              // the wider, the fainter
            int tx = rr <= 15f ? tRing2 : (rr <= 27f ? tRing3 : tRing4);
            if (!Pics() || tx <= 0) pres = 0f;      // no ring picture: the dot stays instead of fading into a ring that is not drawn
            if (pres < 0.97f) DotAt(cx, cy, 0.0112f * k, r, g, b, (int)(Math.Max(al, IdleDot ? 190 : 0) * (1f - pres)));
            if (ra > 0.02f && pres > 0f)
            {
                float tr = rr <= 15f ? 11.3f : (rr <= 27f ? 27f : 56f), tc = rr <= 15f ? 32f : (rr <= 27f ? 64f : 128f);
                Spr(tx, cx, cy, rr / tr * tc * PX * k, r, g, b, (int)(al * ra * back));
            }
            return;
        }
        // handguns and SMGs: the three dashes
        {
            float gap = ((ducking ? 4.5f : 7f) + 15f * Math.Min(bloom, 1.35f) + 7f * moveT + 14f * aimIn) * k, ln = 11f * k, t0 = -1.4f * k, t1 = 1.6f * k;
            int aa = (int)(al * (style == 2 ? 0.6f + 0.4f * kick : kick) * back * (0.4f + 0.6f * (1f - aimIn)));
            Dash(-gap - ln, t0, -gap, t1, r, g, b, aa); Dash(gap, t0, gap + ln, t1, r, g, b, aa); Dash(t0, gap, t1, gap + ln, r, g, b, aa);
            if (style == 2 || always) DotAt(cx, cy, 0.0100f * k, r, g, b, (int)(al * back));
        }
    }

    void DrawBars(Ped me, int hp)
    {
        int a = (int)(255 * barsT);
        float x = BarsX, y = BarsY, bh = 0.0111f, hw = 0.0958f, gap = 0.0016f;
        float hfrac = Clamp01((hp - 100) / 100f);
        // health: two segments
        Spr(tHeart, x - 0.0102f, y, 0.0245f, 159, 201, 166, a);
        float seg = (hw - gap) / 2f;
        for (int i = 0; i < 2; i++)
        {
            float sx = x + i * (seg + gap), fill = Clamp01(hfrac * 2f - i);
            Rect(sx, y - bh / 2f, seg, bh, 64, 94, 75, (int)(a * 0.62f));
            Rect(sx, y - bh / 2f, seg * fill, bh, 159, 201, 166, a);
        }
        int armour = 0; try { armour = me.Armor; } catch { }
        if (armour > 0) Rect(x, y - bh / 2f - 0.0052f, hw * Clamp01(armour / 100f), 0.0030f, 151, 201, 206, a);
        // Focus: only while it matters
        bool showFocus = EnableFocus && (focus || meter < 0.999f || now - emptyFlash < 1.0);
        if (showFocus)
        {
            float fy = y + 0.0278f, fw = 0.0771f;
            if (now - emptyFlash < 0.6) { int fa = (int)(150 * (1.0 - (now - emptyFlash) / 0.6)); Rect(x - 0.0235f, y - 0.019f, hw + 0.031f, 0.066f, 153, 69, 69, (int)(fa * barsT)); }
            Spr(tEye, x - 0.0102f, fy, 0.0245f, 215, 197, 121, a);
            Rect(x, fy - bh / 2f, fw, bh, 127, 106, 18, (int)(a * 0.62f));
            Rect(x, fy - bh / 2f, fw * Clamp01(meter), bh, 206, 169, 13, a);
        }
    }

    void DrawVitals(Ped me)
    {
        float pulse = 0.88f + 0.12f * (float)Math.Sin(now * 7.0);
        int shown = 0;
        foreach (Trk t in live)
        {
            Vector3 tp0; if (t.dead || t.dist > 55f || !PedPos(t, out tp0) || t.ped.isDead) continue;
            float cx, cy, s1;
            if (!Project(tp0, out cx, out cy, out s1)) continue;
            // people who are a threat, and whoever is near the reticle
            float off = (float)Math.Sqrt((cx - 0.5f) * (cx - 0.5f) * aspect * aspect + (cy - 0.5f) * (cy - 0.5f));
            float pd = 9f; { Bone[] bb = { Bone.Head, Bone.Spine3, Bone.Pelvis, Bone.LeftCalf, Bone.RightCalf }; for (int bi = 0; bi < bb.Length; bi++) { Vector3 v = Sub(t.ped.GetBonePosition(bb[bi]), gamePos); float tv = Dot(v, gameDir2); if (tv < 0.3f) continue; float q = Len(Sub(v, new Vector3(gameDir2.X * tv, gameDir2.Y * tv, gameDir2.Z * tv))); if (q < pd) pd = q; } } float near = 1f - Smooth(0.30f, 0.55f, pd); if (near <= 0.01f) continue;      /* only on the person the aim line is on or right beside */
            if (shown++ >= 8) break;
            // the person stands out of the darkened picture
            { float hx, hy, hm; if (Project(t.ped.GetBonePosition(Bone.Spine), out hx, out hy, out hm)) Spr(tGlow, hx, hy, Math.Max(0.05f, 2.3f * hm), 225, 225, 225, (int)(14 * focusT * near)); }
            if (EnemyLight)
            {
                Vector3 c = t.ped.GetBonePosition(Bone.Spine3); Vector3 toCam = Norm(Sub(viewPos, c));
                Function.Call("DRAW_LIGHT_WITH_RANGE", c.X + toCam.X * 0.9f, c.Y + toCam.Y * 0.9f, c.Z + 0.35f, 214, 206, 255, 1.6f * focusT, 3.2f);
            }
            for (int i = 0; i < VB.Length; i++)
            {
                if (!VDraw[i]) continue;
                float sx, sy, m;
                if (!Project(VitalPos(t.ped, i), out sx, out sy, out m)) continue;
                float size = Math.Max(0.012f, VR[i] * 2.3f * m);
                bool aimed = t.key == aimKey && VZ[i] == aimZone;
                int al = (int)((aimed ? 150 : 105) * focusT * pulse * near);
                int cr = VZ[i] == Z_KILL ? 214 : 232, cg = VZ[i] == Z_KILL ? 54 : 196, cb = VZ[i] == Z_KILL ? 54 : 40;
                Spr(tGlow, sx, sy, size * 1.25f, cr, cg, cb, (int)(al * 0.30f));                    // soft halo
                Spr(tGlow, sx, sy, size * 0.55f, cr, cg, cb, Math.Min(255, al));     // bright core
            }
        }
    }

    // ------------------------------------------------------------------ test hook (only with gunplay_test.txt in the game folder)
    void DrawDebug(Ped me)
    {
        foreach (Trk t in live)
        {
            if (t.dead || !t.ped.Exists() || t.dist > 40f) continue;
            float sx, sy, m; Vector3 hp = VitalPos(t.ped, 0);
            if (Project(hp, out sx, out sy, out m)) Rect(sx - 0.002f, sy - 0.002f * aspect, 0.004f, 0.004f * aspect, 0, 255, 0, 255);
            if (now > nextDbgLog - 0.25 && frame % 30 == 0)
            {
                try
                {
                    Pointer vp = typeof(int); Function.Call("GET_GAME_VIEWPORT_ID", vp);
                    Pointer px = typeof(float), py = typeof(float);
                    Function.Call("GET_VIEWPORT_POSITION_OF_COORD", hp.X, hp.Y, hp.Z, (int)vp, px, py);
                    // (1207c) our Project() gives 0..1 viewport coords, the native gives pixels - log both in pixels so the two can be read at a glance
                    float mpx = sx * 1920f, mpy = sy * 1080f, npx = (float)px, npy = (float)py;
                    Log("proj head mine " + F(sx) + "," + F(sy) + " native " + F(npx) + "," + F(npy) + " px off " + F(Math.Abs(mpx - npx)) + "," + F(Math.Abs(mpy - npy)) + " fov " + F(viewFov) + " aspect " + F(aspect) + " dist " + F(t.dist));
                }
                catch (Exception ex) { Log("native proj: " + ex.Message); }
            }
        }
    }

    int testLook;      // (tests only) the file is read ten times a second: every frame it cost about .12 ms and stood in the script figures
    void TestHook()
    {
        string p = Path.Combine(gameDir, "gunplay_test.txt");
        Steer(); ChordTick(Player.Character); if (rtTapEnd > 0 && now > rtTapEnd) { fkRt = 0; rtTapEnd = -1; } if (padTapEnd > 0 && now > padTapEnd) { fkButtons = (ushort)(fkButtons & ~padTapMask); padTapEnd = -1; }  bool look = unchecked(Environment.TickCount - testLook) >= 100; if (look) testLook = Environment.TickCount; string[] lines = null; if (look) try { using (FileStream fs = new FileStream(p, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) using (StreamReader sr = new StreamReader(fs)) lines = sr.ReadToEnd().Split(new char[] { '\n' }, StringSplitOptions.RemoveEmptyEntries); for (int li = 0; li < lines.Length; li++) lines[li] = lines[li].Trim(); } catch { return; }
        Ped me = Player.Character;
        if (testGod && me != null && me.Exists()) { try { Player.WantedLevel = 0; } catch { } } if (testNoHelp) { try { Function.Call("CLEAR_HELP"); } catch { } }
        if (lines == null) return;
        if (lines.Length < testLines) testLines = 0;      // (a shorter file = a new list)
        for (; testLines < lines.Length; testLines++)
        {
            string ln = lines[testLines].Trim(); if (ln.Length == 0) continue;
            string[] a = ln.Split(' ');
            try
            {
                Log("test: " + ln);
                switch (a[0])
                {
                    case "dbg": dbg = a[1] == "1"; break; case "dbgdraw": dbgDraw = a[1] == "1"; break;
                    case "recoillog": recLog = a[1] == "1"; Log("recoil log " + recLog); break;      // (1207e, test)
                    case "ret": EnableReticle = a[1] == "1"; break; case "lock": LockOn = a[1] == "1"; nextLockSet = 0; break;
                    case "fakeep": lastEp += 10; okSince = -1; offSince = now; break;      // as if the game had switched episodes under this same script
                    case "othercam":      // (r1202) a mission-like script camera 6 m above him, looking down; "othercam 0" ends it
                        if (a.Length < 2 || a[1] != "0") { Vector3 hp = Player.Character.Position; if (testCam == 0 || !Function.Call<bool>("DOES_CAM_EXIST", testCam)) testCam = NewCam(); CamSet(testCam, new Vector3(hp.X, hp.Y - 3f, hp.Z + 6f), new Vector3(-60f, 0f, 0f), 50f); Function.Call("SET_CAM_ACTIVE", testCam, true); Function.Call("SET_CAM_PROPAGATE", testCam, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true); Log("test: other camera " + testCam + " on"); }
                        else if (testCam != 0) { Function.Call("SET_CAM_ACTIVE", testCam, false); Function.Call("SET_CAM_PROPAGATE", testCam, false); Function.Call("ACTIVATE_SCRIPTED_CAMS", false, false); Function.Call("DESTROY_CAM", testCam); Log("test: other camera " + testCam + " off"); testCam = 0; }
                        break;
                    case "stalecam": aimCamOn = false; aimCam = CamHandle("GET_GAME_CAM"); Log("test: aim camera set to the game's own " + aimCam); break;
                    case "firesim": shotSimUntil = now + (a.Length > 1 ? Fl(a[1]) : 0.3); RecoilTick(Player.Character, true, 0.016f); Log("test: fire simulated for " + F((float)(shotSimUntil - now)) + " s (the foot cam hold path, one recoil kick)"); break;      // (1207c, test only; 1207f a simulated shot kicks the view too)
                    case "aim": testAim = a[1] == "1"; Function.Call("SET_PLAYER_FORCED_AIM", Player, testAim); break;
                    case "sdot": SimpleDot = a[1] == "1"; if (a.Length > 2) DotSize = Fl(a[2]); if (a.Length > 3) DotAlpha = Fl(a[3]); Log("simple dot " + SimpleDot + " size " + F(DotSize) + " alpha " + F(DotAlpha)); break;
                    case "fkey": focusTestPress = true; break;
                    case "flevel": if (Fl(a[1]) < 0f) { testFocus = false; focusSkillAt = 0; Log("test: focus level back to VI Skills"); break; } testFocus = true; focusSkill = Math.Max(0, Math.Min(100, (int)Fl(a[1]))); PublishFocusBar(); Log("test: focus level " + focusSkill + ": bar " + F(EffFocusSeconds()) + " s, refill " + F(EffFocusRefillSeconds()) + " s"); break;
                    case "enemyp":     // enemyp <metres in front of HIM (not the camera)>: a ped facing him, standing still
                        {
                            Vector3 d = me.Direction; d.Z = 0f; d = Norm(d);
                            Ped e = World.CreatePed(Add(me.Position, d, Fl(a[1])));
                            if (e == null || !e.Exists()) { Log("no ped"); break; }
                            testPeds.Add(e); e.Heading = me.Heading + 180f; try { e.Task.StandStill(-1); } catch { }
                            Log("enemyp at " + a[1] + " m in front of him");
                        } break;
                    case "meleelock": MeleeLock = a[1] == "1"; lockWas = !lockWas; Log("melee lock-on " + MeleeLock); break;
                    case "hp": { string o = "test peds:"; foreach (Ped tp in testPeds) { try { o += " " + (tp.Exists() ? tp.Health.ToString() : "gone"); } catch { } } bool mc = false; try { mc = Function.Call<bool>("IS_CHAR_IN_MELEE_COMBAT", me); } catch { } Log(o + " | me in melee " + mc + " cover " + InCover(me)); break; }      // as if the Focus key were pressed (goes through the same weapon check)
                    case "fire":       // one shot along the aim line, as the player
                        {
                            Vector3 tgt = Add(gamePos, gameDir2, 60f);
                            Function.Call("FIRE_PED_WEAPON", me, tgt.X, tgt.Y, tgt.Z);     // the clip drops by one: the frame loop takes it from there
                        } break;
                    case "sky": Log("sky: head open " + OpenAbove(me.GetBonePosition(Bone.Head)) + " backOk " + F(backOk) + " dolly " + F(dolly)); break;
                    case "god": testGod = true; me.Invincible = true; Function.Call("SET_MAX_WANTED_LEVEL", 0); break;
                    case "tp": me.Position = new Vector3(Fl(a[1]), Fl(a[2]), Fl(a[3])); if (a.Length > 4) me.Heading = Fl(a[4]); break;
                    case "tpxy": Player.TeleportTo(Fl(a[1]), Fl(a[2])); break;
                    case "face": me.Heading = Fl(a[1]); Function.Call("SET_CAM_BEHIND_PED", me); break;
                    case "time": World.CurrentDayTime = new TimeSpan(int.Parse(a[1]), 0, 0); break;
                    case "weather": World.Weather = (Weather)int.Parse(a[1]); break;
                    case "gun":
                        {
                            GTA.value.Weapon w = a[1] == "shotgun" ? me.Weapons.BasicShotgun : a[1] == "m4" ? me.Weapons.AssaultRifle_M4 : a[1] == "uzi" ? me.Weapons.Uzi : a[1] == "deagle" ? me.Weapons.DesertEagle : me.Weapons.Glock;
                            w.Ammo = 400; PickWeapon(me, (int)w.Type);      // as the wheel does it (Select() forces it into the hand)
                        } break;
                    case "enemy":      // enemy <metres ahead> <side metres> [fight|aim|idle]
                        {
                            Vector3 f = gameDir2; f.Z = 0f; f = Norm(f); Vector3 r = new Vector3(f.Y, -f.X, 0f);
                            Vector3 pos = Add(Add(me.Position, f, Fl(a[1])), r, Fl(a[2]));
                            Ped e = World.CreatePed(pos);
                            if (e == null || !e.Exists()) { Log("no ped"); break; }
                            testPeds.Add(e);
                            e.Heading = me.Heading + 180f;
                            e.Weapons.Glock.Ammo = 999; e.Weapons.Glock.Select();
                            string mode = a.Length > 3 ? a[3] : "aim";
                            if (mode == "fight") e.Task.FightAgainst(me);
                            else if (mode == "aim") { e.BlockPermanentEvents = true; e.Task.AimAt(me, 600000); }
                            else { e.BlockPermanentEvents = true; e.Task.StandStill(600000); }
                            Log("enemy at " + F(pos.X) + "," + F(pos.Y) + "," + F(pos.Z));
                        } break;
                    case "enemyray":   // enemyray <metres> [aim|idle] : a man standing exactly on the aim line
                        {
                            Vector3 pos = Add(gamePos, gameDir2, Fl(a[1])); float rayZ = pos.Z; pos.Z = me.Position.Z;
                            Ped e = World.CreatePed(pos);
                            if (e == null || !e.Exists()) { Log("no ped"); break; }
                            testPeds.Add(e);
                            e.Heading = me.Heading + 180f;
                            e.Weapons.Glock.Ammo = 999; e.Weapons.Glock.Select();
                            e.BlockPermanentEvents = true;
                            if (a.Length > 2 && a[2] == "idle") e.Task.StandStill(600000); else e.Task.AimAt(me, 600000);
                            Log("enemy on the ray at " + F(pos.X) + "," + F(pos.Y) + "," + F(pos.Z) + " ray height above his origin " + F(rayZ - e.Position.Z));
                        } break;
                    case "hitcheck":   // (2026-12-10, tests, Nexus B10) did the shot land: each test man's health (200 = untouched)
                        foreach (Ped e in testPeds) { try { if (!e.Exists()) { Log("hitcheck: a test man is gone"); continue; } Log("hitcheck: test man health " + e.Health + (e.isDead ? " (dead)" : "") + " at " + F(e.Position.DistanceTo(me.Position)) + " m"); } catch { } }
                        break;
                    case "clear": foreach (Ped e in testPeds) { try { if (e.Exists()) e.Delete(); } catch { } } testPeds.Clear(); break;
                    case "focus": if (a[1] == "1") { focus = true; focusAimLost = -1; focusOnAt = now; meter = Math.Max(meter, a.Length > 2 ? Fl(a[2]) : 1f); } else EndFocus(); break;
                    case "meter": meter = Fl(a[1]); break; case "nohelp": testNoHelp = a.Length < 2 || a[1] == "1"; break;      /* filming: the game's tutorial boxes off */
                    case "light": EnemyLight = a[1] == "1"; break;
                    case "set": SetField(a[1], Fl(a[2])); break;
                    case "hitmark": hitMarkAt = now; hitMarkKind = int.Parse(a[1]); break;
                    case "wheel": if (a[1] == "1") { testWheel = true; wkDownAt = now - 1.0; } else testWheel = false; break;   // held / released like the button
                    case "wsel": wheelSel = int.Parse(a[1]); wvx = WX[wheelSel] * 3f; wvy = WY[wheelSel] * 3f; break;
                    case "fonts": fontPage = a[1] == "1"; break;
                    case "icons": iconPage = int.Parse(a[1]); break;
                    case "camlog": camLog = a[1] == "1"; break;
                    case "footlog": footLog = a[1] == "1"; Log("foot log " + (footLog ? "on" : "off")); break;      /* (2026-12-02, test only) */
                    case "foot": FootCam = a[1] == "1"; Log("foot cam " + (FootCam ? "on" : "off")); break;
                    case "footmode": footForce = int.Parse(a[1]); Log("foot cam: test mode " + footForce); break;      /* -1 = follow the game's button */
                    case "footset": { int k = int.Parse(a[1]); FootDist[k] = Fl(a[2]); FootHigh[k] = Fl(a[3]); FootSide[k] = Fl(a[4]); if (a.Length > 5) FootRest[k] = Fl(a[5]); if (a.Length > 6) FootFov = Fl(a[6]); Log("foot cam: set " + k + " dist " + a[2] + " high " + a[3] + " side " + a[4] + (a.Length > 5 ? " rest " + a[5] : "") + (a.Length > 6 ? " fov " + a[6] : "")); } break;
                    case "wheelblur": WheelBlur = a[1] == "1"; Log("test: wheel blur " + WheelBlur); break;
                    case "wheeldbg": wheelDbg = a[1] == "1"; break;
                    case "campitch": Function.Call("SET_GAME_CAM_PITCH", Fl(a[1])); if (a.Length > 2) Function.Call("SET_GAME_CAM_HEADING", Fl(a[2])); Log("test: game camera pitch " + a[1] + (a.Length > 2 ? " heading " + a[2] : "")); break;
                    case "kick": ShotKick = a[1] == "1"; break;
                    case "comps": { string o = "comps:"; for (int q = 0; q < 11; q++) { int nd = -1, cd = -1, ct = -1; try { nd = Function.Call<int>("GET_NUMBER_OF_CHAR_DRAWABLE_VARIATIONS", me, q); cd = Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION", me, q); ct = Function.Call<int>("GET_CHAR_TEXTURE_VARIATION", me, q); } catch { } o += " " + q + ":" + cd + "/" + nd + "t" + ct; } Log(o); } break;
                    case "comp": { bool ok = false; try { ok = Function.Call<bool>("IS_CHAR_COMPONENT_VARIATION_VALID", me, int.Parse(a[1]), int.Parse(a[2]), a.Length > 3 ? int.Parse(a[3]) : 0); } catch { } Log("comp " + a[1] + " " + a[2] + " valid " + ok); Function.Call("SET_CHAR_COMPONENT_VARIATION", me, int.Parse(a[1]), int.Parse(a[2]), a.Length > 3 ? int.Parse(a[3]) : 0); } break;
                    case "giveep": Function.Call("GIVE_WEAPON_TO_CHAR", me, int.Parse(a[1]), a.Length > 2 ? int.Parse(a[2]) : 300, false); break;      // (test: any weapon type, e.g. the episodes' ones)
                    case "gunt": PickWeapon(me, int.Parse(a[1])); break;
                    case "ep": epForce = int.Parse(a[1]); break;                       // (test: draw the wheel as in episode 1 / 2; -1 = the real one)
                    case "wfake": wfake.Clear(); for (int q = 1; q + 1 < a.Length; q += 2) wfake[int.Parse(a[q])] = int.Parse(a[q + 1]); break;      // (test: wfake <slot> <type> ... | wfake = none)
                    case "trace": trace = int.Parse(a[1]); break; case "steer": if (a.Length > 1 && a[1] == "off") { steerPed = null; fkRx = 0; fkRy = 0; } else { steerBone = a.Length > 1 && a[1] == "heart" ? Bone.Spine3 : a.Length > 1 && a[1] == "arm" ? Bone.RightForearm : a.Length > 1 && a[1] == "leg" ? Bone.RightCalf : Bone.Head; steerPed = testPeds.Count > 0 ? testPeds[testPeds.Count - 1] : null; steerCheck = now + 0.5; steerEx = 9f; steerEy = 9f; FakePadOn(); Log("steer on " + (steerPed != null)); } break; case "car": { Vehicle v = World.CreateVehicle(new Model("ADMIRAL"), Add(me.Position, me.Direction, 4f)); if (v != null && v.Exists()) { me.WarpIntoVehicle(v, VehicleSeat.Driver); testCar = v; Log("in a car"); } } break; case "bike": { Vehicle v = World.CreateVehicle(new Model(a.Length > 1 ? a[1] : "PCJ"), Add(me.Position, me.Direction, 4f)); if (v != null && v.Exists()) { me.WarpIntoVehicle(v, VehicleSeat.Driver); testCar = v; Log("on a bike"); } } break;      /* (2026-12-02: test only - the phone on a bike) */ case "out": if (testCar != null && testCar.Exists()) { me.Position = Add(testCar.Position, new Vector3(0f, 0f, 1f), 2.5f); testCar.Delete(); testCar = null; } break;
                    case "mcam": mcam = a[1] == "1"; break;
                    case "swapmode": swapMode = int.Parse(a[1]); break;
                    case "rttap": fkRt = 255; rtTapEnd = now + (a.Length > 1 ? int.Parse(a[1]) : 90) / 1000.0; break;      /* one pull of the right trigger */ case "padtap": padTapMask = (ushort)int.Parse(a[1], NumberStyles.HexNumber); fkButtons |= padTapMask; padTapEnd = now + int.Parse(a[2]) / 1000.0; FakePadOn(); break;      case "pad":        // pad <buttons hex> [lt] [rt] [rx] [ry]   |   pad off      (the synthetic controller)
                        if (a[1] == "off") FakePadOff();
                        else
                        {
                            fkButtons = (ushort)int.Parse(a[1], NumberStyles.HexNumber); fkLt = a.Length > 2 ? byte.Parse(a[2]) : (byte)0; fkRt = a.Length > 3 ? byte.Parse(a[3]) : (byte)0;
                            fkRx = a.Length > 4 ? (short)(Fl(a[4]) * 32767f) : (short)0; fkRy = a.Length > 5 ? (short)(Fl(a[5]) * 32767f) : (short)0; fkLy = a.Length > 6 ? (short)(Fl(a[6]) * 32767f) : (short)0;
                            FakePadOn();
                        }
                        break;
                    // (1209 tests) retlog 1 = the reticle's offset from the centre every 0.25 s while aiming / firing | chord <gapMs> [r3first] [noaim] =
                    // GTA 6's Focus chord (L3 + R3) on the test controller | duck = the crouch state now | texfake 1/0 = every HUD picture judged
                    // blank (the white-HUD path: plain shapes, the warning, a retry every 5 s) | texcheck = judge the pictures now | plainhud 1/0
                    case "retlog": retLog = a.Length < 2 || a[1] != "0"; break;
                    case "chord": chordGap = (a.Length > 1 ? int.Parse(a[1]) : 40) / 1000.0; chordR3First = ln.Contains("r3first"); chordAim = !ln.Contains("noaim"); chordAt = now; chordStep = 0; FakePadOn(); break;
                    case "duck": { bool dk = false; try { dk = Function.Call<bool>("IS_CHAR_DUCKING", me); } catch { } Log("duck " + dk + " (held off " + duckBlocked + ", focus " + focus + ", PadFocus " + PadFocus.ToString("X4") + ")"); } break;
                    case "texfake": texFake = a.Length < 2 || a[1] != "0"; texRecheckAt = 0; if (texFake) TexValidate("test"); else { texBad = false; TexAgain(); } break;
                    case "texcheck": TexValidate("test"); break;
                    case "texres": TexCheck = a.Length < 2 || a[1] != "0"; texCalRes = -2; TexValidate("test, size check " + TexCheck); break;
                    case "plainhud": PlainHud = a.Length < 2 || a[1] != "0"; break;
                    case "tab": wheelTab = int.Parse(a[1]); wheelSel = -1; wvx = wvy = 0f; break;
                    case "use": UseItem(me, int.Parse(a[1])); break;
                    case "torch": torchOn = a[1] == "1"; break;
                    case "kits": armourKits = int.Parse(a[1]); medKits = int.Parse(a[2]); break;
                    case "food": snacks = int.Parse(a[1]); drinks = int.Parse(a[2]); break;
                    case "eat": UseItem(Player.Character, a.Length > 1 && a[1] == "drink" ? IT_DRINK : IT_SNACK); break;
                    case "hurt": Function.Call("SET_CHAR_HEALTH", me, 140); break;
                    case "wfont": WheelFont = int.Parse(a[1]); break;
                    case "giveall":
                        me.Weapons.Glock.Ammo = 400; me.Weapons.BasicShotgun.Ammo = 60; me.Weapons.MP5.Ammo = 300; me.Weapons.AssaultRifle_M4.Ammo = 300;
                        me.Weapons.BasicSniperRifle.Ammo = 30; me.Weapons.RocketLauncher.Ammo = 5; me.Weapons.Grenades.Ammo = 8; me.Weapons.BaseballBat.Ammo = 1;
                        break;
                    case "mvitals": MissionVitals = a[1] == "1"; Log("test: MissionVitals " + MissionVitals); break;
                    case "incap":      // incap arm|leg : what a Focus limb shot does to the nearest living person
                        {
                            Trk best = null; foreach (Trk t in live) if (!t.dead && !t.incap && t.ped.Exists() && !t.ped.isDead && (best == null || t.dist < best.dist)) best = t;
                            if (best != null) Incapacitate(best, me, a[1] == "leg");
                        } break;
                    case "killcam":
                        {
                            Trk best = null; foreach (Trk t in live) if (!t.dead && t.ped.Exists() && (best == null || t.dist < best.dist)) best = t;
                            if (best != null) { lastKillCam = -99; StartKillCam(best.ped, me); Function.Call("SET_CHAR_HEALTH", best.ped, 0); best.dead = true; }
                        } break;
                    case "mir": mirMode = int.Parse(a[1]); break; case "mirdbg": mirDbg = int.Parse(a[1]); break; case "borders": Function.Call("SET_WIDESCREEN_BORDERS", a[1] == "1"); break;
                    case "pos": Log("pos " + F(me.Position.X) + "," + F(me.Position.Y) + "," + F(me.Position.Z) + " heading " + F(me.Heading)); break;
                }
            }
            catch (Exception ex) { Log("test '" + ln + "': " + ex.Message); }
        }
    }
    static float Fl(string s) { return float.Parse(s, CultureInfo.InvariantCulture); } void Gore(Ped p, int bone, int zone) { try { int b = bone > 0 ? bone : (int)(zone == Z_KILL ? Bone.Head : zone == Z_ARM ? Bone.RightForearm : Bone.RightCalf); float s = zone == Z_KILL ? 1.4f : 1.0f; Vector3 rb = p.GetBonePosition(zone == Z_KILL ? Bone.Spine3 : zone == Z_ARM ? Bone.RightForearm : Bone.RightCalf); Vector3 hp = Add(gamePos, gameDir2, Dot(Sub(rb, gamePos), gameDir2) - 0.06f);      /* on the aim line at his depth: under the reticle */ int zb = (int)(zone == Z_KILL ? (bone == (int)Bone.Head || bone == (int)Bone.Neck ? Bone.Head : Bone.Spine3) : zone == Z_ARM ? Bone.RightForearm : Bone.RightCalf);      /* on the body, at the spot the reticle was on (the world-position effect did not draw) */ Function.Call("TRIGGER_PTFX_ON_PED_BONE", "blood_gun_entry_arterial", p, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, zb, s); if (zone == Z_KILL) Function.Call("TRIGGER_PTFX_ON_PED_BONE", "blood_sniper_entry", p, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, zb, s); Function.Call("SET_CHAR_BLEEDING", p, true); if (dbg) Log("gore bone " + b + " zone " + zone); } catch (Exception ex) { Log("gore: " + ex.Message); } } void Steer() { if (steerPed == null) return; if (!steerPed.Exists() || steerPed.isDead) { steerPed = null; fkRx = 0; fkRy = 0; return; } Vector3 hd = steerPed.GetBonePosition(steerBone); if (steerBone == Bone.Head) hd.Z += 0.07f; Vector3 d = Norm(Sub(hd, gamePos)); Vector3 r = Norm(new Vector3(gameDir2.Y, -gameDir2.X, 0f)); float ex = Dot(d, r), ey = d.Z - gameDir2.Z; float kx = Math.Abs(ex) < 0.004f ? 0f : Math.Sign(ex) * Math.Min(0.75f, 0.30f + Math.Abs(ex) * 6f), ky = Math.Abs(ey) < 0.004f ? 0f : Math.Sign(ey) * Math.Min(0.75f, 0.30f + Math.Abs(ey) * 6f); fkRx = (short)(kx * steerSx * 32767f); fkRy = (short)(ky * steerSy * 32767f); if (now > steerCheck) { if (Math.Abs(ex) > steerEx + 0.002f) steerSx = -steerSx; if (Math.Abs(ey) > steerEy + 0.002f) steerSy = -steerSy; steerEx = Math.Abs(ex); steerEy = Math.Abs(ey); steerCheck = now + 0.5; if (dbg) Log("steer ex " + F(ex) + " ey " + F(ey) + " zone " + aimZone); } }
    void SetField(string k, float v)
    {
        switch (k)
        {
            case "keepbehind": KeepBehind = v; break; case "aimdolly": AimDolly = v; break; case "rifledolly": RifleDolly = v; break; case "focusdolly": FocusDolly = v; break;
            case "aimfov": AimFov = v; break; case "focusfov": FocusFov = v; break; case "focusspeed": FocusScale = v; break;
            case "reticlescale": ReticleScale = v; break; case "wtext": WheelText = v; break; case "torchrange": TorchRange = v; break; case "torchpower": TorchPower = v; break; case "wtextup": WheelTextUp = v; break;
        }
    }
}
