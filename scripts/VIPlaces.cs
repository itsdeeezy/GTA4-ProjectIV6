// Project IV6 / VI Places. Free-roam arrival titles for Liberty City.
// Ship with VIRaces in place of VICityEvents. No save, input or texture handles.
using System;
using System.Collections.Generic;
using System.IO;
using GTA;
using GTA.Native;

public class VIPlaces : Script
{
    sealed class Place
    {
        internal string Area, Name;
        internal bool Major;
        internal Place(string area, string name, bool major) { Area = area; Name = name; Major = major; }
    }
    // GET_NAME_OF_ZONE returns info.zon labels. Only named land areas participate.
    // Crossing a bridge, a tunnel or an unlabelled stretch keeps the previous shore.
    readonly Dictionary<string, Place> labels = new Dictionary<string, Place>(StringComparer.OrdinalIgnoreCase);
    void Area(string name, params string[] entries)
    {
        foreach (string s in entries) {
            int stop = s.IndexOf(' ');
            labels.Add(s.Substring(0,stop), new Place(name, s.Substring(stop+1).TrimStart('*'), s[stop+1]=='*'));
        }
    }
    void Init()
    {
        Area("Broker", "ESHOO East Hook", "BOAB BOABO", "ROTTH Rotterdam Hill", "HOBEH *Hove Beach",
             "FIISL *Firefly Island", "DOWTW *Downtown", "OUTL Outlook", "SCHOL Schottler",
             "FIREP Firefly Projects", "SUTHS South Slopes", "BEGGA Beachgate");
        Area("Dukes", "STEIN *Steinway", "EISLC *East Island City", "CERHE Cerveza Heights",
             "MEADP *Meadows Park", "MEADH Meadow Hills", "BEECW Beechwood City",
             "WILLI Willis", "FRANI *Francis International");
        Area("Bohan", "STHBO *South Bohan", "BOULE *The Boulevard", "FORSI *Fortside",
             "CHAPO Chase Point", "INSTI Industrial", "NRTGA Northern Gardens", "LTBAY Little Bay");
        Area("Alderney", "TUDOR *Tudor", "BERCH *Berchem", "ACTRR *Acter", "ALDCI *Alderney City",
             "LEFWO Leftwood", "ACTIP Acter Industrial", "PORTU Port Tudor", "NORMY Normandy",
             "WESDY *Westdyke", "ALSCF Correctional Facility");
        Area("Algonquin", "TMEQU The Meat Quarter", "WESMI Westminster", "PUGAT Purgatory",
             "CASGC Castle Garden City", "VASIH Varsity Heights", "MIDPW Middle Park West",
             "NOHOL *North Holland", "SUFFO Suffolk", "NORWO *Northwood", "MIDPA *Middle Park",
             "STARJ *Star Junction", "THTRI *The Triangle", "CITH City Hall", "LITAL *Little Italy",
             "THXCH *The Exchange", "CASGR *Castle Gardens", "EASON Easton", "EAHOL *East Holland",
             "CHITO *Chinatown", "LOWEA Lower Easton", "MIDPE Middle Park East", "LANCA Lancaster",
             "HATGA Hatton Gardens", "LANCE Lancet", "THPRES Presidents City", "FISSN Fishmarket North",
             "FISSO Fishmarket South");
        // Separate island arrivals even in borough-only mode.
        Area("Charge Island", "CHISL Charge Island");
        Area("Happiness Island", "HAPIN Happiness Island");
        Area("Colony Island", "COISL Colony Island");
    }

