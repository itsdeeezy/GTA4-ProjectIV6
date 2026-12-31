// What a whole body does to the snow (BodyPress): somebody who falls presses his shape in, a sliding or dragged one leaves one long
// furrow, a crouching one a trough wider than his boot prints. In deep snow the legs also push the snow aside at knee height, so long
// coats swing over a hollow instead of through the surface (CoatClear). The ground renderer gets it all as ordinary press marks (record 9).
using System;
using System.Collections.Generic;
using GTA;
using GTA.Native;
public partial class VIWinter {
    sealed class Lain {public Vector3 p,crouch;public float at,seen;public int shapes;public bool touch;}
    readonly Dictionary<int,Lain> lain=new Dictionary<int,Lain>(32);readonly List<int> left=new List<int>(16);
    bool bodyPress,coatClear,pressRead;
    Lain LainOf(Ped p){
        if(!pressRead){pressRead=true;bodyPress=PeopleOption("BodyPress");coatClear=PeopleOption("CoatClear");}
        int id=WalkerId(p);Lain l;
        if(!lain.TryGetValue(id,out l)){
            if(lain.Count>48){left.Clear();foreach(KeyValuePair<int,Lain> k in lain)if(tickTime-k.Value.seen>20)left.Add(k.Key);foreach(int k in left)lain.Remove(k);}
            lain[id]=l=new Lain();
        }
        l.seen=tickTime;return l;
    }
    static Vector3 Flat(Vector3 v){v.Z=0;return v;}
    void Lie(Vector3 a,Vector3 b,float z,float w,float extra,float load){
        Vector3 d=Flat(b-a);float len=d.Length();if(len<.05f||len>4f)return;Vector3 m=(a+b)*.5f;m.Z=z;AddFx(9,m,d*(1f/len),w,Math.Max(.52f,len+extra),load,0,0);
    }
    void Body(Ped ped){
        Lain l=LainOf(ped);if(!bodyPress||!deform||activeDepth<=0)return;
        float speed=ped.Velocity.Length(),z;Vector3 hip=ped.GetBonePosition(Bone.Root);
        if(speed>12||!Street(hip,.55f,out z)||hip.Z-z>.45f){l.touch=false;return;}
        float snow=IV6Powder(hip.X,hip.Y,z,activeDepth);if(snow<.014f){l.p=hip;return;}
        if(!l.touch){l.touch=true;l.p=hip;l.shapes=0;l.at=-9;if(speed>1f)Impact(ped,hip,z,snow,speed);}
        float far=Flat(hip-l.p).Length();
        if(far>.24f){
            if(far<3f){
                Lie(l.p,hip,z,.46f,.18f,.66f);Vector3 way=Flat(hip-l.p)*(1f/far);
                if(hip.DistanceTo(camera)<25){
                    PowderAir(new Vector3(hip.X,hip.Y,z+.10f)+way*.2f,way*(.4f+.5f*speed)+new Vector3(0,0,.5f+.35f*Math.Min(4,speed)),.07f+.10f*Clamp01(snow*4),.55f,.25f+.3f*Clamp01(snow*5),true);
                    if(speed>1.2f)clouds[nextCloud++%clouds.Length]=new Effect{kind=17,p=new Vector3(hip.X,hip.Y,z+.08f)+way*.25f,v=way*(.5f+.5f*speed)+new Vector3(0,0,.9f),time=tickTime,life=.6f,w=.08f+.08f*Clamp01(snow*5),alpha=.3f+.4f*Clamp01(snow*5)};
                }
            }
            l.p=hip;l.shapes=0;
        }
        if(speed<1.6f&&l.shapes<4&&tickTime-l.at>=.45f){
            l.at=tickTime;l.shapes++;Vector3 head=ped.GetBonePosition(Bone.Head);
            if(head.Z-z<.6f)Lie(head,hip,z,.44f,.14f,.42f);
            for(int s=0;s<2;s++){
                Vector3 foot=ped.GetBonePosition(s==0?Bone.LeftFoot:Bone.RightFoot),hand=ped.GetBonePosition(s==0?Bone.LeftHand:Bone.RightHand);
                if(foot.Z-z<.4f)Lie(hip,foot,z,.18f,.06f,.34f);
                if(hand.Z-z<.3f){Vector3 shoulder=head+(hip-head)*.32f;if(Flat(hand-shoulder).Length()>.32f)Lie(shoulder,hand,z,.13f,.05f,.32f);}
            }
        }
    }
    // The snow a falling body drives out from under itself.
    void Impact(Ped ped,Vector3 hip,float z,float snow,float speed){
        float hard=Clamp01(speed/5f),loose=Clamp01(snow*6f);if(hip.DistanceTo(camera)>30||loose<.08f)return;
        Vector3 head=ped.GetBonePosition(Bone.Head),axis=Flat(head-hip);float len=Math.Max(.1f,axis.Length());axis*=1f/len;Vector3 side=new Vector3(axis.Y,-axis.X,0);
        for(int i=0;i<6;i++){
            Vector3 q=hip+axis*(len*(i/2)*.5f)+side*(i%2==0?-.24f:.24f);q.Z=z+.06f;Vector3 v=side*((i%2==0?-1:1)*(.7f+1.1f*hard))+axis*(.6f*(Random01()-.5f))+new Vector3(0,0,.8f+1.2f*hard);
            clouds[nextCloud++%clouds.Length]=new Effect{kind=17,p=q,v=v,time=tickTime,life=.6f,w=.07f+.10f*loose,alpha=.25f+.5f*loose};
            if(i%2==0)PowderAir(q,v*.7f,.10f+.12f*loose,.8f,.22f+.32f*loose,true);
        }
        Sound(5,hip,(ped==Player.Character?1f:.75f)*(.6f+.5f*hard),.86f);
    }
    // Crouched: shins and knees sweep the snow between the prints.
    void Crouch(Ped ped,bool own){
        if(activeDepth<.05f||!own&&!ped.isInCombat)return;Lain l=LainOf(ped);if(!bodyPress)return;
        if(!Function.Call<bool>("IS_CHAR_DUCKING",ped)){l.crouch=Vector3.Zero;return;}
        Vector3 p=ped.Position;if(l.crouch==Vector3.Zero){l.crouch=p;return;}
        float far=Flat(p-l.crouch).Length(),z;if(far<.30f)return;Vector3 from=l.crouch;l.crouch=p;if(far>2.5f||!Street(p,1.3f,out z))return;
        float snow=IV6Powder(p.X,p.Y,z,activeDepth);if(snow>.05f)Lie(from,p,z,.52f,.16f,.62f*Clamp01((snow-.04f)/.14f));
    }
    void LegRoom(Ped ped,Vector3 foot,Vector3 dir,float z,float snow){
        if(!pressRead)LainOf(ped);if(!coatClear||snow<.27f)return;
        Vector3 m=ped.Position;m.Z=z;AddFx(9,m+dir*.10f,dir,.50f,.76f,.28f*Clamp01((snow-.24f)/.10f),0,0);
    }
}
