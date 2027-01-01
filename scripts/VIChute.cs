// Project IV6 - cross-episode parachute. Uses the installed Complete Edition
// canopy via IV6's shared model loader. Never writes saves, player outfits or
// weapon inventory. Only the IV6 menu can arm our chute in TBoGT.
using System;
using System.IO;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

// World axes in metres: GTA heading zero faces +Y, increasing toward -X.
internal struct ChuteFlight
{
    internal float yaw, bank, speed, down, age;
    internal static float Limit(float v, float lo, float hi) { return Math.Min(hi, Math.Max(lo, v)); }
    static float Approach(float v, float to, float rate, float dt)
    {
        return to + (v - to) * (float)Math.Exp(-rate * dt);
    }
    internal static bool CanOpen(bool falling, float vz, float clearance)
    {
        return falling && vz < -1.5f && clearance >= 6f;
    }
    internal ChuteFlight(float heading, float forward, float drop)
    {
        yaw = heading; bank = 0f; age = 0f;
        speed = Limit(forward, 0f, 24f); down = Limit(drop, 2f, 52f);
    }
    internal void Step(float dt, float steer, float pitch, float height)
    {
        dt = Limit(dt, 0f, .1f);
        age += dt;
        float brake = Limit(-pitch, 0f, 1f), dive = Limit(pitch, 0f, 1f);
        float flare = Limit((6f - height) / 4.5f, 0f, 1f);
        float filling = Limit(age / .72f, 0f, 1f);
        bank = Approach(bank, Limit(steer, -1f, 1f) * (1f - flare), 4f, dt);
        yaw = (yaw + bank * (45f + 10f * brake) * filling * dt + 360f) % 360f;
        float cruise = 10.8f + 5.4f*dive - 6.8f*brake;
        float sink = 4.3f + 4.7f*dive - 1.5f*brake + Math.Abs(bank)*1.35f;
        speed = Approach(speed, cruise * (1f - .85f*flare), 1.7f + 5f*flare, dt);
        down = Approach(down, sink*(1f-flare) + 1.6f*flare, 2f + 4f*filling + 5f*flare, dt);
    }
}

public class VIChute : Script
{
    const string EquipKey = "IV6.Chute.Equip";
    const string ModelName = "E2_Parachute";
    readonly AppDomain domain = AppDomain.CurrentDomain;
    readonly string dir = AppDomain.CurrentDomain.BaseDirectory;
    readonly string testPath, readyPath;
    readonly bool test;
    int episode = -1, owner, tick, lastTime, hash, requestedAt, recheckAt, testJumpAt, groundTicks;
    bool armed, ownsModel, flying, installed, testJump, releaseButton, pendingOpen;
    string lastError;
    GTA.Object canopy;
    ChuteFlight flight;

