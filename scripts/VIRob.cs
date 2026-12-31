// Project IV6 | Bank of Liberty, registers, local recordings and carried loot.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class VIRob : Script
{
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

    // ------------------------------------------------------------------ settings
    bool Enabled = true, Prompts = true;
    float StickRange = 6f, MugRange = 1.9f;
    int StickMin = 8, StickMax = 40, MugCash = 22, ShopCash = 90, PoliceDelay = 9, ShopCooldownMin = 10, PedCooldown = 120;
    float ShopTime = 3f, AlarmChance = 0.55f, WitnessChance = 0.5f, FightChance = 0.35f, ShopRange = 9f;
    int UseKey = 0x52, PadButton = 0x8000;                    // R / pad Y
    bool LogOn = true;
    bool BagOn = true, FootageOn = true;                      // (1209b, Nexus P5 e/f)
    float FootageWindow = 0f, FootageTime = 1.1f, StashRange = 18f; int IdentifiedMinutes = 6;
    int StashRate = 75; float LootChance = 0.55f;             // (1210) VI Drugs' launderers and fences
    bool RegisterOn = true; float RegisterRange = 2.5f, RegisterTime = 1.6f;      // (1210b) the register opened by hand

    readonly string dir, log, stateFile, iniPath;
    
    readonly Random rnd = new Random();
    DateTime iniStamp; int iniAt;

    // ------------------------------------------------------------------ state
    class PedRec { public double nextAt; public int robbed; }
    readonly Dictionary<Ped, PedRec> peds = new Dictionary<Ped, PedRec>();      // keyed on the Ped (SHDN equality), like VIStreet's memory
    readonly Dictionary<string, double> shopAt = new Dictionary<string, double>();
    int totalCash, totalJobs;

    // ------------------------------------------------------------------ run
    Ped target; double targetAt; string mode = "";      // "stick" | "shop" | "mug"
    double busyUntil, robStart = -1; Ped robClerk; string robShop = "";
    bool testNoAlarm;
    // (1210b) the registers: where each clerk stands at his counter (learnt while he stands there), so the till can be opened
    // by hand once he is gone from it. Keyed like the shop cooldown (ShopKey), so a till is robbed once either way
    GTA.Object activeTillProp;
    class Till { public Counter anchor; public GTA.Object prop; public double checkClerkAt; public bool clerkGone; public Vector3 at, obj; public int room; public Ped clerk; public string kind; public float hd; }      // hd: the way he faced; obj: the till itself (zero: none found)
    readonly Dictionary<string, Till> tills = new Dictionary<string, Till>();
    double tillScanAt, tillHold = -1; string tillKey = ""; bool testTill;
    string note = ""; double noteUntil;
    bool prev;
    bool testStick, testRob, testMug; DateTime testStamp; int testDone;
    Ped witnessCaller; double witnessAt = -1;
    // (1209b) the bag, the footage, the face on the cameras
    int bagCash, bagLost; double stashNext, bagLostAt = -1; bool stashHot;
    bool footOffer, testFoot; double footUntil, footHold = -1; Vector3 footPos;
    Action savedDescription;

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

    public VIRob()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory;
        log = Path.Combine(dir, "scripts\\VIRob.log");
        stateFile = Path.Combine(dir, "scripts\\VIRob.state");
        iniPath = Path.Combine(dir, "scripts\\VIRob.ini");
        try { File.Delete(log); } catch { }
        Log("start");
        LoadIni(); MeasureMargin(); LoadState();
        AppDomain.CurrentDomain.SetData("VI.IsShopClerk",new Converter<Ped,bool>(IsClerk));
        AppDomain.CurrentDomain.SetData("VI.SafeRecording",new Action<Ped>(delegate(Ped p) {
            if(Enabled && !Mission() && !Flag("VI.RaceActive")) StartRecording(p);
        }));
        Retail();
        try { AppDomain.CurrentDomain.SetData("VI.BagTake", new Converter<int, int>(BagTake)); } catch (Exception ex) { Log("bag api: " + ex.Message); }
        try { AppDomain.CurrentDomain.SetData("VI.BagAdd", new Converter<int, int>(BagAdd)); } catch (Exception ex) { Log("bag api: " + ex.Message); }      // (1.2) VI Safe's cash goes in the bag too
        AppDomain.CurrentDomain.SetData("VI.BagExchange",new Func<int,int,int>(ExchangeBag));
        Interval = Enabled ? 0 : 250;
        Tick += OnTick;
    }
    void Log(string s) { if (!LogOn) return; try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }
    // (1209b, w1628) TASK_COMBAT_CHAR / HAS_CHAR_CLEAR_LOS_TO_CHAR are not in this game (silent no-ops: no one fought back, and the
    // LOS test was always false - no mugging target, no witness). The game's own combat task and HAS_CHAR_SPOTTED_CHAR instead
    void Fight(Ped p, Ped me)
    {   // (w1630, VIStreet: TASK_COMBAT alone left the ped squared up, never swinging) ambient reactions blocked, an enemy who
        // hates the player's group, then the combat task, kept
        try { p.BlockPermanentEvents = true; } catch { }
        try { Function.Call("SET_CHAR_AS_ENEMY", p, true); } catch { }
        try { Function.Call("SET_CHAR_RELATIONSHIP", p, 5, 0); } catch { }
        try { p.Task.FightAgainst(me); } catch (Exception ex) { Log("fight: " + ex.Message); }
        try { Function.Call("SET_CHAR_KEEP_TASK", p, true); } catch { }
    }
    static bool Sees(Ped a, Ped b) { try { return Function.Call<bool>("HAS_CHAR_SPOTTED_CHAR", a, b); } catch { return false; } }
    double Now() { return sim; }

    // ------------------------------------------------------------------ settings / state
    void LoadIni()
    {
        try
        {
            iniStamp = File.Exists(iniPath) ? File.GetLastWriteTimeUtc(iniPath) : DateTime.MinValue;
            if (!File.Exists(iniPath)) return;
            foreach (string ln in File.ReadAllLines(iniPath))
            {
                string[] kv = ln.Split('='); if (kv.Length != 2) continue;
                string k = kv[0].Trim().ToLowerInvariant(), v = kv[1].Split(';')[0].Trim(); if (v.Length == 0) continue;
                int iv; float fv; bool b = v == "1" || v.ToLowerInvariant() == "true";
                bool hasI = v.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ? int.TryParse(v.Substring(2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out iv) : int.TryParse(v, out iv);
                bool hasF = float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out fv);
                switch (k)
                {
                    case "enabled": Enabled = b; break;
                    case "prompts": Prompts = b; break;
                    case "log": LogOn = b; break;
                    case "stickrange": if (hasF) StickRange = fv; break;
                    case "mugrange": if (hasF) MugRange = fv; break;
                    case "shoprange": if (hasF) ShopRange = fv; break;
                    case "stickmin": if (hasI) StickMin = iv; break;
                    case "stickmax": if (hasI) StickMax = iv; break;
                    case "mugcash": if (hasI) MugCash = iv; break;
                    case "shopcash": if (hasI) ShopCash = Math.Max(1,Math.Min(100000,iv)); break;
                    case "policedelay": if (hasI) PoliceDelay = iv; break;
                    case "shopcooldownmin": if (hasI) ShopCooldownMin = iv; break;
                    case "pedcooldown": if (hasI) PedCooldown = iv; break;
                    case "shoptime": if (hasF) ShopTime = fv; break;
                    case "register": RegisterOn = b; break;
                    case "registerrange": if (hasF) RegisterRange = Math.Max(1f, Math.Min(5f, fv)); break;
                    case "registertime": if (hasF) RegisterTime = Math.Max(0.3f, fv); break;
                    case "alarmchance": if (hasF) AlarmChance = fv; break;
                    case "witnesschance": if (hasF) WitnessChance = fv; break;
                    case "fightchance": if (hasF) FightChance = fv; break;
                    case "usekey": if (hasI) UseKey = iv; break;
                    case "padbutton": if (hasI) PadButton = iv; break;
                    case "banks": Banks=b; break;
                    case "banksecurity": security=b; break;
                    case "bankguard": guardOn=b; break;
                    case "vaultseconds": if(hasF && !float.IsNaN(fv))lockSeconds=Math.Max(1,Math.Min(30,fv));break;
                    case "bankcash": if(hasI) BankCash=Math.Max(1,Math.Min(100000,iv)); break;
                    case "bankseconds": if(hasF && !float.IsNaN(fv)) BankSeconds=Math.Max(1f,Math.Min(12f,fv)); break;
                    case "bankcooldown": if(hasI) BankCooldown=Math.Max(1,Math.Min(10080,iv)); break;
                    case "bagprop": BagProp=b; break;
                    case "bagstrap": BagStrap=b; break;
                    case "trunkbag": TrunkBag=b; break;
                    case "transferseconds": if(hasF && !float.IsNaN(fv)) transferSeconds=Math.Max(0,Math.Min(4,fv));break;
                    case "bagmarker": BagMarker=b;break;
                    case "reserve": Reserve=b;break;
                    case "reservecash": if(hasI)ReserveCash=Math.Max(1,Math.Min(100000,iv));break;
                    case "bankreceipts": bankReceipts=b; break;
                    case "tillbag": TillBag=b; break;
                    case "bag": BagOn = b; break;
                    case "footage": FootageOn = b; if(!b) savedDescription=null; break;
                    case "footagewindow": if (hasF) FootageWindow = Math.Max(0f, fv); break;
                    case "footagetime": if (hasF) FootageTime = Math.Max(0.5f, fv); break;
                    case "stashrange": if (hasF) StashRange = Math.Max(4f, fv); break;
                    case "identifiedminutes": if (hasI) IdentifiedMinutes = Math.Max(1, iv); break;
                    case "stashrate": if (hasI) StashRate = Math.Max(1, Math.Min(100, iv)); break;
                    case "lootchance": if (hasF) LootChance = Math.Max(0f, Math.Min(1f, fv)); break;
                }
            }
        }
        catch (Exception ex) { Log("ini: " + ex.Message); }
    }
    bool IniChanged()
    {
        int t = Environment.TickCount; if (unchecked(t - iniAt) < 2000) return false; iniAt = t;
        DateTime st; try { st = Disk.Same(iniPath, iniStamp) ? iniStamp : File.Exists(iniPath) ? File.GetLastWriteTimeUtc(iniPath) : DateTime.MinValue; } catch { return false; }
        if (st == iniStamp) return false; iniStamp = st; LoadIni(); Log("ini reloaded"); return true;
    }
    void LoadState()
    {
        try
        {
            if (!File.Exists(stateFile)) return;
            foreach (string raw in File.ReadAllLines(stateFile))
            {
                string[] c = raw.Split('\t'); if (c.Length < 3) continue;
                if(c[0]=="expires") {
                    long ticks;
                    if(long.TryParse(c[1],out ticks) && ticks>DateTime.UtcNow.Ticks && ticks<=DateTime.MaxValue.Ticks)
                        shopAt[c[2]]=Now()+Math.Min(86400,(ticks-DateTime.UtcNow.Ticks)/10000000.0);
                }
                else if (c[0] == "c" && c[1] == "total") { int v; if (int.TryParse(c[2], out v)) totalCash = v; }
                else if (c[0] == "c" && c[1] == "jobs") { int v; if (int.TryParse(c[2], out v)) totalJobs = v; }
                else if (c[0] == "c" && c[1] == "bag") { int v; if (int.TryParse(c[2], out v)) bagCash = Math.Max(0, v); }
            }
            Log("state: " + shopAt.Count + " shops, " + totalJobs + " jobs, $" + totalCash + (bagCash > 0 ? ", the bag holds $" + bagCash : ""));
        }
        catch (Exception ex) { Log("state read: " + ex.Message); }
    }
    void SaveState()
    {
        try
        {
            List<string> l = new List<string>();
            foreach (KeyValuePair<string, double> kv in shopAt) if(kv.Value>Now())
                l.Add("expires\t"+DateTime.UtcNow.AddSeconds(kv.Value-Now()).Ticks+"\t"+kv.Key);
            l.Add("c\ttotal\t" + totalCash); l.Add("c\tjobs\t" + totalJobs); l.Add("c\tbag\t" + (bagCash+cargo));
            string tmp=stateFile+".tmp";
            File.WriteAllLines(tmp,l.ToArray());
            if(File.Exists(stateFile)) File.Replace(tmp,stateFile,null); else File.Move(tmp,stateFile);
        }
        catch (Exception ex) { Log("state write: " + ex.Message); }
    }

    // ------------------------------------------------------------------ who / where
    static readonly string[] CLERKS = {
        "F_Y_FF_BURGER_R", "F_Y_FF_CLUCK_R", "F_Y_FF_RSCAFE", "F_Y_FF_TWCAFE", "F_Y_FF_WSPIZZA_R",
        "M_Y_FF_BURGER_R", "M_Y_FF_CLUCK_R", "M_Y_FF_RSCAFE", "M_Y_FF_TWCAFE", "M_Y_FF_WSPIZZA_R",
        "M_Y_SHOPASST_01", "F_Y_SHOP_03", "F_Y_SHOP_04", "F_O_BINCO", "M_Y_MODO", "M_Y_PERSEUS",
        "M_Y_VENDOR", "M_M_SELLER_01", "M_Y_CHINVEND_01", "M_M_STREETFOOD_01", "F_Y_BANK_01" };
    static readonly string[] CLERK_LABEL = { "FAST FOOD", "SHOP", "SHOP", "SHOP", "BANK" };
    readonly List<int> clerkModels = new List<int>();      // (1207f) List, not HashSet: SHDN's in-game compiler has no System.Core reference
    readonly Dictionary<int, string> clerkName = new Dictionary<int, string>();
    void Retail()
    {
        foreach (string m in CLERKS)
        {
            try
            {
                int h = new Model(m).Hash;
                clerkModels.Add(h);
                clerkName[h] = m.Contains("BANK") ? "BANK" : m.Contains("FF_") ? "FAST FOOD" : m.Contains("VEND") || m.Contains("SELLER") || m.Contains("STREETFOOD") ? "VENDOR" : "SHOP";
            }
            catch { }
        }
        Log("clerks: " + clerkModels.Count);
    }
    // The laundry attendant uses a normal pedestrian model. Only the small
    // service area behind each of the three counters qualifies.
    static bool BehindLaundry(int room,Vector3 at){
        if(room!=1531961137)return false;
        Counter c=CounterAt(room,at);
        if(c==null)return false;
        Vector3 d=at-c.at;
        float back=c.at.Y<0?.981f*d.X+.195f*d.Y:-.021f*d.X+.9998f*d.Y;
        float side=c.at.Y<0?-.195f*d.X+.981f*d.Y:.9998f*d.X+.021f*d.Y;
        return back>.31f && back<1.61f && Math.Abs(side)<1.12f && Math.Abs(d.Z)<.85f;
    }
    bool IsClerk(Ped p) {
        try {
            if(clerkModels.Contains(p.Model.Hash))return true;
            if(currentRoom!=1531961137 || p==Player.Character || !BehindLaundry(currentRoom,p.Position))return false;
            return KeyOf(p)==currentRoom && !IsCop(p) && GetSpeed(p)<.45f;
        }catch{return false;}
    }
    string ClerkKind(Ped p) { try { string v; if (clerkName.TryGetValue(p.Model.Hash, out v)) return v; } catch { } return "SHOP"; }
    // (1209b) the ped type, or a police model (a ped another script made from a cop model is often a plain civilian by type)
    static readonly int[] COP_MODELS = CopHashes("M_Y_COP", "M_M_FATCOP_01", "M_Y_COP_TRAFFIC", "M_Y_STROOPER", "M_M_FBI", "M_Y_SWAT", "M_M_ARMOURED", "M_Y_NHELIPILOT");
    static int[] CopHashes(params string[] n) { int[] h = new int[n.Length]; for (int i = 0; i < n.Length; i++) { try { h[i] = new Model(n[i]).Hash; } catch { } } return h; }
    bool IsCop(Ped p) { try { if (p.PedType == PedType.Cop) return true; } catch { } try { int h = p.Model.Hash; foreach (int c in COP_MODELS) if (c == h) return true; } catch { } return false; }
    bool Armed(Ped me) { try { Weapon w = me.Weapons.Current.Type; return w != Weapon.Unarmed && w != Weapon.None; } catch { return false; } }
    bool Aiming() { try { return Game.isGameKeyPressed(GameKey.Aim); } catch { return false; } }
    bool Mission() { try { return Function.Call<bool>("GET_MISSION_FLAG"); } catch { return false; } }
    // (1209) no stick-up / mug prompt while the police have him (VI Police's "VI.Arrest": tased, hands up, being cuffed)
    static bool Arrested() { try { object o = AppDomain.CurrentDomain.GetData("VI.Arrest"); return o is bool && (bool)o; } catch { return false; } }
    // (w1635) the phone out (iFruit: any screen, a call too) or a call going: w1635 showed "MUG - TAKE WHAT HE HAS" during a call
    static bool PhoneOut() { try { object o = AppDomain.CurrentDomain.GetData("iFruit.Out"); if (o is bool && (bool)o) return true; } catch { } try { return Function.Call<bool>("IS_MOBILE_PHONE_CALL_ONGOING"); } catch { return false; } }

    Ped BestAimed(Ped me, float range, bool clerksOnly)
    {
        Ped best = null; float bestDot = 0.955f;                    // ~17 degrees
        Ped[] ps = null; try { ps = World.GetPeds(me.Position, range); } catch { }
        if (ps == null) return null;
        foreach (Ped p in ps)
        {
            try
            {
                if (p == null || !p.Exists() || !p.isAlive || p == me) continue;
                if (p.isInVehicle()) continue;
                if (clerksOnly) { if (!IsClerk(p)) continue; }
                else if (IsCop(p)) continue;
                Vector3 d = p.Position - me.Position; float dist = d.Length();
                if (dist > range || dist < 0.4f) continue;
                d = d / dist;
                float dot = d.X * me.Direction.X + d.Y * me.Direction.Y + d.Z * me.Direction.Z;
                if (dot < bestDot) continue;
                bool los = Sees(me, p);
                if (!los) continue;
                bestDot = dot; best = p;
            }
            catch { }
        }
        return best;
    }
    Ped NearestBy(Ped me, float range, bool clerkOnly)
    {
        Ped best = null; float bd = range; Ped[] ps = null;
        try { ps = World.GetPeds(me.Position, range); } catch { }
        if (ps == null) return null;
        foreach (Ped p in ps)
        {
            try
            {
                if (p == null || !p.Exists() || !p.isAlive || p == me || p.isInVehicle()) continue;
                if (clerkOnly && !IsClerk(p)) continue;
                float d = p.Position.DistanceTo(me.Position); if (d < bd) { bd = d; best = p; }
            }
            catch { }
        }
        return best;
    }
    static readonly string[] DEALER_MODELS = { "M_Y_DEALER", "M_Y_DRUG_01" };
    static int[] dealerHashes;      // (1.2.4 perf) hashed once, not two GET_HASH_KEYs per ped per frame
    bool IsDealer(Ped p) { try { if (dealerHashes == null) { dealerHashes = new int[DEALER_MODELS.Length]; for (int i = 0; i < DEALER_MODELS.Length; i++) dealerHashes[i] = new Model(DEALER_MODELS[i]).Hash; } int h = p.Model.Hash; foreach (int m in dealerHashes) if (m == h) return true; } catch { } return false; }
    // (1.2.4 perf) the ped scan was ~1 ms of every frame: now at most every 0.15 s (the card is the same), cheap tests first
    double behindAt = -1; Ped behindLast;
    Ped BehindPed(Ped me)
    {
        double tnow = Now();
        if (behindAt >= 0 && tnow - behindAt < 0.15 && tnow >= behindAt)
        {
            try { if (behindLast != null && behindLast.Exists() && behindLast.isAlive) return behindLast; } catch { }
            return null;
        }
        behindAt = tnow; behindLast = BehindPedScan(me); return behindLast;
    }
    Ped BehindPedScan(Ped me)
    {
        Ped best = null; float bd = 999f;
        Ped[] ps = null; try { ps = World.GetPeds(me.Position, MugRange + 1.2f); } catch { }
        if (ps == null) return null;
        foreach (Ped p in ps)
        {
            try
            {
                if (p == null || !p.Exists() || p == me) continue;
                Vector3 toMe = me.Position - p.Position; float dist = toMe.Length();
                if (dist > MugRange || dist < 0.3f || dist >= bd) continue;
                toMe = toMe / dist;
                float facing = toMe.X * p.Direction.X + toMe.Y * p.Direction.Y + toMe.Z * p.Direction.Z;   // he faces me?
                if (facing > -0.15f) continue;                                                             // must be his back
                if (!p.isAlive || p.isInVehicle() || IsCop(p) || IsClerk(p) || IsDealer(p)) continue;      // (1207f) a dealer is not a mugging target: the MUG card was stealing his corner's DEAL prompt
                bd = dist; best = p;
            }
            catch { }
        }
        return best;
    }
    // Streamed retail instances can share a room key across the city.
    // Resolve the individual counter before consulting the clerk or the cooldown.
    sealed class Counter {
        internal readonly int room; internal readonly Vector3 at;
        // The pile's model origin is 32.7 mm above its base. These points are
        // on the mapped inner worktops. Axis (sx,sy) points towards the staff.
        internal readonly Vector3 bills;
        internal readonly float yaw,sx,sy;
        internal Counter(int key,float x,float y,float z,float px,float py,float pz,float heading,float staffX,float staffY){
            room=key;at=new Vector3(x,y,z);bills=new Vector3(px,py,pz);
            yaw=heading;sx=staffX;sy=staffY;
        }
        internal bool AtDrawer(Vector3 p){
            float dx=p.X-at.X,dy=p.Y-at.Y;
            if(Math.Abs(p.Z-bills.Z)>1.25f || dx*dx+dy*dy>2.25f)return false;
            float depth=dx*sx+dy*sy,side=dx*sy-dy*sx;
            // Bada's booth is enclosed. Only the open service hatch is accessible.
            if(room==-534648211)return depth<-.18f && depth>=-1.03f && side>=-.05f && side<=.90f;
            return depth>=.28f && Math.Abs(side)<=1.02f;
        }
        internal bool AtHandoff(Vector3 p){
            float dx=p.X-at.X,dy=p.Y-at.Y;
            return Math.Abs(p.Z-bills.Z)<=1.25f && dx*dx+dy*dy<=4.41f && Math.Abs(dx*sy-dy*sx)<1.65f;
        }
        internal string Key{
            get{
                Site site=SiteFor(room,at);
                if(site==sites[1] || site==sites[2])return "shop-"+room;
                return "counter-"+room+"@"+(int)Math.Round(at.X)+","+(int)Math.Round(at.Y);
            }
        }
    }
    static readonly Counter[] counterMap={
        new Counter(-869201005,-1577.899f,458.643f,25.835f,-1578.336f,458.703f,25.620f,62.5f,-.461749f,-.887011f), // cafe_alderney
        new Counter(-869201005,-333.249f,1389.159f,13.305f,-333.664f,1389.010f,13.089f,90f,0f,-1f), // cafe_algonquin
        new Counter(-869201005,968.259f,-168.306f,24.585f,968.610f,-168.039f,24.370f,287.5f,-.300706f,.953717f), // cafe_broker
        new Counter(-1671993594,1286.217f,401.539f,22.753f,1286.477f,401.899f,22.527f,180f,1f,0f), // china
        new Counter(-404609341,-281.215f,1364.569f,25.848f,-280.800f,1364.723f,25.638f,270f,0f,1f), // clothing_algonquin
        new Counter(1531961137,-1041.548f,1137.539f,13.94f,-1041.121f,1137.814f,13.702f,270f,0f,1f), // laundry_alderney
        new Counter(1531961137,1025.488f,-322.519f,20.431f,1025.833f,-322.891f,20.193f,190f,.984808f,.173648f), // laundry_broker
        new Counter(1531961137,1083.053f,647.694f,38.928f,1083.480f,647.969f,38.690f,270f,0f,1f), // laundry_dukes
        new Counter(2034592312,889.038f,-446.034f,16.034f,889.478f,-446.184f,15.914f,90f,0f,-1f), // rus
        new Counter(-534648211,-1573.536f,22.011f,10.311f,-1573.521f,21.621f,10.094f,180f,1f,0f), // bada
    };
    static Counter CounterAt(int room,Vector3 pos){
        if(room==0)return null;
        foreach(Counter c in counterMap)
            if(c.room==room && c.at.DistanceTo(pos)<(room==-869201005?10f:6f) && Math.Abs(c.at.Z-pos.Z)<2)return c;
        return null;
    }
    static bool RegisterPresent(Till t,int room){
        if(t==null || (t.room!=0 && t.room!=room))return false;
        if(t.anchor==null)return true; // Original clerk-only shops.
        try {
            return room==t.anchor.room && t.prop!=null && t.prop.Exists() &&
                t.prop.Position.DistanceTo(t.anchor.at)<=.75f;
        } catch {return false;}
    }
    static Till LearnCounter(Ped p,string kind,bool resolve){
        Vector3 at=p.Position;
        int key=KeyOf(p);
        Counter mapped=CounterAt(key,at);
        return new Till{at=at,clerk=p,kind=kind,hd=p.Heading,anchor=mapped,room=key,
            obj=resolve && mapped==null?TillObject(at):Vector3.Zero};
    }
    void ScanCounter(Ped me){
        Counter c=CounterAt(currentRoom,me.Position);
        if(c==null)return;
        string key=c.Key;Till t;
        bool known=tills.TryGetValue(key,out t);
        // A placed register only needs to be resolved once per streamed visit.
        if(known && t.anchor==c && RegisterPresent(t,currentRoom))return;
        GTA.Object prop;
        Vector3 point=TillObject(c.at,out prop);
        if(point==Vector3.Zero || point.DistanceTo(c.at)>.75f){
            if(known){
                t.prop=null;t.anchor=c;t.room=c.room;
                if(t.clerk==null || !t.clerk.Exists())tills.Remove(key);
            }
            return;
        }
        if(!known){
            t=new Till{at=point,obj=point,kind="SHOP",room=currentRoom};
            tills.Add(key,t);Log("register: physical till "+key+" at "+point);
        }else{t.obj=point;t.room=currentRoom;}
        t.anchor=c;t.prop=prop;
    }
    string ShopKey(Ped clerk) { try { Vector3 p = clerk.Position;
        Counter mapped=CounterAt(KeyOf(clerk),p);if(mapped!=null)return mapped.Key;
        Site site=SiteFor(KeyOf(clerk),p); if(site!=null) {
            if(site==sites[0])return BRANCH;
            foreach(Counter c in counterMap)if(SiteFor(c.room,c.at)==site)return c.Key;
        }
         return ((int)clerk.Model.Hash).ToString("X8") + "@" + ((int)Math.Round(p.X / 12.0)).ToString() + "," + ((int)Math.Round(p.Y / 12.0)).ToString(); } catch { return "shop"; } }
    bool PedCooled(Ped p)
    {
        PedRec r; if (!peds.TryGetValue(p, out r)) return true;
        return Now() >= r.nextAt;
    }
    void PedUsed(Ped p)
    {
        try { peds[p] = new PedRec { nextAt = Now() + PedCooldown, robbed = 1 }; } catch { }
        if (peds.Count > 240)                      // drop the ones who are gone
        {
            List<Ped> dead = new List<Ped>();
            foreach (Ped k in peds.Keys) { try { if (k == null || !k.Exists()) dead.Add(k); } catch { dead.Add(k); } }
            foreach (Ped k in dead) peds.Remove(k);
        }
    }
    bool ShopCooled(string key)
    {
        double at; if (!shopAt.TryGetValue(key, out at)) return true;
        return Now() >= at;
    }
    string ShopLeft(string key)
    {
        double at; if (!shopAt.TryGetValue(key, out at)) return "ready";
        double sec = at - Now(); if (sec <= 0) return "ready";
        int mins = (int)Math.Ceiling(sec / 2.0);                     // IV clock: 2 real s per game minute
        return mins + " min";
    }

    // ------------------------------------------------------------------ money / police / speech
    // Direct game-wallet transactions. A setter can complete before an
    // exception. Only the observed increase settles the counter or desk.
    const int WalletOnly=-1, ShopCounter=-2;
    int cashDue,cashBefore,cashSource;
    void AddToTotal(int n) {
        totalCash=(int)Math.Min(int.MaxValue,(long)Math.Max(0,totalCash)+n);
    }
    int ReadPayment(){
        if(cashDue<=0)return 0;
        for(int i=0;i<3;i++)try{
            int paid=(int)Math.Max(0L,Math.Min((long)cashDue,(long)Player.Money-cashBefore));
            cashDue=0;
            if(paid>0)AddToTotal(paid);
            return paid;
        }catch{}
        return -1;
    }
    int PayWallet(int n,int source){
        if(n<=0 || pendingDue>0 || cashDue>0)return 0;
        int before;
        try{before=Player.Money;}catch{return 0;}
        int due=(int)Math.Min(n,(long)int.MaxValue-before);
        if(due<=0)return 0;
        cashBefore=before;cashDue=due;cashSource=source;
        try{Player.Money=before+due;}catch{}
        return ReadPayment();
    }
    int GiveQuiet(int cash){
        int paid=PayWallet(cash,WalletOnly);
        if(paid>0)SaveState();
        return paid;
    }
    void Give(int cash){
        int paid=GiveQuiet(cash);
        Note(paid>0?"+ $"+paid:paid<0?"Checking wallet...":"No credit");
    }
    void CheckBalance(Ped me,double now){
        int source=cashSource;
        int paid=ReadPayment();
        if(paid<0)return;
        if(source==ShopCounter){
            if(looseCash>0)FinishPickup(paid,false,now);
            else if(paid>0)SaveState();
            return;
        }
        if(source>=0 && bankInside && source<receipts.Length && tillTotal[source]>0 && (spent&(1<<source))==0){
            if(paid>0){
                DeskPaid(me,source,paid,now);
                if(receipts[source]==tillTotal[source])CloseDesk(me,source,now);
            }else Note(source>=Tellers?"No credit. Try the bag again.":"No credit. Try the desk again.");
            return;
        }
        if(paid>0){SaveState();Note("+ $"+paid);}
    }
    void Note(string s) { note = s; noteUntil = Now() + 2.2; Post(s); }
    static void Post(string s)
    {
        try
        {
            AppDomain d = AppDomain.CurrentDomain; object al = d.GetData("VIHud.Alive");
            if (al is int && Math.Abs(unchecked(Environment.TickCount - (int)al)) < 2000)
            {
                string q = d.GetData("VI.NoticeQ") as string;
                d.SetData("VI.NoticeQ", (q ?? "") + "ROBBERY|" + s.Replace("|", " ").Replace("\n", " ") + "\n");      // (1207g) the queue is TITLE|text - the 0.25 leaked as a first line
                d.SetData("VI.NoticeAt", Environment.TickCount);
            }
        }
        catch { }
    }
    void Say(Ped p, string ctx) { try { if (p != null && p.Exists() && p.isAlive) Function.Call("SAY_AMBIENT_SPEECH", p, ctx, 1, 1, 0); } catch { } }
    void Stars(int n)
    {
        try
        {
            int want = Math.Max(Player.WantedLevel, n);
            if (Player.WantedLevel < n) { Function.Call("ALTER_WANTED_LEVEL", Player, want); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", Player); }
        }
        catch { }
    }
    void WitnessTick(Ped me, Ped victim)
    {
        if (witnessAt > 0) return;
        Ped[] ps = null; try { ps = World.GetPeds(me.Position, 26f); } catch { }
        if (ps == null) return;
        foreach (Ped p in ps)
        {
            try
            {
                if (p == null || !p.Exists() || !p.isAlive || p == me || p == victim || IsCop(p)) continue;
                if (p.isInVehicle()) continue;
                bool los = Sees(p, me);
                if (!los) continue;
                if (rnd.NextDouble() > WitnessChance) continue;
                witnessCaller = p; witnessAt = Now() + PoliceDelay;
                Say(p, "SHOCKED");
                Log("witness: " + SafeModel(p) + " will call in " + PoliceDelay + " s");
                return;
            }
            catch { }
        }
    }
    string SafeModel(Ped p) { try { return p.Model.ToString(); } catch { return "ped"; } }

    // ------------------------------------------------------------------ actions
    void StickUp(Ped me, Ped p)
    {
        int cash = rnd.Next(StickMin, StickMax + 1);
        if (IsClerk(p)) cash = Math.Max(cash, ShopCash / 2);
        Give(cash);
        PedUsed(p);
        totalJobs++; SaveState();
        Say(me, "PULL_GUN");      // (w1634) GENERIC_WAR_CRY and GENERIC_FEAR are in no IV voice (speech.dat) - his PULL_GUN lines, their INTIMIDATE_RESP (274 voices)
        Say(p, rnd.NextDouble() < 0.5 ? "SHOCKED" : "INTIMIDATE_RESP");
        try { Function.Call("TASK_HANDS_UP", p, 1500); } catch { try { Function.Call("TASK_COWER", p, 1500); } catch { } }
        if (rnd.NextDouble() < FightChance) { Fight(p, me); Log("stickup: " + SafeModel(p) + " fights"); }
        else { try { Function.Call("TASK_SMART_FLEE_CHAR", p, me, 80f, 15000); } catch { } Log("stickup: " + SafeModel(p) + " handed over $" + cash); }
        WitnessTick(me, p);
        busyUntil = Now() + 1.2;
    }
    // Resistance happens before the handover. Do not roll a second
    // reward or reaction while the same pedestrian is on cooldown.
    static int MugReaction(bool male,int roll) {
        return male && roll<12 ? 2 : roll<(male?39:33) ? 1 : 0;
    }
    void Mug(Ped me, Ped p)
    {
        if(p.isRequiredForMission || p.PedType==PedType.Cop || p.isInVehicle()) return;
        int action=MugReaction(Function.Call<bool>("IS_CHAR_MALE",p),rnd.Next(100));
        if(action!=0) {
            PedUsed(p); busyUntil=Now()+1.5;
            WitnessTick(me,p);
            if(action==2) {
                if((int)p.Weapons.Current.Type==0) {
                    Function.Call("GIVE_WEAPON_TO_CHAR",p,7,12,false);
                    Function.Call("SET_CURRENT_CHAR_WEAPON",p,7,true);
                }
                Fight(p,me); Note("They fought back");
            } else {
                Function.Call("TASK_SMART_FLEE_CHAR",p,me,90f,18000);
                Note("They got away");
            }
            target=null; mode=""; return;
        }
        int cash = rnd.Next(MugCash / 2, MugCash + 1);
        string loot = Loot();      // (1210) a watch, a phone ... for a fence (VI Drugs)
        int paid=GiveQuiet(cash);
        Note((paid>0?"+ $"+paid:paid<0?"Checking wallet...":"No credit")+(loot!=null?"   "+loot:"")); PedUsed(p); totalJobs++; SaveState();
        if (loot != null) Log("mug: took " + loot + " (a valuable for VI Drugs' dealers)");
        Say(me, "FIGHT"); Say(p, "SHOCKED");
        try { Function.Call("TASK_SMART_FLEE_CHAR", p, me, 90f, 18000); } catch { }
        WitnessTick(me, p);
        busyUntil = Now() + 1.2;
        Log("mug: " + SafeModel(p) + " $" + cash);
    }
    // (1210 f) his note on the trailer: "the dude just run away and we never actually see niko get any money ... it suppose to
    // actually work". The clerk now empties the till for him while the bar runs: hands up, turns to the register and reaches into
    // it, turns back and hands it over - then stays put with his hands up (he used to bolt for the back the moment he paid).
    bool robReach, robGive;
    void ClerkStep(Ped me, double t)
    {
        Ped c = robClerk; if (c == null) return;
        try
        {
            if (!c.Exists() || !c.isAlive) return;
            double reachAt = 0.7, giveAt = Math.Max(1.6, ShopTime - 0.6);
            if (!robReach && t >= reachAt)
            {
                robReach = true;
                Till tl; Vector3 at = c.Position + c.Direction * 0.55f;
                if (tills.TryGetValue(robShop, out tl) && tl != null) at = TillPoint(tl);
                Function.Call("CLEAR_CHAR_TASKS_IMMEDIATELY", c);
                c.Heading = (float)(Math.Atan2(-(at.X - c.Position.X), at.Y - c.Position.Y) * 180.0 / Math.PI);
                if (Function.Call<bool>("HAVE_ANIMS_LOADED", TILL_DICT)) Function.Call("TASK_PLAY_ANIM_SECONDARY_UPPER_BODY", c, TILL_CLIP, TILL_DICT, 4.0f, 1, 0, 0, 0, -1);
                else Log("rob: the reach is not loaded - he only turns to the till");
                Log("rob: the clerk empties the till");
            }
            if (!robGive && t >= giveAt)
            {
                robGive = true;
                Function.Call("CLEAR_CHAR_SECONDARY_TASK", c);
                c.Heading = (float)(Math.Atan2(-(me.Position.X - c.Position.X), me.Position.Y - c.Position.Y) * 180.0 / Math.PI);
                Say(c, "INTIMIDATE_RESP");
            }
        }
        catch (Exception ex) { Log("rob: clerk step - " + ex.Message); }
    }
    void StartRob(Ped clerk, string key)
    {
        robStart = Now(); robClerk = clerk; robShop = key; robReach = robGive = false;
        try { Function.Call("REQUEST_ANIMS", TILL_DICT); } catch { }
        try { if (!tills.ContainsKey(key)) tills[key] = LearnCounter(clerk,ClerkKind(clerk),false); } catch { }
        try { Function.Call("TASK_HANDS_UP", clerk, 6000); } catch { }
        Say(Player.Character, "PULL_GUN");
        Log("rob: register at " + key + " (" + ClerkKind(clerk) + ")");
    }
    void FinishRob(Ped me)
    {
        Ped clerk = robClerk; string key = robShop; robStart = -1; robClerk = null; robShop = "";
        Vector3 at = me.Position; try { if (clerk != null) at = clerk.Position; } catch { }
        Payout(me, clerk, key, at, ClerkKind(clerk), false);
    }
    // the till's cash: the clerk handed it over (FinishRob) or he opened the register himself (byHand, 1210b)
    void Payout(Ped me, Ped clerk, string key, Vector3 at, string kind, bool byHand)
    {
        int cash = ShopCash + rnd.Next(0, 60);
        if(!ShopCooled(key)) return;
        if(looseCash>0)return;
        Till counter; tills.TryGetValue(key,out counter);
        cashRoom=KeyOf(me);
        saleCounter=counter!=null ? counter.anchor : null;
        if(saleCounter==null)saleCounter=CounterAt(cashRoom,at);
        if(saleCounter!=null && saleCounter.room!=cashRoom){saleCounter=null;return;}
        // A clerk can pass a payment across the worktop. An unattended till
        // leaves its earnings on the staff side until collected in person.
        handover=byHand?null:clerk;
        pickup=saleCounter!=null?saleCounter.bills:(counter!=null?TillPoint(counter):at);
        looseCash=cash; payoutEnd=Now()+60; nextCashVisual=0;
        UpdateShopVisual(Now());
        Log("shop payment "+key+" "+(byHand?"drawer":"staff")+" at "+pickup+" $"+cash);
        totalJobs++; shopAt[key]=Now()+Math.Max(1,ShopCooldownMin)*2.0; SaveState();
        StartRecording(me);
        if (clerk != null) PedUsed(clerk);
        bool alarm = !testNoAlarm && rnd.NextDouble() < AlarmChance;
        testNoAlarm = false;
        string got = byHand ? "$"+cash+" at the register" : "The clerk offers $"+cash;
        if (alarm) { Stars(2); Note(got + " - the alarm went off"); Log((byHand ? "register: " : "rob: ") + "alarm, 2 stars"); }
        else { Note(got); Log((byHand ? "register: " : "rob: ") + "no alarm"); }
        if (byHand) Log("register: opened by hand at " + key + " (" + kind + ") - $" + cash);

        if (clerk != null)
        {   // (1210 f) the clerk who handed it over keeps his hands up (he used to run for the back); one found by the register flees
            try
            {
                if (clerk.Exists() && clerk.isAlive)
                {
                    if (!byHand) { Function.Call("CLEAR_CHAR_SECONDARY_TASK", clerk); Function.Call("TASK_HANDS_UP", clerk, 14000); }
                    else Function.Call("TASK_SMART_FLEE_CHAR", clerk, me, 70f, 15000);
                }
            }
            catch { }
        }
        WitnessTick(me, clerk);
        busyUntil = Now() + 1.5;
    }
    double RobProgress() { return robStart < 0 ? 0 : Math.Min(1.0, (Now() - robStart) / Math.Max(0.5f, ShopTime)); }

    // (1210b) the registers: learn where each clerk stands; find the one he is at with its clerk gone
    readonly Dictionary<Ped, Vector3> stillAt = new Dictionary<Ped, Vector3>(); bool roomSeen;
    static int Room(Ped p) { try { GTA.Native.Pointer r = typeof(int); Function.Call("GET_INTERIOR_FROM_CHAR", p, r); return (int)r; } catch { return 0; } }
    static float GetSpeed(Ped p) { try { GTA.Native.Pointer sp = typeof(float); Function.Call("GET_CHAR_SPEED", p, sp); return (float)sp; } catch { return 0f; } }
    void ScanTills(Ped me, double now)
    {
        if (now < tillScanAt) return; tillScanAt = now + 0.75;
        Ped[] ps = null; try { ps = World.GetPeds(me.Position, 30f); } catch { }
        if (ps != null) foreach (Ped p in ps)
            {
                try
                {
                    if (p == null || !p.Exists() || !p.isAlive || p.isInVehicle() || !IsClerk(p) || p == robClerk) continue;
                    if (GetSpeed(p) > 0.4f) continue;                     // walking or running: not at his counter
                    // indoors only (a clerk model standing on a street corner is no counter): GTA IV's interior under him
                    int room = Room(p); if (room != 0) roomSeen = true; else if (roomSeen) continue;
                    string key = ShopKey(p); Till t;
                    if (!tills.TryGetValue(key, out t))
                    {   // a counter is where he stood still on two scans in a row
                        Vector3 was; if (!stillAt.TryGetValue(p, out was) || was.DistanceTo(p.Position) > 0.5f) { stillAt[p] = p.Position; continue; }
                        Till nt = LearnCounter(p,ClerkKind(p),true); tills[key] = nt;
                        Log("register: " + ClerkKind(p) + " " + key + " at " + (int)p.Position.X + ", " + (int)p.Position.Y + ", " + (int)p.Position.Z + " (interior " + room + "), " +
                            (nt.obj == Vector3.Zero ? "no till object - in front of him" : "the till " + nt.obj.DistanceTo(p.Position).ToString("0.0", CultureInfo.InvariantCulture) + " m from him"));
                    }
                    else if ((t.clerk == null || !t.clerk.Exists() || !t.clerk.isAlive) && p.Position.DistanceTo(t.at) < 2.5f) t.clerk = p;      // a new clerk at that counter
                }
                catch { }
            }
        ScanCounter(me);
        if (stillAt.Count > 60) stillAt.Clear();
        if (tills.Count > 80)
        {   // forget the far ones
            List<string> far = new List<string>();
            foreach (KeyValuePair<string, Till> kv in tills) { try { if (kv.Value.at.DistanceTo(me.Position) > 250f) far.Add(kv.Key); } catch { far.Add(kv.Key); } }
            foreach (string k in far) tills.Remove(k);
        }
    }
    // his hands in the till while the bar runs: WAiNK's door-handle reach (missray1, it loads in every episode), upper body only,
    // turned to the counter first
    const string TILL_DICT = "missray1", TILL_CLIP = "locked_door_loop";
    // (UV4c: he turned to where the clerk had stood and reached at the shelves) the register sits on the counter in front of
    // the clerk: half a metre along the way he faced
    // (UV4d: in the Russian shop the till is BESIDE the clerk, he still faced the shelves) the till object itself, GTA IV's shop
    // till models (interiors/generic/retail_*.ide), the nearest within 3 m of where the clerk stood; else in front of him
    static readonly string[] TILL_MODELS = { "CJ_SHOP_Till_1", "CJ_till_2", "CJ_SHOP_TILL_TRAY" };
    static Vector3 TillObject(Vector3 at){
        GTA.Object unused;
        return TillObject(at,out unused);
    }
    static Vector3 TillObject(Vector3 at,out GTA.Object prop)
    {
        prop=null;
        Vector3 best = Vector3.Zero; float bd = 3f;
        foreach (string m in TILL_MODELS)
        {
            try
            {
                foreach (GTA.Object o in World.GetAllObjects(new Model(m)))
                {
                    try { if (o == null || !o.Exists()) continue; Vector3 q = o.Position; float dx = q.X - at.X, dy = q.Y - at.Y, d = (float)Math.Sqrt(dx * dx + dy * dy); if (d < bd && Math.Abs(q.Z - at.Z) < 2f) { bd = d; best = q; prop=o; } } catch { }
                }
            }
            catch { }
        }
        return best;
    }
    static Vector3 TillPoint(Till t)
    {
        if (t.anchor != null) return t.anchor.at;
        if (t.obj != Vector3.Zero) return t.obj;
        float r = t.hd * (float)Math.PI / 180f; return t.at + new Vector3(-(float)Math.Sin(r) * 0.55f, (float)Math.Cos(r) * 0.55f, 0f);
    }
    void TillReach(Ped me, Vector3 at, bool on)
    {
        try
        {
            if (!on) { Function.Call("CLEAR_CHAR_SECONDARY_TASK", me); return; }
            me.Heading = (float)(Math.Atan2(-(at.X - me.Position.X), at.Y - me.Position.Y) * 180.0 / Math.PI);
            if (Function.Call<bool>("HAVE_ANIMS_LOADED", TILL_DICT)) Function.Call("TASK_PLAY_ANIM_SECONDARY_UPPER_BODY", me, TILL_CLIP, TILL_DICT, 4.0f, 1, 0, 0, 0, -1);
            else Log("register: the reach is not loaded - no hands");
        }
        catch (Exception ex) { Log("register: reach - " + ex.Message); }
    }
    bool ClerkAway(Till t,bool verify=false)
    {
        try { if (t.clerk != null && t.clerk.Exists() && t.clerk.isAlive && !t.clerk.isInVehicle() && t.clerk.Position.DistanceTo(t.at) < 2.5f) return false; } catch { }
        // Cache only the local population query. The tracked clerk above is
        // checked immediately, and completion always verifies the register.
        double now=Now();
        if(!verify && now<t.checkClerkAt)return t.clerkGone;
        t.checkClerkAt=now+.32;
        t.clerkGone=false;
        Ped[] ps = null; try { ps = World.GetPeds(t.anchor!=null?t.anchor.at:t.at, 2.5f); } catch { return false; }
        if (ps != null) foreach (Ped p in ps) { try { if (p != null && p.Exists() && p.isAlive && !p.isInVehicle() && IsClerk(p)) return false; } catch { } }
        t.clerkGone=true;
        return true;
    }
    static bool DrawerSide(Till t,Vector3 pos) {
        if(t.anchor!=null)return t.anchor.AtDrawer(pos);
        // Unmapped shops have no audited surface. Keep the action beside
        // the learned staff position and do not place a speculative mesh.
        return t.at.DistanceTo(pos)<1.4f;
    }
    string TillHere(Ped me)
    {
        string best = null; float bd = RegisterRange; Vector3 m = me.Position;
        foreach (KeyValuePair<string, Till> kv in tills)
        {
            try
            {
                if(kv.Value.room!=0 && kv.Value.room!=currentRoom)continue;
                if(!DrawerSide(kv.Value,m))continue;
                Vector3 a = kv.Value.obj==Vector3.Zero?kv.Value.at:kv.Value.obj; float dx = a.X - m.X, dy = a.Y - m.Y, d = (float)Math.Sqrt(dx * dx + dy * dy);
                if (d < bd && Math.Abs(a.Z - m.Z) < 1.8f && RegisterPresent(kv.Value,currentRoom)) { bd = d; best = kv.Key; }
            }
            catch { }
        }
        if (best == null || !ClerkAway(tills[best])) return null;
        return best;
    }

    // ------------------------------------------------------------------ drawing
    static bool HudAlive()
    {
        try { object al = AppDomain.CurrentDomain.GetData("VIHud.Alive"); return al is int && Math.Abs(unchecked(Environment.TickCount - (int)al)) < 2000; } catch { return false; }
    }
    static bool HudHelp(string lines)
    {
        try
        {
            if (!HudAlive()) return false;
            AppDomain d = AppDomain.CurrentDomain;
            string q = d.GetData("VI.HelpQ") as string; d.SetData("VI.HelpQ", (q ?? "") + lines); return true;
        }
        catch { return false; }
    }
    void Txt(string s, float x, float y, float sc, int r, int g, int b, int a)
    {
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", r, g, b, a);
        Function.Call("SET_TEXT_CENTRE", false); Function.Call("SET_TEXT_RIGHT_JUSTIFY", false); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0);
        Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y, "STRING", s);
    }
    void TxtC(string s, float x, float y, float sc, int r, int g, int b, int a)
    {
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", r, g, b, a);
        Function.Call("SET_TEXT_CENTRE", true); Function.Call("SET_TEXT_RIGHT_JUSTIFY", false); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0);
        Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y, "STRING", s);
    }
    void Rect(float x, float y, float w, float h, int r, int g, int b, int a) { Function.Call("DRAW_RECT", x + w / 2f, y + h / 2f, w, h, r, g, b, a); }
    string KeyCap() {
        if(padSeen) switch(PadButton) {
            case 0x1000:return "A";case 0x2000:return "B";case 0x4000:return "X";case 0x8000:return "Y";
            case 0x100:return "LB";case 0x200:return "RB";case 0x40:return "LS";case 0x80:return "RS";
            case 1:return "UP";case 2:return "DOWN";case 4:return "LEFT";case 8:return "RIGHT";
        }
        if(UseKey==32)return "SPACE";
        if(UseKey==13)return "ENTER";
        return (UseKey>=65 && UseKey<=90)||(UseKey>=48 && UseKey<=57)?((char)UseKey).ToString():"USE";
    }

    void DrawCard(Ped p, string mode)
    {
        string title = mode == "stick" ? "STICK UP" : mode == "shop" ? "ROB THE REGISTER" : "MUG";
        string sub = mode == "stick" ? "HAND IT OVER" : mode == "shop" ? (ClerkKind(p) + " TILL") : "TAKE WHAT HE HAS";
        CardBox(title, sub, p.Position+new Vector3(0,0,.55f));
    }
    string hint;
    double hintProgress;
    Vector3 hintAt;
    bool hintCash, statusReady, linkedCamera;
    void CardBox(string title, string sub, Vector3 at)
    {
        if(!Prompts)return;
        if(uiOk) {
            hint=title=="STICK UP" || title=="MUG" || title=="ROB THE REGISTER"?title:
                title.StartsWith("CASH")?(sub=="ACCEPT CASH"?"ACCEPT $":"TAKE $")+MoneyText(looseCash):
                sub=="COLLECT MARKED BILLS"?"MARKED BILLS":sub;
            hintCash=title=="BANK OF LIBERTY" || title=="RESERVE" || title.StartsWith("CASH");
            hintProgress=-1;hintAt=at;return;
        }
        if (Prompts && HudAlive())
        {
            if (HudHelp("0.30||" + title + "\n0.25|" + KeyCap() + "|" + sub + "\n")) return;
        }
        try
        {
            Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
            float x = 0.70f, y = 0.58f, w = 0.20f;
            Rect(x, y, w, 0.040f, 12, 14, 18, 228);
            Txt(title, x + 0.010f, y + 0.008f, 0.30f, 240, 240, 244, 255);
            Rect(x, y + 0.040f, w, 0.040f, 12, 14, 18, 200);
            Rect(x + 0.010f, y + 0.048f, 0.018f, 0.024f, 238, 238, 240, 245);
            Txt(KeyCap(), x + 0.0125f, y + 0.049f, 0.24f, 12, 12, 14, 255);
            Txt(sub, x + 0.034f, y + 0.049f, 0.26f, 232, 232, 236, 255);
        }
        catch { }
    }
    void DrawProgress() { DrawBar("ROBBING THE REGISTER", RobProgress(),robClerk.Position+new Vector3(0,0,.55f)); }
    void DrawBar(string label, double pr, Vector3 at)
    {
        if(!Prompts)return;
        if(uiOk){hint=label;hintAt=at;hintProgress=Math.Max(0,Math.Min(1,pr));hintCash=false;return;}
        try
        {
            Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
            float x = 0.40f, y = 0.60f, w = 0.20f, h = 0.012f;
            Rect(x, y, w, h, 10, 10, 12, 190);
            Rect(x + 0.002f, y + 0.002f, (float)((w - 0.004f) * pr), h - 0.004f, 226, 62, 52, 235);
            TxtC(label, 0.5f, y - 0.020f, 0.28f, 240, 240, 244, 255);
        }
        catch { }
    }

    // ------------------------------------------------------------------ (1209b, Nexus P5 e/f) the bag, the footage, the face
    // Retain a single in-flight credit until the wallet can be read again.
    int pendingDue, pendingBefore, pendingRate, pendingAmount;
    string pendingLocation;
    void StashTick(Ped me, double now)
    {
        if (!BagOn || transferring!=null || bankInside || bagCash <= 0 || now < stashNext) return; stashNext = now + 0.5;
        Vector3 at; string where = NearStash(me.Position, StashRange, out at); stashHot = false;
        if (where == null) return;
        int w; try { w = Player.WantedLevel; } catch { return; }
        if (w > 0) { stashHot = true; return; }        // lose the cops first: the bag's line says so
        BeginCredit(bagCash,Launderers()?StashRate:100,where,now);
    }
    int ExchangeBag(int expected,int rate){
        if(!Enabled || !BagOn || pendingDue>0 || cashDue>0 || transferring!=null || bankInside ||
           expected<=0 || expected!=bagCash || rate<1 || rate>100 || Player.WantedLevel>0)return 0;
        return BeginCredit(expected,rate,null,Now());
    }
    int BeginCredit(int bag,int rate,string where,double now){
        int due=Math.Max(1,(int)Math.Round((long)bag*rate/100.0));
        // The wallet can reject, cap, or apply a write before throwing.
        // Observe the resulting balance instead of issuing a second credit.
        int before;
        try {before=Player.Money;} catch {return 0;}
        if((long)before+due>int.MaxValue){stashNext=now+2;return 0;}
        pendingDue=due;pendingBefore=before;pendingRate=rate;
        pendingAmount=bag;pendingLocation=where;
        try {Player.Money=before+due;} catch {}
        return ConfirmStash(now,true);
    }
    int ConfirmStash(double now,bool immediate=false){
        if(pendingDue<=0)return 0;
        int balance;
        try {balance=Player.Money;} catch {return -1;}
        int due=pendingDue, rate=pendingRate, bag=pendingAmount;
        string where=pendingLocation;
        pendingDue=0;pendingLocation=null;
        int paid=(int)Math.Max(0L,Math.Min((long)due,(long)balance-pendingBefore));
        if(paid<=0){stashNext=now+2;return 0;}
        // Convert only a partial payout back to whole carried dollars.
        // A subsequent deposit at this rate pays the outstanding difference.
        int balanceLeft=paid==due?0:Math.Min(bag-1,(int)Math.Round((long)(due-paid)*100.0/rate));
        bagCash=Math.Max(0,bagCash-bag)+balanceLeft;
        SaveState();
        if(where==null){
            if(!immediate)Note("Bag payment   +$"+paid);
            return paid;
        }
        if(bagCash>0)Note("Stashed $"+paid+"  /  $"+bagCash+" still in the bag");
        else Note("Bag stashed at the "+where+" - $"+paid+(paid<bag?" of $"+bag:""));
        Log("bag: stash "+where+" carried="+bag+" rate="+rate+" paid="+paid+" left="+bagCash);
        return paid;
    }
    static bool Launderers() { try { object v = AppDomain.CurrentDomain.GetData("VI.Drugs.Launder"); return v is bool && (bool)v; } catch { return false; } }
    // (1210) VI Drugs' dealers take the bag (dirty money): f(0) = what is in it, f(n) takes up to n and gives it back
    // (1.2) VI Safe: a safe's cash into the bag (stashed like the till's); with the bag off, straight to the wallet. Returns the bag.
    int CarryCash(int amount){
        // The physical bag and trunk are combined by the existing save format.
        int room=(int)Math.Max(0L,(long)int.MaxValue-bagCash-cargo);
        int n=Math.Min(room,amount);
        if(n<=0)return 0;
        bagCash+=n;AddToTotal(n);
        return n;
    }
    int BagAdd(int n)
    {
        if (n <= 0) return bagCash;
        if (!Enabled || !BagOn) {
            int paid=GiveQuiet(n);
            Log("safe: credit "+paid+" (bag off)");return 0;
        }
        int held=CarryCash(n);
        if(held>0)SaveState();
        Log("bag: +$"+held+" from a safe = $"+bagCash);
        return bagCash;
    }
    int BagTake(int n)
    {
        if (!Enabled || !BagOn || pendingDue>0 || bagCash <= 0) return 0;
        if (n <= 0) return bagCash;
        int took = Math.Min(n, bagCash); bagCash -= took; SaveState();
        Log("bag: a dealer took $" + took + " (dirty money), $" + bagCash + " left");
        return took;
    }
    // (1210) a mugging's valuables go to VI Drugs (sold to a fence or any dealer): only while its specialities are on
    static readonly string[] LOOT = { "a watch", "a phone", "a gold chain", "a ring", "earbuds", "a bracelet" };
    string Loot()
    {
        if (rnd.NextDouble() >= LootChance) return null;
        Converter<string, int> f = null; try { f = AppDomain.CurrentDomain.GetData("VI.LootAdd") as Converter<string, int>; } catch { }
        if (f == null) return null;
        string what = LOOT[rnd.Next(LOOT.Length)];
        int got = 0; try { got = f(what); } catch (Exception ex) { Log("loot: " + ex.Message); }
        return got > 0 ? what : null;
    }
    // (1209b) without VI HUD's VIMinimap.cs nothing publishes "VI.Safehouses": then the map's own safehouse blips, scanned here
    // every 10 s - every blip type, the safehouse icon - as x, y, z triples
    float[] shCache; double shAt = -99; int shSaid = -1;
    float[] SafehouseBlips()
    {
        double now = Now(); if (shCache != null && now - shAt < 10.0) return shCache; shAt = now;
        List<float> l = new List<float>();
        foreach (BlipType t in (BlipType[])Enum.GetValues(typeof(BlipType)))
        {
            Blip[] bs = null; try { bs = Blip.GetAllBlipsOfType(t); } catch { }
            if (bs == null) continue;
            foreach (Blip b in bs) { try { if (b != null && b.Exists() && b.Icon == BlipIcon.Building_Safehouse) { Vector3 q = b.Position; l.Add(q.X); l.Add(q.Y); l.Add(q.Z); } } catch { } }
        }
        shCache = l.ToArray();
        if (shCache.Length / 3 != shSaid) { shSaid = shCache.Length / 3; System.Text.StringBuilder sb = new System.Text.StringBuilder(); for (int i = 0; i + 2 < shCache.Length; i += 3) sb.Append(" (" + (int)shCache[i] + ", " + (int)shCache[i + 1] + ")"); Log("safehouses on the map: " + shSaid + sb.ToString()); }
        return shCache;
    }
    // the nearest safehouse (VI Minimap's scan of the map's safehouse blips, "VI.Safehouses") or garage he owns (VI Garage)
    string NearStash(Vector3 p, float range, out Vector3 at)
    {
        at = p; string best = null; float bd = range;
        try
        {
            float[] sf = AppDomain.CurrentDomain.GetData("VI.Safehouses") as float[];
            if (sf == null) sf = SafehouseBlips();
            if (sf != null) for (int i = 0; i + 2 < sf.Length; i += 3)
                {
                    float dx = p.X - sf[i], dy = p.Y - sf[i + 1], d = (float)Math.Sqrt(dx * dx + dy * dy);
                    if (d < bd && Math.Abs(p.Z - sf[i + 2]) < 25f) { bd = d; best = "safehouse"; at = new Vector3(sf[i], sf[i + 1], sf[i + 2]); }
                }
        }
        catch { }
        try
        {
            string g = AppDomain.CurrentDomain.GetData("VI.Garage") as string;
            if (g != null) foreach (string ln in g.Split('\n'))
                {
                    string[] c = ln.Split('|'); if (c.Length < 11 || c[0] != "G" || c[6] != "1") continue;
                    float x, y;
                    if (!float.TryParse(c[9], NumberStyles.Float, CultureInfo.InvariantCulture, out x) || !float.TryParse(c[10], NumberStyles.Float, CultureInfo.InvariantCulture, out y)) continue;
                    float dx = p.X - x, dy = p.Y - y, d = (float)Math.Sqrt(dx * dx + dy * dy);
                    if (d < bd) { bd = d; best = "garage"; at = new Vector3(x, y, -1000f); }
                }
        }
        catch { }
        return best;
    }

    // Project IV6 • Liberty City activities. The bank is the streamed Bank3 hall.
    const int HALL=95416941, LOBBY=907217114, LANDING=1363685355, STAIRS=750305400, LOWER=960532882;
    bool Reserve=true;
    int ReserveCash=900;
    const int Tellers=3, CorridorBags=2, BonusDesk=Tellers+CorridorBags;
    const int CorridorMask=((1<<CorridorBags)-1)<<Tellers;
    // The corridor and inner room share one key. Only a player who has
    // stepped beyond the inner threshold can see or collect the extra bag.
    bool inInnerVault;
    static bool InnerVault(int room,Vector3 p) {
        return room==LOWER && p.X< -16.55f && p.X> -21.80f &&
            p.Y> -478.25f && p.Y< -469.75f && p.Z>7.80f && p.Z<10.40f;
    }
    // Local Bank3 room membership only. No edits to the game's scripted gates or doors.
    bool InBranch(int room,Vector3 at){
        if(room==HALL)return SiteFor(room,at)==sites[0];
        if(room!=LOBBY && room!=LANDING && room!=STAIRS && room!=LOWER)return false;
        return at.X>-34 && at.X<11 && at.Y>-484 && at.Y< -450 && at.Z>6.9f && at.Z<19.5f;
    }
    const string BRANCH = "Bank3";
    static readonly Vector3[] windows = {
        new Vector3(-6.909f,-470.812f,15.33f), new Vector3(-9.736f,-466.526f,15.33f),
        new Vector3(-12.533f,-462.262f,15.33f)
    };
    static readonly Vector3[] desks = {
        new Vector3(-6.369f,-470.455f,15.364f), new Vector3(-9.196f,-466.169f,15.364f),
        new Vector3(-11.993f,-461.905f,15.364f),
        new Vector3(-8.80f,-473.16f,8.306f),new Vector3(-12.23f,-474.91f,8.306f),
        new Vector3(-17.90f,-475.25f,8.307f)
    };
    sealed class Site {
        internal int room;
        internal Vector3 screen,table;
        internal float heading,tableHeading;
        internal string label;
        internal double brokenUntil;
        internal Site(uint key,string caption,float x,float y,float z,float h,float tx=0,float ty=0,float tz=0,float th=0) {
            room=unchecked((int)key);label=caption;screen=new Vector3(x,y,z);heading=h;
            table=new Vector3(tx,ty,tz);tableHeading=th;
        }
    }
    static readonly Site[] sites={
        // Existing CJ_bank_mon on the staff divider. No furniture or duplicate screen.
        new Site(95416941u,"Records",-7.549f,-461.195f,15.33f,327f),
        new Site(2034592312u,"Back desk",880.650f,-447.600f,15.678f,180f,880.650f,-447.600f,14.855f,90f),
        new Site(2622973702u,"Side shelf",1280.830f,403.425f,22.363f,0f),
        new Site(1531961137u,"Laundry desk",1014.639f,-321.173f,20.056f,10f,1014.639f,-321.173f,19.233f,100f),
        new Site(1531961137u,"Laundry desk",1079.844f,637.243f,38.553f,90f,1079.844f,637.243f,37.730f,0f),
        new Site(1531961137u,"Laundry desk",-1044.757f,1127.088f,13.565f,90f,-1044.757f,1127.088f,12.742f,0f),
        new Site(3425766291u,"Office",-335.424f,1395.487f,13.057f,0f),
        new Site(3425766291u,"Office",972.236f,-173.687f,24.338f,197.5f),
        new Site(3425766291u,"Office",-1576.907f,465.260f,25.588f,332.5f),
        new Site(3760319085u,"Wall desk",-1578.883f,21.449f,9.849f,0f,-1578.883f,21.449f,9.026f,90f),
        new Site(3890357955u,"Shoe aisle",-285.726f,1355.908f,25.471f,90f,-285.726f,1355.908f,24.648f,0f),
    };
    static int KeyOf(Ped p) {
        try { GTA.Native.Pointer k=typeof(int); Function.Call("GET_KEY_FOR_CHAR_IN_ROOM",p,k); return (int)k; }
        catch { return 0; }
    }
    // NoDesk (1.3, his "why the broken table still there"): a security computer only stands where the room has furniture
    // for it. The sites with a table position needed a desk of ours (GB_desk0ffice01: broken, see-through, a computer in the
    // middle of the shop) - they get no computer, no desk and no footage offer. SiteFor still names them (shop keys).
    static Site SiteFor(int room,Vector3 pos) {
        foreach(Site s in sites)
            if(room==s.room && s.screen.DistanceTo(pos)<(room==HALL?30f:19f) && Math.Abs(pos.Z-s.screen.Z)<3.2f) return s;
        return null;
    }
    static bool Flag(string k) { return true.Equals(AppDomain.CurrentDomain.GetData(k)); }
    bool Banks=true, BagProp=true, TrunkBag=true, TillBag=false;
    int BankCash=600, BankCooldown=360, currentRoom, spent, desk=-1;
    double grab=-1, bankEnds=-1, nextBlip, payoutEnd=-1;
    float BankSeconds=3.2f;
    Vector3 pickup;
    int looseCash;
    bool bankInside,branchExpired; Blip bankPin;
    double branchMissingSince=-1;
    int bagObj, monitor, requestedBag, requestedMonitor;
    Ped wearer;
    double nextBag, nextMonitor, nextDamage;
    Vehicle storage;
    int cargo;
    Site recording;
    bool terminalReady, recordingConfirmed;
    int clockLast=-1;
    double sim=0.001;
    void Advance() {
        GTA.Native.Pointer t=typeof(int); Function.Call("GET_GAME_TIMER",t);
        int ms=(int)t;
        if(clockLast>=0) sim+=Math.Max(0,Math.Min(500,unchecked(ms-clockLast)))*.001;
        clockLast=ms;
    }
    static bool ExistsObj(int id) { return id!=0 && Function.Call<bool>("DOES_OBJECT_EXIST",id); }
    void Discard(ref int id,ref int requested) {
        try {
            if(ExistsObj(id)) {
                if(Function.Call<bool>("IS_OBJECT_ATTACHED",id)) Function.Call("DETACH_OBJECT",id,false);
                GTA.Native.Pointer p=typeof(int); p.Value=id; Function.Call("DELETE_OBJECT",p);
            }
        } catch(Exception e) { Log("prop cleanup "+e.Message); }
        id=0;
        if(requested!=0) { try { Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",requested); } catch {} requested=0; }
    }
    int Spawn(string name,Vector3 pos,ref int requested) {
        if(requested==0) { requested=new Model(name).Hash; Function.Call("REQUEST_MODEL",requested); }
        if(!Function.Call<bool>("HAS_MODEL_LOADED",requested)) { Function.Call("REQUEST_MODEL",requested); return 0; }
        GTA.Native.Pointer obj=typeof(int);
        Function.Call("CREATE_OBJECT_NO_OFFSET",requested,pos.X,pos.Y,pos.Z,obj,true);
        return (int)obj;
    }
    // One drawable per fit. Only the webbing changes between variants.
    struct CarryFit {
        public readonly float x,y,z,rx,ry,rz;
        public CarryFit(float x,float y,float z,float rx,float ry,float rz) {
            this.x=x; this.y=y; this.z=z; this.rx=rx; this.ry=ry; this.rz=rz;
        }
    }
    static readonly CarryFit[][] CarryFits = {
        new CarryFit[] {
            new CarryFit(0.129291f,0.012517f,0.006507f,-1.719955f,-1.263560f,-1.673028f),
            new CarryFit(0.087860f,0.024545f,-0.005567f,-1.707269f,-1.238855f,-1.637329f),
            new CarryFit(0.093439f,0.029205f,0.001929f,-1.653215f,-1.292275f,-1.696107f),
            new CarryFit(0.116820f,0.017787f,0.036028f,-1.138464f,-1.249686f,-2.137044f),
            new CarryFit(0.088795f,0.013709f,0.015899f,-1.533817f,-1.040323f,-1.958386f),
            new CarryFit(0.082898f,0.005390f,-0.007154f,-1.792409f,-1.194046f,-1.720990f),
            new CarryFit(0.038787f,0.052918f,-0.003604f,-1.724477f,-0.807996f,-1.777533f),
            new CarryFit(0.079718f,0.011248f,0.005466f,-1.620727f,-1.061467f,-1.901744f),
            new CarryFit(0.084250f,0.030833f,-0.020276f,-2.063835f,-1.111424f,-1.397526f),
            new CarryFit(0.083790f,0.032395f,-0.008233f,-1.860072f,-1.131773f,-1.479284f),
            new CarryFit(0.096001f,0.039854f,-0.005973f,-2.038548f,-1.319453f,-1.284510f),
            new CarryFit(0.088055f,0.010464f,-0.007621f,-1.850959f,-1.161788f,-1.684699f),
            new CarryFit(0.084348f,0.005294f,-0.006998f,-1.786651f,-1.175181f,-1.733021f),
            new CarryFit(0.086720f,0.010521f,-0.007207f,-1.832282f,-1.142187f,-1.713551f),
            new CarryFit(0.088063f,0.013776f,0.007047f,-1.606709f,-1.283143f,-1.756245f),
            new CarryFit(0.069035f,0.019927f,-0.001205f,-1.583146f,-0.983329f,-1.952523f),
            new CarryFit(0.086533f,0.016327f,-0.005228f,-1.752348f,-1.170367f,-1.687887f),
            new CarryFit(0.095251f,0.017193f,-0.010374f,-2.047129f,-1.241900f,-1.407931f),
        },
        new CarryFit[] {
            new CarryFit(0.097449f,-0.003916f,0.033570f,-1.448756f,-1.242828f,-1.999054f),
        },
        new CarryFit[] {
            new CarryFit(0.093466f,-0.009406f,0.005839f,-1.928827f,-1.115648f,-1.622135f),
            new CarryFit(0.049696f,0.022164f,-0.019599f,-1.919261f,-0.919259f,-1.656161f),
            new CarryFit(0.090042f,0.008146f,-0.003600f,-1.628818f,-0.997900f,-1.946339f),
            new CarryFit(0.110150f,-0.005215f,0.011541f,-1.934983f,-1.253954f,-1.471956f),
            new CarryFit(0.114736f,0.008241f,0.005064f,-1.869666f,-1.056048f,-1.667847f),
        },
    };
    static readonly CarryFit FoldedFit=new CarryFit(-.180751f,-.400775f,-.416355f,3.023956f,-.929703f,-1.767896f);
    bool BagStrap=true, attachedLong;
    int fittedTop=-1, fittedEpisode=-1;
    int trunkProp,trunkModel;
    void ShowTrunkBag(Vehicle car){
        if(ExistsObj(trunkProp))return;
        Vector3 min=new Vector3(),max=new Vector3();
        car.Model.GetDimensions(ref min,ref max);
        trunkProp=Spawn("CJ_MK_DRUG_BAG2",car.Position,ref trunkModel);
        if(!ExistsObj(trunkProp))return;
        try{
            Function.Call("SET_OBJECT_COLLISION",trunkProp,false);
            Function.Call("ATTACH_OBJECT_TO_CAR",trunkProp,car,0,0f,min.Y+.49f,min.Z+.99f,0f,0f,0f);
            if(!Function.Call<bool>("IS_OBJECT_ATTACHED",trunkProp)){
                Discard(ref trunkProp,ref trunkModel);return;
            }
            Discard(ref bagObj,ref requestedBag);wearer=null;nextBag=0;
        }catch{Discard(ref trunkProp,ref trunkModel);throw;}
    }
    void Wear(Ped me,double now) {
        // Use the folded model in an open trunk. During transfer exactly one
        // representation owns the bag. Commit the money only at the end.
        bool moving=transferring!=null && transferDuration>0 &&
            (Now()-transferAt)/transferDuration>=(collecting?.72:.48);
        bool trunk=transferring!=null && transferDuration>0 && (collecting?!moving:moving);
        if(trunk && BagOn && BagProp && transferring.Exists() &&
            Function.Call<bool>("IS_CAR_DOOR_FULLY_OPEN",transferring,5)){
            ShowTrunkBag(transferring);return;
        }
        if(trunkModel!=0 || trunkProp!=0)Discard(ref trunkProp,ref trunkModel);
        if(!BagProp || !BagOn || bagCash<=0 || (wearer!=null && wearer!=me)) {
            if(bagObj!=0 || requestedBag!=0) Discard(ref bagObj,ref requestedBag);
            wearer=null; nextBag=0; return;
        }
        if(now<nextBag) return;
        nextBag=now+.25;
        if(me.isInVehicle()) {
            if(bagObj!=0 || requestedBag!=0) Discard(ref bagObj,ref requestedBag);
            wearer=null; return;
        }
        if(requestedBag!=0 && attachedLong!=BagStrap) {
            Discard(ref bagObj,ref requestedBag); wearer=null;
        }
        attachedLong=BagStrap;
        bool attached=ExistsObj(bagObj) && Function.Call<bool>("IS_OBJECT_ATTACHED",bagObj);
        int episode=0, top=0;
        if(BagStrap) {
            // Clothing colours share the same geometry. Do not poll textures,
            // inventory or all the other clothing slots on every frame.
            episode=Function.Call<int>("GET_CURRENT_EPISODE");
            if(episode<0 || episode>=CarryFits.Length) episode=0;
            top=Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION",me,1);
            if(top<0 || top>=(CarryFits[episode].Length)) top=0;
        }
        if(attached && wearer==me) AppDomain.CurrentDomain.SetData("VI.DuffelWorn",Environment.TickCount);
        if(attached && wearer==me && fittedEpisode==episode && fittedTop==top)return;
        string name=BagStrap?"CJ_MK_DRUG_BAG":"CJ_MK_DRUG_BAG2";
        if(BagStrap){
            string fitted="vistrap"+episode+top.ToString("00",CultureInfo.InvariantCulture);
            if(Function.Call<bool>("IS_MODEL_IN_CDIMAGE",new Model(fitted).Hash)) name=fitted;
        }
        if(requestedBag!=0 && requestedBag!=new Model(name).Hash){
            Discard(ref bagObj,ref requestedBag);
            attached=false; wearer=null;
        }
        if(!attached){
            if(bagObj!=0)Discard(ref bagObj,ref requestedBag);
            bagObj=Spawn(name,me.Position,ref requestedBag);
            if(!ExistsObj(bagObj))return;
        }
        try {
            if(Function.Call<bool>("IS_OBJECT_ATTACHED",bagObj))Function.Call("DETACH_OBJECT",bagObj,false);
            CarryFit f=BagStrap?CarryFits[episode][Math.Min(top,CarryFits[episode].Length-1)]:FoldedFit;
            Function.Call("SET_OBJECT_COLLISION",bagObj,false);
            Function.Call("ATTACH_OBJECT_TO_PED",bagObj,me,13985,f.x,f.y,f.z,f.rx,f.ry,f.rz,0);
            fittedTop=top; fittedEpisode=episode; wearer=me;
            Log("duffel attached "+name+" "+bagObj+" episode="+episode+" top="+top+" refit="+attached);
        } catch { Discard(ref bagObj,ref requestedBag); wearer=null; throw; }
    }

    bool BagMarker=true;
    Blip cargoPin;
    Vehicle tagged;
    double nextTag;
    void HideCargoPin(){
        if(cargoPin!=null)try{if(cargoPin.Exists())cargoPin.Delete();}catch{}
        cargoPin=null;tagged=null;nextTag=0;
    }
    void CargoPin(){
        if(!BagMarker || cargo==0 || storage==null || !storage.Exists() || !TrunkBag || !BagOn){HideCargoPin();return;}
        if(tagged!=storage)HideCargoPin();
        if(Now()<nextTag)return;
        nextTag=Now()+2;tagged=storage;
        try{
            if(cargoPin!=null && cargoPin.Exists())return;
            cargoPin=storage.AttachBlip();
            if(cargoPin!=null){
                cargoPin.Name="Stowed bag";
                Function.Call("SET_BLIP_AS_SHORT_RANGE",cargoPin,false);
            }
        }catch{HideCargoPin();nextTag=Now()+5;tagged=storage;}
    }
    void CheckCargo() {
        if(cargo<=0) { storage=null; return; }
        if(storage==null || !storage.Exists() || !TrunkBag || !BagOn) {
            // A streamed-out car has no stable identity across loads. Recover its contents once.
            bagCash+=cargo; cargo=0; storage=null; SaveState(); Note("Stowed bag returned"); return;
        }
        if(Function.Call<bool>("IS_CAR_DEAD",storage)) {
            cargo=0; storage=null; SaveState(); Note("The car and its bag are gone");
        }
    }
    Vehicle transferring;
    Vector3 parkedAt;
    Ped carrier;
    bool collecting,openedLid,startedReach;
    double transferAt,transferDuration;
    float transferSeconds=1.45f;
    void EndTransfer(){
        Vehicle car=transferring;
        if(trunkProp!=0 || trunkModel!=0)Discard(ref trunkProp,ref trunkModel);
        if(car==null)return;
        transferring=null;
        AppDomain.CurrentDomain.SetData("VI.BagHandling",null);
        if(startedReach && carrier!=null && carrier.Exists())TillReach(carrier,Vector3.Zero,false);
        if(openedLid && !Flag("VI.Trunk.Open"))try{
            if(car.Exists() && !Function.Call<bool>("IS_CAR_DEAD",car))Function.Call("SHUT_CAR_DOOR",car,5);
        }catch{}
        startedReach=openedLid=false;carrier=null;
    }
    bool TrunkAction(Ped me) {
        bool ongoing=transferring!=null;
        if(!ongoing)return TransferStep(me);
        // Never re-target a different car halfway through a reach.
        if(carrier!=me || collecting!=(cargo>0) || (collecting && transferring!=storage) || !TransferStep(me)){
            Log("bag: transfer interrupted before commit");
            EndTransfer();
        }
        return true;
    }
    bool Parked(Vehicle v) {
        // An opening lid wakes vehicle physics. Keep tracking chassis movement
        // against the original parked position throughout the interaction.
        if(transferring==null)return Function.Call<bool>("IS_CAR_STOPPED",v);
        if(v.Speed>.55f || v.Position.DistanceTo(parkedAt)>.25f){
            Log("bag: car moved during transfer");
            return false;
        }
        return true;
    }
    bool TransferStep(Ped me) {
        if(!BagOn || !TrunkBag || (cargo==0 && bagCash==0) || Aiming() || Flag("VI.Trunk.Open")) return false;
        Vehicle v=transferring!=null?transferring:cargo>0?storage:World.GetClosestVehicle(me.Position,6f);
        if(v==null || !v.Exists() || v.Position.DistanceTo(me.Position)>6f ||
           !Function.Call<bool>("IS_THIS_MODEL_A_CAR",v.Model.Hash) || Function.Call<bool>("IS_CAR_DEAD",v) ||
           !Parked(v)) return false;
        Vector3 mn=new Vector3(),mx=new Vector3(); v.Model.GetDimensions(ref mn,ref mx);
        Vector3 rear=v.GetOffsetPosition(new Vector3(0,mn.Y-.35f,0));
        if(me.Position.DistanceTo(rear)>1.65f) return false;
        if(transferring==null) {
            if(Prompts) CardBox("TRUNK",(cargo>0?"RETRIEVE  $":"STOW  $")+MoneyText(cargo>0?cargo:bagCash),rear+new Vector3(0,0,.3f));
            if(transferSeconds>0)Function.Call("REQUEST_ANIMS",TILL_DICT);
            if(!Pressed())return true;
            carrier=me;transferring=v;parkedAt=v.Position;transferAt=Now();collecting=cargo>0;
            Log(collecting?"bag: retrieving at trunk":"bag: stowing at trunk");
            transferDuration=transferSeconds;
            if(transferDuration>0)try{
                if(!Function.Call<bool>("IS_CAR_DOOR_DAMAGED",v,5) && !Function.Call<bool>("IS_CAR_DOOR_FULLY_OPEN",v,5)){
                    Function.Call("OPEN_CAR_DOOR",v,5);openedLid=true;
                }
            }catch{}
        }
        AppDomain.CurrentDomain.SetData("VI.BagHandling",Environment.TickCount);
        double progress=transferDuration<=0?1:Math.Min(1,(Now()-transferAt)/transferDuration);
        if(progress<1){
            if(!startedReach && progress>=.18 && Function.Call<bool>("HAVE_ANIMS_LOADED",TILL_DICT)){
                TillReach(me,v.Position,true); startedReach=true;
            }
            DrawBar(collecting?"RETRIEVING BAG":"STOWING BAG",progress,rear+new Vector3(0,0,.3f));
            return true;
        }
        EndTransfer();
        if(cargo>0) {bagCash+=cargo;cargo=0;storage=null;Note("Bag retrieved");}
        else {storage=v;cargo=bagCash;bagCash=0;Note("Bag stowed in this car");}
        busyUntil=Now()+.65;SaveState();CargoPin();Wear(me,Now());
        Log("bag: transfer complete carried="+bagCash+" cargo="+cargo);
        return true;
    }
    [DllImport("VIMinimap.asi", CallingConvention=CallingConvention.Cdecl)]
    static extern void MM_BankPin(float x,float y,float z,int show);
    bool pinFallback,pinSent;
    void Pin(double now,bool show) {
        if(!pinFallback){
            if((!show && !pinSent) || (show && pinSent && now<nextBlip))return;
            try {
                MM_BankPin(DoorPrompt.X,DoorPrompt.Y,DoorPrompt.Z,show?1:0);
                pinSent=show; nextBlip=now+4;return;
            } catch(Exception ex){pinFallback=true;Log("stock bank marker "+ex.Message);}
        }
        if(!show) {
            if(bankPin!=null) { try { if(bankPin.Exists())bankPin.Delete(); } catch{} bankPin=null; }
            return;
        }
        if(now<nextBlip) return; nextBlip=now+4;
        if(bankPin!=null && bankPin.Exists()) return;
        bankPin=Blip.AddBlip(DoorPrompt);
        if(bankPin!=null) { bankPin.Name="Bank of Liberty"; Function.Call("SET_BLIP_AS_SHORT_RANGE",bankPin,true); }
    }
    void StopReach(Ped me) {
        if(transferring!=null)Log("bag: activity cancelled during transfer");
        EndTransfer();
        if((grab>=0 && desk<Tellers) || tillHold>=0 || footHold>=0) { if(me!=null) TillReach(me,Vector3.Zero,false); }
        if(robClerk!=null && robReach) { try { if(robClerk.Exists()) Function.Call("CLEAR_CHAR_SECONDARY_TASK",robClerk); } catch{} }
        activeTillProp=null;grab=footHold=tillHold=robStart=-1; desk=-1; target=robClerk=null; robShop=tillKey=mode="";
        testFoot=testRob=testTill=testMug=testStick=false;
    }
    void ExitBranch() {
        guard.Release();teller.Release();tellerAlarm=codeGiven=false;
        if(bankInside){
            AppDomain.CurrentDomain.SetData("VI.BankLoop",null);
            response=new Dispatch();
        }
        covering=resisting=surrendered=vaultOpen=false;
        securityAt=cameraUntil=0;vaultStart=-1;
        DropBills();
        if(bankInside && bankTake>0) {
            shopAt[BRANCH]=Now()+BankCooldown*2.0; SaveState();
        }
        bankEnds=branchMissingSince=-1;branchExpired=false;
        bankInside=false; inInnerVault=false; spent=0; grab=-1; desk=-1;
        bankTake=0;Array.Clear(receipts,0,receipts.Length);
        Array.Clear(tillTotal,0,tillTotal.Length);Array.Clear(packet,0,packet.Length);
        Array.Clear(gains,0,gains.Length);counterStart=-10;
    }
    // The lower floor can retain the hall's visibility set. Match the
    // active gameplay viewport to the player's current branch room. Give
    // the camera back as soon as the player leaves or a menu takes over.
    int vaultView, vaultRoom;
    bool vaultError;
    void VaultView(int room, bool active) {
        if (!active && vaultRoom==0) return;
        try {
            if (active) {
                GTA.Native.Pointer ptr=typeof(int);
                Function.Call("GET_GAME_VIEWPORT_ID",ptr);
                int v=ptr;
                if (v<=0) return;
                if (vaultRoom!=0 && vaultView!=v) VaultView(0,false);
                Function.Call("SET_ROOM_FOR_VIEWPORT_BY_KEY",v,room);
                if(vaultRoom!=room)Log("branch viewport "+v+" room "+room);
                vaultView=v;vaultRoom=room;
            } else {
                if(room!=0 && room!=vaultRoom) Function.Call("SET_ROOM_FOR_VIEWPORT_BY_KEY",vaultView,room);
                else Function.Call("CLEAR_ROOM_FOR_VIEWPORT",vaultView);
                Log("branch viewport released "+room);
                vaultRoom=0;
            }
        } catch(Exception ex) {
            if(!vaultError)Log("branch viewport unavailable "+ex.Message);
            vaultError=true;
        }
    }

    void ResetScene(Ped me) {
        HingeState(false);nearDoors=false;
        VaultView(0,false);
        StopReach(me); ExitBranch(); EndRecording(me); DropStation(me); Pin(0,false); HideCargoPin(); UiClear();
        Discard(ref bagObj,ref requestedBag); wearer=null;
        witnessAt=-1; witnessCaller=null; ClearShopCash();
    }
    bool bankReceipts=true;
    int bankTake;
    readonly int[] receipts=new int[desks.Length];
    readonly int[] tillTotal=new int[desks.Length];
    readonly int[] packet=new int[desks.Length];
    // Two larger packets followed by four smaller ones. Split the configured
    // face value cumulatively so rounding cannot create or lose a dollar.
    readonly double[] packetTime={.30,.455,.554,.728,.833,1};
    readonly int[] cumulative={5,10,12,14,16,18};
    int PacketTarget(int i,int step){return (int)((long)tillTotal[i]*cumulative[step]/18);}
    readonly int[] gains=new int[4];
    readonly double[] receivedAt=new double[4];
    double counterStart=-10;
    int counterFrom,counterTarget;
    int VisibleBag(double now){
        return bagCash==counterTarget?DisplayCount(now):bagCash;
    }
    int DisplayCount(double now){
        if(now-counterStart>=.30 || now<counterStart)return counterTarget;
        int step=Math.Min(9,1+(int)((now-counterStart)*30));
        return counterFrom+(int)Math.Round((counterTarget-counterFrom)*(step/9.0));
    }
    bool Settle(Ped me,int index,int amount,double now){
        if(amount<=0)return true;
        int paid=BagOn?CarryCash(amount):PayWallet(amount,index);
        if(paid>0)DeskPaid(me,index,paid,now);
        if(paid==amount)return true;
        StopReach(me);
        Note(paid<0?"Checking wallet...":index>=Tellers?
            (BagOn?"Bag full. Cash remains here.":"Check your wallet. Cash remains here."):
            (BagOn?"Bag full. Cash remains at the desk.":"Check your wallet. Cash remains at the desk."));
        busyUntil=now+.5;
        return false;
    }
    void DeskPaid(Ped me,int index,int amount,double now){
        if(amount<=0)return;
        // Only confirmed money restarts inactivity. Room changes and input never do.
        bankEnds=now+180;
        bool opening=bankTake==0;
        if(opening){
            totalJobs++;
            shopAt[BRANCH]=now+BankCooldown*2.0;
        }
        receipts[index]+=amount;
        bankTake+=amount;
        for(int j=gains.Length-1;j>0;j--){gains[j]=gains[j-1];receivedAt[j]=receivedAt[j-1];}
        gains[0]=amount;receivedAt[0]=now;
        if(BagOn){
            int before=bagCash-amount;
            counterFrom=counterTarget==before?DisplayCount(now):before;
            counterTarget=bagCash;counterStart=now;
        }
        SaveState();
        if(opening){
            if(!security){Stars(3);WitnessTick(me,null);StartRecording(me);}
            else response.Alert(now,16);
        }
    }
    void CloseDesk(Ped me,int done,double now){
        StopReach(me);
        spent|=1<<done;
        ClearDesk(done);
        int cash=receipts[done];
        if(done<Tellers && Reserve && (spent&7)==(1<<done))Note("Reserve access  /  Downstairs");
        else if(!bankReceipts || !uiOk) Note((done==BonusDesk?"Bonus bag  $":done>=Tellers?"Reserve bag  $":"Desk total  $")+cash);
        Log("Bank3 desk "+done+" paid "+cash+" collected mask "+spent);
        busyUntil=now+.5;
    }
    static string MoneyText(int cash){return cash.ToString("N0",CultureInfo.InvariantCulture);}
    void Number(float x,float y,float cap,int rgb,string text,float alpha){
        ui.AppendFormat(CultureInfo.InvariantCulture,"N R{0:0.##} {1:0.##} {2:0.##} {3} {4} {5} {6:0.##} 10 255 255 255 0|{7}|\n",
            1258f-x,y,cap,(rgb>>16)&255,(rgb>>8)&255,rgb&255,alpha,text);
    }
    static void Disc(Ink h,float x,float y,int ink,float alpha){
        h.B(x-11.6f,y-11.6f,23.2f,23.2f,ink,.92f*alpha,11.6f);
        h.B(x-8,y-8,16,16,0x373841,.55f*alpha,8);
    }
    // Filled polygons use absolute 1280 coordinates. Match the native
    // right edge when the player changes the HUD margin.
    float moneyMargin=22;
    void MeasureMargin(){
        moneyMargin=22;
        try{
            string file=Path.Combine(dir,"VIMinimap\\VIMinimap.ini");
            if(!File.Exists(file))return;
            bool look=false;
            foreach(string raw in File.ReadAllLines(file)){
                string line=raw.Split(';')[0].Trim();
                if(line.StartsWith("["))look=line.Equals("[Look]",StringComparison.OrdinalIgnoreCase);
                if(!look)continue;
                var part=line.Split('=');
                float value;
                if(part.Length==2 && part[0].Trim().Equals("HudMargin",StringComparison.OrdinalIgnoreCase) &&
                   float.TryParse(part[1],NumberStyles.Float,CultureInfo.InvariantCulture,out value) && !float.IsNaN(value)){
                    moneyMargin=Math.Min(200,Math.Max(0,value));return;
                }
            }
        }catch{}
    }
    void Bills(Ink h,float x,float y,float a){
        Disc(h,x,y,0x11131B,a);
        float u=h.scaleX;
        float mid=h.Edge?1280-(moneyMargin+1258-x)*u:h.origin+(x-h.origin)*u;
        // Lower folded edge, top note, and the dark printed seal.
        h.Q(0xD0D1D7,.94f*a,mid-8*u,y+3.1f,mid-1.7f*u,y+5.8f,mid-1.7f*u,y+7,mid-8*u,y+4.2f);
        h.Q(0xFCFCFF,a,mid-1.7f*u,y+5.8f,mid+8*u,y+.05f,mid+8*u,y+1.4f,mid-1.7f*u,y+7);
        h.Q(0xFBFBFE,a,mid-8.3f*u,y+1,mid+1.7f*u,y-5.8f,mid+8.3f*u,y-2.1f,mid-1.7f*u,y+4.3f);
        h.B(x-2.45f,y-2.25f,4.9f,3.48f,0x202029,a,1.7f);
    }
    bool walletPopup,linkedMoney;
    void Receipts(Ink h,float x,float y,double now){
        if(!bankInside || !bankReceipts || bankTake==0 || (linkedMoney && !BagOn))return;
        if(walletPopup)y=Math.Max(y,bankTake!=bagCash && BagOn?362:345);
        if(bankTake!=bagCash && BagOn)h.Letter(x+9,y-23,10,0xC5F9EB,"Bank haul  $"+MoneyText(bankTake),22,1);
        for(int i=0;i<gains.Length;i++){
            double age=now-receivedAt[i];
            if(gains[i]<=0 || age>=3.12)continue;
            float a=(float)Math.Min(1,(3.12-age)/.36),slide=(float)Math.Max(0,1-age/.18);
            float cx=x+slide*slide*4,cy=y+slide*slide*5;
            h.Letter(cx-17.7f,cy,12f,0xFFFFFF,"+ $"+MoneyText(gains[i]),22,a);
            Bills(h,cx,cy,a);y+=26.67f;
        }
    }
    // The customer ledge, slot and staff worktop are separate surfaces.
    // The slot is not a cashier. A customer can see directions, never collect.
    static readonly Vector3 StaffNormal=new Vector3(.834f,.551f,0f);
    static readonly Vector3 StaffAcross=new Vector3(-.551f,.834f,0f);
    const int BundleCount=6;
    static Vector3 BundlePoint(int i,int k) {
        // Two stacks in the gap between the monitor base and keyboard.
        // CJ_CASH_PILE_1 measures 64.94 mm high. Take the top layer first.
        float v=k%2==0?.750f:.545f;
        return windows[i]+StaffNormal*v+StaffAcross*.184f+new Vector3(0,0,.034f+(2-k/2)*.065f);
    }
    static float StaffDepth(int i,Vector3 pos) {
        Vector3 delta=pos-desks[i];
        return delta.X*.834f+delta.Y*.551f;
    }
    static bool StaffReach(int i,Vector3 pos) {
        Vector3 delta=pos-desks[i];
        return StaffDepth(i,pos)>.31f && Math.Abs(delta.Z)<.62f &&
            Math.Abs(delta.Y*.834f-delta.X*.551f)<.84f && pos.DistanceTo(desks[i])<1.29f;
    }
    static int PublicWindow(Vector3 pos) {
        for(int i=0;i<Tellers;i++)
            if(StaffDepth(i,pos)<-.51f && pos.DistanceTo(windows[i])<1.85f)return i;
        return -1;
    }
    // Slots 0..5 are the original desk/bag identities. Each teller gets
    // five more packets. The final packet always uses its original slot.
    static int BillSlot(int i,int k) {
        return i>=Tellers || k==BundleCount-1 ? i : desks.Length+i*(BundleCount-1)+k;
    }
    readonly int[] bills=new int[desks.Length+Tellers*(BundleCount-1)];
    readonly int[] billModels=new int[desks.Length+Tellers*(BundleCount-1)];
    double nextBills;
    void RemoveBill(int slot) {
        if(bills[slot]!=0 || billModels[slot]!=0)Discard(ref bills[slot],ref billModels[slot]);
    }
    void ClearDesk(int i) {
        RemoveBill(i);
        if(i<Tellers)for(int k=0;k<BundleCount-1;k++)RemoveBill(BillSlot(i,k));
    }
    void DropBills() {
        for(int i=0;i<bills.Length;i++)RemoveBill(i);
    }
    bool Eligible(int i){
        if(branchExpired || i<0 || i>=desks.Length || (spent&(1<<i))!=0)return false;
        if(i<Tellers)return currentRoom==HALL;
        return currentRoom==LOWER && Reserve && (spent&7)!=0 && (i!=BonusDesk || inInnerVault);
    }
    void BillProps(double now,Vector3 pos) {
        if(now<nextBills)return;
        nextBills=now+.30;
        int budget=3;
        for(int i=0;i<desks.Length;i++) {
            if(!Eligible(i))continue;
            bool low=i>=Tellers;
            if(!low && (StaffDepth(i,pos)<=0f || pos.DistanceTo(desks[i])>3.6f)){
                ClearDesk(i);continue;
            }
            for(int k=low?0:BundleCount-1;k>=(low?0:packet[i]);k--) {
                int slot=BillSlot(i,k);
                if(ExistsObj(bills[slot]))continue;
                int o=Spawn(low?"CJ_MK_DRUG_BAG2":"CJ_CASH_PILE_1",low?desks[i]:BundlePoint(i,k),ref billModels[slot]);
                bills[slot]=o;
                if(!ExistsObj(o)){nextBills=now+.10;return;}
                try {
                    Function.Call("SET_OBJECT_HEADING",o,low?0f:303.46f);
                    Function.Call("SET_OBJECT_COLLISION",o,false);
                    Function.Call("FREEZE_OBJECT_POSITION",o,true);
                    Function.Call("ADD_OBJECT_TO_INTERIOR_ROOM_BY_KEY",o,currentRoom);
                }catch {RemoveBill(slot);throw;}
                if(--budget==0){nextBills=now+.08;return;}
            }
        }
    }
    bool ReadyDesk(int i,Vector3 pos,bool active) {
        if(!Eligible(i))return false;
        if(i>=Tellers) {
            if(pos.DistanceTo(desks[i])>=(active?1.85f:1.65f))return false;
            // The optional bag must be reached on the open side of the cabinet.
            if(i==BonusDesk && (pos.X> -17.32f || pos.DistanceTo(desks[i])>=1.51f))return false;
            return ExistsObj(bills[i]);
        }
        if(!StaffReach(i,pos) || packet[i]>=BundleCount)return false;
        for(int k=packet[i];k<BundleCount;k++)if(!ExistsObj(bills[BillSlot(i,k)]))return false;
        return true;
    }
    int NextDesk(Vector3 pos) {
        int best=-1;float radius=2f;
        for(int i=0;i<desks.Length;i++) {
            if(!ReadyDesk(i,pos,false))continue;
            float d=desks[i].DistanceTo(pos);if(d<radius){best=i;radius=d;}
        }
        return best;
    }
    // Bank dispatch only requests an increase on a new event. GTA owns the pursuit.
    sealed class Dispatch {
        internal double due=-1, first=-1;
        internal int sent;
        internal bool vault, violent;
        internal void Alert(double now,double delay) {
            if(sent==0 && (due<0 || now+delay<due))due=now+delay;
        }
        internal int Poll(double now,bool leaving) {
            if(sent==0 && due>=0 && (leaving || now>=due))first=now;
            int target=violent?4:vault?3:first<0?0:!leaving && now-first>=35?3:2;
            if(target<=sent)return 0;
            sent=target;due=-1;return sent;
        }
    }
    Dispatch response=new Dispatch();
    bool security=true, guardOn=true, resisting, surrendered, vaultOpen, covering;
    double securityAt, vaultStart=-1, cameraUntil, guardDeadline;
    float lockSeconds=6;
    sealed class Employee {
        readonly string name;
        readonly Vector3 post;
        readonly float heading;
        internal Ped ped;
        int model;
        double deadline;
        bool attempted;
        internal Employee(string name,Vector3 post,float heading){
            this.name=name;this.post=post;this.heading=heading;
        }
        internal void Release(){
            try {if(ped!=null && ped.Exists())ped.Delete();} catch{}
            ped=null;
            if(model!=0){
                try{Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",model);}catch{}
                model=0;
            }
            attempted=false;
        }
        internal void Load(Ped me,double now){
            if(attempted)return;
            try{
                if(model==0){
                    model=new Model(name).Hash;deadline=now+5;
                    Function.Call("REQUEST_MODEL",model);
                }
                if(now>=deadline){Release();attempted=true;return;}
                if(!Function.Call<bool>("HAS_MODEL_LOADED",model) || me.Position.DistanceTo(post)<2)return;
                attempted=true;
                ped=World.CreatePed(new Model(name),post);
                if(ped==null || !ped.Exists()){Release();attempted=true;return;}
                // Posts are measured at the ped origin. Creation can add foot clearance,
                // leaving staff suspended for the first frames in the entrance sightline.
                Function.Call("SET_CHAR_COORDINATES_NO_OFFSET",ped,post.X,post.Y,post.Z);
                Function.Call("SET_ROOM_FOR_CHAR_BY_KEY",ped,HALL);
                ped.Heading=heading;
                ped.BlockPermanentEvents=true;
                Function.Call("TASK_STAND_STILL",ped,-1);
            }catch{Release();attempted=true;throw;}
        }
    }
    readonly Employee guard=new Employee("M_M_SECURITYMAN",new Vector3(-19,-468,15.41f),245f);
    readonly Employee teller=new Employee("F_Y_BANK_01",new Vector3(-6,-468.6f,15.41f),123f);
    bool tellerAlarm, codeGiven;
    void GuardPost(Ped me,double now){
        if((currentRoom!=HALL && currentRoom!=LOBBY) || bankTake>0 || !ShopCooled(BRANCH))return;
        guard.Load(me,now);
    }
    bool Covered(Ped p){
        return Function.Call<bool>("IS_PLAYER_FREE_AIMING_AT_CHAR",Player,p)
            || Function.Call<bool>("IS_PLAYER_TARGETTING_CHAR",Player,p);
    }
    void TellerReaction(Ped me,double now,bool aiming,bool crime){
        if((currentRoom==LOBBY || currentRoom==HALL) && bankTake==0 && ShopCooled(BRANCH))teller.Load(me,now);
        if(currentRoom!=HALL)return;
        Ped p=teller.ped;
        if(p==null || !p.Exists())return;
        if(!p.isAlive){response.violent=true;return;}
        if(!crime || tellerAlarm || codeGiven)return;
        if(aiming && me.Position.DistanceTo(p.Position)<8 && Covered(p)){
            codeGiven=true;
            Function.Call("TASK_HANDS_UP",p,24000);
            Note(Reserve?"Teller gave up the reserve code":"Teller surrendered");
            response.Alert(now,16);
        }else if(Sees(p,me)){
            tellerAlarm=true;
            Function.Call("TASK_COWER",p,30000);
            response.Alert(now,5);
            Note("Teller hit the alarm");
        }
    }
    void DispatchPolice(double now,bool leaving){
        int level=response.Poll(now,leaving);
        if(level==0)return;
        if(Player.WantedLevel<level){
            AppDomain.CurrentDomain.SetData("VI.WantedDirect",new int[]{Environment.TickCount,level});
            Stars(level);
        }
        Note(level==4?"Gunfire reported  /  NOOSE alerted":level==3?"Bank alarm  /  Backup requested":"LCPD responding");
        Log("Bank3 dispatch "+level);
    }
    void SecurityTick(Ped me,double now,bool suspended){
        if(!bankInside)return;
        if(!security){teller.Release();tellerAlarm=codeGiven=false;}
        if(!security || !guardOn){
            guard.Release();covering=resisting=surrendered=false;
        }
        if(!security || !FootageOn)cameraUntil=0;
        if(!security && response.due>=0)DispatchPolice(now,true);
        if(suspended || !security){vaultStart=-1;return;}
        bool shot=Function.Call<bool>("IS_CHAR_SHOOTING",me);
        if(shot)response.violent=true;
        if(now>=securityAt || (shot && response.sent<4)){
            securityAt=now+.20;
            if(now<cameraUntil)AppDomain.CurrentDomain.SetData("VI.BankLoop",Environment.TickCount);
            if(guardOn){
                try { GuardPost(me,now); }
                catch(Exception ex){Log("guard unavailable "+ex.Message);}
            }
            int weapon=Aiming()?(int)me.Weapons.Current.Type:0;
            bool aiming=currentRoom==HALL && weapon>=7 && weapon<=44 && weapon!=41;
            bool crime=aiming || shot || bankTake>0 || grab>=0;
            if(surrendered && !resisting && now>=guardDeadline)response.Alert(now,2);
            if(crime && currentRoom==HALL && sites[0].brokenUntil<=now && cameraUntil<=now){
                if(!footOffer)StartRecording(me);
                if(footOffer && recording==sites[0])response.Alert(now,8);
            }
            try{TellerReaction(me,now,aiming,crime);}catch(Exception ex){Log("teller unavailable "+ex.Message);}
            Ped officer=guard.ped;
            if(officer!=null && officer.Exists() && !resisting){
                if(!officer.isAlive){
                    response.violent=true;resisting=true;
                }else if(currentRoom==HALL && crime){
                    bool covered=aiming && Covered(officer);
                    if(!shot && !covering && !surrendered && covered && me.Position.DistanceTo(officer.Position)<7){
                        surrendered=true;
                        Function.Call("TASK_HANDS_UP",officer,18000);
                        guardDeadline=now+18;
                        response.Alert(now,16);
                        Note("Guard surrendered");
                    }
                    if(shot || ((!surrendered || now>=guardDeadline) && !covering && Sees(officer,me))){
                        covering=true;
                        response.Alert(now,2);
                        Function.Call("GIVE_WEAPON_TO_CHAR",officer,7,36,false);
                        Function.Call("SET_CURRENT_CHAR_WEAPON",officer,7,true);
                        officer.Task.AimAt(me,30000);
                        Note("Security called it in");
                    }
                    // Challenge an unarmed thief. Escalate on an armed threat.
                    if(covering && (shot || aiming)){
                        resisting=true;
                        Fight(officer,me);
                    }
                }
            }
        }
        DispatchPolice(now,false);
    }

    // The reserve time lock gates only our loot. Never force a mission door.
    bool ReserveLock(Ped me,double now){
        if(!security || vaultOpen || !Reserve || currentRoom!=LOWER || (spent&7)==0 || grab>=0){
            vaultStart=-1;return false;
        }
        Vector3 point=desks[Tellers];
        if(me.Position.DistanceTo(point)>1.95f || Aiming() || Function.Call<bool>("IS_PED_RAGDOLL",me)){
            vaultStart=-1;
            if(Prompts)HudHelp("0.26||VAULT   Approach the first reserve bag\n");
            return true;
        }
        if(!ExistsObj(bills[Tellers])){vaultStart=-1;return true;}
        if(vaultStart<0){
            CardBox("RESERVE",codeGiven?"USE RESERVE CODE":"START TIME LOCK",point);
            if(!Pressed())return true;
            vaultStart=now;
            response.vault=true;
            DispatchPolice(now,false);
        }
        double progress=(now-vaultStart)/(codeGiven?Math.Max(1,lockSeconds*.5):lockSeconds);
        if(progress<1)DrawBar("RELEASING RESERVE",progress,point);
        else {vaultOpen=true;vaultStart=-1;Note("Reserve unlocked");}
        return true;
    }
    void BranchTick(Ped me,double now) {
        Vector3 at=me.Position;
        bool here=Banks && InBranch(currentRoom,at);
        // A portal can briefly report no room while streaming. Preserve the
        // ledger in that gap but never offer pickups under an unknown key.
        if(!here && Banks && bankInside && at.X> -27.93f && at.X<7.4f &&
            at.Y> -479.15f && at.Y< -454.70f && at.Z>7.75f && at.Z<17.5f) {
            if(branchMissingSince<0)branchMissingSince=now;
            here=now-branchMissingSince<1.5 || Room(me)!=0;
        } else branchMissingSince=-1;
        inInnerVault=here && InnerVault(currentRoom,at);
        if(currentRoom!=LOWER || !Reserve || branchExpired)vaultStart=-1;
        if(bankInside && here){
            if(grab>=0 && !Eligible(desk))StopReach(me);
            for(int i=0;i<desks.Length;i++)
                if(!Eligible(i) && (bills[i]!=0 || billModels[i]!=0 ||
                    (i<Tellers && packet[i]<BundleCount && billModels[BillSlot(i,packet[i])]!=0)))ClearDesk(i);
        }
        if(here && !bankInside) StopReach(me);
        if(!here && bankInside) {
            if(Banks && security)DispatchPolice(now,true);
            if(grab>=0) StopReach(me);
            if(bankTake>0 && !(footOffer && recordingConfirmed)) Note(Player.WantedLevel>0?"Lose the cops":"Get the take home");
            ExitBranch();
        }
        bankInside=here;
        if(bankEnds>0 && now>=bankEnds) {
            // End collection without forfeiting the paid mask. Only a real
            // branch exit resets the ledger and starts the next cooldown.
            StopReach(me);DropBills();bankEnds=-1;branchExpired=true;
            Log("Bank3 inactive, locked collected mask "+spent);
        }
    }
    // Four independent hinges from Bank3's map placement. Leave position,
    // collision, room transitions and swing entirely to the game.
    static readonly Vector3 DoorPrompt=new Vector3(-27.92f,-464.39f,15.641f);
    static readonly float[] hingeY={-465.906f,-462.903f,-469.893f,-466.891f};
    readonly int[] hingeHashes=new int[2];
    int unlocked,seenLeaves;
    double nextDoor;
    bool nearDoors;
    void BankDoors(Ped me,double now){
        if(now<nextDoor)return;
        Vector3 p=me.Position;
        bool near=Banks && (bankInside || (Math.Abs(p.X+27.92f)<16 && Math.Abs(p.Y+466.4f)<14 && Math.Abs(p.Z-15.641f)<5));
        nextDoor=now+(near && !bankInside?.35:.7);
        if(!near && !nearDoors)return;
        nearDoors=near;
        if(near && seenLeaves==0 && !bankInside){
            Function.Call("REQUEST_COLLISION_AT_POSN",-26.25f,-464.39f,15.45f);
            GTA.Native.Pointer ip=typeof(int);
            Function.Call("GET_INTERIOR_AT_COORDS",-26.25f,-464.39f,15.45f,ip);
            if((int)ip!=0)Function.Call("ACTIVATE_INTERIOR",(int)ip,true);
        }
        HingeState(near);
    }
    void HingeState(bool enable){
        if(!enable && unlocked==0){seenLeaves=0;return;}
        if(hingeHashes[0]==0){
            hingeHashes[0]=new Model("CJ_BANK_DOOR_R").Hash;
            hingeHashes[1]=new Model("CJ_BANK_DOOR_L").Hash;
        }
        for(int i=0;i<hingeY.Length;i++){
            int bit=1<<i,hash=hingeHashes[i&1];float y=hingeY[i];
            if(!enable && (unlocked&bit)==0)continue;
            if(!Function.Call<bool>("DOES_OBJECT_OF_TYPE_EXIST_AT_COORDS",-27.92f,y,15.641f,1.25f,hash))continue;
            GTA.Native.Pointer state=typeof(int),angle=typeof(float);
            state.Value=2;
            Function.Call("GET_STATE_OF_CLOSEST_DOOR_OF_TYPE",hash,-27.92f,y,15.641f,state,angle);
            int locked=state;
            if(enable && (seenLeaves&bit)==0){
                Log("bank hinge "+i+" locked="+locked+" angle="+(float)angle);
                seenLeaves|=bit;
            }
            if(enable && locked==1){
                Function.Call("SET_STATE_OF_CLOSEST_DOOR_OF_TYPE",hash,-27.92f,y,15.641f,false,(float)angle);
                unlocked|=bit;
            }else if(!enable && locked==0){
                Function.Call("SET_STATE_OF_CLOSEST_DOOR_OF_TYPE",hash,-27.92f,y,15.641f,true,0f);
            }
        }
        if(!enable)unlocked=seenLeaves=0;
    }
    bool BankAction(Ped me,double now) {
        if(!bankInside) return false;
        if(grab>=0 && (Aiming() || Function.Call<bool>("IS_PED_RAGDOLL",me))){
            StopReach(me);return true;
        }
        if(branchExpired) {
            if(Prompts)HudHelp("0.26||LEAVE THE BANK\n");
            return true;
        }
        if(bankTake==0 && !ShopCooled(BRANCH)) {
            if(Prompts) HudHelp("0.26||BANK CLOSED   "+ShopLeft(BRANCH)+"\n"); return true;
        }
        if(currentRoom!=HALL && currentRoom!=LOWER)return bankTake>0;
        if(currentRoom==LOWER && (!Reserve || (spent&7)==0))return bankTake>0;
        Vector3 atDesk=me.Position;
        BillProps(now,atDesk);
        if(ReserveLock(me,now))return true;
        if(grab>=0) {
            bool low=desk>=Tellers;
            if(!ReadyDesk(desk,atDesk,true)) { StopReach(me); return true; }
            double pr=Math.Min(1,(now-grab)/(low?1.15:BankSeconds));
            DrawBar(desk==BonusDesk?"COLLECTING BONUS":low?"COLLECTING RESERVE":"COLLECTING MARKED BILLS",pr,desks[desk]);
            int done=desk;
            if(tillTotal[done]==0)tillTotal[done]=low?ReserveCash:BankCash+rnd.Next(0,9)*25;
            // Retain a desk's original roll, credited amount and progress if interrupted.
            // Each packet is a real ledger entry. A reserve bag is picked up whole.
            if(!low && BagOn && BankSeconds>=2.5f){
                while(packet[done]<packetTime.Length && pr>=packetTime[packet[done]]){
                    int slot=BillSlot(done,packet[done]);
                    if(!ExistsObj(bills[slot])){StopReach(me);return true;}
                    int target=PacketTarget(done,packet[done]);
                    if(!Settle(me,done,target-receipts[done],now))return true;
                    RemoveBill(slot);packet[done]++;
                }
            }
            if(pr>=1){
                if(Settle(me,done,tillTotal[done]-receipts[done],now))CloseDesk(me,done,now);
            }
            return true;
        }
        int i=NextDesk(atDesk);
        if(i<0) {
            if(currentRoom==LOWER){
                if(Prompts && Eligible(BonusDesk) && ExistsObj(bills[BonusDesk]))
                    HudHelp("0.26||BONUS BAG   Approach the bag\n");
                else if(Prompts) HudHelp((spent&CorridorMask)==CorridorMask?"0.26||RESERVE COLLECTED\n":"0.26||RESERVE   Approach a bag\n");
                return true;
            }
            int window=PublicWindow(atDesk);
            if(window>=0 && (spent&7)!=7) {
                if(Prompts)HudHelp("0.26||TELLER WINDOWS CLOSED   Go around the counter\n");
                if(actionEdge)Log("Bank3 customer side "+window+" refused, collected mask "+spent);
            } else if(Prompts && !recordingConfirmed) {
                if((spent&7)!=7)HudHelp("0.26||BANK OF LIBERTY   Find the cash behind the counter\n");
                else HudHelp(Reserve && (spent&CorridorMask)!=CorridorMask?"0.26||RESERVE DOWNSTAIRS   Or leave with the take\n":"0.26||LEAVE THE BANK\n");
            }
            return true;
        }
        if(i>=Tellers){
            Function.Call("REQUEST_ANIMS","pickup_object");
            if(Prompts)CardBox("RESERVE",i==BonusDesk?"TAKE BONUS BAG":"COLLECT BAG",desks[i]);
            if(Pressed()){
                desk=i;grab=now;
                if(Function.Call<bool>("HAVE_ANIMS_LOADED","pickup_object")){
                    Vector3 d=desks[i]-me.Position;
                    me.Heading=(float)(Math.Atan2(-d.X,d.Y)*180/Math.PI);
                    Function.Call("TASK_PLAY_ANIM",me,"pickup_med","pickup_object",4f,0,0,0,0,900);
                }
            }
            return true;
        }
        Function.Call("REQUEST_ANIMS",TILL_DICT);
        if(Prompts) CardBox("BANK OF LIBERTY","COLLECT MARKED BILLS",desks[i]);
        if(Pressed()) { desk=i; grab=now-(packet[i]>0?packetTime[packet[i]-1]*BankSeconds:0); TillReach(me,desks[i],true); }
        return true;
    }

    bool Filmed(Ped me) {
        // The HUD owns the camera map. When it isn't loaded use only locally verified rooms.
        var cb=AppDomain.CurrentDomain.GetData("VI.RetailCamera") as Converter<Ped,bool>;
        try {
            if(!LocalEnabled())return false;
            var at=SiteFor(KeyOf(me),me.Position);
            if(at==null || at.brokenUntil>Now())return false;
            if(Array.IndexOf(sites,at)<3)return cb==null || cb(me);
            return station==at && terminalReady && ExistsObj(mountedCamera) && UnitHealth(mountedCamera)>0;
        } catch { return false; }
    }
    int mountedCamera, cameraRequest;
    // Optional IV6 scene dressing. The three original camera rooms use the game map.
    // Positions are paired with the fixture order exported by the layout checker.
    static readonly Vector3[] mounts={
        Vector3.Zero,Vector3.Zero,Vector3.Zero,
        new Vector3(1014.562f,-320.736f,22.017f),
        new Vector3(1079.399f,637.243f,40.514f),
        new Vector3(-1045.201f,1127.088f,15.526f),
        new Vector3(-335.424f,1395.375f,14.633f),
        new Vector3(972.202f,-173.580f,25.914f),
        new Vector3(-1576.959f,465.161f,27.164f),
        new Vector3(-1578.883f,21.996f,12.060f),
        new Vector3(-287.068f,1355.908f,27.941f)
    };
    double tryCamera;
    int attempts;
    bool LocalEnabled() {
        var enabled=AppDomain.CurrentDomain.GetData("VI.StationCCTV") as Func<bool>;
        return enabled==null || enabled();
    }
    void Mount(double now) {
        if(now<tryCamera || ExistsObj(mountedCamera) || !LocalEnabled())return;
        int i=Array.IndexOf(sites,station);
        if(i<3 || i>=mounts.Length)return;
        mountedCamera=Spawn("bm_securitycam_01a",mounts[i],ref cameraRequest);
        if(ExistsObj(mountedCamera)){
            PlaceUnit(mountedCamera,station.heading,false);
            Log("Camera mounted "+i+" id="+mountedCamera);
        }else if(++attempts>=20){attempts=0;tryCamera=now+15;}
    }
    void ScreenLight(Ped me) {
        if(!terminalReady || station==null || me.Position.DistanceTo(station.screen)>5.5f)return;
        float angle=station.heading*.01745329252f;
        Vector3 p=station.screen+new Vector3(.42f*(float)Math.Sin(angle),-.42f*(float)Math.Cos(angle),.23f);
        Function.Call("DRAW_LIGHT_WITH_RANGE",p.X,p.Y,p.Z,74,166,227,.77f,footOffer && recording==station?1.65f:.78f);
    }

    Site station;
    int furniture, furnitureRequest, wreck, wreckRequest;
    double setupDeadline;
    float initialHealth;
    bool physicalSignal;
    void CancelUse(Ped me) {
        if(footHold>=0 && me!=null) TillReach(me,Vector3.Zero,false);
        footHold=-1;testFoot=false;
    }
    void DropStation(Ped me) {
        CancelUse(me);
        Discard(ref monitor,ref requestedMonitor);
        Discard(ref wreck,ref wreckRequest);
        Discard(ref mountedCamera,ref cameraRequest);
        attempts=0;tryCamera=0;
        Discard(ref furniture,ref furnitureRequest);
        station=null;terminalReady=false;physicalSignal=false;
    }
    void StartRecording(Ped me) {
        if(!FootageOn || footOffer || (bankInside && cameraUntil>Now())) return;
        Site s=SiteFor(KeyOf(me),me.Position);
        if(s==null || s.table.Z!=0 || s.brokenUntil>Now() || !Filmed(me)) return;
        recording=s; footPos=s.screen; footHold=-1;
        savedDescription = CaptureEvidence(me);
        footOffer=true; footUntil=FootageWindow<=0?double.MaxValue:Now()+FootageWindow;
        recordingConfirmed=station==s && terminalReady;
        nextMonitor=nextDamage=0;
        Log("Local recording "+s.room);
    }
    void EndRecording(Ped me) {
        CancelUse(me);footOffer=recordingConfirmed=false;recording=null;savedDescription=null;
    }
    void PlaceUnit(int id,float heading,bool fallen) {
        Function.Call("FREEZE_OBJECT_POSITION",id,true);
        if(fallen)Function.Call("SET_OBJECT_ROTATION",id,92f,0f,heading+14f);
        else Function.Call("SET_OBJECT_HEADING",id,heading);
        Function.Call("ADD_OBJECT_TO_INTERIOR_ROOM_BY_KEY",id,station.room);
    }
    static float UnitHealth(int id) {
        GTA.Native.Pointer hp=typeof(float);
        Function.Call("GET_OBJECT_HEALTH",id,hp);
        return (float)hp;
    }
    void BreakUnit(Ped me,string cause) {
        if(!terminalReady || station==null || station.brokenUntil>Now())return;
        bool cleared=footOffer && recording==station;
        if(cleared)EndRecording(me);else CancelUse(me);
        terminalReady=false;
        station.brokenUntil=Now()+(station==sites[0]?BankCooldown:Math.Max(1,ShopCooldownMin))*2.0;
        Log("Workstation broken "+station.label+" via "+cause+" id="+monitor+" recording="+cleared);
        // Discard only the spawned unit. The damaged case is separately owned.
        Discard(ref monitor,ref requestedMonitor);
        nextMonitor=0;physicalSignal=false;setupDeadline=station.brokenUntil+7;
        Note(cleared?"Local footage destroyed":"Computer broken");
        busyUntil=Now()+.6;
    }
    void UpdateStation(Ped me, double now) {
        Site here=FootageOn ? SiteFor(currentRoom,me.Position) : null;
        if(here!=null && (here.table.Z!=0 || (here==sites[0] && (!Banks || !bankInside))))here=null;
        if(station!=here){
            DropStation(me);station=here;nextMonitor=0;
            if(here!=null && here.brokenUntil<=now)here.brokenUntil=0;
            // A returning player may still see the damaged case. Start the asset timeout at repair.
            setupDeadline=(here==null?now:Math.Max(now,here.brokenUntil))+7;
        }
        if(station==null)return;
        if(station==sites[0]){
            terminalReady=cameraUntil<=now && LocalEnabled();
            if(!terminalReady && footHold>=0)CancelUse(me);
            if(terminalReady && footOffer && recording==station)recordingConfirmed=true;
            return;
        }
        // Keep a broken recorder down for the entire visit. A close room
        // transition can briefly return no interior before the portal settles.
        if(station.brokenUntil>0 && station.brokenUntil<now+4) {
            station.brokenUntil=now+4;
            setupDeadline=station.brokenUntil+7;
        }
        bool damaged=station.brokenUntil>now;
        if(terminalReady && !ExistsObj(monitor)){
            // A missing handle may mean streaming. Never grant credit for that alone.
            terminalReady=false;CancelUse(me);nextMonitor=now+.35;setupDeadline=now+7;
            Discard(ref monitor,ref requestedMonitor);
        }
        if(terminalReady && now>=nextDamage){
            nextDamage=now+.08;
            float hp=UnitHealth(monitor);
            physicalSignal=Function.Call<bool>("HAS_OBJECT_BEEN_DAMAGED_BY_CHAR",monitor,me);
            if(physicalSignal || (initialHealth>0 && hp>=0 && hp<initialHealth-.1f)){
                BreakUnit(me,"damage");damaged=true;
            }
        }
        if(now<nextMonitor)return;
        if(!terminalReady && !damaged && now>setupDeadline){
            Log("Workstation unavailable "+station.label+" table="+furniture+" screen="+monitor);
            if(footOffer && !recordingConfirmed && recording==station)EndRecording(me);
            nextMonitor=now+10;setupDeadline=nextMonitor+7;return;
        }
        nextMonitor=now+.25;
        Mount(now);
        if(station.table.Z!=0 && !ExistsObj(furniture)){
            furniture=Spawn("GB_desk0ffice01",station.table,ref furnitureRequest);
            if(!ExistsObj(furniture))return;
            PlaceUnit(furniture,station.tableHeading,false);
        }
        if(damaged){
            if(!ExistsObj(wreck)){
                float r=station.heading*0.01745329252f;
                var pos=station.screen+new Vector3((float)(-.064*Math.Cos(r)-.237*Math.Sin(r)),(float)(-.064*Math.Sin(r)+.237*Math.Cos(r)),.283f);
                wreck=Spawn("BM_monitor2",pos,ref wreckRequest);
                if(ExistsObj(wreck)){
                    PlaceUnit(wreck,station.heading,true);
                    Log("Workstation wreck "+station.label+" id="+wreck);
                }
            }
            return;
        }
        if(wreck!=0 || wreckRequest!=0)Discard(ref wreck,ref wreckRequest);
        if(!terminalReady){
            monitor=Spawn("BM_monitor2",station.screen,ref requestedMonitor);
            if(!ExistsObj(monitor))return;
            PlaceUnit(monitor,station.heading,false);
            initialHealth=UnitHealth(monitor);
            terminalReady=true;nextDamage=now+.24;
            Log("Workstation online "+station.label+" id="+monitor+" hp="+initialHealth+" at="+station.screen);
        }
        if(footOffer && recording==station)recordingConfirmed=true;
    }
    void FootageTick(Ped me,double now) {
        UpdateStation(me,now);
        ScreenLight(me);
        if(!footOffer)return;
        if(!FootageOn || recording==null){EndRecording(me);return;}
        if((recording==sites[0]?!bankInside:station!=recording) || now>footUntil){
            bool active=recordingConfirmed;
            Action evidence=savedDescription;
            EndRecording(me);
            if(active && evidence!=null) { evidence(); Log("recording left behind: passed to VI HUD"); }
            return;
        }
        if(recording==station && !terminalReady && now>setupDeadline){
            if(!recordingConfirmed)EndRecording(me);
        }
    }
    bool TerminalAction(Ped me,double now) {
        if(!terminalReady || station==null || (station!=sites[0] && !ExistsObj(monitor)))return false;
        bool bank=station==sites[0];
        // Measure reach to the keyboard at the front of the desk, not the back of the CRT.
        Vector3 usePoint=bank?new Vector3(-7.40f,-461.635f,15.36f):station.screen;
        float dist=me.Position.DistanceTo(usePoint);
        if(dist>1.62f) {CancelUse(me);return false;}
        bool live=footOffer && station==recording;
        if(bank){
            // Only the open side of the Records cubicle can reach its keyboard.
            Vector3 delta=me.Position-station.screen;
            float along=delta.X*.551f-delta.Y*.834f;
            float across=delta.X*.834f+delta.Y*.551f;
            if(along<.36f || across<-.94f || across>1.36f){CancelUse(me);return false;}
        }
        if(bank && (Aiming() || Function.Call<bool>("IS_PED_RAGDOLL",me))){CancelUse(me);return false;}
        if(bank && !security && !live)return false;
        if(bank && (branchExpired || (bankTake==0 && (!security || !ShopCooled(BRANCH)))))return false;
        var point=station.screen+new Vector3(0,0,.26f);
        if(footHold>=0){
            if(bank){
                if(now-footHold<FootageTime)DrawBar("LOOPING CCTV",(now-footHold)/FootageTime,point);
                else{
                    if(live)EndRecording(me);else CancelUse(me);
                    Log("Bank3 Records "+(live?"erased":"looped")+" at "+me.Position);
                    cameraUntil=now+45;terminalReady=false;busyUntil=now+.5;
                    AppDomain.CurrentDomain.SetData("VI.BankLoop",Environment.TickCount);
                    Note(live?"Footage erased  /  CCTV paused 45s":"CCTV paused 45s");
                }
            }
            else if(now-footHold>=FootageTime)BreakUnit(me,"interaction");
            else DrawBar("BREAKING COMPUTER",(now-footHold)/FootageTime,point);
            return true;
        }
        Function.Call("REQUEST_ANIMS",TILL_DICT);
        if(Prompts)CardBox("SECURITY COMPUTER",bank?(live?"ERASE & LOOP CCTV":"LOOP CCTV"):live?"DESTROY FOOTAGE":"BREAK COMPUTER",point);
        if(Pressed() || testFoot) {testFoot=false;footHold=now;TillReach(me,usePoint,true);}
        return true;
    }
    Counter saleCounter;
    Ped handover;
    int cashVisual,cashVisualModel;
    double nextCashVisual;
    void ClearShopCash(){
        if(cashVisual!=0 || cashVisualModel!=0)Discard(ref cashVisual,ref cashVisualModel);
        looseCash=0; saleCounter=null; handover=null; payoutEnd=-1; cashRoom=0; pickup=Vector3.Zero;
    }
    void UpdateShopVisual(double now){
        if(saleCounter==null || looseCash<=0 || now<nextCashVisual)return;
        nextCashVisual=now+.35;
        try{
            if(ExistsObj(cashVisual))return;
            cashVisual=Spawn("CJ_CASH_PILE_1",pickup,ref cashVisualModel);
            if(!ExistsObj(cashVisual))return;
            Function.Call("SET_OBJECT_HEADING",cashVisual,saleCounter.yaw);
            Function.Call("SET_OBJECT_COLLISION",cashVisual,false);
            Function.Call("FREEZE_OBJECT_POSITION",cashVisual,true);
            Function.Call("ADD_OBJECT_TO_INTERIOR_ROOM_BY_KEY",cashVisual,cashRoom);
        }catch(Exception ex){
            Discard(ref cashVisual,ref cashVisualModel);
            nextCashVisual=now+2;Log("shop cash visual "+ex.Message);
        }
    }
    bool ClerkPassing(Vector3 pos){
        if(handover==null || saleCounter==null || !saleCounter.AtHandoff(pos))return false;
        try{
            if(handover.Exists() && handover.isAlive && !handover.isInVehicle() &&
                handover.Position.DistanceTo(saleCounter.at)<2.8f && KeyOf(handover)==cashRoom)return true;
        }catch{}
        handover=null;
        return false;
    }
    void FinishPickup(int paid,bool carried,double now){
        if(paid<0){Note("Checking wallet...");return;}
        if(paid==0){Note(carried?"Bag full":"No credit. Cash still on the counter.");return;}
        looseCash=Math.Max(0,looseCash-paid);
        if(looseCash==0)ClearShopCash();
        SaveState();
        if(carried){
            int before=bagCash-paid;
            counterFrom=counterTarget==before?DisplayCount(now):before;
            counterTarget=bagCash;counterStart=now;
            Note("+ $"+paid+" in the bag");
        }else{
            var post=AppDomain.CurrentDomain.GetData("VI.CounterCredit") as Action<int>;
            if(post==null)Note("+ $"+paid);
            else try{post(paid);}catch{Note("+ $"+paid);}
        }
        if(looseCash>0)Note("$"+looseCash+" left on the counter");
        busyUntil=now+.35;
    }
    bool PickupAction(Ped me,double now) {
        if(looseCash==0) return false;
        float dist=me.Position.DistanceTo(pickup);
        if(now>payoutEnd || dist>15f || currentRoom!=cashRoom) { ClearShopCash(); return false; }
        bool passing=ClerkPassing(me.Position);
        if(!passing && (saleCounter!=null?!saleCounter.AtDrawer(me.Position):dist>1.55f)) {
            if(Prompts)HudHelp("0.26||"+(dist<=2.5f && saleCounter!=null && saleCounter.room!=-534648211 && handover==null
                ?"GO BEHIND THE COUNTER":"CASH AT THE REGISTER   "+Math.Ceiling(dist)+" m")+"\n");
            return false;
        }
        if(Prompts)CardBox("CASH   $"+looseCash,passing?"ACCEPT CASH":"TAKE CASH",pickup);
        if(Pressed()) {
            bool carried=TillBag && BagOn;
            int n=carried?CarryCash(looseCash):PayWallet(looseCash,ShopCounter);
            FinishPickup(n,carried,now);
        }
        return true;
    }
    int cashRoom;



    Action CaptureEvidence(Ped me)
    {
        var capture = AppDomain.CurrentDomain.GetData("VI.CaptureDescription") as Func<Ped,int,Action>;
        return capture == null ? null : capture(me,IdentifiedMinutes);
    }

    // Robbery UI. The police description icons belong to VI HUD.
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)] static extern void MM_UI(int slot, string cmds);
    bool uiOk = true, uiSent; readonly System.Text.StringBuilder ui = new System.Text.StringBuilder();
    static string N(float v) { return v.ToString("0.##", CultureInfo.InvariantCulture); }
    void UP(float x, float y, float w, float h, int r, int g, int b, float a, float rad) { ui.Append("P ").Append(N(x)).Append(' ').Append(N(y)).Append(' ').Append(N(w)).Append(' ').Append(N(h)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(N(a)).Append(' ').Append(N(rad)).Append('\n'); }
    void UA(float cx, float cy, float rad, float th, float a0, float a1, int r, int g, int b, float a) { ui.Append("A ").Append(N(cx)).Append(' ').Append(N(cy)).Append(' ').Append(N(rad)).Append(' ').Append(N(th)).Append(' ').Append(N(a0)).Append(' ').Append(N(a1)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(N(a)).Append('\n'); }
    // (1210) no world prompt over the WASTED / BUSTED screens or the crash camera (VI Extras sets AppDomain "VI.Cinema"),
    // nor while he is dead or being arrested (w1622: OPEN TRUNK was drawn across the WASTED word)
    bool Hush() { try { object c = AppDomain.CurrentDomain.GetData("VI.Cinema"); if (c is bool && (bool)c) return true; } catch { } try { Ped p = Player.Character; if (p == null || !p.Exists() || !p.isAlive || p.Health <= 0) return true; return Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { return false; } }
    void LinkCamera(bool on) {
        if(!on && !linkedCamera)return;
        AppDomain.CurrentDomain.SetData("VI.RobCamera",on?(object)Environment.TickCount:null);
        linkedCamera=on;
    }
    void UiClear() { LinkCamera(false); if (uiSent && uiOk) { try { MM_UI(8, ""); } catch { } } uiSent = false; ui.Length = 0; }
    // 1280 x 720 layout units. Existing MM_UI vector batches scale with the HUD.
    sealed class Ink {
        readonly System.Text.StringBuilder s;
        static readonly CultureInfo ci=CultureInfo.InvariantCulture;
        public Ink(System.Text.StringBuilder outbuf){s=outbuf;}
        public bool Edge=true;
        public float scaleX=1, origin;
        string X(float x){return Edge?"R"+F(1258f-x):F(origin+(x-origin)*scaleX);}
        public void Letter(float x,float y,float cap,int rgb,string text,int align,float a){
            T(x-.76f,y,cap,0x060708,text,align,a*.91f);
            T(x+.76f,y,cap,0x060708,text,align,a*.91f);
            T(x,y-.76f,cap,0x060708,text,align,a*.91f);
            T(x,y+.91f,cap,0x060708,text,align,a*.91f);
            T(x,y,cap,rgb,text,align,a);
        }
        static string F(float n){return n.ToString("0.##",ci);}
        static string RGB(int rgb){return ((rgb>>16)&255)+" "+((rgb>>8)&255)+" "+(rgb&255);}
        public void B(float x,float y,float w,float h,int color,float a=1,float rad=0){
            s.Append("P ").Append(X(x)).Append(' ').Append(F(y)).Append(' ').Append(F(w*scaleX)).Append(' ').Append(F(h)).Append(' ').Append(RGB(color)).Append(' ').Append(F(a)).Append(' ').Append(F(rad)).Append('\n');
        }
        public void G(float x,float y,float w,float h,int c1,float a1,int c2,float a2){
            s.Append("G ").Append(X(x)).Append(' ').Append(F(y)).Append(' ').Append(F(w)).Append(' ').Append(F(h)).Append(' ').Append(RGB(c1)).Append(' ').Append(F(a1)).Append(' ').Append(RGB(c2)).Append(' ').Append(F(a2)).Append('\n');
        }
        public void T(float x,float y,float size,int color,string text,int align=0,float alpha=1){
            s.Append("T ").Append(X(x)).Append(' ').Append(F(y)).Append(' ').Append(F(size)).Append(' ').Append(RGB(color)).Append(' ').Append(F(alpha)).Append(' ').Append(align).Append('|').Append(text.Replace('\n',' ')).Append('\n');
        }
        public void Q(int color,float alpha,params float[] xy){
            s.Append("Q ").Append(RGB(color)).Append(' ').Append(F(alpha)).Append(' ').Append(xy.Length/2);
            foreach(float f in xy)s.Append(' ').Append(F(f));
            s.Append('\n');
        }
        public void A(float x,float y,float r,float width,float start,float end,int color,float a=1){
            s.Append("A ").Append(X(x)).Append(' ').Append(F(y)).Append(' ').Append(F(r)).Append(' ').Append(F(width)).Append(' ').Append(F(start)).Append(' ').Append(F(end)).Append(' ').Append(RGB(color)).Append(' ').Append(F(a)).Append('\n');
        }
        public void Gem(float x,float y,float u,int hi,int mid,int low){
            Q(hi,1,x-8*u,y,x-5*u,y-4*u,x+5*u,y-4*u,x+8*u,y);
            Q(low,1,x-8*u,y,x+8*u,y,x,y+8*u);
            Q(mid,1,x-8*u,y,x-3*u,y,x,y+8*u);
            Q(hi,1,x-3*u,y,x+3*u,y,x,y+8*u);
            Q(mid,1,x-3*u,y,x,y-4*u,x+3*u,y);
            Q(mid,1,x+5*u,y-4*u,x+8*u,y,x+3*u,y);
        }
    }
    // Compact key and object label. Off-screen targets use a fixed, unobtrusive position.
    // Staff interactions have one real action. Leave the floating prompt for
    // physical objects such as an unattended till or a pile of marked bills.
    void StaffPrompt(Ink h){
        AppDomain.CurrentDomain.SetData("VI.StaffPrompt",Environment.TickCount);
        const int paper=0xFFFEFA,ink=0x101018;
        const float x=1244;
        float center=642;
        h.B(1002,666,254,1.7f,ink,.78f);
        h.B(1002,666,254,.85f,paper,.95f);
        h.Letter(1222,689,13,paper,"STAFF MEMBER",12,1);
        h.B(x-13,676,26,26,ink,.94f,13);
        h.B(x-11.6f,677.4f,23.2f,23.2f,paper,.94f,11.6f);
        h.B(x-3.5f,681.4f,7,7.6f,ink,1,3.5f);
        h.B(x-6.2f,690,12.4f,6,ink,1,3);
        if(hintProgress>=0){
            h.A(x,center,10,4,0,360,ink,.89f);
            h.A(x,center,10,2,0,360,paper,.43f);
            if(hintProgress>0)h.A(x,center,10,2,0,(float)(360*hintProgress),paper);
            h.Letter(1222,center,13,paper,"WAIT FOR CASH",12,1);
            return;
        }
        string key=KeyCap();
        float width=Math.Max(22,8*key.Length+9),left=1255-width;
        h.B(left-1.3f,center-12.3f,width+2.6f,24.6f,ink,.95f,padSeen?12:5);
        h.B(left,center-11,width,22,paper,.98f,padSeen?11:4);
        h.T(left+width*.5f,center,10,ink,key,11);
        h.Letter(left-10,center,13,paper,hint,12,1);
    }
    void Prompt(Ink h) {
        if(!Prompts || hint==null)return;
        if(hint=="ROB THE REGISTER" || hint=="ROBBING THE REGISTER"){
            StaffPrompt(h);return;
        }
        h.Edge=false;
        float x=782,y=434;
        try{
            GTA.Native.Pointer px=typeof(float),py=typeof(float);
            Function.Call("GET_VIEWPORT_POSITION_OF_COORD",hintAt.X,hintAt.Y,hintAt.Z,2,px,py);
            // The native projects into pixels. Keep the fixed fallback if
            // the renderer has no active back buffer during a resize.
            var viewport=Game.Resolution;
            float ax=viewport.Width>0?(float)px/viewport.Width:-1f;
            float ay=viewport.Height>0?(float)py/viewport.Height:-1f;
            if(ax>.04f && ax<.94f && ay>.08f && ay<.94f){
                x=Math.Max(104,Math.Min(955,ax*1280f-16));
                y=Math.Max(66,Math.Min(626,ay*720f-29));
                if(x<338 && y<200)y=217;
                if(x<265 && y>493)x=282;
            }
        } catch {}
        const int white=0xFFFFFF,ink=0x101116;
        h.origin=x;
        // Leave the normal trunk option available underneath the bag action.
        if(hint=="STOW BAG" || hint=="RETRIEVE BAG")y=Math.Max(60,y-37);
        if(hint=="BREAK COMPUTER" || hint=="DESTROY FOOTAGE" || hint=="BREAKING COMPUTER"){
            // Keep the input, pictogram and label on one baseline.
            string key=KeyCap();
            float w=Math.Max(19,7*key.Length+6);
            if(hintProgress<0){
                h.B(x-w*.5f-1,y-10.5f,w+2,21,ink,.92f,10);
                h.B(x-w*.5f,y-9.5f,w,19,0xE4E2DF,.96f,9);
                h.T(x,y,10,ink,key,11);
            } else {
                h.A(x,y,9,4,0,360,ink,.82f);
                h.A(x,y,9,2,0,360,white,.35f);
                h.A(x,y,9,2,0,(float)(360*hintProgress),white);
            }
            float icon=x+w*.5f+16;
            Disc(h,icon,y,0x811C31,1);
            h.B(icon-5.6f,y-3.5f,7.3f,7,white,1,1.5f);
            for(int k=0;k<3;k++)h.B(icon+2.5f+k,y-1.6f-k,1.3f,3.2f+2*k,white,1);
            h.Letter(icon+13,y,12.7f,white,hint,10,1);
            return;
        }
        float tx=x+15;
        if(hintProgress<0) {
            string key=KeyCap();
            float w=Math.Max(17,6.8f*key.Length+6);
            h.B(x-w/2-1,y-9,w+2,19,ink,.72f,padSeen?9:4);
            h.B(x-w/2,y-8.5f,w,17,white,.96f,padSeen?8.5f:3);
            h.T(x,y,9,ink,key,1);tx=x+w/2+6;
            if(hintCash){Bills(h,tx+10,y,1);tx+=27;}
        } else {
            h.A(x,y,8.6f,4,0,360,ink,.78f);
            h.A(x,y,8.6f,2,0,360,white,.28f);
            if(hintProgress>0)h.A(x,y,8.6f,2,0,(float)(360*hintProgress),white);
        }
        h.Letter(tx,y,11,white,hint,10,1);
    }
    int previousBag,previousCargo;
    double bagChange=-1;
    void DrawStatus(double now)
    {
        bool bag = bagCash+cargo > 0;
        if(previousBag!=bagCash || previousCargo!=cargo) {
            previousBag=bagCash;previousCargo=cargo;bagChange=now;
        }
        bool showRecording=footOffer && recordingConfirmed;
        bool alert=bankInside && security && Prompts && (response.due>=0 || cameraUntil>now);
        if (!alert && !bag && !showRecording && !(bankInside && bankTake>0) && hint==null) { UiClear(); return; }
        int[] layout=AppDomain.CurrentDomain.GetData("VI.RobLayout") as int[];
        bool linked=layout!=null && layout.Length>=2 && unchecked((uint)(Environment.TickCount-layout[0]))<300u;
        if(linked && layout[1]<0){UiClear();return;}
        LinkCamera(showRecording);
        if (!uiOk)
        {   // no VI Minimap: the game's text
            try
            {
                Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
                if(bankReceipts && bankInside && bankTake>0)Txt("TAKE   $"+bankTake,.76f,.29f,.26f,125,232,185,255);
                if (showRecording) Txt("CCTV", .76f,.26f,.26f,239,94,85,255);
                if (bag) Txt("BAG $" + (bagCash+cargo) + (cargo>0?" - RETRIEVE AT TRUNK":stashHot ? " - LOSE THE COPS" : " - STASH IT"), 0.76f, 0.20f, 0.26f, 120, 200, 120, 255);
            }
            catch { }
            return;
        }
        var h=new Ink(ui);
        const int mint=0x4CE4C1, gold=0xFFCF79, white=0xFFFFFF;
        const float x=1247, right=1229;
        float y=linked ? layout[1]+11.5f : 169f;
        linkedMoney=linked && layout.Length>=3 && layout[2]!=0;
        walletPopup=!linked || layout.Length<3 || layout[2]!=0;
        if(linked && layout.Length>3 && layout[3]>0)h.scaleX=layout[3]*.001f;
        else try{
            var res=Game.Resolution;
            if(res.Width>0 && res.Height>0)h.scaleX=(16f/9)*res.Height/res.Width;
        }catch{}
        if(showRecording && !linked && !HudAlive()) {
            ui.Append("S R10.5 142 21 150 30 38 0.92|disc\nS R10.5 142 13 255 255 255 0.95|ic_cam\n");
        }
        float pulse=(float)Math.Max(0,1-(now-bagChange)/.35);
        pulse*=pulse;
        if(alert){
            string line=response.due>=0?"Alarm  "+Math.Ceiling(response.due-now)+"s":"CCTV paused  "+Math.Ceiling(cameraUntil-now)+"s";
            Number(x+9,y,10,response.due>=0?0xFF8D80:gold,line,1);
            y+=23;
        }
        bool job=bankInside && bankTake>0;
        if (bagCash>0) {
            Number(right,y,14.2f+pulse,white,"$"+MoneyText(VisibleBag(now)),1);
            Disc(h,x,y,0x161820,1);
            // Ring shows actual progress in this room. Away from a bank it is a plain bag.
            if(job){
                bool low=currentRoom==LOWER && Reserve;
                // No empty third segment for players without inner room access.
                bool bonus=low && ((spent&(1<<BonusDesk))!=0 || (inInnerVault && bills[BonusDesk]!=0));
                int start=low?Tellers:0,count=low?CorridorBags+(bonus?1:0):Tellers;
                for(int k=0;k<count;k++){
                    int i=start+k;
                    float from=k*360f/count+5,arc=360f/count-10;
                    float paid=(spent&(1<<i))!=0?1:tillTotal[i]>0?Math.Min(1,receipts[i]/(float)tillTotal[i]):0;
                    h.A(x,y,10.2f,1.5f,from,from+arc,mint,.18f);
                    if(paid>0)h.A(x,y,10.2f,1.5f,from,from+arc*paid,mint);
                }
            }
            h.A(x,y-1.6f,3.2f,1.4f,-96,96,mint);
            h.B(x-5,y-2,10,6.5f,mint,1,1.7f);
            h.B(x-4.5f,y-2.5f,9,1.8f,mint,1,.9f);
            h.B(x-3.8f,y-1.3f,7.6f,.78f,0x12483D,.78f,.39f);
            y+=26;
        }
        if(cargo>0){
            // Stowed money is separate, never counted twice.
            Number(right,y,13.7f+pulse,white,"$"+MoneyText(cargo),1);
            Disc(h,x,y,0x17181C,1);
            h.B(x-4,y-4,8,5,gold,1,1.6f);
            h.B(x-5,y-.8f,10,4,gold,1,1);
            h.B(x-4.3f,y+2,1.8f,2.4f,gold,1,.5f);h.B(x+2.5f,y+2,1.8f,2.4f,gold,1,.5f);
            h.B(x-2.7f,y-3,5.4f,2,0x13171F);
            h.B(x-4,y+.7f,2,1,0x13171F);h.B(x+2,y+.7f,2,1,0x13171F);
            y+=23;
            if(storage!=null && storage.Exists()){
                Number(x+9,y,9,gold,"Trunk  "+(int)storage.Position.DistanceTo(Player.Character.Position)+" m",1);
                y+=21;
            }
        }
        if(showRecording && Prompts && footHold<0) {
            bool away=recording==sites[0] && currentRoom!=HALL;
            if(away || terminalReady) {
                int dist=(int)Math.Ceiling(Player.Character.Position.DistanceTo(footPos));
                if(away || dist>=2 && hint!="DESTROY FOOTAGE" && hint!="ERASE & LOOP CCTV") {
                    if(walletPopup && y>264 && y<333)y=336;
                    Number(x+9,y,10.5f,white,away?"Records   /   Main floor":recording.label+"   "+dist+" m",1);
                    y+=21;
                }
            }
        }
        Receipts(h,x,Math.Max(285.33f,y+25),now);
        Prompt(h);
        try { MM_UI(8, Hush() ? "" : ui.ToString()); uiSent = true; } catch (Exception ex) { uiOk = false; Log("MM_UI: " + ex.Message); }
        ui.Length = 0;
    }
    void DrawNote()
    {
        if (note.Length == 0 || Now() > noteUntil) return;
        if (HudAlive()) return;                                     // VI HUD already shows the notice card
        try
        {
            Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
            TxtC(note, 0.5f, 0.16f, 0.34f, 235, 235, 238, 255);
        }
        catch { }
    }

    // ------------------------------------------------------------------ input
    bool Pressed() { return actionEdge; }
    bool actionEdge;
    bool ReadButtons()
    {
        bool now = false;
        if (!Fg()) { prev=false; return now; }
        now = (GetAsyncKeyState(UseKey) & 0x8000) != 0;
        if (!padBroken)
        {
            try {
                XState st;
                if (XInputGetState(out st) == 0) {
                    if(now)padSeen=false;
                    else if(st.pad.buttons!=0 || st.pad.lt>35 || st.pad.rt>35 ||
                        Math.Abs((int)st.pad.lx)>8500 || Math.Abs((int)st.pad.ly)>8500) padSeen=true;
                    now |= (st.pad.buttons & PadButton) != 0;
                } else padSeen=false;
            }
            catch { padBroken = true; }
        }
        bool edge = now && !prev; prev = now;
        return edge;
    }

    // ------------------------------------------------------------------ frame
    void OnTick(object sender, EventArgs e) {
        try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); StopReach(null); }
        bool busy=Enabled && (response.due>=0 || vaultStart>=0 || transferring!=null || bankTake>0 || grab>=0 || robStart>=0 || tillHold>=0 || looseCash>0 || footOffer);
        if(busy!=Flag("VI.RobActive")) AppDomain.CurrentDomain.SetData("VI.RobActive",busy);
    }

    void Frame()
    {
        hint=null;statusReady=false;
        StepFrame();
        if(statusReady) DrawStatus(Now());
    }
    void StepFrame()
    {
        Advance(); actionEdge=ReadButtons();
        if (IniChanged())
        {   // (1210) switched back on from OPTIONS: full speed again (it stayed at 4 ticks a second, the prompts flickered)
            if (!Enabled) { Interval = 250; ResetScene(Player.Character); Log("off"); return; }
            if (Interval != 0) { Interval = 0; Log("on"); }
        }
        if (!Enabled) return;
        Ped me = Player.Character; if (me == null || !me.Exists()) { ResetScene(null); return; }
        double now = Now();
        // (1209b) Wasted / Busted: the bag is gone, and the face on the cameras with it (they have him already)
        if (!me.isAlive || Arrested() || Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"))
        {
            pendingDue=cashDue=0;pendingLocation=null;
            if (bagCash+cargo > 0) { bagLost = bagCash+cargo; bagCash = cargo = 0; storage=null; bagLostAt = -1; SaveState(); Log("bag: lost $" + bagLost + (me.isAlive ? " (busted)" : " (wasted)")); }
            ResetScene(me); return;
        }
        else if (bagLost > 0)
        {   // the note once he is back on his feet
            if (bagLostAt < 0) bagLostAt = now; else if (now - bagLostAt > 3.0) { Note("The bag is gone - $" + bagLost + " lost"); bagLost = 0; bagLostAt = -1; }
        }
        if(cashDue>0){
            CheckBalance(me,now);
            if(cashDue>0){UiClear();return;}
        }
        if(Mission() || Flag("VI.RaceActive")) { ResetScene(me); return; }
        if(pendingDue>0){
            ConfirmStash(now);
            if(pendingDue>0){UiClear();return;}
        }
        currentRoom=KeyOf(me);
        BankDoors(me,now);
        BranchTick(me,now); Pin(now,Banks);
        TestHook(me);
        CheckCargo();CargoPin();
        // A dealer quote or trunk menu must keep the carried amount stable.
        bool suspended=PhoneOut() || Flag("VI.Cinema") || Flag("VI.Trunk.Open")
            || Flag("VI.Menu") || Flag("CS.Picker") || Function.Call<bool>("IS_PAUSE_MENU_ACTIVE") || !Player.CanControlCharacter;
        VaultView(currentRoom,!vaultError && !suspended && bankInside && !me.isInVehicle() &&
            (currentRoom==HALL || currentRoom==LOBBY || currentRoom==LOWER || currentRoom==STAIRS || currentRoom==LANDING));
        if(suspended && footHold>=0)CancelUse(me);
        if(!suspended)StashTick(me, now);
        if(pendingDue>0){UiClear();return;}
        Wear(me,now);
        FootageTick(me, now);
        SecurityTick(me,now,suspended);
        statusReady=true;
        if(looseCash>0) {
            if(now>payoutEnd || currentRoom!=cashRoom || me.Position.DistanceTo(pickup)>15f) ClearShopCash();
            else UpdateShopVisual(now);
        }
        if (witnessAt > 0 && now >= witnessAt)
        {
            witnessAt = -1;
            bool alive = witnessCaller != null && witnessCaller.Exists() && witnessCaller.isAlive;
            if (alive) { Stars(1); Log("the witness called it in"); Note("Someone called the police"); }
            witnessCaller = null;
        }
        if(suspended) {
            StopReach(me); statusReady=false; UiClear(); return;
        }
        if(me.isInVehicle()){StopReach(me);return;}
        if(transferring!=null){TrunkAction(me);DrawNote();return;}
        if(RegisterOn && !bankInside) ScanTills(me,now);
        if (busyUntil > now) { DrawNote(); return; }
        if(grab<0 && tillHold<0 && robStart<0) {
            if(PickupAction(me,now) || TerminalAction(me,now)) { DrawNote(); return; }
        }
        if(BankAction(me,now) || (tillHold<0 && robStart<0 && TrunkAction(me))) { DrawNote(); return; }
        if(looseCash>0) { DrawNote(); return; }

        // shop robbery in progress: hold position, finish on time
        if (robStart > 0)
        {
            if(robClerk==null || !robClerk.Exists() || !robClerk.isAlive || robClerk.isInVehicle() ||
                !ShopCooled(robShop) || robClerk.Position.DistanceTo(me.Position)>ShopRange+1f ||
                KeyOf(robClerk)!=currentRoom) { StopReach(me); return; }
            double pr = RobProgress();
            DrawProgress();
            ClerkStep(me, now - robStart);
            try { if (me.Position.DistanceTo(robClerk.Position) > ShopRange + 4f) { robStart = -1; robClerk = null; robShop = ""; Note("He got away"); } } catch { robStart = -1; }
            if (robStart > 0 && pr >= 1.0) FinishRob(me);
            DrawNote();
            return;
        }

        // (1210b) the register opened by hand: hold it to the end of the bar
        if (tillHold >= 0)
        {
            Till t; tills.TryGetValue(tillKey, out t);
            bool near = false; try { near = RegisterPresent(t,currentRoom) && ReferenceEquals(t.prop,activeTillProp) &&
                DrawerSide(t,me.Position) && me.Position.DistanceTo(TillPoint(t)) < RegisterRange + .4f; } catch { }
            if (!near || !RegisterOn || !ClerkAway(t,now-tillHold>=Math.Max(.3f,RegisterTime)) || !ShopCooled(tillKey)) { activeTillProp=null; tillHold = -1; TillReach(me, Vector3.Zero, false); Log("register: left before it was empty"); DrawNote(); return; }
            double pr = Math.Min(1.0, (now - tillHold) / Math.Max(0.3f, RegisterTime));
            DrawBar("EMPTYING THE REGISTER", pr,TillPoint(t));
            if (pr >= 1.0) { activeTillProp=null; tillHold = -1; TillReach(me, Vector3.Zero, false); Payout(me, t.clerk, tillKey, t.at, t.kind, true); }
            DrawNote(); return;
        }

        if (RegisterOn && (!Aiming() || testTill))
        {
            string rk = TillHere(me);
            if (rk != null)
            {
                if (!ShopCooled(rk))
                {
                    if (Prompts && HudAlive()) HudHelp("0.25||REGISTER - EMPTY (" + ShopLeft(rk) + ")\n");
                    testTill = false; DrawNote(); return;
                }
                if (Prompts) CardBox("REGISTER", "OPEN THE REGISTER",TillPoint(tills[rk]));
                try { Function.Call("REQUEST_ANIMS", TILL_DICT); } catch { }      // the reach, loaded while the card is up
                bool kr = Pressed();
                if (kr || testTill) { testTill = false; tillHold = now; tillKey = rk; activeTillProp=tills[rk].prop; TillReach(me, TillPoint(tills[rk]), true); Log("register: opening " + rk + " (" + tills[rk].kind + ", clerk gone)"); }
                DrawNote(); return;
            }
            if (testTill) { testTill = false; Log("test: till - no register here with its clerk gone"); }
        }

        Ped clerk = null, stick = null, mug = null;
        if (Aiming() && Armed(me))
        {
            stick = BestAimed(me, StickRange, false);
            clerk = BestAimed(me, ShopRange, true);
        }
        else if (!Aiming())
        {
            mug = BehindPed(me);
        }

        // the clerk beats a normal stick-up when he is a clerk
        if (clerk != null && (stick == null || clerk == stick)) { stick = null; mode = "shop"; target = clerk; targetAt = now; }
        else if (stick != null) { clerk = null; mode = "stick"; target = stick; targetAt = now; }
        else if (mug != null) { mode = "mug"; target = mug; targetAt = now; }
        else if (target != null && now - targetAt > 0.4) { target = null; mode = ""; }

        // (1207f) a forced test action picks the nearest person itself: nothing was aimed at, so `rob` never had a target
        if (testRob && target == null) { Ped c = NearestBy(me, ShopRange + 3f, true); if (c != null) { target = c; mode = "shop"; targetAt = now; } }
        if (testStick && target == null) { Ped c = NearestBy(me, StickRange + 2f, false); if (c != null) { target = c; mode = "stick"; targetAt = now; } }
        if (testMug && target == null) { Ped c = NearestBy(me, MugRange + 2f, false); if (c != null) { target = c; mode = "mug"; targetAt = now; } }

        if (target == null) { DrawNote(); return; }
        if (!target.Exists() || !target.isAlive) { target = null; mode = ""; return; }

        // cooldowns still let the card show, but say why
        bool cooled = mode == "shop" ? ShopCooled(ShopKey(target)) : PedCooled(target);
        if (Prompts && cooled) DrawCard(target, mode);
        if (!cooled)
        {
            if (Prompts && mode == "shop" && HudAlive()) HudHelp("0.25||" + ClerkKind(target) + " - ROBBED RECENTLY (" + ShopLeft(ShopKey(target)) + ")\n");
            bool kk = Pressed(); if (kk) Post("Already done - " + ShopLeft(ShopKey(target)));
            DrawNote(); return;
        }

        bool k = Pressed();
        bool act = k || testStick || testRob || testMug;
        if (!act) { DrawNote(); return; }
        bool forceStick = testStick, forceRob = testRob, forceMug = testMug;
        testStick = testRob = testMug = false;

        if (forceStick) mode = "stick";
        if (forceRob) mode = "shop";
        if (forceMug) mode = "mug";

        if (mode == "shop") StartRob(target, ShopKey(target));
        else if (mode == "stick") StickUp(me, target);
        else Mug(me, target);
        DrawNote();
    }

    // ------------------------------------------------------------------ test hook
    int testLook;
    void TestHook(Ped me)
    {
        if (testLook != 0 && unchecked(Environment.TickCount - testLook) < 250) return; testLook = Environment.TickCount;      // (25 Dec) the disk was asked in every tick
        string p = Path.Combine(dir, "virob_test.txt");
        try
        {
            if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            string[] all = File.ReadAllLines(p); testDone = 0;      // (1207f) the runner overwrites a one-line test file: a kept line cursor skipped every later command
            for (int li = testDone; li < all.Length; li++)
            {
                testDone = li + 1;
                string[] a = all[li].Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue;
                Log("test: " + all[li].Trim());
                if (a[0] == "stickup") testStick = true;
                if (a[0] == "rob") testRob = true;
                if (a[0] == "till") testTill = true;
                if (a[0] == "tills")
                {
                    foreach (KeyValuePair<string, Till> kv in tills)
                    {
                        float d = -1f; try { d = kv.Value.at.DistanceTo(me.Position); } catch { }
                        Log("register " + kv.Key + " " + kv.Value.kind + " " + (int)d + " m, clerk " + (ClerkAway(kv.Value) ? "gone" : "there") + ", " + ShopLeft(kv.Key));
                    }
                    Log("registers known: " + tills.Count);
                }
                if (a[0] == "clerkflee")
                {   // (1210b test) the nearest clerk runs from his counter without a robbery (as if a shot went off)
                    Ped c = NearestBy(me, 14f, true);
                    if (c == null) Log("test: clerkflee - no clerk within 14 m");
                    else { try { Function.Call("TASK_SMART_FLEE_CHAR", c, me, 60f, 30000); Function.Call("SET_CHAR_KEEP_TASK", c, true); } catch { } Log("test: clerkflee - " + ClerkKind(c) + " runs"); }
                }
                if (a[0] == "noalarm") { testNoAlarm = true; Log("test: no alarm on the next register"); }
                if (a[0] == "footage") Log("test: local recording " + footOffer + " room " + currentRoom);
                if (a[0] == "destroy") { if (footOffer) testFoot = true; else Log("test: destroy - no footage offered"); }
                if (a[0] == "identify") { Action evidence=CaptureEvidence(me); if(evidence!=null)evidence(); }
                if (a[0] == "outfit")
                {   // another top (component 1) for the new-clothes test; the game's own clothes shop does the same
                    try
                    {
                        int cur = Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION", me, 1), n = Function.Call<int>("GET_NUMBER_OF_CHAR_DRAWABLE_VARIATIONS", me, 1);
                        int nx = n > 1 ? (cur + 1) % n : cur; Function.Call("SET_CHAR_COMPONENT_VARIATION", me, 1, nx, 0);
                        Log("test: outfit - top " + cur + " -> " + nx + " of " + n);
                    }
                    catch (Exception ex) { Log("test: outfit - " + ex.Message); }
                }
                if (a[0] == "bag")
                {   // (1210) "bag N" fills the bag for a dealer test (dirty money); plain "bag" reports
                    int v; if (a.Length > 1 && int.TryParse(a[1], out v) && BagOn) { bagCash = Math.Max(0, v); SaveState(); }
                    Log("bag: $" + bagCash + ", wallet $" + Player.Money + ", launderers " + Launderers() + " (stash keeps " + (Launderers() ? StashRate : 100) + "%)");
                }
                if (a[0] == "lootchance" && a.Length > 1)
                {   // (1210) a test makes the next muggings sure to carry something (or never)
                    float lc; if (float.TryParse(a[1], System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out lc)) LootChance = Math.Max(0f, Math.Min(1f, lc));
                    Log("test: lootchance " + LootChance);
                }
                if (a[0] == "gostash")
                {   // to the nearest stash point, 3 m off it (a safehouse blip has a height; a garage's is the ground's)
                    Vector3 at; string w = NearStash(me.Position, 1e7f, out at);
                    if (w == null) Log("test: gostash - no safehouse blip or owned garage known");
                    else
                    {
                        if (at.Z < 1f)
                        {   // (1209b, w1626: the ground there was not streamed - z 0 dropped him under the map) load the place, then probe
                            // (w1627: probing from afar found no ground - 0.0) go there first, held still in the air, so the world streams
                            // around him; then the ground under him
                            float gzv = 0f;
                            try { Function.Call("FREEZE_CHAR_POSITION", me, true); } catch { }
                            me.Position = new Vector3(at.X + 3f, at.Y, 60f);
                            for (int tr = 0; tr < 40 && gzv < 0.5f; tr++)
                            {
                                try { if (tr == 0) Function.Call("LOAD_SCENE", at.X, at.Y, 30f); Function.Call("REQUEST_COLLISION_AT_POSN", at.X + 3f, at.Y, 30f); } catch { }
                                try { GTA.Native.Pointer gz = typeof(float); Function.Call("GET_GROUND_Z_FOR_3D_COORD", at.X + 3f, at.Y, 80f, gz); gzv = gz; } catch { }
                                if (gzv < 0.5f) Wait(100);
                            }
                            try { Function.Call("FREEZE_CHAR_POSITION", me, false); } catch { }
                            Log("test: gostash - ground " + gzv.ToString("0.0"));
                            at = new Vector3(at.X, at.Y, gzv > 0.5f ? gzv : 30f);
                        }
                        me.Position = new Vector3(at.X + 3f, at.Y, at.Z + 0.5f);
                        Log("test: gostash - at the " + w + " (" + (int)at.X + ", " + (int)at.Y + ", " + (int)at.Z + ")");
                    }
                }
                if (a[0] == "mug") testMug = true;
                if (a[0] == "cash") { Log("cash: $" + totalCash + " over " + totalJobs + " jobs, player $" + Player.Money); Post("$" + totalCash); }
                if (a[0] == "cooldown" && a.Length > 1 && a[1] == "clear") { shopAt.Clear(); SaveState(); Log("test: shop cooldowns cleared"); continue; }      // (1210 f) a second take of the same hold-up
                if (a[0] == "cooldown") { foreach (KeyValuePair<string, double> kv in shopAt) Log("shop " + kv.Key + ": " + ShopLeft(kv.Key)); Log("ped cooldowns: " + peds.Count); }
                if (a[0] == "log") LogOn = !(a.Length > 1 && a[1] == "0");
                if (a[0] == "spawn")
                {
                    string mdl = a.Length > 1 ? a[1] : "M_Y_SHOPASST_01";
                    Model m = new Model(mdl); Function.Call("REQUEST_MODEL", m.Hash);
                    for (int i = 0; i < 40 && !Function.Call<bool>("HAS_MODEL_LOADED", m.Hash); i++) Wait(50);
                    Ped np = World.CreatePed(m, me.Position + me.Direction * 2.5f);
                    if (np != null && np.Exists())
                    {
                        np.Heading = me.Heading + 180f;
                        // (w1663) "ambient": handed to the game's own population at once - a cop the test made stays the script's
                        // otherwise, and the game never lets a script's cop make a BUSTED (B4 looked broken in w1656-w1663)
                        bool amb = a.Length > 2 && a[2] == "ambient"; if (amb) { try { np.NoLongerNeeded(); } catch { } }
                        Log("test: spawned " + mdl + (amb ? " (the game's own)" : ""));
                    }
                }
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
}
