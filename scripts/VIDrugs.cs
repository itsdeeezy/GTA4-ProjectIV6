// VI Drugs for GTA IV (ScriptHookDotNet) - GTA 6's street economy, the first pass (GTA 6 bundle, 2026-12-07).
//   - DEALERS on a handful of street corners in Broker / Dukes / Bohan. A dealer is a real M_Y_DEALER / M_Y_DRUG_01 ped
//     (an existing one nearby is used first, otherwise one is spawned at the corner when you are close). He turns to face
//     you, and within 3 m a 'DEAL' prompt sits on him.
//   - TRADE: a GTA 6-style dark card on the right. BUY / SELL, three products (WEED, COKE, PILLS), price and your stock,
//     Up / Down choose the line or the tab, Left / Right switch BUY <-> SELL, E / Enter / A confirm, Backspace / B close.
//   - PRICES: a per-corner base price (corners buy cheap, sell dear), drifting on a slow random walk that is written to
//     scripts\\VIDrugs.state, so the trade is never a money printer: the same dealer buys for less than he sells.
//   - RISK: dealing with a cop in sight within 25 m counts as a sighting; two sightings and you are wanted. A wanted man
//     is refused ("Come back when the heat is off").
//   - CARRY: a small bag (Carry, default 12 units) that the loadout idea shares: over the limit he refuses and says so.
//   - (1210, his "dealers have their own places ... each one will buy certain more expensive") every corner is SOMEONE: a
//     name, a blip on the map (GTA IV's dollar 'deal' icon, the place's name and what he wants) and a SPECIALITY he pays top
//     money for - weed, coke, pills, VALUABLES (watches, phones ... VI Rob's muggings) or DIRTY MONEY (VI Rob's robbery bag:
//     a launderer cleans it for 90 cents on the dollar, any other dealer for 55; the safehouse stash keeps 75). A specialist
//     never sells what he buys, and pays a little less for each unit he took lately (it comes back over the minutes).
// Settings: scripts\\VIDrugs.ini (Enabled, DealKey, Carry, Specialties, Blips, TopPay, LaunderRate, DirtyRate, GoodsValue,
//   GoodsRate). Test hook: <game>\\vidrugs_test.txt
//   near | menu | buy weed [n] | sell weed [n] | sell valuables | sell dirty | loot [n] | who | price | state | spot N |
//   mode sell | spawn | dealers | blips
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

// The original state line remains authoritative for old saves and downgrades.
internal sealed class ValuableStock {
    internal const int Limit=20, First=10;
    internal static readonly string[] Names={"VALUABLE","WATCH","PHONE","GOLD CHAIN","RING","EARBUDS","BRACELET"};
    static readonly string[] Items={"","a watch","a phone","a gold chain","a ring","earbuds","a bracelet"};
    static readonly int[] Rate={100,120,85,180,135,40,105};
    readonly int[] qty=new int[Names.Length];
    int[] rows;
    internal int Count {get;private set;}
    internal int Qty(int k){return k>=0 && k<qty.Length?qty[k]:0;}
    internal int FirstHeld {get{for(int i=0;i<qty.Length;i++)if(qty[i]>0)return i;return -1;}}
    internal bool Add(string item){
        if(Count>=Limit)return false;
        int id=Array.IndexOf(Items,item);
        if(id<0)id=0;
        qty[id]++;Count++;rows=null;return true;
    }
    internal bool Remove(int id){
        if(Qty(id)==0)return false;
        qty[id]--;Count--;rows=null;return true;
    }
    internal int Price(int id,int basis,float factor){
        return (int)Math.Max(1,Math.Min(9999999,Math.Round((double)basis*Rate[id]*factor/100.0,MidpointRounding.AwayFromZero)));
    }
    internal int[] Rows(){
        if(rows!=null)return rows;
        var a=new List<int>{0,1,2};
        for(int i=0;i<qty.Length;i++)if(qty[i]>0)a.Add(First+i);
        if(Count==0)a.Add(3);
        a.Add(4);a.Add(-1);
        return rows=a.ToArray();
    }
    internal string Encode(){return "items1 "+Count+" "+string.Join(",",Array.ConvertAll(qty,x=>x.ToString()));}
    internal void Restore(int count,string details){
        count=Math.Max(0,Math.Min(Limit,count));
        Array.Clear(qty,0,qty.Length);qty[0]=Count=count;rows=null;
        if(string.IsNullOrEmpty(details))return;
        string[] fields=details.Split(' ');
        int n;
        if(fields.Length!=3 || fields[0]!="items1" || !int.TryParse(fields[1],out n) || n!=Count)return;
        var all=fields[2].Split(',');
        if(all.Length!=qty.Length)return;
        int[] parsed=new int[qty.Length];
        for(int i=0;i<all.Length;i++){
            int q;if(!int.TryParse(all[i],out q) || q<0 || q>n)return;
            parsed[i]=q;n-=q;
        }
        if(n==0)Array.Copy(parsed,qty,qty.Length);
    }
}

public class VIDrugs : Script
{
    // ------------------------------------------------------------------ screen render id (the phone/VI family's helper)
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


    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
    static extern void MM_UI(int slot, string cmds);

    // ------------------------------------------------------------------ settings
    bool Enabled = true; int DealKey = 0x45, Carry = 12;      // E, 12 units in the bag
    // (1210) the specialities: what the specialist pays (% of the street price), how the dirty money is cleaned (cents on the
    // dollar), what one valuable is worth and what a dealer who is not a fence gives for it (%). Specialties = 0: the old trade
    bool itemized=true;
    bool Specialties = true, BlipsOn = true; int TopPay = 140, LaunderRate = 90, DirtyRate = 55, GoodsValue = 110, GoodsRate = 45;
    const int GoodsMax = 20;
    string dir, log, stateFile, ini;
    readonly Stopwatch sw = Stopwatch.StartNew();
    DateTime iniStamp; int iniAt;

    // ------------------------------------------------------------------ products
    static readonly string[] P = { "weed", "coke", "pills" };
    static readonly string[] PN = { "WEED", "COKE", "PILLS" };
    static readonly int[] BASE = { 60, 320, 130 };            // what a corner asks for one unit
    readonly Dictionary<string, int> price = new Dictionary<string, int>();
    readonly Dictionary<string, int> own = new Dictionary<string, int>();
    // (1210) what a dealer buys from him: the three drugs, then VALUABLES (VI Rob's muggings) and DIRTY MONEY (VI Rob's bag)
    const int I_GOODS = 3, I_DIRTY = 4;
    static readonly string[] SN = { "WEED", "COKE", "PILLS", "VALUABLES", "DIRTY MONEY" };
    static readonly string[] SNL = { "weed", "coke", "pills", "valuables", "dirty money" };
    readonly ValuableStock stock=new ValuableStock();
    int goods {get{return stock.Count;}}                                                 // valuables he carries (scripts\\VIDrugs.state "goods N")
    // (1210) each place is someone: his name and what he pays top for (an index into SN), one per SPOTS entry - two launderers
    // (Broker, Bohan), a fence, two weed buyers, two coke buyers and a pills buyer
    static readonly string[] DNAME = { "THE BOOKKEEPER", "SMOKEY", "LEFTY", "SNOW", "DOC", "THE NOTARY", "ICE", "MAMBO" };
    static readonly int[] DSPEC = { I_DIRTY, 0, I_GOODS, 1, 2, I_DIRTY, 1, 0 };

    // ------------------------------------------------------------------ dealers
    class Dealer
    {
        public int spot; public Ped ped; public double seenAt = -99; public bool spawned; public double tryAt = -99, thawAt = -1;
        public float buyMul, sellMul;                          // per corner: what he asks / what he pays (of base)
        public string note = "";
    }
    readonly List<Dealer> dealers = new List<Dealer>();
    // GTA 6 has dealers on corners. (1210) Where each one stands: checked against the game's common\data\info.zon - six of
    // the eight old corners were in the river, the bay or Algonquin under the wrong names (only East Hook and the Mohawk lot
    // ever spawned). Now: the two that worked, and six pavements 4.5 m along the wall from one of the game's own ATMs (an ATM
    // pair's spacing gives the wall's direction: (sin h, cos h)), at the ATM's height. Broker and Dukes are open from the start.
    static readonly Vector3[] SPOTS = {
        new Vector3(877.8f, -175.1f, 4.9f),     // 0 Broker, East Hook (the phone run's spot)               THE BOOKKEEPER
        new Vector3(948.8f, -522.1f, 13.9f),    // 1 Broker, Hove Beach - the Mohawk Ave lot                SMOKEY
        new Vector3(1163.0f, -233.6f, 23.2f),   // 2 Broker, South Slopes (ATM 1158.5, -233.6, h 90)        LEFTY
        new Vector3(1140.0f, 841.4f, 35.6f),    // 3 Dukes, Steinway (3 m beside our ATM kiosk 1137,843; the EIC ATM was on a roof, D1) SNOW
        new Vector3(1791.6f, 846.9f, 16.8f),    // 4 Dukes, Meadows Park (ATM 1790.3, 842.6, h 16.5)       DOC
        new Vector3(213.1f, -524.4f, 9.1f),     // 5 Algonquin, The Exchange (ATMs 213.1, -519.9 / -518.8)   THE NOTARY
        new Vector3(-249.5f, 1358.1f, 25.1f),   // 6 Algonquin, East Holland (ATMs -249.5, 1362.6 / 1372.8)  ICE
        new Vector3(573.1f, 1395.3f, 11.1f)     // 7 Bohan, South Bohan (ATM 573.1, 1399.8, h -180)         MAMBO
    };
    static readonly string[] DEALER_MODELS = { "M_Y_DEALER", "M_Y_DRUG_01" };

