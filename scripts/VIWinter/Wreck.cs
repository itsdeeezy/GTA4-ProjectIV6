// RTX only. Use the writer snapshot when present, otherwise shed the struck panel (rxwreck).
using System;
using GTA;
using GTA.Native;
public partial class VIWinter {
    bool wrecks,rxDents;
    [System.Runtime.InteropServices.DllImport("VIMinimap.asi",CallingConvention=System.Runtime.InteropServices.CallingConvention.Cdecl)]
    static extern float IV6Dent(int id,float x,float y,float z);
    // How far the metal has moved at a point of the car (its own axes, metres).
    float Dent(int id,float x,float y,float z){
        if(rxDents)return Math.Max(0,IV6Dent(id,x,y,z));
        GTA.Native.Pointer d=typeof(Vector3);Function.Call("GET_CAR_DEFORMATION_AT_POS",id,x,y,z,d);float far=((Vector3)d).Length();return far>=0&&far<3f?far:0;
    }
    // Bits of bent and guess: 1 bonnet, 2 boot, 4 roof, 8 sides, 16 so badly that all goes. ahead: 1 the blow came from the front, -1 from behind.
    void Wreck(Cover c,int id,int model,bool own,float dt,float jolt,float ahead,bool struck,float away){
        if(c.burnt>0){c.bent=c.guess=c.bare=c.toss=0;c.shed=false;return;}
        if(jolt>.05f||struck){
            if(tickTime-c.blowAt>1f||jolt>c.blowBy){c.blow=ahead;c.blowBy=jolt;}
            c.blowAt=tickTime;c.looks=3;c.lookAt=Math.Min(c.lookAt,Math.Max(tickTime+.04f,c.lookLast+.2f));
            if(struck)c.guess|=c.blow>.5f?1:c.blow<-.5f?2:12;
        }
        if(c.lookAt>tickTime+9f)c.lookAt=tickTime;
        if(away<40f&&tickTime>=c.lookAt&&c.looks==0&&c.bent==0&&c.health>=1000)c.lookAt=tickTime+4f;      // an undamaged car is not asked
        if(away<40f&&tickTime>=c.lookAt){
            c.lookLast=tickTime;c.lookAt=tickTime+(c.looks>0?.4f:own?2f:4f+Random01());if(c.looks>0)c.looks--;
            float status=rxDents?IV6Dent(id,0,0,0):-1;
            if(status==-2){c.lookAt=tickTime+.1f;return;}
            bool mapped=status>=0;
            Vector3 half=CarSize(model);short[] at;if(!panelPoints.TryGetValue(model,out at))at=null;
            float most=0;int now=0,panels=0;string tale="";
            for(int zone=0;zone<4&&(!rxDents||qa&&mapped);zone++){
                float worst=0;
                if(zone==3)for(int k=0;k<4;k++)worst=Math.Max(worst,Dent(id,((k&1)==0?.97f:-.97f)*half.X,(k<2?.28f:-.28f)*half.Y,.05f));
                else{
                    int asked=0;
                    if(at!=null)for(int k=1;k<12;k+=2){int i=zone*36+3*k;if(i+2>=at.Length||at[i+1]==0&&at[i+2]==0)continue;asked++;worst=Math.Max(worst,Dent(id,at[i]*.001f,at[i+1]*.001f,at[i+2]*.001f));}
                    if(asked==0)for(int k=-1;k<2;k++)worst=Math.Max(worst,zone==0?Dent(id,k*.45f*half.X,-.1f*half.Y,.95f*half.Z):Dent(id,k*.6f*half.X,(zone==1?.78f:-.85f)*half.Y,.35f*half.Z));
                }
                int bit=zone==0?4:zone==1?1:zone==2?2:8;most=Math.Max(most,worst);tale+=" "+(worst*100).ToString("0.0");
                if(worst>((c.bent&bit)!=0?.03f:.06f)){now|=bit;if(zone<3)panels++;}
            }
            if(mapped){now=0;c.guess=0;} // the mesh follows the damage, keep the rest of the panel
            else if(c.health>=1000)c.guess=0;
            else if((!rxDents||c.looks<2)&&most<.005f&&c.health<990)now|=c.guess;      // a hard blow, damage, and no answer about the metal: then the part that was hit
            if(now!=0&&(most>.22f||panels>1||c.health<450))now|=16;
            int fresh=now&~c.bent;
            if(qa&&(mapped&&c.looks>0||fresh!=0||now!=c.bent||struck||c.looks>1))Log("Wreck "+id+" bent="+now+" was="+c.bent+" cm roof bonnet boot side="+tale+(rxDents?(mapped?" map":" no-map"):"")+" health="+c.health+" blow="+c.blow.ToString("0.00")+" guess="+c.guess+" roof="+c.roof+" hood="+c.hood+" rear="+c.rear+" cm="+(c.load*100).ToString("0.0"));
            if(fresh!=0&&c.known>.8f&&c.load>.02f){      // thrown off in lumps and powder; a car that comes into view already bent is simply bare there
                bool all=(fresh&16)!=0;if((all||(fresh&1)!=0)&&c.hood>.15f)c.toss|=2;if((all||(fresh&2)!=0)&&c.rear>.15f)c.toss|=4;if((all||(fresh&4)!=0)&&c.roof>.15f)c.toss|=1;}
            c.bent=now;
        }
        c.shed=false;if(c.bent==0){c.bare=0;return;}
        var life=c.past;if(life.since>.002f)Fold(c);life.since=0;      // no new layer as long as it is bent
        bool whole=(c.bent&16)!=0,top=whole||(c.bent&4)!=0,nose=whole||(c.bent&1)!=0,tail=whole||(c.bent&2)!=0;float off=c.known>.8f?dt*5f:9f;
        if(c.slide>0&&c.slide<1&&(top||nose)){c.slide=0;c.toss|=1;top=true;c.roof=Math.Min(c.roof,.3f);}      // the sheet on its way over the glass flies on
        c.shed=c.known>.8f&&(top&&c.roof>.03f||nose&&c.hood>.03f||tail&&c.rear>.03f);
        if(top)c.roof=Math.Max(0,c.roof-off);if(nose)c.hood=Math.Max(0,c.hood-off);if(tail)c.rear=Math.Max(0,c.rear-off);
        // Ice, frost and snow on the panes stand where the panes were; salt, door snow and drift are one skin round the car.
        c.bare=top||(c.bent&8)!=0?63:(nose?1:0)|(tail?2:0);if((c.bare&1)!=0)c.glass=Math.Max(0,c.glass-off);if((c.bare&2)!=0)c.back=Math.Max(0,c.back-off);
        c.grime=c.bank=c.side=0;if(whole&&!c.shed)c.load=.012f;
        if(c.toss!=0){int k=(c.toss&2)!=0?1:(c.toss&4)!=0?2:0;c.toss&=~(k==1?2:k==2?4:1);c.slabs+=k==0?2:3;c.slabZone=k;}
    }
}
