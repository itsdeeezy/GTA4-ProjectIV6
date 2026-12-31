// One snapshot for the simulation and VIMinimap. The Options panel signals saves in
// the shared script domain. External edits are picked up by the timestamp check.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using GTA;
using GTA.Native;

public partial class VIWinter {
    const string winterIni=@"VIWinter\VIWinter.ini";
    [DllImport("VIMinimap.asi",CallingConvention=CallingConvention.Cdecl,CharSet=CharSet.Ansi,ExactSpelling=true)]
    static extern void IV6WinterOptions(string values,float light,float tint,float bounce);
    DateTime loadedIni;
    object lastSignal;
    int nextPoll;
    bool propsLoaded,propPhysics,tyreSpray,treeLights,reportedOptionsError;
    void LoadProps(){if(!propsLoaded){IndexProps();propsLoaded=true;}}
    void PollOptions(){
        int now=Environment.TickCount;
        object signal=AppDomain.CurrentDomain.GetData("VI.WinterChanged");
        if(signal==lastSignal && unchecked(now-nextPoll)<0 && nextPoll!=0)return;
        nextPoll=unchecked(now+1000);
        if(signal!=lastSignal||(!less||!Disk.Same(winterIni,loadedIni))&&File.GetLastWriteTimeUtc(winterIni)!=loadedIni)LoadOptions(true);
        lastSignal=signal;
    }
    void LoadOptions(bool running){
        try{
            DateTime stamp=File.GetLastWriteTimeUtc(winterIni);
            bool exists=File.Exists(winterIni);
            var fresh=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
            bool section=false;
            if(exists)foreach(string raw in File.ReadAllLines(winterIni)){
                string line=raw.Split(';','#')[0].Trim();
                if(line.StartsWith("[")){section=line.Equals("[Winter]",StringComparison.OrdinalIgnoreCase);continue;}
                int at=line.IndexOf('=');
                if(section&&at>0)fresh[line.Substring(0,at).Trim()]=line.Substring(at+1).Trim();
            }
            bool was=winter;
            float oldDepth=startDepth,oldGather=Slider("Accumulation",1,0,10);
            bool oldLife=lifeRead&&(shovellers!=On(fresh,"Shovellers")||ploughs!=On(fresh,"SnowPloughs")||balls!=On(fresh,"SnowballFights"));
            bool oldHabits=habitsRead&&(peopleHabits!=On(fresh,"PeopleHabits")||shelter!=On(fresh,"Shelter")||blizzardWalk!=On(fresh,"BlizzardWalk")||icySteps!=On(fresh,"IcySteps"));
            cfg.Clear();foreach(var pair in fresh)cfg[pair.Key]=pair.Value;
            rest=Setting("ScriptRest","2")!="0";less=rest&&Setting("ScriptRest","2")!="1";
            bool plugin=File.Exists("VIMinimap.asi");
            bool enable=plugin&&File.Exists(@"VIWinter\ground.bin")&&Setting("Enabled","0")=="1"&&Environment.GetEnvironmentVariable("IV6_WINTER_OFF")==null;
            // Never pass a tune file or a command. Only numeric [Winter] settings cross the boundary.
            var numbers=new StringBuilder();
            foreach(var pair in cfg){
                float x;
                if(pair.Key.Equals("Enabled",StringComparison.OrdinalIgnoreCase)||
                   !float.TryParse(pair.Value,NumberStyles.Float,CultureInfo.InvariantCulture,out x)||
                   float.IsNaN(x)||float.IsInfinity(x))continue;
                numbers.Append(pair.Key).Append('=').Append(x.ToString("R",CultureInfo.InvariantCulture)).Append('\n');
            }
            numbers.Append(enable?"Enabled=1\n":"Enabled=0\n");
            if(plugin&&(exists||was))IV6WinterOptions(numbers.ToString(),enable?Slider("Daylight",1,0,1):0,Slider("DayTint",.4f,0,1),1);
            deform=PeopleOption("Displacement");carSnow=PeopleOption("CarSnow");treeShed=PeopleOption("TreeShed");
            wipers=PeopleOption("Wipers");glassFrost=PeopleOption("WindowFrost");carGrime=PeopleOption("CarGrime");
            propPhysics=PeopleOption("PropPhysics");tyreSpray=PeopleOption("TyreSpray");stepKick=PeopleOption("StepKick");
            startDepth=Slider("DepthCm",13,0,30)*.01f;
            if(!was||oldDepth!=startDepth){activeDepth=startDepth;looseSnow=-1;}
            maxDepth=Math.Max(startDepth,Slider("MaxDepthCm",26,0,40)*.01f);
            if(!was||oldGather!=Slider("Accumulation",1,0,10))gather=Slider("Accumulation",1,0,10);
            baseRho=Slider("Density",110,55,350);storm=Slider("Snowfall",1,0,1.6f);
            int mode=(int)Slider("Blizzard",1,0,2);
            if(mode!=blizzardMode){blizzardMode=mode;nextBlizzard=-1;blizzardGoal=0;}
            fogAmount=Slider("SnowFog",1,0,1);
            float sky=Slider("Overcast",.35f,0,1);
            if(sky!=overcast){overcast=sky;nextSky=-1;weatherAt=0;}
            packet[9]=Slider("Christmas",1,0,1);packet[10]=Slider("Wind",.53f,-4,4);
            packet[11]=Slider("Quality",1,.35f,1.3f);
            treeLights=PeopleOption("PlazaTree")&&PeopleOption("TreeLights");
            if(running&&was){
                // A despawned ped or a missing optional module must not prevent the other restores.
                if(!enable&&forceCloud)RestoreOption(delegate{Function.Call("RELEASE_WEATHER");forceCloud=false;});
                if(!enable)RestoreOption(delegate{Drive(null,0,false);});
                if(oldLife||!enable){RestoreOption(LifeEnd);RestoreOption(delegate{PropsGone(true);});lifeRead=false;}
                if(oldHabits||!enable)RestoreOption(HabitsEnd);
                if(winterClothing&&!PeopleOption("WinterWardrobe"))RestoreOption(PutBack);
                if(!enable||packet[9]<=0)RestoreOption(delegate{PlazaClear(true,true,true);});
                if(!enable||!PeopleOption("PeopleSnow"))RestoreOption(delegate{IV6People(coatRows,0);});
                if(!enable||SoundVolume()==0){
                    heard[6]=0;heardCount=0;RestoreOption(delegate{IV6Hear(heard,0);});
                }
                if(wade!=1&&(!enable||!PeopleOption("DeepSnowWalk")))RestoreOption(delegate{
                    Function.Call("SET_CHAR_MOVE_ANIM_SPEED_MULTIPLIER",Game.LocalPlayer.Character,1f);wade=1;
                });
                if(gesture!=null&&(!enable||!PeopleOption("NikoCold")))RestoreOption(delegate{
                    Ped me=Game.LocalPlayer.Character;
                    if(me!=null&&me.Exists()&&Function.Call<bool>("IS_CHAR_PLAYING_ANIM",me,gestureDict,gesture))
                        Function.Call("CLEAR_CHAR_SECONDARY_TASK",me);
                    gesture=null;
                });
                if(!enable){
                    RestoreOption(delegate{People(null,0,false);});activeLast=false;
                    weatherAt=coverCheck=0;throwPressed=false;release=0;ClearBalls();
                }
            }
            winterClothing=PeopleOption("WinterWardrobe");coldIdles=PeopleOption("ColdIdles");
            exhale=PeopleOption("ColdBreath");pedSteps=PeopleOption("PedFootprints");
            coldRead=habitsRead=peopleSnowRead=pressRead=bloodRead=false;
            snowVolume=-1;tyreScan=0;
            winter=enable;
            if(running&&enable)LoadProps();
            loadedIni=stamp;reportedOptionsError=false;
            if(running)Log("options enabled="+winter+" depth="+startDepth+" snowfall="+storm+" Christmas="+packet[9]+" cars="+carSnow+" breath="+exhale);
        }catch(Exception e){
            if(!reportedOptionsError)Log("options unavailable: "+e.Message);
            reportedOptionsError=true;
        }
    }
    void RestoreOption(Action restore){
        try{restore();}catch(Exception e){Log("winter cleanup: "+e.Message);}
    }
    static bool On(Dictionary<string,string> settings,string key){
        string value;return !settings.TryGetValue(key,out value)||value!="0";
    }
}
