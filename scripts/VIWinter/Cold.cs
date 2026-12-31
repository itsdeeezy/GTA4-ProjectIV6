// The cold Niko feels (NikoCold). How fast he gets cold depends on the weather, the hour and what he wears; walking and running keep him
// warm, a heated car, a room, a fire or something to eat or drink bring him back. Cold hands: the game's own gestures of its freezing
// passers-by (amb@cold), only while he stands or strolls with empty hands, never in missions, cutscenes, fights or on the phone, and any
// button ends them. ColdHurts=1 takes a little health from somebody who stays out in a blizzard in a shirt; it can never kill him.
using System;
using GTA;
using GTA.Native;
public partial class VIWinter {
    // Niko's own tops, uppr_000 .. uppr_016, by what they are: leather, down jacket (3), shirt (4), jumper (6), suits, biker leather (16)
    static readonly float[] topWarmth={.55f,.65f,.50f,.90f,.15f,.40f,.25f,.40f,.45f,.45f,.40f,.40f,.40f,.40f,.55f,.30f,.60f};
    float chill,fed,stood,coldAt=-9,gestureTill,gestureNext,coldLog,frozen,hurtAt,clipAt,wearing=.5f;int health=-1,money=-1;string gesture,gestureDict="amb@cold";bool nikoCold,coldHurts,coldRead,coldHold;
    bool HandsFree(Ped p){
        if(p.isInVehicle()||p.isRagdoll||p.isDead||p.isSwimming||p.isInCombat||p.isInMeleeCombat||(int)p.Weapons.Current.Type!=0||Player.WantedLevel>0||throwPressed||flying.Count>0)return false;
        if(Game.isGameKeyPressed(GameKey.Attack)||Game.isGameKeyPressed(GameKey.Aim)||Game.isGameKeyPressed(GameKey.EnterCar)||Game.isGameKeyPressed(GameKey.Jump)||Game.isGameKeyPressed(GameKey.Action))return false;
        int held=Function.Call<int>("GET_MODEL_PED_IS_HOLDING",p);if(held!=0&&held!=-1)return false;
        return !Function.Call<bool>("GET_MISSION_FLAG")&&Function.Call<bool>("IS_PLAYER_CONTROL_ON",Player)&&!Function.Call<bool>("IS_CHAR_IN_AIR",p)&&!Function.Call<bool>("IS_CHAR_DUCKING",p)&&
            !Function.Call<bool>("IS_CHAR_GETTING_IN_TO_A_CAR",p)&&!Function.Call<bool>("IS_AMBIENT_SPEECH_PLAYING",p);
    }
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions,System.Security.SecurityCritical]
    void Cold(Ped p,float dt,bool inside){
        if(!coldRead){coldRead=true;nikoCold=PeopleOption("NikoCold");coldHurts=Setting("ColdHurts","0")=="1";}
        if(!nikoCold&&!peopleHabits)return;
        try{
            // a gesture under way gives way at once
            if(gesture!=null){
                float v=p.Velocity.Length();
                if(tickTime>gestureTill)gesture=null;
                else if(gestureDict==rainDict&&ownCoat!=null&&gestureTill-tickTime>.9f&&gestureTill-tickTime<4f)Shed(p,ownCoat,dt);
                if(gesture==null){}
                else if(inside||v>2.2f||!HandsFree(p)){if(Function.Call<bool>("IS_CHAR_PLAYING_ANIM",p,gestureDict,gesture))Function.Call("CLEAR_CHAR_SECONDARY_TASK",p);gesture=null;gestureNext=tickTime+4;}
            }
            float step=tickTime-coldAt;if(step<.25f)return;coldAt=tickTime;step=Math.Min(step,2f);
            int h=p.Health,m=Player.Money;bool car=p.isInVehicle();
            // food and drink: health comes back, or a few dollars go at a stand
            if(health>=0&&!car&&(h-health>=5&&h-health<=100||money-m>0&&money-m<=12)){fed=90;chill=Math.Max(0,chill-.45f);if(qa)Log("cold: something warm, health "+health+" to "+h+", money "+money+" to "+m);}
            health=h;money=m;fed=Math.Max(0,fed-step);
            int top=Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION",p,1);wearing=top>=0&&top<topWarmth.Length?topWarmth[top]:.45f;
            float speed=p.Velocity.Length(),effort=playerAir!=null?playerAir.exert:Clamp01(speed/5.5f);
            int hour=World.CurrentDayTime.Hours;bool dark=hour<7||hour>=20;
            float bite=.40f+(dark?.12f:0)+.12f*Clamp01(storm)+.55f*blizzard+.10f*Clamp01(air.Length()/9f),goal=Clamp01(bite*(1.15f-wearing)-.55f*effort-(fed>0?.35f:0)),slow=goal>chill?75f:35f;
            if(inside){goal=0;slow=22;}
            else if(car){Vehicle v=p.CurrentVehicle;bool bike=v!=null&&v.Model.isBike;if(bike)goal=Clamp01(goal+.25f*Clamp01(speed/20f));else{goal=v!=null&&v.EngineRunning?0:goal*.45f;slow=v!=null&&v.EngineRunning?30:60;}}
            else foreach(Hot f in hot)if((f.p-p.Position).Length()<5.5f){goal=0;slow=10;break;}
            if(!coldHold)chill+=(goal-chill)*Math.Min(1,step/slow);
            if(qa&&tickTime>coldLog){coldLog=tickTime+10;Log("cold: chill "+chill.ToString("0.00")+" goal "+goal.ToString("0.00")+" bite "+bite.ToString("0.00")+" top "+top+" effort "+effort.ToString("0.00"));}
            if(inside||car){stood=0;frozen=0;return;}
            stood=speed<1.9f?stood+step:0;
            if(stood>3.5f&&gesture==null&&tickTime>gestureNext&&tickTime>ownBrush&&HandsFree(p)&&OwnShake(p))return;
            if(nikoCold&&chill>.48f&&stood>3.5f&&gesture==null&&tickTime>gestureNext&&HandsFree(p)){
                if(!Function.Call<bool>("HAVE_ANIMS_LOADED",coldDict)){if(tickTime>clipAt){clipAt=tickTime+4;coldRequested=true;Function.Call("REQUEST_ANIMS",coldDict);}}
                else{
                    bool hands=Random01()<.5f;gestureDict=coldDict;gesture=(speed>.38f?"walk_":"stand_")+(hands?"blowhands":"rubarms");
                    Function.Call("TASK_PLAY_ANIM_SECONDARY_UPPER_BODY",p,gesture,coldDict,4f,0,0,0,0,hands?5000:5333);
                    gestureTill=tickTime+5.4f;gestureNext=gestureTill+4f+22f*Clamp01((.95f-chill)/.45f)+4f*Random01();
                    if(hands&&playerAir!=null){playerAir.wisps=0;playerAir.breathAt=pedestrianTime+.92f;playerAir.secondBreath=pedestrianTime+3.04f;}
                    if(qa)Log("cold: "+gesture+" at chill "+chill.ToString("0.00"));
                }
            }
            // off unless wanted: a slow loss that stops well before it is dangerous
            frozen=nikoCold&&chill>.90f?frozen+step:0;
            if(coldHurts&&frozen>30&&tickTime>hurtAt&&h>40&&Player.WantedLevel==0&&!p.isInCombat&&!Function.Call<bool>("GET_MISSION_FLAG")&&Function.Call<bool>("IS_PLAYER_CONTROL_ON",Player)){hurtAt=tickTime+6;p.Health=h-1;health=h-1;}
        }catch(Exception e){PeopleError(e);nikoCold=false;}
    }
}
