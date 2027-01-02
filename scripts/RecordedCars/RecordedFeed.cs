using System;
using System.IO;
using System.Collections.Generic;
using System.Globalization;
using System.Text.RegularExpressions;
namespace IV6.Audio {
 public sealed class RecordedFeed {
  public struct Reading {
   public int Handle,Gear,Redline;
   public string Family; internal string BankId;
   public bool Tuned;
   public double Throttle,Revs,Speed;
   internal double Slip;
   internal bool Nitrous;
   public bool Running {get{return Family!=null&&Handle!=0;}}
  }
  class Profile {
   public int Limit,Cyl,Cut,Body;
   public string Id,Induction;
   public float[] Power,Coast,Idle,Vent,Pop,Compressor;
   public void Drop(){Power=Coast=Idle=Vent=Pop=Compressor=null;}
  }
  const int Rate=48000,Period=1024,Span=16*Period,Rows=22;
  readonly string dir;
  readonly Dictionary<string,Profile> routes=new Dictionary<string,Profile>();
  public int Pops,Vents,Upshifts,Downshifts;
  public string Error {get;private set;}
  public double TurboGain {get;private set;}
  public double Master {get;private set;}
  public double Boost {get;private set;}
  public int Routes {get{return routes.Count;}}
  Reading current,prev;
  int stamp;
  Profile active;
  static double Sat(double v){return v<0?0:v>1?1:v;}
  static double Ease(double v){v=Sat(v);return v*v*(3-2*v);}
  RecordedFeed(string path){
   dir=path;Master=1;
   string f=Path.Combine(path,"gain.txt");double g;
   if(File.Exists(f)&&double.TryParse(File.ReadAllText(f).Trim(),NumberStyles.Float,CultureInfo.InvariantCulture,out g)&&g>=0&&g<=1.5)Master=g;
   TurboGain=1;
   f=Path.Combine(path,"turbo.txt");
   if(File.Exists(f)&&double.TryParse(File.ReadAllText(f).Trim(),NumberStyles.Float,CultureInfo.InvariantCulture,out g)&&g>=0&&g<=1.5)TurboGain=g;
  }
  public static RecordedFeed Load(string path){
   try{
    if(File.ReadAllText(Path.Combine(path,"enable.txt")).Trim()!="1")return null;
    var feed=new RecordedFeed(path);
    foreach(var row in File.ReadAllLines(Path.Combine(path,"motors.tsv"))){
     var v=row.Split('\t');
     if(v.Length!=9||!Regex.IsMatch(v[2],"^iv6[a-z0-9]+$"))continue;
     var p=new Profile{Id=v[2],Cyl=int.Parse(v[4]),Limit=int.Parse(v[5]),Induction=v[6],Cut=int.Parse(v[7]),Body=int.Parse(v[8])};
     if(p.Limit<4500||p.Limit>10000||p.Cut<30||p.Cut>250||p.Body<60||p.Body>450)continue;
     feed.routes.Add(v[0]+"_"+v[1],p);
    }
    return feed.Routes>0?feed:null;
   }catch{return null;}
  }
  float[] Wave(string name,bool table){
   string path=Path.Combine(dir,name+".wav");
   long size=new FileInfo(path).Length;
   if(size<1000||size>1500000||(size&1)!=0||table&&size!=44+2*Rows*Span)throw new InvalidDataException(name);
   byte[] b=File.ReadAllBytes(path);
   if(b.Length!=size||BitConverter.ToInt32(b,0)!=0x46464952||BitConverter.ToInt32(b,8)!=0x45564157||
     BitConverter.ToInt32(b,20)!=65537||BitConverter.ToInt32(b,24)!=Rate||BitConverter.ToInt16(b,34)!=16||
     BitConverter.ToInt32(b,36)!=0x61746164||BitConverter.ToInt32(b,40)!=b.Length-44)throw new InvalidDataException(name);
   var x=new float[(b.Length-44)/2];
   for(int i=0,k=44;i<x.Length;i++,k+=2)x[i]=(short)(b[k]|(b[k+1]<<8))/32768f;
   return x;
  }
  public Reading Sample(int h,string family,string key,double rpm,double pedal){return Sample(h,family,key,rpm,pedal,0,0);}
  public Reading Sample(int h,string family,string key,double rpm,double pedal,int gear,double speed){
   Profile p;
   if(h==0||family==null||key==null||!routes.TryGetValue(family+"_"+key,out p))return new Reading();
   if(rpm>=500&&rpm<=10000)rpm/=p.Limit;
   if(!(rpm>=.025&&rpm<=1.9&&pedal>=0&&pedal<=1&&Math.Abs(speed)<300))return new Reading();
   return new Reading{Handle=h,Redline=p.Limit,Family=family,BankId=family+"_"+key,Tuned=key.Length>0,Revs=Sat(rpm),Throttle=pedal,Speed=Math.Abs(speed),Gear=gear>=1&&gear<=6?gear:0};
  }
  public void Publish(Reading v,int now){current=v;stamp=now;}
  sealed class Event {
   float[] sound;double index,step,gain;
   public bool Playing {get{return sound!=null;}}
   public void Stop(){sound=null;}
   public bool Fire(float[] src,double volume,double speed,int delay){
    if(src==null||sound!=null)return false;
    sound=src;gain=volume;step=speed;index=-delay*48*step;return true;
   }
   public double Next(){
    if(sound==null)return 0;
    double pos=index;index+=step;
    if(pos<0)return 0;
    int i=(int)pos;
    if(i>=sound.Length-1){sound=null;return 0;}
    return (sound[i]+(sound[i+1]-sound[i])*(pos-i))*gain;
   }
  }
  readonly Event vent=new Event(),pop=new Event();
  readonly float[] early=new float[2048];
  int tap;
  double turbulence,pipe,inhale,breath,noiseTarget,flutter;
  double recentLoad,r,t,angle,fade,idleIndex,rotor,air,lockout,armed,rearm,high,low,cut,blip,jitter,dither;
  int ups;
  uint seed;
  double Random(){seed=unchecked(seed*1664525u+1013904223u);return seed/2147483648.0-1;}
  // A lightly damped complex resonator. Unit-RMS scaling for uniform noise.
  // Coefficients change per callback, state is continuous across blocks.
  struct Band {
   double a,b,k,u,v;
   public void Tune(double center,double width){
    double r=Math.Exp(-Math.PI*width/Rate),x=2*Math.PI*center/Rate;
    a=r*Math.Cos(x);b=r*Math.Sin(x);k=Math.Sqrt(6*(1-r*r));
   }
   public double Play(double n){
    double z=a*u-b*v+k*n;
    v=b*u+a*v;u=z;return z;
   }
  }
  Band tip,shaftNoise,discharge;
  double blipLength,shaft,centerHz,gas,release,releaseAge,releaseTime,releaseSpin,wavePos;
  double pedalMemory,pressureMemory,spoolRange,boostRise,chargeHold,flow,loadAge;
  double pulseBody,bodyVelocity,edgeState,revDip;
  bool quick,paired,staged;
  double pressTime,valveAge,valveHold,valveFade,exhaustLP,airLP,dc,tipShade;
  double rise,coast,onset,tone,loud,flutterRate,bandRatio;
  void Induction(Profile p){
   tip=shaftNoise=discharge=new Band();
   shaft=gas=release=releaseAge=releaseSpin=wavePos=0;releaseTime=.22;centerHz=565;
   rise=.28;coast=.50;onset=.21;tone=1270;flutterRate=23;bandRatio=3.78;
   bool kit=current.Tuned;
   pressTime=valveAge=valveHold=valveFade=exhaustLP=airLP=dc=0;
   tipShade=current.Family=="iv6lp"?.39:current.Family=="iv6rx7"?.33:
    current.Family=="iv6z33"?.25:current.Family=="iv6rx8"?.24:current.Family=="iv6sup"?.11:current.Tuned?.15:.108;
   pedalMemory=current.Throttle;
   pressureMemory=flow=loadAge=pulseBody=bodyVelocity=edgeState=revDip=0;
   spoolRange=.566;boostRise=.085;chargeHold=.085;
   quick=current.Family=="iv6r35";
   paired=quick||current.Family=="iv6z33"||current.Family=="iv6r33"||current.Family=="iv6r34";
   staged=p.Id=="iv6rx7"||p.Id=="iv6rx7j"||p.Id=="iv6rx7v";
   loud=kit?.88:.39;
   switch(current.Family){
    case "iv6sup":
     bool bomex=p.Id=="iv6supb";
     rise=bomex?.259:.384;coast=bomex?.64:.81;onset=bomex?.302:.399;
     spoolRange=bomex?.424:.435;boostRise=bomex?.084:.112;
     tone=bomex?1250:968;loud=bomex?1.07:.92;flutterRate=bomex?17:12;bandRatio=bomex?3.75:3.45;break;
    case "iv6r34":
     bool west=p.Id=="iv6r34cw";
     rise=west?.233:kit?.304:.22;loud=west?.54:kit?.91:.36;tone=west?1370:kit?1110:1500;flutterRate=west?27:20;coast=.59;break;
    case "iv6r33":rise=kit?.34:.233;tone=1190;flutterRate=21;bandRatio=4.17;break;
    case "iv6r35":rise=kit?.21:.181;coast=.65;tone=995;onset=.135;chargeHold=.73;boostRise=.056;loud=kit?.76:.42;flutterRate=32;bandRatio=3.49;break;
    case "iv6rx7":rise=staged?.198:.355;coast=staged?.47:.68;onset=staged?.169:.343;
     loud=staged?(p.Id=="iv6rx7j"?.49:kit?.72:.43):.80;
     tone=p.Id=="iv6rx7v"?1540:p.Id=="iv6rx7j"?1280:1100;flutterRate=16;bandRatio=3.86;break;
    case "iv6rx8":rise=.228;onset=.204;tone=1360;bandRatio=3.47;loud=.695;coast=.433;break;
    case "iv6s14":loud=kit?.65:.32;rise=kit?.263:.193;tone=1530;flutterRate=29;break;
    case "iv6s15":rise=.358;tone=1320;coast=.68;flutterRate=17;break;
    case "iv6ecl":rise=.198;onset=.16;tone=1480;break;
    case "iv6evo7":rise=kit?.234:.184;coast=.42;tone=1450;flutterRate=26;bandRatio=3.35;break;
    case "iv6evo9":rise=kit?.212:.166;coast=.41;tone=1540;flutterRate=31;onset=.178;bandRatio=3.44;break;
    case "iv6z33":loud=.62;rise=.23;coast=.55;tone=1040;flutterRate=19;bandRatio=4.27;break;
   }
   tone+=(p.Body-200)*.65;
   if(current.Family=="iv6evo7"||current.Family=="iv6evo9"){chargeHold=.27;loud*=.88;}
   if(staged)chargeHold=.16;
  }
  public double Shaft {get{return shaft;}}
  public double RenderRevs {get{return r;}}
  // Road sound is generated inside the existing mono engine mix. One voice
  // per driver, with no world objects, audio handles or per-frame allocation.
  internal static double Scrub(double x,double y,double vx,double vy,bool grounded){
   double n=x*x+y*y,s=vx*vx+vy*vy;
   if(!grounded || !(n>.64&&n<1.1&&s>36&&s<12100))return 0;
   double slip=Math.Abs(vx*y-vy*x)/Math.Sqrt(n);
   return Ease((slip-1.5)/4)*Ease((Math.Sqrt(s)-6)/8);
  }
  internal struct RoadTravel {
   int id,when;
   double x,y,z,last;
   internal double Read(int handle,int now,double px,double py,double pz,double fx,double fy,double speed,bool ground){
    uint age=unchecked((uint)(now-when));
    bool same=handle==id && id!=0 && age<180;
    double dx=px-x,dy=py-y,dz=pz-z;
    if(same && ground && age<24 && speed>6)return last;
    x=px;y=py;z=pz;when=now;id=ground?handle:0;
    double len=Math.Sqrt(dx*dx+dy*dy+dz*dz);
    if(!same||!ground||!(speed>6 && speed<110 && age>=24 && len>.025 &&
       len<speed*age*.003+.3 && Math.Abs(dz)<.55*len))return last=0;
    return last=Scrub(fx,fy,dx*speed/len,dy*speed/len,true);
   }
  }
  uint roadSeed=3185039;
  double tireGain,airGain,airStart,airSlow,airQuick,wash,tread,ring1,ring2,wander;
  bool priorBoost;
  void ResetRoad(){
   tireGain=airGain=airStart=airSlow=airQuick=wash=tread=ring1=ring2=wander=0;
   priorBoost=false;
  }
  double RoadSample(double slip,bool nitro) {
   if(nitro&&!priorBoost)airStart=1;
   priorBoost=nitro;
   if(!nitro && slip==0 && tireGain<.0001 && airGain<.0001 && airStart<.0001)return 0;
   tireGain+=(slip-tireGain)*(slip>tireGain?.0019:.00053);
   airGain+=((nitro?1:0)-airGain)*(nitro?.0026:.00047);
   airStart*=.99969;
   roadSeed=unchecked(roadSeed*1664525u+1013904223u);
   double noise=roadSeed/2147483648.0-1;
   airSlow+=.1*(noise-airSlow);
   airQuick+=.63*(noise-airQuick);
   // Pressure release, followed by a much softer rush while the valve is open.
   double jet=(airQuick-airSlow)*airGain*(.054+.18*airStart);
   // Lightly damped rubber resonance. Keep a little tread noise below the squeal.
   wander+=.001*(noise-wander);
   double f=.100+.045*tireGain+.058*wander;
   double spark=airQuick-.018*ring2-ring1;
   ring2+=f*spark;
   ring1+=f*ring2;
   wash+=.38*(noise-wash);
   tread+=.08*(wash-tread);
   return jet+tireGain*(.035*ring2+.029*(wash-tread));
  }
  void Begin(Profile p){
   ResetRoad();
   if(active!=p){
    if(active!=null)active.Drop();
    active=p;
    p.Power=Wave(p.Id+"_power",true);p.Coast=Wave(p.Id+"_coast",true);p.Idle=Wave(p.Id+"_idle",false);
    if(p.Induction=="t" && current.Family=="iv6sup")p.Compressor=Wave("supra_rotor",false);
    if(current.Tuned){
     p.Pop=Wave(p.Id+"_pop",false);
     if(p.Induction=="t")p.Vent=Wave(p.Id+"_vent",false);
    }
   }
   vent.Stop();pop.Stop();prev=current;Induction(p);
   r=low=high=current.Revs;recentLoad=t=current.Throttle;
   angle=fade=idleIndex=rotor=air=lockout=armed=rearm=cut=blip=Boost=jitter=dither=0;
   turbulence=pipe=inhale=breath=noiseTarget=flutter=0;Array.Clear(early,0,early.Length);tap=0;ups=0;seed=(uint)(p.Limit+p.Body);
  }
  // Interpolate continuous crank phase and speed on each load surface.
  static double Lookup(float[] v,int a,int b,double x,double y){
   double f=v[a]+(v[b]-v[a])*x;
   a+=Span;b+=Span;
   return f+(v[a]+(v[b]-v[a])*x-f)*y;
  }
  static double Limit(double x){
   double a=Math.Abs(x);
   if(a<.61)return x;
   double over=a-.61;
   return Math.Sign(x)*(.61+.23*over/(.23+over));
  }
  public bool Read(float[] output,int now){
   if(output==null)return false;
   Array.Clear(output,0,output.Length);
   Profile p;
   if(!current.Running||current.BankId==null||unchecked((uint)(now-stamp))>180||output.Length==0||output.Length>2400||!routes.TryGetValue(current.BankId,out p)){
    if(active!=null){active.Drop();active=null;pop.Stop();vent.Stop();}
    Boost=0;return false;
   }
   if(p!=active||prev.Handle!=current.Handle){
    try{Begin(p);}catch(Exception e){p.Drop();active=null;routes.Remove(current.BankId);Error=e.GetType().Name;return false;}
   }
   double dt=output.Length/(double)Rate,rev=current.Revs,pedal=current.Throttle;
   lockout-=dt;rearm-=dt; // Retain pre-cut pedal through the RPM drop.
   recentLoad=Math.Max(pedal,recentLoad-2.25*dt);
   bool up=false,down=false;
   if(lockout<=0&&current.Speed>3&&prev.Speed>2){
    if(current.Gear>0&&prev.Gear>0){up=current.Gear>prev.Gear;down=current.Gear<prev.Gear;}
    else if(current.Gear==0&&prev.Gear==0){
     up=high>.55&&high-rev>.136&&recentLoad>.40&&current.Speed>=prev.Speed-.15;
     down=low>.18&&rev-low>.135&&t<.53&&current.Speed<=prev.Speed+.04;
    }
   }
   if(up||down){
    high=low=rev;lockout=.29;
    if(up){Upshifts++;ups++;cut=p.Cut*.001;revDip=quick?.014:current.Family=="iv6spy"?.026:.048;}
    else {Downshifts++;blip=blipLength=.144+p.Cut*.00063;}
   }
   high=Math.Max(rev,high-.32*dt);low=Math.Min(rev,low+.32*dt);
   bool turbo=p.Induction=="t",blower=p.Induction=="s";
   // Sample charge BEFORE release. A pedal lift dumps the pipe. A fast gear
   // cut unloads the compressor briefly but leaves the shaft spinning.
   bool jz=p.Compressor!=null;
   bool shut=pedal<.22&&prev.Throttle>=.22;
   double urgency=Ease((pedalMemory-pedal-.075)/.731);
   double stored=Math.Max(Boost,pressureMemory);
   pedalMemory+=(pedal-pedalMemory)*(1-Math.Exp(-dt/.104));
   pressureMemory=Math.Max(Boost,pressureMemory*Math.Exp(-dt/.105));
   if(Boost>.30&&pedal>.48&&cut<=0)pressTime=Math.Min(.42,pressTime+dt);
   else pressTime=Math.Max(0,pressTime-.72*dt);
   if((up||shut)&&armed>.33){
    if(rearm<=0){
     if(turbo&&stored>(jz?.255:.30)&&pressTime>(jz?.087:.143)&&!vent.Playing&&TurboGain>0){
      // Only one release source per event. Bypass on the short cut,
      // a profile-specific pneumatic tail only on an abrupt throttle lift.
      releaseAge=releaseSpin=0;
      release=0;
      if(up || !current.Tuned){
       release=stored*loud*(up?(quick?.02:.178):urgency*.49);
       releaseTime=up?Math.Min(.144,p.Cut*.00114):.162+.113*stored;
      }else if(urgency>.22 && vent.Fire(p.Vent,(jz?Math.Sqrt(stored):stored)*(.12+.84*urgency),
          jz?.978+.022*stored+.009*Random():.87+.102*stored+.076*(1-urgency)+.033*Random(),10)){
         Vents++;valveAge=0;valveFade=1;
         valveHold=jz?.17+.30*Ease((stored-.28)/.595)*urgency:.055+.32*Ease((stored-.55)/.45)*urgency;
       }
     }
     // Keep fast shift cuts dry. Long hot overrun can light the exhaust.
     if(current.Tuned&&armed>(turbo?.862:.74)&&(!turbo||r>.819&&urgency>.54)&&
        (shut&&!up||up&&p.Cut>=83&&p.Cyl>=8&&armed>.92)&&
        pop.Fire(p.Pop,(up?.34:turbo?.21:.64)*(.92+.12*Random()),.75+p.Body*.00127+.045*Random(),up?16:(int)(86+26*Random())))Pops++;
    }
    if(shut)pressTime=0;rearm=.24;armed=0;
   }
   if(pedal>.39&&rev>.32&&cut<=0)armed=Math.Max(rev,armed-dt*.5);
   else armed=Math.Max(0,armed-dt*.56);
   double shaftHz=0;
   if(turbo){
    double load=Sat(current.Speed/6.5);
    double curve=Ease((r-onset)/spoolRange);
    if(staged){
     // Small primary first, then overlap the second compressor.
     double cross=p.Id=="iv6rx7v"?.554:.492;
     curve=.57*Ease((r-.147)/.364)+.43*Ease((r-cross)/.249);
    }
    double drive=Math.Pow(pedal,.71)*(.14+.86*load)*curve;
    if(jz && current.Speed<3.5)
     drive=Math.Max(drive,.49*pedal*Ease((r-.46)/.34)*(1-Ease(current.Speed/3.5)));
    if(cut>0)drive*=quick?.80:.16;
    shaft+=(drive-shaft)*(1-Math.Exp(-dt/(drive>shaft?rise:coast)));
    double target=shaft*pedal*(cut>0?chargeHold:1);
    loadAge=Math.Max(0,Math.Min(1,loadAge+(target>.72?dt*1.8:-dt*4.2)));
    Boost+=(target-Boost)*(1-Math.Exp(-dt/(target>Boost?boostRise:.05)));
    shaftHz=513+tone*shaft+26*flutter+(staged?85*Ease((r-.54)/.23):0);
    if(jz)shaftHz=(1120+(p.Id=="iv6supb"?5050:4620)*Math.Pow(shaft,1.42))/bandRatio;
    tip.Tune(shaftHz*bandRatio,shaftHz*(p.Compressor==null?.325:.43));
    shaftNoise.Tune(shaftHz,shaftHz*.084);
    discharge.Tune(1270+960*shaft+p.Body*1.72,550+460*shaft);
   }
   if(blower)Boost+=(pedal*r*r-Boost)*(1-Math.Exp(-dt/.053));
   double dtSample=1.0/Rate;
   // Pipe resonance in Hz stays fixed while combustion harmonics pass it.
   double throat=6.2831853*(p.Body*1.36+74)/Rate;
   double colour=(p.Cyl==8?.255:p.Cyl==12?.144:p.Cyl==6?.213:.169);
   double bite=p.Id=="iv6supb"?.23:p.Id=="iv6supv"?.295:current.Tuned?.164:.083;
   double throttleCut=quick?.49:current.Family=="iv6spy"?.66:.85;
   double response=quick?.00096:current.Family=="iv6spy"?.00041:.00063;
   double tau=up||cut>0?Math.Min(.00128,2.64/(p.Cut*48)):blip>0?.00068:.000478;
   double trim=(current.Tuned?1:.924)*Master;
   double presence=.008+(p.Body-120)*.000042+(current.Tuned?.006:0);
   double airLevel=p.Cyl==8?.63:p.Cyl==12?1.15:.84;
   int delay1=270+p.Body/2,delay2=809+p.Body;
   double pitch=p.Limit*Period/(120.0*Rate);
   for(int i=0;i<output.Length;i++){
    double shift=Ease(cut*1800/p.Cut)*Ease((p.Cut*.001-cut)*210);
    double match=blip>0?(.54+.46*Sat(current.Speed/12))*Ease(Math.Min((blipLength-blip)/(.23*blipLength),blip/(.74*blipLength))):0;
    cut-=dtSample;blip-=dtSample;
    double throttle=Math.Max(pedal*(1-throttleCut*shift),(current.Tuned?.805:.572)*match);
    t+=(throttle-t)*(throttle>t?response:.00089);
    revDip*=.99948;
    r+=(Math.Min(1,rev+match*(current.Tuned?.104:.066)-revDip*shift)-r)*tau;
    jitter+=.003*(Random()-jitter);
    dither+=.00027*(Random()-dither);
    double rate=Math.Max(.10,r)*(1+.048*jitter+.32*dither);
    double row=Sat((r-.105)/.895)*(Rows-1);
    int q=Math.Min(Rows-2,(int)row);
    int k=(int)angle,a=q*Span+k,b=q*Span+((k+1)&(Span-1));
    double on=Lookup(p.Power,a,b,angle-k,row-q);
    double off=Lookup(p.Coast,a,b,angle-k,row-q);
    angle+=pitch*rate;
    if(angle>=Span)angle-=Span;
    double spin=Ease((r-.11)/.17);
    int ii=(int)idleIndex,jj=ii+1==p.Idle.Length?0:ii+1;
    double idle=p.Idle[ii]+(p.Idle[jj]-p.Idle[ii])*(idleIndex-ii);
    idleIndex+=.984+.14*spin+.03*t+.08*dither;
    if(idleIndex>=p.Idle.Length)idleIndex-=p.Idle.Length;
    double motor=on*(.62+.38*r)*(turbo?.93+.12*Boost:1)*t+off*(.265+.36*r)*(1-t);
    bodyVelocity+=throat*(motor-pulseBody-.76*bodyVelocity);
    pulseBody+=throat*bodyVelocity;
    edgeState+=(motor-edgeState)*.091;
    // Retain clean throttle-off pulses while adding manifold bark on load.
    double snap=motor-edgeState;
    motor+=colour*(bodyVelocity*.86+pulseBody*.59-motor*.27);
    motor+=(snap+motor*motor-.017*t)*bite*t*(.51+.72*r);
    // Non-repeating breath, pipe pressure and induction noise follow the load.
    double noise=Random();
    flutter+=.00135*(noise-flutter);
    turbulence+=(noise-turbulence)*(.13+.22*r);
    pipe+=.145*(turbulence-pipe);
    inhale+=.058*(pipe-inhale);
    breath+=.011*(inhale-breath);
    noiseTarget+=.00035*(Math.Abs(on)-noiseTarget);
    double rush=((pipe-inhale)*1.8+(inhale-breath)*2.8+(turbulence-pipe)*.28);
    motor=motor*(1+flutter*1.44)+rush*(presence+.026*r)*(.52+.74*t)*(.55+4.3*noiseTarget)*airLevel;
    double y=idle*(.55-.53*spin)*(1-.68*t)+motor*(.26+.74*spin+.33*t*(1-spin))*(1-(quick?.105:.221)*shift);
    // Roll off only excess upper rasp, including what's printed into
    // the non-turbo exhaust samples. All detail bands remain phase continuous.
    exhaustLP+=.251*(y-exhaustLP);
    y+=tipShade*(exhaustLP-y);
    if(turbo){
     centerHz+=(shaftHz-centerHz)*.00142;
     air+=(shaft-air)*.00127;
     gas+=(Boost-gas)*.00153;
     double tipSound=tip.Play(noise);
     if(p.Compressor!=null){
      int m=(int)wavePos,n=m+1==p.Compressor.Length?0:m+1;
      double real=p.Compressor[m]+(p.Compressor[n]-p.Compressor[m])*(wavePos-m);
      wavePos+=centerHz*bandRatio/6000;
      if(wavePos>=p.Compressor.Length)wavePos-=p.Compressor.Length;
      tipSound=(2.72+1.24*Sat((shaft-air)*32))*real+.31*tipSound;
     }
     flow+=.00102*((1-.44*loadAge+.13*Sat((shaft-air)*13))-flow);
     // Emphasise spin-up, then let the loaded exhaust come forward.
     // Let air move with the compressor without a pure sine sweeping
     // through the driver's ear on every lift. Pull it back on steady boost.
     double ramp=4*air*(1-air);
     tipSound*=1+(p.Compressor!=null?.23:staged?.09:.14)*ramp;
     double pressure=(.085*air+.915*gas)*(1+.39*ramp)*loud*flow;
     double whine=(jz?.0021:paired?.0033:.0041)*shaftNoise.Play(Random());
     double induction=pressure*((p.Compressor!=null?.0086:paired?.0064:.0073)*tipSound+
        whine+(paired?.022:.015)*(turbulence-inhale));
     if(!paired && current.Tuned)
      induction+=Ease((gas-.77)/.207)*t*(.009*(turbulence-inhale)+.026*snap);
     double dump=discharge.Play(noise);
     if(release>0){
      releaseAge+=dtSample;
      double v=releaseAge/releaseTime;
      releaseSpin+=6.2831853*flutterRate*(1-.71*v)*dtSample;
      double env=Ease(releaseAge*152)*(1-v)*(1-v);
      induction+=release*env*(.019*dump+.043*(turbulence-pipe))*(1+.145*Math.Sin(releaseSpin));
      if(v>=1)release=0;
     }
     if(vent.Playing){
      valveAge+=dtSample;
      // Shorten the existing tail gracefully if a driver re-applies throttle.
      if(t>.48&&valveAge>.06 || valveAge>valveHold)
       valveFade*=t>.48?.9983:.99966;
      induction+=vent.Next()*valveFade;
      if(valveFade<.0005)vent.Stop();
     }
     airLP+=.408*(induction-airLP);
     y+=TurboGain*(.67*induction+.33*airLP);
    }else if(blower){
     air+=.00051*(t*r-air);
     rotor+=6.2831853*rate*p.Limit*(p.Id=="iv6chgh"?.205:p.Id=="iv6brzm"?.248:.182)/Rate;
     if(rotor>6.2831853)rotor-=6.2831853;
     y+=(Math.Sin(rotor)+.23*Math.Sin(2*rotor)+1.44*(turbulence-pipe))*(p.Id=="iv6chgh"?.014:.0088)*air*(.90+2*jitter)*(.72+.48*r);
    }
    fade=Math.Min(1,fade+.0015);
    y+=.83*pop.Next()+RoadSample(current.Slip,current.Nitrous);
    dc+=.00145*(y-dc);y-=dc;
    // Short diffuse return with no feedback. Clear it on a car switch.
    double ret=early[(tap-delay1)&2047]*.113+early[(tap-delay2)&2047]*.082-early[(tap-1727)&2047]*.046;
    early[tap]=(float)y;tap=(tap+1)&2047;
    output[i]=(float)Limit((y+ret)*fade*trim);
   }
   prev=current;return true;
  }
 }
}