    [StructLayout(LayoutKind.Sequential)]
    struct Pad { public uint packet; public ushort buttons; public byte lt, rt; public short x, y, rx, ry; }
    [DllImport("VIMinimap.asi", CallingConvention=CallingConvention.Cdecl)]
    static extern int MM_Episodes();
    [DllImport("xinput9_1_0.dll")] static extern uint XInputGetState(uint player, out Pad pad);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    readonly uint pid = (uint)System.Diagnostics.Process.GetCurrentProcess().Id;
    bool hasPad = true, bridgeMissing;
    bool CampaignEnabled(int ep)
    {
        if(bridgeMissing)return false;
        try { return MM_Episodes()==ep; }
        catch (EntryPointNotFoundException) { }
        catch (DllNotFoundException) { }
        catch (BadImageFormatException) { }
        bridgeMissing=true;
        domain.SetData("IV6.Chute.Ready",false);
        Log("missing episode loader");
        return false;
    }
    static float Stick(short raw)
    {
        return Math.Sign(raw) * ChuteFlight.Limit((Math.Abs((int)raw)-7800)/24967f,0,1);
    }
    static bool Key(int code) { return Function.Call<bool>("IS_GAME_KEYBOARD_KEY_PRESSED", code); }
    bool Input(out float steer, out float pitch)
    {
        steer = pitch = 0;
        uint fg;
        GetWindowThreadProcessId(GetForegroundWindow(),out fg);
        int wheel=domain.GetData("VI.WheelOpen") as int? ?? 0;
        if (fg != pid || Flag("VI.Menu") || Flag("CS.Picker") || Flag("iFruit.Out") ||
            domain.GetData("VI.ModShop.Menu")!=null ||
            (wheel!=0 && unchecked((uint)(Environment.TickCount-wheel+1))<180) ||
            Function.Call<bool>("IS_MOBILE_PHONE_CALL_ONGOING"))
        {
            releaseButton=true;
            pendingOpen=false;
            return false;
        }
        bool open = Key(0x39);
        steer = (Key(0x1E)?1:0) - (Key(0x20)?1:0);
        pitch = (Key(0x11)?1:0) - (Key(0x1F)?1:0);
        if (hasPad) try
        {
            Pad pad;
            if (XInputGetState(0,out pad) == 0)
            {
                open |= (pad.buttons & 0x1000) != 0;
                if (steer == 0) steer = -Stick(pad.x);
                if (pitch == 0) pitch = Stick(pad.y);
            }
        }
        catch { hasPad = false; }
        if (!open) releaseButton=false;
        return open && !releaseButton;
    }
    bool Flag(string key) { return true.Equals(domain.GetData(key)); }
    public VIChute()
    {
        testPath = Path.Combine(dir, "vi6chute_test.txt");
        readyPath = Path.Combine(dir, @"common\data\iv6episodes\v1.ready");
        test = File.Exists(Path.Combine(dir, "minimap_test.txt"));
        Tick += OnTick;
        domain.SetData("IV6.Chute.Ready",true);
        Log("ready test=" + test);
    }
    void Log(string message)
    {
        try { File.AppendAllText(Path.Combine(dir, "scripts\\VIChute.log"), DateTime.Now.ToString("HH:mm:ss.fff ") + message + Environment.NewLine); }
        catch { }
    }
    void Hint(string s) { try { Game.DisplayText(s, 3200); } catch { } }
    static int Clock()
    {
        GTA.Native.Pointer p=typeof(int);
        Function.Call("GET_GAME_TIMER", p);
        return (int)p;
    }
    static float Height(Vector3 p)
    {
        GTA.Native.Pointer z=typeof(float);
        if (Function.Call<bool>("GET_GROUND_Z_FOR_3D_COORD",p.X,p.Y,p.Z+.3f,z))
            return Math.Max(0f,p.Z-(float)z);
        // Unloaded ground at altitude must not prevent deployment.
        return Math.Max(0f,p.Z);
    }
    void ReleaseModel()
    {
        if (ownsModel) try { Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED",hash); } catch { }
        ownsModel = false;
    }
    // A canopy needs both hands. Switch only the active slot. Never add
    // or remove a weapon and never carry the selection across player changes.
    int stowed;
    int Selected(Ped ped)
    {
        GTA.Native.Pointer slot=typeof(int);
        Function.Call("GET_CURRENT_CHAR_WEAPON",ped,slot);
        return (int)slot;
    }
    void Stow(Ped ped)
    {
        stowed=0;
        try {
            int slot=Selected(ped);
            if(slot<=0 || slot>36)return;
            Function.Call("SET_CURRENT_CHAR_WEAPON",ped,0,true);
            stowed=slot;
            if(test)Log("stowed "+slot);
        } catch { }
    }
    void Land(Ped ped)
    {
        int slot=stowed;
        Close("landed");
        if(slot==0)return;
        try {
            if(Selected(ped)==0 && Function.Call<bool>("HAS_CHAR_GOT_WEAPON",ped,slot)){
                Function.Call("SET_CURRENT_CHAR_WEAPON",ped,slot,true);
                if(test)Log("restored "+slot);
            }
        } catch { }
    }
    void Close(string reason)
    {
        if (canopy != null)
        {
            try { if (canopy.Exists()) canopy.Delete(); } catch { }
            canopy=null;
        }
        ReleaseModel();
        if (armed || flying) Log(reason);
        armed = flying = testJump = releaseButton = pendingOpen = false;
        stowed=0;
        groundTicks = 0;
    }
    bool Ready() { return ownsModel && Function.Call<bool>("HAS_MODEL_LOADED",hash); }
    bool Arm(int now)
    {
        if (armed || flying) return true;
        hash = new Model(ModelName).Hash;
        if (!Function.Call<bool>("IS_MODEL_IN_CDIMAGE",hash))
        {
            Log("canopy unavailable in episode "+episode);
            Hint("Parachute unavailable. Check the shared episode files.");
            return false;
        }
        Function.Call("REQUEST_MODEL",hash);
        requestedAt = now;
        ownsModel = armed = true;
        // A menu confirmation that also uses A must not deploy a parachute.
        releaseButton = true;
        Log("armed ep="+episode+" model="+hash);
        Hint("Parachute equipped. Press SPACE or A while falling.");
        return true;
    }
    void Place(Vector3 pos)
    {
        // E2_Parachute has its pivot at the canopy. Its suspension lines
        // descend 5.42 m to harness level. Bank around that lower point.
        float yaw=flight.yaw*((float)Math.PI/180f), roll=-flight.bank*.28f;
        float s=(float)Math.Sin(yaw/2), c=(float)Math.Cos(yaw/2);
        float r=(float)Math.Sin(roll/2), q=(float)Math.Cos(roll/2);
        float x=5.42f*(float)Math.Sin(roll);
        Function.Call("SET_OBJECT_QUATERNION",canopy,-s*r,c*r,s*q,c*q);
        Function.Call("SET_OBJECT_COORDINATES",canopy,
            pos.X+x*(float)Math.Cos(yaw),pos.Y+x*(float)Math.Sin(yaw),pos.Z+.5f+5.42f*(float)Math.Cos(roll));
    }
    void Open(Ped me, Vector3 pos, Vector3 v)
    {
        if (!Ready()) return;
        canopy=World.CreateObject(new Model(hash),pos+new Vector3(0,0,6));
        if (canopy==null || !canopy.Exists()) { Close("canopy creation failed"); return; }
        Function.Call("SET_OBJECT_COLLISION",canopy,false);
        Function.Call("FREEZE_OBJECT_POSITION",canopy,true);
        float h=me.Heading, rad=h*((float)Math.PI/180f);
        float fwd=-(float)Math.Sin(rad)*v.X+(float)Math.Cos(rad)*v.Y;
        flight = new ChuteFlight(h,fwd,-v.Z);
        Place(pos);
        flying=true; testJump=false;
        Stow(me);
        ReleaseModel();
        Log("deployed Z="+pos.Z.ToString("0.0"));
        Hint("Steer with A/D or left stick. W dives, S brakes.");
    }
    string Command()
    {
        if (!test || tick%5!=0) return "";
        try
        {
            if(!File.Exists(testPath))return "";
            string s=File.ReadAllText(testPath).Trim().ToLowerInvariant();
            if(s.Length>0)File.Delete(testPath);
            return s;
        }
        catch { return ""; }
    }
    void OnTick(object sender,EventArgs args)
    {
        try { Update(); }
        catch(Exception e)
        {
            Close("flight cancelled");
            string why=e.GetType().Name+" "+e.Message;
            if(lastError!=why){lastError=why;Log(why);}
        }
    }
    void Update()
    {
        tick++;
        string cmd=Command();
        if(cmd=="reset"){Close("test reset");return;}
        bool equip=Flag(EquipKey);
        if(equip)domain.SetData(EquipKey,null);
        equip |= cmd=="equip";
        if(!armed && !equip && cmd=="" && tick%6!=1)return;
        // The episode loader publishes this marker only after validating all
        // sources. Do not query slot 41 unless deployment was requested too.
        if(tick>=recheckAt || equip || cmd!="")
        {
            installed=File.Exists(readyPath);
            recheckAt=tick+90;
        }
        if(!installed)
        {
            Close("loader unavailable");
            if(equip || cmd!="")Log("missing shared episode marker");
            return;
        }
        int now=Clock();
        int ep=Function.Call<int>("GET_CURRENT_EPISODE");
        Ped me=Player.Character;
        if(me==null || !me.Exists() || !me.isAlive){Close("player unavailable");owner=0;return;}
        int id=((GTA.@base.iHandleObject)me).Handle;
        if(ep!=episode || id!=owner || now<lastTime)
        {
            Close("player changed");owner=id;episode=ep;
        }
        float dt=(now-lastTime)*.001f;lastTime=now;
        if(ep<0 || ep>2)return;
        // In Luis's campaign only handle an explicit IV6 request. Never
        // listen for an open press on a native TBoGT jump or change its slot.
        if(ep==2 && !armed && !equip && cmd=="")return;
        // A previous prep marker may survive an opt-out, failed load or campaign
        // change. Require live confirmation before any model or slot lookup.
        if(!CampaignEnabled(ep))
        {
            Close("campaign registration lost");
            if(equip || cmd!="")Log("campaign unavailable ep="+ep);
            return;
        }
        if(Function.Call<bool>("IS_PAUSE_MENU_ACTIVE"))return;
        if(Function.Call<bool>("GET_MISSION_FLAG") || Function.Call<bool>("IS_MINIGAME_IN_PROGRESS") ||
           (Function.Call<bool>("HAS_CUTSCENE_LOADED") && !Function.Call<bool>("HAS_CUTSCENE_FINISHED")) ||
           !Function.Call<bool>("IS_SCREEN_FADED_IN") || !Function.Call<bool>("IS_PLAYER_SCRIPT_CONTROL_ON",Player) ||
           !Function.Call<bool>("IS_PLAYER_CONTROL_ON",Player) || Flag("VI.Cinema") || Flag("CS.Picker"))
        {
            Close("mission or player control unavailable");
            if(cmd!="")Log("command skipped "+cmd);
            return;
        }
        if(ep==2 && (equip || armed) && !flying && Selected(me)==41)
        {
            Close("native parachute selected");
            if(equip)Hint("Native parachute selected. Switch weapons to use the IV6 parachute.");
            return;
        }
        if(equip)Arm(now);
        if(!armed && cmd=="")
        {
            if(ep==2 || me.isInVehicle() || !Function.Call<bool>("IS_CHAR_IN_AIR",me) || me.Velocity.Z>=-1.5f)return;
            float x,y;
            if(!Input(out x,out y) || !Function.Call<bool>("HAS_CHAR_GOT_WEAPON",me,41))return;
            if(Arm(now))releaseButton=false;
        }
        if(cmd=="status")Log("status episode="+ep+" armed="+armed+" ready="+Ready()+" flying="+flying+
            " Z="+me.Position.Z.ToString("0.0")+" vz="+me.Velocity.Z.ToString("0.0"));
        if(!armed)return;
        if(!flying && !Ready() && now-requestedAt>5500)
        {
            Close("canopy stream timeout");Hint("Parachute model could not load.");return;
        }
        if(me.isInVehicle()){if(flying)Close("entered vehicle");return;}
        if(Function.Call<bool>("IS_CHAR_IN_WATER",me) || Function.Call<bool>("IS_CHAR_SWIMMING",me))
        {Close("water");return;}
        if(cmd=="jump" && !flying)
        {
            if(!Ready()){Log("test jump refused, model not ready");return;}
            me.Position=me.Position+new Vector3(0,0,55f);
            me.Velocity=new Vector3(0,0,-4f);
            testJump=true;testJumpAt=now;Log("test jump");
            return;
        }
        bool air=Function.Call<bool>("IS_CHAR_IN_AIR",me);
        if(!air && !flying && !testJump)
        {
            pendingOpen=false;
            if(releaseButton){float x,y;Input(out x,out y);}
            return;
        }
        Vector3 v=me.Velocity, pos=me.Position;
        float height=Height(pos),steer,pitch;
        bool down=Input(out steer,out pitch);
        if(testJump && now-testJumpAt>3500){Log("test jump timed out");testJump=false;}
        if(!flying && ChuteFlight.CanOpen(air,v.Z,height))
        {
            // Keep one valid press while streaming. Recheck altitude before opening.
            pendingOpen |= down || cmd=="open" || testJump;
            if(pendingOpen) Open(me,pos,v);
        }
        else pendingOpen=false;
        if(!flying)return;
        if(canopy==null || !canopy.Exists()){Close("lost canopy");return;}
        if(!air && (height<2f || Math.Abs(v.Z)<1f))groundTicks++;else groundTicks=0;
        if(groundTicks>=2 || height<.8f){Land(me);return;}
        if(dt<=0)return;
        flight.Step(dt,steer,pitch,height);
        float hd=flight.yaw*((float)Math.PI/180f);
        if(!me.isRagdoll)me.Heading=flight.yaw;
        me.Velocity=new Vector3(-(float)Math.Sin(hd)*flight.speed,(float)Math.Cos(hd)*flight.speed,-flight.down);
        Place(pos);
    }
}