    // ------------------------------------------------------------------ ui state
    bool open; int cursor; int mode;                          // mode 0 BUY, 1 SELL
    Dealer at; double noteUntil; string note = ""; bool padSeen;
    bool[] prev = new bool[6];                                // up, down, confirm, back, left, right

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
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id; bool padBroken;
    bool Fg() { try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid == myPid; } catch { return false; } }
    [DllImport("user32.dll")] static extern uint MapVirtualKey(uint code, uint type);
    static readonly bool hkRun = File.Exists(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "headless_dell.txt"));
    static int hkAt; static string hkLast;
    static string Hk()
    {
        if (!hkRun) return null; int hkNow = Environment.TickCount; if (unchecked(hkNow - hkAt) < 30) return hkLast; hkAt = hkNow; hkLast = null;
        try { string f = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "headless_keys.txt"); return hkLast = Disk.Keys(f); } catch { }
        return null;
    }
    static bool HkHas(string hk, int sc) { return hk != null && hk.Contains(" " + sc.ToString("X2") + " "); }

    public VIDrugs()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory;
        log = Path.Combine(dir, "scripts\\VIDrugs.log");
        stateFile = Path.Combine(dir, "scripts\\VIDrugs.state");
        ini = Path.Combine(dir, "scripts\\VIDrugs.ini");
        try { File.Delete(log); } catch { }
        for (int i = 0; i < P.Length; i++) { price[P[i]] = BASE[i]; own[P[i]] = 0; }
        LoadIni(); LoadState();
        Interval = Enabled ? 0 : 250;
        Tick += OnTick;
        this.PerFrameDrawing += new GTA.GraphicsEventHandler(DrawHooked);      // (1207f) the card was drawn from the tick: GTA IV only shows DRAW_RECT inside the graphics event
        // (1210) VI Rob hands a mugging's valuable over through this (none while the specialities are off)
        try { AppDomain.CurrentDomain.SetData("VI.LootAdd", new Converter<string, int>(LootAdd)); } catch (Exception ex) { Log("loot api: " + ex.Message); }
        PubLaunder();
        Log("started, enabled " + Enabled + ", carry " + Carry + ", prices " + price["weed"] + "/" + price["coke"] + "/" + price["pills"] +
            ", specialities " + Specialties + " (top " + TopPay + "%, launder " + LaunderRate + ", dirty " + DirtyRate + ", valuables $" + GoodsValue + " / " + GoodsRate + "%), blips " + BlipsOn + ", valuables " + goods);
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }
    double Now() { return sw.Elapsed.TotalSeconds; }

    // ------------------------------------------------------------------ ini
    DateTime IniStamp() { try { return File.Exists(ini) ? File.GetLastWriteTimeUtc(ini) : DateTime.MinValue; } catch { return DateTime.MinValue; } }
    void LoadIni()
    {
        iniStamp = IniStamp(); iniAt = Environment.TickCount;
        try
        {
            if (!File.Exists(ini)) return;
            foreach (string ln in File.ReadAllLines(ini))
            {
                string[] kv = ln.Split('='); if (kv.Length != 2) continue;
                string k = kv[0].Trim().ToLowerInvariant(), v = kv[1].Split(';')[0].Trim();
                bool b = v == "1" || v.ToLowerInvariant() == "true";
                int iv;
                if (k == "enabled") Enabled = b;
                if (k == "carry" && int.TryParse(v, out iv)) Carry = Math.Max(1, iv);
                if (k == "specialties") Specialties = b;
                if (k == "itemized") itemized = b;
                if (k == "blips") BlipsOn = b;
                if (k == "toppay" && int.TryParse(v, out iv)) TopPay = Math.Max(100, Math.Min(300, iv));
                if (k == "launderrate" && int.TryParse(v, out iv)) LaunderRate = Math.Max(1, Math.Min(100, iv));
                if (k == "dirtyrate" && int.TryParse(v, out iv)) DirtyRate = Math.Max(1, Math.Min(100, iv));
                if (k == "goodsvalue" && int.TryParse(v, out iv)) GoodsValue = Math.Max(1, iv);
                if (k == "goodsrate" && int.TryParse(v, out iv)) GoodsRate = Math.Max(1, Math.Min(100, iv));
                if (k == "dealey" || k == "dealkey") { if (v.StartsWith("0x")) int.TryParse(v.Substring(2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out DealKey); else int.TryParse(v, out DealKey); }
            }
        }
        catch (Exception ex) { Log("ini: " + ex.Message); }
    }
    bool IniChanged()
    {
        int t = Environment.TickCount; if (unchecked(t - iniAt) < 2000) return false; iniAt = t;
        if (Disk.Same(ini, iniStamp)) return false; DateTime st = IniStamp(); if (st == iniStamp) return false; iniStamp = st; return true;
    }

    // ------------------------------------------------------------------ state
    void LoadState()
    {
        try
        {
            if (!File.Exists(stateFile)) return;
            int persisted=0; string detail=null;
            foreach (string raw in File.ReadAllLines(stateFile))
            {
                string[] a = raw.Trim().Split(' '); if (a.Length < 2) continue;
                int iv;
                if (a[0] == "price" && a.Length >= 3 && int.TryParse(a[2], out iv)) price[a[1]] = Math.Max(1, iv);
                else if (a[0] == "own" && a.Length >= 3 && int.TryParse(a[2], out iv)) own[a[1]] = Math.Max(0, iv);
                else if (a[0] == "goods" && int.TryParse(a[1], out iv)) persisted=iv;
                else if(a[0]=="items1")detail=raw.Trim();
            }
            stock.Restore(persisted,detail);
            Log("state: prices " + price["weed"] + "/" + price["coke"] + "/" + price["pills"] + ", bag " + Held + "/" + Carry);
        }
        catch (Exception ex) { Log("load: " + ex.Message); }
    }
    void SaveState()
    {
        try
        {
            List<string> l = new List<string>();
            foreach (string p in P) { l.Add("price " + p + " " + price[p]); l.Add("own " + p + " " + own[p]); }
            l.Add("goods " + goods);
            l.Add(stock.Encode());
            string temp=stateFile+".tmp";
            File.WriteAllLines(temp,l.ToArray());
            if(File.Exists(stateFile))File.Replace(temp,stateFile,null);else File.Move(temp,stateFile);
        }
        catch (Exception ex) { Log("save: " + ex.Message); }
    }
    int Held { get { int n = 0; foreach (string p in P) n += own[p]; return n; } }

    // ------------------------------------------------------------------ prices
    // a corner asks a little over base and pays a little under it: the spread is the trade
    void CornerPrices(Dealer d)
    {
        float b = 0.92f + (float)((d.spot * 7919) % 100) / 400f;      // 0.92 .. 1.17 per corner
        d.buyMul = b;
        d.sellMul = b * 0.72f;
    }
    int Ask(Dealer d, string p) { return Math.Max(1, (int)Math.Round(price[p] * d.buyMul)); }
    int Pays(Dealer d, string p) { return Math.Max(1, (int)Math.Round(price[p] * d.sellMul)); }

    // ------------------------------------------------------------------ (1210) the specialities
    bool Spec(Dealer d, int item) { return Specialties && d != null && d.spot >= 0 && d.spot < DSPEC.Length && DSPEC[d.spot] == item; }
    string DName(Dealer d) { return Specialties && d != null && d.spot >= 0 && d.spot < DNAME.Length ? DNAME[d.spot] : "DEALER"; }
    static string Title(string s) { return CultureInfo.InvariantCulture.TextInfo.ToTitleCase(s.ToLowerInvariant()); }
    float Fresh(Dealer d)
    {   // each unit of his speciality he took lately: 3 % off his top price (at most 25 %); one is forgotten every minute
        int s = d.spot; if (s < 0 || s >= soldN.Length) return 1f;      // per place, not per ped: walking off and back keeps it
        double t = Now();
        if (soldN[s] > 0 && t - soldT[s] >= 60) { int n = (int)((t - soldT[s]) / 60); soldN[s] = Math.Max(0, soldN[s] - n); soldT[s] += n * 60.0; }
        return 1f - Math.Min(0.25f, 0.03f * soldN[s]);
    }
    readonly int[] soldN = new int[8]; readonly double[] soldT = new double[8];
    void Took(Dealer d, int n) { Fresh(d); int s = d.spot; if (s < 0 || s >= soldN.Length) return; if (soldN[s] == 0) soldT[s] = Now(); soldN[s] += n; }
    // what he pays for one unit (drugs, a valuable) - for dirty money: cents on the dollar
    int PaysItem(Dealer d, int i)
    {
        bool top = Spec(d, i);
        if (i < P.Length) return top ? Math.Max(1, (int)Math.Round(price[P[i]] * TopPay / 100f * Fresh(d))) : Pays(d, P[i]);
        if (i == I_GOODS) return Math.Max(1, (int)Math.Round(GoodsValue * (top ? Fresh(d) : GoodsRate / 100f)));
        return top ? LaunderRate : DirtyRate;
    }
    static readonly int[] ROWS_BUY = { 0, 1, 2, -1 }, ROWS_SELL = { 0, 1, 2, I_GOODS, I_DIRTY, -1 };      // -1 = CLOSE
    int[] RowsFor(int m) { return m == 1 && Specialties ? (itemized?stock.Rows():ROWS_SELL) : ROWS_BUY; }
    // VI Rob's bag (dirty money): VI Rob publishes "VI.BagTake" - f(0) tells what is in it, f(n) takes up to n and returns it
    Converter<int, int> BagFn() { try { return AppDomain.CurrentDomain.GetData("VI.BagTake") as Converter<int, int>; } catch { return null; } }
    int bagSeen; double bagSeenAt = -99;
    int BagNow()
    {   // the card asks every frame: once every half second
        double t = Now(); if (t - bagSeenAt < 0.5) return bagSeen; bagSeenAt = t;
        Converter<int, int> f = BagFn(); bagSeen = 0; if (f != null) { try { bagSeen = Math.Max(0, f(0)); } catch { } }
        return bagSeen;
    }
    // VI Rob hands a mugging's valuable over (a watch, a phone ...): 0 = not taken (specialities off, or he carries 20)
    int LootAdd(string what)
    {
        if (!Enabled || !Specialties) return 0;
        if (goods >= GoodsMax) { Log("loot: " + what + " left behind - he carries " + GoodsMax + " valuables already"); return 0; }
        if(!stock.Add(what))return 0; SaveState(); Log("loot: + " + what + " (valuables " + goods + ")"); return goods;
    }
    // VI Rob reads this: with the specialities on, the safehouse stash keeps only part of the bag (a launderer pays more)
    bool launderPub, launderSet;
    void PubLaunder()
    {
        bool v = Enabled && Specialties; if (launderSet && v == launderPub) return;
        launderSet = true; launderPub = v; try { AppDomain.CurrentDomain.SetData("VI.Drugs.Launder", v); } catch { }
        Log("VI.Drugs.Launder " + v);
    }
    // the places on the map: GTA IV's dollar 'deal' sprite (78, VI Minimap draws GTA 6's deal icon for it), short range (on
    // the minimap when near, always on the pause map), named after the man and what he wants
    readonly int[] blipH = new int[8]; double blipAt = -99, blipCheck; bool blipSpec;
    string BlipName(int i) { return Specialties ? Title(DNAME[i]) + " - " + SNL[DSPEC[i]] : "Drug dealer"; }
    void BlipsTick()
    {
        double t = Now(); if (t - blipAt < 1.0) return; blipAt = t;
        bool want = Enabled && BlipsOn, rename = blipSpec != Specialties; blipSpec = Specialties;
        int made = 0, gone = 0;
        if (want && t - blipCheck >= 10.0)
        {   // a blip the game cleared (a load, a mission's clean-up) is made again on the next pass
            blipCheck = t;
            for (int i = 0; i < blipH.Length; i++) if (blipH[i] > 0) { bool ok = true; try { ok = Function.Call<bool>("DOES_BLIP_EXIST", blipH[i]); } catch { } if (!ok) { Log("blip " + i + ": gone, made again"); blipH[i] = 0; } }
        }
        for (int i = 0; i < SPOTS.Length && i < blipH.Length; i++)
        {
            if (want && blipH[i] == 0)
            {
                try
                {
                    GTA.Native.Pointer bp = typeof(int); Function.Call("ADD_BLIP_FOR_COORD", SPOTS[i].X, SPOTS[i].Y, SPOTS[i].Z, bp); blipH[i] = bp;
                    if (blipH[i] == 0) { blipH[i] = -1; Log("blip " + i + ": the game gave no blip"); continue; }
                    Function.Call("CHANGE_BLIP_SPRITE", blipH[i], 78);
                    Function.Call("CHANGE_BLIP_NAME_FROM_ASCII", blipH[i], BlipName(i));
                    Function.Call("SET_BLIP_AS_SHORT_RANGE", blipH[i], true);
                    made++;
                }
                catch (Exception ex) { Log("blip " + i + ": " + ex.Message); blipH[i] = -1; }
            }
            else if (want && blipH[i] > 0 && rename) { try { Function.Call("CHANGE_BLIP_NAME_FROM_ASCII", blipH[i], BlipName(i)); } catch { } }
            else if (!want && blipH[i] != 0)
            {
                if (blipH[i] > 0) { try { Function.Call("REMOVE_BLIP", blipH[i]); } catch { } gone++; }
                blipH[i] = 0;
            }
        }
        if (made > 0) Log("blips: " + made + " dealer place(s) on the map");
        if (gone > 0) Log("blips: " + gone + " removed (switched off)");
    }
    // the market drifts on its own: called a few times a minute, ±1 (nothing is ever "free money")
    double lastDrift = -99;
    void Drift(double now, Random rnd)
    {
        if (now - lastDrift < 25.0) return; lastDrift = now;
        string p = P[rnd.Next(P.Length)];
        int step = rnd.Next(0, 3) == 0 ? 1 : -1;
        price[p] = Math.Max((int)(BASE[Array.IndexOf(P, p)] * 0.55), Math.Min((int)(BASE[Array.IndexOf(P, p)] * 1.6), price[p] + step * Math.Max(1, BASE[Array.IndexOf(P, p)] / 40)));
    }

    // ------------------------------------------------------------------ dealers
    Random rnd = new Random();
    Vector3 SpotOf(Dealer d) { return d.ped != null && d.ped.Exists() ? d.ped.Position : SPOTS[d.spot]; }
    Dealer DealerAt(int spot)
    {
        foreach (Dealer d in dealers) if (d.spot == spot) return d;
        return null;
    }
    int NearSpot(Ped me)
    {
        int best = -1; float bd = 110f;
        for (int i = 0; i < SPOTS.Length; i++) { float d = (SPOTS[i] - me.Position).Length(); if (d < bd) { bd = d; best = i; } }
        return best;
    }
    Ped FindNearbyDealerPed(Ped me)
    {
        try { if (Function.Call<bool>("GET_MISSION_FLAG")) return null; } catch { return null; }      // (1.2, Nexus) a mission's dealers are the mission's
        try
        {
            foreach (Ped p in World.GetPeds(me.Position, 70f))
            {
                if (p == null || !p.Exists() || p == me) continue;
                try { if (p.isRequiredForMission) continue; } catch { continue; }      // (1.2, Nexus) a mission's man (Blow Your Cover): never ours
                foreach (string m in DEALER_MODELS)
                {
                    try { if (p.Model.Hash == new Model(m).Hash) return p; } catch { }
                }
            }
        }
        catch { }
        return null;
    }
    void SpawnAt(Ped me, int spot)
    {
        Dealer d = DealerAt(spot);
        if (d != null && d.ped != null && d.ped.Exists()) return;
        if (d == null) { d = new Dealer(); d.spot = spot; CornerPrices(d); dealers.Add(d); }
        // (1207f) never spawn a corner out of the streamed world (it is culled in a frame and respawned every tick - the
        // v1210 log showed 85 spawns in 3 s), and never retry a corner more than once every 15 s
        if ((SPOTS[spot] - me.Position).Length() > 110f) return;
        if (d.tryAt > 0 && Now() - d.tryAt < 15) return;
        d.tryAt = Now();
        try
        {
            Ped p = FindNearbyDealerPed(me);
            if (p != null) { d.ped = p; d.spawned = false; Log("dealer " + spot + ": reusing " + p.Model.Hash.ToString("X8") + " at " + F(p.Position)); }
            else
            {
                bool ok = false;
                foreach (string m in DEALER_MODELS)
                {
                    try
                    {
                        Model mod = new Model(m);
                        Function.Call("REQUEST_MODEL", mod.Hash);
                        for (int w = 0; w < 20 && !Function.Call<bool>("HAS_MODEL_LOADED", mod.Hash); w++) Wait(50);
                        if (!Function.Call<bool>("HAS_MODEL_LOADED", mod.Hash)) continue;
                        // (1210) SPOTS are now where he stands (the old +1.8, +0.9 was for corners the runner put Niko on)
                        Vector3 at = SPOTS[spot];
                        // the game's own safe place for a ped there (a pavement node), if it has one close by: not in a wall,
                        // not on the road. Kept only within 6 m and 3 m of height (no other street, no roof)
                        try
                        {
                            GTA.Native.Pointer sx = typeof(float), sy = typeof(float), sz = typeof(float);
                            bool sok = Function.Call<bool>("GET_SAFE_POSITION_FOR_CHAR", at.X, at.Y, at.Z + 1f, true, sx, sy, sz);
                            Vector3 sv = new Vector3((float)sx, (float)sy, (float)sz);
                            float dx2 = sv.X - at.X, dy2 = sv.Y - at.Y;
                            if (sok && sv.Z != 0f && dx2 * dx2 + dy2 * dy2 < 36f && Math.Abs(sv.Z - at.Z) < 3f) { Log("dealer " + spot + ": the game's safe spot " + F(sv) + " (" + Math.Sqrt(dx2 * dx2 + dy2 * dy2).ToString("0.0") + " m off)"); at = new Vector3(sv.X, sv.Y, at.Z); }
                            else Log("dealer " + spot + ": safe spot " + (sok ? F(sv) + " not used" : "none") + " - the stored one");
                        }
                        catch (Exception ex) { Log("dealer " + spot + ": safe spot - " + ex.Message); }
                        // (1210) on the ground itself: w1698 saw a dealer made in view land and get up off the ground
                        // w1700: made at the spot's stored height with the lot loaded he stayed under it (the probe from +2 m found
                        // nothing, from +10 m it hit the El above) - probe up from +1 m, under any bridge, and use the first floor found
                        float gzv = 0f, from = 0f; string probes = "";
                        // w1701: the corners' stored z (6) is a guess - the Mohawk lot is at 13.9 - so climb up to 30 m: the first floor found
                        // from below is the street level (a bridge or a roof further up is never reached)
                        for (float up = 1f; up <= 30.01f && gzv == 0f; up += 1f)
                        {
                            float g = Ground(at.X, at.Y, at.Z + up);
                            if (g != 0f && g > at.Z - 3f && g < at.Z + up) { gzv = g; from = up; probes = g.ToString("0.00"); }
                        }
                        float meZ = 0f; try { meZ = me.Position.Z; } catch { }
                        if (gzv == 0f && meZ != 0f)
                        {   // no floor found: he stands near the corner on the same pavement - his feet are the height
                            float dx = me.Position.X - at.X, dy = me.Position.Y - at.Y;
                            if (dx * dx + dy * dy < 30f * 30f && meZ - 1f > at.Z - 3f && meZ - 1f < at.Z + 30f) { gzv = meZ - 1f; from = -1f; }
                        }
                        if (gzv != 0f) at = new Vector3(at.X, at.Y, gzv + 0.05f);
                        Ped np = World.CreatePed(mod, at);
                        try { np.Heading = (float)(rnd.Next(0, 360)); } catch { }
                        if (np != null && np.Exists())
                        {
                            d.ped = np; ok = true; try { np.isRequiredForMission = true; } catch { }
                            try { Function.Call("FREEZE_CHAR_POSITION", np, true); d.thawAt = Now() + 1.5; } catch { }      // the loose bricks of a lot knocked him over
                            Log("dealer " + spot + ": spawned " + m + " at " + F(np.Position) + " (ground " + (gzv == 0f ? "not found - the stored height" : gzv.ToString("0.00") + (from < 0 ? " from his feet" : " probed from +" + from.ToString("0") + " m")) + ", he is at z " + meZ.ToString("0.00") + ")"); break;
                        }
                    }
                    catch (Exception ex) { Log("dealer " + spot + " " + m + ": " + ex.Message); }
                }
                if (!ok) { Log("dealer " + spot + ": no dealer model spawned (corner left empty)"); return; }
                d.spawned = true;
            }
            // (1210) our own dealer stays ours (Cull deletes him past 220 m, the switch puts him away, a dead one goes back to the
            // game): handed to the game at once, it removed him out of sight and w1697 logged a new spawn every 15 s
            if (!d.spawned) d.ped.isRequiredForMission = false;
            try { Function.Call("TASK_STAND_STILL", d.ped, -1); } catch { }
            // (1209b) a SET_PED_RELATIONSHIP_GROUP call stood here: not a native of this game (a silent no-op) - removed
        }
        catch (Exception ex) { Log("spawn " + spot + ": " + ex.Message); }
    }
    static string F(Vector3 v) { return v.X.ToString("0") + "," + v.Y.ToString("0") + "," + v.Z.ToString("0"); }
    void FacePlayer(Dealer d, Ped me)
    {
        try
        {
            if (d.ped == null || !d.ped.Exists() || me == null) return;
            double t = Now();
            if (t - d.seenAt < 1.2) return;
            d.seenAt = t;
            Vector3 p = me.Position;
            Function.Call("TASK_TURN_CHAR_TO_FACE_COORD", d.ped, p.X, p.Y, p.Z);
        }
        catch { }
    }
    int CopsSeen(Ped me)
    {
        int n = 0;
        try
        {
            foreach (Ped p in World.GetPeds(me.Position, 25f))
            {
                if (p == null || !p.Exists() || p == me) continue;
                bool cop = false;
                try { cop = p.PedType == PedType.Cop; } catch { }
                if (!cop) continue;
                try { if (!Function.Call<bool>("HAS_CHAR_SPOTTED_CHAR", p, me)) continue; } catch { }
                n++;
            }
        }
        catch { }
        return n;
    }
    void Risk(Ped me)
    {
        int seen = CopsSeen(me);
        if (seen <= 0) return;
        sights += seen;
        Log("risk: " + seen + " cop(s) saw the deal (total " + sights + ")");
        if (sights >= 2)
        {
            sights = 0;
            try { if (Player.WantedLevel < 1) Player.WantedLevel = 1; } catch { }
            Post("HEAT", "A cop saw the deal. The dealer is gone until the heat is off.");
        }
    }
    int sights;

    // ------------------------------------------------------------------ keys
    bool[] Pressed()
    {
        bool[] now = new bool[6];
        if (Fg())
        {
            now[0] = (GetAsyncKeyState(0x26) & 0x8000) != 0;      // Up
            now[1] = (GetAsyncKeyState(0x28) & 0x8000) != 0;      // Down
            now[2] = (GetAsyncKeyState(0x0D) & 0x8000) != 0 || (GetAsyncKeyState(DealKey) & 0x8000) != 0;   // Enter / E
            now[3] = (GetAsyncKeyState(0x08) & 0x8000) != 0;      // Backspace
            now[4] = (GetAsyncKeyState(0x25) & 0x8000) != 0;      // Left
            now[5] = (GetAsyncKeyState(0x27) & 0x8000) != 0;      // Right
        }
        {
            string hk = Hk();
            if (hk != null)
            {
                now[0] |= HkHas(hk, 0xC8); now[1] |= HkHas(hk, 0xD0);
                now[2] |= HkHas(hk, 0x1C) || HkHas(hk, (int)MapVirtualKey((uint)DealKey, 0));
                now[3] |= HkHas(hk, 0x0E);
                now[4] |= HkHas(hk, 0xCB); now[5] |= HkHas(hk, 0xCD);
            }
        }
        if (!padBroken)
        {
            try
            {
                XState st;
                if (XInputGetState(out st) == 0)
                {
                    ushort b = st.pad.buttons; if (b != 0) padSeen = true; else for(int z=0;z<6;z++)if(now[z])padSeen=false;
                    now[0] |= (b & 0x0001) != 0; now[1] |= (b & 0x0002) != 0;
                    now[2] |= (b & 0x1000) != 0; now[3] |= (b & 0x2000) != 0;
                    now[4] |= (b & 0x0004) != 0; now[5] |= (b & 0x0008) != 0;
                }
            }
            catch { padBroken = true; }
        }
        bool[] e = new bool[6];
        for (int i = 0; i < 6; i++) { e[i] = now[i] && !prev[i]; prev[i] = now[i]; }
        return e;
    }

    // ------------------------------------------------------------------ frame
    void OnTick(object sender, EventArgs e) { try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); } }
    void Frame()
    {
        if (IniChanged())
        {
            bool was = Enabled; LoadIni();
            if (was && !Enabled) { if (open) Close(); Interval = 250; PutAway(); Log("switched off"); }
            else if (!was && Enabled) { Interval = 0; Log("switched on"); }
        }
        PubLaunder();
        BlipsTick();      // (1210) the places on the map (gone when switched off)
        if (!Enabled) return;
        Ped me = Player.Character; if (me == null || !me.Exists()) return;
        double now = Now();
        Drift(now, rnd);
        bool[] k = Pressed();
        TestHook(me);

        // (12-11, Nexus: Corner Kids) a story mission: the corners stand aside - no dealer made or borrowed, no DEAL card, and
        // ours go back to the game (unfrozen, no longer kept) so a mission's fight on a corner is the mission's alone
        bool mission = false; try { mission = Function.Call<bool>("GET_MISSION_FLAG"); } catch { }
        if (mission)
        {
            if (!missionAside) { missionAside = true; if (open) Close(); MissionRelease(); Log("a mission: the corners stand aside"); }
            return;
        }
        if (missionAside) { missionAside = false; Log("mission over: the corners are back"); }

        // keep the corner near him alive, and put the far ones away
        int near = NearSpot(me);
        if (near >= 0) SpawnAt(me, near);
        Cull(me);

        if (!open)
        {
            Dealer d = ClosestDealer(me, 3.2f);
            if (d != null && d.ped != null && d.ped.Exists())
            {
                FacePlayer(d, me);
                Prompt(d, Specialties ? "DEAL WITH " + DName(d) : "DEAL");      // (1210) the man has a name
                if (k[2]) OpenMenu(d);
            }
            return;
        }
        // the menu is open
        if (at == null || at.ped == null || !at.ped.Exists() || !me.isAlive || me.isInVehicle() || (at.ped.Position - me.Position).Length() > 4.5f) { Close(); return; }
        if (Hush()) { Close(); return; }      // WASTED / BUSTED / the crash camera: the card goes, his control comes back with the game's
        try { Function.Call("SET_PLAYER_CONTROL", Player, false); } catch { }      // held every frame: a mission or another script may hand it back
        if(k[3]){Close();return;}
        if(k[4] || k[5]){
            mode=1-mode;cursor=0;protectCash=false;noteUntil=0;Click();
            RefreshOffers(0);
        }else{
            int step=k[1]?1:k[0]?-1:0;
            RefreshOffers(step);
            if(step!=0)Click();
            else if(k[2])ConfirmOffer(me);
        }
        if(open && at!=null)DrawCard(me);
    }
    static float Ground(float x, float y, float fromZ)
    {
        try { GTA.Native.Pointer gp = typeof(float); Function.Call("GET_GROUND_Z_FOR_3D_COORD", x, y, fromZ, gp); return (float)gp; } catch { return 0f; }
    }
    void PutAway()
    {   // (1210) switched off: our dealers leave with it; a street ped we only borrowed goes back to the game
        int n = 0;
        foreach (Dealer d in dealers)
        {
            if (d.ped == null) continue;
            try { if (d.ped.Exists()) { if (d.spawned) d.ped.Delete(); else d.ped.NoLongerNeeded(); n++; } } catch { }
            d.ped = null; d.tryAt = -99;
        }
        if (n > 0) Log("put away " + n + " dealer(s)");
    }
    bool missionAside;
    void MissionRelease()
    {   // (12-11) a mission starts: a dealer he can see is handed to the game (it may walk off or clean him up), one he can't goes
        int n = 0;
        foreach (Dealer d in dealers)
        {
            if (d.ped == null) continue;
            try
            {
                if (d.ped.Exists())
                {
                    try { Function.Call("FREEZE_CHAR_POSITION", d.ped, false); } catch { }
                    try { d.ped.isRequiredForMission = false; } catch { }
                    bool seen = false; try { seen = d.ped.isOnScreen; } catch { }
                    if (d.spawned && !seen) d.ped.Delete(); else d.ped.NoLongerNeeded();
                    n++;
                }
            }
            catch { }
            d.ped = null; d.thawAt = -1; d.tryAt = -99;
        }
        if (n > 0) Log("a mission: " + n + " dealer(s) handed back");
    }
    void Cull(Ped me)
    {
        for (int i = dealers.Count - 1; i >= 0; i--)
        {
            Dealer d = dealers[i];
            if (d.ped == null || !d.ped.Exists()) continue;
            if (d.thawAt > 0 && Now() >= d.thawAt) { d.thawAt = -1; try { Function.Call("FREEZE_CHAR_POSITION", d.ped, false); } catch { } }
            if (d.spawned && (d.ped.Position - me.Position).Length() > 220f) { try { d.ped.Delete(); } catch { } d.ped = null; Log("dealer " + d.spot + ": put away (far)"); continue; }
            bool dead = false; try { dead = !d.ped.isAlive; } catch { }
            if (dead) { try { d.ped.NoLongerNeeded(); } catch { } d.ped = null; d.tryAt = Now() + 45; Log("dealer " + d.spot + ": dead - the body is the game's, the corner waits a minute"); }
        }
    }
    Dealer ClosestDealer(Ped me, float maxD)
    {
        Dealer best = null; float bd = maxD;
        foreach (Dealer d in dealers)
        {
            if (d.ped == null || !d.ped.Exists()) continue;
            float dd = (d.ped.Position - me.Position).Length();
            if (dd < bd) { bd = dd; best = d; }
        }
        return best;
    }

    // ------------------------------------------------------------------ trade
    void OpenMenu(Dealer d)
    {
        open = true; at = d; cursor = 0; railTab=-1;
        bagSeenAt=-99;mode=Specialties && (goods>0 || Held>0 || BagNow()>0)?1:0;
        protectCash=false;lastOffer=lastMode=-1;noteUntil=0;RefreshOffers(0);
        try{MM_UI(9,"");}catch{}
        try { Function.Call("TASK_TURN_CHAR_TO_FACE_COORD", d.ped, Player.Character.Position.X, Player.Character.Position.Y, Player.Character.Position.Z); } catch { }
        try { Function.Call("PLAY_SOUND_FRONTEND", -1, "FRONTEND_MENU_SELECT_FORWARD"); } catch { }
        Hold(true);
        Log("menu open (spot " + d.spot + " " + DName(d) + (Specialties ? ", pays top for " + SNL[DSPEC[d.spot]] : "") + ", ask " + Ask(d, "weed") + " pay " + Pays(d, "weed") + ")");
    }
    void Close()
    {
        open = false; at = null; railTab=-1;protectCash=false;bagUntil=0;
        AppDomain.CurrentDomain.SetData("VI.DealerPanel",null);
        Hold(false);
        if (mmCard) { try { MM_UI(15, ""); } catch { } }      // the card goes at once (a slot otherwise stays 300 ms)
        try { Function.Call("PLAY_SOUND_FRONTEND", -1, "FRONTEND_MENU_BACK"); } catch { }
        Log("menu close");
    }
    // (1210, U2 shoot) Up in the menu also brought GTA IV's phone (and the iFruit over it) up: his control is held while the
    // card is open, as VI Trunk's menu does, and VI.Menu tells VI HUD a menu is up
    bool held;
    void Hold(bool on)
    {
        try { Function.Call("SET_PLAYER_CONTROL", Player, !on); } catch { }
        try { AppDomain.CurrentDomain.SetData("VI.Menu", on); } catch { }
        held = on;
    }
    void Click() { try { Function.Call("PLAY_SOUND_FRONTEND", -1, "FRONTEND_MENU_NAVIGATE_UP_DOWN"); } catch { } }
    void Trade(Ped me)
    {
        int[] rows = RowsFor(mode); int it = rows[Math.Max(0, Math.Min(cursor, rows.Length - 1))];
        if (it < 0) { Close(); return; }          // the last row is CLOSE
        if (Player.WantedLevel > 0) { Note("Come back when the heat is off."); return; }
        if (mode == 0) Buy(me, P[it], 1);
        else if (it < P.Length) Sell(me, P[it], 1);
        else if (it >= ValuableStock.First) SellGoods(me,it-ValuableStock.First);
        else if (it == I_GOODS) SellGoods(me);
        else SellDirty(me);
    }
    void Buy(Ped me, string p, int n)
    {
        int idx = Array.IndexOf(P, p); if (idx < 0) { Log("buy: no product " + p); return; }
        // (1210) a specialist buys his speciality - he never sells it (no buying it here to sell it back to him)
        if (Spec(at, idx)) { Note(Title(DName(at)) + " buys " + SNL[idx] + ", he doesn't sell it."); Log("buy " + p + " refused: " + DName(at) + "'s speciality"); return; }
        int cost = Ask(at, p) * n;
        if (Held + n > Carry) { Note("You can't carry more (" + Carry + " units)."); Log("buy " + p + " refused: carrying " + Held + "/" + Carry); return; }
        if (Player.Money < cost) { Note("Not enough money ($" + cost + ")."); Log("buy " + p + " refused: money " + Player.Money + " < " + cost); return; }
        if(cost<=0 || !SettleWallet(-cost)){Note("Purchase declined.");return;}
        own[p] += n; SaveState();
        Risk(me);
        Note("Bought " + n + " " + PN[idx] + " for $" + cost + ".");
        Log("buy " + p + " x" + n + " for " + cost + " (spot " + at.spot + ", carrying " + Held + "/" + Carry + ")");
    }
    void Sell(Ped me, string p, int n)
    {
        int idx = Array.IndexOf(P, p); if (idx < 0) { Log("sell: no product " + p); return; }
        if (own[p] < n) { Note("You have no " + PN[idx] + " to sell."); Log("sell " + p + " refused: own " + own[p]); return; }
        bool top = Spec(at, idx);
        if(n<1)return;
        int one = PaysItem(at, idx), pay = 0;
        int before=top?soldN[at.spot]:0;double when=top?soldT[at.spot]:0;
        for (int i = 0; i < n; i++) { pay += PaysItem(at, idx); if (top) Took(at, 1); }      // his price drops a little with each one
        if(!PaidInFull(pay)){
            if(top){soldN[at.spot]=before;soldT[at.spot]=when;}
            Note("No payment. Stock kept.");return;
        }
        own[p] -= n; SaveState();
        Payment(PN[idx],pay);
        Risk(me);
        Note("Sold " + n + " " + PN[idx] + " for $" + pay + (top ? " - top price." : "."));
        Log("sell " + p + " x" + n + " for " + pay + " (first " + one + (top ? ", his speciality, " + DName(at) : "") + ", spot " + at.spot + ", carrying " + Held + "/" + Carry + ")");
    }
    // (1210) a valuable from a mugging: the fence pays what it is worth, anyone else a part of it
    int Quote(int id){
        return itemized ? stock.Price(id,GoodsValue,Spec(at,I_GOODS)?Fresh(at):GoodsRate/100f) : PaysItem(at,I_GOODS);
    }
    void SellGoods(Ped me,int id=-1)
    {
        if (goods <= 0) { Note("You carry no valuables (mug someone)."); Log("sell valuables refused: none"); return; }
        if(id<0)id=stock.FirstHeld;
        if(stock.Qty(id)==0 || !Specialties)return;
        bool top=Spec(at,I_GOODS);
        int pay=Quote(id);
        if(!PaidInFull(pay)){Note("No payment. Item kept.");return;}
        stock.Remove(id);
        Payment(ValuableStock.Names[id],pay);
        // After the last unit, keep the selection in valuables. A second press cannot sell the cash bag.
        if(mode==1 && itemized)cursor=Math.Max(3,Math.Min(cursor,stock.Rows().Length-3));
        if(top)Took(at,1);
        SaveState();
        Risk(me);
        Note(ValuableStock.Names[id]+"   +$"+pay+(top?"   TOP PRICE":""));
        Log("sell valuables x1 for " + pay + (top ? " (his speciality, " + DName(at) + ")" : "") + " (spot " + at.spot + ", " + goods + " left)");
    }
    // (1210) VI Rob's bag: the whole of it, cleaned at his rate (a launderer's, else the street's)
    // Pay only for a confirmed item. A capped wallet must not consume an item.
    bool PaidInFull(int amount){return amount>0 && SettleWallet(amount);}
    bool SettleWallet(int amount){
        if(amount==0)return false;
        int was;
        try{was=Player.Money;}catch{return false;}
        if((long)was+amount>int.MaxValue || (long)was+amount<0)return false;
        try{Player.Money=was+amount;}catch{}
        for(int read=0;read<3;read++)try{
            int balance=Player.Money;
            if(balance==was+amount)return true;
            if((balance>was && balance<was+amount)||(balance<was && balance>was+amount))Player.Money=was;
            return false;
        }catch{}
        return false;
    }
    void Payment(string item,int paid){
        if(paid<=0)return;
        try {
            var publish=AppDomain.CurrentDomain.GetData("VI.DealerPaid") as Action<string,string,int>;
            if(publish!=null)publish(Title(DName(at)),Title(item),paid);
        }catch(Exception e){Log("receipt: "+e.Message);}
    }
    void SellDirty(Ped me)
    {
        Converter<int,int> f=BagFn();
        int bag=0;
        try{if(f!=null)bag=f(0);}catch{}
        bagSeenAt=-99;
        if(bag<=0){Note("No dirty money on you.");return;}
        int rate=PaysItem(at,I_DIRTY);
        if(open && (bag!=bagQuote || rate!=bagRate)){Note("Bag changed. Check the offer.");return;}
        int paid=0;
        var exchange=AppDomain.CurrentDomain.GetData("VI.BagExchange") as Func<int,int,int>;
        if(exchange!=null){
            paid=exchange(bag,rate);
        }else{
            // Compatibility with older versions of the separately selectable bag feature.
            int value=BagValue(bag,rate);
            if(PaidInFull(value)){
                int taken=0;
                try{taken=f(bag);}catch{}
                paid=BagValue(Math.Min(bag,Math.Max(0,taken)),rate);
                if(paid<value)Player.Money-=value-paid;
            }
        }
        if(paid<0){Note("Checking wallet...");return;}
        if(paid==0){Note("No payment. Bag kept.");return;}
        SaveState();
        Payment("Stash bag",paid);
        Risk(me);
        Note("Bag payment   +"+Amount(paid));
        Log("bag payment "+paid+" (spot "+at.spot+")");
    }

    // ------------------------------------------------------------------ drawing
    void Note(string s) { note = s; noteUntil = Now() + 2.6; }
    void Post(string title, string text)
    {
        try
        {
            object al = AppDomain.CurrentDomain.GetData("VIHud.Alive");
            if (al is int && Math.Abs(unchecked(Environment.TickCount - (int)al)) < 2000)
            {
                string q = AppDomain.CurrentDomain.GetData("VI.NoticeQ") as string;
                AppDomain.CurrentDomain.SetData("VI.NoticeQ", (q ?? "") + (title + "|" + text).Replace("\n", " ") + "\n");
                return;
            }
        }
        catch { }
        try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", text, 4000, 1); } catch { }
    }
    void Txt(string s, float x, float y, float sc, int r, int g, int b, int a, bool right)
    {
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", r, g, b, a);
        Function.Call("SET_TEXT_CENTRE", false); Function.Call("SET_TEXT_RIGHT_JUSTIFY", right); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0);
        Function.Call("SET_TEXT_WRAP", 0.0f, right ? x : 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", right ? 0.0f : x, y, "STRING", s);
    }
    void TxtC(string s, float x, float y, float sc, int r, int g, int b, int a)
    {   // centred on x (the BUY / SELL tabs: Txt began at the tab's middle and ran out of it)
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", r, g, b, a);
        Function.Call("SET_TEXT_CENTRE", true); Function.Call("SET_TEXT_RIGHT_JUSTIFY", false); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0);
        Function.Call("SET_TEXT_WRAP", 0.0f, 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", x, y, "STRING", s);
    }
    void Rect(float x, float y, float w, float h, int r, int g, int b, int a) { Function.Call("DRAW_RECT", x + w / 2f, y + h / 2f, w, h, r, g, b, a); }

    // the world prompt on the dealer: VI HUD's slot 9 (the trunk's prompts), else our own cap
    // (1210) no world prompt over the WASTED / BUSTED screens or the crash camera (VI Extras sets AppDomain "VI.Cinema"),
    // nor while he is dead or being arrested (w1622: OPEN TRUNK was drawn across the WASTED word)
    bool Hush() { try { object c = AppDomain.CurrentDomain.GetData("VI.Cinema"); if (c is bool && (bool)c) return true; } catch { } try { Ped p = Player.Character; if (p == null || !p.Exists() || !p.isAlive || p.Health <= 0) return true; return Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { return false; } }
    bool Prompt(Dealer d, string word)
    {
        if (Hush()) return true;
        try
        {
            Vector3 pos; Vector3 fwd, right, up; float fov;
            if (!CamNow(out pos, out fwd, out right, out up, out fov)) return false;
            float aspect = 16f / 9f;
            try { System.Drawing.Size res = Game.Resolution; if (res.Height > 0) aspect = (float)res.Width / res.Height; } catch { }
            Vector3 head = d.ped.Position + new Vector3(0f, 0f, 0.75f);
            Vector3 dvec = head - pos; float depth = Vector3.Dot(dvec, fwd);
            if (depth < 0.5f) return false;
            float th = (float)Math.Tan(fov * Math.PI / 360.0);
            float sx = 0.5f + 0.5f * Vector3.Dot(dvec, right) / (depth * th * aspect);
            float sy = 0.5f - 0.5f * Vector3.Dot(dvec, up) / (depth * th);
            if (sx < 0.02f || sx > 0.98f || sy < 0.02f || sy > 0.98f) return false;
            float px = sx * 1280f, py = sy * 720f;
            CultureInfo ic = CultureInfo.InvariantCulture;
            string key = padSeen ? "A" : "E";
            System.Text.StringBuilder b = new System.Text.StringBuilder();
            b.Append("P ").Append((px - 12f).ToString("0.#", ic)).Append(' ').Append((py + 18f).ToString("0.#", ic)).Append(" 24 24 245 245 247 0.97 12\n");
            b.Append("T ").Append(px.ToString("0.#", ic)).Append(' ').Append((py + 30f).ToString("0.#", ic)).Append(" 9 16 16 18 1 1|").Append(key).Append('\n');
            b.Append("T ").Append((px + 20f).ToString("0.#", ic)).Append(' ').Append((py + 30f).ToString("0.#", ic)).Append(" 11.5 255 255 255 1 0|").Append(word).Append('\n');
            try { MM_UI(9, b.ToString()); return true; } catch { }
        }
        catch { }
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        Txt("E  " + word, 0.5f, 0.5f, 0.34f, 255, 255, 255, 230, false);
        return true;
    }
    bool CamNow(out Vector3 pos, out Vector3 fwd, out Vector3 right, out Vector3 up, out float fov)
    {
        pos = fwd = right = up = Vector3.Zero; fov = 50f;
        try
        {
            GTA.Native.Pointer c = typeof(int); Function.Call("GET_GAME_CAM", c); int cam = (int)c; if (cam == 0) return false;
            GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float), rx = typeof(float), ry = typeof(float), rz = typeof(float), f = typeof(float);
            Function.Call("GET_CAM_POS", cam, x, y, z); Function.Call("GET_CAM_ROT", cam, rx, ry, rz); Function.Call("GET_CAM_FOV", cam, f);
            pos = new Vector3((float)x, (float)y, (float)z); fov = (float)f; if (fov < 1f) return false;
            double p = (float)rx * Math.PI / 180.0, yw = (float)rz * Math.PI / 180.0;
            fwd = new Vector3((float)(-Math.Sin(yw) * Math.Cos(p)), (float)(Math.Cos(yw) * Math.Cos(p)), (float)Math.Sin(p));
            right = new Vector3(fwd.Y, -fwd.X, 0f); right.Normalize(); up = Vector3.Cross(right, fwd);
            return true;
        }
        catch { return false; }
    }
    void DrawHooked(object sender, GTA.GraphicsEventArgs e)
    {
        try { if (!Enabled || !open || at == null) return; Ped me = Player.Character; if (me == null || !me.Exists()) return; DrawCard(me); } catch { }
    }
    // the trade card: GTA 6's dark panel, right side, the chosen row light
    // 1280 x 720 layout units. Existing MM_UI vector batches scale with the HUD.
    sealed class Ink {
        readonly System.Text.StringBuilder s;
        static readonly CultureInfo ci=CultureInfo.InvariantCulture;
        readonly float scaleX=1;
        public Ink(System.Text.StringBuilder outbuf){
            s=outbuf;
            try{
                var size=Game.Resolution;
                if(size.Width>0 && size.Height>0)scaleX=(16f/9f)*size.Height/size.Width;
            }catch{}
        }
        float X(float x){return 1280-(1280-x)*scaleX;}
        static string F(float n){return n.ToString("0.##",ci);}
        static string RGB(int rgb){return ((rgb>>16)&255)+" "+((rgb>>8)&255)+" "+(rgb&255);}
        public void B(float x,float y,float w,float h,int color,float a=1,float rad=0){
            s.Append("P ").Append(F(X(x))).Append(' ').Append(F(y)).Append(' ').Append(F(w*scaleX)).Append(' ').Append(F(h)).Append(' ').Append(RGB(color)).Append(' ').Append(F(a)).Append(' ').Append(F(rad)).Append('\n');
        }
        public void T(float x,float y,float size,int color,string text,int align=0,float alpha=1){
            s.Append("T ").Append(F(X(x))).Append(' ').Append(F(y)).Append(' ').Append(F(size)).Append(' ').Append(RGB(color)).Append(' ').Append(F(alpha)).Append(' ').Append(align).Append('|').Append(text.Replace('\n',' ')).Append('\n');
        }
        public void Q(int color,float alpha,params float[] xy){
            s.Append("Q ").Append(RGB(color)).Append(' ').Append(F(alpha)).Append(' ').Append(xy.Length/2);
            for(int i=0;i<xy.Length;i++)s.Append(' ').Append(F(i%2==0?X(xy[i]):xy[i]));
            s.Append('\n');
        }
    }
    // Display indices refer to RowsFor, so cursor values never double as item IDs.
    bool mmCard=true, protectCash;
    int lastOffer=-1;
    readonly List<int> offers=new List<int>(12);
    void RefreshOffers(int step){
        int[] keys=RowsFor(mode);
        offers.Clear();
        for(int i=0;i<keys.Length;i++){
            int k=keys[i];
            if(mmCard){
                if(k<0)continue;
                if(mode==0 && Spec(at,k))continue;
                if(mode==1 && (k==I_GOODS && goods==0 || k==I_DIRTY && BagNow()==0 ||
                    k<P.Length && own[P[k]]<=0))continue;
            }
            offers.Add(i);
        }
        if(offers.Count==0)offers.Add(keys.Length-1);
        int pick=offers.IndexOf(cursor);
        if(pick<0){pick=offers.FindIndex(i=>i>=cursor);if(pick<0)pick=offers.Count-1;}
        cursor=offers[(pick+offers.Count+step)%offers.Count];
        if(step!=0 || keys[cursor]!=I_DIRTY)protectCash=false;
    }
    int lastPrice=-1,lastMode=-1,lastAmount=-1,lastKind=-1;
    double bagUntil;
    int bagQuote,bagRate;
    static int BagValue(int amount,int rate){
        return amount<=0?0:Math.Max(1,(int)Math.Round((long)amount*rate/100.0));
    }
    int OfferPrice(int key){
        if(key<0)return 0;
        if(key==I_DIRTY)return PaysItem(at,key);
        if(key>=ValuableStock.First)return Quote(key-ValuableStock.First);
        if(key==I_GOODS)return PaysItem(at,key);
        return mode==0?Ask(at,P[key]):PaysItem(at,key);
    }
    void RememberOffer(int item){
        lastOffer=item;lastMode=mode;lastPrice=OfferPrice(item);
        lastAmount=item==I_DIRTY?BagNow():-1;
        lastKind=item==I_GOODS?stock.FirstHeld:-1;
        if(item!=I_DIRTY || lastAmount!=bagQuote || lastPrice!=bagRate || Now()>bagUntil)protectCash=false;
    }
    void ConfirmOffer(Ped me){
        int item=RowsFor(mode)[cursor];
        if(item==I_DIRTY)bagSeenAt=-99;
        int priceNow=OfferPrice(item);
        if(item!=lastOffer || mode!=lastMode || priceNow!=lastPrice ||
           (item==I_GOODS && lastKind!=stock.FirstHeld) ||
           (item==I_DIRTY && lastAmount!=BagNow())){
            protectCash=false;Note("Offer changed. Check the price.");return;
        }
        if(item==I_DIRTY && lastAmount>0){
            if(!protectCash || Now()>bagUntil || bagQuote!=lastAmount || bagRate!=lastPrice){
                protectCash=true;bagUntil=Now()+4;
                bagQuote=lastAmount;bagRate=lastPrice;
                Note("Confirm whole bag  "+Amount(bagQuote));return;
            }
            protectCash=false;
        }
        Trade(me);
        if(open && at!=null)RefreshOffers(0);
    }
    static int FirstRow(int total,int focus){return Math.Max(0,Math.Min(total-8,focus-3));}
    const int chalk=0xFAFAF9,inkBlack=0x111115,pinkTag=0xF772A1;
    static string Amount(int value){return "$"+value.ToString("N0",CultureInfo.InvariantCulture);}
    static string Initials(string name){
        int i=name.LastIndexOf(' ');
        return i>0 && i+1<name.Length?name.Substring(0,1)+name.Substring(i+1,1):name.Substring(0,Math.Min(1,name.Length));
    }
    static void Legend(Ink h,float x,float y,float size,string label,int edge=0,int colour=chalk){
        // Condensed atlas. Keep the outline in the same native draw batch as the face.
        float w=Math.Max(.82f,size*.086f);
        h.T(x-w,y,size,inkBlack,label,10+edge,.96f);
        h.T(x+w,y,size,inkBlack,label,10+edge,.96f);
        h.T(x,y-w,size,inkBlack,label,10+edge,.96f);
        h.T(x,y+w,size,inkBlack,label,10+edge,.96f);
        h.T(x,y,size,colour,label,10+edge);
    }
    static void Token(Ink h,float x,float y,float r,int tint,string letters){
        h.B(x-r-1,y-r-1,2*r+2,2*r+2,inkBlack,.99f,r+1);
        h.B(x-r,y-r,2*r,2*r,tint,1,r);
        if(letters.Length!=0)h.T(x,y,r*(letters.Length>1?.96f:1.16f),inkBlack,letters,11);
    }
    static void SelectKey(Ink h,float x,float y,bool pad){
        Token(h,x,y,9.6f,chalk,pad?"A":"");
        if(pad)return;
        // Return symbol.
        h.B(x+3.1f,y-4.1f,1.55f,6,inkBlack);
        h.B(x-3.3f,y+.5f,7.8f,1.5f,inkBlack);
        h.Q(inkBlack,1,x-5.6f,y+1.2f,x-1.3f,y-2.3f,x-1.3f,y+4.6f);
    }
    string OfferLine(int key,bool single){
        if(key<0)return "NOTHING TO SELL";
        bool buy=mode==0;
        int id=key-ValuableStock.First;
        string label;
        int n,price;
        if(key==I_DIRTY){
            int rate=PaysItem(at,key);
            return (protectCash?"CONFIRM BAG":"STASH BAG")+"  "+rate+"%  (+"+Amount(BagValue(BagNow(),rate))+")";
        }
        if(key<P.Length){
            string k=P[key];label=SN[key];n=own[k];
            price=buy?Ask(at,k):PaysItem(at,key);
        }else{
            label=id>=0?ValuableStock.Names[id]:goods>0?ValuableStock.Names[stock.FirstHeld]:"VALUABLE";
            n=id>=0?stock.Qty(id):goods;
            price=id>=0?Quote(id):PaysItem(at,I_GOODS);
        }
        return (single?(buy?"BUY ":"SELL "):"")+label+(n>1&&!buy?"  x"+n:"")+" ("+(buy?"-":"+")+Amount(price)+(n>1&&!buy?" EACH":"")+")";
    }
    int railTab=-1;
    bool keepRail;
    bool DrawCardMM(){
        if(!mmCard)return false;
        RefreshOffers(0);
        int[] keys=RowsFor(mode);
        int focus=offers.IndexOf(cursor),total=offers.Count,visible=Math.Min(6,total);
        int first=Math.Max(0,Math.Min(total-visible,focus-2));
        string name=DName(at),monogram=Initials(name);
        var b=new System.Text.StringBuilder(4096);
        var h=new Ink(b);
        const float rail=806,top=407.5f,pitch=26.67f;
        int current=keys[cursor];RememberOffer(current);
        bool buy=mode==0;
        // A shrinking list keeps the same focus position until the player changes tabs.
        if(railTab!=mode){keepRail=false;railTab=mode;}
        if(total>1)keepRail=true;
        if(total==1 && (!keepRail || current<0)){
            Legend(h,1221,636,12.1f,OfferLine(current,true),2);
            if(current>=0)SelectKey(h,1244,636,padSeen);
        }else{
            if(visible>1)h.B(rail-1.7f,top,3.4f,(visible-1)*pitch,inkBlack,.84f);
            if(visible>1)h.B(rail-.85f,top,1.7f,(visible-1)*pitch,chalk);
            for(int i=0;i<visible;i++){
                int row=i+first;
                bool on=row==focus;
                float y=top+i*pitch;
                if(on)SelectKey(h,rail,y,padSeen);else Token(h,rail,y,4.4f,chalk,"");
                Token(h,rail+32,y,on?9.6f:8,pinkTag,monogram);
                string s=OfferLine(keys[offers[row]],false);
                Legend(h,rail+(on?45:43),y,on?12.35f:10.65f,s);
            }
            if(total>visible)Legend(h,rail+1,top-25,9,(focus+1)+" / "+total,1);
        }
        bool preferred=current>=0 && !buy && Spec(at,current>=ValuableStock.First?I_GOODS:current);
        string detail=buy?"CARRYING  "+Held+" / "+Carry:preferred?"TOP RATE":"";
        if(detail!="" && (buy || Now()>=noteUntil))Legend(h,1254,602,9.8f,detail,2,preferred?0x9EF6C6:chalk);
        if(Now()<noteUntil){
            string msg=note.Length>54?note.Substring(0,51)+"...":note;
            Legend(h,1254,buy?574:602,msg.Length>39?9:10.4f,msg.ToUpperInvariant(),2,0xADEBCF);
        }
        h.B(1001,662,256,1,inkBlack,.7f);
        h.B(1001,661,256,1,chalk,.65f);
        Token(h,1011,689,9.5f,pinkTag,monogram);
        Legend(h,1025,689,10.6f,name);
        Legend(h,1187,689,10.6f,buy?"<  BUY  >":"<  SELL  >",2);
        Legend(h,1229,689,10.6f,"BACK",2);
        if(padSeen)Token(h,1244,689,9.5f,chalk,"B");
        else{
            h.B(1234,680,22,18,inkBlack,.95f,4);
            h.B(1235,681,20,16,chalk,1,3);
            h.T(1245,689,8,inkBlack,"BK",11);
        }
        try{MM_UI(15,b.ToString());AppDomain.CurrentDomain.SetData("VI.DealerPanel",Environment.TickCount);return true;}
        catch(Exception ex){mmCard=false;Log("card fallback "+ex.Message);return false;}
    }
    void DrawCard(Ped me)
    {
        if (DrawCardMM()) return;
        RememberOffer(RowsFor(mode)[cursor]);
        AppDomain.CurrentDomain.SetData("VI.DealerPanel",Environment.TickCount);
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        float W = 0.236f, x = 0.735f, y = 0.275f;     // (1210) under VI Rob's BAG / IDENTIFIED lines (0.20, 0.23)
        int[] rws = RowsFor(mode); int rows = Math.Min(8,rws.Length); int first=FirstRow(rws.Length,cursor);
        bool spec = Specialties && at.spot >= 0 && at.spot < DSPEC.Length; float sp = spec ? 0.026f : 0f;
        float rowH = 0.030f, head = 0.120f + sp, noteH = (Now() < noteUntil ? 0.040f : 0f);
        float H = head + rows * rowH + noteH + 0.022f;
        Rect(x, y, W, H, 12, 13, 16, 232);
        Rect(x + 0.002f, y + 0.002f, W - 0.004f, 0.0012f, 92, 98, 110, 120);
        Txt(DName(at), x + 0.014f, y + 0.012f, 0.36f, 255, 255, 255, 255, false);
        string where = NameOfSpot(at.spot);
        Txt(where, x + W - 0.014f, y + 0.016f, 0.26f, 170, 176, 186, 255, true);
        if (spec) Txt("PAYS TOP FOR " + SN[DSPEC[at.spot]], x + 0.014f, y + 0.046f, 0.24f, 236, 196, 92, 255, false);
        // BUY / SELL tabs
        float tw = 0.058f, ty = y + 0.044f + sp;
        Rect(x + 0.014f, ty, tw, 0.024f, mode == 0 ? 236 : 26, mode == 0 ? 236 : 28, mode == 0 ? 238 : 34, mode == 0 ? 245 : 210);
        TxtC("BUY", x + 0.014f + tw / 2f, ty + 0.004f, 0.30f, mode == 0 ? 14 : 226, mode == 0 ? 14 : 226, mode == 0 ? 16 : 230, 255);
        Rect(x + 0.014f + tw + 0.006f, ty, tw, 0.024f, mode == 1 ? 236 : 26, mode == 1 ? 236 : 28, mode == 1 ? 238 : 34, mode == 1 ? 245 : 210);
        TxtC("SELL", x + 0.014f + tw + 0.006f + tw / 2f, ty + 0.004f, 0.30f, mode == 1 ? 14 : 226, mode == 1 ? 14 : 226, mode == 1 ? 16 : 230, 255);
        Txt("$" + Player.Money, x + W - 0.014f, ty + 0.004f, 0.30f, 210, 230, 210, 255, true);
        // rows
        float ry = ty + 0.030f;
        for (int i = first; i < first+rows; i++)
        {
            bool on = i == cursor; int it = rws[i];
            int kind=it-ValuableStock.First;
            if(kind>=0)it=I_GOODS;
            Rect(x + 0.010f, ry, W - 0.020f, rowH - 0.004f, on ? 236 : 28, on ? 236 : 30, on ? 238 : 36, on ? 245 : 205);
            string lab = it < 0 ? "Close" : SN[it], right = ""; bool top = it >= 0 && Spec(at, it);
            if (it >= 0 && it < P.Length)
            {
                string p = P[it];
                if (mode == 0) right = top ? "he only buys it" : "$" + Ask(at, p) + "   have " + own[p];
                else right = "$" + PaysItem(at, it) + "   have " + own[p];
            }
            else if(kind>=0){lab=ValuableStock.Names[kind];right="x"+stock.Qty(kind)+"     $"+Quote(kind)+(stock.Qty(kind)>1?" ea":"");}
            else if (it == I_GOODS) right = goods==0?"NONE":"$" + PaysItem(at, it) + "   have " + goods;
            else if (it == I_DIRTY) { int bg = BagNow(); int rate=PaysItem(at,it);if(protectCash && on)lab="CONFIRM";
                right=bg>0?rate+"%   +"+Amount(BagValue(bg,rate)):"no bag"; }
            if(top && mode==1 && on)lab+="  TOP";
            Txt(lab, x + 0.020f, ry + 0.004f, 0.32f, on ? 14 : 238, on ? 14 : 238, on ? 16 : 240, 255, false);
            if (right.Length > 0) Txt(right, x + W - 0.020f, ry + 0.006f, 0.28f, on ? 60 : 176, on ? 60 : 182, on ? 66 : 192, 255, true);
            ry += rowH;
        }
        if (Now() < noteUntil) { Rect(x + 0.010f, ry + 0.002f, W - 0.020f, 0.032f, 52, 120, 214, 240); Txt(note, x + 0.018f, ry + 0.008f, 0.26f, 255, 255, 255, 255, false); }
        // the bag line and the keys
        Txt("CARRYING " + Held + " / " + Carry + (Specialties ? "   VALUABLES " + goods : ""), x + 0.014f, y + H - 0.016f, 0.24f, 150, 156, 166, 235, false);
        Txt(padSeen ? "A  B  LEFT / RIGHT" : "ENTER  BKSP  LEFT / RIGHT", x + W - 0.014f, y + H - 0.016f, 0.22f, 150, 156, 166, 235, true);
    }
    string NameOfSpot(int i)
    {
        switch (i)
        {
            case 0: return "EAST HOOK";            // (1210) the game's own district names (info.zon) at each spot
            case 1: return "HOVE BEACH";
            case 2: return "SOUTH SLOPES";
            case 3: return "STEINWAY";
            case 4: return "MEADOWS PARK";
            case 5: return "THE EXCHANGE";
            case 6: return "EAST HOLLAND";
            default: return "SOUTH BOHAN";
        }
    }

    // ------------------------------------------------------------------ test hook
    DateTime testStamp; int testDone;
    int testLook;
    void TestHook(Ped me)
    {
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(dir, "vidrugs_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            string[] all = File.ReadAllLines(p); testDone = 0;      // (1207f) the runner overwrites a one-line test file: a kept line cursor skipped every later command
            for (int li = testDone; li < all.Length; li++)
            {
                testDone = li + 1;
                string[] a = all[li].Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue;
                Log("test: " + all[li].Trim());
                if (a[0] == "near")
                {
                    int s = NearSpot(me); if (s >= 0) Log("test: nearest spot " + s + " at " + F(SPOTS[s]) + " (tp there with the runner)");
                }
                if (a[0] == "spot" && a.Length > 1) { int s = int.Parse(a[1]); if (s >= 0 && s < SPOTS.Length) Log("test: spot " + s + " at " + F(SPOTS[s]) + " (tp there with the runner)"); }      // (1207f) an in-script teleport left the camera on the pavement looking up his back - the runner's tp is used instead
                if (a[0] == "spawn") { int s = NearSpot(me); if (s >= 0) SpawnAt(me, s); }
                if (a[0] == "menu")
                {
                    int s = NearSpot(me); if (s >= 0) SpawnAt(me, s);
                    Dealer d = ClosestDealer(me, 40f);
                    if (d != null) { OpenMenu(d); Log("test: menu forced"); } else Log("test: no dealer to open");
                }
                // (1210) staging: put drugs in his pocket off camera (a shoot's "he bought it earlier")
                if (a[0] == "give" && a.Length > 2 && own.ContainsKey(a[1])) { own[a[1]] = Math.Max(0, own[a[1]] + int.Parse(a[2])); SaveState(); Log("test: give " + a[1] + " -> " + own[a[1]]); }
                if (a[0] == "mode" && a.Length > 1) { mode = a[1] == "sell" ? 1 : 0; Log("test: mode " + a[1]); }
                if (a[0] == "close") { if (open) Close(); else at = null; Log("test: closed"); }
                if (a[0] == "cursor" && a.Length > 1) { cursor = Math.Max(0, Math.Min(RowsFor(mode).Length - 1, int.Parse(a[1]))); Log("test: cursor " + cursor); }
                if ((a[0] == "buy" || a[0] == "sell") && a.Length > 1)
                {
                    if (at == null) { int s = NearSpot(me); if (s >= 0) SpawnAt(me, s); at = ClosestDealer(me, 60f); }
                    int n = a.Length > 2 ? int.Parse(a[2]) : 1;
                    if (at == null) { Log("test: no dealer"); }
                    else if (a[0] == "sell" && a[1] == "valuables") { for (int i = 0; i < n; i++) SellGoods(me); }
                    else if (a[0] == "sell" && a[1] == "dirty") SellDirty(me);
                    else if (a[0] == "buy") Buy(me, a[1], n); else Sell(me, a[1], n);
                }
                // (1210) the specialities: valuables in hand, who this is, what each place pays; switches in memory only
                if (a[0] == "loot") { int n = a.Length > 1 ? int.Parse(a[1]) : 1; for (int i = 0; i < n; i++) LootAdd("a test watch"); Log("test: valuables " + goods); }
                if (a[0] == "who")
                {
                    Dealer d = at ?? ClosestDealer(me, 60f);
                    if (d == null) Log("test: who - no dealer near");
                    else
                    {
                        string s = "";
                        for (int i = 0; i < SN.Length; i++) s += SNL[i] + " " + (i == I_DIRTY ? PaysItem(d, i) + "%" : "$" + PaysItem(d, i)) + (Spec(d, i) ? " TOP" : "") + " | ";
                        Log("test: who " + d.spot + " " + DName(d) + " at " + NameOfSpot(d.spot) + (Specialties ? " (pays top for " + SNL[DSPEC[d.spot]] + ", took " + soldN[d.spot] + ")" : "") + " - pays " + s + "the bag holds $" + BagNow());
                    }
                }
                if (a[0] == "specialties" && a.Length > 1) { Specialties = a[1] == "1"; Log("test: specialities " + Specialties + " (in memory)"); }
                if (a[0] == "blips")
                {
                    if (a.Length > 1) { BlipsOn = a[1] == "1"; blipAt = -99; BlipsTick(); }
                    string s = ""; for (int i = 0; i < blipH.Length; i++) s += i + ":" + blipH[i] + (blipH[i] > 0 ? (Function.Call<bool>("DOES_BLIP_EXIST", blipH[i]) ? "" : "(gone)") : "") + " ";
                    Log("test: blips " + BlipsOn + " - " + s);
                }
                if (a[0] == "price")
                {
                    string s = "";
                    foreach (string pr in P) s += pr + " " + price[pr] + (at != null ? " ask " + Ask(at, pr) + " pay " + Pays(at, pr) : "") + " | ";
                    Log("test: price " + s);
                }
                if (a[0] == "state")
                {
                    string s = "";
                    foreach (string pr in P) s += pr + " own " + own[pr] + " base " + price[pr] + " | ";
                    Log("test: state " + s + "money " + Player.Money + " carrying " + Held + "/" + Carry + " valuables " + goods + " dirty bag $" + BagNow() + " wanted " + Player.WantedLevel);
                }
                if (a[0] == "money" && a.Length > 1) { try { Player.Money = int.Parse(a[1]); Log("test: money " + Player.Money); } catch { } }
                if (a[0] == "dealers")
                {
                    foreach (Dealer d in dealers) Log("test: dealer " + d.spot + " " + DName(d) + " " + (d.ped != null && d.ped.Exists() ? "alive " + F(d.ped.Position) : "none") + " ask " + Ask(d, "weed") + " pay " + Pays(d, "weed"));
                }
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
}
