// IV6 | Liberty City free-roam selection. F9 or hold LS+B.
// The local loader provides a catalog per campaign. No asset data lives in this script.
using System;
using System.IO;
using System.Collections.Generic;
using System.Diagnostics;
using System.Text;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class VIEpisodes : Script
{
    sealed class Entry
    {
        public string name, model, kind, origin;
        public int id;
        public bool car;
    }
    static readonly string[] Origins = { "ALL", "IV", "TLAD", "TBOGT" };
    static readonly string[] Kinds = { "CAR", "BIKE", "HELI", "BOAT", "TRAIN" };
    static readonly string[] Pages = { "VEHICLES", "WEAPONS", "PARACHUTE" };
    static readonly string[] Campaign = { "NIKO", "JOHNNY", "LUIS" };
    const int Rows = 8;
    // Reserve LS+RS for Gunplay focus. Avoid the phone, radio and character-switch d-pad shortcuts.
    const int Chord = 0x2040, PadToggle = 0x20000;
    readonly List<Entry> catalog = new List<Entry>(), list = new List<Entry>();
    readonly string root = AppDomain.CurrentDomain.BaseDirectory;
    readonly Stopwatch timer = Stopwatch.StartNew();
    readonly AppDomain domain = AppDomain.CurrentDomain;
    readonly StringBuilder ui = new StringBuilder(1700);
    readonly uint pid = (uint)Process.GetCurrentProcess().Id;
    readonly bool test, garageTest;
    int controlEpisode;
    readonly string commandPath, log;
    int ep = -1, page, origin, index, top, oldKeys, owner, pendingModel, repeat;
    double retryCatalog, nextProbe, nextRepeat, padSince = -1, pendingUntil, nextLog, toastUntil, nextPoll;
    bool menu, held, pausedControl, stick, badUI, automated, complete;
    Entry pending;
    string toast = "";
    double Now { get { return timer.Elapsed.TotalSeconds; } }

    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int key);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint id);
    [StructLayout(LayoutKind.Sequential)] struct Pad { public uint packet; public ushort buttons; public byte lt,rt; public short lx,ly,rx,ry; }
    [DllImport("xinput9_1_0.dll")] static extern uint XInputGetState(uint slot, out Pad state);
    [DllImport("VIMinimap.asi", CallingConvention=CallingConvention.Cdecl, CharSet=CharSet.Ansi)]
    static extern void MM_UI(int slot, string cmds);
    [DllImport("VIMinimap.asi", CallingConvention=CallingConvention.Cdecl)]
    static extern int MM_Episodes();
    static int Queued()
    {
        try { return MM_Episodes(); }
        catch(EntryPointNotFoundException){return -1;}
        catch(DllNotFoundException){return -1;}
        catch(BadImageFormatException){return -1;}
    }
    readonly double[] padRetry = new double[4];

    public VIEpisodes()
    {
        test = File.Exists(Path.Combine(root,"minimap_test.txt"));
        garageTest = File.Exists(Path.Combine(root,"vigarage_test.txt"));
        commandPath = Path.Combine(root,"viepisodes_test.txt");
        log = Path.Combine(root,@"scripts\VIEpisodes.log");
        Interval = 0;
        Tick += OnTick;
        Log("start | F9 or hold LS+B | test=" + test);
    }
    void Log(string line)
    {
        try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss.fff") + " " + line + Environment.NewLine); } catch {}
    }
    void Tell(string s)
    {
        Log(s);
        if (menu) { toast = s; toastUntil = Now + 2.6; }
        else try { Game.DisplayText(s,2600); } catch {}
    }
    // Complete Edition. Empty slots are mission objects or projectile-only types.
    static readonly string[] Models = {
        "", "w_bat", "w_cue", "w_knife", "w_grenade", "w_molotov", "", "w_glock", "", "w_eagle",
        "w_shotgun", "w_pumpshot", "w_uzi", "w_mp5", "w_ak47", "w_m4", "w_psg1", "w_rifle", "rpg", "",
        "", "w_e1_glauncher", "w_e1_sweeper", "", "w_e1_cuehalf", "", "w_e1_sawnoff", "w_e1_cz75", "w_e1_pipebomb", "w_e2_44amag",
        "w_e2_aa12_exp", "w_e2_aa12", "w_e2_p90", "w_e2_uzi", "w_e2_m249", "w_e2_dsr1", "w_e2_stickybomb"
    };
    static bool AllowedWeapon(int n) { return n>0 && n<Models.Length && Models[n].Length!=0; }
    string Expected(int n)
    {
        if(!AllowedWeapon(n)) return "";
        if(ep==2 && n==9) return "w_e2_eagle";
        if(ep==2 && n==21) return "w_e2_glauncher";
        return Models[n];
    }
    static bool Clean(string s, bool model)
    {
        if (s.Length == 0 || s.Length > (model ? 31 : 60)) return false;
        foreach (char c in s)
            if (!(c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' || c >= '0' && c <= '9' || c == '_' ||
                (!model && " .,-'()/+&".IndexOf(c) >= 0))) return false;
        return true;
    }
    static List<Entry> Parse(string[] lines)
    {
        var items = new List<Entry>();
        var used = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (string row in lines)
        {
            string[] a = row.Trim().Split('|');
            if (a.Length != 4) continue;
            string from = a[3].Trim().ToUpperInvariant();
            if (Array.IndexOf(Origins,from) < 1) continue;
            string key = a[1].Trim(), type = a[2].Trim();
            if (a[0] == "V" && Clean(key,true) && Array.IndexOf(Kinds,type.ToUpperInvariant())>=0 && used.Add("V"+key))
                items.Add(new Entry {car=true, model=key.ToLowerInvariant(), name=key.Replace('_',' ').ToUpperInvariant(), kind=type.ToUpperInvariant(), origin=from});
            int id;
            if (a[0]=="W" && int.TryParse(key,out id) && AllowedWeapon(id) && Clean(type,false) && used.Add("W"+id))
                items.Add(new Entry {name=type.ToUpperInvariant(), id=id, origin=from});
        }
        items.Sort(delegate(Entry a,Entry b){return String.CompareOrdinal(a.name,b.name);});
        return items;
    }
    void Load(int episode)
    {
        Close(); Release(); catalog.Clear(); list.Clear(); complete=false; ep = episode; page = origin = 0;
        retryCatalog = Now + 5;
        if(ep<0 || ep>2) return;
        string path = Path.Combine(root,@"common\data\iv6episodes\e"+ep+@"\catalog.txt");
        if (!File.Exists(Path.Combine(root,@"common\data\iv6episodes\v1.ready")) || !File.Exists(path) || new FileInfo(path).Length > 131072) return;
        catalog.AddRange(Parse(File.ReadAllLines(path)));
        int vehicles=catalog.FindAll(delegate(Entry e){return e.car;}).Count;
        int rails=catalog.FindAll(delegate(Entry e){return e.kind=="TRAIN";}).Count;
        int weapons=catalog.Count-vehicles;
        complete=vehicles==179 && rails==3 && weapons==30;
        Log("catalog e"+ep+" | vehicles "+vehicles+" | weapons "+weapons+" | complete="+complete+" queued="+Queued());
        Filter();
    }
    void Filter()
    {
        index = top = 0; list.Clear();
        if (page==2) return;
        foreach (Entry e in catalog)
            if (e.kind!="TRAIN" && e.car == (page==0) && (origin == 0 || e.origin==Origins[origin])) list.Add(e);
    }
    bool Flag(string name){return object.Equals(domain.GetData(name),true);}
    static int PlayerHandle(Ped player){ return ((GTA.@base.iHandleObject)player).Handle; }
    string Busy(Ped p)
    {
        if(p==null || !p.Exists() || p.isDead || !Function.Call<bool>("IS_SCREEN_FADED_IN") ||
           Function.Call<bool>("IS_PAUSE_MENU_ACTIVE")) return "Wait until gameplay resumes.";
        if (Function.Call<bool>("GET_MISSION_FLAG") || Function.Call<bool>("IS_MINIGAME_IN_PROGRESS") ||
            Function.Call<bool>("HAS_CUTSCENE_LOADED") && !Function.Call<bool>("HAS_CUTSCENE_FINISHED"))
            return "Available in free roam only.";
        if (Flag("iFruit.Out") || Flag("CS.Picker") || Flag("VI.Cinema") || domain.GetData("VI.ModShop.Menu")!=null ||
            Function.Call<bool>("IS_MOBILE_PHONE_CALL_ONGOING") || !menu && Flag("VI.Menu"))
            return "Finish the current activity first.";
        int wheel=domain.GetData("VI.WheelOpen") as int? ?? 0;
        if(Flag("VI.RobActive") || (wheel!=0 && unchecked((uint)(Environment.TickCount-wheel+1))<180)) return "Finish the current activity first.";
        return null;
    }
    string Block(Ped p)
    {
        // A v1.ready file survives missing archives, disabled components and launch safety mode.
        if(!complete || Queued()!=ep) return "Episode sharing inactive. Check the launcher.";
        if(!menu && pausedControl)return "Wait for player control.";
        string why=Busy(p); if(why!=null)return why;
        if (Function.Call<bool>("IS_CHAR_IN_ANY_CAR",p)) return "Step out of your vehicle first.";
        // A jump's initial impulse can precede the airborne flag. Reject either.
        if(p.isRagdoll || Function.Call<bool>("IS_CHAR_IN_AIR",p) || Math.Abs(p.Velocity.Z)>1.2f ||
           Function.Call<bool>("IS_CHAR_SWIMMING",p) || Function.Call<bool>("IS_CHAR_GETTING_IN_TO_A_CAR",p))
            return "Stand on solid ground first.";
        if (!pausedControl && (!Function.Call<bool>("IS_PLAYER_CONTROL_ON",Player) ||
            !Function.Call<bool>("IS_PLAYER_SCRIPT_CONTROL_ON",Player))) return "Wait for player control.";
        return null;
    }
    int WeaponModel(int id)
    {
        string name=Expected(id);
        if(name=="")return 0;
        int expected=new Model(name).Hash;
        if(!Function.Call<bool>("IS_MODEL_IN_CDIMAGE",expected))
        {
            if(test)Log("weapon "+id+" "+name+" missing from cdimage");
            return 0;
        }
        GTA.Native.Pointer model = typeof(int);
        Function.Call("GET_WEAPONTYPE_MODEL",id,model);
        int h = (int)model;
        if(h!=expected && test)Log("weapon "+id+" "+name+" expected="+expected+" actual="+h);
        return h==expected ? h : 0;
    }
    void Dump()
    {
        int total=0, valid=0, cd=0, cars=0, weapons=0, usable=0;
        foreach (Entry e in catalog)
        {
            try
            {
                if(e.car)
                {
                    ++total;
                    Model m = new Model(e.model);
                    bool image = Function.Call<bool>("IS_MODEL_IN_CDIMAGE",m.Hash);
                    bool known = m.isValid;
                    bool ok = image && known && m.isVehicle;
                    if(known) ++valid;
                    if(image) ++cd;
                    if(ok) ++cars;
                    Log("vehicle "+e.model+" "+e.origin+" valid="+known+" cdimage="+image+" vehicle="+ok);
                }
                else
                {
                    ++weapons; int h = WeaponModel(e.id); if(h!=0) ++usable;
                    Log("weapon "+e.id+" "+e.name+" model="+h+" cdimage="+(h!=0));
                }
            }
            catch(Exception ex){ Log("probe "+e.name+" "+ex.GetType().Name); }
        }
        Log("dump e"+ep+" vehicles="+total+" valid="+valid+" cdimage="+cd+" ready="+cars+" weapons="+usable+"/"+weapons+" queued="+Queued());
    }
    static bool Clear(Vector3 pos,float r)
    {
        foreach (Vehicle v in World.GetVehicles(pos,r)) if (v!=null && v.Exists()) return false;
        foreach (Ped p in World.GetPeds(pos,r)) if(p!=null && p.Exists()) return false;
        return true;
    }
    static bool Spot(Ped me, Model m, out Vector3 where,out float heading)
    {
        Vector3 pos = me.Position; where=pos; heading=me.Heading;
        GTA.Native.Pointer room=typeof(int);
        Function.Call("GET_INTERIOR_FROM_CHAR",me,room);
        if((int)room!=0) return false;
        if(m.isBoat)
        {
            for(int j=0;j<12;j++)
            {
                double b = (heading + j*30)*Math.PI/180;
                float x = pos.X-(float)Math.Sin(b)*14, y=pos.Y+(float)Math.Cos(b)*14;
                GTA.Native.Pointer z=typeof(float),ground=typeof(float);
                if (!Function.Call<bool>("GET_WATER_HEIGHT",x,y,pos.Z+1,z)) continue;
                Function.Call("GET_GROUND_Z_FOR_3D_COORD",x,y,pos.Z+4,ground);
                if((float)ground > (float)z-1.0f && (float)ground != 0f) continue;
                Vector3 p=new Vector3(x,y,(float)z+0.3f);
                if (Math.Abs(p.Z-pos.Z)>7f || !Clear(p,6f)) continue;
                where=p; return true;
            }
            return false;
        }
        float radius = m.isHelicopter ? 10f : m.isBike ? 2.5f : 4.6f;
        for (int i=1;i<=16;i++)
        {
            GTA.Native.Pointer x=typeof(float), y=typeof(float),z=typeof(float),h=typeof(float);
            if (!Function.Call<bool>("GET_NTH_CLOSEST_CAR_NODE_WITH_HEADING",pos.X,pos.Y,pos.Z,i,x,y,z,h))continue;
            Vector3 p = new Vector3(x,y,z);
            if ((p.X==0 && p.Y==0) || Math.Abs(p.Z-pos.Z)>5 || p.DistanceTo(pos)>53 || p.DistanceTo(pos)<radius+1 || !Clear(p,radius))continue;
            where=p+new Vector3(0,0,.45f); heading=h; return true;
        }
        return false;
    }
    void Release()
    {
        int h=pendingModel; pendingModel=0; pending=null;
        if(h!=0)try{Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",h);}catch{}
    }
    void Request(Ped me, Entry choice)
    {
        if (pending!=null) { Tell("Wait for the current request."); return; }
        string why=Block(me);
        if(why!=null){Tell(why);return;}
        if(choice==null)
        {
            if(!Flag("IV6.Chute.Ready")){Tell("Parachute script unavailable.");return;}
            Close();
            domain.SetData("IV6.Chute.Equip",true);
            Log("chute requested for e"+ep);
            return;
        }
        int h;
        if(choice.car)
        {
            if(choice.kind=="TRAIN"){Tell("Rail vehicles cannot be delivered.");return;}
            Model m=new Model(choice.model); h=m.Hash;
            if(!Function.Call<bool>("IS_MODEL_IN_CDIMAGE",h) || !m.isValid || !m.isVehicle || m.isTrain)
            {Tell(choice.name+" unavailable here.");return;}
        }
        else
        {
            h=WeaponModel(choice.id);
            if(h==0){Tell(choice.name+" unavailable here.");return;}
        }
        Close();
        owner=PlayerHandle(me);
        pending=choice; pendingModel=h; pendingUntil=Now+7;
        Function.Call("REQUEST_MODEL",h);
        Log("request "+choice.name+" "+h);
    }
    static int Ammo(int id)
    {
        switch(id){
            case 1: case 2: case 3: case 24:return 1;
            case 4: case 5: case 18: case 21: case 28: case 36:return 5;
            case 10: case 11: case 16: case 17: case 22: case 26: case 30: case 31: case 35:return 24;
            default:return 90;
        }
    }
    void Deliver(Ped me)
    {
        if (pending==null) return;
        if (Block(me)!=null || owner!=PlayerHandle(me)) { Log("request cancelled"); Release(); return; }
        if (Now>=pendingUntil) { Tell(pending.name+" failed to stream."); Release(); return; }
        if (!Function.Call<bool>("HAS_MODEL_LOADED",pendingModel)) return;
        try
        {
            if(pending.car)
            {
                Model m=new Model(pendingModel);
                Vector3 pos; float angle;
                if(!Spot(me,m,out pos,out angle))
                {
                    Tell(m.isBoat ? "Move closer to open water." : "Find an open road outside.");
                    return;
                }
                Vehicle v=World.CreateVehicle(m,pos);
                if(v==null || !v.Exists()){Tell(pending.name+" could not be delivered.");return;}
                try
                {
                    v.Heading=angle;
                    if(!m.isBoat) v.PlaceOnGroundProperly();
                    Log("spawn "+pending.model+" hash="+v.Model.Hash+" pos="+v.Position);
                    // Stay on foot. Never force another vehicle or seat to be vacated.
                    Tell(pending.name+" nearby ("+(int)v.Position.DistanceTo(me.Position)+" m).");
                }
                finally {v.NoLongerNeeded();}
            }
            else
            {
                int id=pending.id;
                if(WeaponModel(id)!=pendingModel){Tell("Weapon definition changed."); return;}
                Function.Call("GIVE_WEAPON_TO_CHAR",me,id,Ammo(id),false);
                bool ok=Function.Call<bool>("HAS_CHAR_GOT_WEAPON",me,id);
                if(ok)Function.Call("SET_CURRENT_CHAR_WEAPON",me,id,true);
                Log("give "+id+" "+pending.name+" owned="+ok);
                Tell(pending.name+(ok?" equipped.":" unavailable."));
            }
        }
        finally { Release(); }
    }
    bool Front()
    {
        uint fg; GetWindowThreadProcessId(GetForegroundWindow(),out fg);
        return fg==pid;
    }
    int PadButtons()
    {
        int v=0;
        for(uint i=0;i<4;i++)
        {
            if(Now<padRetry[i]) continue;
            Pad pad;
            if(XInputGetState(i,out pad)!=0){padRetry[i]=Now+2;continue;}
            if(pad.buttons!=0)stick=true;
            if((pad.buttons & Chord)==Chord)return pad.buttons;
            if (pad.buttons!=0) v=pad.buttons;
        }
        return v;
    }
    static bool Key(int vk){ return GetAsyncKeyState(vk)<0; }
    // XInput bit assignments are also used for the corresponding keyboard actions.
    int Input()
    {
        int k=0; try{k=PadButtons();}catch(DllNotFoundException){}catch(EntryPointNotFoundException){}
        // Decode before merging keyboard input. LS + Backspace and LS + RS + B are not this gesture.
        if(k==Chord)k|=PadToggle;
        if(menu && (Key(0x1B) || Key(0x56)))k|=0x10;
        if(Key(0x26)) k|=1;
        if(Key(0x28)) k|=2;
        if(Key(0x25)) k|=4;
        if(Key(0x27)) k|=8;
        if(Key(0x21)) k|=0x100;
        if(Key(0x22)) k|=0x200;
        if(Key(0x0D)) k|=0x1000;
        if(Key(0x08)) k|=0x2000;
        if(Key(0x09)) k|=0x4000;
        if(!garageTest && Key(0x78)){k|=0x10000;stick=false;}
        return k;
    }
    void Open(Ped p, bool qa)
    {
        if(menu)return;
        if(pending!=null){Tell("Wait for delivery.");return;}
        if(catalog.Count==0){Tell("Episode content unavailable.");return;}
        string reason=Block(p);
        if(reason!=null){Tell(reason);return;}
        menu=true; automated=qa; badUI=false; toastUntil=0; owner=PlayerHandle(p);
        domain.SetData("VI.Menu",true);
        if(!qa)
        {
            controlEpisode=ep;
            Function.Call("SET_PLAYER_CONTROL", Player, false);
            pausedControl=true;
        }
        Filter();Log("open "+Pages[page]);
    }
    void RestoreControl()
    {
        if(menu || !pausedControl)return;
        // SET_PLAYER_CONTROL acts on the local player. A pause or a story
        // transition can take that control before the selector closes.
        if(Function.Call<bool>("IS_PLAYER_CONTROL_ON",Player)){pausedControl=false;return;}
        Ped p=Player.Character;
        if(Busy(p)!=null)return;
        if((owner!=PlayerHandle(p) || controlEpisode!=Function.Call<int>("GET_CURRENT_EPISODE")) &&
           !Function.Call<bool>("IS_PLAYER_SCRIPT_CONTROL_ON",Player))return;
        Function.Call("SET_PLAYER_CONTROL",Player,true);
        pausedControl=false;
    }
    void Close()
    {
        if(!menu)return;
        menu=false; automated=false; repeat=0;
        domain.SetData("VI.Menu",false);
        try {MM_UI(5,"");}catch{}
        Log("close");
        try {RestoreControl();}catch{ /* retry on the next gameplay tick */ }
    }
    void Move(int delta)
    {
        if(list.Count==0)return;
        int n=index+delta;
        index = n<0 ? (index==0?list.Count-1:0) : n>=list.Count ? (index==list.Count-1?0:list.Count-1):n;
        top=Math.Max(0,Math.Min(index,Math.Max(top,index-Rows+1)));
    }
    void Handle(Ped p, int k)
    {
        int fresh=k & ~oldKeys; oldKeys=k;
        if((k & PadToggle)!=0)
        {
            if(padSince<0)padSince=Now;
            if(!menu && !held && Now-padSince>=.65){fresh|=0x10000;held=true;}
        }
        else {padSince=-1;held=false;}
        if(menu && (fresh & 0x12030)!=0){Close();return;}
        if(!menu){if((fresh & 0x10000)!=0) Open(p,false);return;}
        int move=k & 0x303;
        if(move==0)repeat=0;
        else if(move!=repeat || Now>=nextRepeat)
        {
            Move(move==1?-1:move==2?1:move==256?-Rows:move==512?Rows:0);
            nextRepeat=Now+(move==repeat?.1:.34);repeat=move;
        }
        if((fresh & 12)!=0){page=(page+((fresh & 4)!=0?2:1))%3;Filter();}
        if((fresh & 0x4000)!=0 && page!=2){origin=(origin+1)%Origins.Length; Filter();}
        if((fresh & 0x1000)!=0)
        {
            if(page==2)Request(p,null);
            else if(list.Count!=0)Request(p,list[index]);
        }
    }
    void Panel(int x,int y,int w,int h,string rgb)
    {
        ui.Append("P ").Append(x).Append(' ').Append(y).Append(' ').Append(w).Append(' ').Append(h).Append(' ').Append(rgb).Append('\n');
    }
    void Label(int x,int y,int size,string color,string s,bool right)
    {
        ui.Append("T ").Append(x).Append(' ').Append(y).Append(' ').Append(size).Append(' ').Append(color)
          .Append(right?" 1 2|":" 1 0|").Append(s).Append('\n');
    }
    void Draw()
    {
        if(badUI)
        {
            Game.DisplayText("EPISODES / "+Pages[page]+" / "+(page==2?"Equip":Origins[origin]+" / "+(list.Count==0?"Empty": list[index].name))+" ~n~Arrows / Tab / Enter / Backspace", 180);
            return;
        }
        const string pink="255 157 192", white="249 248 253", muted="182 190 212", ink="27 22 39";
        ui.Length=0;
        Panel(49,113,365,338,"18 18 31 0.94 11");
        Label(66,136,15,white,"LIBERTY CITY",false);
        Label(396,137,10,pink,Campaign[ep]+"   /   FREE ROAM",true);
        for(int i=0;i<3;i++)
        {
            int x=65+i*112;
            if(i==page)Panel(x-4,160,108,22,"247 156 191 1 5");
            Label(x+5,171,9,i==page?ink:muted,Pages[i],false);
        }
        if(page==2)
        {
            Label(68,224,14,white,"PARACHUTE",false);
            Label(68,250,10,muted,"Equip before leaving the ground.",false);
            Label(68,272,10,muted,(stick?"Press A":"Press SPACE")+" in free fall to open.",false);
            Label(68,323,10,pink,!Flag("IV6.Chute.Ready")?"PARACHUTE SCRIPT OFFLINE":stick?"A   EQUIP":"ENTER   EQUIP",false);
        }
        else
        {
            Label(67,197,9,pink,Origins[origin]+"   /   "+(page==0?"GARAGE":"LOADOUT"),false);
            Label(396,197,9,muted,(list.Count==0?0:index+1)+" / "+list.Count,true);
            if(list.Count==0)Label(67,225,10,muted,"No entries. Change the filter.",false);
            for(int i=top;i<Math.Min(top+Rows,list.Count);i++)
            {
                Entry e=list[i]; int y=211+23*(i-top); bool sel=i==index;
                if(sel) Panel(61,y,341,22,"246 244 250 1 5");
                Label(67,y+11,10,sel?ink:white,e.name.Length>27?e.name.Substring(0,26)+".":e.name,false);
                Label(396,y+11,8,sel?ink:muted,(e.car?e.kind+"   ":"")+e.origin,true);
            }
        }
        if(Now<toastUntil) Label(67,405,9,pink,toast,false);
        else Label(67,405,9,muted,stick?"D-PAD  Move    LB / RB  Page    X  Filter":"ARROWS  Move    PGUP / DN  Page    TAB  Filter",false);
        Label(67,425,9,white,(stick?"A":"ENTER")+"  "+(page==0?"Deliver":"Equip")+"       "+(stick?"B":"BACKSPACE")+"  Close",false);
        try{MM_UI(5,ui.ToString());}catch{badUI=true;}
    }
    void Test(Ped me)
    {
        if(!test || Now<nextProbe) return;
        nextProbe=Now+.15;
        if(!File.Exists(commandPath))return;
        string s;
        try{
            s=File.ReadAllText(commandPath).Trim();
            if(s.Length==0 || s.Length>90)return;
            File.Delete(commandPath);
        }
        catch(IOException){return;}
        string[] args=s.ToLowerInvariant().Split(new[]{' '},StringSplitOptions.RemoveEmptyEntries);
        Log("test "+s);
        if(args.Length==0)return;
        if(args[0]=="dump"){Dump();return;}
        if(args[0]=="close"){Close();return;}
        if(args[0]=="open")
        {
            page=args.Length<2?0:args[1]=="weapon"?1:args[1]=="chute"?2:0;
            Filter(); Open(me,true);return;
        }
        if(args[0]=="filter" && args.Length==2)
        {
            int f=Array.IndexOf(Origins,args[1].ToUpperInvariant());
            if(f>=0){origin=f;Filter();}return;
        }
        if(catalog.Count==0){Log("no catalog");return;}
        if(args[0]=="chute"){Request(me,null);return;}
        if(args.Length==2)
        {
            foreach(Entry e in catalog)
                if((e.car && args[0]=="car" && e.model==args[1]) ||
                  (!e.car && args[0]=="weapon" && e.id.ToString()==args[1]))
                {Request(me,e);return;}
        }
        Log("command or item not in catalog");
    }
    double nextWorld;
    void Frame()
    {
        if (!menu && pending==null && Now<nextPoll) return;
        nextPoll=Now+.04;
        if(!menu && pausedControl){RestoreControl();if(pausedControl)return;}
        if(menu || pending!=null || Now>=nextWorld)
        {
            nextWorld=Now+1;
            int current=Function.Call<int>("GET_CURRENT_EPISODE");
            if(current!=ep || (catalog.Count==0 && Now>=retryCatalog))Load(current);
        }
        if (catalog.Count==0 && !test) return;
        bool front=Front();
        int k=0;
        if(front && !automated) k=Input();
        else if(!automated) {oldKeys=repeat=0;held=false;padSince=-1;if(menu)Close();}
        if(!test && !menu && pending==null && (k & (0x10000|PadToggle))==0)
        {
            oldKeys=k;held=false;padSince=-1;return;
        }
        Ped me=Player.Character;
        if(me==null || !me.Exists()){Close(); Release();return;}
        if (menu && (owner!=PlayerHandle(me) || Block(me)!=null)){Close();return;}
        if(test) Test(me);
        if(pending!=null){ Deliver(me); return; }
        if(front && !automated) Handle(me,k);
        if(menu) Draw();
    }
    void OnTick(object sender,EventArgs args)
    {
        try { Frame(); }
        catch(Exception e)
        {
            Close();Release();
            if(Now>=nextLog){Log("error "+e.GetType().Name+" "+e.Message);nextLog=Now+3;}
        }
    }
}