    readonly string scripts = Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"scripts");
    bool enabled = true, logged, panoramas;
    int districts = 2;
    public VIPlaces()
    {
        try {
            foreach (string line in File.ReadAllLines(Path.Combine(scripts,"VICityEvents.ini"))) {
                string[] pair = line.Split(';')[0].Split('=');
                int n;
                if (pair.Length!=2 || !int.TryParse(pair[1],out n)) continue;
                switch (pair[0].Trim().ToLowerInvariant()) {
                    case "enabled": case "banners": enabled=enabled && n!=0; break;
                    case "panoramas": panoramas=n!=0; break;
                    case "districts": districts=Math.Max(0,Math.Min(2,n)); break;
                }
            }
        } catch (IOException) { } catch (UnauthorizedAccessException) { }
        if (enabled) { Init(); IndexArt(); Tick+=Frame; }
    }

    Place here, pending;
    double since, nextSample, lastCard=-100, shownAt=-100;
    string title;
    readonly Dictionary<string,double> recent = new Dictionary<string,double>();
    void Silence()
    {
        here=pending=null;
        title=null;
    }
    void Observe(string key, double now)
    {
        Place p;
        if (key==null || !labels.TryGetValue(key,out p)) { pending=null; return; }
        if (pending!=p) { pending=p; since=now; return; }
        if (here==p || now-since<.8) return;
        Place from=here; here=p;
        if (from==null) return;                      // loading, respawning, leaving a menu or race
        bool different=from.Area!=p.Area;
        if (!different && (districts==0 || (districts==1 && !p.Major))) return;

        // Do not queue cards during border weaving. A new borough can preempt a district.
        string id=different ? "area:"+p.Area : "zone:"+p.Name;
        double previous;
        if ((!different && now-lastCard<12) || (recent.TryGetValue(id,out previous) && now-previous < (different?20:45))) return;
        recent[id]=lastCard=shownAt=now;
        title=(different ? p.Area : p.Name).ToUpperInvariant();
        prepared=measured=false;
    }

    double now;
    int lastTime;
    static bool Flag(string key)
    {
        object value=AppDomain.CurrentDomain.GetData(key);
        return value is bool && (bool)value;
    }
    static bool Wheel()
    {
        object mark=AppDomain.CurrentDomain.GetData("VI.WheelOpen");
        return mark is int && (int)mark!=0 && unchecked((uint)(Environment.TickCount-(int)mark+1))<180;
    }
    void Frame(object sender, EventArgs e)
    {
        if(retired.Count>0)FreeRetired();
        opacity=0;
        try {
            int time=Game.GameTime;
            int delta=unchecked(time-lastTime); lastTime=time;
            // Keep an interrupted title paused during the IV6 wheel, but never carry it through a race.
            if (!Flag("VI.RaceActive") && Wheel()) return;
            if (delta>0 && delta<1500) now+=delta*.001;
            if (title==null && now<nextSample) return;
            if (Flag("VI.RaceActive") || Flag("VI.RobActive") || Flag("VI.Arrest") ||
                Flag("CS.Picker") || Flag("VI.Cinema") || Flag("VI.Menu") || Flag("iFruit.Out") ||
                AppDomain.CurrentDomain.GetData("VI.ModShop.Menu")!=null || !Player.CanControlCharacter ||
                Function.Call<bool>("GET_MISSION_FLAG") || Function.Call<bool>("IS_PAUSE_MENU_ACTIVE") ||
                Function.Call<bool>("IS_SCREEN_FADED_OUT") || Function.Call<bool>("IS_SCREEN_FADING_OUT") ||
                Function.Call<bool>("IS_PLAYER_BEING_ARRESTED")) {
                Silence(); nextSample=now+.2; return;
            }
            if (now>=nextSample) {
                nextSample=now+.2;
                Ped me=Player.Character;
                if (me==null || !me.Exists() || !me.isAlive) { Silence(); return; }
                Vector3 pos=me.Position;
                Observe(Function.Call<string>("GET_NAME_OF_ZONE",pos.X,pos.Y,pos.Z),now);
            }
            if (title!=null) {
                double age=now-shownAt;
                if (age>=3.35) title=null;
                else Paint(age);
            }
        } catch (Exception ex) {
            Silence(); nextSample=now+2;
            if (!logged) {
                logged=true;
                try { File.AppendAllText(Path.Combine(scripts,"VIPlaces.log"),ex.ToString()+Environment.NewLine); } catch { }
            }
        }
    }
    // A compact index keeps only the current title in the texture pool.
    sealed class Slice { internal long start; internal int len; }
    readonly Dictionary<string,Slice> images=new Dictionary<string,Slice>(StringComparer.Ordinal);
    GTA.Texture active;
    readonly List<KeyValuePair<int,GTA.Texture>> retired=new List<KeyValuePair<int,GTA.Texture>>();
    void FreeRetired() {
        for(int i=retired.Count-1;i>=0;i--)
            if(unchecked(Environment.TickCount-retired[i].Key)>4000){ try{retired[i].Value.Dispose();}catch{} retired.RemoveAt(i); }
    }
    string loaded;
    int opacity;
    string file;
    bool graphicsFailure,prepared;
    void IndexArt() {
        file=Path.Combine(scripts,"VIPlaces.bin");
        try {
            using(var reader=new BinaryReader(File.OpenRead(file))) {
                if(reader.ReadInt32()!=0x36415649) throw new InvalidDataException("Banner library version");
                int count=reader.ReadInt32();
                if(count!=213 && count!=426) throw new InvalidDataException("Banner count");
                for(int i=0;i<count;i++){
                    int ep=reader.ReadInt32();string name=reader.ReadString();int n=reader.ReadInt32();
                    var stream=reader.BaseStream;
                    if(ep<0 || ep>2 || name.Length>64 || n<8 || n>2000000 || stream.Position+n>stream.Length)
                        throw new InvalidDataException("Invalid place image");
                    images.Add(ep+"|"+name,new Slice{start=stream.Position,len=n});
                    stream.Position+=n;
                }
            }
            PerFrameDrawing+=new GTA.GraphicsEventHandler(Present);
        }catch(Exception e){Fail(e);}
    }
    void Fail(Exception e) {
        graphicsFailure=true; measured=false;
        if(!logged) {
            logged=true;
            try { File.AppendAllText(Path.Combine(scripts,"VIPlaces.log"),e.Message+Environment.NewLine); }catch{}
        }
    }
    void Prepare() {
        int ep=Function.Call<int>("GET_CURRENT_EPISODE");
        string key=(ep<0 || ep>2?0:ep)+"|"+(panoramas && images.Count==426?"ART|":"")+title;
        if(active!=null && key==loaded)return;
        Slice slice;
        if(!images.TryGetValue(key,out slice))throw new InvalidDataException("Missing "+key);
        using(var r=new BinaryReader(File.OpenRead(file))) {
            r.BaseStream.Position=slice.start;
            byte[] png=r.ReadBytes(slice.len);
            if(png.Length!=slice.len)throw new EndOfStreamException();
            var next=new GTA.Texture(png);
            var old=active;active=next;loaded=key;
            // (1.3) never free a title texture the same frame: the sprite of the last frame can still sit in the game's
            // draw list, and freeing it under that list crashed GTA IV (GTAIV+0x7F4026 after a tp). Retire it, free later.
            if(old!=null)retired.Add(new KeyValuePair<int,GTA.Texture>(Environment.TickCount,old));
        }
    }
    void Present(object sender,GTA.GraphicsEventArgs e) {
        if(opacity<=0 || title==null || active==null || graphicsFailure)return;
        var g=e.Graphics;
        var saved=g.Scaling;
        try {
            g.Scaling=GTA.FontScaling.Pixel;
            var screen=Game.Resolution;
            float ratio=Math.Min(screen.Width/1920f,screen.Height/1080f);
            if(ratio<=0) return;
            float travel=6*(1-opacity/255f);
            g.DrawSprite(active,screen.Width*.5f,screen.Height*.136f-travel*ratio,
                468*ratio,175.5f*ratio,0f,System.Drawing.Color.FromArgb(opacity,255,255,255));
        }catch(Exception ex){ Fail(ex); }
        finally {g.Scaling=saved;}
    }
    void Paint(double age) {
        if(!graphicsFailure) {
            try {
                if(!prepared){Prepare();prepared=true;}
                opacity=(int)(255*Ease(age/.28)*(1-Ease((age-2.88)/.47)));
                return;
            }catch(Exception ex){ Fail(ex); }
        }
        Draw(age);   // also works when only the compiled library was manually copied
    }

    static float Ease(double t)
    {
        t=Math.Min(1,Math.Max(0,t));
        return (float)(t*t*(3-2*t));
    }
    // The project's in-game font 6 calibration is in Gunplay.TxtF.
    bool measured;
    float dotOffset, size;
    static void Font(float scale)
    {
        Function.Call("SET_TEXT_FONT",6);
        Function.Call("SET_TEXT_SCALE",scale,scale);
        Function.Call("SET_TEXT_CENTRE",true);
        Function.Call("SET_TEXT_RIGHT_JUSTIFY",false);
        Function.Call("SET_TEXT_DROPSHADOW",false,0,0,0,0);
        Function.Call("SET_TEXT_EDGE",false,0,0,0,0);
        Function.Call("SET_TEXT_WRAP",0f,1f);
    }
    void Measure(float scale, float pixel)
    {
        measured=true;
        dotOffset=float.NaN;
        int split=title.IndexOf(' ');
        if (split<=0 || split!=title.LastIndexOf(' ')) return;
        try {
            Font(scale);
            string left=title.Substring(0,split), right=title.Substring(split+1);
            float w1=Function.Call<float>("GET_STRING_WIDTH_WITH_STRING","STRING",left);
            float w2=Function.Call<float>("GET_STRING_WIDTH_WITH_STRING","STRING",right);
            string spaced=left+"  "+right;
            float w=Function.Call<float>("GET_STRING_WIDTH_WITH_STRING","STRING",spaced);
            float gap=(w-w1-w2)/pixel;
            if (w1>0 && w2>0 && w<.55f && gap>13 && gap<44) {
                dotOffset=(w1-w2)*.5f;
                title=spaced;
            }
        } catch { } // The normal single space works without native width measurement.
    }
    void Layer(float x,float y,float scale,int red,int green,int blue,int alpha)
    {
        Font(scale);
        Function.Call("SET_TEXT_COLOUR",red,green,blue,alpha);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING",x,y,"STRING",title);
    }
    void Draw(double age)
    {
        float amount=Ease(age/.22)*(1-Ease((age-2.88)/.47));
        int a=(int)(amount*255);
        if (a<=0) return;
        System.Drawing.Size screen=Game.Resolution;
        float pixel=screen.Width>0 ? (float)screen.Height/screen.Width/1080f : 1f/1920f;
        const float py=1f/1080f;
        if (!measured) size=title.Length>17?.023f:.026f;
        float scale=size/.0463f;
        float center=.136f-.003f*(1-amount);
        float y=center-size*.69f;
        Function.Call("SET_TEXT_RENDER_ID",ScreenRid());
        if (!measured) Measure(scale,pixel);
        // Neutral legibility fallback only if the illustration library is missing.
        Layer(.5f+pixel*2,y+py*4,scale,12,15,17,a*9/10);
        Layer(.5f-pixel*2,y,scale,23,24,27,a*3/4);
        Layer(.5f+pixel,y+py*2,scale,47,43,35,a);
        Layer(.5f-pixel,y-py,scale,159,147,127,a);
        Layer(.5f,y,scale,255,247,228,a);
        Function.Call("SET_TEXT_CENTRE",false);
        if (!float.IsNaN(dotOffset)) {
            float x=.5f+dotOffset;
            Function.Call("DRAW_RECT",x+pixel,center+2*py,8*pixel,8*py,24,25,27,a*3/4);
            Function.Call("DRAW_RECT",x,center,6*pixel,6*py,255,201,113,a);
            Function.Call("DRAW_RECT",x,center,2*pixel,10*py,255,233,204,a);
            Function.Call("DRAW_RECT",x,center,10*pixel,2*py,255,233,204,a);
        }
    }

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
}
