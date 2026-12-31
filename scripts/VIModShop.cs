// VI Mod Shop for GTA IV (ScriptHookDotNet). Each model signature selects its own measured profile.
// Test hook: <game>\vimodshop_test.txt - car MODEL [dist] | attach MODEL bone x y z [rx ry rz] | marks MODEL b0 b1 ... |
//   door N open|shut | look dx dy dz [fov] [tx ty tz] (car space) | look off | clear | spawn MODEL
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using GTA;
using GTA.Native;

public class VIModShop : Script
{
    string dir, log, testFile;
    bool Enabled = true;
    bool testSpawn; Vehicle car; readonly List<int> objs = new List<int>(); int cam;
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_CarHide(int handle, int bone);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_CarInfo(int handle, StringBuilder o, int cap);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern uint MM_CarSig(int handle);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_CarBone(int handle, int bone, int on);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_PartPaint(int id, float r, float g, float b);
    static int H(Vehicle v) { return ((GTA.@base.iHandleObject)v).Handle; }
    double pushUntil; float pushSpeed;
    // the body parts (modshop\partbuild.py -> scripts\VIModShop.parts): one row per part; its id = its row number (the plugin finds
    // the part's drawable by that id, to give it the car's colour)
    class PartRow {
        // Retail CE and FusionFix use the same 58 Sultan mounts, but order seven differently.
        // Work on a copy so following a retail car never changes FusionFix's part records.
        public PartRow ForSkeleton(uint signature) {
            if(car!="sultan" || signature!=0xC40E623Cu || boneIdx<25 || boneIdx>31)return this;
            int resolved;
            switch(boneIdx) {
                case 25: resolved=bone=="brakelight_r"?30:-1;break;
                case 26: resolved=bone=="brakelight_l"?31:-1;break;
                case 27: resolved=bone=="windscreen"?25:-1;break;
                case 28: resolved=bone=="windscreen_r"?26:-1;break;
                case 29: resolved=bone=="bumper_f"?27:-1;break;
                case 30: resolved=bone=="extra_6"?28:-1;break;
                default: resolved=bone=="bumper_r"?29:-1;break;
            }
            if(resolved<0)return null;
            PartRow fit=(PartRow)MemberwiseClone();
            fit.boneIdx=resolved;
            return fit;
        }
        public string car, slot, key, model, label, bone; public int boneIdx, id; public bool paint; public float x,y,z; public bool hinge; public float hx,hy; public bool panel; public float px,py,pz,floor,endY; }
    readonly Dictionary<string,PartRow> serviceLids=new Dictionary<string,PartRow>();
    List<PartRow> parts; List<float[]> carCols; string carModel = "";
    readonly Dictionary<int, PartRow> fitted = new Dictionary<int, PartRow>(); float[] paintOverride; double paintNext;
    // Only the individually fitted 1.4 models are enabled outside the original slot list.
    // Check both mirror halves independently, without enabling legacy workshop variants.
    static readonly HashSet<string> ApprovedBodyParts = new HashSet<string>(StringComparer.Ordinal) {
        "comet/fenders/arch1/vx_comet_arc",
        "comet/front bumper/bmpf1/vims_comet_bf1",
        "comet/front bumper/bmpf2/vims_comet_bf2",
        "comet/mirrors/mirror1/vims_comet_m1l",
        "comet/mirrors/mirror1/vims_comet_m1r",
        "comet/mirrors/mirror2/vims_comet_m2l",
        "comet/mirrors/mirror2/vims_comet_m2r",
        "comet/rear bumper/bmpr1/vims_comet_br1",
        "comet/rear bumper/bmpr2/vx_comet_bmpr2",
        "comet/skirts/skirt1/vims_comet_sk1",
        "comet/skirts/skirt2/vi_comet_sk2",
        "comet/spoiler/wing5/vw_comet_duck",
        "comet/spoiler/wing6/vw_comet_twin",
        "sultan/fenders/arch1/vx_sultan_arc",
        "sultan/front bumper/bmpf1/vims_sultan_bf1",
        "sultan/front bumper/bmpf2/vx_sultan_bmpf2",
        "sultan/mirrors/mirror1/vims_sultan_m1l",
        "sultan/mirrors/mirror1/vims_sultan_m1r",
        "sultan/mirrors/mirror2/vims_sultan_m2l",
        "sultan/mirrors/mirror2/vims_sultan_m2r",
        "sultan/rear bumper/bmpr1/vims_sultan_br1",
        "sultan/rear bumper/bmpr2/vims_sultan_br2",
        "sultan/skirts/skirt1/vims_sultan_sk1",
        "sultan/skirts/skirt2/vims_sultan_sk2",
        "sultan/spoiler/wing2/vims_sultan_wg2",
        "sultan/spoiler/wing7/va_sultan_w7",
        "sultanrs/fenders/arch1/vx_sultanrs_arc",
        "sultanrs/front bumper/bmpf1/vims_sultanrs_bf1",
        "sultanrs/front bumper/bmpf2/vx_sultanrs_bmpf2",
        "sultanrs/mirrors/mirror1/vims_sultanrs_m1l",
        "sultanrs/mirrors/mirror1/vims_sultanrs_m1r",
        "sultanrs/mirrors/mirror2/vims_sultanrs_m2l",
        "sultanrs/mirrors/mirror2/vims_sultanrs_m2r",
        "sultanrs/rear bumper/bmpr1/vims_sultanrs_br1",
        "sultanrs/rear bumper/bmpr2/vims_sultanrs_br2",
        "sultanrs/skirts/skirt1/vims_sultanrs_sk1",
        "sultanrs/skirts/skirt2/vims_sultanrs_sk2",
    };
    void PartsLoad()
    {
        if (parts != null) return; parts = new List<PartRow>();
        try
        {
            int id = 0;
            foreach (string ln in File.ReadAllLines(Path.Combine(dir, "scripts\\VIModShop.parts")))
            {
                if (ln.Length == 0 || ln[0] == '#') continue; string[] c = ln.Split('\t'); if (c.Length < 8) continue; id++;
                if(c[1]!="hood" && c[1]!="cabin" && c[1]!="graphics" && c[1]!="tint" && !ApprovedBodyParts.Contains(c[0]+"/"+c[1]+"/"+c[2]+"/"+c[3]))continue;
                PartRow r = new PartRow(); r.car = c[0]; r.slot = c[1]; r.key = c[2]; r.model = c[3]; r.label = c[4]; int.TryParse(c[5], out r.boneIdx); r.bone = c[6]; r.paint = c[7] == "1"; r.id = id;
                int tex; if (c.Length > 8 && int.TryParse(c[8],out tex) && tex>0) r.id=tex;
                if (c.Length>=12) { r.x=Fv(c[9]); r.y=Fv(c[10]); r.z=Fv(c[11]); }
                if(c.Length>=14 && (r.slot=="graphics" || r.slot=="fenders") && r.bone.StartsWith("door_")) {
                    r.hx=Fv(c[12]);r.hy=Fv(c[13]);
                    r.hinge=Math.Abs(r.hx)<2f && Math.Abs(r.hy)<3f;
                }
                if(c.Length==17) {
                    r.px=Fv(c[12]);r.py=Fv(c[13]);r.pz=Fv(c[14]);r.floor=Fv(c[15]);r.endY=Fv(c[16]);
                    r.panel=r.boneIdx>0 && (r.bone=="bumper_f" || r.bone=="bumper_r" || r.bone=="bonnet") && Math.Abs(r.py)<5f;
                }
                if(r.key=="factoryPanel"){serviceLids[r.car]=r;continue;}
                parts.Add(r);
            }
            // Optional hood inserts still use their original name for
            // ExtraOn. Rebase their origins to the chosen bonnet for motion,
            // tilt and release, so inserts never travel as a second panel.
            Dictionary<string,PartRow> lids=new Dictionary<string,PartRow>();
            foreach(PartRow row in parts)if(row.panel && row.bone=="bonnet" && row.slot=="hood")
                lids[row.car+"/"+row.key]=row;
            foreach(PartRow row in parts) {
                if(row.slot!="hood" || !row.bone.StartsWith("extra_") || Math.Abs(row.endY)<.2f)continue;
                PartRow lid;
                if(!lids.TryGetValue(row.car+"/"+row.key,out lid))continue;
                row.x+=row.px-lid.px;row.y+=row.py-lid.py;row.z+=row.pz-lid.pz;
                row.px=lid.px;row.py=lid.py;row.pz=lid.pz;
                row.boneIdx=lid.boneIdx;row.panel=true;
            }
        }
        catch (Exception ex) { Log("parts: " + ex.Message); }
        Log("parts: " + parts.Count + " in the list");
        try      // (1.2b) VIModShop.spx (spoiler_extras.py): stock spoilers on a car extra - off while one of our wings is on
        {
            string sp = Path.Combine(dir, "scripts\\VIModShop.spx");
            if (File.Exists(sp)) foreach (string ln in File.ReadAllLines(sp))
            {
                if (ln.Length == 0 || ln[0] == '#') continue; string[] c = ln.Split('	'); if (c.Length < 2) continue;
                List<int> l = new List<int>(); foreach (string e in c[1].Split(',')) { int n; if (int.TryParse(e.Trim(), out n)) l.Add(n); }
                if (l.Count > 0) spoilerExtras[c[0]] = l;
            }
        }
        catch (Exception ex) { Log("spx: " + ex.Message); }
    }
    readonly Dictionary<string, List<int>> spoilerExtras = new Dictionary<string, List<int>>();
    // our wing on: the car's own spoiler extra off (remembered, put back when the wing comes off)
    void StockSpoiler(Fit f, bool wingOn)
    {
        List<int> ex; if (!spoilerExtras.TryGetValue(f.car, out ex)) return;
        if (wingOn)
        {
            foreach (int n in ex)
            {
                bool on = true; try { on = Function.Call<bool>("IS_VEHICLE_EXTRA_TURNED_ON", f.v, n); } catch { }
                if (!on || f.extraOff.Contains(n)) continue;
                try { Function.Call("TURN_OFF_VEHICLE_EXTRA", f.v, n, true); f.extraOff.Add(n); Log("stock spoiler extra " + n + " off (" + f.car + ")"); } catch (Exception e) { Log("spx off: " + e.Message); }
            }
        }
        else
        {
            foreach (int n in f.extraOff) { try { Function.Call("TURN_OFF_VEHICLE_EXTRA", f.v, n, false); Log("stock spoiler extra " + n + " back on (" + f.car + ")"); } catch { } }
            f.extraOff.Clear();
        }
    }
    // VIModShop.wheels (wheelbuild.py): each kit car's wheel bones lf rf lr rr and its wheel size classes
    class WheelRow { public int[] bones = new int[4]; public int[] hubs = new int[] { -1, -1, -1, -1 }; public float outer, width, rim, x, y, z, rx, ry, rz; public bool measured; }      // hubs: hub_lf/rf/lr/rr (the car's own hub nut and brake caliper; -1 = none)
    Dictionary<string, WheelRow> wheelRows;
    void WheelsLoad()
    {
        if (wheelRows != null) return; wheelRows = new Dictionary<string, WheelRow>();
        try
        {
            foreach (string ln in File.ReadAllLines(Path.Combine(dir, "scripts\\VIModShop.wheels")))
            {
                if (ln.Length == 0 || ln[0] == '#') continue; string[] c = ln.Split('\t'); if (c.Length < 5) continue;
                WheelRow w = new WheelRow(); string[] b = c[1].Split(' '); if (b.Length < 4) continue;
                for (int i = 0; i < 4; i++) int.TryParse(b[i], out w.bones[i]);
                for (int i = 0; i < 4 && 4 + i < b.Length; i++) int.TryParse(b[4 + i], out w.hubs[i]);
                w.outer = Fv(c[2]); w.width = Fv(c[3]); w.rim = Fv(c[4]); if (c.Length >= 10) w.measured = Fl(c[7], out w.x) && Fl(c[8], out w.y) && Fl(c[9], out w.z);
                if(c.Length>=13){w.rx=Fv(c[10]);w.ry=Fv(c[11]);w.rz=Fv(c[12]);}else{w.rx=w.x;w.ry=-w.y;w.rz=w.z;}
                if (w.bones[0] > 0 && w.bones[1] > 0 && w.bones[2] > 0 && w.bones[3] > 0 && w.outer > w.rim && w.width > 0) wheelRows[c[0]] = w;
            }
        }
        catch (Exception ex) { Log("wheels: " + ex.Message); }
        Log("wheels: " + wheelRows.Count + " cars in the list");
    }
    static float Fv(string t) { float v; float.TryParse(t, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out v); return v; }
    static string Cm(float v) { return ((int)Math.Round(v * 100f)).ToString(); }
    // carcols.dat's colour table (the game's own: update\common\data first, as the game reads it)
    void ColsLoad()
    {
        if (carCols != null) return; carCols = new List<float[]>();
        foreach (string rel in new string[] { "update\\common\\data\\carcols.dat", "common\\data\\carcols.dat" })
        {
            string p = Path.Combine(dir, rel); if (!File.Exists(p)) continue;
            try
            {
                bool inCol = false;
                foreach (string raw in File.ReadAllLines(p))
                {
                    string ln = raw.Trim(); if (ln.Length == 0 || ln[0] == '#') continue;
                    if (ln == "col") { inCol = true; continue; }
                    if (ln == "end" && inCol) break;
                    if (!inCol) continue;
                    string[] f = ln.Split(new char[] { ',', ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries); int r, g, b;
                    if (f.Length >= 3 && int.TryParse(f[0], out r) && int.TryParse(f[1], out g) && int.TryParse(f[2], out b)) carCols.Add(new float[] { r / 255f, g / 255f, b / 255f });
                }
            }
            catch (Exception ex) { Log("carcols: " + ex.Message); }
            if (carCols.Count > 0) { Log("carcols: " + carCols.Count + " colours from " + rel); break; }
        }
    }
    float[] CarRgb(Vehicle v)
    {
        ColsLoad(); int c1 = 0;
        try { GTA.Native.Pointer p1 = typeof(int), p2 = typeof(int); Function.Call("GET_CAR_COLOURS", v, p1, p2); c1 = p1; } catch { }
        return c1 >= 0 && c1 < carCols.Count ? carCols[c1] : new float[] { 0.5f, 0.5f, 0.5f };
    }
    // every paint part on the test car gets the car's colour (or the override): written once a second, quietly
    void PaintParts(bool loud)
    {
        if (fitted.Count == 0) return;
        float[] c = paintOverride ?? (car != null && car.Exists() ? CarRgb(car) : null); if (c == null) return;
        foreach (KeyValuePair<int, PartRow> kv in fitted)
        {
            if (!kv.Value.paint) continue;
            int n = -2; try { n = MM_PartPaint(kv.Value.id, c[0], c[1], c[2]); } catch (Exception ex) { if (loud) Log("paint: " + ex.Message); }
            if (loud) Log("paint " + kv.Value.model + " (id " + kv.Value.id + ") " + N(c[0]) + " " + N(c[1]) + " " + N(c[2]) + ": " + n);
        }
    }
    public VIModShop()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory;
        log = Path.Combine(dir, "scripts\\VIModShop.log"); testFile = Path.Combine(dir, "vimodshop_test.txt");
        try { File.Delete(log); } catch { }
        Log("start (fitted catalogue)");
        try { foreach (string ln in File.ReadAllLines(Path.Combine(dir, "scripts\\VIModShop.ini"))) { string[] kv = ln.Split('='); if (kv.Length == 2 && kv[0].Trim().ToLowerInvariant() == "enabled") Enabled = kv[1].Split(';')[0].Trim() == "1"; } } catch { }
        // Share the same hash + geometry check with the older service counter.
        Pub("VI.ModShop.Original",new Func<Vehicle,bool>(delegate(Vehicle v) { return VanillaOf(v)!=null; }));
        Pub("VI.ModShop.StockId",new Func<Vehicle,string>(delegate(Vehicle v){
            try{Film item=Variant(v.Model.Hash);return item==null?"":item.stock;}catch{return "";}
        }));
        Pub("VI.ModShop.FilmLightFit",new Func<int,float[]>(FilmLightFit));
        Pub("VI.ModShop.FilmPreview",new Func<Vehicle,int,bool>(NeutralPreview));
        PtexLoad();
        Interval = 100; Tick += OnTick;
    }
    // (S11) scripts\VIModShop.ptex (modshop\parttex.py): the paint textures in their dictionary's order - VIMinimap.asi finds each
    // painted part's texture by it (GTA IV keeps no texture names in memory)
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_PartTexOrder(int[] ids, uint[] hashes, int n);
    void PtexLoad()
    {
        try
        {
            List<int> ids = new List<int>(); List<uint> hs = new List<uint>();
            foreach (string ln in File.ReadAllLines(Path.Combine(dir, "scripts\\VIModShop.ptex"))) { string t = ln.Trim(); if (t.Length == 0 || t[0] == '#') continue; string[] c = t.Split('	'); int v; uint h; if (c.Length == 2 && int.TryParse(c[0], out v) && uint.TryParse(c[1], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out h)) { ids.Add(v); hs.Add(h); } }
            Log("paint textures: " + ids.Count + " in order, the plugin took " + MM_PartTexOrder(ids.ToArray(), hs.ToArray(), ids.Count));
        }
        catch (Exception ex) { Log("paint textures: " + ex.Message); }
    }
    // (S14) a part on an extra's bone (extra_N: the Sultan's bonnet scoop / insert) goes on only if the car has that extra on
    static bool ExtraOn(Vehicle v, string bone)
    {
        if (bone == null || !bone.StartsWith("extra_")) return true; int n; if (!int.TryParse(bone.Substring(6), out n)) return true;
        try { return Function.Call<bool>("IS_VEHICLE_EXTRA_TURNED_ON", v, n); } catch { return true; }
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }
    static string N(float v) { return v.ToString("0.###", CultureInfo.InvariantCulture); }
    static bool Fl(string s, out float f) { return float.TryParse(s, NumberStyles.Float, CultureInfo.InvariantCulture, out f); }
    static float F(string[] a, int i, float d) { float f; return a.Length > i && Fl(a[i], out f) ? f : d; }
    int Hash(string m) { try { return Function.Call<int>("GET_HASH_KEY", m); } catch { return 0; } }
    bool Load(int h)
    {
        try { Function.Call("REQUEST_MODEL", h); for (int t = 0; t < 60 && !Function.Call<bool>("HAS_MODEL_LOADED", h); t++) Wait(50); return Function.Call<bool>("HAS_MODEL_LOADED", h); } catch { return false; }
    }
    int MakeObj(string model, Vector3 at)
    {
        int h = Hash(model); bool inImg = false; try { inImg = Function.Call<bool>("IS_MODEL_IN_CDIMAGE", h); } catch { }
        if (!Load(h)) { Log("model " + model + " (" + h.ToString("X8") + ") did not load - in an archive: " + inImg); return 0; }
        GTA.Native.Pointer o = typeof(int); Function.Call("CREATE_OBJECT_NO_OFFSET", h, at.X, at.Y, at.Z, o, true); int obj = o;
        Log("object " + model + (obj != 0 ? " made" : " NOT made") + " (in an archive: " + inImg + ")");
        if (obj != 0) objs.Add(obj);
        return obj;
    }
    void OnTick(object sender, EventArgs e)
    {
        if (!Enabled) return;
        bool active=false;
        foreach(Fit q in fits)if(q.objs.Count!=0){active=true;break;}
        int next=(active || hubMode!=null || camFollow!=null)?0:100;
        if(Interval!=next)Interval=next;
        // No workshop QA command reader in the release build.
        float step=0f;
        if(active)try{step=FrameSeconds();}catch{}
        try{StepSkins(step);}catch(Exception er){Log("skin motion error "+er.Message);}
        foreach(Fit currentFit in fits)try {Align(currentFit,step);}catch(Exception syncError){Log("motion error "+syncError.Message);}
        try { ShopTick(); } catch (Exception ex) { Log("shop: " + ex.Message); }
        if (!qaMotion && pushUntil > 0 && car != null && car.Exists()) { if (Environment.TickCount < pushUntil) { try { Function.Call("SET_CAR_FORWARD_SPEED", car, pushSpeed); } catch { } } else pushUntil = 0; }
        if (cam != 0 && camFollow != null && car != null && car.Exists()) { try { CamPlace(camFollow); } catch { } }
        HubTick();
        if (fitted.Count > 0 && Environment.TickCount > paintNext) { paintNext = Environment.TickCount + 1000.0; try { PaintParts(false); } catch { } }
    }
    bool qaMotion; int frameTrace; Vehicle testBlock; float testSteer;
    int qaDriver;
    void TestPilotClear() {
        if(qaDriver==0)return;
        int guest=qaDriver;qaDriver=0;
        if(car!=null && car.Exists() && testSpawn && Function.Call<bool>("DOES_CHAR_EXIST",guest) &&
            Function.Call<bool>("IS_CHAR_IN_CAR",guest,car)) {
            GTA.Native.Pointer handle=typeof(int);handle.Value=guest;
            Function.Call("DELETE_CHAR",handle);
        }
    }
    void TestPilot(bool stationary=false) {
        if(!testSpawn || car==null || !car.Exists() || qaDriver!=0)return;
        if(!Function.Call<bool>("IS_CAR_PASSENGER_SEAT_FREE",car,0))return;
        GTA.Native.Pointer seat=typeof(int);
        Function.Call("GET_DRIVER_OF_CAR",car,seat);
        if((int)seat>0)return;
        GTA.Native.Pointer guest=typeof(int);
        Function.Call("CREATE_RANDOM_CHAR_AS_DRIVER",car,guest);
        qaDriver=(int)guest;
        if(qaDriver<=0){qaDriver=0;Log("driver unavailable");return;}
        if(stationary){Log("hubqa idle pilot ready");return;}
        qaMotion=true;frameTrace=0;
        Vector3 target=car.GetOffsetPosition(new Vector3(14f,14f,0f));
        Function.Call("TASK_CAR_DRIVE_TO_COORD",qaDriver,car,target.X,target.Y,target.Z,6.5f,0,0,0,1.4f,-1);
        Log("test drive aiming "+N(target.X)+" "+N(target.Y));
    }
    // Explicit QA-only fitted-tyre measurements. Neutral state is dormant.
    string hubMode;
    int hubStart, hubDuration, hubLast, hubCar;
    bool hubPilot;
    Vector3 hubStartPos;
    int[] hubObjects;
    float[] hubReference;
    static readonly string[] hubNames={"lf","rf","lr","rr"};

    int[] HubTyres() {
        Fit f=FitOf(car);
        List<int> objects;
        WheelRow row;
        if(f==null || wheelRows==null || !wheelRows.TryGetValue(f.car,out row) ||
           !f.objs.TryGetValue("wheels",out objects))return null;
        int[] ids=new int[4];
        foreach(int obj in objects) {
            Pending pending;
            if(!mounted.TryGetValue(obj,out pending) || pending.model==null ||
               !pending.model.StartsWith("vims_ty_",StringComparison.Ordinal))continue;
            int k=Array.IndexOf(row.bones,pending.bone);
            if(k<0 || ids[k]!=0 || !Alive(obj))return null;
            ids[k]=obj;
        }
        return Array.IndexOf(ids,0)<0 ? ids : null;
    }
    bool HubMatch(int[] current) {
        if(current==null || hubObjects==null || hubCar!=H(car))return false;
        for(int k=0;k<4;k++)if(current[k]!=hubObjects[k])return false;
        return true;
    }
    Vector3 HubPoint(int obj,float x) {
        GTA.Native.Pointer px=typeof(float),py=typeof(float),pz=typeof(float);
        Function.Call("GET_OFFSET_FROM_OBJECT_IN_WORLD_COORDS",obj,x,0f,0f,px,py,pz);
        return new Vector3((float)px,(float)py,(float)pz);
    }
    static float HubAngle(Vector3 axle,Vector3 right,Vector3 forward) {
        float x=Vector3.Dot(axle,right),y=Vector3.Dot(axle,forward);
        // A rotating tyre keeps its local X axis. Reverse the opposite side.
        if(x<0f){x=-x;y=-y;}
        if(x*x+y*y<.001f)throw new Exception("invalid tyre axle");
        return (float)(Math.Atan2(y,x)*180.0/Math.PI);
    }
    static float HubLength(Vector3 v) {return (float)Math.Sqrt(Vector3.Dot(v,v));}
    // Explicit short runway trials. No task is ever assigned to the player.
    Vector3 turnLastPos;
    int turnLastMs;
    string turnSide;
    int turnPilot,turnSent,turnScan,turnCommands,turnGood,turnSamples;
    float turnRight,turnAhead,turnLimit,turnBest,turnPartner,turnSpeed;
    Vector3 turnGoal;
    static readonly Vector3 turnOrigin=new Vector3(2453f,40f,5.38f);
    bool TurnVehicle() {
        return testSpawn && car!=null && car.Exists() && H(car)==hubCar && GarageId(car)<=0;
    }
    int TurnDriver() {
        GTA.Native.Pointer handle=typeof(int);
        Function.Call("GET_DRIVER_OF_CAR",car,handle);
        return (int)handle;
    }
    bool TurnOwnsPilot() {
        return turnPilot>0 && qaDriver==turnPilot && TurnVehicle() &&
            TurnDriver()==turnPilot && Function.Call<bool>("IS_CHAR_IN_CAR",turnPilot,car) &&
            ((GTA.@base.iHandleObject)Player.Character).Handle!=turnPilot;
    }
    bool TurnGround(Vector3 p) {
        GTA.Native.Pointer h=typeof(float);
        Function.Call("GET_GROUND_Z_FOR_3D_COORD",p.X,p.Y,9f,h);
        float ground=(float)h;
        return ground>3f && ground<7.5f && Math.Abs(p.Z-ground)<1.5f;
    }
    static bool TurnZone(Vector3 p,float distance) {
        Vector3 d=p-turnOrigin;
        return Math.Abs(d.Z)<1.5f && d.X*d.X+d.Y*d.Y<distance*distance;
    }
    string TurnGuard(bool start) {
        if(!testSpawn || car==null || !car.Exists() || GarageId(car)>0 ||
           (!start && H(car)!=hubCar))return "spawn";
        if(pushUntil!=0 || (start && (qaDriver!=0 || hubMode!=null)))return "busy";
        // Set IV6_QA_LOCK to the guard's lock file only for scripted vehicle tests.
        string guard = System.Environment.GetEnvironmentVariable("IV6_QA_LOCK");
        if(String.IsNullOrEmpty(guard) || !Path.IsPathRooted(guard) || !File.Exists(guard) ||
           !File.ReadAllText(guard).StartsWith("freebuff ",StringComparison.Ordinal))
            return "launcher";
        Vector3 p=car.Position;
        if(!TurnZone(p,start?2.5f:12f))return "runway";
        float hd=(float)Math.Abs(Math.IEEERemainder(car.Heading-319.5f,360.0));
        if(start && !(hd<6f))return "heading";
        if(!TurnGround(p))return "surface";
        if(start && !(HubLength(WorldVelocity(car))<.12f))return "moving";
        if(turnPilot==0 ? TurnDriver()>0 : !TurnOwnsPilot())return "driver";
        if(!(HubLength(Player.Character.Position-p)>16f))return "player";
        Vehicle[] vehicles=World.GetVehicles(p,14f);
        Ped[] people=World.GetPeds(p,14f);
        if(vehicles==null || people==null)return "scan";
        foreach(Vehicle v in vehicles)if(v!=null && v.Exists() && H(v)!=H(car))return "traffic";
        foreach(Ped v in people)if(v!=null && v.Exists() &&
            ((GTA.@base.iHandleObject)v).Handle!=turnPilot)return "pedestrian";
        return null;
    }
    void TurnEnd(string why) {
        if(turnSide==null)return;
        string side=turnSide;
        turnSide=null;
        try {
            if(TurnOwnsPilot()) {
                if(!Function.Call<bool>("IS_CHAR_IN_CAR",Player.Character,car))
                    Function.Call("SET_CAR_FORWARD_SPEED",car,0f);
            }
        }catch(Exception e){Log("turnqa stop "+e.Message);}
        try {
            if(turnPilot>0 && qaDriver==turnPilot) {
                if(((GTA.@base.iHandleObject)Player.Character).Handle!=turnPilot)TestPilotClear();
                else qaDriver=0;
            }
        }catch(Exception e){Log("turnqa cleanup "+e.Message);}
        turnPilot=0;
        hubMode=null;
        Log("turnqa end side="+side+" reason="+why+" commands="+turnCommands+" samples="+turnSamples+
            " best_deg="+N(turnBest)+" pair_deg="+N(turnPartner)+" mps="+N(turnSpeed)+" directed="+turnGood);
    }
    void TurnBegin(string[] a) {
        if(a.Length==2 && a[1]=="off"){TurnEnd("off");return;}
        if(a.Length<2 || a.Length>5 || (a[1]!="left" && a[1]!="right")){
            Log("turnqa reject syntax");return;
        }
        try {
            string reason=TurnGuard(true);
            if(reason!=null){Log("turnqa reject "+reason);return;}
            float lateral=16f,ahead=9f,duration=4.5f;
            if((a.Length>2 && !float.TryParse(a[2],NumberStyles.Float,CultureInfo.InvariantCulture,out lateral)) ||
               (a.Length>3 && !float.TryParse(a[3],NumberStyles.Float,CultureInfo.InvariantCulture,out ahead)) ||
               (a.Length>4 && !float.TryParse(a[4],NumberStyles.Float,CultureInfo.InvariantCulture,out duration))) {
                Log("turnqa reject values");return;
            }
            if(!(lateral>=10f && lateral<=19f && ahead>=6f && ahead<=16f && duration>=2f && duration<=6f)){
                Log("turnqa reject limits");return;
            }
            turnRight=a[1]=="left"?-lateral:lateral;
            turnAhead=ahead;turnLimit=duration*1000f;
            HubBegin(new string[]{"hubqa","watch","9"});
            if(hubMode!="watch")return;
            hubReference=null;
            turnSide=a[1];turnScan=-500;
            turnLastPos=car.Position;turnLastMs=0;
            turnPilot=turnCommands=turnGood=turnSamples=turnSent=0;
            turnBest=turnPartner=turnSpeed=0f;
            Log("turnqa begin side="+turnSide+" right_m="+N(turnRight)+" ahead_m="+N(turnAhead)+" ms="+N(turnLimit));
        } catch(Exception ex){TurnEnd("error");Log("turnqa reject "+ex.Message);}
    }
    void TurnAim(int elapsed) {
        Vector3 goal=car.GetOffsetPosition(new Vector3(turnRight,turnAhead,0f));
        if(!TurnZone(goal,32f) || !TurnGround(goal)){TurnEnd("goal_surface");return;}
        if(turnPilot==0) {
            if(TurnDriver()>0 || qaDriver!=0){TurnEnd("busy");return;}
            TestPilot(true);
            turnPilot=qaDriver;
        }
        if(!TurnOwnsPilot()){TurnEnd("pilot");return;}
        turnGoal=goal;
        Function.Call("TASK_CAR_DRIVE_TO_COORD",turnPilot,car,goal.X,goal.Y,goal.Z,2.1f,0,0,0,1.4f,-1);
        turnSent=elapsed;
        turnCommands++;
        Log("turnqa target side="+turnSide+" ms="+elapsed+" xyz="+N(goal.X)+","+N(goal.Y)+","+N(goal.Z));
    }
    void TurnSample(int elapsed,float drift,float[] z,float[] yaw,StringBuilder sb) {
        if(turnSide==null)return;
        if(elapsed<0 || elapsed>=turnLimit){TurnEnd("duration");return;}
        if(elapsed-turnScan>=190) {
            string why=TurnGuard(false);
            if(why!=null){TurnEnd(why);return;}
            turnScan=elapsed;
        }
        float nativeSpeed=HubLength(WorldVelocity(car));
        Vector3 here=car.Position;
        Vector3 travel=here-turnLastPos;
        int span=elapsed-turnLastMs;
        turnLastPos=here;turnLastMs=elapsed;
        // CE sometimes returns an all-zero native speed vector on an AI-driven
        // test vehicle. Keep the native signal separate from measured XY travel.
        bool fresh=span>=40 && span<=300;
        float measured=fresh?(float)Math.Sqrt(travel.X*travel.X+travel.Y*travel.Y)*1000f/span:0f;
        Vector3 ahead=car.GetOffsetPosition(new Vector3(0f,1f,0f))-here;
        float forward=fresh?(travel.X*ahead.X+travel.Y*ahead.Y)*1000f/span:0f;
        float speed=fresh?measured:nativeSpeed;
        if(!(nativeSpeed<5.5f && speed<5.5f && drift<10500f)){TurnEnd("motion");return;}
        float rear=(yaw[2]+yaw[3])*.5f;
        float lf=yaw[0]-rear,rf=yaw[1]-rear;
        if(turnPilot==0) {
            if(elapsed<700)return;
            if(!(Math.Abs(lf)<3f && Math.Abs(rf)<3f && drift<45f && speed<.12f)){
                if(elapsed>=1300)TurnEnd("baseline");
                return;
            }
            hubReference=(float[])z.Clone();
            Log("turnqa reference ms="+elapsed+" drift_mm="+N(drift));
            TurnAim(elapsed);
            return;
        }
        if(!TurnOwnsPilot()){TurnEnd("lost");return;}
        float inner=turnSide=="left"?lf:-rf;
        float outer=turnSide=="left"?rf:-lf;
        turnSamples++;
        sb.Append(" turn_clock="+DateTime.Now.ToString("HH:mm:ss.fff",CultureInfo.InvariantCulture)+" side="+turnSide+" speed_mps="+N(speed)+
            " source="+(fresh?"xy":"native")+" dt_ms="+span+" native_mps="+N(nativeSpeed)+
            " forward_mps="+N(forward)+" inner_deg="+N(inner)+" outer_deg="+N(outer)+
            " cmd="+turnCommands+" heading="+N(car.Heading)+" goal_m="+N(HubLength(turnGoal-car.Position)));
        if(fresh && forward>.1f && speed>.1f && drift>25f && Math.Abs(rear)<4f && inner>15f && outer>10f) {
            turnGood++;
            if(inner>turnBest){turnBest=inner;turnPartner=outer;turnSpeed=speed;}
        }
        if(elapsed-turnSent>=1050 && turnCommands<3 && elapsed+800<turnLimit && inner<36f)
            TurnAim(elapsed);
    }
    void HubEnd(bool forget) {
        TurnEnd("reset");
        bool cleanup=hubPilot;
        hubPilot=false;hubMode=null;
        if(cleanup) {
            try {
                if(testSpawn && car!=null && car.Exists() && H(car)==hubCar)
                    Function.Call("SET_VEHICLE_STEER_BIAS",car,0f);
            } catch(Exception ex) {Log("hubqa reset "+ex.Message);}
            try {TestPilotClear();}catch(Exception ex){Log("hubqa pilot "+ex.Message);}
        }
        if(forget) {hubReference=null;hubObjects=null;hubCar=0;}
    }
    void HubBegin(string[] a) {
        string mode=a.Length>1 ? a[1] : "off";
        if(mode=="off"){HubEnd(false);return;}
        if(mode!="rest" && mode!="neg" && mode!="pos" && mode!="watch"){
            Log("hubqa unknown mode");return;
        }
        if(!testSpawn || car==null || !car.Exists() || GarageId(car)>0) {
            HubEnd(true);Log("hubqa requires spawned QA car");return;
        }
        int[] ids=HubTyres();
        if(ids==null){HubEnd(true);Log("hubqa missing four fitted tyres");return;}
        if(!HubMatch(ids)){HubEnd(true);hubObjects=ids;hubCar=H(car);}
        if(mode=="watch")HubEnd(false);
        else {
            if(pushUntil!=0 || (qaDriver!=0 && !hubPilot)) {
                Log("hubqa stop driving first");return;
            }
            if(!hubPilot) {
                TestPilot(true);
                if(qaDriver==0){Log("hubqa idle pilot missing");return;}
                hubPilot=true;
            }
        }
        if(mode=="rest")hubReference=null;
        hubStart=Environment.TickCount;hubLast=-200;
        hubDuration=(int)(Math.Max(1f,Math.Min(30f,F(a,2,6f)))*1000f);
        hubStartPos=car.Position;hubMode=mode;
        Log("hubqa begin "+mode+" "+carModel+" ms="+hubDuration+" ref="+(hubReference!=null?1:0));
    }
    void HubTick() {
        if(hubMode==null)return;
        try {
            int elapsed=unchecked(Environment.TickCount-hubStart);
            if(elapsed>=hubDuration || elapsed<0){HubEnd(false);return;}
            if(!testSpawn || car==null || !car.Exists() || H(car)!=hubCar) {
                HubEnd(true);return;
            }
            if(hubMode!="watch") {
                if(!hubPilot || qaDriver==0 || !Function.Call<bool>("IS_CHAR_IN_CAR",qaDriver,car)) {
                    HubEnd(false);Log("hubqa pilot lost");return;
                }
                float bias=hubMode=="neg" ? -1f : hubMode=="pos" ? 1f : 0f;
                Function.Call("SET_CAR_FORWARD_SPEED",car,0f);
                Function.Call("SET_VEHICLE_STEER_BIAS",car,bias);
            }
            if(elapsed-hubLast<(turnSide==null?180:65))return;
            hubLast=elapsed;
            if(!HubMatch(HubTyres())){HubEnd(true);Log("hubqa fit changed");return;}
            Vector3 o=car.Position;
            Vector3 right=car.GetOffsetPosition(new Vector3(1f,0f,0f))-o;
            Vector3 forward=car.GetOffsetPosition(new Vector3(0f,1f,0f))-o;
            Vector3 up=car.GetOffsetPosition(new Vector3(0f,0f,1f))-o;
            float drift=HubLength(o-hubStartPos)*1000f;
            float[] z=new float[4],yaw=new float[4];
            StringBuilder sb=new StringBuilder("hubpose "+hubMode+" ms="+elapsed+" moved_mm="+N(drift));
            if(cam!=0 && camFollow!=null) {
                GTA.Native.Pointer x=typeof(float),y=typeof(float),h=typeof(float);
                Function.Call("GET_CAM_POS",cam,x,y,h);
                Vector3 goal=car.GetOffsetPosition(new Vector3(camFollow[0],camFollow[1],camFollow[2]));
                sb.Append(" cam_error_mm="+N(1000f*HubLength(new Vector3((float)x,(float)y,(float)h)-goal)));
            }
            for(int k=0;k<4;k++) {
                Vector3 p=HubPoint(hubObjects[k],0f);
                Vector3 axle=HubPoint(hubObjects[k],.4f)-p;
                z[k]=Vector3.Dot(p-o,up)*1000f;
                yaw[k]=HubAngle(axle,right,forward);
                if(float.IsNaN(yaw[k]) || float.IsInfinity(yaw[k]) || !(Math.Abs(z[k])<1500f) ||
                   !(Math.Abs(Vector3.Dot(p-o,right))<2.5f) || !(Math.Abs(Vector3.Dot(p-o,forward))<5f))
                    throw new Exception("invalid fitted tyre position");
                // LF, RF, LR, RR in car-local millimetres. Preserve existing yaw and Z fields.
                sb.Append(k==0?" hubxy_mm=":"|").Append(N(Vector3.Dot(p-o,right)*1000f)).Append(",").Append(N(Vector3.Dot(p-o,forward)*1000f));
            }
            if(turnSide!=null)TurnSample(elapsed,drift,z,yaw,sb);
            if(hubMode=="rest" && elapsed>=650 && drift<30f && Math.Abs(yaw[0])<3f && Math.Abs(yaw[1])<3f && hubReference==null) {
                hubReference=(float[])z.Clone();
                Log("hubqa parked reference stored");
            }
            for(int k=0;k<4;k++)
                sb.Append(" "+hubNames[k]+"="+N(yaw[k])+","+N(z[k])+","+(hubReference==null?"na":N(z[k]-hubReference[k])));
            Log(sb.ToString());
        } catch(Exception ex) {
            HubEnd(true);Log("hubqa error "+ex.Message);
        }
    }

    void ClearBlock() {
        if(testBlock!=null && testBlock.Exists())testBlock.Delete();
        testBlock=null;
    }
    void TestDrive() {
        if(!testSpawn || car==null || !car.Exists() || pushUntil==0)return;
        if(Environment.TickCount<pushUntil) {
            if(testSteer!=0f)Function.Call("SET_VEHICLE_STEER_BIAS",car,testSteer);
            Function.Call("SET_CAR_FORWARD_SPEED",car,pushSpeed);
        } else {
            if(testSteer!=0f)Function.Call("SET_VEHICLE_STEER_BIAS",car,0f);
            testSteer=0f;pushUntil=0;
        }
    }
    int nextTestCheck;
    void TestHook()
    {
        if(!testSpawn && unchecked(Environment.TickCount-nextTestCheck)<0 && nextTestCheck!=0)return;
        nextTestCheck=Environment.TickCount+95;
        if (!Disk.There(testFile)) return;
        string[] lines; try { lines = File.ReadAllLines(testFile); File.Delete(testFile); } catch { return; }
        Ped me = Player.Character;
        foreach (string raw in lines)
        {
            string[] a = raw.Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue;
            Log("test: " + raw.Trim());
            if(turnSide!=null && a[0]!="turnqa" && a[0]!="look" && a[0]!="iv6_capture") {
                TurnEnd("command");
            }
            switch (a[0])
            {
                case "turnqa": { TurnBegin(a);break; }
                case "car":
                {
                    if(a.Length>=2 && Array.Exists(Films,m=>m.model!=m.stock && m.hash==Hash(a[1])))break;
                    if (a.Length < 2) break; int h = Hash(a[1]); if (!Load(h)) { Log("car model did not load"); break; }
                    float d = F(a, 2, 6f); Vector3 p = me.Position + me.Direction * d;
                    HubEnd(true);
                    TestPilotClear();
                    if (testSpawn && car != null && car.Exists()) {
                        Fit old=FitOf(car);
                        if (old!=null) {
                            if(Get(old.shown,"graphics")=="canvas")ArtMount(old,false);
                            foreach(string slotName in new List<string>(old.objs.Keys))DropSlot(old,slotName);
                            ReleaseRims(old);fits.Remove(old);
                        }
                        car.Delete();
                    }
                    ClearBlock();qaMotion=false;testSteer=0f;pushUntil=0;testSpawn=true;
                    if(File.Exists(Path.Combine(dir,"HeadlessDell.asi")) && Math.Abs(me.Position.X-1058.2f)<6f && Math.Abs(me.Position.Y+276f)<6f)
                        try {Function.Call("CLEAR_AREA_OF_CARS",1058.2f,-268.2f,21f,12f);} catch {}
                    car = World.CreateVehicle(new Model(h), p);
                    if (car != null && car.Exists())
                    {
                        car.Heading = me.Heading + 90f; Function.Call("SET_CAR_ON_GROUND_PROPERLY", car); Function.Call("CHANGE_CAR_COLOUR", car, 0, 0);
                        carModel = VanillaOf(car) ?? ""; fitted.Clear();
                        Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",h);
                        Log("car " + a[1] + " made at " + N(car.Position.X) + " " + N(car.Position.Y) + " " + N(car.Position.Z));
                    }
                    break;
                }
                case "spawn": { if (a.Length > 1) { int o = MakeObj(a[1], me.Position + me.Direction * F(a, 2, 2.5f) + new Vector3(me.Direction.Y, -me.Direction.X, 0f) * F(a, 3, 0f)); if (o != 0) { try { Function.Call("SET_OBJECT_HEADING", o, me.Heading + F(a, 4, 0f)); } catch { } } } break; }      // spawn MODEL [ahead] [right] [turn]
                case "bone":
                {   // bone N on|off|all : collapse skeleton bone N of the test car (the plugin's hook), bring it back, or all back
                    if (car == null || !car.Exists() || a.Length < 2) break;
                    try { if (a[1] == "all") Log("bones back: " + MM_CarBone(H(car), 0, -1)); else { int b; int.TryParse(a[1], out b); Log("bone " + b + " " + (a.Length > 2 ? a[2] : "on") + ": " + MM_CarBone(H(car), b, a.Length > 2 && a[2] == "off" ? 0 : 1)); } } catch (Exception ex) { Log("bone: " + ex.Message); }
                    break;
                }
                case "colour":
                {   // colour P [S]
                    if (car == null || !car.Exists() || a.Length < 2) break; int c1, c2; int.TryParse(a[1], out c1); if (a.Length < 3 || !int.TryParse(a[2], out c2)) c2 = c1;
                    try { Function.Call("CHANGE_CAR_COLOUR", car, c1, c2); } catch (Exception ex) { Log("colour: " + ex.Message); }
                    break;
                }
                case "attach":
                {   // attach MODEL bone x y z [rx ry rz]
                    if (car == null || !car.Exists() || a.Length < 6) break;
                    int obj = MakeObj(a[1], car.Position + new Vector3(0f, 0f, 3f)); if (obj == 0) break;
                    int bone; int.TryParse(a[2], out bone);
                    Function.Call("ATTACH_OBJECT_TO_CAR", obj, car, bone, F(a, 3, 0f), F(a, 4, 0f), F(a, 5, 0f), F(a, 6, 0f), F(a, 7, 0f), F(a, 8, 0f));
                    Log("attached " + a[1] + " to bone " + bone); break;
                }
                case "marks":
                {   // marks MODEL b0 b1 ... : one marker per bone value, no offset (where does each land?)
                    if (car == null || !car.Exists() || a.Length < 3) break;
                    for (int i = 2; i < a.Length; i++)
                    {
                        int bone; if (!int.TryParse(a[i], out bone)) continue;
                        int obj = MakeObj(a[1], car.Position + new Vector3(0f, 0f, 3f + i)); if (obj == 0) continue;
                        Function.Call("ATTACH_OBJECT_TO_CAR", obj, car, bone, 0f, 0f, 0f, 0f, 0f, 0f);
                        Wait(100);
                        Vector3 w = Vector3.Zero; try { GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float); Function.Call("GET_OBJECT_COORDINATES", obj, x, y, z); w = new Vector3(x, y, z); } catch { }
                        Vector3 l = w - car.Position;
                        Log("mark bone " + bone + ": world " + N(w.X) + " " + N(w.Y) + " " + N(w.Z) + " (from the car " + N(l.X) + " " + N(l.Y) + " " + N(l.Z) + ")");
                    }
                    break;
                }
                case "where":
                {   // where: every object's world position now, from the car
                    foreach (int obj in objs)
                    {
                        try { GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float); Function.Call("GET_OBJECT_COORDINATES", obj, x, y, z); Vector3 l = new Vector3(x, y, z) - car.Position; Log("  object " + obj + " at " + N(l.X) + " " + N(l.Y) + " " + N(l.Z) + " from the car"); } catch { }
                    }
                    break;
                }
                case "door":
                {
                    if (car == null || !car.Exists() || a.Length < 3) break; int dn; int.TryParse(a[1], out dn);
                    try { if(dn==4)MoveBonnet(car,a[2]=="open"); else if (a[2] == "open") Function.Call("OPEN_CAR_DOOR", car, dn); else Function.Call("SHUT_CAR_DOOR", car, dn); } catch (Exception ex) { Log("door: " + ex.Message); }
                    break;
                }
                case "look":
                {
                    if (a.Length > 1 && a[1] == "off") { CamOff(); break; }
                    if (car == null || !car.Exists()) break;
                    // look X Y Z FOV TX TY TZ [follow]: camera and target in the car's space; follow = kept there every tick (a rolling car)
                    float[] la = { F(a, 1, 0f), F(a, 2, -6f), F(a, 3, 1.5f), F(a, 4, 45f), F(a, 5, 0f), F(a, 6, 0f), F(a, 7, 0.5f) };
                    if (cam == 0) { GTA.Native.Pointer cq = typeof(int); Function.Call("CREATE_CAM", 14, cq); cam = cq; }
                    if (cam != 0)
                    {
                        CamPlace(la);
                        Function.Call("SET_CAM_FOV", cam, la[3]); Function.Call("SET_CAM_ACTIVE", cam, true); Function.Call("SET_CAM_PROPAGATE", cam, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true);
                    }
                    camFollow = a.Length > 8 && a[8] == "follow" ? la : null;
                    break;
                }
                case "info":
                {   // the plugin's view of the car: fragment children, signature, skeleton, component bones, struct probes
                    if (car == null || !car.Exists()) break;
                    try { StringBuilder sb = new StringBuilder(8192); int k = MM_CarInfo(H(car), sb, sb.Capacity); Log("info (" + k + "):" + Environment.NewLine + sb.ToString().Replace("\n", Environment.NewLine)); } catch (Exception ex) { Log("info: " + ex.Message); }
                    break;
                }
                case "sig":
                {   // sig: the fingerprint of the test car and of the car Niko is in
                    try { if (car != null && car.Exists()) Log("signature test car " + MM_CarSig(H(car)).ToString("X8")); } catch (Exception ex) { Log("sig: " + ex.Message); }
                    try { if (me.isInVehicle()) Log("signature own car " + MM_CarSig(H(me.CurrentVehicle)).ToString("X8")); } catch { }
                    break;
                }
                case "hide":
                {   // hide BONE [BONE...]: those skeleton bones' fragment pieces leave this car
                    if (car == null || !car.Exists()) break;
                    for (int i = 1; i < a.Length; i++) { int b; if (int.TryParse(a[i], out b)) { try { Log("hide bone " + b + ": " + MM_CarHide(H(car), b)); } catch (Exception ex) { Log("hide: " + ex.Message); } } }
                    break;
                }
                case "mine": HubEnd(true); { if (me.isInVehicle()) { testSpawn=false; car = me.CurrentVehicle; carModel = VanillaOf(car) ?? ""; Log("test car = his own (" + carModel + ")"); } break; }      // the car he sits in becomes the test car (look / carto)
                case "carto": HubEnd(true);
                {   // carto X Y Z HEADING: the test car moved there (its parts go with it)
                    if (car == null || !car.Exists() || a.Length < 5) break;
                    try { car.Position = new Vector3(F(a, 1, 0f), F(a, 2, 0f), F(a, 3, 0f)); car.Heading = F(a, 4, 0f); Function.Call("SET_CAR_ON_GROUND_PROPERLY", car); } catch (Exception ex) { Log("carto: " + ex.Message); }
                    break;
                }
                case "tint":
                {   // tint A [R G B] (tests): the fitted tint layers (kit tint)
                    int n = 0; foreach (KeyValuePair<int, PartRow> kv in fitted) if (kv.Value.slot == "tint") { try { MM_PartTint(kv.Value.id, F(a, 2, 0f), F(a, 3, 0f), F(a, 4, 0f), F(a, 1, 0.6f)); n++; } catch { } }
                    Log("tint " + F(a, 1, 0.6f) + ": " + n + " layers"); break;
                }
                case "lower": { if (car != null && car.Exists()) { SuspLoad(); SuspRow r; if (suspRows.TryGetValue(carModel, out r)) { try { Log("lower " + F(a, 1, 0f) + ": " + MM_CarLower(H(car), F(a, 1, 0f), r.keep, r.keep.Length, r.nb) + " (max " + N(r.max) + ")"); } catch (Exception ex) { Log("lower: " + ex.Message); } } else Log("lower: no suspension row for " + carModel); } break; }      // lower M (tests)
                case "bonescale": { try { Log("bonescale " + F(a, 1, 0.01f) + ": " + MM_CarBoneScale(F(a, 1, 0.01f))); } catch (Exception ex) { Log("bonescale: " + ex.Message); } break; }      // bonescale S (tests): how small a hidden stock wheel is made
                case "money": { int mv; if (a.Length > 1 && int.TryParse(a[1], out mv)) { try { Player.Money = mv; Log("money " + mv); } catch (Exception ex) { Log("money: " + ex.Message); } } break; }      // money N (tests)
                case "shopcmd": { if (a.Length > 1) { Pub("VI.ModShop.Cmd", string.Join(" ", a, 1, a.Length - 1)); } break; }      // shopcmd cat lip / buy lip lip2 / back (as iFruit sends them)
                case "fix": { if (car != null && car.Exists()) { try { Function.Call("FIX_CAR", car); Log("fixed"); } catch (Exception ex) { Log("fix: " + ex.Message); } } break; }
                case "push": { pushSpeed = F(a, 1, 6f); pushUntil = Environment.TickCount + 1000.0 * F(a, 2, 3f); break; }      // push SPEED SECONDS: roll the car forward
                case "extra":
                {   // extra N on|off
                    if (car == null || !car.Exists() || a.Length < 3) break; int n; int.TryParse(a[1], out n);
                    try { Function.Call("TURN_OFF_VEHICLE_EXTRA", car, n, a[2] == "off"); Log("extra " + n + " " + a[2]); } catch (Exception ex) { Log("extra: " + ex.Message); }
                    break;
                }
                case "kit":
                {   // kit KEY [KEY ...]: the test car's own body parts (VIModShop.parts), each on its bone, no offset
                    if (car == null || !car.Exists()) break; PartsLoad();
                    for (int i = 1; i < a.Length; i++)
                    {
                        List<PartRow> rows = parts.FindAll(r => r.car == carModel && r.key == a[i]);      // (1.2: mirrors are two models)
                        if (rows.Count == 0) { Log("kit: no part " + a[i] + " for " + carModel); continue; }
                        foreach (PartRow row in rows)
                        {
                        if (!ExtraOn(car, row.bone)) continue;
                        int obj = MakeObj(row.model, car.Position + new Vector3(0f, 0f, 3f)); if (obj == 0) continue;
                        try { Function.Call("ATTACH_OBJECT_TO_CAR", obj, car, row.boneIdx, row.x, row.y, row.z, 0f, 0f, 0f); } catch (Exception ex) { Log("kit attach: " + ex.Message); }
                        fitted[obj] = row; Log("kit: " + row.label + " (" + row.model + ", id " + row.id + ") on bone " + row.boneIdx + " " + row.bone + (row.paint ? ", paint" : ""));
                        }
                    }
                    break;
                }
                case "wheels":
                {   // wheels RIM TYRE [hide|bone|none] [rad|deg ZLF ZRF ZLR ZRR]: our rim (vims_rim_RIM_<cm>, e.g. fivec) in our tyre
                    // (vims_ty_TYRE_<outer>_<width>) on each wheel bone, turned ZLF.. about the bone's z (S7: GTA IV's wheel bones are turned
                    // ~90 degrees from the car - the axle came out along the car's length); the rim sits at the tyre's outer face, which way
                    // that is turns with it. The stock wheel taken off (hide = its fragment piece, bone = its bone collapsed).
                    if (car == null || !car.Exists() || a.Length < 3) break; WheelsLoad();
                    WheelRow w; if (!wheelRows.TryGetValue(carModel, out w)) { Log("wheels: no row for " + carModel); break; }
                    string how = a.Length > 3 ? a[3] : "hide"; bool deg = a.Length > 4 && a[4] == "deg";
                    float[] zr = { F(a, 5, 0f), F(a, 6, 0f), F(a, 7, 0f), F(a, 8, 0f) };
                    string rimM = "vims_rim_" + a[1] + "_" + Cm(w.rim), tyreM = "vims_ty_" + a[2] + "_" + Cm(w.outer) + "_" + Cm(w.width);
                    for (int k = 0; k < 4; k++)
                    {
                        double th = deg ? zr[k] * Math.PI / 180.0 : zr[k]; float rz = zr[k], off = 0f;
                        float rimX = -(float)Math.Cos(th) * off, rimY = -(float)Math.Sin(th) * off;      // (the model's outside is its -x)
                        int t = MakeObj(tyreM, car.Position + new Vector3(0f, 0f, 3f)), r = MakeObj(rimM, car.Position + new Vector3(0f, 0f, 3.5f));
                        try
                        {
                            if (t != 0) Function.Call("ATTACH_OBJECT_TO_CAR", t, car, w.bones[k], 0f, 0f, 0f, 0f, 0f, rz);
                            if (r != 0) Function.Call("ATTACH_OBJECT_TO_CAR", r, car, w.bones[k], rimX, rimY, 0f, 0f, 0f, rz);
                        }
                        catch (Exception ex) { Log("wheels attach: " + ex.Message); }
                        bool turn = rz != 0f;
                        if (how == "hide") { try { Log("wheels: stock wheel " + w.bones[k] + " off: " + MM_CarHide(H(car), w.bones[k])); } catch (Exception ex) { Log("wheels hide: " + ex.Message); } }
                        else if (how == "bone" || how == "shrink") { try { Log("wheels: stock wheel bone " + w.bones[k] + (how == "bone" ? " collapsed: " : " shrunk: ") + MM_CarBone(H(car), w.bones[k], how == "bone" ? 1 : 2)); } catch (Exception ex) { Log("wheels bone: " + ex.Message); } } if (how == "shrink" && w.hubs[k] >= 0) { try { Log("wheels: hub bone " + w.hubs[k] + " shrunk: " + MM_CarBone(H(car), w.hubs[k], 2)); } catch { } }
                        Log("wheels: " + (k == 0 ? "lf" : k == 1 ? "rf" : k == 2 ? "lr" : "rr") + " bone " + w.bones[k] + " " + rimM + " + " + tyreM + (turn ? " turned " + rz + (deg ? " deg" : " rad") : ""));
                    }
                    break;
                }
                case "frame":
                {   // frame MODEL BONE rx ry rz: MODEL on that bone, turned (rx ry rz) as given to ATTACH_OBJECT_TO_CAR; logs where its origin
                    // and its own x / y / z (0.5 m out) land in the car's space - which way a wheel bone faces, which unit the native takes
                    if (car == null || !car.Exists() || a.Length < 3) break; int fb; int.TryParse(a[2], out fb);
                    int fo = MakeObj(a[1], car.Position + new Vector3(0f, 0f, 3f)); if (fo == 0) break;
                    try { Function.Call("ATTACH_OBJECT_TO_CAR", fo, car, fb, 0f, 0f, 0f, F(a, 3, 0f), F(a, 4, 0f), F(a, 5, 0f)); } catch (Exception ex) { Log("frame: " + ex.Message); break; }
                    frameTag[fo] = "bone " + fb + " rot " + N(F(a, 3, 0f)) + " " + N(F(a, 4, 0f)) + " " + N(F(a, 5, 0f));
                    Wait(200); FrameLog(fo); break;
                }
                case "frames": { foreach (KeyValuePair<int, string> kv in frameTag) FrameLog(kv.Key); break; }      // again, every one (after a roll)
                case "paintparts":
                {   // paintparts [r g b]: the paint parts in that colour (0..255) from now on; no numbers = the car's own colour again
                    if (a.Length >= 4) paintOverride = new float[] { F(a, 1, 128f) / 255f, F(a, 2, 128f) / 255f, F(a, 3, 128f) / 255f }; else paintOverride = null;
                    PaintParts(true); break;
                }
                case "hubqa": { HubBegin(a);break; }
                case "pilotqa": {if(hubPilot)HubEnd(false);if(a.Length>1 && a[1]=="off")TestPilotClear();else TestPilot();break;}
                case "rollqa": {
                    if(hubPilot)HubEnd(false);
                    if(!testSpawn || car==null || !car.Exists())break;
                    qaMotion=true; frameTrace=0;pushSpeed=Math.Max(-22f,Math.Min(22f,F(a,1,0f)));
                    testSteer=Math.Max(-.85f,Math.Min(.85f,F(a,3,0f)));
                    pushUntil=Environment.TickCount+1000.0*Math.Max(.05f,Math.Min(6f,F(a,2,1f)));
                    break;
                }
                case "standqa": {
                    ClearBlock();
                    if(!testSpawn || car==null || !car.Exists() || a.Length<2 || a[1]=="clear")break;
                    int h=Hash("mule");if(!Load(h))break;
                    testBlock=World.CreateVehicle(new Model(h),car.GetOffsetPosition(new Vector3(0f,a[1]=="back"?-13.5f:13.5f,.1f)));
                    if(testBlock!=null && testBlock.Exists()) {
                        testBlock.Heading=car.Heading+90f;
                        Function.Call("SET_CAR_ON_GROUND_PROPERLY",testBlock);
                        Log("parked an empty test truck for "+a[1]);
                    }
                    break;
                }
                case "dirtqa":
                    if(testSpawn && car!=null && car.Exists()) {
                        Function.Call("SET_VEHICLE_DIRT_LEVEL",car,Math.Max(0f,Math.Min(15f,F(a,1,0f))));
                        Log("QA car dirt "+RoadDirt(car));
                    }
                    break;
                case "panelqa":
                {
                    if(!testSpawn || car==null || !car.Exists() || a.Length<2)break;
                    if(a[1]=="repair")Function.Call("FIX_CAR",car);
                    if(a[1]=="glass")Function.Call("SMASH_CAR_WINDOW",car,0);
                    if(a[1]=="hood") {
                        Fit shown=FitOf(car);
                        Function.Call("BREAK_CAR_DOOR",car,4,false);
                        if(shown!=null && shown.held)TearBonnet(shown);
                    }
                    if(a[1]=="door")Function.Call("BREAK_CAR_DOOR",car,0,false);
                    if(a[1]=="boot")Function.Call("BREAK_CAR_DOOR",car,5,false);
                    if(a[1]=="front" || a[1]=="rear" || a[1]=="measure") {
                        Vector3 low=new Vector3(),high=new Vector3();car.Model.GetDimensions(ref low,ref high);
                        if(a[1]!="measure")Function.Call("DAMAGE_CAR",car,0f,a[1]=="front"?high.Y-.12f:low.Y+.12f,low.Z+.36f,F(a,2,375f),F(a,3,80f),true);
                        float front=0f,rear=0f;
                        for(int i=-1;i<=1;i++){
                            front=Math.Max(front,Bend(car,i*.66f*high.X,high.Y-.11f,low.Z+.37f));
                            rear=Math.Max(rear,Bend(car,i*.66f*high.X,low.Y+.11f,low.Z+.37f));
                        }
                        Log("panel geometry "+N(EndDamage(car,low,high,true))+" "+N(EndDamage(car,low,high,false))+" engine "+N(Function.Call<float>("GET_ENGINE_HEALTH",car))+" tank "+N(Function.Call<float>("GET_PETROL_TANK_HEALTH",car)));
                        Log("deformation (mm) front "+Math.Round(1000*Math.Sqrt(front))+" rear "+Math.Round(1000*Math.Sqrt(rear)));
                    }
                    break;
                }
                case "seatqa": {
                    if(!testSpawn || car==null || !car.Exists() || GarageId(car)>0 ||
                        !File.Exists(Path.Combine(dir,"00HeadlessDell.asi")) || a.Length<2)break;
                    if(a[1]=="in" && !me.isInVehicle() && qaDriver<=0) {
                        me.WarpIntoVehicle(car,VehicleSeat.Driver);
                        Log("seat test in "+carModel);
                    }
                    if(a[1]=="out" && me.isInVehicle() && me.CurrentVehicle==car) {
                        Function.Call("WARP_CHAR_FROM_CAR_TO_COORD",me,1058.2f,-276f,21f);
                        Log("seat test out "+carModel);
                    }
                    break;
                }
                case "roadstop": {
                    if(hubPilot)HubEnd(false);
                    if(!testSpawn || car==null || !car.Exists() || GarageId(car)>0 ||
                        !File.Exists(Path.Combine(dir,"00HeadlessDell.asi")))break;
                    TestPilot();
                    if(qaDriver>0){
                        pushUntil=0;
                        Function.Call("SET_CAR_FORWARD_SPEED",car,44f);
                        Function.Call("TASK_CAR_TEMP_ACTION",qaDriver,car,1,6500);
                        Log("roadstop 44m/s");
                    }
                    break;
                }
                case "thermalqa":
                {
                    if(!testSpawn || car==null || !car.Exists() || GarageId(car)>0)break;
                    Fit lab=FitOf(car);
                    if(lab==null || lab.rack<0)break;
                    for(int i=0;i<270;i++)
                        Energy(lab,45-i/6f,45-(i+1)/6f,1f/60f,false);
                    RotorFinish(lab,true);
                    Log("thermalqa synthetic 45 to 0 m/s");
                    break;
                }
                case "build": HubEnd(true);
                {   // (1.2 QA) build slot=key ... | build off: the test car fitted exactly as the shop fits a bought car (Show: parts, wheels,
                    // tint, suspension, paint) - one line per car for the overnight tour of every vanilla car
                    if (car == null || !car.Exists()) break; carModel = VanillaOf(car) ?? ""; if (carModel.Length == 0) break; PartsLoad();
                    Fit bf = FitMake(car, carModel); bf.bought.Clear();
                    for (int i = 1; i < a.Length; i++) { int eq = a[i].IndexOf('='); if (eq > 0) bf.bought[a[i].Substring(0, eq)] = a[i].Substring(eq + 1); }
                    if (Get(bf.bought,"bodykit").Length > 0)
                        foreach (KeyValuePair<string,string> pc in KitPieces(Catalogue(carModel),bf.bought["bodykit"])) if(!bf.bought.ContainsKey(pc.Key))bf.bought[pc.Key]=pc.Value;
                    if (!Show(bf, bf.bought)) Log("build failed " + carModel);
                    else if (testSpawn && GarageId(car)<=0 && !bf.bought.ContainsKey("glow") && GlowKey(car)!="") {
                        var undo=Data("VI.Drive.Fit") as Func<Vehicle,string,string>;
                        if (undo==null || undo(car,"neon=-1")==null || GlowKey(car)!="") Log("light reset failed "+carModel);
                        else Log("unlit "+carModel);
                    }
                    else if(testSpawn && GarageId(car)<=0 && bf.bought.ContainsKey("glow")){
                        string k=Get(bf.bought,"glow");
                        Func<Vehicle,string,string> lights=Data("VI.Drive.Fit") as Func<Vehicle,string,string>;
                        if(lights==null || k.Length<2 || lights(car,"neon="+k.Substring(1))==null || GlowKey(car)!=k)Log("glow failed "+carModel+" "+k);
                        else Log("light "+carModel+" "+k);
                    }
                    Log("build " + carModel + ": " + bf.bought.Count + " slots, " + bf.objs.Count + " shown"); break;
                }
                case "clear": HubEnd(true);
                {
                    foreach (int o in objs) { try { GTA.Native.Pointer p = typeof(int); p.Value = o; Function.Call("DELETE_OBJECT", p); } catch { } }
                    objs.Clear(); fitted.Clear(); frameTag.Clear(); paintOverride = null; CamOff(); break;
                }
            }
        }
    }
    // ===================== the shop (1.2): GTA 6's MODS tab at a Pay 'n' Spray =====================
    // VIWaink's shop screen ("VI.Waink.Shop") is open and he sits in one of GTA IV's own cars (VIModShop.cars: model + fingerprint, so
    // a model his car pack replaced is left alone) -> "VI.ModShop.Menu" for iFruit's MODS tab. The highlighted row goes on the car to
    // look at ("VI.ModShop.Hover", the camera framing it through "VI.ModShop.Cam"), Enter buys it ("VI.ModShop.Cmd"); a car from his
    // garage keeps its mods (scripts\VIModShop.state, per character), any other car while it exists.
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_PartRescan();
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_CarBoneScale(float s);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_CarLower(int handle, float metres, short[] keep, int nkeep, int nbones);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_PartTint(int id, float r, float g, float b, float a);
    // (1.2) window tint: one glass layer per side / rear window (modshop\partgen2.py tints, slot "tint"); the film's colour and
    // strength are the plugin's texture swap - key, name, price, r g b a
    static readonly string[][] TINTS = {
        new string[] { "tint1", "Light Smoke", "450", "0.02 0.02 0.02 0.38" }, new string[] { "tint2", "Dark Smoke", "700", "0.01 0.01 0.01 0.62" },
        new string[] { "tint3", "Limo", "950", "0 0 0 0.86" }, new string[] { "tint4", "Green", "700", "0.03 0.16 0.06 0.48" } };
    static float[] TintOf(string key)
    {
        foreach (string[] t in TINTS) if (t[0] == key) { string[] c = t[3].Split(' '); float[] v = new float[4]; for (int i = 0; i < 4; i++) v[i] = float.Parse(c[i], CultureInfo.InvariantCulture); return v; }
        return null;
    }
    void TintFit(Fit f, string key)
    {
        float[] t = TintOf(key); List<int> l; if (t == null || !f.objs.TryGetValue("tint", out l)) return; int n = 0;
        foreach (int o in l) { PartRow r; if (objPart.TryGetValue(o, out r)) { try { MM_PartTint(r.id, t[0], t[1], t[2], t[3]); n++; } catch { } } }
        Log("tint " + key + " on " + f.car + ": " + n + " windows");
    }
    // (1.2) suspension: scripts\VIModShop.susp (modshop\suspbuild.py) - each kit car's bone count, the wheels' own bones (kept where
    // they are) and the deepest drop its arches take; the plugin draws the rest of the car that much lower
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_CarStance(int handle, float metres, short[] keep, int nkeep, int nbones, short[] axle, float degrees);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_CarTrack(int handle, float metres, short[] keep, int nkeep, int nbones, short[] axle, float degrees, float front, float rear);
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_CarTrack4(int handle, float metres, short[] keep, int nkeep, int nbones, short[] axle, float degrees, float front, float rear, float frontR, float rearR);
    class SuspRow { public int nb; public short[] keep; public float max; }
    Dictionary<string, SuspRow> suspRows;
    static readonly string[][] SUSP = {      // key, name, drop (m), price
        new string[] { "mild", "Touring", "0.010", "550" },
        new string[] { "low1", "Lowered", "0.020", "900" }, new string[] { "low2", "Street", "0.035", "1650" },
        new string[] { "low3", "Sport", "0.050", "2500" }, new string[] { "low4", "Competition", "0.065", "3750" } };
    void SuspLoad()
    {
        if (suspRows != null) return; suspRows = new Dictionary<string, SuspRow>();
        try
        {
            foreach (string ln in File.ReadAllLines(Path.Combine(dir, "scripts\\VIModShop.susp")))
            {
                if (ln.Length == 0 || ln[0] == '#') continue; string[] c = ln.Split('\t'); if (c.Length < 4) continue;
                SuspRow r = new SuspRow(); int.TryParse(c[1], out r.nb); List<short> k = new List<short>();
                foreach (string b in c[2].Split(' ')) { short v; if (short.TryParse(b, out v)) k.Add(v); }
                r.keep = k.ToArray(); r.max = Fv(c[3]); suspRows[c[0]] = r;
            }
        }
        catch (Exception ex) { Log("suspension: " + ex.Message); }
    }
    static float SuspDrop(string key) { foreach (string[] d in SUSP) if (d[0] == key) return float.Parse(d[2], CultureInfo.InvariantCulture); return 0f; }
    static float Tilt(string key) {return key=="cam1"?1.25f:key=="cam2"?2.25f:key=="cam3"?3.25f:0f;}
    static float Reserve(float width,float angle) {return .5f*width*(float)Math.Sin(angle*Math.PI/180.0);}
    // A fitted cover is a single assembly. Select one shell width and the matching
    // diffuser and exhaust sleeves, including previews where only one part changes.
    // An individual air dam, skirt or rear spat must also fit the original wings.
    // An individual air dam, skirt or rear spat must also fit the original wings.
    // An individual air dam, skirt or rear spat must also fit the original wings.
    static bool AdaptiveEnds(string car) {
        return car=="turismo" || car=="ruiner" || car=="feltzer";
    }
    // The width stays on the same axle. Only the forward and rear
    // returns change height as the longer air dam and spats come off.
    static bool EndProfile(PartRow row, string front, string rear) {
        if (row.key!="arch3" || !AdaptiveEnds(row.car)) return true;
        string ends=(front=="bmpf3" ? "" : "f")+(rear=="bmpr3" ? "" : "r");
        return row.model==(ends=="" ? "vw_"+row.car+"_box" : "va_"+row.car+"_"+ends);
    }
    static bool SentinelProfile(PartRow row, string arch) {
        bool wide=arch=="arch3";
        switch(row.key) {
            case "bmpf3": return row.model==(wide?"vw_sentinel_dam":"vw_sentinel_frontn");
            case "bmpr3": return row.model==(wide?"vw_sentinel_rear":"vw_sentinel_rearn");
            case "skirt4":return row.model==(wide?"vw_sentinel_sill":"vw_sentinel_silln");
        }
        return true;
    }
    static bool FutoProfile(PartRow row, string arch) {
        bool wide=arch=="arch3";
        switch(row.key) {
            case "bmpf3": return row.model==(wide?"vw_futo_dam":"vw_futo_frontn");
            case "bmpr3": return row.model==(wide?"vw_futo_rear":"vw_futo_rearn");
            case "skirt4":return row.model==(wide?"vw_futo_sill":"vw_futo_silln");
        }
        return true;
    }
    static bool CometProfile(PartRow row, string arch) {
        bool wide=arch=="arch3";
        switch(row.key) {
            case "bmpf3": return row.model==(wide?"vw_comet_dam":"vw_comet_frontn");
            case "bmpr3": return row.model==(wide?"vw_comet_rear":"vw_comet_rearn");
            case "skirt4":return row.model==(wide?"vw_comet_sill":"vw_comet_silln");
        }
        return true;
    }
    static bool FormedSultan(Dictionary<string,string> d) {
        string a=Get(d,"fenders"), f=Get(d,"bumperf"), b=Get(d,"bumperr"), s=Get(d,"skirts");
        return (a=="arch3" && f=="bmpf3" && b=="bmpr3" && s=="skirt4")
            || (a=="arch4" && f=="bmpf4" && b=="bmpr4" && s=="skirt5");
    }
    static bool SultanProfile(PartRow row,string arch,string front,string rear) {
        bool cup=arch=="arch3",rs=arch=="arch4",cover=rear=="bmpr3" || rear=="bmpr4";
        string model=row.model;
        if(row.label=="Corner return"){
            if(row.bone=="bumper_r")return !cover;
            return front!="bmpf3" && front!="bmpf4";
        }
        switch(row.key){
            case "bmpf3":return model==(rs?"vw_sultan_f3x":cup?"vw_sultan_dam":"vw_sultan_f3n");
            case "bmpf4":return model==(cup?"vw_sultan_f4x":rs?"vw_sultan_int":"vw_sultan_f4n");
            case "bmpr3":return model==(rs?"vw_sultan_3x":cup?"vw_sultan_rear":"vw_sultan_3n");
            case "bmpr4":return model==(cup?"vw_sultan_4x":rs?"vw_sultan_aft":"vw_sultan_4n");
            case "diff1":case "diff2":
                return cover?model=="vw_sultan_d"+row.key[4]+rear[4]:!model.StartsWith("vw_sultan_d");
            case "exh1":case "exh2":case "exh3":
                return cover==model.StartsWith("vw_sultan_e");
        }
        return true;
    }

    // Measured shelf clearance for wide panels with the steering swept in both directions.
    static float ArchLimit(string car,string wide,string tilt){
        // A ten mm drop separates even a stock Sultan's bonnet and engine bay.
        // Height only. The fitted axle widths and camber are applied independently.
        if(car=="sultan")return 0f;
        if(wide=="arch1" || wide=="arch2"){
            switch(car){
                case "buccaneer":return 0.000f;
                case "chavos":return 0.020f;
                case "cognoscenti":return 0.020f;
                case "comet":return 0.000f;
                case "coquette":return 0.020f;
                case "df8":return 0.010f;
                case "dilettante":return 0.035f;
                case "esperanto":return 0.035f;
                case "faction":return 0.000f;
                case "feltzer":return 0.000f;
                case "fortune":return 0.010f;
                case "habanero":return 0.000f;
                case "hakumai":return 0.020f;
                case "ingot":return 0.035f;
                case "intruder":return 0.010f;
                case "lokus":return 0.020f;
                case "merit":return 0.010f;
                case "oracle":return 0.010f;
                case "perennial":return 0.020f;
                case "peyote":return 0.010f;
                case "pinnacle":return 0.035f;
                case "pmp600":return 0.010f;
                case "primo":return 0.020f;
                case "ruiner":return 0.000f;
                case "sabregt":return 0.000f;
                case "solair":return 0.050f;
                case "stalion":return 0.010f;
                // The Sultan has a body clearance limit above.
                case "sultanrs":return 0.000f;
                case "supergt":return 0.000f;
                case "turismo":return 0.020f;
                case "vigero":return 0.000f;
                case "vincent":return 0.000f;
                case "virgo":return 0.050f;
                case "washington":return 0.050f;
                default:return 1f;
            }
        }
        if(car=="comet" && wide=="arch3")return 0.010f;
        if(car=="feltzer" && wide=="arch3")return 0.010f;
        if(car=="sultanrs" && wide=="arch3")return 0.010f;
        if(wide!="arch3" && wide!="arch4")return 1f;
        if(car=="turismo")return tilt==""?.010f:0f;
        if(tilt!="" && (car=="sultanrs" || car=="sentinel" || car=="feltzer" || car=="futo"))return .010f;
        return .020f;
    }
    bool SuspApply(Vehicle v, string car, string key,string tilt,string wide)
    {
        SuspLoad(); SuspRow r; if (v == null || !v.Exists() || !suspRows.TryGetValue(car, out r)) return false;
        float d = key=="limit"?r.max:Math.Min(SuspDrop(key),r.max);
        float cap=ArchLimit(car,wide,tilt);
        if(d>cap && testSpawn)Log("ride clearance "+car+" "+N(d)+" -> "+N(cap));
        d=Math.Min(d,cap);
        try {
            WheelRow wheel;
            if(!wheelRows.TryGetValue(car,out wheel))return tilt=="" && MM_CarLower(H(v),d,r.keep,r.keep.Length,r.nb)>0;
            short[] axle=new short[8];
            for(int i=0;i<4;i++){axle[i]=(short)wheel.bones[i];axle[i+4]=(short)wheel.hubs[i];}
            float angle=Tilt(tilt);
            // Leave at least 5 mm of the measured 12 mm stock crown margin.
            float extra=Math.Max(0f,Reserve(wheel.width,angle)-.007f);
            d=Math.Max(0f,Math.Min(d,r.max-extra));
            float front=0f,rear=0f;
            if(wide=="arch4" && car=="sultan"){ front=0.08860f;rear=0.10150f; }
            else if(wide=="arch3") switch(car){
                case "sultan": front=0.02760f;rear=0.02150f;break;
                case "sultanrs": front=0.02000f;rear=0.02000f;break;
                case "futo": front=0.02000f;rear=0.02000f;break;
                case "comet": front=0.014342f;rear=0.085781f;break;
                case "ruiner": front=0.03202f;rear=0.05519f;break;
                case "sentinel": front=0.04500f;rear=0.06400f;break;
                case "feltzer": front=0.02000f;rear=0.06979f;break;
                case "turismo": front=0.03184f;rear=0.07202f;break;
                case "coquette": front=0.04365f;rear=0.08626f;break;
                default:return false;
            }
            // The Comet stock left and right wheel bones have unequal lateral offsets.
            bool centred=car=="comet" && wide=="arch3";
            int ok=centred ? MM_CarTrack4(H(v),d,r.keep,r.keep.Length,r.nb,axle,angle,front,rear,.022f,.097f)
                           : MM_CarTrack(H(v),d,r.keep,r.keep.Length,r.nb,axle,angle,front,rear);
            if(ok>0)foreach(Fit mount in fits)if(mount.h==H(v) && mount.car==car){
                mount.trackLF=front;mount.trackRF=centred?.022f:front;
                mount.trackLR=rear;mount.trackRR=centred?.097f:rear;break;
            }
            Log("track "+car+" "+N(front)+" / "+N(rear)+(centred?" right .022 / .097":""));
            Log("stance "+car+" "+N(d)+" m, "+N(angle)+" degrees ("+ok+")");
            return ok>0;
        } catch(Exception ex){Log("stance: "+ex.Message);return false;}
    }
    class Opt { public string key, label, desc; public int price; }
    class Slot { public string id, label, desc, vehicle; public List<Opt> opts = new List<Opt>(); }
    class Fit
    {
        public Vector3 wellPrev;public bool wellChecked; public Vector3 lastRight,lastForward; public bool haveBasis; public float lastYaw,lift; public bool forceMount; public int removed,stray,watchDoor=-1;
        public Vector3 lastPos,previous,lastVelocity; public bool hadPos,leading,haveHealth;
        public int hitTime,hp,brokenEnds; public float step,impulse,engine,tank;
        public Vector3 wheelX,wheelY; public bool wheelBasis; public float wheelDt1,wheelDt2;
        public Vehicle v; public int h; public string car; public int gid;
        public Dictionary<string, string> bought = new Dictionary<string, string>(), shown = new Dictionary<string, string>();
        public Dictionary<string, List<int>> objs = new Dictionary<string, List<int>>(); public int lastDirt=-1,lastWear=-1; public bool held,returning;public float releasePitch; public int panelBone; public float hoodPitch,hoodProgress; public bool shopOpen; public int nextLatch; public Vector3 hinge; public bool wheelsOff; public int rimTag,rack=-1,tempA=-1,tempB=-1;
        public float loss,entry,elapsed,steady,front,rear,skinF,skinR;
        public int rotorClass;
        public int factoryCorner,cornerRetry,detachedCorner;
        public float trackLF,trackRF,trackLR,trackRR;
        public List<int> extraOff = new List<int>();
    }
    // (1.2) body kits: matched sets of the pieces this car has, fitted in one go for less than one by one - key, name, pieces
    // (slot:key, a|b = the first this car has), the share of the pieces' price paid
    static readonly string[][] BODYKITS = {
        // IV6 1.4. A fifth field limits these matched sets to one stock vehicle.
        new string[] { "iv14sultantour", "Kairo Touring", "bumperf:bmpf2 bumperr:bmpr2 skirts:skirt1 mirrors:mirror2 spoiler:wing2", "0.85", "sultan" },
        new string[] { "iv14sultanspec", "Pier 88 Rally", "bumperf:bmpf1 bumperr:bmpr1 skirts:skirt2 mirrors:mirror1 fenders:arch1 spoiler:wing7", "0.85", "sultan" },
        new string[] { "iv14comettour", "Altstadt Touring", "bumperf:bmpf2 bumperr:bmpr2 skirts:skirt1 mirrors:mirror2 spoiler:wing5", "0.85", "comet" },
        new string[] { "iv14cometspec", "Nordbogen GT", "bumperf:bmpf1 bumperr:bmpr1 skirts:skirt2 mirrors:mirror1 fenders:arch1 spoiler:wing6", "0.85", "comet" },
        new string[] { "iv14sultanrstour", "Kairo RS", "bumperf:bmpf2 bumperr:bmpr2 skirts:skirt1 mirrors:mirror2", "0.85", "sultanrs" },
        new string[] { "iv14sultanrsspec", "Pier 88 Carbon", "bumperf:bmpf1 bumperr:bmpr1 skirts:skirt2 mirrors:mirror1 fenders:arch1", "0.85", "sultanrs" },
        new string[] { "kitworks", "Cup Street", "fenders:arch3 skirts:skirt4 bumperf:bmpf3 bumperr:bmpr3 spoiler:wing5|wing2|wing1 diffuser:diff1 exhaust:exh1", "0.86" },
        new string[] { "kitnord", "GT Twin Plane", "fenders:arch3 skirts:skirt4 bumperf:bmpf3 bumperr:bmpr3 spoiler:wing6 diffuser:diff2 exhaust:exh1", "0.85" },
        new string[] { "kitrs", "Circuit RS Widebody", "fenders:arch4 skirts:skirt5 bumperf:bmpf4 bumperr:bmpr4 spoiler:wing3 hood:hood4 diffuser:diff2 exhaust:exh2", "0.84" },
        new string[] { "kitstreet", "Street Kit", "lip:lip1 skirts:skirt1 spoiler:wing1 diffuser:diff1", "0.85" },
        new string[] { "kitrace", "Race Kit", "lip:lip2 skirts:skirt2 spoiler:wing2 diffuser:diff2 hood:hood2|hood4 mirrors:mirror2 bumperr:bmpr2", "0.85" },
        new string[] { "kitcarbon", "Carbon Kit", "lip:lip3|lip2 skirts:skirt3|skirt2 spoiler:wing3 hood:hood4|hood1|hood3 bumperf:bmpf1 bumperr:bmpr1 mirrors:mirror1 diffuser:diff2", "0.85" },
        new string[] { "kitclub", "Club Sport", "lip:lip2 skirts:skirt1 spoiler:wing4 diffuser:diff1 hood:hood2 exhaust:exh1", "0.83" },
        new string[] { "kitnight", "Midnight", "lip:lip1 skirts:skirt2 spoiler:wing1 bumperf:bmpf2 bumperr:bmpr2 mirrors:mirror2 hood:hood3 exhaust:exh2", "0.84" },
        new string[] { "kitdrift", "Drift Spec", "lip:lip3 skirts:skirt2 spoiler:wing3|wing2 diffuser:diff2 hood:hood2 mirrors:mirror3 exhaust:exh2", "0.81" },
        new string[] { "kittour", "Touring S", "lip:lip1 skirts:skirt1 fenders:arch1 spoiler:wing1 diffuser:diff1 exhaust:exh1", "0.87" },
        new string[] { "kitbay", "Bayside", "lip:lip2 skirts:skirt2 fenders:arch2 bumperf:bmpf2 bumperr:bmpr2 hood:hood2 spoiler:wing3|wing2 diffuser:diff2 exhaust:exh2", "0.82" },
        new string[] { "kitgt", "GT Road", "lip:lip1 skirts:skirt1 spoiler:wing2|wing1 fenders:arch1 hood:hood2 exhaust:exh2 mirrors:mirror1", "0.84" },
        new string[] { "kitlux", "Executive", "lip:lip1 skirts:skirt1 spoiler:wing1 mirrors:mirror3 exhaust:exh1", "0.87" },
        new string[] { "kitv8", "Street Eight", "lip:lip1 skirts:skirt2 hood:hood3|hood2 spoiler:wing1 mirrors:mirror3 exhaust:exh2", "0.86" },
        new string[] { "kitmount", "Hill Climb", "lip:lip2 skirts:skirt1 fenders:arch1 spoiler:wing4|wing2 hood:hood2 exhaust:exh1 diffuser:diff2", "0.83" },
        new string[] { "kitcoast", "Coastal", "skirts:skirt1 fenders:arch1 mirrors:mirror3 exhaust:exh1 bumperr:bmpr2", "0.88" },
        new string[] { "kittime", "Time Attack", "lip:lip3 skirts:skirt3 spoiler:wing3 diffuser:diff2 hood:hood2 exhaust:exh3 mirrors:mirror1", "0.82" } };
    static string SignatureKit(string car) {
        switch(car) {
            case "banshee":case "comet":case "coquette":case "infernus":case "supergt":case "turismo":case "feltzer":return "kitgt";
            case "sultan":case "sultanrs":case "blista":case "futo":case "sentinel":case "uranus":case "chavos":case "feroci":case "stratum":return "kitmount";
            case "buccaneer":case "dukes":case "emperor":case "esperanto":case "faction":case "manana":case "peyote":case "ruiner":case "sabre":case "sabregt":case "stalion":case "vigero":case "virgo":case "voodoo":return "kitv8";
            case "cavalcade":case "habanero":case "huntley":case "landstalker":case "patriot":case "rancher":case "rebla":case "perennial":return "kitcoast";
            default:return "kitlux";
        }
    }
    Dictionary<string, string> KitPieces(List<Slot> cat, string kit)
    {
        Dictionary<string, string> d = new Dictionary<string, string>();
        foreach (string[] k in BODYKITS)
        {
            if (k[0] != kit) continue;
            Slot chassis=cat.Find(t=>t.vehicle!=null);
            string vehicle=chassis==null?"":chassis.vehicle;
            if(k.Length==5 && k[4]!=vehicle) continue;
            string recipe=k[2];
            // Bodywork never adds a ride-height purchase. Keep wheel track independent.
            if(vehicle=="cognoscenti" && kit=="kitlux")
                recipe="lip:lip2 skirts:skirt2 spoiler:wing1 mirrors:mirror3 exhaust:exh2 diffuser:diff1 bumperr:bmpr2";
            foreach (string pc in recipe.Split(' '))
            {
                string[] q = pc.Split(':'); Slot sl = cat.Find(x => x.id == q[0]); if (sl == null) continue;
                foreach (string key in q[1].Split('|')) if (sl.opts.Exists(x => x.key == key)) { d[q[0]] = key; break; }
            }
        }
        return d;
    }
    static readonly string[][] SLOTS = {
        new string[] { "bumperf", "Front Bumper", "Choose the finish on the original front bumper.", "front bumper" },
        new string[] { "bumperr", "Rear Bumper", "Choose the finish on the original rear bumper.", "rear bumper" },
        new string[] { "skirts", "Side Skirts", "Reshape the sills below both doors.", "skirts" },
        new string[] { "fenders", "Fenders", "Press a wider arch into the stock bodywork.", "fenders" },
        new string[] { "spoiler", "Spoilers", "Choose a spoiler fitted to the boot lid.", "spoiler" },
        new string[] { "mirrors", "Mirror Caps", "Change both mirror caps together.", "mirrors" },
        new string[] { "cabin", "Seat Inserts", "Front seat upholstery and colour-matched bolsters.", "cabin" },
        new string[] { "glow", "Underglow", "Preview lighting under both sills and bumpers.", "" },
        new string[] { "graphics", "Liveries", "Full-length graphics cut around the arches and door seams.", "graphics" },
        new string[] { "hood", "Hood", "Carbon, vents and scoops, made on this car's own bonnet.", "hood" },
        new string[] { "rims", "Wheel Design", "Switch between polished and satin faces with Left or Right.", "" },
        new string[] { "weave", "Carbon Finish", "Choose the clear coat for fitted carbon-fibre parts.", "" },
        new string[] { "brakes", "Brake Calipers", "Plain or drilled rotors with matching calipers. Fit custom rims first.", "" },
        new string[] { "rimpaint", "Rim Colour", "Pick a finish or mix red, green and blue from 0 to 255.", "" },
        new string[] { "tyres", "Tyres", "Street, racing, drift and off-road rubber. Goes on custom rims.", "" },
        new string[] { "camber", "Wheel Camber", "Tilt the tops of the wheels inward. Visual alignment only.", "" },
        new string[] { "suspension", "Suspension", "Drops the body over its wheels. As low as this car's arches allow.", "" },
        new string[] { "tint", "Window Tint", "Film on the side and rear glass. The windscreen stays clear.", "" },
    };
    static readonly Dictionary<string, int> PRICE = new Dictionary<string, int> {
        { "art1", 175 }, { "art2", 300 }, { "art3", 225 }, { "art4", 100 },
        { "wing7", 2850 }, { "wing5", 1850 }, { "wing6", 3950 }, { "arch4", 6550 }, { "skirt5", 2650 }, { "bmpf4", 3500 }, { "bmpr4", 2000 }, { "bmpf3", 2100 }, { "bmpr3", 1450 }, { "canvas", 350 }, { "arch3", 5350 }, { "skirt4", 2450 }, { "arch1", 2150 }, { "arch2", 3200 }, { "lip1", 1250 }, { "lip2", 2150 }, { "lip3", 3400 }, { "skirt1", 1500 }, { "skirt2", 2250 }, { "skirt3", 3650 },
        { "wing1", 1150 }, { "wing2", 2450 }, { "wing3", 5250 }, { "wing4", 3980 }, { "diff1", 1750 }, { "diff2", 2900 },
        { "exh1", 750 }, { "exh2", 1150 }, { "exh3", 1650 },
        { "hood1", 4200 }, { "hood2", 2600 }, { "hood3", 3100 }, { "hood4", 5400 }, { "bmpf1", 3800 }, { "bmpf2", 1900 },
        { "bmpr1", 3500 }, { "bmpr2", 1750 }, { "mirror1", 1450 }, { "mirror2", 650 }, { "mirror3", 900 } };
    static readonly Dictionary<string, string> DESC = new Dictionary<string, string> {
        { "art1", "A pair of race numbers with a three-colour flash. Each model has its own number." },
        { "art2", "A cut vinyl city skyline against a striped sunset, on both doors." },
        { "art3", "Four sweeping ribbons on each door, tailored to the car." },
        { "art4", "Twin hood stripes with a fine keyline and driver-side timing marks." },
        { "wing7", "A carbon blade between swept, body-colour supports on the boot lid." },
        { "wing5", "The moulded ducktail follows the curve of the Comet engine lid." },
        { "wing6", "Twin aerofoils mounted on swept supports attached to the Comet engine lid." },
        { "arch4", "Boxed shoulders, exposed hardware and deep wheel lips. Front and rear wheel offsets included." },
        { "bmpf4", "Full-width carbon splitter, intercooler grille, corner vanes and end fences." },
        { "skirt5", "Extended factory sills for the Circuit RS wheel track." },
        { "bmpr4", "A full-width rear bumper with a recessed centre and a curved lower blade." },
        { "bmpf3", "A body-colour air dam and carbon splitter cut to meet the front flares." },
        { "bmpr3", "Shaped to fit the rear arches and leave clearance around the tailpipes." },
        { "arch3", "Smooth front wings and moulded quarters with matching wheel offsets." },
        { "skirt4", "Wide sills formed into the body along the door line." },
        { "arch1", "Rolled wings and quarters shaped around the wheel openings." },
        { "arch2", "Wide carbon flares with individual fasteners at each arch." },
        { "lip1", "Body-colour chin spoiler with a thin satin edge." },
        { "lip2", "Raised outer blades above a flat splitter and satin supports." },
        { "lip3", "Carbon fibre lip with canards on the corners." },
        { "skirt1", "Slim skirts that close the gap between the wheels." },
        { "skirt2", "A deeper profile formed from the original lower panels." },
        { "skirt3", "Sculpted sills with carbon lower blades and turned-up ends." },
        { "wing1", "A low spoiler that follows the trailing edge." },
        { "wing2", "A low wing on short risers." },
        { "wing4", "A curved carbon blade with swept stays and bolted feet." },
        { "wing3", "Tapered carbon aerofoil, compact endplates and twin swept mounts." },
        { "diff1", "A street diffuser under the rear bumper." },
        { "diff2", "A finned race diffuser." },
        { "exh1", "Twin polished tips." }, { "exh2", "One big-bore tip." }, { "exh3", "Four tips, two each side." },
        { "hood1", "The bonnet skinned in carbon fibre weave." },
        { "hood2", "Twin recessed extractors cut through the painted hood." },
        { "hood3", "A raised centre intake with an open throat through the hood." },
        { "hood4", "Carbon weave with twin cutouts and recessed vanes." },
        { "bmpf1", "The front bumper in carbon fibre." }, { "bmpf2", "A satin fascia with carbon corner blades where the bumper has room." },
        { "bmpr1", "The rear bumper in carbon fibre." }, { "bmpr2", "A satin valance with lower carbon accents where the bumper has room." },
        { "mirror1", "Carbon fibre mirror caps." }, { "mirror2", "Satin black mirror caps." }, { "mirror3", "Polished chrome mirror caps." } };
    static readonly string[][] BRAKE = {
        new[]{"street","Street Silver","450","A compact floating caliper with a stainless spring clip.","A3ACB8"},
        new[]{"competition","Competition Red","1150","Four-piston style with a twin bridge and cross bolts.","D90D08"},
        new[]{"endurance","Endurance Gold","1750","Broad six-piston casting with three rounded shoulders.","EE930D"},
        new[]{"club","Club Blue","1375","Open bridge with exposed pad backing and a retaining bar.","145CD8"},
        new[]{"classic","Classic Graphite","950","Low-profile graphite casting with parallel cooling fins.","373B43"},
        new[]{"sprint","Sprint Yellow","1850","Scalloped three-pod front with exposed piston housings.","F8D40B"},
        new[]{"ceramic","Ice White","1650","Two raised banks with a central spine and contrasting fasteners.","E7EAF0"},
        new[]{"gravel","Gravel Copper","1275","Short forged body, rounded shoulders and a cross brace.","BF5324"},
        new[]{"executive","Touring Titanium","750","A larger sliding carrier and anti-rattle spring for heavy sedans.","86837E"},
        new[]{"sport","Sport Silver","990","Two-piece aluminium casting with plain vented rotors.","A2AAB5"} };
    static readonly int[] discKinds={0,2,2,1,0,2,2,1,1,1};
    static int FactoryBrake(string car) {
        switch(car) {
            case "blista": case "chavos": case "dilettante": case "emperor": case "feroci": case "fortune": case "futo": case "habanero": case "hakumai": case "ingot": case "intruder": case "lokus": case "marbella": case "merit": case "perennial": case "pinnacle": case "premier": case "primo": case "solair": case "stratum": case "vincent": case "washington": case "willard": return 0;
            case "buccaneer": case "dukes": case "esperanto": case "faction": case "manana": case "peyote": case "ruiner": case "sabre": case "sabregt": case "stalion": case "uranus": case "vigero": case "virgo": case "voodoo": return 4;
            case "cavalcade": case "huntley": case "landstalker": case "patriot": case "rancher": case "rebla": return 7;
            case "admiral": case "cognoscenti": case "df8": case "oracle": case "pmp600": case "pres": case "schafter": return 8;
            case "banshee": case "comet": case "coquette": case "feltzer": case "infernus": case "sentinel": case "sultan": case "sultanrs": case "supergt": case "turismo": return 9;
            default:return 0;
        }
    }
    static readonly string[][] RIMS = {
        new[]{"five","Monoblock 5","2400"},
        new[]{"split","Split Five","2650"},
        new[]{"mesh","Filigree","4650"},
        new[]{"turbine","Gravel","3400"},
        new[]{"dish","Deep Dish Five","3700"},
        new[]{"multi","Touring 12","2950"},
        new[]{"steel","Retro Eight","900"},
        new[]{"yspoke","Club LM","4200"},
        new[]{"arc","Arco","3600"},
        new[]{"delta","Hexagon","4250"},
        new[]{"rotor","Triad","3850"},
        new[]{"lace","Web","4600"},
        new[]{"vten","Vector Ten","4350"},
        new[]{"fork","Apex V5","4750"},
        new[]{"spider","Spider","4400"},
        new[]{"track","Track LM","3850"},
        new[]{"cross","Cross RS","4800"},
        new[]{"trail","Trail Eight","1400"},
        new[]{"flat","Flat Five","3100"},
        new[]{"sprint","Sprint Y","4400"},
        new[]{"gt","GT Pairs","4100"},
        new[]{"flow","Flow Six","3950"},
        new[]{"flare","Flare","4600"},
        new[]{"flux","Flux","5300"},
        new[]{"cuplip","Cup Five","4000"},
        new[]{"atlas","Atlas","2900"},
        new[]{"block","Block Five","3550"},
        new[]{"rally","Rally Five","3000"},
        new[]{"race","RS Split","4450"},
        new[]{"patrol","Patrol","1300"},
        new[]{"climb","Summit","1850"},
        new[]{"vain","Vanes","3950"},
        new[]{"nova","Nova","4800"},
        new[]{"metro","Metro","3450"},
        new[]{"petal","Rosette","5250"},
        new[]{"pair","Pair Six","3900"},
        new[]{"mono","Mono Y","3450"},
        new[]{"blade","Blade","4300"},
        new[]{"orbit","Orbit","3200"},
        new[]{"prime","Prime","3550"} };
    static readonly int[] RimOrder = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39 };
    static readonly string[][] TYRES = {
        new string[] { "street", "Street", "300", "All-season street tyres. Quiet, comfortable, grippy enough." },
        new string[] { "race", "Racing Semi-Slick", "1600", "Shallow tread and a low sidewall. Made for the track." },
        new string[] { "drift", "Drift", "1250", "A hard compound that lets go when you want it to." },
        new string[] { "off", "Off-Road", "950", "Chunky blocks and a tall sidewall for dirt and kerbs." } };
    readonly List<Fit> fits = new List<Fit>(); readonly Dictionary<int, PartRow> objPart = new Dictionary<int, PartRow>();
    Dictionary<uint, Dictionary<int, string>> profiles; Dictionary<int, string> vanName; readonly Dictionary<long, string> vanSeen = new Dictionary<long, string>();
    readonly Dictionary<string, List<Slot>> catalogue = new Dictionary<string, List<Slot>>();
    // (12-11 evening) the parts' models are GTA IV's only: their img in an episode killed the game at every episode load, so it sits in
    // update\VIModShop\IV\ now and VIMinimap.asi reads vimodshop.ide only in GTA IV. In The Lost and Damned / The Ballad of Gay Tony
    // the shop offers what needs no model of ours (suspension); a bought car's parts are not built there (no 3 s wait per part).
    bool partsChecked, partsHere;
    bool OwnModels()
    {
        if (partsChecked) return partsHere; partsChecked = true;
        PartsLoad(); string m = "vims_rim_fivec_24";
        try { partsHere = m.Length > 0 && Function.Call<bool>("IS_MODEL_IN_CDIMAGE", Hash(m)); } catch { partsHere = false; }
        Log(partsHere ? "parts' models: in this game (" + m + ")" : "parts' models: not in this game (an episode, or VIMinimap.asi / update\\VIModShop\\IV missing) - parts, rims, tyres and tint left out of the shop");
        return partsHere;
    }
    string menuGroup="pro", menuCat, menuPub, hoverLast, hoverDone = "?", camSlot; int menuBack = -1; double fitsNext, menuNext, hoverAt; bool menuDirty;
    Dictionary<string, Dictionary<string, string>> saved; readonly HashSet<int> ownChecked = new HashSet<int>(); double ownNext;
    static string Get(Dictionary<string, string> d, string k) { string v; return d != null && d.TryGetValue(k, out v) && v != null ? v : ""; }
    static void Pub(string key, object v) { try { AppDomain.CurrentDomain.SetData(key, v); } catch { } }
    static object Data(string key) { try { return AppDomain.CurrentDomain.GetData(key); } catch { return null; } }
    static bool Recent(string key, int ms) { object o = Data(key); return o is int && Math.Abs(unchecked(Environment.TickCount - (int)o)) < ms; }
    sealed class Film {
        public readonly string model,stock,key,label,finish;
        public readonly int price,paint,hash;
        public Film(string id,string origin,string option,string title,int cost,int colour,string sheen,int mh) {
            model=id;stock=origin;key=option;label=title;price=cost;paint=colour;finish=sheen;hash=mh;
        }
        public int CoatCost {get{return finish=="matte"?500:finish=="satin"?650:finish=="metallic"?750:finish=="pearl"?1000:finish=="tricoat"?1500:0;}}
        public string CoatLabel {get{return finish=="matte"?"Matte":finish=="satin"?"Satin":finish=="metallic"?"Metallic":finish=="pearl"?"Pearlescent":finish=="tricoat"?"Tri-coat / specialty":"Solid (gloss)";}}
        public string CoatDetail {get{return finish=="satin"?"A soft reflection with a smooth highlight.":finish=="metallic"?"Metallic highlights in direct light.":finish=="pearl"?"A pearlescent clear coat.":finish=="tricoat"?"A layered finish with a deep clear coat.":"A low sheen that softens reflections.";}}
    }
    static readonly Film[] Films=new Film[]{
        new Film("iv6r34","iv6r34","","Factory body",0,-1,"",unchecked((int)0x917E23EE)),
        new Film("iv6r34cw","iv6r34","r34cw","C-West Silver and Blue",5000,112,"",unchecked((int)0x40B920AA)),
        new Film("iv6r34bl","iv6r34","r34blue","Bayside Blue",7000,64,"",unchecked((int)0x7B87978E)),
        new Film("iv6rx7","iv6rx7","","Factory body",0,-1,"",unchecked((int)0x07809DE6)),
        new Film("iv6sup","iv6sup","","Factory body",0,-1,"",unchecked((int)0x9000BBE9)),
        new Film("iv6s2k","iv6s2k","","Factory body",0,-1,"",unchecked((int)0xF23344D4)),
        new Film("iv6s15","iv6s15","","Factory body",0,-1,"",unchecked((int)0xA0D79A5A)),
        new Film("iv6ecl","iv6ecl","","Factory body",0,-1,"",unchecked((int)0xA3B3FAE1)),
        new Film("iv6evo9","iv6evo9","","Factory body",0,-1,"",unchecked((int)0xFF6173DF)),
        new Film("iv6s14","iv6s14","","Factory body",0,-1,"",unchecked((int)0xCF90F7CC)),
        new Film("iv6r33","iv6r33","","Factory body",0,-1,"",unchecked((int)0xCAD11693)),
        new Film("iv6r35","iv6r35","","Factory body",0,-1,"",unchecked((int)0xAF435F78)),
        new Film("iv6brz","iv6brz","","Factory body",0,-1,"",unchecked((int)0xB5F6F3A6)),
        new Film("iv6rx8","iv6rx8","","Factory body",0,-1,"",unchecked((int)0x186A3FB9)),
        new Film("iv6chal","iv6chal","","Factory body",0,-1,"",unchecked((int)0x8A215C1F)),
        new Film("iv6chg","iv6chg","","Factory body",0,-1,"",unchecked((int)0x63A8A015)),
        new Film("iv6z33","iv6z33","","Factory body",0,-1,"",unchecked((int)0x59552979)),
        new Film("iv6ej1","iv6ej1","","Factory body",0,-1,"",unchecked((int)0x2CC72055)),
        new Film("iv6evo7","iv6evo7","","Factory body",0,-1,"",unchecked((int)0x52B49A84)),
        new Film("iv6z33m","iv6z33","z33m","VeilSide Ver. III",5000,112,"",unchecked((int)0x77C52EF6)),
        new Film("iv6ej1m","iv6ej1","ej1m","ViS Racing",5000,112,"",unchecked((int)0xDA8CD64E)),
        new Film("iv6evo7m","iv6evo7","evo7m","DAMD",5000,112,"",unchecked((int)0xD5F861A1)),
        new Film("iv6rx7v","iv6rx7","rx7v","VeilSide C-II",5000,112,"",unchecked((int)0x5E298EBB)),
        new Film("iv6rx7h","iv6rx7","rx7h","VeilSide Fortune",5000,89,"",unchecked((int)0x703D32DE)),
        new Film("iv6rx7j","iv6rx7","rx7j","Julius Versus",5000,112,"",unchecked((int)0x4AF5684B)),
        new Film("iv6supb","iv6sup","supb","Bomex Orange",5000,112,"",unchecked((int)0xC7F914D5)),
        new Film("iv6supv","iv6sup","supv","Versus Motorsport",5000,112,"",unchecked((int)0x368C721E)),
        new Film("iv6s2km","iv6s2k","s2km","Suki's VeilSide",5000,112,"",unchecked((int)0xA81B7936)),
        new Film("iv6s15m","iv6s15","s15m","C-West Mona Lisa",5000,112,"",unchecked((int)0xAAB1854C)),
        new Film("iv6eclm","iv6ecl","eclm","Robocar",5000,112,"",unchecked((int)0x3F353D0B)),
        new Film("iv6evo9m","iv6evo9","evo9m","APR Tokyo Drift",5000,112,"",unchecked((int)0x93FD75C4)),
        new Film("iv6s14m","iv6s14","s14m","Letty's Endless Zeal",5000,112,"",unchecked((int)0x3A93A3BE)),
        new Film("iv6r33m","iv6r33","r33m","Leon's Yellow R33",5000,112,"",unchecked((int)0x87473D32)),
        new Film("iv6r35m","iv6r35","r35m","BenSopra",5000,69,"",unchecked((int)0xF6D81EC6)),
        new Film("iv6brzm","iv6brz","brzm","Rocket Bunny",5000,7,"",unchecked((int)0x16740AFE)),
        new Film("iv6rx8m","iv6rx8","rx8m","VeilSide D1-GT",5000,112,"",unchecked((int)0x705D338E)),
        new Film("iv6chalm","iv6chal","chalm","R/T Shaker",5000,2,"",unchecked((int)0x0C86D528)),
        new Film("iv6chgm","iv6chg","chgm","R/T Supercharged",5000,0,"",unchecked((int)0x3C8F4320)),
        new Film("iv6r34m","iv6r34","","Factory body",0,-1,"matte",unchecked((int)0x39B62575)),
        new Film("iv6r34s","iv6r34","","Factory body",0,-1,"satin",unchecked((int)0x5D30EC6A)),
        new Film("iv6r34t","iv6r34","","Factory body",0,-1,"metallic",unchecked((int)0x2B0C0821)),
        new Film("iv6r34p","iv6r34","","Factory body",0,-1,"pearl",unchecked((int)0x02C0378A)),
        new Film("iv6r34x","iv6r34","","Factory body",0,-1,"tricoat",unchecked((int)0x7E22AE71)),
        new Film("iv6r34cm","iv6r34","r34cw","C-West Silver and Blue",5000,112,"matte",unchecked((int)0xFE371BA3)),
        new Film("iv6r34cs","iv6r34","r34cw","C-West Silver and Blue",5000,112,"satin",unchecked((int)0xFA039338)),
        new Film("iv6r34ct","iv6r34","r34cw","C-West Silver and Blue",5000,112,"metallic",unchecked((int)0x178CCE4A)),
        new Film("iv6r34cp","iv6r34","r34cw","C-West Silver and Blue",5000,112,"pearl",unchecked((int)0xED4579C0)),
        new Film("iv6r34cx","iv6r34","r34cw","C-West Silver and Blue",5000,112,"tricoat",unchecked((int)0x5E725C1C)),
        new Film("iv6r34bm","iv6r34","r34blue","Bayside Blue",7000,64,"matte",unchecked((int)0x89F23463)),
        new Film("iv6r34bs","iv6r34","r34blue","Bayside Blue",7000,64,"satin",unchecked((int)0xFB9A17B1)),
        new Film("iv6r34bt","iv6r34","r34blue","Bayside Blue",7000,64,"metallic",unchecked((int)0x0A02B482)),
        new Film("iv6r34bp","iv6r34","r34blue","Bayside Blue",7000,64,"pearl",unchecked((int)0x329C05B8)),
        new Film("iv6r34bx","iv6r34","r34blue","Bayside Blue",7000,64,"tricoat",unchecked((int)0xC07B2174)),
        new Film("iv6lp","iv6lp","","Factory body",0,-1,"",unchecked((int)0x78BE7972)),
        new Film("iv6fox","iv6fox","","Factory body",0,-1,"",unchecked((int)0xC80BC6E7)),
        new Film("iv6spy","iv6spy","","Factory body",0,-1,"",unchecked((int)0x4F3BE810)),
        new Film("iv6lpm","iv6lp","lpm","Murcielago LP640 F8",5000,132,"",unchecked((int)0xF0C59934)),
        new Film("iv6foxm","iv6fox","foxm","Mustang LX F9",5000,69,"",unchecked((int)0x7DB2D1E7)),
        new Film("iv6spym","iv6spy","spym","Eclipse Spyder Shine Street",5000,112,"",unchecked((int)0xBBA10710)),
        new Film("iv6z33t","iv6z33","z33t","350Z Top Secret",5000,112,"",unchecked((int)0xD5D2EB14)),
        new Film("iv6chgh","iv6chg","chgh","Charger Hellacious F9",5000,112,"",unchecked((int)0x23DD91C9)),
        new Film("iv6f01m","iv6rx7","","Factory body",0,-1,"matte",unchecked((int)0x11A31988)),
        new Film("iv6f01s","iv6rx7","","Factory body",0,-1,"satin",unchecked((int)0xE7C34605)),
        new Film("iv6f01t","iv6rx7","","Factory body",0,-1,"metallic",unchecked((int)0xF743E506)),
        new Film("iv6f01p","iv6rx7","","Factory body",0,-1,"pearl",unchecked((int)0x4A8D0B97)),
        new Film("iv6f01x","iv6rx7","","Factory body",0,-1,"tricoat",unchecked((int)0xDC982FAB)),
        new Film("iv6f02m","iv6sup","","Factory body",0,-1,"matte",unchecked((int)0xFB886FCB)),
        new Film("iv6f02s","iv6sup","","Factory body",0,-1,"satin",unchecked((int)0x024E7D53)),
        new Film("iv6f02t","iv6sup","","Factory body",0,-1,"metallic",unchecked((int)0x5AB3AE20)),
        new Film("iv6f02p","iv6sup","","Factory body",0,-1,"pearl",unchecked((int)0x8BA9900B)),
        new Film("iv6f02x","iv6sup","","Factory body",0,-1,"tricoat",unchecked((int)0x762C650D)),
        new Film("iv6f03m","iv6s2k","","Factory body",0,-1,"matte",unchecked((int)0x79A36F0F)),
        new Film("iv6f03s","iv6s2k","","Factory body",0,-1,"satin",unchecked((int)0x77586A75)),
        new Film("iv6f03t","iv6s2k","","Factory body",0,-1,"metallic",unchecked((int)0xF98BEEDE)),
        new Film("iv6f03p","iv6s2k","","Factory body",0,-1,"pearl",unchecked((int)0x024C805F)),
        new Film("iv6f03x","iv6s2k","","Factory body",0,-1,"tricoat",unchecked((int)0x27184A0E)),
        new Film("iv6f04m","iv6s15","","Factory body",0,-1,"matte",unchecked((int)0xEFE25ABF)),
        new Film("iv6f04s","iv6s15","","Factory body",0,-1,"satin",unchecked((int)0x9793AA1F)),
        new Film("iv6f04t","iv6s15","","Factory body",0,-1,"metallic",unchecked((int)0x4D0C1511)),
        new Film("iv6f04p","iv6s15","","Factory body",0,-1,"pearl",unchecked((int)0x8613871F)),
        new Film("iv6f04x","iv6s15","","Factory body",0,-1,"tricoat",unchecked((int)0x6AC4507D)),
        new Film("iv6f05m","iv6ecl","","Factory body",0,-1,"matte",unchecked((int)0x3FB3746C)),
        new Film("iv6f05s","iv6ecl","","Factory body",0,-1,"satin",unchecked((int)0x389F6640)),
        new Film("iv6f05t","iv6ecl","","Factory body",0,-1,"metallic",unchecked((int)0x604A3595)),
        new Film("iv6f05p","iv6ecl","","Factory body",0,-1,"pearl",unchecked((int)0x0B720BE6)),
        new Film("iv6f05x","iv6ecl","","Factory body",0,-1,"tricoat",unchecked((int)0x026CF9E0)),
        new Film("iv6f06m","iv6evo9","","Factory body",0,-1,"matte",unchecked((int)0x2EF9ED39)),
        new Film("iv6f06s","iv6evo9","","Factory body",0,-1,"satin",unchecked((int)0x52E9B548)),
        new Film("iv6f06t","iv6evo9","","Factory body",0,-1,"metallic",unchecked((int)0x1A4CC40F)),
        new Film("iv6f06p","iv6evo9","","Factory body",0,-1,"pearl",unchecked((int)0x63625639)),
        new Film("iv6f06x","iv6evo9","","Factory body",0,-1,"tricoat",unchecked((int)0xF1A772C5)),
        new Film("iv6f07m","iv6s14","","Factory body",0,-1,"matte",unchecked((int)0xC3D71A55)),
        new Film("iv6f07s","iv6s14","","Factory body",0,-1,"satin",unchecked((int)0x4248976E)),
        new Film("iv6f07t","iv6s14","","Factory body",0,-1,"metallic",unchecked((int)0x791B8517)),
        new Film("iv6f07p","iv6s14","","Factory body",0,-1,"pearl",unchecked((int)0x5413BB04)),
        new Film("iv6f07x","iv6s14","","Factory body",0,-1,"tricoat",unchecked((int)0x9F56D151)),
        new Film("iv6f08m","iv6r33","","Factory body",0,-1,"matte",unchecked((int)0x7BDD896F)),
        new Film("iv6f08s","iv6r33","","Factory body",0,-1,"satin",unchecked((int)0x8F22AFFD)),
        new Film("iv6f08t","iv6r33","","Factory body",0,-1,"metallic",unchecked((int)0xBB0D07D1)),
        new Film("iv6f08p","iv6r33","","Factory body",0,-1,"pearl",unchecked((int)0x81D79567)),
        new Film("iv6f08x","iv6r33","","Factory body",0,-1,"tricoat",unchecked((int)0xEBA76909)),
        new Film("iv6f09m","iv6r35","","Factory body",0,-1,"matte",unchecked((int)0x2191BD09)),
        new Film("iv6f09s","iv6r35","","Factory body",0,-1,"satin",unchecked((int)0x9D7934DE)),
        new Film("iv6f09t","iv6r35","","Factory body",0,-1,"metallic",unchecked((int)0x48B08B4E)),
        new Film("iv6f09p","iv6r35","","Factory body",0,-1,"pearl",unchecked((int)0x90621AB0)),
        new Film("iv6f09x","iv6r35","","Factory body",0,-1,"tricoat",unchecked((int)0x7D9E7525)),
        new Film("iv6f10m","iv6brz","","Factory body",0,-1,"matte",unchecked((int)0x64FC3867)),
        new Film("iv6f10s","iv6brz","","Factory body",0,-1,"satin",unchecked((int)0xF231D2D0)),
        new Film("iv6f10t","iv6brz","","Factory body",0,-1,"metallic",unchecked((int)0xC510788E)),
        new Film("iv6f10p","iv6brz","","Factory body",0,-1,"pearl",unchecked((int)0x7496579F)),
        new Film("iv6f10x","iv6brz","","Factory body",0,-1,"tricoat",unchecked((int)0xE644BAFA)),
        new Film("iv6f11m","iv6rx8","","Factory body",0,-1,"matte",unchecked((int)0xCAA28242)),
        new Film("iv6f11s","iv6rx8","","Factory body",0,-1,"satin",unchecked((int)0xEF404B7D)),
        new Film("iv6f11t","iv6rx8","","Factory body",0,-1,"metallic",unchecked((int)0xA3E2B4BB)),
        new Film("iv6f11p","iv6rx8","","Factory body",0,-1,"pearl",unchecked((int)0x119D903B)),
        new Film("iv6f11x","iv6rx8","","Factory body",0,-1,"tricoat",unchecked((int)0xDCC02675)),
        new Film("iv6f12m","iv6chal","","Factory body",0,-1,"matte",unchecked((int)0x9B7E9E3F)),
        new Film("iv6f12s","iv6chal","","Factory body",0,-1,"satin",unchecked((int)0x29C2BACD)),
        new Film("iv6f12t","iv6chal","","Factory body",0,-1,"metallic",unchecked((int)0x73A6CE94)),
        new Film("iv6f12p","iv6chal","","Factory body",0,-1,"pearl",unchecked((int)0xA8E03906)),
        new Film("iv6f12x","iv6chal","","Factory body",0,-1,"tricoat",unchecked((int)0x1A6F1C2A)),
        new Film("iv6f13m","iv6chg","","Factory body",0,-1,"matte",unchecked((int)0x411AE871)),
        new Film("iv6f13s","iv6chg","","Factory body",0,-1,"satin",unchecked((int)0xE0B6A7A2)),
        new Film("iv6f13t","iv6chg","","Factory body",0,-1,"metallic",unchecked((int)0xBD1CE073)),
        new Film("iv6f13p","iv6chg","","Factory body",0,-1,"pearl",unchecked((int)0xA9AF3994)),
        new Film("iv6f13x","iv6chg","","Factory body",0,-1,"tricoat",unchecked((int)0x17BE95B9)),
        new Film("iv6f14m","iv6z33","","Factory body",0,-1,"matte",unchecked((int)0xA7CDB91D)),
        new Film("iv6f14s","iv6z33","","Factory body",0,-1,"satin",unchecked((int)0x1B1D9FC3)),
        new Film("iv6f14t","iv6z33","","Factory body",0,-1,"metallic",unchecked((int)0x240AB19D)),
        new Film("iv6f14p","iv6z33","","Factory body",0,-1,"pearl",unchecked((int)0xE306AF92)),
        new Film("iv6f14x","iv6z33","","Factory body",0,-1,"tricoat",unchecked((int)0x710DCBA6)),
        new Film("iv6f15m","iv6ej1","","Factory body",0,-1,"matte",unchecked((int)0xCB01FE79)),
        new Film("iv6f15s","iv6ej1","","Factory body",0,-1,"satin",unchecked((int)0xA614349E)),
        new Film("iv6f15t","iv6ej1","","Factory body",0,-1,"metallic",unchecked((int)0x4761F73F)),
        new Film("iv6f15p","iv6ej1","","Factory body",0,-1,"pearl",unchecked((int)0xEC1840A5)),
        new Film("iv6f15x","iv6ej1","","Factory body",0,-1,"tricoat",unchecked((int)0x7E076489)),
        new Film("iv6f16m","iv6evo7","","Factory body",0,-1,"matte",unchecked((int)0x102AE139)),
        new Film("iv6f16s","iv6evo7","","Factory body",0,-1,"satin",unchecked((int)0x81F8C4D3)),
        new Film("iv6f16t","iv6evo7","","Factory body",0,-1,"metallic",unchecked((int)0x8FA36028)),
        new Film("iv6f16p","iv6evo7","","Factory body",0,-1,"pearl",unchecked((int)0xD89EF21E)),
        new Film("iv6f16x","iv6evo7","","Factory body",0,-1,"tricoat",unchecked((int)0x76A7AE3D)),
        new Film("iv6f17m","iv6z33","z33m","VeilSide Ver. III",5000,112,"matte",unchecked((int)0xD6DCEF7A)),
        new Film("iv6f17s","iv6z33","z33m","VeilSide Ver. III",5000,112,"satin",unchecked((int)0xB94D345B)),
        new Film("iv6f17t","iv6z33","z33m","VeilSide Ver. III",5000,112,"metallic",unchecked((int)0x995BF4ED)),
        new Film("iv6f17p","iv6z33","z33m","VeilSide Ver. III",5000,112,"pearl",unchecked((int)0x70212204)),
        new Film("iv6f17x","iv6z33","z33m","VeilSide Ver. III",5000,112,"tricoat",unchecked((int)0x4FF0E218)),
        new Film("iv6f18m","iv6ej1","ej1m","ViS Racing",5000,112,"matte",unchecked((int)0x87C64E72)),
        new Film("iv6f18s","iv6ej1","ej1m","ViS Racing",5000,112,"satin",unchecked((int)0xD0EA60AD)),
        new Film("iv6f18t","iv6ej1","ej1m","ViS Racing",5000,112,"metallic",unchecked((int)0xE151018A)),
        new Film("iv6f18p","iv6ej1","ej1m","ViS Racing",5000,112,"pearl",unchecked((int)0x3A48B378)),
        new Film("iv6f18x","iv6ej1","ej1m","ViS Racing",5000,112,"tricoat",unchecked((int)0x9700ECDB)),
        new Film("iv6f19m","iv6evo7","evo7m","DAMD",5000,112,"matte",unchecked((int)0xEFB69EFD)),
        new Film("iv6f19s","iv6evo7","evo7m","DAMD",5000,112,"satin",unchecked((int)0x10CA6124)),
        new Film("iv6f19t","iv6evo7","evo7m","DAMD",5000,112,"metallic",unchecked((int)0xBF2ABE16)),
        new Film("iv6f19p","iv6evo7","evo7m","DAMD",5000,112,"pearl",unchecked((int)0x4B2855DF)),
        new Film("iv6f19x","iv6evo7","evo7m","DAMD",5000,112,"tricoat",unchecked((int)0x78D4B16B)),
        new Film("iv6f20m","iv6rx7","rx7v","VeilSide C-II",5000,112,"matte",unchecked((int)0x105D1FEF)),
        new Film("iv6f20s","iv6rx7","rx7v","VeilSide C-II",5000,112,"satin",unchecked((int)0x54ADA893)),
        new Film("iv6f20t","iv6rx7","rx7v","VeilSide C-II",5000,112,"metallic",unchecked((int)0x6266C405)),
        new Film("iv6f20p","iv6rx7","rx7v","VeilSide C-II",5000,112,"pearl",unchecked((int)0x475A0DE8)),
        new Film("iv6f20x","iv6rx7","rx7v","VeilSide C-II",5000,112,"tricoat",unchecked((int)0xAB9A566B)),
        new Film("iv6f21m","iv6rx7","rx7h","VeilSide Fortune",5000,89,"matte",unchecked((int)0x5E753B7A)),
        new Film("iv6f21s","iv6rx7","rx7h","VeilSide Fortune",5000,89,"satin",unchecked((int)0x076C8D66)),
        new Film("iv6f21t","iv6rx7","rx7h","VeilSide Fortune",5000,89,"metallic",unchecked((int)0xF1026092)),
        new Film("iv6f21p","iv6rx7","rx7h","VeilSide Fortune",5000,89,"pearl",unchecked((int)0x15BF2A2F)),
        new Film("iv6f21x","iv6rx7","rx7h","VeilSide Fortune",5000,89,"tricoat",unchecked((int)0xBAEC7467)),
        new Film("iv6f22m","iv6rx7","rx7j","Julius Versus",5000,112,"matte",unchecked((int)0x5A9161EE)),
        new Film("iv6f22s","iv6rx7","rx7j","Julius Versus",5000,112,"satin",unchecked((int)0xCC254514)),
        new Film("iv6f22t","iv6rx7","rx7j","Julius Versus",5000,112,"metallic",unchecked((int)0xFDC6A856)),
        new Film("iv6f22p","iv6rx7","rx7j","Julius Versus",5000,112,"pearl",unchecked((int)0x38BC1E44)),
        new Film("iv6f22x","iv6rx7","rx7j","Julius Versus",5000,112,"tricoat",unchecked((int)0x9AB86233)),
        new Film("iv6f23m","iv6sup","supb","Bomex Orange",5000,112,"matte",unchecked((int)0x2151EF64)),
        new Film("iv6f23s","iv6sup","supb","Bomex Orange",5000,112,"satin",unchecked((int)0xC417B4F1)),
        new Film("iv6f23t","iv6sup","supb","Bomex Orange",5000,112,"metallic",unchecked((int)0x9545D752)),
        new Film("iv6f23p","iv6sup","supb","Bomex Orange",5000,112,"pearl",unchecked((int)0xCA414144)),
        new Film("iv6f23x","iv6sup","supb","Bomex Orange",5000,112,"tricoat",unchecked((int)0x3FBAAC51)),
        new Film("iv6f24m","iv6sup","supv","Versus Motorsport",5000,112,"matte",unchecked((int)0xB9CE1D1A)),
        new Film("iv6f24s","iv6sup","supv","Versus Motorsport",5000,112,"satin",unchecked((int)0x83BB30F5)),
        new Film("iv6f24t","iv6sup","supv","Versus Motorsport",5000,112,"metallic",unchecked((int)0x98F95B71)),
        new Film("iv6f24p","iv6sup","supv","Versus Motorsport",5000,112,"pearl",unchecked((int)0xC018A9AB)),
        new Film("iv6f24x","iv6sup","supv","Versus Motorsport",5000,112,"tricoat",unchecked((int)0x379498A5)),
        new Film("iv6f25m","iv6s2k","s2km","Suki's VeilSide",5000,112,"matte",unchecked((int)0x06C7B810)),
        new Film("iv6f25s","iv6s2k","s2km","Suki's VeilSide",5000,112,"satin",unchecked((int)0xD2814F84)),
        new Film("iv6f25t","iv6s2k","s2km","Suki's VeilSide",5000,112,"metallic",unchecked((int)0x7BBDA202)),
        new Film("iv6f25p","iv6s2k","s2km","Suki's VeilSide",5000,112,"pearl",unchecked((int)0x1583D588)),
        new Film("iv6f25x","iv6s2k","s2km","Suki's VeilSide",5000,112,"tricoat",unchecked((int)0x6764F965)),
        new Film("iv6f26m","iv6s15","s15m","C-West Mona Lisa",5000,112,"matte",unchecked((int)0x54B759BE)),
        new Film("iv6f26s","iv6s15","s15m","C-West Mona Lisa",5000,112,"satin",unchecked((int)0xC17EB25B)),
        new Film("iv6f26t","iv6s15","s15m","C-West Mona Lisa",5000,112,"metallic",unchecked((int)0xD3C056DE)),
        new Film("iv6f26p","iv6s15","s15m","C-West Mona Lisa",5000,112,"pearl",unchecked((int)0x8A1AC388)),
        new Film("iv6f26x","iv6s15","s15m","C-West Mona Lisa",5000,112,"tricoat",unchecked((int)0xFE99AC84)),
        new Film("iv6f27m","iv6ecl","eclm","Robocar",5000,112,"matte",unchecked((int)0xCBFD486C)),
        new Film("iv6f27s","iv6ecl","eclm","Robocar",5000,112,"satin",unchecked((int)0x678E7F9C)),
        new Film("iv6f27t","iv6ecl","eclm","Robocar",5000,112,"metallic",unchecked((int)0x50D7522E)),
        new Film("iv6f27p","iv6ecl","eclm","Robocar",5000,112,"pearl",unchecked((int)0x9A7AE574)),
        new Film("iv6f27x","iv6ecl","eclm","Robocar",5000,112,"tricoat",unchecked((int)0x282600C0)),
        new Film("iv6f28m","iv6evo9","evo9m","APR Tokyo Drift",5000,112,"matte",unchecked((int)0x30068D25)),
        new Film("iv6f28s","iv6evo9","evo9m","APR Tokyo Drift",5000,112,"satin",unchecked((int)0xDE0AE933)),
        new Film("iv6f28t","iv6evo9","evo9m","APR Tokyo Drift",5000,112,"metallic",unchecked((int)0xCAD8C2CF)),
        new Film("iv6f28p","iv6evo9","evo9m","APR Tokyo Drift",5000,112,"pearl",unchecked((int)0xA3197345)),
        new Film("iv6f28x","iv6evo9","evo9m","APR Tokyo Drift",5000,112,"tricoat",unchecked((int)0xF3B01471)),
        new Film("iv6f29m","iv6s14","s14m","Letty's Endless Zeal",5000,112,"matte",unchecked((int)0x988EDF50)),
        new Film("iv6f29s","iv6s14","s14m","Letty's Endless Zeal",5000,112,"satin",unchecked((int)0xEB3A04B1)),
        new Film("iv6f29t","iv6s14","s14m","Letty's Endless Zeal",5000,112,"metallic",unchecked((int)0xFC70A71E)),
        new Film("iv6f29p","iv6s14","s14m","Letty's Endless Zeal",5000,112,"pearl",unchecked((int)0xC2013240)),
        new Film("iv6f29x","iv6s14","s14m","Letty's Endless Zeal",5000,112,"tricoat",unchecked((int)0x336C150C)),
        new Film("iv6f30m","iv6r33","r33m","Leon's Yellow R33",5000,112,"matte",unchecked((int)0x1F6DA45C)),
        new Film("iv6f30s","iv6r33","r33m","Leon's Yellow R33",5000,112,"satin",unchecked((int)0x93C40D0F)),
        new Film("iv6f30t","iv6r33","r33m","Leon's Yellow R33",5000,112,"metallic",unchecked((int)0x9DFE2183)),
        new Film("iv6f30p","iv6r33","r33m","Leon's Yellow R33",5000,112,"pearl",unchecked((int)0x6716B3B5)),
        new Film("iv6f30x","iv6r33","r33m","Leon's Yellow R33",5000,112,"tricoat",unchecked((int)0x617FA897)),
        new Film("iv6f31m","iv6r35","r35m","BenSopra",5000,69,"matte",unchecked((int)0x2F784111)),
        new Film("iv6f31s","iv6r35","r35m","BenSopra",5000,69,"satin",unchecked((int)0x9B0C9840)),
        new Film("iv6f31t","iv6r35","r35m","BenSopra",5000,69,"metallic",unchecked((int)0xCD887D37)),
        new Film("iv6f31p","iv6r35","r35m","BenSopra",5000,69,"pearl",unchecked((int)0x868CEF41)),
        new Film("iv6f31x","iv6r35","r35m","BenSopra",5000,69,"tricoat",unchecked((int)0xBB4058BF)),
        new Film("iv6f32m","iv6brz","brzm","Rocket Bunny",5000,7,"matte",unchecked((int)0xBE03E3CE)),
        new Film("iv6f32s","iv6brz","brzm","Rocket Bunny",5000,7,"satin",unchecked((int)0xDA529C6B)),
        new Film("iv6f32t","iv6brz","brzm","Rocket Bunny",5000,7,"metallic",unchecked((int)0x489CF8FE)),
        new Film("iv6f32p","iv6brz","brzm","Rocket Bunny",5000,7,"pearl",unchecked((int)0xAA95BCF2)),
        new Film("iv6f32x","iv6brz","brzm","Rocket Bunny",5000,7,"tricoat",unchecked((int)0x80DA6980)),
        new Film("iv6f33m","iv6rx8","rx8m","VeilSide D1-GT",5000,112,"matte",unchecked((int)0xEF7C3A86)),
        new Film("iv6f33s","iv6rx8","rx8m","VeilSide D1-GT",5000,112,"satin",unchecked((int)0xFB6FD265)),
        new Film("iv6f33t","iv6rx8","rx8m","VeilSide D1-GT",5000,112,"metallic",unchecked((int)0xAD3FB606)),
        new Film("iv6f33p","iv6rx8","rx8m","VeilSide D1-GT",5000,112,"pearl",unchecked((int)0xFDA856DE)),
        new Film("iv6f33x","iv6rx8","rx8m","VeilSide D1-GT",5000,112,"tricoat",unchecked((int)0x649024A8)),
        new Film("iv6f34m","iv6chal","chalm","R/T Shaker",5000,2,"matte",unchecked((int)0x3F00E816)),
        new Film("iv6f34s","iv6chal","chalm","R/T Shaker",5000,2,"satin",unchecked((int)0xA903BC22)),
        new Film("iv6f34t","iv6chal","chalm","R/T Shaker",5000,2,"metallic",unchecked((int)0xF730D877)),
        new Film("iv6f34p","iv6chal","chalm","R/T Shaker",5000,2,"pearl",unchecked((int)0x30624AD9)),
        new Film("iv6f34x","iv6chal","chalm","R/T Shaker",5000,2,"tricoat",unchecked((int)0x66B1377E)),
        new Film("iv6f35m","iv6chg","chgm","R/T Supercharged",5000,0,"matte",unchecked((int)0xE5573164)),
        new Film("iv6f35s","iv6chg","chgm","R/T Supercharged",5000,0,"satin",unchecked((int)0x7AEBDC93)),
        new Film("iv6f35t","iv6chg","chgm","R/T Supercharged",5000,0,"metallic",unchecked((int)0x88B8782C)),
        new Film("iv6f35p","iv6chg","chgm","R/T Supercharged",5000,0,"pearl",unchecked((int)0x4216EAE2)),
        new Film("iv6f35x","iv6chg","chgm","R/T Supercharged",5000,0,"tricoat",unchecked((int)0x09A379E8)),
        new Film("iv6f36m","iv6lp","","Factory body",0,-1,"matte",unchecked((int)0xFB4F5108)),
        new Film("iv6f36s","iv6lp","","Factory body",0,-1,"satin",unchecked((int)0x5EDF982B)),
        new Film("iv6f36t","iv6lp","","Factory body",0,-1,"metallic",unchecked((int)0x711D3CA6)),
        new Film("iv6f36p","iv6lp","","Factory body",0,-1,"pearl",unchecked((int)0xB137BCDA)),
        new Film("iv6f36x","iv6lp","","Factory body",0,-1,"tricoat",unchecked((int)0x156F8574)),
        new Film("iv6f37m","iv6fox","","Factory body",0,-1,"matte",unchecked((int)0xD215847D)),
        new Film("iv6f37s","iv6fox","","Factory body",0,-1,"satin",unchecked((int)0xF2FEC603)),
        new Film("iv6f37t","iv6fox","","Factory body",0,-1,"metallic",unchecked((int)0xE16922D8)),
        new Film("iv6f37p","iv6fox","","Factory body",0,-1,"pearl",unchecked((int)0xBFB45FBB)),
        new Film("iv6f37x","iv6fox","","Factory body",0,-1,"tricoat",unchecked((int)0x2A54B4AE)),
        new Film("iv6f39m","iv6spy","","Factory body",0,-1,"matte",unchecked((int)0x5F0F179A)),
        new Film("iv6f39s","iv6spy","","Factory body",0,-1,"satin",unchecked((int)0x7BC65108)),
        new Film("iv6f39t","iv6spy","","Factory body",0,-1,"metallic",unchecked((int)0x90757A66)),
        new Film("iv6f39p","iv6spy","","Factory body",0,-1,"pearl",unchecked((int)0xB74CC814)),
        new Film("iv6f39x","iv6spy","","Factory body",0,-1,"tricoat",unchecked((int)0x069DE6A9)),
        new Film("iv6f40m","iv6lp","lpm","Murcielago LP640 F8 Matte",5000,132,"matte",unchecked((int)0xA1DC53F0)),
        new Film("iv6f40s","iv6lp","lpm","Murcielago LP640 F8 Satin",5000,132,"satin",unchecked((int)0x7CFE8A35)),
        new Film("iv6f40t","iv6lp","lpm","Murcielago LP640 F8 Metallic",5000,132,"metallic",unchecked((int)0x3D3E8AAA)),
        new Film("iv6f40p","iv6lp","lpm","Murcielago LP640 F8 Pearl",5000,132,"pearl",unchecked((int)0x472B9E8C)),
        new Film("iv6f40x","iv6lp","lpm","Murcielago LP640 F8 Tricoat",5000,132,"tricoat",unchecked((int)0xF2037439)),
        new Film("iv6f41m","iv6fox","foxm","Mustang LX F9 Matte",5000,69,"matte",unchecked((int)0x644B5E93)),
        new Film("iv6f41s","iv6fox","foxm","Mustang LX F9 Satin",5000,69,"satin",unchecked((int)0x2ABEEB7B)),
        new Film("iv6f41t","iv6fox","foxm","Mustang LX F9 Metallic",5000,69,"metallic",unchecked((int)0xA79FE503)),
        new Film("iv6f41p","iv6fox","foxm","Mustang LX F9 Pearl",5000,69,"pearl",unchecked((int)0xC0BF1741)),
        new Film("iv6f41x","iv6fox","foxm","Mustang LX F9 Tricoat",5000,69,"tricoat",unchecked((int)0x72C9FB54)),
        new Film("iv6f43m","iv6spy","spym","Eclipse Spyder Shine Street Matte",5000,112,"matte",unchecked((int)0x4E5EA31A)),
        new Film("iv6f43s","iv6spy","spym","Eclipse Spyder Shine Street Satin",5000,112,"satin",unchecked((int)0x6FDDE618)),
        new Film("iv6f43t","iv6spy","spym","Eclipse Spyder Shine Street Metallic",5000,112,"metallic",unchecked((int)0xD2CCABF8)),
        new Film("iv6f43p","iv6spy","spym","Eclipse Spyder Shine Street Pearl",5000,112,"pearl",unchecked((int)0x19E43A26)),
        new Film("iv6f43x","iv6spy","spym","Eclipse Spyder Shine Street Tricoat",5000,112,"tricoat",unchecked((int)0x8FF6A64D)),
        new Film("iv6f44m","iv6z33","z33t","350Z Top Secret Matte",5000,112,"matte",unchecked((int)0x370002F9)),
        new Film("iv6f44s","iv6z33","z33t","350Z Top Secret Satin",5000,112,"satin",unchecked((int)0xD444BD88)),
        new Film("iv6f44t","iv6z33","z33t","350Z Top Secret Metallic",5000,112,"metallic",unchecked((int)0xC6D6A26C)),
        new Film("iv6f44p","iv6z33","z33t","350Z Top Secret Pearl",5000,112,"pearl",unchecked((int)0x2362DBBF)),
        new Film("iv6f44x","iv6z33","z33t","350Z Top Secret Tricoat",5000,112,"tricoat",unchecked((int)0x83AF9C1F)),
        new Film("iv6f45m","iv6chg","chgh","Charger Hellacious F9 Matte",5000,112,"matte",unchecked((int)0xF390EFBC)),
        new Film("iv6f45s","iv6chg","chgh","Charger Hellacious F9 Satin",5000,112,"satin",unchecked((int)0xD033A902)),
        new Film("iv6f45t","iv6chg","chgh","Charger Hellacious F9 Metallic",5000,112,"metallic",unchecked((int)0x783A7911)),
        new Film("iv6f45p","iv6chg","chgh","Charger Hellacious F9 Pearl",5000,112,"pearl",unchecked((int)0x372376E4)),
        new Film("iv6f45x","iv6chg","chgh","Charger Hellacious F9 Tricoat",5000,112,"tricoat",unchecked((int)0xB137EB0F)),
    };
    static Film Variant(string id){return Array.Find(Films,m=>m.model==id);}
    static Film Variant(int hash){return Array.Find(Films,m=>m.hash==hash);}
    static int FilmCost(Film from,Film to){
        if(from==null || to==null || from.stock!=to.stock || from.model==to.model)return -1;
        if(from.key==to.key)return from.finish==to.finish?-1:to.CoatCost;
        return from.finish==to.finish?to.price:-1;
    }
    static Film FilmTarget(Film from,string slot,string key){
        if(from==null || (slot!="movie" && slot!="finish"))return null;
        string kit=slot=="movie"?key:from.key;
        string coat=slot=="finish"?key:from.finish;
        return Array.Find(Films,m=>m.stock==from.stock && m.key==kit && m.finish==coat);
    }

    bool Listed(Film m) {
        try {return m!=null && Function.Call<bool>("IS_MODEL_IN_CDIMAGE",Hash(m.model));}
        catch {return false;}
    }
    List<Slot> FilmMenu(Film from) {
        List<Slot> options=new List<Slot>();
        if(!Listed(Variant(from.stock)))return options;
        Slot slot=new Slot{id="movie",vehicle=from.model,label="Movie body kits",desc="Register this car and repair damage before changing the body."};
        foreach(Film m in Films)if(m.stock==from.stock && m.finish==from.finish && m.key!="" && Listed(m))
            slot.opts.Add(new Opt{key=m.key,label=m.label,price=m.price,desc="Complete body conversion. Returning to stock is free. Each new conversion costs the listed price."});
        if((slot.opts.Count>0 || from.key!="") && Listed(FilmTarget(from,"movie","")))options.Add(slot);
        Slot coat=new Slot{id="finish",vehicle=from.model,label="Paint finish",desc="Adjust the sheen without changing your body kit or paint colour."};
        foreach(Film m in Films)if(m.stock==from.stock && m.key==from.key && m.finish!="" && Listed(m))
            coat.opts.Add(new Opt{key=m.finish,label=m.CoatLabel,price=m.CoatCost,desc=m.CoatDetail});
        if(coat.opts.Count>0 && Listed(FilmTarget(from,"finish","")))options.Add(coat);
        return options;
    }
    void FilmNote(string text) {
        Log("movie: "+text);
        try {var note=Data("VI.Waink.FilmNote") as Action<string>; if(note!=null)note(text);} catch {}
    }
    static bool AtWheel(Ped me,Vehicle v) {
        return me!=null && me.Exists() && v!=null && v.Exists() && me.isInVehicle() && me.CurrentVehicle==v && v.GetPedOnSeat(VehicleSeat.Driver)==me;
    }
    string FilmLock(Vehicle v) {
        try {
            if(GarageId(v)<=0)return "Register this car first";
            if(!AtWheel(Player.Character,v) || Math.Abs(v.Speed)>.3f || Player.WantedLevel>0)return "Stop in the shop as driver";
            if(v.Health<1000 || v.EngineHealth<999.99f || Function.Call<float>("GET_PETROL_TANK_HEALTH",v)<999.99f)return "Repair this car first";
            foreach(int door in new int[]{0,1,4,5})if(Function.Call<bool>("IS_CAR_DOOR_DAMAGED",v,door))return "Repair this car first";
            foreach(int tyre in new int[]{0,1,4,5})if(Function.Call<bool>("IS_CAR_TYRE_BURST",v,tyre))return "Repair this car first";
            foreach(int window in new int[]{0,1})if(!Function.Call<bool>("IS_VEH_WINDOW_INTACT",v,window))return "Repair this car first";
            int seats=Math.Min(8,(int)v.PassengerSeats);
            for(int i=0;i<seats;i++)if(!Function.Call<bool>("IS_CAR_PASSENGER_SEAT_FREE",v,i))return "Passengers must leave first";
            if(Data("VI.Garage.Film")==null || Data("VI.Waink.Film")==null)return "Workshop integration unavailable";
            return "";
        } catch(Exception e){Log("movie: inspection "+e.Message);return "Vehicle inspection failed";}
    }
    void FilmStatus() {
        Ped me=Player.Character;
        if(!me.isInVehicle()){Log("movie QA: outside");return;}
        Vehicle v=me.CurrentVehicle;
        Log("movie QA: model="+v.Model.Hash.ToString("X8")+" profile="+VanillaOf(v)+" gid="+GarageId(v)+" driver="+AtWheel(me,v)+" cash="+Player.Money+" hp="+v.Health+" lock="+FilmLock(v));
    }
    static void ParkFilm(Vehicle vehicle,bool hidden) {
        vehicle.FreezePosition=hidden;
        Function.Call("SET_CAR_COLLISION",vehicle,!hidden);
        Function.Call("SET_CAR_VISIBLE",vehicle,!hidden);
    }
    readonly List<Vehicle> retiredFilms=new List<Vehicle>();
    void DropFilm(Vehicle v) {
        if(v==null)return;
        try {
            if(!v.Exists())return;
            if(AtWheel(Player.Character,v) || GarageId(v)>0)return;
            ParkFilm(v,true);
            v.Delete();
            if(!v.Exists())return;
        } catch(Exception ex){Log("movie cleanup: "+ex.Message);}
        if(!retiredFilms.Contains(v))retiredFilms.Add(v);
    }
    void RetireFilms(){
        if(retiredFilms.Count==0)return;
        Vehicle[] old=retiredFilms.ToArray();retiredFilms.Clear();
        foreach(Vehicle v in old)DropFilm(v);
    }
    bool converting;
    void ConvertFilm(Vehicle old,string model,string slot,string key) {
        Film from=Variant(model);
        Film to=FilmTarget(from,slot,key);
        int cost=FilmCost(from,to);
        if(converting || cost<0 || !Listed(to) || (key!="" && cost==0))return;
        Func<Vehicle,Vehicle,bool> bay=Data("VI.Waink.Film") as Func<Vehicle,Vehicle,bool>;
        Func<Vehicle,Vehicle,int,int,int,bool> commit=Data("VI.Garage.Film") as Func<Vehicle,Vehicle,int,int,int,bool>;
        Action<Vehicle,Vehicle> fuel=Data("VI.Fuel.Film") as Action<Vehicle,Vehicle>;
        int gid=GarageId(old),who=CurChar(),h=Hash(to.model);
        string reason=FilmLock(old);
        if(reason!=""){FilmNote(reason);return;}
        if(bay==null || commit==null || !bay(old,null) || Player.Money<cost){FilmNote("Check funds and workshop access");return;}
        Ped me=Player.Character;
        Vehicle candidate=null;bool hidden=false,switched=false,done=false;
        converting=true;
        try {
            if(!Load(h))throw new Exception("model failed to stream");
            if(!AtWheel(me,old) || CurChar()!=who || GarageId(old)!=gid || !bay(old,null) ||
               VanillaOf(old)!=from.model || FilmLock(old)!="" || Player.Money<cost)
                throw new Exception("shop or car changed");
            Vector3 point=old.Position;
            candidate=World.CreateVehicle(new Model(h),point-new Vector3(0f,0f,8f));
            if(candidate==null || !candidate.Exists() || candidate==old)throw new Exception("vehicle creation failed");
            ParkFilm(candidate,true);
            if(candidate.Model.Hash!=h || VanillaOf(candidate)!=to.model)throw new Exception("model fingerprint mismatch");
            Function.Call("SET_CAR_AS_MISSION_CAR",candidate);
            GTA.Native.Pointer dirt=typeof(float);
            Function.Call("GET_VEHICLE_DIRT_LEVEL",old,dirt);
            Function.Call("SET_VEHICLE_DIRT_LEVEL",candidate,(float)dirt);
            if(slot=="movie" && to.paint>=0)Function.Call("CHANGE_CAR_COLOUR",candidate,to.paint,to.paint);
            if(fuel!=null)fuel(old,candidate);
            candidate.Heading=old.Heading;
            candidate.Position=point;
            if(candidate.Position.DistanceTo(point)>.25f)throw new Exception("incorrect placement");
            hidden=true;ParkFilm(old,true);
            ParkFilm(candidate,false);
            me.WarpIntoVehicle(candidate,VehicleSeat.Driver);
            if(!AtWheel(me,candidate) || !bay(old,candidate))throw new Exception("driver or shop transfer failed");
            switched=true;
            if(CurChar()!=who || !commit(old,candidate,gid,Hash(from.stock),cost))throw new Exception("purchase rejected");
            done=true;
            if(car==old){testSpawn=false;car=candidate;carModel=to.model;}
            shopFit=null;
            RefitMovie(old,candidate,to.model);
            DropFilm(old);
            menuDirty=true;menuPub=null;hoverDone="?";camSlot=null;
            Log("movie: committed "+from.model+" -> "+to.model+" gid="+gid+" price="+cost+" cash="+Player.Money);
            FilmNote((slot=="movie"?to.label:to.CoatLabel+" finish")+" fitted");
        } catch(Exception e){Log("movie: "+e.Message);if(!done)FilmNote("Kit unavailable. No charge.");}
        finally {
            if(!done && hidden){
                try {ParkFilm(candidate,true);}catch{}
                try {ParkFilm(old,false);if(!AtWheel(me,old))me.WarpIntoVehicle(old,VehicleSeat.Driver);}catch(Exception ex){Log("movie: driver rollback "+ex.Message);}
                if(switched)try{bay(candidate,old);}catch{}
            }
            if(!done && candidate!=old)DropFilm(candidate);
            try{Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",h);}catch{}
            converting=false;
        }
    }

    static bool IsMovie(string name) {Film m=Variant(name);return m!=null && m.key!="";}
    static string FilmRoot(string name) {
        Film m=Variant(name);
        if(m==null || m.finish=="")return name;
        Film root=FilmTarget(m,"finish","");
        return root==null?name:root.model;
    }
    void FilmWheel(string name) {
        if(wheelRows.ContainsKey(name))return;
        WheelRow wheel=FilmWheelSpec(name);
        if(wheel!=null)wheelRows[name]=wheel;
    }
    static WheelRow FilmWheelSpec(string name) {
        WheelRow wheel=null;
        switch(FilmRoot(name)) {
            case "iv6r34":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.780674f,y=1.427691f,z=-0.303511f,rx=-0.793130f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6r34cw":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.781189f,y=1.427691f,z=-0.303511f,rx=-0.792983f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6r34bl":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.781266f,y=1.427691f,z=-0.303511f,rx=-0.793215f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6rx7":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.792566f,y=1.427691f,z=-0.303511f,rx=-0.798915f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6sup":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.832640f,y=1.427691f,z=-0.303511f,rx=-0.829036f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6s2k":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.750977f,y=1.427691f,z=-0.303511f,rx=-0.790453f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6s15":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.776484f,y=1.427691f,z=-0.303511f,rx=-0.788725f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6ecl":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.799548f,y=1.427691f,z=-0.303511f,rx=-0.800630f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6evo9":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.815790f,y=1.427691f,z=-0.303511f,rx=-0.811690f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6s14":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.803717f,y=1.427691f,z=-0.303511f,rx=-0.796926f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6r33":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.772399f,y=1.427691f,z=-0.303511f,rx=-0.767350f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6r35":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.795722f,y=1.427691f,z=-0.303511f,rx=-0.814440f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6brz":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.815922f,y=1.427691f,z=-0.303511f,rx=-0.815435f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6rx8":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.776605f,y=1.427691f,z=-0.303511f,rx=-0.777599f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6chal":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.756704f,y=1.427691f,z=-0.303511f,rx=-0.754768f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6chg":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.783524f,y=1.427691f,z=-0.303511f,rx=-0.792520f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6z33":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.763856f,y=1.427691f,z=-0.303511f,rx=-0.783416f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6ej1":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.767816f,y=1.427691f,z=-0.303511f,rx=-0.767710f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6evo7":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.767335f,y=1.427691f,z=-0.303511f,rx=-0.785062f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6z33m":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.820970f,y=1.427691f,z=-0.303511f,rx=-0.839534f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6ej1m":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.769794f,y=1.427691f,z=-0.303511f,rx=-0.767598f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6evo7m":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.767851f,y=1.427691f,z=-0.303511f,rx=-0.783589f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6rx7v":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.794970f,y=1.427691f,z=-0.303511f,rx=-0.800335f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6rx7h":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.838332f,y=1.427691f,z=-0.303511f,rx=-0.906844f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6rx7j":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.843255f,y=1.427691f,z=-0.303511f,rx=-0.848093f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6supb":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.830666f,y=1.427691f,z=-0.303511f,rx=-0.828703f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6supv":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.830383f,y=1.427691f,z=-0.303511f,rx=-0.845657f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6s2km":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.750653f,y=1.427691f,z=-0.303511f,rx=-0.807805f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6s15m":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.775407f,y=1.427691f,z=-0.303511f,rx=-0.787689f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6eclm":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.787486f,y=1.427691f,z=-0.303511f,rx=-0.795817f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6evo9m":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.784135f,y=1.427691f,z=-0.303511f,rx=-0.809518f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6s14m":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.774938f,y=1.427691f,z=-0.303511f,rx=-0.788961f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6r33m":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.780056f,y=1.427691f,z=-0.303511f,rx=-0.796206f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6r35m":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.859504f,y=1.427691f,z=-0.303511f,rx=-0.893545f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6brzm":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.860139f,y=1.427691f,z=-0.303511f,rx=-0.896654f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6rx8m":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.775232f,y=1.427691f,z=-0.303511f,rx=-0.776245f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6chalm":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.758550f,y=1.427691f,z=-0.303511f,rx=-0.757506f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6chgm":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.780660f,y=1.427691f,z=-0.303511f,rx=-0.792874f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6lp":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.833878f,y=1.427691f,z=-0.303511f,rx=-0.907405f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6fox":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.796661f,y=1.427691f,z=-0.303511f,rx=-0.809004f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6spy":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.825224f,y=1.427691f,z=-0.303511f,rx=-0.822621f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6lpm":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.845077f,y=1.427691f,z=-0.303511f,rx=-0.928635f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6foxm":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.795862f,y=1.427691f,z=-0.303511f,rx=-0.808216f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6spym":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.824848f,y=1.427691f,z=-0.303511f,rx=-0.822620f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6z33t":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.840055f,y=1.427691f,z=-0.303511f,rx=-0.831432f,ry=-1.296782f,rz=-0.303511f};break;
            case "iv6chgh":wheel=new WheelRow{bones=new int[]{40,38,43,39},hubs=new int[]{24,44,52,51},measured=true,outer=.34f,width=.24f,rim=.26f,x=-0.791751f,y=1.427691f,z=-0.303511f,rx=-0.822810f,ry=-1.296782f,rz=-0.303511f};break;
        }
        return wheel;
    }
    // Use the same measurements as the rim fitter, including finish variants.
    static float[] FilmLightFit(int modelHash) {
        Film film=Variant(modelHash);
        if(film==null)return null;
        WheelRow w=FilmWheelSpec(film.model);
        if(w==null || !w.measured)return null;
        return new float[]{Math.Abs(w.x),w.y,w.z,Math.Abs(w.rx),w.ry,w.rz,w.outer,w.width};
    }
    static readonly string[] WheelSlots={"diameter","profile","section","offset"};
    static bool SizeSlot(string id){return Array.IndexOf(WheelSlots,id)>=0;}
    static string Baseline(string slot){
        return slot=="diameter"?"20.5 in / 520 mm":slot=="profile"?"680 mm tyre":slot=="section"?"240 mm width":"Original track";
    }
    static void WheelOptions(List<Slot> list,string name) {
        Slot rubber=new Slot{id="tyres",vehicle=name,label="Tyre tread",desc="Special treads fit the standard rim with 680 x 240 or 700 x 260 mm tyres."};
        foreach(string[] spec in TYRES)rubber.opts.Add(new Opt{key=spec[0],label=spec[1],price=spec[0]=="street"?0:int.Parse(spec[2]),desc=spec[1]+" tread. Visual change only."});
        list.Add(rubber);
        foreach(string id in WheelSlots){
            Slot s=new Slot{id=id,vehicle=name};
            if(id=="diameter"){
                s.label="Rim diameter";s.desc="Select matching rims and tyre beads while keeping the rolling diameter.";
                s.opts.Add(new Opt{key="d48",label="18.9 in / 480 mm",price=800,desc="Smaller rims with more tyre sidewall."});
                s.opts.Add(new Opt{key="d56",label="22.0 in / 560 mm",price=1250,desc="Larger rims with less tyre sidewall."});
            }else if(id=="profile"){
                s.label="Tyre profile";s.desc="Choose your tyre diameter without changing the selected rim.";
                s.opts.Add(new Opt{key="t70",label="700 mm tyre",price=480,desc="Add 10 mm of sidewall above and below the rim. Check wheel arch clearance."});
            }else if(id=="section"){
                s.label="Tyre width";s.desc="Choose a tread width for all four wheels.";
                s.opts.Add(new Opt{key="w26",label="260 mm width",price=570,desc="Wider shoulders extend 10 mm on either side of each wheel."});
            }else{
                s.label="Wheel fitment";s.desc="Move both left and right wheels outwards. Check arch clearance before buying.";
                s.opts.Add(new Opt{key="o5",label="5 mm spacer",price=300,desc="Move both axles out 5 mm per side."});
                s.opts.Add(new Opt{key="o10",label="10 mm spacer",price=450,desc="Move both axles out 10 mm per side."});
            }
            list.Add(s);
        }
    }
    static string SizeKey(Dictionary<string,string> d){
        return Get(d,"diameter")+"."+Get(d,"profile")+"."+Get(d,"section")+"."+Get(d,"offset");
    }
    static int RimCm(Dictionary<string,string> d){
        string size=Get(d,"diameter");return size=="d48"?24:size=="d56"?28:26;
    }
    static string Radial(Dictionary<string,string> d){
        int bead=RimCm(d),r=Get(d,"profile")=="t70"?35:34,w=Get(d,"section")=="w26"?26:24;
        string kind=Get(d,"tyres");if(kind=="")kind="street";
        if(bead==26 && ((r==34 && w==24)||(r==35 && w==26)))return "vims_ty_"+kind+"_"+r+"_"+w;
        if(kind!="street")return "";
        return "vims_ty_street_"+(bead==24?"a":bead==26?"b":"c")+r+w;
    }
    bool WheelSpacing(Fit f,string code) {
        float m=code=="o10"?.010f:code=="o5"?.005f:0f;
        if(f.trackLF==m && f.trackRF==m && f.trackLR==m && f.trackRR==m)return true;
        WheelRow setup;
        if(!wheelRows.TryGetValue(f.car,out setup))return false;
        short[] axle=new short[8];
        for(int i=0;i<4;i++){axle[i]=(short)setup.bones[i];axle[i+4]=(short)setup.hubs[i];}
        short[] keep={24,25,26,36,37,38,39,40,43,44,51,52};
        // Imported wheel bones already carry their authored camber. Apply only the additional track width.
        int ok=MM_CarTrack(f.h,0f,keep,keep.Length,53,axle,0f,m,m);
        if(ok<=0)return false;
        f.trackLF=f.trackRF=f.trackLR=f.trackRR=m;
        return true;
    }


    static void FilmLightMenu(List<Slot> list,string name) {
        string[] colours=Data("VI.Drive.Glow") as string[];
        Slot old=list.Find(x=>x.id=="glow");
        if(colours==null || colours.Length==0 || Data("VI.Drive.Fit")==null){
            if(old!=null)list.Remove(old);
            return;
        }
        if(old!=null && old.opts.Count==colours.Length && old.opts.TrueForAll(x=>Array.IndexOf(colours,x.label)>=0))return;
        if(old!=null)list.Remove(old);
        Slot glow=new Slot{id="glow",vehicle=name,label="Underglow",desc="Preview lighting under both sills and bumpers."};
        for(int j=0;j<colours.Length;j++)glow.opts.Add(new Opt{key="n"+j,label=colours[j],price=1000,desc="Preview the light on the garage floor. Choose Stock to remove the kit."});
        list.Add(glow);
    }
    List<Slot> StyleMenu(Film item) {
        bool movieEquipped=item.key!="";
        string name=item.model;
        List<Slot> prior;
        if(catalogue.TryGetValue(name,out prior)){FilmLightMenu(prior,name);return prior;}
        List<Slot> list=FilmMenu(item);
        FilmLightMenu(list,name);
        if(movieEquipped)list.RemoveAll(x=>x.id=="movie");
        PartsLoad();WheelsLoad();FilmWheel(name);
        bool own=OwnModels();
        if(own && wheelRows.ContainsKey(name)) {
            Slot rims=new Slot{id="rims",vehicle=name,label="Rims",desc="Choose the wheel design and switch between satin black and chrome."};
            foreach(string fin in new[]{"c","b"})foreach(int pos in RimOrder) {
                string[] spec=RIMS[pos];
                rims.opts.Add(new Opt{key=spec[0]+fin,label=spec[1]+(fin=="c"?" Chrome":" Satin Black"),
                    price=int.Parse(spec[2])+(fin=="c"?650:0),desc=spec[1]+(fin=="c"?" in polished chrome.":" in satin black.")});
            }
            list.Add(rims);
            Slot ink=new Slot{id="rimpaint",vehicle=name,label="Rim colour",desc="Choose a powder coat or mix your own RGB colour for custom rims."};
            foreach(string[] sw in SWATCHES)ink.opts.Add(new Opt{key=sw[0],label=sw[1],price=650,desc="Powder coat the faces on all four custom wheels."});
            list.Add(ink);WheelOptions(list,name);
        }
        if(FilmTag(name)>=0) {
            Slot tint=new Slot{id="tint",vehicle=name,label="Window tint",desc="Choose how dark the glass looks."};
            foreach(string[] t in TINTS)tint.opts.Add(new Opt{key=t[0],label=t[1],price=int.Parse(t[2]),desc=t[1]+" film for the windows."});
            list.Add(tint);
        }
        if(movieEquipped)list.Add(new Slot{id="restore",vehicle=name,label="Restore factory car",desc="Remove the movie kit and its installed accessories. Restores the previous factory colour."});
        catalogue[name]=list;
        return list;
    }
    bool FilmStyleApply(Fit f,Dictionary<string,string> want) {
        if(Variant(f.car)==null)return true;
        string tint=Get(want,"tint"),rim=Get(want,"rims");
        if(rim!="") {
            List<int> objects;
            if(!f.wheelsOff || f.rack<0 || !f.objs.TryGetValue("wheels",out objects) || objects.Count!=16 || !objects.TrueForAll(Alive))return false;
            if(Get(want,"rimpaint")!="" && f.rimTag==0)return false;
        }
        if(FilmTag(f.car)>=0){
            string prior=Get(f.shown,"tint");
            if(tint==prior)return true;
            if(!PushTint(f,tint,true)){PushTint(f,prior,true);return false;}
            f.shown["tint"]=tint;
        } else if(tint!="")return false;
        return true;
    }
    string[] FilmSettings(Vehicle v) {
        try{
            var read=Data("VI.Garage.Style") as Func<Vehicle,string[]>;
            return read==null?null:read(v);
        }catch{return null;}
    }
    void RestoreStyle(Fit f) {
        NeutralPreview(f.v,-1);
        string[] values=FilmSettings(f.v);
        if(values==null || (values.Length!=3 && values.Length!=8))return;
        List<Slot> options=Catalogue(f.car);
        string[] names={"rims","rimpaint","tint","diameter","profile","section","offset","tyres"};
        for(int i=0;i<values.Length;i++) {
            string key=names[i];
            string value=SavedFit(options.Find(s=>s.id==key),values[i]);
            if(value!="" && ((key!="rimpaint" && !SizeSlot(key)) || Get(f.bought,"rims")!=""))f.bought[key]=value;
        }
    }
    bool StyleReady(Vehicle v,string car,int gid) {
        var bay=Data("VI.Waink.Film") as Func<Vehicle,Vehicle,bool>;
        return gid>0 && GarageId(v)==gid && AtWheel(Player.Character,v) && VanillaOf(v)==car &&
            !converting && FilmLock(v)=="" && FilmSettings(v)!=null && bay!=null && bay(v,null);
    }
    void BuyStyle(Fit f,string slot,string key,int price,Dictionary<string,string> target) {
        var commit=Data("VI.Garage.StyleCommit") as Func<Vehicle,int,string,string,int,bool>;
        Vehicle v=f.v;
        int id=f.gid,who=CurChar();
        bool saved=false;
        try{
            if(!StyleReady(v,f.car,id) || commit==null || Player.Money<price){FilmNote("Check registration, repairs and funds");return;}
            if(!Show(f,target) || !StyleReady(v,f.car,id) || CurChar()!=who || !commit(v,id,slot,key,price)){
                FilmNote("Could not fit this option. No charge.");return;
            }
            saved=true;f.bought=target;
            if(slot=="rimpaint" && IsRgb(key))mixer=Convert.ToInt32(key,16);
            Log("movie: style "+slot+"="+(key==""?"stock":key)+" model="+f.car+" gid="+id+" price="+price+" cash="+Player.Money);
            FilmNote("Selection fitted");
        }catch(Exception e){Log("movie: style failed "+e.Message);}
        finally{if(!saved)Show(f,f.bought);}
    }
    void ClearMovieFit(Fit f) {
        if(f==null)return;
        try{
            if(f.v!=null && f.v.Exists()) {
                ReleaseTint(f);
                WheelsStock(f);
            } else ReleaseRims(f);
        }catch{}
        foreach(string key in new List<string>(f.objs.Keys))try{DropSlot(f,key);}catch{}
        fits.Remove(f);
        if(shopFit==f)shopFit=null;
    }
    void RefitMovie(Vehicle old,Vehicle v,string name) {
        try{
            ClearMovieFit(FitOf(old));
            if(Variant(name)==null)return;
            Fit now=FitMake(v,name);
            shopFit=now;
            if(now.bought.Count>0 && !Show(now,now.bought))Log("movie: streamed accessories queued for retry");
        }catch(Exception e){Log("movie: accessory reload "+e.Message);}
    }
    void MoviePaintReset(Vehicle v,Film movie) {
        var commit=Data("VI.Garage.StyleCommit") as Func<Vehicle,int,string,string,int,bool>;
        int id=GarageId(v);
        if(movie==null || movie.key=="" || movie.paint<0 || !StyleReady(v,movie.model,id) || commit==null)return;
        GTA.Native.Pointer a=typeof(int),b=typeof(int);
        Function.Call("GET_CAR_COLOURS",v,a,b);
        int colour=movie.paint;
        if((int)a==colour && (int)b==colour && !NeutralSaved(v)){FilmNote("Original movie colour installed");return;}
        bool saved=false;
        try{
            Function.Call("CHANGE_CAR_COLOUR",v,colour,colour);
            saved=commit(v,id,"reset",colour.ToString(),0);
            if(saved){NeutralPreview(v,-1);FilmNote("Original movie colour restored");Log("movie: reset colour "+colour+" gid="+id);}
        }finally {
            if(!saved)Function.Call("CHANGE_CAR_COLOUR",v,(int)a,(int)b);
        }
    }

    static int FilmTag(string name) {
        switch(name) {
            case "iv6r34cw":return 40247;
            case "iv6r34bl":return 40237;
            case "iv6z33m":return 40274;
            case "iv6ej1m":return 40010;
            case "iv6evo7m":return 40012;
            case "iv6rx7v":return 40259;
            case "iv6rx7h":return 40257;
            case "iv6rx7j":return 40258;
            case "iv6supb":return 40271;
            case "iv6supv":return 40272;
            case "iv6s2km":return 40267;
            case "iv6s15m":return 40265;
            case "iv6eclm":return 40008;
            case "iv6evo9m":return 40014;
            case "iv6s14m":return 40263;
            case "iv6r33m":return 40235;
            case "iv6r35m":return 40255;
            case "iv6brzm":return 40001;
            case "iv6rx8m":return 40261;
            case "iv6chalm":return 40003;
            case "iv6chgm":return 40006;
            case "iv6r34cm":return 40243;
            case "iv6r34cs":return 40245;
            case "iv6r34ct":return 40246;
            case "iv6r34cp":return 40244;
            case "iv6r34cx":return 40248;
            case "iv6r34bm":return 40238;
            case "iv6r34bs":return 40240;
            case "iv6r34bt":return 40241;
            case "iv6r34bp":return 40239;
            case "iv6r34bx":return 40242;
            case "iv6lpm":return 40233;
            case "iv6foxm":return 40231;
            case "iv6spym":return 40269;
            case "iv6z33t":return 40275;
            case "iv6chgh":return 40005;
            case "iv6f17m":return 40095;
            case "iv6f17s":return 40097;
            case "iv6f17t":return 40098;
            case "iv6f17p":return 40096;
            case "iv6f17x":return 40099;
            case "iv6f18m":return 40100;
            case "iv6f18s":return 40102;
            case "iv6f18t":return 40103;
            case "iv6f18p":return 40101;
            case "iv6f18x":return 40104;
            case "iv6f19m":return 40105;
            case "iv6f19s":return 40107;
            case "iv6f19t":return 40108;
            case "iv6f19p":return 40106;
            case "iv6f19x":return 40109;
            case "iv6f20m":return 40110;
            case "iv6f20s":return 40112;
            case "iv6f20t":return 40113;
            case "iv6f20p":return 40111;
            case "iv6f20x":return 40114;
            case "iv6f21m":return 40115;
            case "iv6f21s":return 40117;
            case "iv6f21t":return 40118;
            case "iv6f21p":return 40116;
            case "iv6f21x":return 40119;
            case "iv6f22m":return 40120;
            case "iv6f22s":return 40122;
            case "iv6f22t":return 40123;
            case "iv6f22p":return 40121;
            case "iv6f22x":return 40124;
            case "iv6f23m":return 40125;
            case "iv6f23s":return 40127;
            case "iv6f23t":return 40128;
            case "iv6f23p":return 40126;
            case "iv6f23x":return 40129;
            case "iv6f24m":return 40130;
            case "iv6f24s":return 40132;
            case "iv6f24t":return 40133;
            case "iv6f24p":return 40131;
            case "iv6f24x":return 40134;
            case "iv6f25m":return 40135;
            case "iv6f25s":return 40137;
            case "iv6f25t":return 40138;
            case "iv6f25p":return 40136;
            case "iv6f25x":return 40139;
            case "iv6f26m":return 40140;
            case "iv6f26s":return 40142;
            case "iv6f26t":return 40143;
            case "iv6f26p":return 40141;
            case "iv6f26x":return 40144;
            case "iv6f27m":return 40145;
            case "iv6f27s":return 40147;
            case "iv6f27t":return 40148;
            case "iv6f27p":return 40146;
            case "iv6f27x":return 40149;
            case "iv6f28m":return 40150;
            case "iv6f28s":return 40152;
            case "iv6f28t":return 40153;
            case "iv6f28p":return 40151;
            case "iv6f28x":return 40154;
            case "iv6f29m":return 40155;
            case "iv6f29s":return 40157;
            case "iv6f29t":return 40158;
            case "iv6f29p":return 40156;
            case "iv6f29x":return 40159;
            case "iv6f30m":return 40160;
            case "iv6f30s":return 40162;
            case "iv6f30t":return 40163;
            case "iv6f30p":return 40161;
            case "iv6f30x":return 40164;
            case "iv6f31m":return 40165;
            case "iv6f31s":return 40167;
            case "iv6f31t":return 40168;
            case "iv6f31p":return 40166;
            case "iv6f31x":return 40169;
            case "iv6f32m":return 40170;
            case "iv6f32s":return 40172;
            case "iv6f32t":return 40173;
            case "iv6f32p":return 40171;
            case "iv6f32x":return 40174;
            case "iv6f33m":return 40175;
            case "iv6f33s":return 40177;
            case "iv6f33t":return 40178;
            case "iv6f33p":return 40176;
            case "iv6f33x":return 40179;
            case "iv6f34m":return 40180;
            case "iv6f34s":return 40182;
            case "iv6f34t":return 40183;
            case "iv6f34p":return 40181;
            case "iv6f34x":return 40184;
            case "iv6f35m":return 40185;
            case "iv6f35s":return 40187;
            case "iv6f35t":return 40188;
            case "iv6f35p":return 40186;
            case "iv6f35x":return 40189;
            case "iv6f40m":return 40205;
            case "iv6f40s":return 40207;
            case "iv6f40t":return 40208;
            case "iv6f40p":return 40206;
            case "iv6f40x":return 40209;
            case "iv6f41m":return 40210;
            case "iv6f41s":return 40212;
            case "iv6f41t":return 40213;
            case "iv6f41p":return 40211;
            case "iv6f41x":return 40214;
            case "iv6f43m":return 40215;
            case "iv6f43s":return 40217;
            case "iv6f43t":return 40218;
            case "iv6f43p":return 40216;
            case "iv6f43x":return 40219;
            case "iv6f44m":return 40220;
            case "iv6f44s":return 40222;
            case "iv6f44t":return 40223;
            case "iv6f44p":return 40221;
            case "iv6f44x":return 40224;
            case "iv6f45m":return 40225;
            case "iv6f45s":return 40227;
            case "iv6f45t":return 40228;
            case "iv6f45p":return 40226;
            case "iv6f45x":return 40229;
        }
        return -1;
    }
    bool PushTint(Fit f,string key,bool report) {
        int id=FilmTag(f.car);
        if(id<0)return key=="";
        float[] value=key==""?new[]{.07f,.10f,.12f,.18f}:TintOf(key);
        if(value==null)return false;
        int code=MM_PartTint(id,value[0],value[1],value[2],value[3]);
        if(report)Log("movie: tint "+f.car+" tag="+id+" key="+(key==""?"stock":key)+" result="+code);
        return code==1;
    }
    void ReleaseTint(Fit old) {
        ReleaseNeutral(old);
        if(!IsMovie(old.car) || Get(old.shown,"tint")=="")return;
        try{
            Fit other=fits.Find(x=>x!=old && x.car==old.car && x.v!=null && x.v.Exists());
            PushTint(old,other==null?"":Get(other.shown,"tint"),true);
        }catch{}
    }
    void MaintainStyle(Fit f) {
        if(NeutralId(f.car)>0 && f.v!=neutralPreview)NeutralPreview(f.v,-1);
        if(Variant(f.car)==null)return;
        string live=Get(f.shown,"tint");
        if((f!=shopFit || !Recent("VI.ModShop.Open",400) || (Data("VI.ModShop.Hover") as string ?? "").StartsWith("cat ")) && (live!=Get(f.bought,"tint") || Get(f.shown,"wheelFace")!=Get(f.bought,"rims") || SizeKey(f.shown)!=SizeKey(f.bought))) {
            Show(f,f.bought);
            return;
        }
        if(live=="")return;
        Vehicle driver=null;
        try{if(Player.Character.isInVehicle())driver=Player.Character.CurrentVehicle;}catch{}
        if(f.v!=driver && fits.Exists(x=>x.car==f.car && (x==shopFit || x.v==driver)))return;
        PushTint(f,live,false);
    }

    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)]
    static extern int MM_FilmPaint(int id,int on);
    Vehicle neutralPreview;
    static int NeutralId(string name){
        switch(name){
            case "iv6r34cw":return 43247;
            case "iv6z33m":return 43274;
            case "iv6evo7m":return 43012;
            case "iv6rx7v":return 43259;
            case "iv6rx7j":return 43258;
            case "iv6supb":return 43271;
            case "iv6supv":return 43272;
            case "iv6s2km":return 43267;
            case "iv6s15m":return 43265;
            case "iv6eclm":return 43008;
            case "iv6evo9m":return 43014;
            case "iv6s14m":return 43263;
            case "iv6r33m":return 43235;
            case "iv6rx8m":return 43261;
            case "iv6r34cm":return 43243;
            case "iv6r34cs":return 43245;
            case "iv6r34ct":return 43246;
            case "iv6r34cp":return 43244;
            case "iv6r34cx":return 43248;
            case "iv6spym":return 43269;
            case "iv6z33t":return 43275;
            case "iv6chgh":return 43005;
            case "iv6f17m":return 43095;
            case "iv6f17s":return 43097;
            case "iv6f17t":return 43098;
            case "iv6f17p":return 43096;
            case "iv6f17x":return 43099;
            case "iv6f19m":return 43105;
            case "iv6f19s":return 43107;
            case "iv6f19t":return 43108;
            case "iv6f19p":return 43106;
            case "iv6f19x":return 43109;
            case "iv6f20m":return 43110;
            case "iv6f20s":return 43112;
            case "iv6f20t":return 43113;
            case "iv6f20p":return 43111;
            case "iv6f20x":return 43114;
            case "iv6f22m":return 43120;
            case "iv6f22s":return 43122;
            case "iv6f22t":return 43123;
            case "iv6f22p":return 43121;
            case "iv6f22x":return 43124;
            case "iv6f23m":return 43125;
            case "iv6f23s":return 43127;
            case "iv6f23t":return 43128;
            case "iv6f23p":return 43126;
            case "iv6f23x":return 43129;
            case "iv6f24m":return 43130;
            case "iv6f24s":return 43132;
            case "iv6f24t":return 43133;
            case "iv6f24p":return 43131;
            case "iv6f24x":return 43134;
            case "iv6f25m":return 43135;
            case "iv6f25s":return 43137;
            case "iv6f25t":return 43138;
            case "iv6f25p":return 43136;
            case "iv6f25x":return 43139;
            case "iv6f26m":return 43140;
            case "iv6f26s":return 43142;
            case "iv6f26t":return 43143;
            case "iv6f26p":return 43141;
            case "iv6f26x":return 43144;
            case "iv6f27m":return 43145;
            case "iv6f27s":return 43147;
            case "iv6f27t":return 43148;
            case "iv6f27p":return 43146;
            case "iv6f27x":return 43149;
            case "iv6f28m":return 43150;
            case "iv6f28s":return 43152;
            case "iv6f28t":return 43153;
            case "iv6f28p":return 43151;
            case "iv6f28x":return 43154;
            case "iv6f29m":return 43155;
            case "iv6f29s":return 43157;
            case "iv6f29t":return 43158;
            case "iv6f29p":return 43156;
            case "iv6f29x":return 43159;
            case "iv6f30m":return 43160;
            case "iv6f30s":return 43162;
            case "iv6f30t":return 43163;
            case "iv6f30p":return 43161;
            case "iv6f30x":return 43164;
            case "iv6f33m":return 43175;
            case "iv6f33s":return 43177;
            case "iv6f33t":return 43178;
            case "iv6f33p":return 43176;
            case "iv6f33x":return 43179;
            case "iv6f43m":return 43215;
            case "iv6f43s":return 43217;
            case "iv6f43t":return 43218;
            case "iv6f43p":return 43216;
            case "iv6f43x":return 43219;
            case "iv6f44m":return 43220;
            case "iv6f44s":return 43222;
            case "iv6f44t":return 43223;
            case "iv6f44p":return 43221;
            case "iv6f44x":return 43224;
            case "iv6f45m":return 43225;
            case "iv6f45s":return 43227;
            case "iv6f45t":return 43228;
            case "iv6f45p":return 43226;
            case "iv6f45x":return 43229;
        }
        return -1;
    }
    bool NeutralSaved(Vehicle v){
        try {
            var custom=Data("VI.Garage.CustomPaint") as Func<Vehicle,bool>;
            return custom!=null && custom(v);
        }catch{return false;}
    }
    int NeutralStatus(Vehicle v){
        int id=NeutralId(VanillaOf(v));
        if(id<0)return -1;
        try{return MM_FilmPaint(id,v==neutralPreview || NeutralSaved(v)?1:0);}
        catch{return -2;}
    }
    bool NeutralPreview(Vehicle v,int mode){
        if(v==null || !v.Exists())return false;
        string name=VanillaOf(v);
        int id=NeutralId(name);
        if(id<0)return true;
        if(mode==1)neutralPreview=v;
        else if(neutralPreview==v)neutralPreview=null;
        bool saved=NeutralSaved(v);
        int on=mode==1 || saved?1:0;
        try{
            int state=MM_FilmPaint(id,on);
            if(mode==1)Log("movie: neutral "+name+" id="+id+" enabled="+on+" result="+state);
            return state==1;
        }catch(Exception e){if(mode==1)Log("movie: paint overlay unavailable "+e.Message);return false;}
    }
    void ReleaseNeutral(Fit old){
        int id=NeutralId(old.car);
        if(id<0)return;
        if(neutralPreview==old.v)neutralPreview=null;
        try{
            Fit other=fits.Find(f=>f!=old && f.car==old.car && f.v!=null && f.v.Exists());
            if(other!=null)NeutralPreview(other.v,-1);
            else MM_FilmPaint(id,0);
        }catch{}
    }

    void VanLoad()
    {
        if (profiles != null) return; profiles = new Dictionary<uint, Dictionary<int, string>>(); vanName = new Dictionary<int, string>();
        try
        {
            foreach (string ln in File.ReadAllLines(Path.Combine(dir, "scripts\\VIModShop.cars")))
            {
                if (ln.Length == 0 || ln[0] == '#') continue; string[] c = ln.Split(new char[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries); if (c.Length < 2) continue;
                if(c.Length!=4)continue;
                if(Variant(c[0])!=null) {
                    if(c[2]!="addon" || !((c[0]=="iv6r34" && c[1]=="4EEB94D1" && c[3]=="53") || (c[0]=="iv6r34cw" && c[1]=="D242BE87" && c[3]=="53") || (c[0]=="iv6r34bl" && c[1]=="2E253C38" && c[3]=="53") || (c[0]=="iv6rx7" && c[1]=="F14F5C9A" && c[3]=="53") || (c[0]=="iv6sup" && c[1]=="5C5A8413" && c[3]=="53") || (c[0]=="iv6s2k" && c[1]=="E822512A" && c[3]=="53") || (c[0]=="iv6s15" && c[1]=="DC3A0E79" && c[3]=="53") || (c[0]=="iv6ecl" && c[1]=="5DCDE06D" && c[3]=="53") || (c[0]=="iv6evo9" && c[1]=="102899F8" && c[3]=="53") || (c[0]=="iv6s14" && c[1]=="67C92F51" && c[3]=="53") || (c[0]=="iv6r33" && c[1]=="AA6C232E" && c[3]=="53") || (c[0]=="iv6r35" && c[1]=="3E0469C3" && c[3]=="53") || (c[0]=="iv6brz" && c[1]=="B36838FD" && c[3]=="53") || (c[0]=="iv6rx8" && c[1]=="9610DBA2" && c[3]=="53") || (c[0]=="iv6chal" && c[1]=="F01DD4E1" && c[3]=="53") || (c[0]=="iv6chg" && c[1]=="FA549677" && c[3]=="53") || (c[0]=="iv6z33" && c[1]=="96503A68" && c[3]=="53") || (c[0]=="iv6ej1" && c[1]=="15A7CAB8" && c[3]=="53") || (c[0]=="iv6evo7" && c[1]=="7684BC55" && c[3]=="53") || (c[0]=="iv6z33m" && c[1]=="D8F57A16" && c[3]=="53") || (c[0]=="iv6ej1m" && c[1]=="BAC5EF87" && c[3]=="53") || (c[0]=="iv6evo7m" && c[1]=="F03FF161" && c[3]=="53") || (c[0]=="iv6rx7v" && c[1]=="1D7EEC73" && c[3]=="53") || (c[0]=="iv6rx7h" && c[1]=="1ED030CB" && c[3]=="53") || (c[0]=="iv6rx7j" && c[1]=="7A1B2524" && c[3]=="53") || (c[0]=="iv6supb" && c[1]=="D382FD0E" && c[3]=="53") || (c[0]=="iv6supv" && c[1]=="C4E1DA53" && c[3]=="53") || (c[0]=="iv6s2km" && c[1]=="D6208F07" && c[3]=="53") || (c[0]=="iv6s15m" && c[1]=="388052DC" && c[3]=="53") || (c[0]=="iv6eclm" && c[1]=="B0EADB95" && c[3]=="53") || (c[0]=="iv6evo9m" && c[1]=="D1EEB5A1" && c[3]=="53") || (c[0]=="iv6s14m" && c[1]=="A0CF345F" && c[3]=="53") || (c[0]=="iv6r33m" && c[1]=="A1BD5E7B" && c[3]=="53") || (c[0]=="iv6r35m" && c[1]=="5F252411" && c[3]=="53") || (c[0]=="iv6brzm" && c[1]=="5DCE9AB6" && c[3]=="53") || (c[0]=="iv6rx8m" && c[1]=="E6026170" && c[3]=="53") || (c[0]=="iv6chalm" && c[1]=="4B5D36A8" && c[3]=="53") || (c[0]=="iv6chgm" && c[1]=="39C3328B" && c[3]=="53") || (c[0]=="iv6r34m" && c[1]=="4EEB94D1" && c[3]=="53") || (c[0]=="iv6r34s" && c[1]=="4EEB94D1" && c[3]=="53") || (c[0]=="iv6r34t" && c[1]=="4EEB94D1" && c[3]=="53") || (c[0]=="iv6r34p" && c[1]=="4EEB94D1" && c[3]=="53") || (c[0]=="iv6r34x" && c[1]=="4EEB94D1" && c[3]=="53") || (c[0]=="iv6r34cm" && c[1]=="D242BE87" && c[3]=="53") || (c[0]=="iv6r34cs" && c[1]=="D242BE87" && c[3]=="53") || (c[0]=="iv6r34ct" && c[1]=="D242BE87" && c[3]=="53") || (c[0]=="iv6r34cp" && c[1]=="D242BE87" && c[3]=="53") || (c[0]=="iv6r34cx" && c[1]=="D242BE87" && c[3]=="53") || (c[0]=="iv6r34bm" && c[1]=="2E253C38" && c[3]=="53") || (c[0]=="iv6r34bs" && c[1]=="2E253C38" && c[3]=="53") || (c[0]=="iv6r34bt" && c[1]=="2E253C38" && c[3]=="53") || (c[0]=="iv6r34bp" && c[1]=="2E253C38" && c[3]=="53") || (c[0]=="iv6r34bx" && c[1]=="2E253C38" && c[3]=="53") || (c[0]=="iv6lp" && c[1]=="B2A2EEF0" && c[3]=="53") || (c[0]=="iv6fox" && c[1]=="154DCA56" && c[3]=="53") || (c[0]=="iv6spy" && c[1]=="6D121198" && c[3]=="53") || (c[0]=="iv6lpm" && c[1]=="301A6582" && c[3]=="53") || (c[0]=="iv6foxm" && c[1]=="CDF1A020" && c[3]=="53") || (c[0]=="iv6spym" && c[1]=="808EFD9E" && c[3]=="53") || (c[0]=="iv6z33t" && c[1]=="81DB69E2" && c[3]=="53") || (c[0]=="iv6chgh" && c[1]=="F76D109E" && c[3]=="53") || (c[0]=="iv6f01m" && c[1]=="F14F5C9A" && c[3]=="53") || (c[0]=="iv6f01s" && c[1]=="F14F5C9A" && c[3]=="53") || (c[0]=="iv6f01t" && c[1]=="F14F5C9A" && c[3]=="53") || (c[0]=="iv6f01p" && c[1]=="F14F5C9A" && c[3]=="53") || (c[0]=="iv6f01x" && c[1]=="F14F5C9A" && c[3]=="53") || (c[0]=="iv6f02m" && c[1]=="5C5A8413" && c[3]=="53") || (c[0]=="iv6f02s" && c[1]=="5C5A8413" && c[3]=="53") || (c[0]=="iv6f02t" && c[1]=="5C5A8413" && c[3]=="53") || (c[0]=="iv6f02p" && c[1]=="5C5A8413" && c[3]=="53") || (c[0]=="iv6f02x" && c[1]=="5C5A8413" && c[3]=="53") || (c[0]=="iv6f03m" && c[1]=="E822512A" && c[3]=="53") || (c[0]=="iv6f03s" && c[1]=="E822512A" && c[3]=="53") || (c[0]=="iv6f03t" && c[1]=="E822512A" && c[3]=="53") || (c[0]=="iv6f03p" && c[1]=="E822512A" && c[3]=="53") || (c[0]=="iv6f03x" && c[1]=="E822512A" && c[3]=="53") || (c[0]=="iv6f04m" && c[1]=="DC3A0E79" && c[3]=="53") || (c[0]=="iv6f04s" && c[1]=="DC3A0E79" && c[3]=="53") || (c[0]=="iv6f04t" && c[1]=="DC3A0E79" && c[3]=="53") || (c[0]=="iv6f04p" && c[1]=="DC3A0E79" && c[3]=="53") || (c[0]=="iv6f04x" && c[1]=="DC3A0E79" && c[3]=="53") || (c[0]=="iv6f05m" && c[1]=="5DCDE06D" && c[3]=="53") || (c[0]=="iv6f05s" && c[1]=="5DCDE06D" && c[3]=="53") || (c[0]=="iv6f05t" && c[1]=="5DCDE06D" && c[3]=="53") || (c[0]=="iv6f05p" && c[1]=="5DCDE06D" && c[3]=="53") || (c[0]=="iv6f05x" && c[1]=="5DCDE06D" && c[3]=="53") || (c[0]=="iv6f06m" && c[1]=="102899F8" && c[3]=="53") || (c[0]=="iv6f06s" && c[1]=="102899F8" && c[3]=="53") || (c[0]=="iv6f06t" && c[1]=="102899F8" && c[3]=="53") || (c[0]=="iv6f06p" && c[1]=="102899F8" && c[3]=="53") || (c[0]=="iv6f06x" && c[1]=="102899F8" && c[3]=="53") || (c[0]=="iv6f07m" && c[1]=="67C92F51" && c[3]=="53") || (c[0]=="iv6f07s" && c[1]=="67C92F51" && c[3]=="53") || (c[0]=="iv6f07t" && c[1]=="67C92F51" && c[3]=="53") || (c[0]=="iv6f07p" && c[1]=="67C92F51" && c[3]=="53") || (c[0]=="iv6f07x" && c[1]=="67C92F51" && c[3]=="53") || (c[0]=="iv6f08m" && c[1]=="AA6C232E" && c[3]=="53") || (c[0]=="iv6f08s" && c[1]=="AA6C232E" && c[3]=="53") || (c[0]=="iv6f08t" && c[1]=="AA6C232E" && c[3]=="53") || (c[0]=="iv6f08p" && c[1]=="AA6C232E" && c[3]=="53") || (c[0]=="iv6f08x" && c[1]=="AA6C232E" && c[3]=="53") || (c[0]=="iv6f09m" && c[1]=="3E0469C3" && c[3]=="53") || (c[0]=="iv6f09s" && c[1]=="3E0469C3" && c[3]=="53") || (c[0]=="iv6f09t" && c[1]=="3E0469C3" && c[3]=="53") || (c[0]=="iv6f09p" && c[1]=="3E0469C3" && c[3]=="53") || (c[0]=="iv6f09x" && c[1]=="3E0469C3" && c[3]=="53") || (c[0]=="iv6f10m" && c[1]=="B36838FD" && c[3]=="53") || (c[0]=="iv6f10s" && c[1]=="B36838FD" && c[3]=="53") || (c[0]=="iv6f10t" && c[1]=="B36838FD" && c[3]=="53") || (c[0]=="iv6f10p" && c[1]=="B36838FD" && c[3]=="53") || (c[0]=="iv6f10x" && c[1]=="B36838FD" && c[3]=="53") || (c[0]=="iv6f11m" && c[1]=="9610DBA2" && c[3]=="53") || (c[0]=="iv6f11s" && c[1]=="9610DBA2" && c[3]=="53") || (c[0]=="iv6f11t" && c[1]=="9610DBA2" && c[3]=="53") || (c[0]=="iv6f11p" && c[1]=="9610DBA2" && c[3]=="53") || (c[0]=="iv6f11x" && c[1]=="9610DBA2" && c[3]=="53") || (c[0]=="iv6f12m" && c[1]=="F01DD4E1" && c[3]=="53") || (c[0]=="iv6f12s" && c[1]=="F01DD4E1" && c[3]=="53") || (c[0]=="iv6f12t" && c[1]=="F01DD4E1" && c[3]=="53") || (c[0]=="iv6f12p" && c[1]=="F01DD4E1" && c[3]=="53") || (c[0]=="iv6f12x" && c[1]=="F01DD4E1" && c[3]=="53") || (c[0]=="iv6f13m" && c[1]=="FA549677" && c[3]=="53") || (c[0]=="iv6f13s" && c[1]=="FA549677" && c[3]=="53") || (c[0]=="iv6f13t" && c[1]=="FA549677" && c[3]=="53") || (c[0]=="iv6f13p" && c[1]=="FA549677" && c[3]=="53") || (c[0]=="iv6f13x" && c[1]=="FA549677" && c[3]=="53") || (c[0]=="iv6f14m" && c[1]=="96503A68" && c[3]=="53") || (c[0]=="iv6f14s" && c[1]=="96503A68" && c[3]=="53") || (c[0]=="iv6f14t" && c[1]=="96503A68" && c[3]=="53") || (c[0]=="iv6f14p" && c[1]=="96503A68" && c[3]=="53") || (c[0]=="iv6f14x" && c[1]=="96503A68" && c[3]=="53") || (c[0]=="iv6f15m" && c[1]=="15A7CAB8" && c[3]=="53") || (c[0]=="iv6f15s" && c[1]=="15A7CAB8" && c[3]=="53") || (c[0]=="iv6f15t" && c[1]=="15A7CAB8" && c[3]=="53") || (c[0]=="iv6f15p" && c[1]=="15A7CAB8" && c[3]=="53") || (c[0]=="iv6f15x" && c[1]=="15A7CAB8" && c[3]=="53") || (c[0]=="iv6f16m" && c[1]=="7684BC55" && c[3]=="53") || (c[0]=="iv6f16s" && c[1]=="7684BC55" && c[3]=="53") || (c[0]=="iv6f16t" && c[1]=="7684BC55" && c[3]=="53") || (c[0]=="iv6f16p" && c[1]=="7684BC55" && c[3]=="53") || (c[0]=="iv6f16x" && c[1]=="7684BC55" && c[3]=="53") || (c[0]=="iv6f17m" && c[1]=="D8F57A16" && c[3]=="53") || (c[0]=="iv6f17s" && c[1]=="D8F57A16" && c[3]=="53") || (c[0]=="iv6f17t" && c[1]=="D8F57A16" && c[3]=="53") || (c[0]=="iv6f17p" && c[1]=="D8F57A16" && c[3]=="53") || (c[0]=="iv6f17x" && c[1]=="D8F57A16" && c[3]=="53") || (c[0]=="iv6f18m" && c[1]=="BAC5EF87" && c[3]=="53") || (c[0]=="iv6f18s" && c[1]=="BAC5EF87" && c[3]=="53") || (c[0]=="iv6f18t" && c[1]=="BAC5EF87" && c[3]=="53") || (c[0]=="iv6f18p" && c[1]=="BAC5EF87" && c[3]=="53") || (c[0]=="iv6f18x" && c[1]=="BAC5EF87" && c[3]=="53") || (c[0]=="iv6f19m" && c[1]=="F03FF161" && c[3]=="53") || (c[0]=="iv6f19s" && c[1]=="F03FF161" && c[3]=="53") || (c[0]=="iv6f19t" && c[1]=="F03FF161" && c[3]=="53") || (c[0]=="iv6f19p" && c[1]=="F03FF161" && c[3]=="53") || (c[0]=="iv6f19x" && c[1]=="F03FF161" && c[3]=="53") || (c[0]=="iv6f20m" && c[1]=="1D7EEC73" && c[3]=="53") || (c[0]=="iv6f20s" && c[1]=="1D7EEC73" && c[3]=="53") || (c[0]=="iv6f20t" && c[1]=="1D7EEC73" && c[3]=="53") || (c[0]=="iv6f20p" && c[1]=="1D7EEC73" && c[3]=="53") || (c[0]=="iv6f20x" && c[1]=="1D7EEC73" && c[3]=="53") || (c[0]=="iv6f21m" && c[1]=="1ED030CB" && c[3]=="53") || (c[0]=="iv6f21s" && c[1]=="1ED030CB" && c[3]=="53") || (c[0]=="iv6f21t" && c[1]=="1ED030CB" && c[3]=="53") || (c[0]=="iv6f21p" && c[1]=="1ED030CB" && c[3]=="53") || (c[0]=="iv6f21x" && c[1]=="1ED030CB" && c[3]=="53") || (c[0]=="iv6f22m" && c[1]=="7A1B2524" && c[3]=="53") || (c[0]=="iv6f22s" && c[1]=="7A1B2524" && c[3]=="53") || (c[0]=="iv6f22t" && c[1]=="7A1B2524" && c[3]=="53") || (c[0]=="iv6f22p" && c[1]=="7A1B2524" && c[3]=="53") || (c[0]=="iv6f22x" && c[1]=="7A1B2524" && c[3]=="53") || (c[0]=="iv6f23m" && c[1]=="D382FD0E" && c[3]=="53") || (c[0]=="iv6f23s" && c[1]=="D382FD0E" && c[3]=="53") || (c[0]=="iv6f23t" && c[1]=="D382FD0E" && c[3]=="53") || (c[0]=="iv6f23p" && c[1]=="D382FD0E" && c[3]=="53") || (c[0]=="iv6f23x" && c[1]=="D382FD0E" && c[3]=="53") || (c[0]=="iv6f24m" && c[1]=="C4E1DA53" && c[3]=="53") || (c[0]=="iv6f24s" && c[1]=="C4E1DA53" && c[3]=="53") || (c[0]=="iv6f24t" && c[1]=="C4E1DA53" && c[3]=="53") || (c[0]=="iv6f24p" && c[1]=="C4E1DA53" && c[3]=="53") || (c[0]=="iv6f24x" && c[1]=="C4E1DA53" && c[3]=="53") || (c[0]=="iv6f25m" && c[1]=="D6208F07" && c[3]=="53") || (c[0]=="iv6f25s" && c[1]=="D6208F07" && c[3]=="53") || (c[0]=="iv6f25t" && c[1]=="D6208F07" && c[3]=="53") || (c[0]=="iv6f25p" && c[1]=="D6208F07" && c[3]=="53") || (c[0]=="iv6f25x" && c[1]=="D6208F07" && c[3]=="53") || (c[0]=="iv6f26m" && c[1]=="388052DC" && c[3]=="53") || (c[0]=="iv6f26s" && c[1]=="388052DC" && c[3]=="53") || (c[0]=="iv6f26t" && c[1]=="388052DC" && c[3]=="53") || (c[0]=="iv6f26p" && c[1]=="388052DC" && c[3]=="53") || (c[0]=="iv6f26x" && c[1]=="388052DC" && c[3]=="53") || (c[0]=="iv6f27m" && c[1]=="B0EADB95" && c[3]=="53") || (c[0]=="iv6f27s" && c[1]=="B0EADB95" && c[3]=="53") || (c[0]=="iv6f27t" && c[1]=="B0EADB95" && c[3]=="53") || (c[0]=="iv6f27p" && c[1]=="B0EADB95" && c[3]=="53") || (c[0]=="iv6f27x" && c[1]=="B0EADB95" && c[3]=="53") || (c[0]=="iv6f28m" && c[1]=="D1EEB5A1" && c[3]=="53") || (c[0]=="iv6f28s" && c[1]=="D1EEB5A1" && c[3]=="53") || (c[0]=="iv6f28t" && c[1]=="D1EEB5A1" && c[3]=="53") || (c[0]=="iv6f28p" && c[1]=="D1EEB5A1" && c[3]=="53") || (c[0]=="iv6f28x" && c[1]=="D1EEB5A1" && c[3]=="53") || (c[0]=="iv6f29m" && c[1]=="A0CF345F" && c[3]=="53") || (c[0]=="iv6f29s" && c[1]=="A0CF345F" && c[3]=="53") || (c[0]=="iv6f29t" && c[1]=="A0CF345F" && c[3]=="53") || (c[0]=="iv6f29p" && c[1]=="A0CF345F" && c[3]=="53") || (c[0]=="iv6f29x" && c[1]=="A0CF345F" && c[3]=="53") || (c[0]=="iv6f30m" && c[1]=="A1BD5E7B" && c[3]=="53") || (c[0]=="iv6f30s" && c[1]=="A1BD5E7B" && c[3]=="53") || (c[0]=="iv6f30t" && c[1]=="A1BD5E7B" && c[3]=="53") || (c[0]=="iv6f30p" && c[1]=="A1BD5E7B" && c[3]=="53") || (c[0]=="iv6f30x" && c[1]=="A1BD5E7B" && c[3]=="53") || (c[0]=="iv6f31m" && c[1]=="5F252411" && c[3]=="53") || (c[0]=="iv6f31s" && c[1]=="5F252411" && c[3]=="53") || (c[0]=="iv6f31t" && c[1]=="5F252411" && c[3]=="53") || (c[0]=="iv6f31p" && c[1]=="5F252411" && c[3]=="53") || (c[0]=="iv6f31x" && c[1]=="5F252411" && c[3]=="53") || (c[0]=="iv6f32m" && c[1]=="5DCE9AB6" && c[3]=="53") || (c[0]=="iv6f32s" && c[1]=="5DCE9AB6" && c[3]=="53") || (c[0]=="iv6f32t" && c[1]=="5DCE9AB6" && c[3]=="53") || (c[0]=="iv6f32p" && c[1]=="5DCE9AB6" && c[3]=="53") || (c[0]=="iv6f32x" && c[1]=="5DCE9AB6" && c[3]=="53") || (c[0]=="iv6f33m" && c[1]=="E6026170" && c[3]=="53") || (c[0]=="iv6f33s" && c[1]=="E6026170" && c[3]=="53") || (c[0]=="iv6f33t" && c[1]=="E6026170" && c[3]=="53") || (c[0]=="iv6f33p" && c[1]=="E6026170" && c[3]=="53") || (c[0]=="iv6f33x" && c[1]=="E6026170" && c[3]=="53") || (c[0]=="iv6f34m" && c[1]=="4B5D36A8" && c[3]=="53") || (c[0]=="iv6f34s" && c[1]=="4B5D36A8" && c[3]=="53") || (c[0]=="iv6f34t" && c[1]=="4B5D36A8" && c[3]=="53") || (c[0]=="iv6f34p" && c[1]=="4B5D36A8" && c[3]=="53") || (c[0]=="iv6f34x" && c[1]=="4B5D36A8" && c[3]=="53") || (c[0]=="iv6f35m" && c[1]=="39C3328B" && c[3]=="53") || (c[0]=="iv6f35s" && c[1]=="39C3328B" && c[3]=="53") || (c[0]=="iv6f35t" && c[1]=="39C3328B" && c[3]=="53") || (c[0]=="iv6f35p" && c[1]=="39C3328B" && c[3]=="53") || (c[0]=="iv6f35x" && c[1]=="39C3328B" && c[3]=="53") || (c[0]=="iv6f36m" && c[1]=="B2A2EEF0" && c[3]=="53") || (c[0]=="iv6f36s" && c[1]=="B2A2EEF0" && c[3]=="53") || (c[0]=="iv6f36t" && c[1]=="B2A2EEF0" && c[3]=="53") || (c[0]=="iv6f36p" && c[1]=="B2A2EEF0" && c[3]=="53") || (c[0]=="iv6f36x" && c[1]=="B2A2EEF0" && c[3]=="53") || (c[0]=="iv6f37m" && c[1]=="154DCA56" && c[3]=="53") || (c[0]=="iv6f37s" && c[1]=="154DCA56" && c[3]=="53") || (c[0]=="iv6f37t" && c[1]=="154DCA56" && c[3]=="53") || (c[0]=="iv6f37p" && c[1]=="154DCA56" && c[3]=="53") || (c[0]=="iv6f37x" && c[1]=="154DCA56" && c[3]=="53") || (c[0]=="iv6f39m" && c[1]=="6D121198" && c[3]=="53") || (c[0]=="iv6f39s" && c[1]=="6D121198" && c[3]=="53") || (c[0]=="iv6f39t" && c[1]=="6D121198" && c[3]=="53") || (c[0]=="iv6f39p" && c[1]=="6D121198" && c[3]=="53") || (c[0]=="iv6f39x" && c[1]=="6D121198" && c[3]=="53") || (c[0]=="iv6f40m" && c[1]=="301A6582" && c[3]=="53") || (c[0]=="iv6f40s" && c[1]=="301A6582" && c[3]=="53") || (c[0]=="iv6f40t" && c[1]=="301A6582" && c[3]=="53") || (c[0]=="iv6f40p" && c[1]=="301A6582" && c[3]=="53") || (c[0]=="iv6f40x" && c[1]=="301A6582" && c[3]=="53") || (c[0]=="iv6f41m" && c[1]=="CDF1A020" && c[3]=="53") || (c[0]=="iv6f41s" && c[1]=="CDF1A020" && c[3]=="53") || (c[0]=="iv6f41t" && c[1]=="CDF1A020" && c[3]=="53") || (c[0]=="iv6f41p" && c[1]=="CDF1A020" && c[3]=="53") || (c[0]=="iv6f41x" && c[1]=="CDF1A020" && c[3]=="53") || (c[0]=="iv6f43m" && c[1]=="808EFD9E" && c[3]=="53") || (c[0]=="iv6f43s" && c[1]=="808EFD9E" && c[3]=="53") || (c[0]=="iv6f43t" && c[1]=="808EFD9E" && c[3]=="53") || (c[0]=="iv6f43p" && c[1]=="808EFD9E" && c[3]=="53") || (c[0]=="iv6f43x" && c[1]=="808EFD9E" && c[3]=="53") || (c[0]=="iv6f44m" && c[1]=="81DB69E2" && c[3]=="53") || (c[0]=="iv6f44s" && c[1]=="81DB69E2" && c[3]=="53") || (c[0]=="iv6f44t" && c[1]=="81DB69E2" && c[3]=="53") || (c[0]=="iv6f44p" && c[1]=="81DB69E2" && c[3]=="53") || (c[0]=="iv6f44x" && c[1]=="81DB69E2" && c[3]=="53") || (c[0]=="iv6f45m" && c[1]=="F76D109E" && c[3]=="53") || (c[0]=="iv6f45s" && c[1]=="F76D109E" && c[3]=="53") || (c[0]=="iv6f45t" && c[1]=="F76D109E" && c[3]=="53") || (c[0]=="iv6f45p" && c[1]=="F76D109E" && c[3]=="53") || (c[0]=="iv6f45x" && c[1]=="F76D109E" && c[3]=="53")))continue;
                } else if(c[2]!="iv" && c[2]!="ff")continue;
                uint s; if (!uint.TryParse(c[1], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out s)) continue;
                int m = Hash(c[0]); if (m == 0 || s == 0) continue;
                if (!profiles.ContainsKey(s)) profiles[s] = new Dictionary<int,string>();
                profiles[s][m] = c[0];
                vanName[m] = c[0];
            }
        }
        catch (Exception ex) { Log("cars: " + ex.Message); }
        Log("cars: " + profiles.Count + " distinct fingerprints");
    }
    string VanillaOf(Vehicle v)
    {
        uint ignored;
        return VanillaOf(v,out ignored);
    }
    string VanillaOf(Vehicle v,out uint sig)
    {
        sig=0;
        if (v == null || !v.Exists()) return null; VanLoad();
        int mh;
        try { mh = v.Model.Hash; sig = MM_CarSig(H(v)); } catch { return null; }
        if (sig == 0 || !vanName.ContainsKey(mh)) return null;
        long key = ((long)mh << 32) | sig; string profile;
        if (vanSeen.TryGetValue(key, out profile)) return profile;
        Dictionary<int,string> matches;
        if (!profiles.TryGetValue(sig, out matches) || !matches.TryGetValue(mh, out profile)) profile = null;
        vanSeen[key] = profile;
        Log("car " + vanName[mh] + ": fingerprint " + sig.ToString("X8") + " profile " + (profile ?? "unmatched"));
        return profile;
    }
    static string ShopBuilder(string car,string key){
        if(key=="kitnord")return "Nordbogen";
        if(key=="kitworks" && car=="comet")return "Altstadt";
        if(key=="kitworks" && car=="futo")return "Moon Hare";
        if(key=="kitrs")return "Pier 88";
        switch(key){
            case "kitworks":case "kittime":return "Kairo Aero";
            case "kitstreet":case "kittour":return "Dayline";
            case "kitdrift":case "kitbay":return "Moon Hare";
            case "kitrace":case "kitmount":return "Granite";
            case "kitcarbon":case "kitcoast":return "Veloce";
            case "kitv8":return "Iron Mile";
            case "kitnight":case "kitclub":return "Pier 88";
            default:return "Nordbogen";
        }
    }
    // Only offer complete, car-specific recipes. Missing assets cannot become a partial purchase.
    void AddStockKits(List<Slot> cat,string car) {
        Slot set=new Slot{id="bodykit",vehicle=car,label="Body Kits",desc="Fit a matched set or choose individual parts below."};
        foreach(string[] spec in BODYKITS) {
            if(spec.Length!=5 || spec[4]!=car)continue;
            Dictionary<string,string> pieces=KitPieces(cat,spec[0]);
            if(pieces.Count!=spec[2].Split(' ').Length)continue;
            int total=0;List<string> names=new List<string>();
            foreach(KeyValuePair<string,string> p in pieces){
                Opt item=cat.Find(x=>x.id==p.Key).opts.Find(x=>x.key==p.Value);
                total+=item.price;names.Add(item.label);
            }
            int price=(int)(Math.Round(total*float.Parse(spec[3],CultureInfo.InvariantCulture)/50.0)*50);
            set.opts.Add(new Opt{key=spec[0],label=spec[1],price=price,desc=string.Join(", ",names.ToArray())+"."});
        }
        if(set.opts.Count>0)cat.Insert(0,set);
    }
    List<Slot> Catalogue(string car)
    {
        Film movie=Variant(car);
        if(movie!=null)return StyleMenu(movie);
        List<Slot> cat; if (catalogue.TryGetValue(car, out cat)) return cat;
        cat = new List<Slot>(); PartsLoad(); WheelsLoad(); bool own = OwnModels(), wheels = own && wheelRows.ContainsKey(car);
        foreach (string[] sd in SLOTS)
        {
            Slot s = new Slot(); s.vehicle=car; s.id = sd[0]; s.label = sd[1]; s.desc = sd[2];
            if(s.id=="glow" && wheels)
            {
                string[] colours=Data("VI.Drive.Glow") as string[];
                if(colours!=null && !car.StartsWith("pol") && car!="fbi" && car!="noose")
                    for(int j=0;j<colours.Length;j++) s.opts.Add(new Opt{key="n"+j,label=colours[j],price=1000,desc="A continuous band of light under the car. Check the reflection on the garage floor."});
            }
            else if (sd[3].Length > 0)
            {
                foreach (PartRow r in parts)
                {
                    if (!own || r.car != car || r.slot != sd[3] || s.opts.Exists(x => x.key == r.key)) continue;
                    if(r.key=="pad")
                    {
                        if(!s.opts.Exists(x=>x.key.StartsWith("pad-")))
                            foreach(string[] ink in new[]{new[]{"A45728","Cognac"},new[]{"C81737","Oxblood"},new[]{"C8BC97","Linen"},new[]{"2255B8","Sapphire"},new[]{"313643","Graphite"},new[]{"134746","Forest"}})
                                s.opts.Add(new Opt{ key="pad-"+ink[0],label=ink[1],price=475,desc="Reupholster the centre inserts on the front seats."});
                        continue;
                    }
                    if(r.key.StartsWith("wrap"))
                    {
                        if (!s.opts.Exists(x=>x.key.StartsWith(r.key+"-")))
                            foreach(string[] ink in (r.key=="wrap2" ? COACH_COLOURS : WRAP_COLOURS))
                                s.opts.Add(new Opt { key=r.key+"-"+ink[0],label=r.label+" / "+ink[1],price=r.key=="wrap2"?125:275,
                                    desc=r.key=="wrap2" ? "Fine sill stripes in "+ink[1].ToLowerInvariant()+" with a brushed metal detail." : "Layered pearl, shadow and "+ink[1].ToLowerInvariant()+" vinyl fitted across the doors and quarter panels." });
                        continue;
                    }
                    Opt o = new Opt(); o.key = r.key; o.label = r.label; int p; o.price = PRICE.TryGetValue(r.key, out p) ? p : 1500; string d; o.desc = DESC.TryGetValue(r.key, out d) ? d : ""; if(r.label=="Twin Big Bore")o.desc="One large slash-cut outlet on each bank.";
                    if(r.label=="Rolled Oval")o.desc="A single oval finisher around the paired stock outlets.";
                    if(r.label=="Polished Dual Tips")o.desc="Matching rolled tips, one per factory outlet.";
                    s.opts.Add(o);
                }
            }
            else if(s.id=="weave" && own && cat.Exists(x=>x.id=="hood")) {
                s.opts.Add(new Opt{key="dry",label="Matte Carbon",price=375,desc="Low sheen with a soft, open weave."});
                s.opts.Add(new Opt{key="silk",label="Satin Carbon",price=425,desc="A fine twill under a soft clear coat."});
                s.opts.Add(new Opt{key="wet",label="Gloss Carbon",price=550,desc="A deep clear coat with bright highlights."});
            }
            else if (s.id == "rims" && wheels)
            {
                foreach (string fin in new string[] { "c", "b" })
                    foreach (int pos in RimOrder)
                    {
                        string[] rd=RIMS[pos];
                        Opt o = new Opt(); o.key = rd[0] + fin; o.label = rd[1] + (fin == "c" ? " Chrome" : " Satin Black"); o.price = int.Parse(rd[2]) + (fin == "c" ? 650 : 0);
                        o.desc = rd[1] + " rims in " + (fin == "c" ? "polished chrome." : "satin black."); s.opts.Add(o);
                    }
            }
            else if (s.id=="brakes" && wheels) {
                for(int i=0;i<BRAKE.Length;i++) {
                    if(i==FactoryBrake(car))continue;
                    string[] t=BRAKE[i];
                    s.opts.Add(new Opt{key=t[0],label=t[1],price=int.Parse(t[2]),desc=t[3]});
                }
            }
            else if (s.id=="rimpaint" && wheels)
            {
                foreach (string[] sw in SWATCHES)
                    s.opts.Add(new Opt { key=sw[0],label=sw[1],price=650,desc="Powder coat the faces. The rim hardware keeps its finish." });
            }
            else if (s.id == "tyres" && wheels)
                foreach (string[] td in TYRES) { Opt o = new Opt(); o.key = td[0]; o.label = td[1]; o.price = int.Parse(td[2]); o.desc = td[3]; s.opts.Add(o); }
            else if (s.id == "tint" && own && parts.Exists(x => x.car == car && x.slot == "tint"))
                foreach (string[] td in TINTS) { Opt o = new Opt(); o.key = td[0]; o.label = td[1]; o.price = int.Parse(td[2]); o.desc = td[1] + " film on every side and rear window."; s.opts.Add(o); }
            else if (s.id=="camber" && wheels)
            {
                SuspLoad(); SuspRow sr;
                if(suspRows.TryGetValue(car,out sr)) {
                    WheelRow spec=wheelRows[car];
                    foreach(string code in new[]{"cam1","cam2","cam3"}) {
                        float angle=Tilt(code);
                        if(Reserve(spec.width,angle)>sr.max+.007f || (spec.outer>=.38f && angle>2f)) continue;
                        string label=code=="cam1"?"Street":code=="cam2"?"Sport":"Track";
                        s.opts.Add(new Opt{key=code,label=label+"  -"+angle.ToString("0.00",CultureInfo.InvariantCulture)+" deg",price=code=="cam1"?450:code=="cam2"?850:1350,
                            desc="Visual negative camber at both axles. Ride height leaves space for the inner shoulder."});
                    }
                }
            }
            else if (s.id == "suspension")
            {
                SuspLoad(); SuspRow sr;
                if (suspRows.TryGetValue(car, out sr) && ArchLimit(car,"","")>=.009f) {
                    float prev=0f;
                    foreach (string[] sd2 in SUSP)
                    {
                        float d = float.Parse(sd2[2], CultureInfo.InvariantCulture); if (d > sr.max + 0.0005f) continue;
                        Opt o = new Opt(); o.key = sd2[0]; prev=d; o.label = sd2[1] + "  "+Math.Round(d*1000f)+" mm"; o.price = int.Parse(sd2[3]);
                        o.desc = "Drops the body " + Math.Round(d * 100f, 1).ToString(CultureInfo.InvariantCulture) + " cm over its wheels."; s.opts.Add(o);
                    }
                    if(sr.max>=prev+.0049f) s.opts.Add(new Opt{key="limit",label="Fitted  "+Math.Round(sr.max*1000f)+" mm",price=(int)Math.Round(sr.max*1000)*55,
                        desc="Lowest measured setting for this car. Wheel camber can reduce the drop slightly."});
                }
            }
            if (s.opts.Count > 0) cat.Add(s);
        }
        {
            if(wheels) {
                Slot kits=new Slot{id="wheelkit",label="Wheel Kits",desc="Complete sets of wheels and tyres."};
                foreach(string[] a in WPACK) kits.opts.Add(new Opt{key=a[0],label=a[1],desc=a[2],price=int.Parse(a[3])});
                cat.Add(kits);
            }
        }
        if(own)AddStockKits(cat,car);
        catalogue[car] = cat; return cat;
    }
    // A previously purchased 35/50/65 mm option may exceed a revised arch.
    // Keep the closest fitted height at no charge. Reject unknown save values.
    static string SavedFit(Slot slot,string key) {
        if(slot==null || string.IsNullOrEmpty(key))return "";
        if(slot.opts.Exists(x=>x.key==key) || (slot.id=="rimpaint" && IsRgb(key)))return key;
        if(slot.id=="suspension" && SuspDrop(key)>0f && slot.opts.Exists(x=>x.key=="limit"))return "limit";
        return "";
    }
    Fit FitOf(Vehicle v)
    {
        if (v == null) return null; int h = H(v);
        foreach (Fit f in fits) if (f.h == h && f.v != null && f.v.Exists()) return f;
        return null;
    }
    Fit FitMake(Vehicle v, string car)
    {
        Fit f = FitOf(v); if (f != null) return f;
        f = new Fit(); f.v = v; f.h = H(v); f.car = car; f.gid = GarageId(v); fits.Add(f);
        if(Variant(car)!=null){RestoreStyle(f);return f;}
        Dictionary<string, string> sv; if (f.gid > 0 && SavedLoad().TryGetValue(SaveKey(f.gid), out sv) && Get(sv, "car") == car) foreach (KeyValuePair<string, string> kv in sv) {
            if (kv.Key=="car") continue;
            Slot slot=Catalogue(car).Find(x=>x.id==kv.Key);
            string live=SavedFit(slot,kv.Value);
            if(live!="")f.bought[kv.Key]=live;
        }
        if(Get(f.bought,"bumperf")=="bmpf3" || Get(f.bought,"bumperf")=="bmpf4")f.bought.Remove("lip");
        if (Get(f.bought,"rims")=="") { f.bought.Remove("tyres"); f.bought.Remove("rimpaint"); f.bought.Remove("brakes"); }
        return f;
    }
    static int GarageId(Vehicle v) { try { Func<Vehicle, int> f = Data("VI.Garage.IdOf") as Func<Vehicle, int>; return f != null && v != null ? f(v) : 0; } catch { return 0; } }
    static void DelObj(int o) { try { GTA.Native.Pointer p = typeof(int); p.Value = o; Function.Call("DELETE_OBJECT", p); } catch { } }
    class Pending
    {
        public string slot, model;
        public int hash, bone, obj;
        public float x,y,z;
        public PartRow part;
    }
    static bool Alive(int obj) { try { return obj != 0 && Function.Call<bool>("DOES_OBJECT_EXIST",obj); } catch { return false; } }
    // These options reshape the vehicle itself. Only the carbon blade and cut-out
    // arch inserts need their own physical objects. They never mount a second sill.
    static bool Pressed(string car,string slot,string key){
        if(slot=="skirts")return key=="skirt1" || key=="skirt2" || key=="skirt4" || key=="skirt5";
        return slot=="fenders" && key=="arch1" && car!="peyote" && car!="buccaneer" && car!="virgo";
    }
    bool Current(Fit f, string slot, string value)
    {
        if (Get(f.shown,slot) != value) return false;
        if (value.Length == 0 || Pressed(f.car,slot,value)) return true;
        List<int> l; return f.objs.TryGetValue(slot,out l) && l.Count > 0 && l.TrueForAll(Alive);
    }
    // Request each asset once per swap. Keep the original set intact until all four
    // corners and all pieces of multi-object parts are ready in the same script tick.
    bool Stage(Fit f, List<Pending> add)
    {
        if (add.Count == 0) return true;
        if (!OwnModels()) return false;
        HashSet<int> models = new HashSet<int>();
        try
        {
            foreach (Pending a in add)
            {
                a.hash = Hash(a.model);
                if (a.hash == 0 || !Function.Call<bool>("IS_MODEL_IN_CDIMAGE",a.hash)) throw new Exception("missing " + a.model);
                if (models.Add(a.hash)) Function.Call("REQUEST_MODEL",a.hash);
            }
            for (int n=0; ; n++)
            {
                bool all = true;
                foreach (int h in models) if (!Function.Call<bool>("HAS_MODEL_LOADED",h)) { all=false; break; }
                if (all) break;
                // A cancelled stream can stay pending on a quick series of garage swaps.
                // Drop just our unfulfilled requests, let the queue advance, then request them again.
                if(n==22 || n==65) {
                    List<int> retry=new List<int>();
                    foreach(int id in models) if(!Function.Call<bool>("HAS_MODEL_LOADED",id)) {
                        retry.Add(id);
                        Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",id);
                    }
                    Wait(75);
                    foreach(int id in retry) Function.Call("REQUEST_MODEL",id);
                    Log("stream retry "+f.car+" "+retry.Count);
                }
                if(n>=120)foreach(Pending m in add)
                    if(!Function.Call<bool>("HAS_MODEL_LOADED",m.hash))throw new Exception("stream timeout "+m.model);
                Wait(40);
            }
            if (!f.v.Exists() || H(f.v)!=f.h || VanillaOf(f.v)!=f.car) return false;
            Vector3 at = f.v.Position + new Vector3(0f,0f,4f);
            foreach (Pending a in add)
            {
                GTA.Native.Pointer p = typeof(int);
                Function.Call("CREATE_OBJECT_NO_OFFSET",a.hash,at.X,at.Y,at.Z,p,true);
                a.obj = p;
                if (!Alive(a.obj)) throw new Exception("create " + a.model);
                Function.Call("SET_OBJECT_COLLISION",a.obj,false);
                Function.Call("ATTACH_OBJECT_TO_CAR",a.obj,f.v,a.bone,a.x,a.y,a.z,0f,0f,0f);
            }
            return true;
        }
        finally { foreach (int h in models) try { Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",h); } catch {} }
    }
    // Keep fitted panels through minor damage. Release detached groups
    // together and remount only when the original panel has been repaired.
    readonly Dictionary<int,int> lost=new Dictionary<int,int>();
    int damageNext;
    static float Bend(Vehicle v,float x,float y,float z) {
        GTA.Native.Pointer d=typeof(Vector3);
        Function.Call("GET_CAR_DEFORMATION_AT_POS",v,x,y,z,d);
        Vector3 a=(Vector3)d;
        return a.X*a.X+a.Y*a.Y+a.Z*a.Z;
    }
    static int DoorOf(string name) {
        switch(name) {
        case "door_dside_f":case "window_lf":return 0;
        case "door_pside_f":case "window_rf":return 1;
        case "door_dside_r":case "window_lr":return 2;
        case "door_pside_r":case "window_rr":return 3;
        case "bonnet":return 4;
        case "boot":return 5;
        default:return -1;
        }
    }
    // RAGE updates attachments against the previous physics pose. Follow the
    // predicted physics step in the car frame, keeping each part on
    // its original bone. Stationary cars do no extra attachment work.
    readonly Dictionary<int,Pending> mounted=new Dictionary<int,Pending>();
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_CarWheelStep(int handle,float x,float y,float z);
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)]
    static extern int MM_CarWheelLead(int handle,float x,float y,float z,float yaw);
    bool hasWheelLead=true;
    int wheelTrace;
    // J31c: observed residual spans one translation step, two yaw steps.
    // Use the actual signed displacement, independently of Vehicle.Velocity.
    // Only the verified low speed interval gets the full extra prediction.
    static float WheelLeadGain(float distance2,float dt) {
        if(!(dt>=.002f && dt<=.085f && distance2>.00000081f && distance2<=.0225f))return 0f;
        float speed=(float)Math.Sqrt(distance2)/dt;
        float u=Math.Max(0f,Math.Min(1f,((float)Math.Sqrt(distance2)-.0009f)/.0012f));
        return u*u*(3f-2f*u)*Math.Max(0f,Math.Min(1f,(2.4f-speed)/.9f));
    }
    void WheelLead(Fit f,float dt,Vector3 step,Vector3 travel,float yaw,Vector3 reported,Vector3 signed,Vector3 forward) {
        float gain=WheelLeadGain(Vector3.Dot(travel,travel),dt);
        float angle=Math.Abs(yaw)<=.03f?yaw*2f*gain:0f;
        // An isolated frame overrun must not become a prediction of two
        // more long frames. A sustained rate change is accepted on tick 2.
        float dt1=f.wheelDt1,dt2=f.wheelDt2;
        f.wheelDt2=dt1;f.wheelDt1=dt;
        float typical=Math.Max(dt1,dt2);
        float ratio=1f;
        Vector3 ordinary=step;
        if(gain>0f && dt1>=.002f && dt2>=.002f && typical<=.085f && dt>typical*1.22f) {
            ratio=typical/dt;
            angle*=ratio;
            if(f.step>typical*1.22f) {
                float k=typical/f.step;
                ordinary=new Vector3(step.X*k,step.Y*k,step.Z);
            }
        }
        Vector3 lead=ordinary+travel*(gain*ratio);
        if(!(Vector3.Dot(lead,lead)<=4f)){lead=step;angle=0f;}
        int accepted=0;
        if(hasWheelLead)try {
            accepted=MM_CarWheelLead(f.h,lead.X,lead.Y,lead.Z,angle);
        }catch(EntryPointNotFoundException){hasWheelLead=false;}
        if(accepted<=0)MM_CarWheelStep(f.h,step.X,step.Y,step.Z);
        if(testSpawn && turnSide!=null && f.v==car && (wheelTrace++>=0))
            Log("wheelLead clock="+DateTime.Now.ToString("HH:mm:ss.fff")+" dt_ms="+N(dt*1000f)+
                " reported_forward="+N(Vector3.Dot(reported,forward))+" signed_forward="+N(Vector3.Dot(signed,forward))+
                " moved_xy_mm="+N(1000f*travel.X)+","+N(1000f*travel.Y)+" step_xy_mm="+N(1000f*step.X)+","+N(1000f*step.Y)+
                " yaw_deg="+N(yaw*57.29578f)+" gain="+N(gain)+" lead_xy_mm="+N(1000f*lead.X)+","+N(1000f*lead.Y)+
                " frame_ratio="+N(ratio)+" lead_deg="+N(angle*57.29578f)+" accepted="+accepted);
    }
    bool wheelStep=true;
    // The mounting hierarchy lags the visible chassis by one physics step.
    // Predict travel from current speed. Smooth small timing excursions without
    // smoothing the speed itself, so real braking and acceleration are immediate.
    static Vector3 Predict(Vector3 moved,Vector3 velocity,float dt,ref float step) {
        float d=Vector3.Dot(moved,moved);
        if(!(d>=0f && d<=4f)){step=0f;return Vector3.Zero;}
        if(dt>=.002f && dt<=.085f) {
            if(step<=0f || dt<.60f*step || dt>1.6f*step)step=dt;
            else step+=.18f*(dt-step);
        }
        if(step>0f) {
            Vector3 next=velocity*step;
            float vv=Vector3.Dot(next,next);
            if(vv>=0f && vv<=4f)moved=next;
        }
        return Vector3.Dot(moved,moved)<.000004f?Vector3.Zero:moved;
    }
    static float FrameSeconds() {
        GTA.Native.Pointer dt=typeof(float);
        Function.Call("GET_FRAME_TIME",dt);
        return (float)dt;
    }
    // A health change and a hard longitudinal impact must coincide. A speed
    // change from a script, a respray or hitting the brakes alone loses no parts.
    static void RememberImpact(Fit f,float acceleration,int now) {
        float force=Math.Abs(acceleration);
        if(force<4.75f || force>95f)return;
        if(f.hitTime==0 || unchecked(now-f.hitTime)>300 || force>Math.Abs(f.impulse)) {
            f.impulse=acceleration;f.hitTime=now;
        }
    }
    static void AccumulateDamage(Fit f,int now,int health,float engine,float tank) {
        bool repaired=health>=995 && engine>=995f && tank>=995f;
        bool recent=f.hitTime!=0 && unchecked(now-f.hitTime)<460;
        if(repaired) { f.brokenEnds=0; }
        if(recent && f.haveHealth && (f.hp-health>=10 || f.engine-engine>=25 || f.tank-tank>=25)){
            f.brokenEnds|=f.impulse<0f?1:2;
            f.hitTime=0;
        }
        // Also catch an already crushed vehicle first seen after the collision.
        if(!recent && engine<450f && engine> -4000f && (f.brokenEnds&2)==0)f.brokenEnds|=1;
        if(!recent && tank<700f && tank> -4000f && (f.brokenEnds&1)==0)f.brokenEnds|=2;
        f.hp=health;f.engine=engine;f.tank=tank;f.haveHealth=true;
    }
    // SHDN's Vehicle.Velocity can be heading * unsigned speed on CE. Recover
    // the direction from the stock speed vector or measured world travel.
    static Vector3 SignedTravel(Vector3 moved,Vector3 reported,Vector3 world) {
        float d=Vector3.Dot(moved,moved),speed2=Vector3.Dot(reported,reported),v2=Vector3.Dot(world,world);
        if(!(speed2>=0f && speed2<40000f))return Vector3.Zero;
        if(speed2<.0001f)return Vector3.Zero;
        // A different native build may write vehicle-space data or no data
        // for a sleeping car. Verify both magnitude and direction each tick.
        bool native=v2>speed2*.72f && v2<speed2*1.28f;
        if(d>.000004f && d<=4f) {
            float parallel=Vector3.Dot(world,moved);
            if(native && parallel>0f && parallel*parallel>.90f*v2*d)return world;
            return moved*(float)Math.Sqrt(speed2/d);
        }
        return native?world:reported;
    }
    static Vector3 WorldVelocity(Vehicle v) {
        GTA.Native.Pointer raw=typeof(Vector3);
        Function.Call("GET_CAR_SPEED_VECTOR",v,raw,false);
        return (Vector3)raw;
    }
    // Non-root panels are attached against the last pose. Change basis at
    // the hinge rather than moving every point by the car centre's travel.
    static float PanelYaw(Vector3 right,Vector3 forward,Vector3 oldRight,Vector3 oldForward) {
        float s=.5f*(Vector3.Dot(right,oldForward)-Vector3.Dot(forward,oldRight));
        float c=.5f*(Vector3.Dot(right,oldRight)+Vector3.Dot(forward,oldForward));
        if(!(c>.992f && Math.Abs(s)>.00035f && Math.Abs(s)<.115f))return 0f;
        return (float)Math.Atan2(s,c);
    }
    // Waiting for the 180 ms damage pass after FIX_CAR can expose the
    // factory finish. Sample just one previously damaged value each tick
    // and remount on the first restored tick. No checks on healthy cars.
    static bool RepairSignal(Fit f) {
        if(f.haveHealth && (f.removed!=0 || f.lift>0f || f.watchDoor>=0)){
            if(f.hp<995){
                GTA.Native.Pointer value=typeof(int);
                Function.Call("GET_CAR_HEALTH",f.v,value);
                return (int)value>=995;
            }
            if(f.engine<995f)return Function.Call<float>("GET_ENGINE_HEALTH",f.v)>=995f;
            if(f.tank<995f)return Function.Call<float>("GET_PETROL_TANK_HEALTH",f.v)>=995f;
        }
        return f.watchDoor>=0 && !Function.Call<bool>("IS_CAR_DOOR_DAMAGED",f.v,f.watchDoor);
    }
    // Remove the physical factory child once, before it can break loose.
    // A subsequent repair recreates it. Keep the hidden collision state
    // separate from the equipped shell's own damage and repair flags.
    void ServiceBonnet(Fit f) {
        if(f.panelBone==0)return;
        bool gone=Function.Call<bool>("IS_CAR_DOOR_DAMAGED",f.v,4);
        if(gone){
            if(!f.held)f.removed|=4;
            return;
        }
        if(f.returning && Get(f.shown,"graphics")!="canvas") {
            DropSlot(f,"hood");ReplaceBonnet(f,0);
            f.held=false;f.returning=false;f.removed&=~4;f.releasePitch=0f;
            f.lift=0f;f.forceMount=true;
            Log("factory joint back "+f.car);
            return;
        }
        bool restored=f.held;
        if(MM_CarHide(f.h,f.panelBone)>0 && Function.Call<bool>("IS_CAR_DOOR_DAMAGED",f.v,4)){
            f.held=true;f.removed&=~4;f.lift=0f;f.releasePitch=0f;
            if(testSpawn)Log("factory child absent "+f.car+" repair "+restored);
            if(restored)DamageFit(f,Environment.TickCount);
        }
    }
    void TearBonnet(Fit f){
        if(f.held && (f.removed&4)==0){
            f.releasePitch=f.hoodPitch;
            f.removed|=4;
            f.shopOpen=false;
            Log("released replacement only "+f.car);
        }
    }
[DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)]
    static extern int MM_RimFace(int bank,int id,int cm,int kind);
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl)]
    static extern void MM_Rotor(int bank,int axle,int level);
    // Normalised heat represents the braking energy retained in each disc pair.
    // Integrate speed loss over a short interval so repeated physics frames, coasting
    // and steering do not flicker the texture. Reject discontinuities and impacts.
    static void Energy(Fit f,float from,float to,float dt,bool impact) {
        if(!(dt>0f && dt<.16f) || !(from>=0f && to>=0f && from<130f && to<130f)){
            f.elapsed=f.loss=f.steady=0f;return;
        }
        // The bulk stores work across several stops. Surface glow decays faster,
        // and the larger ventilated rotors dissipate a little more while rolling.
        float airflow=f.rotorClass==2?1.14f:f.rotorClass==1?1.06f:1f;
        float cool=(float)Math.Exp(-dt*(.016f+.0015f*to*airflow+.021f*f.front));
        f.front*=cool; f.rear*=cool;
        // Surface flash fades toward a cooler, slower-changing bulk temperature.
        float shed=(float)Math.Exp(-dt*(.31f+.009f*to));
        f.skinF=.485f*f.front+(f.skinF-.485f*f.front)*shed;
        f.skinR=.485f*f.rear+(f.skinR-.485f*f.rear)*shed;
        if(impact || Math.Abs(from-to)>Math.Max(1.15f,dt*22f)) { f.elapsed=f.loss=f.steady=0f;return; }
        if(f.elapsed==0f) f.entry=from;
        f.elapsed+=dt;
        if(f.elapsed<.075f)return;
        float decel=(f.entry-to)/f.elapsed;
        if(decel>2.8f && decel<20f && f.entry>7f){
            float work=(f.entry*f.entry-to*to)*Math.Min(1f,(decel-2.8f)*.28f)/1620f;
            f.steady+=f.elapsed;
            if(f.steady>.14f) {
                float absorbed=(work+f.loss)*(f.rotorClass==2?.96f:f.rotorClass==1?.98f:1f);
                f.front=Math.Min(1.92f,f.front+absorbed);
                f.rear=Math.Min(1.60f,f.rear+.635f*absorbed);
                f.skinF=Math.Min(1f,f.skinF+absorbed*.80f);
                f.skinR=Math.Min(.9f,f.skinR+absorbed*.508f);
                f.loss=0f;
            } else f.loss+=work;
        } else f.steady=f.loss=0f;
        f.elapsed=0f;
    }
    void RotorFinish(Fit f,bool force) {
        if(f.rack<0)return;
        int a=(int)(64f*f.skinF+.5f), b=(int)(64f*f.skinR+.5f);
        if(force || a!=f.tempA){MM_Rotor(f.rack,0,a);MM_PartPaint(9600+2*f.rack,a/64f,.01f,.01f);}
        if(force || b!=f.tempB){MM_Rotor(f.rack,1,b);MM_PartPaint(9601+2*f.rack,b/64f,.01f,.01f);}
        if(testSpawn && (force || a/8!=f.tempA/8))Log("rotor "+f.car+" front "+a+" rear "+b);
        f.tempA=a;f.tempB=b;
        WheelRow w;
        bool followDisc=f.car=="comet" || f.car=="sultan";
        if((a>25 || (followDisc && b>25)) && wheelRows.TryGetValue(f.car,out w) && w.measured) {
            for(int k=0;k<4;k++) {
                if(((f.factoryCorner|f.cornerRetry)&(1<<k))!=0)continue;
                float h=(k<2?a:b)/64f;
                if(h<.40f)continue;
                float strength=(h-.4f)/.6f;strength*=strength;
                float side=k%2==0?1f:-1f;
                float track=k==0?f.trackLF:k==1?f.trackRF:k==2?f.trackLR:f.trackRR;
                Vector3 at;
                if(followDisc) {
                    if(!DiscLamp(f,w,k,out at))continue;
                } else at=f.v.GetOffsetPosition(new Vector3(side*((k<2?w.x:w.rx)-track-.061f),k<2?w.y:w.ry,(k<2?w.z:w.rz)-.015f));
                Function.Call("DRAW_LIGHT_WITH_RANGE",at.X,at.Y,at.Z,255,(int)(13+strength*63),4,w.rim*1.36f,2.65f*strength);
            }
        }
    }
    // Heat is authored on local X = -34 mm. WheelRack shifts the 24 cm setup by +10 mm.
    bool DiscLamp(Fit f,WheelRow w,int k,out Vector3 at) {
        at=Vector3.Zero;
        if(k<0 || k>=4 || f.v==null || !f.v.Exists() || H(f.v)!=f.h)return false;
        if((f.car!="comet" || Math.Abs(w.rim-.26f)>.0001f) &&
           (f.car!="sultan" || Math.Abs(w.rim-.24f)>.0001f))return false;
        List<int> objects;
        if(!f.objs.TryGetValue("wheels",out objects))return false;
        int disc=0;
        foreach(int id in objects) {
            Pending p;
            if(!mounted.TryGetValue(id,out p) || p.bone!=w.bones[k] || p.model==null ||
               !p.model.StartsWith("iv_disc",StringComparison.Ordinal))continue;
            if(disc!=0 || p.obj!=id || lost.ContainsKey(id) || !Alive(id))return false;
            disc=id;
        }
        if(disc==0)return false;
        try {
            Vector3 pos=HubPoint(disc,f.car=="comet"?-.034f:-.024f);
            // Reject detached or stale objects. The static estimate is used only as a guard.
            float side=(k&1)==0?1f:-1f;
            Vector3 near=f.v.GetOffsetPosition(new Vector3(side*(k<2?w.x:w.rx),k<2?w.y:w.ry,k<2?w.z:w.rz));
            Vector3 error=pos-near;
            if(!(Vector3.Dot(error,error)<.75f*.75f))return false;
            at=pos;
            return true;
        } catch { return false; }
    }
    void ReleaseRims(Fit f) {
        if(f.rack>=0)try { MM_Rotor(f.rack,0,0);MM_Rotor(f.rack,1,0);MM_RimFace(f.rack,0,24,0); }catch{}
        f.rack=-1;f.skinF=f.skinR=f.front=f.rear=f.steady=f.loss=f.elapsed=0f;
    }

    void Align(Fit f,float dt) {
        if(f.objs.Count==0 || f.v==null || !f.v.Exists() || H(f.v)!=f.h)return;
        ServiceBonnet(f);
        if(RepairSignal(f))DamageFit(f,Environment.TickCount);
        if(f.panelBone!=0) {
            float beforePitch=f.hoodPitch;
            FollowBonnet(f,dt);
            if(beforePitch!=f.hoodPitch || f.forceMount)
                foreach(List<int> objects in f.objs.Values)foreach(int id in objects) {
                    Pending h;
                    if(mounted.TryGetValue(id,out h) && h.bone==f.panelBone && !lost.ContainsKey(id) && Alive(id))
                        MountPanel(f,h);
                }
        }
        Vector3 pos=f.v.Position, moved=pos-f.lastPos, velocity=Vector3.Zero;
        bool observed=false;
        try {velocity=f.v.Velocity;observed=true;}catch{}
        if(!observed)f.step=dt=0f;
        bool ready=f.hadPos; f.hadPos=true; f.lastPos=pos;
        Vector3 world=Vector3.Zero;
        if(observed && Vector3.Dot(velocity,velocity)>.0001f)try{world=WorldVelocity(f.v);}catch{}
        Vector3 rawVelocity=velocity;
        velocity=SignedTravel(moved,velocity,world);
        Vector3 before=f.lastVelocity;
        Vector3 change=velocity-before;
        f.lastVelocity=velocity;
        if(!ready){f.wheelBasis=false;f.haveBasis=false;f.step=0f;return;}
        if(f.rack>=0) {
            Energy(f,(float)Math.Sqrt(Vector3.Dot(before,before)),(float)Math.Sqrt(Vector3.Dot(velocity,velocity)),dt,
                Vector3.Dot(change,change)>9f || Vector3.Dot(moved,moved)>64f);
            RotorFinish(f,false);
        }
        Vector3 delta=Predict(moved,velocity,dt,ref f.step);
        bool moving=Vector3.Dot(delta,delta)>0f;
        float distance=Vector3.Dot(moved,moved);
        bool translated=distance>=.000009f && distance<=4f;
        bool wheelCrawl=f.wheelsOff && f.car=="sultan" && distance>.00000081f && distance<=.0225f &&
            dt>=.002f && dt<=.085f && Vector3.Dot(velocity,velocity)>.0004f;
        if(!moving && !translated && !wheelCrawl && !f.forceMount && !f.leading && Vector3.Dot(change,change)<20f){
            f.haveBasis=false;f.wheelBasis=false;f.wheelDt1=f.wheelDt2=0f;return;
        }
        Vector3 ex=f.v.GetOffsetPosition(new Vector3(1,0,0))-pos, ey=f.v.GetOffsetPosition(new Vector3(0,1,0))-pos, ez=f.v.GetOffsetPosition(new Vector3(0,0,1))-pos;
        if(observed && distance<4f) {
            float along=Vector3.Dot(before,ey),impulse=Vector3.Dot(change,ey);
            if(along*impulse<0f)RememberImpact(f,impulse,Environment.TickCount);
        }
        Vector3 shift=new Vector3(Vector3.Dot(delta,ex),Vector3.Dot(delta,ey),Vector3.Dot(delta,ez));
        f.leading=moving || translated || wheelCrawl;
        if(testSpawn && qaMotion && f.v==car && (frameTrace++%12==0 || Vector3.Dot(change,change)>4f))
            Log("drive "+N(dt)+" smooth "+N(f.step)+" world "+N(Vector3.Dot(world,ey))+" mspeed "+N(Vector3.Dot(velocity,ey))+" moved "+N(Vector3.Dot(moved,ey))+" aim "+N(shift.Y)+" impulse "+N(f.impulse)+" heading "+N(f.v.Heading));
        // Wheel attachments use scaled bones, so adding a local offset would
        // be scaled too. Correct only their hidden visual mounts, in one call.
        if(f.wheelsOff && wheelStep)try {
            if(f.car=="sultan") {
                Vector3 travel=(translated || wheelCrawl)?new Vector3(Vector3.Dot(moved,ex),Vector3.Dot(moved,ey),0f):Vector3.Zero;
                float turn=(translated || wheelCrawl) && f.wheelBasis?PanelYaw(ex,ey,f.wheelX,f.wheelY):0f;
                f.wheelX=ex;f.wheelY=ey;f.wheelBasis=translated || wheelCrawl;
                WheelLead(f,dt,shift,travel,turn,rawVelocity,velocity,ey);
            } else MM_CarWheelStep(f.h,shift.X,shift.Y,shift.Z);
        }
        catch(EntryPointNotFoundException){wheelStep=false;}
        // The panel native consumes its offset immediately (VC05), whereas
        // the hidden wheel mount is read a physics step later (VC06).
        // Feed each the right sample on the very first and last moving frames.
        shift=translated?new Vector3(Vector3.Dot(moved,ex),Vector3.Dot(moved,ey),Vector3.Dot(moved,ez)):Vector3.Zero;
        float yaw=translated && f.haveBasis?PanelYaw(ex,ey,f.lastRight,f.lastForward):0f;
        f.lastRight=ex;f.lastForward=ey;f.haveBasis=translated;
        Vector3 diff=shift-f.previous;
        bool update=Vector3.Dot(diff,diff)>.000001f || (!translated && Vector3.Dot(f.previous,f.previous)>0f);
        if(!f.forceMount && !update && Math.Abs(yaw-f.lastYaw)<.00024f && (yaw!=0f || f.lastYaw==0f))return;
        f.forceMount=false;f.previous=shift;f.lastYaw=yaw;
        float cy=(float)Math.Cos(yaw),sy=(float)Math.Sin(yaw);
        foreach(List<int> handles in f.objs.Values)foreach(int o in handles) {
            Pending p;
            if(!mounted.TryGetValue(o,out p) || p.bone<=0 || p.slot=="wheels" || lost.ContainsKey(o) || !Alive(o))continue;
            if(f.panelBone>0 && p.bone==f.panelBone)continue;
            float x=p.x+shift.X,y=p.y+shift.Y,rz=0f;
            if(yaw!=0f && p.part!=null && p.part.hinge) {
                // R*(travel + hinge + part offset) - hinge. Local print
                // vertices then rotate around the same hinge in radians.
                float u=x+p.part.hx,v=y+p.part.hy;
                x=cy*u-sy*v-p.part.hx;
                y=sy*u+cy*v-p.part.hy;
                rz=yaw;
            }
            float rx=BonnetPitch(f,p.part), z=p.z+shift.Z+BonnetHeight(f,p.part);
            if(rx!=0f && (p.y!=0f || p.z!=0f)) {
                float cs=(float)Math.Cos(rx),sn=(float)Math.Sin(rx);
                y+=(cs-1f)*p.y-sn*p.z; z+=sn*p.y+(cs-1f)*p.z;
            }
            Function.Call("ATTACH_OBJECT_TO_CAR",o,f.v,p.bone,x,y,z,rx,0f,rz);
        }
    }
    static float Crush(Vehicle v,float x,float y,float z) {
        Vector3 w=v.GetOffsetPosition(new Vector3(x,y,z));
        return Math.Max(Bend(v,x,y,z),Bend(v,w.X,w.Y,w.Z));
    }
    static float EndDamage(Vehicle v,Vector3 a,Vector3 b,bool front) {
        float worst=0f;
        for(int k=-1;k<=1;k++) {
            float x=b.X*.63f*k;
            worst=Math.Max(worst,Crush(v,x,front?b.Y-.18f:a.Y+.18f,a.Z+.43f));
            worst=Math.Max(worst,Crush(v,x,front?b.Y-.40f:a.Y+.40f,a.Z+.58f));
        }
        return worst;
    }
    // A bumper cover is part of the panel assembly. A health tick alone
    // must never reveal the stock fascia. Only a sufficiently hard,
    // localised impact can tear off an assembly.
    static int BreakMask(float dv,int hpLoss,float motorLoss,float tankLoss) {
        if(!(Math.Abs(dv)>=10.5f && Math.Abs(dv)<=75f))return 0;
        if(dv<0f && (hpLoss>=95 || motorLoss>=135f))return 1;
        if(dv>0f && (hpLoss>=95 || tankLoss>=125f))return 2;
        return 0;
    }
    static int EndOf(PartRow part) {
        if(part.bone=="bumper_f" && (part.slot=="front lip" || part.slot=="front bumper"))return 1;
        if(part.bone=="bumper_r" && (part.slot=="rear bumper" || part.slot=="diffuser"))return 2;
        return 0;
    }
    // A loose WDR skin has no fragment collision shape. Once its real mount
    // has gone, keep its visible shell moving around the same measured pivot
    // without enabling a second collision body inside the car.
    class LooseSkin {
        public Vector3 point,velocity,offset;
        public float ground,yaw,pitch,roll,lift,fall,openPitch,direction;
        
        public bool hood,complete; public Fit host; public Vector3 pivot; public float sign;
    }
    readonly Dictionary<int,LooseSkin> debris=new Dictionary<int,LooseSkin>();
    static float RoadZ(Vector3 p,float fallback) {
        try {
            GTA.Native.Pointer h=typeof(float);
            Function.Call("GET_GROUND_Z_FOR_3D_COORD",p.X,p.Y,p.Z+.25f,h);
            float z=(float)h;
            if(z<=p.Z+.02f && z>=p.Z-1.8f && Math.Abs(z-fallback)<.9f)return z;
        }catch{}
        return fallback;
    }
    static bool MountGone(Vehicle v,int o) {
        GTA.Native.Pointer x=typeof(float),y=typeof(float),z=typeof(float);
        Function.Call("GET_OBJECT_COORDINATES",o,x,y,z);
        Vector3 off=new Vector3((float)x,(float)y,(float)z)-v.Position;
        return Vector3.Dot(off,off)>64f;
    }
    void ReleaseSkin(Fit f,PartRow p,int o,int now) {
        bool hood=p.slot=="hood";
        float sign=p.bone=="bumper_r"?-1f:1f;
        Vector3 pivot=hood?new Vector3(p.px,p.py,p.pz):new Vector3(0,p.endY,0);
        Vector3 world=f.v.GetOffsetPosition(pivot);
        Vector3 forward=f.v.GetOffsetPosition(new Vector3(0,1,0))-f.v.Position;
        LooseSkin d=new LooseSkin();
        d.hood=hood;d.complete=hood;
        d.direction=hood && p.py>1.6f?-1f:1f;
        d.openPitch=hood?Math.Min(1.24f,Math.Abs(f.releasePitch)):0;
        d.host=f;d.pivot=pivot;d.sign=sign;
        d.point=world;d.yaw=(float)Math.Atan2(-forward.X,forward.Y);
        d.ground=RoadZ(f.v.Position,f.v.Position.Z+p.floor-.16f);
        d.offset=new Vector3(p.px+p.x,p.py+p.y,p.pz+p.z)-pivot;
        d.lift=hood?.072f:Math.Max(.055f,-p.floor-.04f);
        d.velocity=forward*(hood?(d.complete?2.25f:1.13f):sign*2.5f)+f.lastVelocity*.92f;
        d.velocity.Z=hood?(d.complete?1.76f:1.12f):.34f;
        Function.Call("DETACH_OBJECT_NO_COLLIDE",o,true);
        Function.Call("SET_OBJECT_COLLISION",o,false);
        Function.Call("FREEZE_OBJECT_POSITION",o,true);
        debris[o]=d;
        PlaceSkin(o,d);
    }
    static void PlaceSkin(int o,LooseSkin d) {
        float sn=(float)Math.Sin(d.yaw*.5f),cs=(float)Math.Cos(d.yaw*.5f);
        float sx=(float)Math.Sin(d.pitch*.5f),cx=(float)Math.Cos(d.pitch*.5f);
        float sy=(float)Math.Sin(d.roll*.5f),cy=(float)Math.Cos(d.roll*.5f);
        Function.Call("SET_OBJECT_QUATERNION",o,cs*cy*sx-sn*sy*cx,cs*sy*cx+sn*cy*sx,sn*cy*cx-cs*sy*sx,cs*cy*cx+sn*sy*sx);
        float y=(1-2*sx*sx)*d.offset.Y-2*sx*cx*d.offset.Z;
        float z=2*sx*cx*d.offset.Y+(1-2*sx*sx)*d.offset.Z;
        float x=(1-2*sy*sy)*d.offset.X+2*sy*cy*z;
        z=(1-2*sy*sy)*z-2*sy*cy*d.offset.X;
        Function.Call("SET_OBJECT_COORDINATES",o,d.point.X+(1-2*sn*sn)*x-2*sn*cs*y,d.point.Y+2*sn*cs*x+(1-2*sn*sn)*y,d.point.Z+z);
    }
    void StepSkins(float step) {
        if(debris.Count==0)return;
        float dt=step>0 && step<.1f?step:.033f;
        foreach(KeyValuePair<int,LooseSkin> it in debris) {
            LooseSkin d=it.Value;if(d.fall>2.4f || !Alive(it.Key))continue;
            d.fall+=dt;
            // Preserve a short tether at the corner while the car rebounds,
            // then carry the assembly away with the remaining panel velocity.
            float hold=d.hood?(d.complete?.24f:0f):.47f;
            if(d.fall<hold && d.host!=null && d.host.v!=null && d.host.v.Exists() && H(d.host.v)==d.host.h) {
                Vehicle v=d.host.v;
                Vector3 fw=v.GetOffsetPosition(new Vector3(0f,1f,0f))-v.Position;
                Vector3 side=v.GetOffsetPosition(new Vector3(1f,0f,0f))-v.Position;
                float t=d.fall/hold;
                d.point=v.GetOffsetPosition(d.pivot)+fw*(d.sign*t*.065f);
                d.yaw=(float)Math.Atan2(-fw.X,fw.Y);
                d.pitch=d.hood?d.direction*(d.openPitch+(.36f-.18f*d.openPitch)*t):-.055f*d.sign*t;
                d.roll=d.hood?0f:-.058f*t;
                if(!d.hood)d.point.Z-=.105f*t;
                d.velocity=d.host.lastVelocity*.92f+fw*(d.sign*(d.hood?(d.direction<0f?3.3f:2.65f):2.9f))+side*(d.hood?.38f:-.8f);
                d.velocity.Z=d.hood?1.65f:.24f;
                PlaceSkin(it.Key,d);continue;
            }
            // The shell can hit the car again while sliding to a stop.
            // Resolve along the same bumper plane for the entire assembly
            // until it clears the car. Reject teleports and missing hosts.
            if(!d.hood && d.host!=null && d.host.v!=null && d.host.v.Exists() && H(d.host.v)==d.host.h) {
                Vehicle v=d.host.v;
                Vector3 fw=(v.GetOffsetPosition(new Vector3(0,1,0))-v.Position)*d.sign;
                Vector3 side=v.GetOffsetPosition(new Vector3(1,0,0))-v.Position;
                Vector3 gap=d.point-v.GetOffsetPosition(d.pivot);
                float distance=Vector3.Dot(fw,gap);
                float lateral=Math.Abs(Vector3.Dot(side,gap));
                float age=Math.Max(0f,d.fall-hold);
                float clear=.055f+.72f*Math.Min(1f,age*3.2f);
                if(distance< -1.15f || distance>4.5f || lateral>1.72f || Math.Abs(gap.Z)>1.25f)d.host=null;
                else if(distance<clear) {
                    float catchUp=Vector3.Dot(d.host.lastVelocity-d.velocity,fw);
                    d.point+=fw*(clear-distance);
                    if(catchUp>0)d.velocity+=fw*(catchUp+.28f);
                }
            } else d.host=null;
            d.velocity.Z-=9.81f*dt;d.point+=d.velocity*dt;
            float air=Math.Max(0f,d.fall-hold);
            float phase=(float)Math.Sin(Math.Min(Math.PI,4.9*air));
            float ease=Math.Min(1f,air/.55f);
            d.pitch=d.hood?d.direction*((.36f+.82f*d.openPitch)*(1f-ease)+.17f*ease+.175f*phase)
                           :(-d.sign*(.055f*(1f-ease)+.18f*phase));
            d.roll=d.hood?.11f*phase:-.058f*(1f-ease)+.095f*phase;
            d.yaw+=dt*(1f-ease)*(d.hood?.15f:.65f);
            float min=d.ground+d.lift;
            if(d.point.Z<=min) {
                d.point.Z=min;
                d.velocity.Z=d.velocity.Z< -1.1f?-.21f*d.velocity.Z:0f;
                float drag=(float)Math.Exp(-4.4f*dt);d.velocity.X*=drag;d.velocity.Y*=drag;
            }
            PlaceSkin(it.Key,d);
        }
    }
    static float BonnetPitch(Fit f,PartRow part) {
        if(part==null || part.slot!="hood" || !part.panel || f.lift<=0f)return 0f;
        float span=part.endY-part.py;
        return span>.45f?Math.Min(.072f,f.lift*.34f/span):0f;
    }
    static float BonnetHeight(Fit f,PartRow p) {
        if(p==null || p.slot!="hood")return 0f;
        if(!p.panel)return 0f;
        return f.lift*.389f;
    }
    // Fitted wheels are four visual objects per corner. They do not have
    // panel rows. Let GTA display the original damaged assembly at that
    // corner until the tyre is repaired. Never alter the physical wheel.
    static readonly int[] FilmTyreIndex = {0,1,4,5};
    void FilmWheelDamage(Fit f) {
        List<int> ids;
        WheelRow row;
        if (!f.wheelsOff || f.rack<0 || !f.objs.TryGetValue("wheels",out ids)
            || ids.Count!=16 || wheelRows==null || !wheelRows.TryGetValue(f.car,out row)
            || Variant(f.car)==null) return;
        bool wreck=f.hp<=0 || f.engine<=-900f;
        bool healthy=f.hp>=995 && f.engine>=995f && f.tank>=995f;
        for(int k=0;k<4;k++) {
            int flag=1<<k, first=k*4, wheel=row.bones[k], hub=row.hubs[k];
            if(wheel<=0 || hub<=0 || wheel==hub)continue;
            bool old=(f.factoryCorner&flag)!=0;
            bool retry=(f.cornerRetry&flag)!=0;
            bool factory=wreck || Function.Call<bool>("IS_CAR_TYRE_BURST",f.v,FilmTyreIndex[k]);
            if(!factory && !healthy) {
                // A custom object can also be detached by a collision without a burst.
                // Do not infer wheel loss from a body dent or from vehicle speed.
                if((f.detachedCorner&flag)!=0)factory=true;
                else {
                    int tyre=ids[first];
                    if(Alive(tyre) && !Function.Call<bool>("IS_OBJECT_ATTACHED",tyre)) {
                        f.detachedCorner|=flag;
                        factory=true;
                    }
                }
            }
            if(!retry && old==factory)continue;
            bool ok=true;
            for(int j=0;j<4;j++){
                Pending p;
                int id=ids[first+j];
                if(!mounted.TryGetValue(id,out p) || p.obj!=id || p.slot!="wheels" ||
                   p.bone!=(j==3?hub:wheel) || !Alive(id)){ok=false;break;}
            }
            if(!ok)continue; // FitsKeep refreshes missing objects.
            f.cornerRetry|=flag;
            if(factory) {
                for(int j=0;j<4;j++)Function.Call("SET_OBJECT_VISIBLE",ids[first+j],false);
                if(MM_CarBone(f.h,hub,0)<0 || MM_CarBone(f.h,wheel,0)<0)continue;
                f.factoryCorner|=flag;
            } else {
                if(MM_CarBone(f.h,wheel,2)<0)continue;
                if(MM_CarBone(f.h,hub,4+wheel)<0){MM_CarBone(f.h,wheel,0);continue;}
                for(int j=0;j<4;j++) {
                    Pending p=mounted[ids[first+j]];
                    Function.Call("ATTACH_OBJECT_TO_CAR",p.obj,f.v,p.bone,p.x,p.y,p.z,0f,0f,0f);
                    Function.Call("SET_OBJECT_VISIBLE",p.obj,true);
                }
                f.factoryCorner&=~flag;
                f.detachedCorner&=~flag;
            }
            f.cornerRetry&=~flag;
        }
    }

    void DamageFit(Fit f,int now) {
        if(f.objs.Count==0 || f.v==null || !f.v.Exists() || H(f.v)!=f.h)return;
        int checkedDoor=0,missing=0;
        bool panels=f.objs.Count!=0;
        int breakNow=0; bool releaseBonnet=false,probe=false;
        if(panels) {
            GTA.Native.Pointer hp=typeof(int);
            Function.Call("GET_CAR_HEALTH",f.v,hp);
            float engine=Function.Call<float>("GET_ENGINE_HEALTH",f.v);
            float tank=Function.Call<float>("GET_PETROL_TANK_HEALTH",f.v);
            int health=(int)hp;
            bool changed=!f.haveHealth || health!=f.hp || engine!=f.engine || tank!=f.tank;
            bool repaired=health>=995 && engine>=995f && tank>=995f;
            float oldLift=f.lift;
            if(repaired) {f.removed&=4;f.stray=0;f.lift=0f;}
            // FIX_CAR temporarily resets every mount, including the end
            // that was never hit. Require a damaged car and a persistent
            // missing mount before inferring loss from an object position.
            probe=!repaired && f.haveHealth;
            if(changed && f.haveHealth && !repaired && f.hitTime!=0 && unchecked(now-f.hitTime)<460) {
                float motor=f.engine-engine;
                breakNow=BreakMask(f.impulse,f.hp-health,motor,f.tank-tank);
                // Rear-engined cars can lose the whole front bumper with no
                // change in engine health. Use body loss from this impact,
                // never the car's absolute health or an old unrelated dent.
                float crush=Math.Max(motor,1.30f*(f.hp-health));
                releaseBonnet=breakNow==1 && crush>156f && f.impulse< -11.2f;
                if(f.impulse< -4.75f && crush>12f)f.lift=Math.Min(.205f,f.lift+.00094f*crush);
            }
            AccumulateDamage(f,now,health,engine,tank);
            if(f.wheelsOff)try {FilmWheelDamage(f);}catch(Exception ex){if(testSpawn)Log("wheel damage: "+ex.Message);}
            if(f.lift!=oldLift)f.forceMount=true;
            if(testSpawn && changed)Log("panel impact health "+health+" engine "+N(engine)+" tank "+N(tank)+" impulse "+N(f.impulse)+" tear "+breakNow+" lift "+N(f.lift));
            // Only release a genuine removable bumper when a corresponding
            // fitted fascia is present. Never remove a chassis or lip-only mount.
            if(breakNow!=0 && (f.removed&breakNow)==0) {
                foreach(List<int> group in f.objs.Values)foreach(int obj in group) {
                    PartRow cover;
                    if(!objPart.TryGetValue(obj,out cover) || !cover.panel || EndOf(cover)!=breakNow || cover.boneIdx<=0 ||
                       (cover.slot!="front bumper" && cover.slot!="rear bumper") || !Alive(obj) || lost.ContainsKey(obj))continue;
                    if((f.removed&breakNow)==0 && MM_CarHide(f.h,cover.boneIdx)>0) {
                        f.removed|=breakNow;Log("released bumper group "+cover.bone);
                    }
                }
            }
        }
        if(releaseBonnet)TearBonnet(f);
        int examined=0,absent=0;
        foreach(List<int> ids in f.objs.Values)foreach(int o in ids) {
            PartRow part;
            if(!objPart.TryGetValue(o,out part))continue;
            int door=part.slot=="hood"?4:DoorOf(part.bone);
            int end=EndOf(part);
            bool wreck=f.haveHealth && (f.hp<=0 || f.engine<=-900f);
            bool glass=part.slot=="tint" && door>=0 && door<4;
            if(!wreck && door<0 && end==0 && !lost.ContainsKey(o))continue;
            if(door>=0 && (checkedDoor&(1<<door))==0) {
                checkedDoor|=1<<door;
                if(door==4 && f.panelBone!=0 && f.held) {
                    if((f.removed&4)!=0)missing|=1<<door;
                } else if(Function.Call<bool>("IS_CAR_DOOR_DAMAGED",f.v,door))missing|=1<<door;
            }
            if(probe && end!=0 && (examined&end)==0 && (f.removed&end)==0 && !lost.ContainsKey(o) && Alive(o)) {
                examined|=end;
                if(MountGone(f.v,o)) {
                    absent|=end;
                    if((f.stray&end)!=0)f.removed|=end;
                }
            }
            bool hit=door>=0?((door==4 && (f.removed&4)!=0) || (missing&(1<<door))!=0):(f.removed&end)!=0;
            if(door==4 && hit){f.shopOpen=false;f.hoodPitch=0;f.hoodProgress=0;}
            if(glass && !Function.Call<bool>("IS_VEH_WINDOW_INTACT",f.v,door))hit=true;
            // The stock wreck has lost its finish. Never leave pristine
            // accessory shells hovering around the burned vehicle.
            if(wreck)hit=true;
            int when;
            if(!hit && !lost.ContainsKey(o))continue;
            if(!Alive(o))continue;
            if(lost.TryGetValue(o,out when)) {
                if(!hit || (when!=0 && unchecked(now-when)>6000)) {
                    if(debris.Remove(o))Function.Call("FREEZE_OBJECT_POSITION",o,false);
                    Function.Call("SET_OBJECT_COLLISION",o,false);
                    if(!hit){
                        if(f.panelBone!=0 && part.boneIdx==f.panelBone)MountPanel(f,mounted[o]);
                        else Function.Call("ATTACH_OBJECT_TO_CAR",o,f.v,part.boneIdx,part.x,part.y,part.z+BonnetHeight(f,part),BonnetPitch(f,part),0f,0f);
                        Function.Call("SET_OBJECT_VISIBLE",o,true);
                        lost.Remove(o);f.forceMount=true;Log("repaired "+part.model);
                    } else {
                        Function.Call("SET_OBJECT_VISIBLE",o,false);
                        Function.Call("ATTACH_OBJECT_TO_CAR",o,f.v,0,0f,0f,0f,0f,0f,0f);
                        lost[o]=0;
                    }
                }
            } else if(hit) {
                bool rigid=part.slot=="spoiler" || part.slot=="mirrors";
                if(wreck){Function.Call("SET_OBJECT_VISIBLE",o,false);rigid=false;}
                else if(part.panel){ReleaseSkin(f,part,o,now);rigid=true;}
                else if(rigid)Function.Call("DETACH_OBJECT_NO_COLLIDE",o,true);
                else Function.Call("SET_OBJECT_VISIBLE",o,false);
                lost[o]=rigid?now:0;Log("mount lost "+part.model+" debris "+part.panel);
            }
        }
        f.stray=absent;f.watchDoor=-1;
        for(int j=0;j<6;j++)if((missing&(1<<j))!=0) { f.watchDoor=j;break; }
    }
    [DllImport("VIMinimap.asi", CallingConvention=CallingConvention.Cdecl)]
    static extern int MM_DesignMounted(int id,int shown);
    void ArtMount(Fit f,bool on) {
        try {
            if(!on)foreach(Fit q in fits)
                if(q!=f && q.car==f.car && q.objs.ContainsKey("graphics") && Get(q.shown,"graphics")=="canvas")return;
            int n=Array.IndexOf(ExteriorProfiles,f.car);
            if(n>=0)MM_DesignMounted(8300+n,on?1:0);
        }catch(EntryPointNotFoundException){}
    }
    void DropSlot(Fit f, string slot)
    {
        List<int> l; if (!f.objs.TryGetValue(slot, out l)) return;
        foreach (int o in l) { DelObj(o); objPart.Remove(o); lost.Remove(o); debris.Remove(o); mounted.Remove(o); }
        f.objs.Remove(slot);
    }
    void AddObj(Fit f, string slot, int o) { List<int> l; if (!f.objs.TryGetValue(slot, out l)) { l = new List<int>(); f.objs[slot] = l; } l.Add(o); }
    // what the car shows: the parts of `want` (slot -> key, "" = stock) - only the slots that changed are rebuilt
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)]
    static extern float MM_HoodPitch(int handle,int bone);
    // GTA uses an unnormalised transform for objects mounted on a scaled bone.
    // Retain the original pivot and apply the fitted lid angle in chassis space.
    static void MountPanel(Fit f,Pending a) {
        float rx=f.hoodPitch+BonnetPitch(f,a.part);
        float c=(float)Math.Cos(rx),sn=(float)Math.Sin(rx);
        Function.Call("ATTACH_OBJECT_TO_CAR",a.obj,f.v,0,
            f.hinge.X+a.x,f.hinge.Y+a.y*c-a.z*sn,
            f.hinge.Z+a.y*sn+a.z*c+BonnetHeight(f,a.part),rx,0f,0f);
    }
    // With the original skin collapsed, opening the stock fragment creates
    // a second, independent physics drawable. Leave that hinge latched and
    // rotate only the complete fitted shell and its paintwork at the real pivot.
    void FollowBonnet(Fit f,float step) {
        if(f.panelBone==0)return;
        MM_HoodPitch(f.h,f.panelBone);
        float dt=step>0f && step<.15f?step:.01667f;
        if(!f.held && (f.nextLatch==0 || unchecked(Environment.TickCount-f.nextLatch)>=0)) {
            f.nextLatch=Environment.TickCount+90;
            GTA.Native.Pointer travel=typeof(float);
            Function.Call("GET_DOOR_ANGLE_RATIO",f.v,4,travel);
            if((float)travel>.004f && !Function.Call<bool>("IS_CAR_DOOR_DAMAGED",f.v,4)) {
                Function.Call("SHUT_CAR_DOOR",f.v,4);
                f.shopOpen=true;
            }
        }
        float old=f.hoodProgress;
        float q=f.shopOpen?Math.Min(1f,old+dt*1.32f):Math.Max(0f,old-dt*1.86f);
        f.hoodProgress=q;
        // Measured in car space through the full hinge arc. Leave room at the glass.
        float limit=f.hinge.Y>1.6f?-1.235f:
                    f.car=="huntley"?.862f:
                    f.car=="virgo"?1.005f:1.17f;
        f.hoodPitch=limit*(q*q*(3f-2f*q));
    }
    void MoveBonnet(Vehicle v,bool open) {
        Fit fit=FitOf(v);
        if(fit!=null && fit.panelBone!=0) {
            fit.shopOpen=open;
            if(open && !fit.held)Function.Call("SHUT_CAR_DOOR",v,4);
            fit.forceMount=true;
            Log("custom lid "+fit.car+" "+(open?"open":"closed"));
            return;
        }
        if(open)Function.Call("OPEN_CAR_DOOR",v,4);
        else Function.Call("SHUT_CAR_DOOR",v,4);
    }
    static bool CutPanel(string key) {
        return key=="hood1" || key=="hood2" || key=="hood3" || key=="hood4";
    }
    static string HoodInk(string car,string key,string standard) {
        switch(car+"_"+(key=="hood4"?"hood2":key)) {
            case "admiral_hood2":return "vh_admiral_v";
            case "admiral_hood3":return "vh_admiral_s";
            case "banshee_hood2":return "vh_banshee_v";
            case "comet_hood2":return "vh_comet_v";
            case "comet_hood3":return "vh_comet_s";
            case "coquette_hood2":return "vh_coquette_v";
            case "coquette_hood3":return "vh_coquette_s";
            case "dukes_hood2":return "vh_dukes_v";
            case "feltzer_hood2":return "vh_feltzer_v";
            case "feltzer_hood3":return "vh_feltzer_s";
            case "ruiner_hood2":return "vh_ruiner_v";
            case "ruiner_hood3":return "vh_ruiner_s";
            case "sabregt_hood2":return "vh_sabregt_v";
            case "sabregt_hood3":return "vh_sabregt_s";
            case "schafter_hood2":return "vh_schafter_v";
            case "schafter_hood3":return "vh_schafter_s";
            case "sentinel_hood2":return "vh_sentinel_v";
            case "sentinel_hood3":return "vh_sentinel_s";
            case "sultan_hood2":return "vh_sultan_v";
            case "supergt_hood3":return "vh_supergt_s";
            case "turismo_hood2":return "vh_turismo_v";
            case "turismo_hood3":return "vh_turismo_s";
        }
        return standard;
    }
    // These optional cowls sit on top of complete painted panels.
    // Each replacement includes its own inserts. The Cognoscenti ribbons span the hinge.
    static int[] CowlBones(string car) {
        switch(car) {
            case "cognoscenti":return new[]{43};
            case "schafter":return new[]{2};
            case "sultan":return new[]{44,45};
            case "dukes":return new[]{30,31,32};
            case "banshee":return new[]{14};
            case "faction": return new[]{5};
            case "ruiner": return new[]{2};
            case "sabregt": return new[]{6,7};
            case "sentinel": return new[]{5};
            case "supergt": return new[]{2};
            case "uranus": return new[]{12};
        }
        return new int[0];
    }
    static bool ReplaceBonnet(Fit f,int next) {
        int old=f.panelBone;
        if(old==next)return true;
        int bone=next==0?old:next;
        if(bone<=0 || (old!=0 && next!=0))return false;
        int[] extras=CowlBones(f.car);
        int done=0;
        // Check the paired native first. Do not blank a panel on older versions.
        try {
            if(next!=0){
                MM_HoodPitch(f.h,bone);
                if(!f.held && !Function.Call<bool>("IS_CAR_DOOR_DAMAGED",f.v,4))Function.Call("SHUT_CAR_DOOR",f.v,4);
            }
            for(;done<extras.Length;done++)
                if(MM_CarBone(f.h,extras[done],next==0?0:1)<0) return false;
            if(MM_CarBone(f.h,bone,next==0?0:3)<0)return false;
            f.panelBone=next;f.hoodPitch=0f;f.hoodProgress=0f;f.shopOpen=false;
            f.forceMount=true;
            return true;
        } finally {
            if(f.panelBone==old)
                while(done>0)MM_CarBone(f.h,extras[--done],old==0?0:1);
        }
    }
    bool Show(Fit f, Dictionary<string,string> want)
    {
        uint signature;
        if (f.v == null || !f.v.Exists() || f.h != H(f.v) || VanillaOf(f.v,out signature) != f.car) return false;
        List<Pending> add = new List<Pending>();
        Dictionary<string,string> change = new Dictionary<string,string>();
        bool committed = false, hiding = false;
        bool hadDesign=Get(f.shown,"graphics")=="canvas";
        bool canvasStock=Get(want,"hood")=="" && Get(want,"graphics")=="canvas" && serviceLids.ContainsKey(f.car);
        int previousPanel=f.panelBone;
        try
        {
            List<Slot> cat = Catalogue(f.car);
            foreach (Slot s in cat)
            {
                if(Variant(f.car)!=null && (s.id=="movie" || s.id=="restore" || s.id=="finish" || s.id=="tint" || SizeSlot(s.id)))continue;
                if (s.id=="full" || s.id=="wheelkit" || s.id=="glow" || s.id=="rims" || s.id=="tyres" || s.id=="rimpaint" || s.id=="bodykit") continue;
                string key = Get(want,s.id);
                if (key.Length>0 && !s.opts.Exists(x=>x.key==key)) return false;
                if (s.id=="weave" || s.id=="brakes" || s.id=="suspension" || s.id=="camber") { if (key!=Get(f.shown,s.id)) change[s.id]=key; continue; }
                bool corners=s.id=="fenders" && ((f.car=="sultan" && (key=="arch4" || key=="arch3"))
                    || (key=="arch3" && AdaptiveEnds(f.car)))
                    && (Get(want,"bumperf")!=Get(f.shown,"bumperf") || Get(want,"bumperr")!=Get(f.shown,"bumperr"));
                if(f.car=="sultan"){
                    if((s.id=="fenders" || s.id=="bumperr" || s.id=="bumperf") && FormedSultan(want)!=FormedSultan(f.shown))corners=true;
                    if((key=="bmpr3" || key=="bmpr4" || key=="bmpf3" || key=="bmpf4") && Get(want,"fenders")!=Get(f.shown,"fenders"))corners=true;
                    if((s.id=="diffuser" || s.id=="exhaust") && key.Length!=0 && Get(want,"bumperr")!=Get(f.shown,"bumperr"))corners=true;
                }
                if(f.car=="comet" && (key=="bmpf3" || key=="bmpr3" || key=="skirt4")
                   && (Get(want,"fenders")=="arch3")!=(Get(f.shown,"fenders")=="arch3"))corners=true;
                if(f.car=="futo" && (key=="bmpf3" || key=="bmpr3" || key=="skirt4")
                   && (Get(want,"fenders")=="arch3")!=(Get(f.shown,"fenders")=="arch3"))corners=true;
                if(f.car=="sentinel" && (key=="bmpf3" || key=="bmpr3" || key=="skirt4")
                   && (Get(want,"fenders")=="arch3")!=(Get(f.shown,"fenders")=="arch3"))corners=true;
                if(s.id=="graphics" && (key=="art4" || key=="canvas") && Get(want,"hood")!=Get(f.shown,"hood"))corners=true;
                if(s.id=="hood" && canvasStock && f.panelBone==0)corners=true;
                if (!corners && Current(f,s.id,key)) continue;
                if (key.StartsWith("wrap") && Get(f.shown,s.id).StartsWith(key.Split('-')[0]+"-") && Current(f,s.id,Get(f.shown,s.id)))
                {
                    change["wrapColour"]=key;
                    continue;
                }
                change[s.id]=key;
                if(key.Length==0 && s.id=="hood" && (canvasStock || (f.held && f.panelBone>0))){
                    PartRow lid;
                    if(!serviceLids.TryGetValue(f.car,out lid))return false;
                    // FIX_CAR would also repair tyres, doors, glass and body
                    // damage. Use an independent factory-shape panel until
                    // the next natural repair or garage reload instead.
                    string repl=f.car=="dukes" && ExtraOn(f.v,"extra_1")?"vstock_duk_bl":lid.model;
                    add.Add(new Pending{slot=s.id,model=repl,bone=lid.boneIdx,part=lid});
                }
                if (key.Length==0 || Pressed(f.car,s.id,key)) continue;
                int start = add.Count;
                foreach (PartRow row in parts)
                {
                    if (row.car!=f.car || (s.id=="tint" ? row.slot!="tint" : row.key!=key.Split('-')[0]) || !ExtraOn(f.v,row.bone)) continue;
                    if(f.car=="comet" && !CometProfile(row,Get(want,"fenders")))continue;
                    if(f.car=="futo" && !FutoProfile(row,Get(want,"fenders")))continue;
                    if(!EndProfile(row,Get(want,"bumperf"),Get(want,"bumperr")))continue;
                    if(f.car=="sentinel" && !SentinelProfile(row,Get(want,"fenders")))continue;
                    if(f.car=="sultan" && !SultanProfile(row,Get(want,"fenders"),Get(want,"bumperf"),Get(want,"bumperr")))continue;
                    if(row.key=="canvas" && row.bone=="chassis"){
                        var upload=Data("VI.Vinyl.Restore") as Func<string,int,bool>;
                        if(upload==null || !upload(f.car,row.id))return false;
                    }
                    if(row.slot=="hood" && CutPanel(row.key) && row.bone!="bonnet")continue;
                    string selected=row.model;
                    if(f.car=="sultan" && FormedSultan(want)){
                        switch(selected){
                            case "vw_sultan_box":selected="v20_sul_box";break;
                            case "vw_sultan_dl":selected="v20_sul_dl";break;
                            case "vw_sultan_dr":selected="v20_sul_dr";break;
                            case "vw_sultan_dam":selected="v20_sul_dam";break;
                            case "vw_sultan_rear":selected="v20_sul_rear";break;
                            case "vw_sultan_rs":selected="v20_sul_rs";break;
                            case "vw_sultan_xl":selected="v20_sul_xl";break;
                            case "vw_sultan_xr":selected="v20_sul_xr";break;
                            case "vw_sultan_int":selected="v20_sul_int";break;
                            case "vw_sultan_aft":selected="v20_sul_aft";break;
                        }
                    }
                    if(f.car=="dukes" && row.slot=="hood" && ExtraOn(f.v,"extra_1"))
                        selected="vh_duk_bl"+row.key.Substring(4);

                    if(row.key=="art4" && CutPanel(Get(want,"hood"))) {
                        if(row.bone!="bonnet" && Array.IndexOf(CowlBones(f.car),row.boneIdx)>=0)continue;
                        if(row.bone=="bonnet")selected=HoodInk(f.car,Get(want,"hood"),selected);
                    }
                    PartRow fitRow=row.ForSkeleton(signature);
                    if(fitRow==null)return false;
                    add.Add(new Pending { slot=s.id, model=selected, bone=fitRow.boneIdx, x=fitRow.x,y=fitRow.y,z=fitRow.z, part=fitRow });
                }
                if (add.Count==start) return false;
            }
            bool imported=Variant(f.car)!=null;
            if(imported)foreach(string id in WheelSlots) {
                string opt=Get(want,id);
                if(opt!="" && (Get(want,"rims")=="" || !cat.Exists(group=>group.id==id && group.opts.Exists(choice=>choice.key==opt))))return false;
            }
            string rim=Get(want,"rims"), tyre=Get(want,"tyres");
            if (tyre.Length==0) tyre="street";
            string ink=Get(want,"rimpaint");
            if (ink.Length!=0 && (rim.Length==0 || !IsRgb(ink))) return false;
            bool paint=rim.Length!=0 && (ink.Length!=0 || rim.EndsWith("b"));
            int index=rim.Length>1 ? Array.FindIndex(RIMS,x=>x[0]==rim.Substring(0,rim.Length-1)) : -1;
            string brakes=Get(want,"brakes");
            int grade=brakes.Length==0?FactoryBrake(f.car):Array.FindIndex(BRAKE,k=>k[0]==brakes);
            if(grade<0)return false;
            if(rim.Length==0 && brakes.Length!=0)return false;
            if(rim.Length>0 && (index<0 || !cat.Exists(x=>x.id=="rims" && x.opts.Exists(y=>y.key==rim))))return false;
            int bank=f.rack;
            if(rim.Length>0 && bank<0){
                bank=0;while(bank<12 && fits.Exists(x=>x!=f && x.rack==bank))bank++;
                if(bank>=12){Log("No free wheel mount");return false;}
            }
            string wheelKey=rim.Length>0 ? (paint?"b":"c")+" "+tyre+" "+grade : "";
            if(imported && rim!="")wheelKey+=" "+SizeKey(want);
            int nextTag=f.rimTag;
            if(rim!=Get(f.shown,"wheelFace"))change["wheelFace"]=rim;
            if (ink!=Get(f.shown,"rimpaint")) change["rimpaint"]=ink;
            WheelRow w = null;
            if (!Current(f,"wheels",wheelKey) && cat.Exists(x=>x.id=="rims"))
            {
                change["wheels"]=wheelKey;
                if (wheelKey.Length>0)
                {
                    if (!wheelRows.TryGetValue(f.car,out w) ||
                            !(imported?(Radial(want)!="" && cat.Find(x=>x.id=="tyres").opts.Exists(x=>x.key==tyre)):cat.Find(x=>x.id=="tyres").opts.Exists(x=>x.key==tyre))) return false;
                    nextTag=paint ? 5024+40*bank : 0;
                    string face=RIMS[bank][0]+(paint?"b":"c");
                    string rm="vims_rim_"+face+"_24", tm="vims_ty_"+tyre+"_"+Cm(w.outer)+"_"+Cm(w.width);
                    if(imported)tm=Radial(want);
                    for (int k=0;k<4;k++)
                    {
                        add.Add(new Pending { slot="wheels", model=tm, bone=w.bones[k] });
                        add.Add(new Pending { slot="wheels", model=rm, bone=w.bones[k], x=0f });
                        if(w.hubs[k]<=0 || w.hubs[k]==w.bones[k])return false;
                        add.Add(new Pending { slot="wheels", model="iv_disc"+bank+(k<2?"0":"1")+"_26",bone=w.bones[k] });
                        add.Add(new Pending { slot="wheels", model="iv_clamp"+grade+(k<2?"0":"1")+"_"+(imported?RimCm(want).ToString():Cm(w.rim)),bone=w.hubs[k] });
                    }
                }
            }
            if (change.Count==0) return FilmStyleApply(f,want);
            if (!Stage(f,add)) return false;
            if (w!=null && !f.wheelsOff)
            {
                hiding=true; f.wheelsOff=true;
                for (int k=0;k<4;k++)
                    if (MM_CarBone(f.h,w.bones[k],2)<0 || (w.hubs[k]>=0 && MM_CarBone(f.h,w.hubs[k],4+w.bones[k])<0))
                        throw new Exception("wheel attachment capacity");
            }
            string bonnet;
            if(change.TryGetValue("hood",out bonnet)) {
                int next=0;
                if(CutPanel(bonnet) || canvasStock || (f.held && f.panelBone>0 && bonnet.Length==0)) {
                    Pending lid=add.Find(o=>o.slot=="hood" && o.obj!=0 && o.part!=null && o.part.panel && o.part.bone=="bonnet");
                    if(lid==null || lid.bone<=0)return false;
                    next=lid.bone;
                    f.hinge=new Vector3(lid.part.px,lid.part.py,lid.part.pz);
                }
                if(!ReplaceBonnet(f,next))return false;
            }
            string wide=Get(want,"fenders");
            if ((change.ContainsKey("suspension") || change.ContainsKey("camber") || wide!=Get(f.shown,"fenders")) &&
                !SuspApply(f.v,f.car,Get(want,"suspension"),Get(want,"camber"),wide)) return false;
            if(f.panelBone>0)foreach(Pending piece in add)if(piece.bone==f.panelBone)MountPanel(f,piece);
            if(index>=0 && (change.ContainsKey("wheels") || change.ContainsKey("wheelFace"))) {
                int faceChoice=index+1;
                WheelRow dims=wheelRows[f.car];
                // Full inner return for the explicitly verified 32/24 Drift tyre only.
                if(faceChoice==5 && RIMS[index][0]=="dish" && tyre=="drift" && Cm(dims.rim)=="24" &&
                   Cm(dims.width)=="24" && Cm(dims.outer)=="32")faceChoice=47;
                if(MM_RimFace(bank,faceChoice,imported?RimCm(want):(int)Math.Round(dims.rim*100f),discKinds[grade])!=1)return false;
                f.rack=bank;
            }
            if(imported && change.ContainsKey("wheels")){
                if(!WheelSpacing(f,Get(want,"offset")))return false;
                foreach(string code in WheelSlots)f.shown[code]=Get(want,code);
                if(rim!="")Log("movie: wheel size "+f.car+" "+Radial(want)+" bead="+RimCm(want)+" offset="+Get(want,"offset"));
            }
            foreach (KeyValuePair<string,string> kv in change)
            {
                if(kv.Key=="wrapColour") { f.shown["graphics"]=kv.Value;continue; }
                DropSlot(f,kv.Key);
                f.shown[kv.Key]=kv.Value;
                if(Pressed(f.car,kv.Key,kv.Value))f.objs[kv.Key]=new List<int>();
                if (kv.Key=="spoiler") StockSpoiler(f,kv.Value.Length>0);
                if (kv.Key=="wheels" && kv.Value.Length==0) WheelsStock(f);
            }
            foreach (Pending a in add)
            {
                mounted[a.obj]=a;f.hadPos=false;f.previous=Vector3.Zero;
                AddObj(f,a.slot,a.obj);
                if (a.part!=null) objPart[a.obj]=a.part;
            }
            f.rimTag=rim.Length==0 ? 0 : nextTag;
            if(imported && w!=null && change.ContainsKey("wheels")){
                f.cornerRetry|=f.factoryCorner;
                f.detachedCorner=0;
                if(f.haveHealth)try {FilmWheelDamage(f);}catch(Exception ex){if(testSpawn)Log("wheel remount: "+ex.Message);}
            }
            committed=true;
            if(f.rack>=0 && change.ContainsKey("wheels")){
                f.rotorClass=discKinds[grade];
                int tint=Convert.ToInt32(BRAKE[grade][4],16);
                MM_PartPaint(grade<3?9650+grade:6022+(grade-3)*40,(tint>>16)/255f,((tint>>8)&255)/255f,(tint&255)/255f);
                if(testSpawn)Log("brake hardware "+f.car+" "+BRAKE[grade][1]+" disc "+discKinds[grade]);
                RotorFinish(f,true);
            }
            if(change.ContainsKey("hood")){
                f.returning=f.panelBone>0 && change["hood"].Length==0;
                if(f.panelBone==0)f.held=false;
                try {ServiceBonnet(f);}catch(Exception ex){Log("bonnet detach failed "+ex.Message);}
            }
            if(f.car=="cognoscenti") {
                // Extra 5 spans the windshield and bonnet even with a stock lid.
                bool custom=Get(want,"hood").Length!=0 || Get(want,"graphics").Length!=0 ||
                    Get(want,"lip").Length!=0 || Get(want,"skirts").Length!=0 ||
                    Get(want,"fenders").Length!=0 || Get(want,"bumperf").Length!=0 ||
                    Get(want,"bumperr").Length!=0 || Get(want,"spoiler").Length!=0 ||
                    Get(want,"mirrors").Length!=0 || Get(want,"rims").Length!=0;
                MM_CarBone(f.h,43,custom?1:0);
            }
            bool hasDesign=Get(f.shown,"graphics")=="canvas";
            if(hasDesign || hadDesign)ArtMount(f,hasDesign);
            if (f.rimTag!=0 && (change.ContainsKey("rimpaint") || change.ContainsKey("wheels"))) ApplyRimColour(f);
            if (change.ContainsKey("tint")) TintFit(f,Get(want,"tint"));
            if(change.ContainsKey("skirts") || change.ContainsKey("fenders") || change.ContainsKey("bumperf") || change.ContainsKey("bumperr") || change.ContainsKey("mirrors") || change.ContainsKey("exhaust"))WheelOpenings();
            if (change.ContainsKey("wrapColour") || change.ContainsKey("weave") || add.Count>0) { try { MM_PartRescan(); } catch {} PaintFit(f); }
            Log("fit "+f.car+" "+string.Join(", ",new List<string>(change.Values).ToArray())+" ("+add.Count+" new objects)");
            return FilmStyleApply(f,want);
        }
        catch (Exception ex) { Log("fit failed "+f.car+": "+ex.Message); return false; }
        finally
        {
            if (!committed)
            {
                foreach (Pending a in add) if (a.obj!=0) DelObj(a.obj);
                if(f.panelBone!=previousPanel)ReplaceBonnet(f,previousPanel);
                if (hiding) WheelsStock(f);
            }
        }
    }
    void WheelsStock(Fit f)
    {
        f.factoryCorner=f.cornerRetry=f.detachedCorner=0;
        ReleaseRims(f);
        if (!f.wheelsOff) return;
        if(Variant(f.car)!=null && f.trackLF>0f)try{WheelSpacing(f,"");}catch{}
        if(wheelStep)try {MM_CarWheelStep(f.h,0f,0f,0f);}catch(EntryPointNotFoundException){wheelStep=false;}
        WheelRow w;
        if (wheelRows != null && wheelRows.TryGetValue(f.car, out w)) for (int k = 0; k < 4; k++) { try { MM_CarBone(f.h, w.bones[k], 0); if (w.hubs[k] >= 0) MM_CarBone(f.h, w.hubs[k], 0); } catch { } }
        f.wheelBasis=false;f.wheelDt1=f.wheelDt2=0f;f.wheelsOff = false; Log("stock wheels back on " + f.car);
    }
    // Keep a Full Kit, the corresponding Body Kit and its individual pieces
    // separately addressable. Cosmetic swaps do not buy power or change physics.
    static readonly string[][] STUDIO={
        new[]{"kitworks","Liberty Cup","step","FF2452","4"},
        new[]{"kitnord","GT Twin Plane","duo","FF2452","4"},
        new[]{"kitrs","Circuit RS","gunmetal","FF2452","4"},
        new[]{"kitstreet","Dockside","sweep","12CFE9","0"},
        new[]{"kitrace","Redline","rally","FF2452","1"},
        new[]{"kitcarbon","Carbon Circuit","gunmetal","7042FF","0"},
        new[]{"kitclub","Club Sport","legacy","D8A352","1"},
        new[]{"kitnight","After Hours","duo","12CFE9","1"},
        new[]{"kitdrift","Switchback","step","FF6721","0"},
        new[]{"kittour","Touring S","sweep","C6C8C9","2"},
        new[]{"kitbay","Bayside","step","FF6721","3"},
        new[]{"kitgt","Midnight GT","gunmetal","326378","2"},
        new[]{"kitlux","Executive","touring","343B43","2"},
        new[]{"kitv8","Street Eight","legacy","EFE3CA","2"},
        new[]{"kitmount","Hill Climb","rally","FF2452","3"},
        new[]{"kitcoast","Coastal","duo","C19253","2"},
        new[]{"kittime","Apex Works","attack","A7EA19","1"} };
    static string WrapKey(List<Slot> cat,string[] recipe)
    {
        string code="wrap"+recipe[4]+"-"+recipe[3];
        Slot art=cat.Find(s=>s.id=="graphics");
        return art!=null && art.opts.Exists(o=>o.key==code)?code:"wrap0-"+recipe[3];
    }
    static readonly string[][] WPACK={
        new[]{"legacy","Heritage Gold","Gold cross-spokes, polished lip and semi-slicks.","5950","meshb","race","CA944A"},
        new[]{"sweep","Apex Silver","Silver split fives with street tyres.","5250","forkb","street","BEC4CE"},
        new[]{"duo","Club Bronze","Bronze split spokes, polished hoop and street tyres.","4800","yspokeb","street","AF794F"},
        new[]{"gunmetal","Carbon Grey","Graphite ten-spokes with semi-slicks.","5550","vtenb","race","6B717B"},
        new[]{"step","Deep Five","Pearl white five-spokes with drift tyres.","4950","dishb","drift","E5E1D8"},
        new[]{"clubs","Club Spec","Satin split spokes with racing rubber.","3350","splitb","race",""},
        new[]{"midnight","Midnight Run","Bronze lattice rims with drift tyres.","5200","laceb","drift","BD7D49"},
        new[]{"rally","Rally Gravel","Porcelain five-spokes with block tread.","3450","fiveb","off","E9DFCA"},
        new[]{"touring","Grand Touring","Chrome Arco wheels with street tyres.","3950","arcc","street",""},
        new[]{"attack","Time Attack","Champagne Hexagon rims with semi-slick tyres.","5450","deltab","race","D7994A"} };
    static readonly string[][] COACH_COLOURS={
        new[]{"C6C8C9","Silver"},new[]{"343B43","Graphite"},new[]{"C19253","Brass"},new[]{"EFE3CA","Ivory"},new[]{"7B2735","Wine"},new[]{"326378","Petrol"} };
    static readonly string[][] WRAP_COLOURS={
        new[]{"12CFE9","Ice"},new[]{"FF6721","Lava"},new[]{"A7EA19","Acid"},new[]{"7042FF","Iris"},new[]{"FF2452","Cherry"},new[]{"D8A352","Gold"} };
    static bool IsRgb(string s)
    {
        int value; return s!=null && s.Length==6 && int.TryParse(s,NumberStyles.AllowHexSpecifier,CultureInfo.InvariantCulture,out value);
    }
    void ApplyRimColour(Fit f)
    {
        if (f.rimTag==0) return;
        string ink=Get(f.shown,"rimpaint");
        int rgb=IsRgb(ink) ? Convert.ToInt32(ink,16) : 0x16171A;
        try { MM_PartPaint(f.rimTag,(rgb>>16)/255f,((rgb>>8)&255)/255f,(rgb&255)/255f); }
        catch (Exception ex) { Log("rim paint: "+ex.Message); }
    }
    [DllImport("VIMinimap.asi", CallingConvention=CallingConvention.Cdecl)]
    static extern int MM_PartWear(int id,int dirt,int scuff);
    static readonly string[] ExteriorProfiles="admiral banshee blista buccaneer cavalcade chavos cognoscenti comet coquette df8 dilettante dukes emperor esperanto faction feltzer feroci fortune futo habanero hakumai huntley infernus ingot intruder landstalker lokus manana marbella merit oracle patriot perennial peyote pinnacle pmp600 premier pres primo rancher rebla ruiner sabre sabregt schafter sentinel solair stalion stratum sultan sultanrs supergt turismo uranus vigero vincent virgo voodoo washington willard".Split(' ');
    static int RoadDirt(Vehicle v){
        GTA.Native.Pointer n=typeof(float);
        Function.Call("GET_VEHICLE_DIRT_LEVEL",v,n);
        float d=(float)n;
        return d>0f ? Math.Min(15,(int)(d+.5f)):0;
    }
    static void FinishTrim(int n,int dirt,int wear,string coat){
        if(n<0)return;
        float gloss=coat=="dry"?.055f:coat=="wet"?.985f:coat=="silk"?.395f:.26f;
        float spec=gloss*(1f-.036f*dirt-.065f*wear);
        MM_PartPaint(9300+n,spec,spec,spec);
        MM_PartPaint(9400+n,gloss,gloss,gloss);
        MM_PartPaint(9000+n,gloss,gloss,gloss);
        MM_PartPaint(9100+n,.15294f,.15686f,.16863f);
        MM_PartPaint(9200+n,.84314f,.84314f,.87059f);
        for(int j=9000;j<=9200;j+=100)MM_PartWear(j+n,dirt,wear);
    }
    void PaintFit(Fit f)
    {
        if (f.v == null || !f.v.Exists()) return; ApplyRimColour(f); float[] c = CarRgb(f.v);
        if(f.objs.Count==0)return;
        int dirt=0, wear=0;
        try{
            dirt=RoadDirt(f.v);
            float severity=f.haveHealth?Math.Max(1000-f.hp,.58f*(1000f-Math.Min(f.engine,f.tank))):0f;
            wear=severity>375?3:severity>126?2:severity>24?1:0;
            string coat=Get(f.shown,"weave");
            FinishTrim(Array.IndexOf(ExteriorProfiles,f.car),dirt,wear,coat);
            if(f.objs.ContainsKey("exhaust"))FinishTrim(60,dirt,wear,coat);
            if(f.rimTag>0)MM_PartWear(f.rimTag,dirt,wear);
            if(testSpawn && f.v==car && (f.lastDirt!=dirt || f.lastWear!=wear))
                Log("exterior "+f.car+" dirt "+dirt+" wear "+wear+" zones "+f.brokenEnds);
            f.lastDirt=dirt;f.lastWear=wear;
        }catch(Exception ex){if(testSpawn)Log("exterior unavailable "+ex.Message);}
        string[] pad=Get(f.shown,"cabin").Split('-');
        int trim=pad.Length==2 && IsRgb(pad[1]) ? Convert.ToInt32(pad[1],16) : 0;
        string[] ink=Get(f.shown,"graphics").Split('-');
        int rgb=ink.Length==2 && IsRgb(ink[1]) ? Convert.ToInt32(ink[1],16) : 0x12CFE9;
        foreach (KeyValuePair<string,List<int>> kv in f.objs)
            foreach (int o in kv.Value) {
                PartRow r;
                if (!objPart.TryGetValue(o,out r)) continue;
                if(!r.paint) {
                    if(r.slot=="tint" || r.key=="canvas")try{MM_PartWear(r.id,dirt,r.key=="canvas"?wear:0);}catch{}
                    continue;
                }
                try {
                    if (r.slot=="cabin") MM_PartPaint(r.id,(trim>>16)/255f,((trim>>8)&255)/255f,(trim&255)/255f);
                    else if (r.slot=="graphics") MM_PartPaint(r.id,(rgb>>16)/255f,((rgb>>8)&255)/255f,(rgb&255)/255f);
                    else MM_PartPaint(r.id,c[0],c[1],c[2]);
                    if(r.slot!="cabin") {
                        int zone=r.slot=="hood"?1:r.slot=="spoiler"?2:EndOf(r);
                        int local=zone!=0 && f.brokenEnds!=0 && (f.brokenEnds&zone)==0?0:wear;
                        MM_PartWear(r.id,dirt,local);
                    }
                } catch {}
            }
    }
    // every second: cars gone take their parts with them; a car from his garage that comes near gets its mods back

    // The Eclipse is a liftback on a coupe donor. If its hatch has
    // separated, clear the independently breakable rear glass once.
    // Let the game's own FIX_CAR restore both. No changes to door angles.
    static readonly HashSet<int> LiftGlassIDs = new HashSet<int>(Array.ConvertAll(
        Array.FindAll(Films, delegate(Film m){return m.stock=="iv6ecl";}),
        delegate(Film m){return m.hash;}));
    readonly List<Vehicle> nearbyLiftbacks=new List<Vehicle>();
    readonly HashSet<int> shedLiftGlass=new HashSet<int>();
    int glassUpdate;
    void CheckLiftGlass(Vehicle candidate) {
        if(candidate==null || !candidate.Exists() || !LiftGlassIDs.Contains(candidate.Model.Hash))return;
        int id=H(candidate);
        if(!Function.Call<bool>("IS_CAR_DOOR_DAMAGED",candidate,5)){
            shedLiftGlass.Remove(id);return;
        }
        if(shedLiftGlass.Contains(id))return;
        string name=VanillaOf(candidate);
        if(name==null || Variant(name)==null || Variant(name).stock!="iv6ecl")return;
        if(MM_CarHide(id,48)==1){
            if(shedLiftGlass.Count>256)shedLiftGlass.Clear();
            shedLiftGlass.Add(id);
            if(testSpawn)Log("hatch glass released "+name);
        }
    }
    void LiftCheck(Vehicle current){
        int t=Environment.TickCount;
        if(glassUpdate!=0 && unchecked(t-glassUpdate)<0)return;
        glassUpdate=t+165;
        try {
            CheckLiftGlass(current);
            if(testSpawn && car!=current)CheckLiftGlass(car);
            foreach(Vehicle other in nearbyLiftbacks)if(other!=current && (!testSpawn || other!=car))CheckLiftGlass(other);
        }catch(Exception ex){glassUpdate=t+3000;if(testSpawn)Log("hatch check failed "+ex.Message);}
    }

    void FitsKeep()
    {
        try { MM_CarBone(0, 0, 0); } catch { }      // (the plugin forgets cars that are gone)
        for (int i = fits.Count - 1; i >= 0; i--)
        {
            Fit f = fits[i]; bool alive = false; try { alive = f.v != null && f.v.Exists() && H(f.v) == f.h; } catch { }
            if(!alive)ReleaseTint(f);else MaintainStyle(f);
            if (!alive) { if(Get(f.shown,"graphics")=="canvas")ArtMount(f,false); foreach (string s in new List<string>(f.objs.Keys)) DropSlot(f, s); ReleaseRims(f);fits.RemoveAt(i); Log("car gone: its mods taken off (" + f.car + ")"); continue; }
            if (f.gid == 0 && f.bought.Count > 0) { int g = GarageId(f.v); if (g > 0) { f.gid = g; Save(f); } }      // (registered after the mods)
            if (f.bought.Count == 0 && f.objs.Count == 0 && f != ShopFitNow() && !(IsMovie(f.car) && NeutralSaved(f.v))) { ReleaseRims(f);fits.RemoveAt(i); continue; }
            if (f != shopFit && f.objs.Values.Count > 0)
            {
                foreach (List<int> list in f.objs.Values)
                    if (!list.TrueForAll(Alive)) { Show(f, f.bought); break; }
            }
            PaintFit(f);
        }
        if (Environment.TickCount > ownNext)
        {   // his garage cars near him (every 3 s; each car looked at once a minute)
            ownNext = Environment.TickCount + 3000.0; if (ownChecked.Count > 400 || Environment.TickCount % 60000 < 3000) ownChecked.Clear();
            SavedLoad();
            Vehicle[] vs = null; try { vs = World.GetVehicles(Player.Character.Position, 80f); } catch { }
            nearbyLiftbacks.Clear();
            if (vs == null) return;
            foreach(Vehicle other in vs)if(other!=null && other.Exists() && LiftGlassIDs.Contains(other.Model.Hash))nearbyLiftbacks.Add(other);
            foreach (Vehicle v in vs)
            {
                if (v == null || !v.Exists() || FitOf(v) != null) continue; int h = H(v); if (ownChecked.Contains(h)) continue; ownChecked.Add(h);
                int g = GarageId(v); if (g <= 0) continue;
                Film vehicle=Variant(v.Model.Hash);
                if(vehicle!=null) {
                    string[] style=FilmSettings(v);
                    if(style!=null && (Array.Exists(style,t=>t!="") || NeutralSaved(v)) && VanillaOf(v)==vehicle.model) {
                        Fit owned=FitMake(v,vehicle.model);
                        if(Show(owned,owned.bought))Log("movie: restored accessories "+vehicle.model+" gid="+g);
                    }
                    continue;
                }
                Dictionary<string, string> sv; if (!saved.TryGetValue(SaveKey(g), out sv)) continue;
                string car = VanillaOf(v); if (car == null || car != Get(sv, "car")) continue;
                Fit f = FitMake(v, car); if (Show(f, f.bought)) Log("garage car " + g + " (" + car + "): its mods back on");
            }
        }
    }
    Fit shopFit;
    Fit ShopFitNow() { return shopFit; }
    // ---- the save: per character, per garage car: "c|gid|car=sultan|lip=lip2|rims=fivec|..."
    static int CurChar() { object o = Data("VI.Character"); if (o is int) { int c = (int)o; return c < 0 ? 0 : c > 7 ? 7 : c; } return 0; }
    string SaveKey(int gid) { return CurChar() + "|" + gid; }
    Dictionary<string, Dictionary<string, string>> SavedLoad()
    {
        if (saved != null) return saved; saved = new Dictionary<string, Dictionary<string, string>>();
        try
        {
            string p = Path.Combine(dir, "scripts\\VIModShop.state"); if (!File.Exists(p)) return saved;
            foreach (string ln in File.ReadAllLines(p))
            {
                string[] f = ln.Split('|'); if (f.Length < 3) continue; Dictionary<string, string> d = new Dictionary<string, string>();
                for (int i = 2; i < f.Length; i++) { int e = f[i].IndexOf('='); if (e > 0) d[f[i].Substring(0, e)] = f[i].Substring(e + 1); }
                saved[f[0] + "|" + f[1]] = d;
            }
        }
        catch (Exception ex) { Log("state: " + ex.Message); }
        Log("state: " + saved.Count + " garage car(s) with mods");
        return saved;
    }
    void Save(Fit f)
    {
        if (f.gid <= 0) return; SavedLoad(); Dictionary<string, string> d = new Dictionary<string, string>(); d["car"] = f.car;
        foreach (KeyValuePair<string, string> kv in f.bought) if (kv.Value.Length > 0) d[kv.Key] = kv.Value;
        if (d.Count > 1) saved[SaveKey(f.gid)] = d; else saved.Remove(SaveKey(f.gid));
        try
        {
            List<string> l = new List<string>();
            foreach (KeyValuePair<string, Dictionary<string, string>> kv in saved) { StringBuilder sb = new StringBuilder(kv.Key); foreach (KeyValuePair<string, string> e in kv.Value) sb.Append("|" + e.Key + "=" + e.Value); l.Add(sb.ToString()); }
            string path = Path.Combine(dir, "scripts\\VIModShop.state"), tmp = path + ".tmp"; File.WriteAllLines(tmp, l.ToArray());      // (the old file stays whole until the new one is)
            if (File.Exists(path)) { try { File.Replace(tmp, path, null); } catch { File.Copy(tmp, path, true); File.Delete(tmp); } } else File.Move(tmp, path);
        }
        catch (Exception ex) { Log("save: " + ex.Message); }
    }
    // ---- the screen
    static string GlowKey(Vehicle v)
    {
        try {
            Func<Vehicle,string> read=Data("VI.Drive.Parts") as Func<Vehicle,string>;
            if(read!=null) { string[] a=read(v).Split('|'); if(a.Length>2 && a[2]!="-1") return "n"+a[2]; }
        } catch {}
        return "";
    }
[StructLayout(LayoutKind.Sequential)]
    struct WellInstance {
        public int model,style,handle;
        public float x,y,z,px,py,pz;
    }
    [DllImport("VIMinimap.asi", CallingConvention=CallingConvention.Cdecl)]
    static extern int MM_Wells([In] WellInstance[] rows,int n);
    readonly WellInstance[] activeWells=new WellInstance[12];
    bool hadWells,wellFail;
    void WheelOpenings(){
        int n=0;
        foreach(Fit f in fits) {
            if(n>=activeWells.Length || (!f.objs.ContainsKey("fenders") && !f.objs.ContainsKey("skirts") && !f.objs.ContainsKey("bumperf") && !f.objs.ContainsKey("bumperr") && !f.objs.ContainsKey("mirrors") && !f.objs.ContainsKey("exhaust")) || f.v==null || !f.v.Exists() || H(f.v)!=f.h)continue;
            string key=Get(f.shown,"fenders");
            int style=key=="arch1"?1:key=="arch2"?2:key=="arch3"?3:key=="arch4"?4:0;
            if(!f.objs.ContainsKey("fenders"))style=0;
            string sill=Get(f.shown,"skirts");
            if(f.objs.ContainsKey("skirts") && sill.Length==6 && sill.StartsWith("skirt") && sill[5]>='1' && sill[5]<='5')
                style+=5*(sill[5]-'0');
            // Exchange only the painted triangles of these bumpers and mirror caps.
            string front=Get(f.shown,"bumperf"),rear=Get(f.shown,"bumperr");
            if(f.objs.ContainsKey("bumperf") && (front=="bmpf1"||front=="bmpf2"))style|=32;
            if(f.objs.ContainsKey("bumperr") && (rear=="bmpr1"||rear=="bmpr2"||(f.car=="comet" && rear=="bmpr3")))style|=64;
            if(f.objs.ContainsKey("mirrors") && Get(f.shown,"mirrors")!="")style|=128;
            if(f.objs.ContainsKey("exhaust") && Get(f.shown,"exhaust")!="")style|=256;
            int model=Array.IndexOf(ExteriorProfiles,f.car)+1;
            if(model==50 && f.car=="sultan" && FormedSultan(f.shown)
                && f.objs.ContainsKey("fenders") && f.objs.ContainsKey("skirts")
                && f.objs.ContainsKey("bumperf") && f.objs.ContainsKey("bumperr")){
                model=1050;
                style|=96;
            }
            if(style==0 || model<=0 || f.hp<=0 && f.haveHealth)continue;
            Vector3 pos=f.v.Position;
            Vector3 past=f.wellPrev;
            Vector3 dp=pos-past;
            if(!f.wellChecked || dp.X*dp.X+dp.Y*dp.Y+dp.Z*dp.Z>64f)past=pos;
            activeWells[n++]=new WellInstance{model=model,style=style,handle=f.h,
                x=pos.X,y=pos.Y,z=pos.Z,px=past.X,py=past.Y,pz=past.Z};
            f.wellPrev=pos;
            f.wellChecked=true;
        }
        if(hadWells||n>0) {
            if(MM_Wells(activeWells,n)==0 && !wellFail) {wellFail=true;Log("wheel opening data not available");}
            hadWells=n>0;
        }
    }

    void ShopTick()
    {
        RetireFilms();
        WheelOpenings();
        double now = Environment.TickCount;
        if(fits.Count>0 && (damageNext==0 || unchecked(Environment.TickCount-damageNext)>=0)) {
            damageNext=Environment.TickCount+180;
            foreach(Fit f in fits)try {DamageFit(f,Environment.TickCount);}catch(Exception ex) {Log("damage check "+ex.Message);damageNext=Environment.TickCount+3000;break;}
        }
        if (now > fitsNext) { fitsNext = now + 1000.0; try { FitsKeep(); } catch (Exception ex) { Log("keep: " + ex.Message); } }
        string wk = Data("VI.Waink.Shop") as string; Vehicle v = null;
        try { Ped me = Player.Character; if (me.isInVehicle()) v = me.CurrentVehicle; } catch { }
        LiftCheck(v);
        if (string.IsNullOrEmpty(wk) || v == null || !v.Exists()) { if (menuPub != null || shopFit != null) ShopClose(); return; }
        string car = VanillaOf(v);
        if(car==null) {
            Pub("VI.ModShop.Cmd",null);
            if(menuPub!=null || shopFit!=null)ShopClose();
            return;
        }
        if(Variant(car)!=null && FitOf(v)==null && GarageId(v)>0){shopFit=FitMake(v,car);Show(shopFit,shopFit.bought);}
        bool tabOpen = Recent("VI.ModShop.Open", 400);
        string cmd = Data("VI.ModShop.Cmd") as string; if (cmd != null) { Pub("VI.ModShop.Cmd", null); if (car != null) ShopDo(v, car, cmd);
            if(cmd.StartsWith("buy movie ") || cmd.StartsWith("buy finish ") || cmd.StartsWith("buy restore "))return;
            if(cmd=="buy graphics canvas"){
                Fit active=FitOf(v);
                Pub("VI.Vinyl.Result",active!=null && Get(active.bought,"graphics")=="canvas" && Current(active,"graphics","canvas")?"ok":"failed");
            } }
        string hv = tabOpen ? Data("VI.ModShop.Hover") as string : null;
        if (car!=null && hv!=null && hv.StartsWith("buy glow "))
        {
            string code=hv.Substring(9); int index;
            if(code=="stock") index=-1;
            else if(code.Length<2 || !int.TryParse(code.Substring(1),out index)) index=-1;
            Pub("VI.ModShop.Glow",new int[]{Environment.TickCount,H(v),index});
        }
        else Pub("VI.ModShop.Glow",null);
        if (hv != hoverLast) { hoverLast = hv; hoverAt = now; }
        if (car != null && hv != hoverDone && now - hoverAt >= 200) { hoverDone = hv; try { Preview(v, car, hv); } catch (Exception ex) { Log("preview: " + ex.Message); } }
        if (menuDirty || now > menuNext) { menuDirty = false; menuNext = now + 400.0; Publish(v, car); }
    }
    void ShopClose()
    {
        Pub("VI.ModShop.Glow",null); Pub("VI.ModShop.Menu", null); Pub("VI.ModShop.Cam", null); menuPub = null; menuGroup = "pro"; menuCat = null; menuBack = -1; hoverLast = null; hoverDone = "?"; camSlot = null;
        Bonnet(null,false); mixer=0; increment=16; mixing=false;
        if (shopFit != null) { try { Show(shopFit, shopFit.bought); } catch { } shopFit = null; }
        Log("shop closed");
    }
    void Preview(Vehicle v, string car, string hv)
    {
        string[] a = (hv ?? "").Split(' '); Fit f = FitOf(v);
        string slot = a.Length >= 2 && (a[0] == "cat" || a[0] == "buy") ? a[1] : null;
        if(slot=="movie" || slot=="finish" || slot=="restore" || slot=="reset"){
            if(f!=null)Show(f,f.bought);
            CamFor(v,car,"kit");return;
        }
        if (a[0]=="mix" || a[0]=="mixer") slot="rimpaint";
        if(a[0]=="service") slot=a.Length>1 && a[1]=="mod_engine" ? "engine" : a.Length>1 && a[1]=="respray"?"kit":"exhaust";
        if(a[0]=="cat" && (slot=="bodykit" || slot=="graphics")) slot="kit";
        if (slot == null) { if (f != null) Show(f, f.bought); CamFor(v, car, null); return; }
        if (f == null) f = FitMake(v, car); shopFit = f;
        Dictionary<string,string> want = a[0]=="buy" && a.Length>=3 ? Choice(f,slot,a[2]=="stock" ? "" : a[2]) : f.bought;
        if (a[0]=="mix" || a[0]=="mixer") want=Choice(f,"rimpaint",MixCode());
        if ((slot=="brakes" || slot=="rimpaint" || SizeSlot(slot)) && Get(f.bought,"rims").Length==0) want=f.bought;
        if (!Show(f,want)) { Log("preview unavailable: "+hv); Show(f,f.bought); }
        if(slot=="graphics" && a.Length==4 && a[2]=="canvas"){CamFor(v,car,"canvas"+a[3]);return;}
        CamFor(v,car,(slot=="full" || slot=="bodykit") ? "kit" : slot=="graphics" && a.Length>=3 && a[2]=="art4" ? "hood" : slot);
    }
    // Hover and buy must resolve exactly the same changes, including kit-to-kit swaps.
    Dictionary<string,string> Choice(Fit f,string slot,string key)
    {
        Dictionary<string,string> want = new Dictionary<string,string>(f.bought);
        List<Slot> cat=Catalogue(f.car);
        string prior=Get(f.bought,"bodykit");
        bool whole=slot=="full";
        if(whole) {
            string[] style=Array.Find(STUDIO,x=>x[0]==key);
            if(style==null && (key!="" || Get(f.bought,"full")==""))return want;
            if(style==null) {want.Remove("full");want.Remove("graphics");want.Remove("wheelkit");}
            else {
                want["full"]=key;
                want["graphics"]=WrapKey(cat,style);
                want["wheelkit"]=style[2];
            }
            slot="bodykit";
        }
        else if(Get(want,slot)!=key && (slot=="bodykit" || slot=="rims" || slot=="wheelkit" ||
            slot=="rimpaint" || slot=="tyres" || slot=="graphics" || KitPieces(cat,prior).ContainsKey(slot)))
            want.Remove("full");
        if (slot=="wheelkit" || whole)
        {
            string wk=whole?Get(want,"wheelkit"):key;
            string[] pack=Array.Find(WPACK,x=>x[0]==wk);
            want.Remove("rims");want.Remove("tyres");want.Remove("rimpaint");
            if(pack==null)want.Remove("brakes");
            if(pack!=null) { want["rims"]=pack[4];want["tyres"]=pack[5];if(pack[6]!="")want["rimpaint"]=pack[6]; }
        }
        if((slot=="rims" || slot=="tyres" || slot=="rimpaint") && Get(want,slot)!=key) want.Remove("wheelkit");
        if (slot=="bodykit")
        {
            foreach (KeyValuePair<string,string> p in KitPieces(cat,prior))
                if (Get(want,p.Key)==p.Value) want.Remove(p.Key);
            foreach (KeyValuePair<string,string> p in KitPieces(cat,key)) want[p.Key]=p.Value;
            if(key!=""){
                // Complete shells have their own chin. A slim-fit kit includes
                // a separate lip, so remove the conflicting cover in that direction.
                if(key=="kitworks" || key=="kitrs" || key=="kitnord")want.Remove("lip");
                else {
                    if(Get(want,"bumperf")=="bmpf3" || Get(want,"bumperf")=="bmpf4")want.Remove("bumperf");
                    if(Get(want,"bumperr")=="bmpr3" || Get(want,"bumperr")=="bmpr4")want.Remove("bumperr");
                    if(Get(want,"fenders")=="arch3" || Get(want,"fenders")=="arch4")want.Remove("fenders");
                }
            }
        }
        else if (prior.Length>0 && KitPieces(cat,prior).ContainsKey(slot) && Get(want,slot)!=key) want.Remove("bodykit");
        if (key.Length==0) want.Remove(slot); else want[slot]=key;
        if(slot=="bumperf" && (key=="bmpf3" || key=="bmpf4"))want.Remove("lip");
        if(slot=="lip" && key.Length!=0 && (Get(want,"bumperf")=="bmpf3" || Get(want,"bumperf")=="bmpf4")){
            want.Remove("bumperf");want.Remove("bodykit");want.Remove("full");
        }
        if(slot=="bodykit" || slot=="fenders" || slot=="camber"){
            float cap=ArchLimit(f.car,Get(want,"fenders"),Get(want,"camber"));
            string h=Get(want,"suspension");
            if((h=="limit"?1f:SuspDrop(h))>cap+.0001f){
                if(cap<.009f)want.Remove("suspension");
                else want["suspension"]=cap>.049f?"low3":cap>.034f?"low2":cap>.019f?"low1":"mild";
            }
        }
        if (slot=="rims" && key.Length==0) { foreach(string code in WheelSlots)want.Remove(code); want.Remove("tyres"); want.Remove("rimpaint"); want.Remove("brakes"); }
        if (slot=="rims" && key!=Get(f.bought,"rims") && key.EndsWith("c")) want.Remove("rimpaint");
        return want;
    }
    Vehicle raised;
    void Bonnet(Vehicle v,bool open)
    {
        try {
            if(raised!=null && (!open || raised!=v)) { if(raised.Exists()) MoveBonnet(raised,false);raised=null; }
            if(open && raised==null && v!=null && v.Exists()){
                Fit ff=FitOf(v);
                if(ff!=null && ff.held && ff.panelBone!=0) {
                    if((ff.removed&4)==0) {MoveBonnet(v,true);raised=v;}
                    return;
                }
                if(Function.Call<bool>("IS_CAR_DOOR_DAMAGED",v,4))return;
                GTA.Native.Pointer angle=typeof(float);
                Function.Call("GET_DOOR_ANGLE_RATIO",v,4,angle);
                if((float)angle<.03f) { MoveBonnet(v,true);raised=v; }
            }
        } catch(Exception e){Log("hood: "+e.Message);}
    }
    void CamFor(Vehicle v, string car, string slot)
    {
        if (slot == camSlot) return;
        Bonnet(v,slot=="engine"); camSlot = slot;
        Pub("VI.ModShop.Cam", slot == null ? null : SlotCam(v, car, slot));
    }
    float[] SlotCam(Vehicle v, string car, string slot)
    {   // GTA 6 frames the part being looked at: camera x y z, target x y z (the car's space), fov
        Vector3 mn = new Vector3(-1f, -2.3f, -0.7f), mx = new Vector3(1f, 2.3f, 0.8f);
        try { Vector3 a = new Vector3(), b = new Vector3(); v.Model.GetDimensions(ref a, ref b); if (b.Y - a.Y > 1f && b.X - a.X > 0.3f) { mn = a; mx = b; } } catch { }
        float len = mx.Y - mn.Y, outer = 0.34f; WheelRow w; if (wheelRows != null && wheelRows.TryGetValue(car, out w)) outer = w.outer;
        switch (slot)
        {
            case "cabin": return new float[] { .13f,.49f,mx.Z-.19f, .34f,-.14f,mn.Z+.69f, 68f };
            case "engine": return new float[] { -.92f,mx.Y+1.32f,mx.Z+1.15f,0f,mx.Y-len*.20f,mn.Z+.84f,52f };
            case "wheelkit": return new float[] { mn.X-3.25f,mx.Y+1.18f,mn.Z+.61f,-.25f,.44f,mn.Z+.59f,65f };
            case "glow": return new float[] { mn.X-3.04f,mn.Y-.40f,mn.Z+.75f,-.12f,-.17f,mn.Z+.025f,58.125f };
            case "canvas1":return new float[]{mx.X+3.68f,-.20f,mn.Z+.88f,mx.X-.06f,(mn.Y+mx.Y)*.5f-.43f,mn.Z+.58f,Math.Min(112f,Math.Max(93f,101f+(len-4.65f)*9f))};
            case "canvas2":return new float[]{-.41f,.39f,mx.Z+2.68f,0,.39f,mx.Z-.06f,80f};
            case "canvas3":return new float[]{0,mx.Y+2.45f,mn.Z+.85f,.18f,mx.Y-.20f,mn.Z+.57f,69f};
            case "canvas4":return new float[]{0,mn.Y-2.05f,mn.Z+.81f,-.14f,mn.Y+.20f,mn.Z+.57f,51f};
            case "canvas0":return new float[]{mn.X-3.68f,.22f,mn.Z+.88f,mn.X+.06f,(mn.Y+mx.Y)*.5f+.22f,mn.Z+.58f,Math.Min(112f,Math.Max(93f,101f+(len-4.65f)*9f))};
            case "graphics": return new float[] { mn.X - 3.35f,.025f,mn.Z + .97f,mn.X+.08f,(mn.Y+mx.Y)*.5f,mn.Z+.49f,Math.Min(98f,Math.Max(84f,86f+(len-4.65f)*8f)) };
            case "kit": return new float[] { mn.X-2.83f,mx.Y+2.72f,mx.Z+.12f,.30f,.58f,mn.Z+.49f,59f };      // (a body kit: the whole car, front three-quarter)
            case "lip": {
                // Wall limits push the camera closer to long hoods. Back
                // off the lateral offset before widening the view.
                float extra=Math.Min(1f,Math.Max(0f,(len-4.72f)/.40f));
                float field=Math.Min(94f,Math.Max(74f,76f+((mx.X-mn.X)-1.9f)*14f+extra*12f));
                return new float[] { .58f-.38f*extra,mx.Y+3.02f,mn.Z+.58f+.106f*extra,0f,mx.Y-.19f,mn.Z+.17f,field };
            }
            case "skirts": return new float[] { mn.X-3.55f,.17f,mn.Z+.72f,mn.X+.065f,(mn.Y+mx.Y)*.5f+.06f,mn.Z+.19f,Math.Min(75f,Math.Max(61f,66f+(len-4.6f)*8f)) };
            case "spoiler": return new float[] { mn.X - .49f, mn.Y - 1.5f, mx.Z + .19f, .04f, mn.Y + .36f, mx.Z - .28f, 39f };
            case "diffuser": case "exhaust": return new float[] { -.96f, mn.Y - 2.28f, mn.Z + .51f, .025f, mn.Y + .115f, mn.Z + .275f, Math.Max(34f,Math.Min(44f,36f+((mx.X-mn.X)-1.9f)*14f)) };
            case "hood": return new float[] { mx.X + 1.1f, mx.Y + 2.4f, mx.Z + 1.3f, 0f, mx.Y - len * 0.3f, mx.Z - 0.55f, 48f };
            case "bumperf": return new float[] { -.47f,mx.Y+3.08f,mn.Z+.665f,.015f,mx.Y-.29f,mn.Z+.205f,Math.Min(84f,Math.Max(73f,76f+((mx.X-mn.X)-1.9f)*15f)) };
            case "bumperr": return new float[] { 0f, mn.Y - 2.55f, mn.Z + .81f, 0f, mn.Y + .23f, mn.Z + .52f, 47f };
            case "mirrors": return new float[] { mn.X - 1.9f, mx.Y - len * 0.12f, mx.Z + 0.25f, mn.X + 0.2f, mx.Y - len * 0.33f, mx.Z - 0.55f, 44f };
            
            case "tint": return new float[] { mn.X - 2.8f, mn.Y + .50f, mx.Z + .38f, mn.X + .35f, -.25f, mx.Z - .32f, 47f };
            case "diameter": case "profile": case "section": case "offset": case "rims": case "rimpaint": case "brakes": case "tyres": { if (wheelRows != null && wheelRows.TryGetValue(car, out w) && w.measured)
                return new float[] { w.x - 1.69f, w.y + .61f, w.z + .23f, w.x + .035f, w.y, w.z, 39f };
                float wy = mx.Y - len * 0.21f, wz = mn.Z + outer; return new float[] { mn.X - 2.2f, wy + 0.8f, wz + 0.25f, mn.X + 0.3f, wy, wz, 42f }; }
            case "camber": return new float[]{mn.X-.55f,mx.Y+2.9f,mn.Z+.42f,mn.X+.25f,mx.Y-len*.24f,mn.Z+.40f,37f};
            case "fenders": return new float[]{mn.X-3.45f,.42f,mn.Z+1.12f,mn.X+.14f,(mn.Y+mx.Y)*.5f+.16f,mn.Z+.55f,Math.Min(98f,Math.Max(84f,86f+(len-4.65f)*8f))};
            case "suspension": { float wy = mx.Y - len * 0.21f, wz = mn.Z + outer; return new float[] { mn.X - 2.9f, wy + 1.6f, wz + 0.3f, mn.X + 0.4f, wy - 0.6f, wz + 0.12f, 50f }; }      // (S16: from the side the shop wall pushed it onto the door - the front wheel and its arch gap, wider)
        }
        return null;
    }
    static readonly string[][] SWATCHES = {
        new[]{"CA944A","Heritage Gold"},new[]{"BEC4CE","Bright Silver"},new[]{"6B717B","Graphite"},new[]{"AF794F","Smoked Bronze"},
        new[]{"E8E2D4","Porcelain"},new[]{"414A54","Gunmetal"},new[]{"AF6835","Forged Bronze"},
        new[]{"E9AC45","Champagne Gold"},new[]{"FDCA10","Signal Yellow"},new[]{"FF521D","Tangerine"},
        new[]{"DC1238","Cherry"},new[]{"FF4186","Hot Pink"},new[]{"924BE4","Iris"},new[]{"224DE2","Cobalt"},
        new[]{"1DBFFD","Glacier"},new[]{"12BB97","Jade"},new[]{"94E83D","Acid Lime"},new[]{"512925","Oxblood"} };
    int mixer,increment=16;
    string MixCode() { return mixer.ToString("X6",CultureInfo.InvariantCulture); }
    static readonly string[][] SECTIONS={
        new[]{"pro","Pro Builds","movie finish wheelkit"},
        new[]{"cosmetics","Cosmetics","graphics glow tint"},
        new[]{"body","Hood","bodykit bumperf bumperr skirts fenders spoiler mirrors hood weave"},
        new[]{"performance","Performance",""},
        new[]{"wheels","Wheels","rims diameter profile section offset tyres rimpaint brakes suspension camber"},
        new[]{"interior","Interior","cabin"},new[]{"factory","Factory","restore"} };
    bool polish, mixing;
    List<Slot> Sections(List<Slot> cat,string group)
    {
        List<Slot> list=new List<Slot>();
        foreach(string[] sec in SECTIONS) if(group==sec[0])
            foreach(string id in sec[2].Split(' ')) {Slot item=cat.Find(x=>x.id==id);if(item!=null)list.Add(item);}
        return list;
    }
    void ShopTabs(StringBuilder sb,List<Slot> cat,string car)
    {
        bool parts=Data("VI.Drive.Fit")!=null;
        List<string[]> pages=new List<string[]>();
        foreach(string[] item in SECTIONS)
            if(Sections(cat,item[0]).Count>0 || (item[0]=="performance" && parts && OwnModels())) pages.Add(item);
        int body=pages.FindIndex(p=>p[0]=="body");
        if(body>=0 && cat.Exists(x=>x.id=="bodykit"))pages[body]=new[]{"body","Bodywork",pages[body][2]};
        if(IsMovie(car)) {
            pages.Clear();
            pages.Add(new[]{"cosmetics","Appearance"});
            if(cat.Exists(x=>x.id=="rims"))pages.Add(new[]{"wheels","Wheels"});
            pages.Add(new[]{"factory","Factory"});
        }
        if (!pages.Exists(x=>x[0]==menuGroup)) menuGroup=pages[0][0];
        sb.Append("G|"+menuGroup);
        foreach (string[] p in pages) sb.Append("|"+p[0]+":"+p[1].ToUpperInvariant());
        sb.Append("\n");
    }
    void MixRows(StringBuilder sb,string installed,int cash)
    {
        string hex=MixCode(); bool on=hex==installed;
        string tip="Left and Right adjust the channel. Back restores the installed finish.";
        for (int ch=0;ch<3;ch++)
        {
            int value=(mixer>>(16-8*ch))&255;
            string label=new string[]{"Red","Green","Blue"}[ch];
            Row(sb,"mix "+ch+" 1",label,0,true,"","MIX   #"+hex,tip,"",value.ToString(),"none");
        }
        Row(sb,"mix step",increment==16?"Step size    16":"Step size    1",0,true,"more","PRECISION",
            "Press Enter to switch between large and small steps.","check","#"+hex,"none");
        Row(sb,"buy rimpaint "+hex,"Apply   #"+hex,on ? 0 : 650,on || cash>=650,on?"check":"","CUSTOM RGB",
            "Fit this powder coat to all four wheels.",on || cash>=650 ? "check" : "lock",on?"Installed":cash>=650?"Available":"Not enough money",on?"none":"cost");
    }
    void ShopDo(Vehicle v, string car, string cmd)
    {
        string[] a = cmd.Split(' '); Log("mods: " + cmd); menuDirty = true;
        if(a[0]=="page" && a.Length==2 && Array.Exists(SECTIONS,x=>x[0]==a[1])) {
            menuGroup=a[1];menuCat=null;mixing=false;menuBack=0;hoverDone="?";return;
        }
        if (a[0]=="back")
        {
            if(mixing) { mixing=false; hoverDone="?"; return; }
            string last=menuCat ?? menuGroup;
            menuCat=null;
            menuBack=Sections(Catalogue(car),menuGroup).FindIndex(x=>x.id==last)+(menuGroup=="cosmetics"?1:0);
            return;
        }
        if (a[0]=="finish" && menuCat=="rims") { polish=!polish; hoverDone="?"; return; }
        if (a[0]=="mixer" && menuCat=="rimpaint") { mixing=true; hoverDone="?"; return; }
        if (a[0] == "cat" && a.Length >= 2) {
            mixing=false; menuBack=-1;
            if (!Catalogue(car).Exists(x=>x.id==a[1])) return;
            menuCat=a[1];
            foreach(string[] g in SECTIONS) if(Array.IndexOf(g[2].Split(' '),menuCat)>=0) menuGroup=g[0];
            if(IsMovie(car) && menuCat=="finish")menuGroup="cosmetics";
            if(menuCat=="rims") { Fit current=FitOf(v); polish=current!=null && Get(current.bought,"rims").EndsWith("c"); }
            if (menuCat=="rimpaint")
            {
                Fit current=FitOf(v);
                string ink=current==null ? "" : Get(current.bought,"rimpaint");
                mixer=IsRgb(ink) ? Convert.ToInt32(ink,16) : 0xB27040;
                increment=16;
            }
            return;
        }
        if (a[0]=="mix" && a.Length>=2 && menuCat=="rimpaint")
        {
            Fit edit=FitOf(v);
            if (edit==null || Get(edit.bought,"rims")=="") return;
            if (a[1]=="step") increment=increment==16 ? 1 : 16;
            else
            {
                int ch,sign;
                if(a.Length!=3 || !int.TryParse(a[1],out ch) || ch<0 || ch>2 || !int.TryParse(a[2],out sign) || Math.Abs((long)sign)!=1) return;
                int shift=16-ch*8, value=(mixer>>shift)&255;
                value=Math.Min(255,Math.Max(0,value+sign*increment));
                mixer=(mixer&~(255<<shift))|(value<<shift);
            }
            Show(edit,Choice(edit,"rimpaint",MixCode()));
            return;
        }
        if (a[0] != "buy" || a.Length < 3) return;
        string slot = a[1], key = a[2] == "stock" ? "" : a[2];
        if(IsMovie(car)){
            if(slot=="restore" && key==""){ConvertFilm(v,car,"movie","");return;}
            if(slot=="reset" && key==""){MoviePaintReset(v,Variant(car));return;}
            if(slot!="glow" && slot!="rims" && slot!="rimpaint" && slot!="tint" && slot!="finish" && slot!="tyres" && !SizeSlot(slot)){FilmNote("Restore the factory car before selecting another body");return;}
        }
        if(slot=="movie" || slot=="finish"){ConvertFilm(v,car,slot,key);return;}
        Fit f = FitMake(v, car); shopFit = f;
        Slot s=Catalogue(car).Find(x=>x.id==slot); if (s==null) return;
        if(slot=="glow")
        {
            string old=GlowKey(v);
            if(old==key || (key!="" && !s.opts.Exists(x=>x.key==key))) return;
            int charge=key=="" ? 0 : old=="" ? 1000 : 250;
            Func<Vehicle,string,string> fitLight=Data("VI.Drive.Fit") as Func<Vehicle,string,string>;
            if(fitLight==null || Player.Money<charge) return;
            if(fitLight(v,"neon="+(key=="" ? "-1":key.Substring(1)))==null) return;
            Player.Money-=charge;
            Log("mods: bought glow "+key+" for $"+charge);
            return;
        }
        string now=Get(f.bought,slot);
        if ((slot=="brakes" || slot=="rimpaint" || SizeSlot(slot)) && Get(f.bought,"rims").Length==0) return;
        if (slot=="tyres")
        {
            if (Get(f.bought,"rims").Length==0 || key.Length==0) return;
            if (now.Length==0) now="street";
        }
        if (now==key) return;
        if(slot=="suspension" && (key=="limit"?1f:SuspDrop(key))>ArchLimit(car,Get(f.bought,"fenders"),Get(f.bought,"camber"))+.0001f)return;
        Opt o=s.opts.Find(x=>x.key==key);
        if (slot=="rimpaint" && IsRgb(key) && o==null) o=new Opt {price=650};
        if (key.Length>0 && o==null) return;
        int price=o==null ? 0 : o.price;
        Dictionary<string,string> target=Choice(f,slot,key);
        if(Variant(car)!=null){
            if(Radial(target)==""){FilmNote("Switch to Street tread or use 520 mm rims with 680 x 240 or 700 x 260 mm tyres.");return;}
            BuyStyle(f,slot,key,price,target);return;
        }
        if (!Show(f,target)) { Show(f,f.bought); Log("mods: fit rejected, no charge"); return; }
        if (price>0)
        {
            try
            {
                int cash=Player.Money;
                if (cash<price) { Show(f,f.bought); Log("mods: not enough money"); return; }
                Player.Money=cash-price;
            }
            catch (Exception e) { Show(f,f.bought); Log("payment: "+e.Message); return; }
        }
        if (slot=="rimpaint" && IsRgb(key)) mixer=Convert.ToInt32(key,16);
        f.bought=target;
        if (f.gid==0) f.gid=GarageId(v);
        Save(f);
        Log("mods: bought " + slot + " " + (key.Length > 0 ? key : "stock") + " for $" + price + " (" + car + (f.gid > 0 ? ", garage car " + f.gid : "") + ")");
    }
    void Publish(Vehicle v, string car)
    {
        StringBuilder sb = new StringBuilder();
        List<Slot> cat = car != null ? Catalogue(car) : null;
        if (cat == null || cat.Count == 0)
        {
            sb.Append("M|MODS\nB|0\n");
            Row(sb, "none", "No mods for this vehicle", 0, false, "", "NO MODS", car == null ? "Custom parts are for original GTA IV cars only." : "No parts are made for this vehicle yet.", "lock", "Not available", "none");
        }
        else
        {
            Fit f = FitOf(v); Dictionary<string, string> b = f != null ? f.bought : new Dictionary<string, string>(); int cash = 0; try { cash = Player.Money; } catch { }
            b=new Dictionary<string,string>(b);
            Film current=Variant(car);
            if(current!=null){b["movie"]=current.key;b["finish"]=current.finish;}
            b["glow"]=GlowKey(v);
            ShopTabs(sb,cat,car);
            Slot s = menuCat != null ? cat.Find(x => x.id == menuCat) : null;
            if (s == null)
            {
                menuCat=null;
                string[] nav=Array.Find(SECTIONS,x=>x[0]==menuGroup);
                sb.Append("M|"+(IsMovie(car) && menuGroup=="cosmetics"?"Appearance":menuGroup=="body" && cat.Exists(x=>x.id=="bodykit")?"Bodywork":nav[1])+"\nB|0\n");
                if(menuGroup=="cosmetics")Row(sb,"service respray","Respray",100,true,"more","RESPRAY","Choose a body colour.","","","none");
                if(IsMovie(car) && menuGroup=="cosmetics"){
                    if(cat.Exists(x=>x.id=="finish"))Row(sb,"cat finish","Paint finish",0,true,"more","PAINT FINISH","Change the sheen and keep your body colour.","check",current.CoatLabel,"none");
                    if(current.paint>=0)Row(sb,"buy reset stock","Original movie colour",0,true,"","MOVIE COLOUR","Restore the movie colour while keeping the current paint finish.","check","Free","none");
                }
                if(menuGroup=="performance") {
                    Row(sb,"service mod_engine","Full Engine",0,true,"more","ENGINE","Upgrade the engine in three stages.","","","none");
                    Row(sb,"service mod_nitro","Boost",0,true,"more","BOOST","Install a nitrous kit.","","","none");
                }
                if (menuBack > 0) sb.Append("I|" + menuBack + "\n");
                foreach (Slot c in Sections(cat,menuGroup))
                {
                    string k = Get(b, c.id); if (c.id == "tyres" && Get(b, "rims").Length > 0 && k.Length == 0) k = "street";
                    Opt o = k.Length > 0 ? c.opts.Find(x => x.key == k) : null;
                    Row(sb, "cat " + c.id, c.label, 0, true, "more", c.label.ToUpperInvariant(), c.desc, "check", o != null ? o.label : SizeSlot(c.id) ? Baseline(c.id) : c.id=="rimpaint" && IsRgb(k) ? "#"+k : "Stock", "none");
                }
                if(menuGroup=="cosmetics"){
                    PartRow art=parts.Find(t=>t.car==car && t.key=="canvas");
                    if(art!=null && Data("VI.Vinyl.Restore")!=null){
                        bool paid=Get(b,"graphics")=="canvas";
                        Row(sb,"editor "+car+" "+art.id+" "+(paid?"0":PRICE["canvas"].ToString()),"Vinyl Studio",0,true,"more","VINYL STUDIO","Design and save for free. Fitting costs $"+PRICE["canvas"]+". Edit for free while fitted.","check",paid?"Edit design":"Create","none");
                    }
                }
            }
            else
            {
                string k = Get(b, s.id); bool noRims = (SizeSlot(s.id) || s.id=="brakes" || s.id == "tyres" || s.id=="rimpaint") && Get(b, "rims").Length == 0; if (s.id == "tyres" && !noRims && k.Length == 0) k = "street";
                string header=s.id=="rimpaint" && mixing ? "Custom RGB" : s.label;
                sb.Append("M|"+header+"\nB|1\n");
                if (s.id=="rims") sb.Append("F|"+(polish?"Chrome":"Satin")+"\n");
                int at = 0, i = 1;
                if (s.id=="rimpaint")
                {
                    if (mixing && !noRims) { MixRows(sb,k,cash); }
                    else {
                    Row(sb,"buy rimpaint stock","Original Finish",0,!noRims,noRims?"lock":k==""?"check":"","ORIGINAL FINISH",
                        "Remove powder coat and restore the wheel finish.","check",noRims?"Fit custom rims first":k==""?"Installed":"Free","none");
                    if (!noRims)
                    {
                        Row(sb,"mixer","Custom RGB",0,true,"more","CUSTOM RGB","Mix a colour and preview it on the car before buying.","check","#"+MixCode(),"none");
                        i++; if(IsRgb(k)) at=1;
                    }
                    }
                }
                else if(SizeSlot(s.id)) Row(sb,"buy "+s.id+" stock",Baseline(s.id),0,!noRims,noRims?"lock":k==""?"check":"","STANDARD SIZE",s.desc,"check",noRims?"Fit custom rims first":k==""?"Installed":"Free","none");
                else if(s.id=="brakes") Row(sb,"buy brakes stock",BRAKE[FactoryBrake(car)][1]+"  (Standard)",0,!noRims,noRims?"lock":k==""?"check":"","STANDARD BRAKES",BRAKE[FactoryBrake(car)][3],"check",noRims?"Fit custom rims first":k==""?"Installed":"Free","none");
                else if(s.id=="restore"){
                    string why=FilmLock(v);
                    Row(sb,"buy restore stock","Restore factory car",0,why=="",why==""?"":"lock","REMOVE KIT","Restore the factory body and original colour. Removes the movie rims and tint. Buying another kit costs its listed price.","check",why==""?"Free":why,"none");
                }
                else if(s.id=="finish"){
                    string why=k==""?"":FilmLock(v);
                    Row(sb,"buy finish stock","Solid (gloss)",0,why=="",k==""?"check":why==""?"":"lock","SOLID (GLOSS)","Use the original paint sheen and retain the current body kit.","check",k==""?"Installed":why==""?"Free":why,"none");
                }
                else if(s.id=="movie"){
                    string reason=k==""?"":FilmLock(v);
                    Row(sb,"buy movie stock","Factory body",0,reason=="",k==""?"check":reason==""?"":"lock","FACTORY BODY","Restore original panels and paint. A later conversion costs the listed price.","check",k==""?"Installed":reason==""?"Free":reason,"none");
                }
                else if (s.id != "tyres") Row(sb, "buy " + s.id + " stock", "Stock " + s.label, 0, true, k.Length == 0 ? "check" : "", "STOCK", s.id=="suspension" && ArchLimit(car,Get(b,"fenders"),Get(b,"camber"))<.009f?"Keep stock height for tyre clearance with these arches.":"As it left the factory.", "check", k.Length == 0 ? "Installed" : "Free", "none");
                else i = 0;
                foreach (Opt o in s.opts)
                {
                    if(s.id=="suspension" && (o.key=="limit"?1f:SuspDrop(o.key))>ArchLimit(car,Get(b,"fenders"),Get(b,"camber"))+.0001f)continue;
                    if(o.key=="canvas")continue;
                    if (s.id=="rimpaint" && mixing) break;
                    if (s.id=="rims" && o.key.EndsWith("c")!=polish) continue;
                    string detail=o.desc;
                    if(f!=null && Get(b,"suspension")!="" && (s.id=="full" || s.id=="bodykit" || s.id=="fenders" || s.id=="camber")){
                        string revised=Get(Choice(f,s.id,o.key),"suspension");
                        if(revised!=Get(b,"suspension")){
                            string height=revised==""?"stock height":(Math.Round(SuspDrop(revised)*1000f)+" mm drop");
                            detail="Includes "+height+" for tyre clearance. "+detail;
                        }
                    }
                    int cost=s.id=="glow" && k!="" ? 250 : o.price;
                    bool inst = o.key == k && !noRims, afford = cash >= cost; if (inst) at = i; i++;
                    if(current!=null && f!=null && !noRims && (s.id=="tyres" || SizeSlot(s.id)) && Radial(Choice(f,s.id,o.key))==""){
                        Row(sb,"none",o.label,cost,false,"lock",o.label.ToUpperInvariant(),"Choose Street tread before resizing, or use 520 mm rims with 680 x 240 or 700 x 260 mm tyres.","lock","Size mismatch","cost");continue;
                    }
                    bool on = !noRims && (inst || afford);
                    if((s.id=="movie" || s.id=="finish") && !inst){
                        string why=FilmLock(v);
                        if(why!=""){Row(sb,"buy "+s.id+" "+o.key,o.label,cost,false,"lock",o.label.ToUpperInvariant(),detail,"lock",why,"cost");continue;}
                    }
                    Row(sb, "buy " + s.id + " " + o.key, s.id=="rims" ? o.label.Replace(" Satin Black","").Replace(" Chrome","") : o.label, inst ? 0 : cost, on, inst ? "check" : noRims || !afford ? "lock" : "", o.label.ToUpperInvariant(), detail,
                        inst ? "check" : on ? "check" : "lock", inst ? "Installed" : noRims ? "Fit custom rims first" : afford ? "Available" : "Not enough money", inst ? "none" : "cost");
                }
                if (at > 0) sb.Append("I|" + at + "\n");
            }
        }
        string m = sb.ToString(); if (m == menuPub) return; menuPub = m; Pub("VI.ModShop.Menu", m);
    }
    static string Cl(string s) { return (s ?? "").Replace("|", "/").Replace("\n", " "); }
    static void Row(StringBuilder sb, string cmd, string label, int price, bool on, string icon, string title, string desc, string sicon, string stext, string pkind)
    { sb.Append("R|" + Cl(cmd) + "|" + Cl(label) + "|" + price + "|" + (on ? "1" : "0") + "|" + icon + "|" + Cl(title) + "|" + Cl(desc) + "|" + sicon + "|" + Cl(stext) + "|" + pkind + "\n"); }
    readonly Dictionary<int, string> frameTag = new Dictionary<int, string>();
    Vector3 CarSpace(Vector3 w)
    {
        Vector3 p = car.Position, ex = car.GetOffsetPosition(new Vector3(1f, 0f, 0f)) - p, ey = car.GetOffsetPosition(new Vector3(0f, 1f, 0f)) - p, ez = car.GetOffsetPosition(new Vector3(0f, 0f, 1f)) - p, d = w - p;
        return new Vector3(Vector3.Dot(d, ex), Vector3.Dot(d, ey), Vector3.Dot(d, ez));
    }
    void FrameLog(int obj)
    {
        if (car == null || !car.Exists()) return; StringBuilder sb = new StringBuilder(); Vector3 o0 = Vector3.Zero;
        float[][] at = { new float[] { 0f, 0f, 0f }, new float[] { 0.5f, 0f, 0f }, new float[] { 0f, 0.5f, 0f }, new float[] { 0f, 0f, 0.5f } }; string[] nm = { "origin", "x", "y", "z" };
        for (int i = 0; i < 4; i++)
        {
            try
            {
                GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float);
                Function.Call("GET_OFFSET_FROM_OBJECT_IN_WORLD_COORDS", obj, at[i][0], at[i][1], at[i][2], x, y, z);
                Vector3 c = CarSpace(new Vector3(x, y, z)); if (i == 0) o0 = c; else c = (c - o0) * 2f;
                sb.Append(" " + nm[i] + " " + N(c.X) + " " + N(c.Y) + " " + N(c.Z) + (i < 3 ? " |" : ""));
            }
            catch (Exception ex) { sb.Append(" " + nm[i] + ": " + ex.Message); }
        }
        string tag; frameTag.TryGetValue(obj, out tag); Log("frame " + tag + ":" + sb);
    }
    float[] camFollow;
    void CamPlace(float[] la)
    {
        Vector3 cp = car.GetOffsetPosition(new Vector3(la[0], la[1], la[2])), tp = car.GetOffsetPosition(new Vector3(la[4], la[5], la[6]));
        Function.Call("SET_CAM_POS", cam, cp.X, cp.Y, cp.Z); Function.Call("POINT_CAM_AT_COORD", cam, tp.X, tp.Y, tp.Z);
    }
    void CamOff()
    {
        camFollow = null;
        if (cam == 0) return;
        try { Function.Call("SET_CAM_ACTIVE", cam, false); Function.Call("SET_CAM_PROPAGATE", cam, false); Function.Call("ACTIVATE_SCRIPTED_CAMS", false, false); Function.Call("DESTROY_CAM", cam); } catch { }
        cam = 0;
    }
}
