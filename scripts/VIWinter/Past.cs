using System;

// What has happened to one car before we see it. Drawn from the car and the place it stands, so it is the same car as long as it is in
// view, and no two are alike. The panel shares (roof, hood, rear, glass, back: 1 = untouched .. 0 = bare) go on living in Winter.cs; the
// rest travels in record 40 to native Shape.h, which grows the height field from it. Also compiled by tools/winter/lab/pasts.cmd.
sealed class Past {
    public int seed;
    public float age,dirt,wind,drift,brush,tree,creep,hole,heat,since;                       // record 40
    public float roof=1f,hood=1f,rear=1f,glass=1f,back=1f,wipe,load,warm,slush,side,ice,push,aside;  // the start of the script's own bookkeeping
    public float hours,grime,bank;public string tale="";
    // The kinds and how often each comes, of a hundred parked cars. Shape.h knows them by the same numbers (Coat.h, enum Kind).
    static readonly string[] Name={"plain","untouched","half cleaned with a broom","just parked, warm bonnet","scoured by the wind","old crust, new snow","roof slab over the screen","only on the lee side","both sides swept, crest left","bites for snowballs","under a tree","eaten by the sun","broken into plates","only the shaded side left","roof slid right off"};
    static readonly float[] Often={0f,12f,11f,9f,9f,10f,8f,8f,7f,5f,5f,3f,4f,5f,4f};
    // What can happen to a car (0), a motorbike (1), a bus or lorry (2), a boat or helicopter (3): nobody sweeps a bus with a broom.
    static readonly int[] Fits={0x7ffe,1<<1|1<<3|1<<5|1<<10|1<<11,1<<1|1<<3|1<<4|1<<5|1<<7|1<<11|1<<12|1<<13,1<<1|1<<4|1<<5|1<<7|1<<10|1<<11|1<<12|1<<13};
    public int kind;
    static float Lim(float x){return x<0?0:x>1?1:x;}
    // snow: metres that lie on open ground now. wind: where it blows to, radians in the car's plan view. gale: 0 calm .. 1 storm.
    static float Lot(int block,int k){uint h=unchecked((uint)(block*48271+k*7919)*2654435761u);h^=h>>15;h=unchecked(h*2246822519u);h^=h>>13;return (h&0xffff)/65535f;}
    public static Past Of(int id,int place,bool parked,float snow,float wind,float gale,int avoid=0,int type=0,int block=0,float sun=-1.5708f){      // sun: where the noon sun stands, radians in the car's plan view
        uint s=unchecked((uint)id*2654435761u^(uint)place*2246822519u^0x5bd1e995u);
        Func<float> R=()=>{s^=s<<13;s^=s>>17;s^=s<<5;return (s>>8)/16777216f;};
        for(int k=0;k<6;k++)R();
        var p=new Past();p.seed=(int)(R()*1000000f)+1;
        // The houses near it: a street turns the wind along itself, a corner sends it back, a yard lies still. The same for a whole block, then a little of its own.
        float h1=Lot(block,1),h2=Lot(block,2),h3=Lot(block,3),h4=Lot(block,4);p.wind=wind+(h1-.5f)*1.5f+(R()-.5f)*1.1f;if(h2<.22f)p.wind+=3.14159f;p.wind=(float)Math.Atan2(Math.Sin(p.wind),Math.Cos(p.wind)*(1f-.7f*h3));
        float w=R();p.drift=Lim((.04f+.80f*w*w+gale*(.15f+.85f*R()))*(.45f+.95f*h4));
        if(parked){
            avoid|=~Fits[type];
            // What kind of car it is. Two that stand near each other are never of one kind (avoid: one bit a kind).
            int k=0;for(int tries=0;tries<40;tries++){float u=R()*100f;k=0;for(int q=1;q<Often.Length;q++){u-=Often[q];if(u<0){k=q;break;}}if(k>0&&(avoid>>k&1)==0)break;}
            if((avoid>>k&1)!=0&&(~Fits[type]>>k&1)!=0)k=1;
            p.kind=k;float a=R(),b=R(),c=R(),fell=snow/.13f;if(fell>1.25f)fell=1.25f;p.hours=9f+40f*a;p.age=Lim(.10f+.50f*b);p.dirt=Lim(.03f+.12f*c);p.tale=Name[k];p.load=(.07f+.07f*a)*fell;
            float loose=(float)Math.Exp(-6f*R());           // hardly any coat stays whole: a gust takes a corner, the next car's door a strip
            p.roof=1f-.35f*loose*R();p.hood=1f-.45f*loose*R();p.rear=1f-.45f*loose*R();
            switch(k){
                case 1:p.load=(.13f+.17f*a*(.4f+.6f*b))*fell;p.creep=.45f*c;p.age=.10f+.25f*b;p.roof=p.hood=p.rear=1f;break;                                                            // nobody has touched it
                case 2:p.load=(.08f+.09f*a)*fell;p.hole=R()<.6f?1f:.45f+.5f*R();p.back=R()<.5f?.1f:1f;p.since=R()<.55f?0f:.004f+.010f*R();break;                                          // its owner with a broom
                case 3:p.hours=.2f+1.6f*a;p.heat=.75f+.25f*R();p.warm=.9f;p.hood=.10f+.35f*b;p.roof=.72f+.28f*R();p.rear=.85f+.15f*R();p.glass=.12f*R();p.back=.15f+.35f*R();p.wipe=1f;p.push=.25f+.3f*R();p.dirt=.25f+.4f*c;p.since=0;p.age=.35f+.3f*b;break;   // just parked
                case 4:p.load=(.05f+.06f*a)*fell;p.drift=.85f+.15f*R();p.roof=.45f+.35f*R();p.hood=.40f+.35f*R();p.rear=.65f+.3f*R();p.glass=.5f+.4f*R();p.back=.7f+.3f*R();p.age=.55f+.35f*b;break;   // wind-scoured
                case 5:p.load=(.055f+.07f*a)*fell;p.age=.82f+.18f*b;p.dirt=.35f+.45f*c;p.roof=.55f+.4f*R();p.hood=.45f+.45f*R();p.rear=.5f+.45f*R();p.glass=.3f+.6f*R();p.back=.4f+.6f*R();p.since=(.022f+.034f*R())*fell;break;      // old crust, new snow on it
                case 6:p.load=(.11f+.08f*a)*fell;p.creep=.85f+.15f*R();p.glass=.15f*R();p.back=.2f+.6f*R();p.hood=.7f+.3f*R();p.age=.35f+.35f*b;break;                                   // the roof's slab hangs over the screen
                case 7:p.load=(.12f+.09f*a)*fell;p.drift=.55f+.3f*R();p.roof=.42f+.2f*R();p.hood=.38f+.22f*R();p.rear=.45f+.2f*R();p.glass=.5f+.2f*R();p.back=.5f+.2f*R();break;          // only the lee side
                case 8:p.load=(.11f+.10f*a)*fell;p.glass=0;p.back=R()<.6f?0f:.6f;p.hole=0;p.since=R()<.6f?0f:.003f+.008f*R();break;                                                      // both sides swept, a crest left in the middle
                case 9:p.load=(.10f+.07f*a)*fell;p.age=.15f+.3f*b;break;                                                                                                              // snowballs were made from it
                case 10:p.load=(.07f+.07f*a)*fell;p.tree=.55f+.45f*R();p.creep=.3f*c;break;                                                                                          // under a tree
                case 11:p.load=(.05f+.05f*a)*fell;p.age=.85f+.15f*b;p.dirt=.45f+.45f*c;p.roof=.25f+.35f*R();p.hood=.15f+.35f*R();p.rear=.3f+.35f*R();p.glass=.25f*R();p.back=.1f+.3f*R();break;    // eaten by the sun
                case 13:p.load=(.07f+.07f*a)*fell;p.wind=sun+3.14159f+(R()-.5f)*.5f;p.drift=.10f;p.age=.60f+.35f*b;p.dirt=.20f+.35f*c;p.roof=.42f+.2f*R();p.hood=.36f+.24f*R();p.rear=.42f+.2f*R();p.glass=.35f+.3f*R();p.back=.35f+.3f*R();break;   // the sun took its half
                case 14:p.load=(.10f+.09f*a)*fell;p.creep=1f;p.age=.35f+.35f*b;p.hood=.75f+.25f*R();p.back=.2f+.5f*R();p.glass=.3f*R();break;                                          // the roof's sheet has come down
                case 12:p.load=(.045f+.05f*a)*fell;p.age=.70f+.30f*b;p.glass=.7f;p.back=.7f;break;                                                                                     // a crust that broke into plates
            }
            p.aside=.25f+.75f*p.drift;
            if(k!=10&&k!=2&&k!=8&&R()<.10f){p.tree=.25f+.45f*R();p.tale+=", tree";}
            p.side=Lim(.14f+.62f*R()*R()+.35f*p.drift*R());p.ice=.30f+.62f*R();p.slush=.55f+.35f*R();
        }else{
            float d=R();d*=d;p.hours=.05f+6f*d;float worn=Lim(p.hours*.45f);
            p.tale="driven "+p.hours.ToString("0.0")+" h";
            float carried=R();p.load=Math.Min(.20f,snow*(.12f+.62f*carried*carried)*(1f-.35f*worn));p.age=Lim(.18f+.35f*worn+.25f*R());p.dirt=Lim(.10f+.65f*worn*(.6f+.6f*R()));
            p.heat=Lim(.35f+.7f*worn);p.warm=Lim(.25f+.8f*worn);p.push=.30f+.62f*worn;
            p.roof=Lim(1f-(.05f+.75f*worn)*(.35f+.65f*R()));p.hood=Lim(.85f-1.05f*worn-.55f*R());p.rear=Lim(1f-.35f*worn*R());p.glass=.05f+.45f*R()*(1f-worn);p.back=Lim(.15f+.85f*R()-.3f*worn);p.wipe=1f;
            float u=R();if(u<.16f){p.kind=8;p.hole=0;p.tale+=", "+Name[8];}else if(u<.32f){p.kind=2;p.hole=0;p.tale+=", "+Name[2];}else if(u<.40f){p.kind=12;p.tale+=", "+Name[12];}
            else if(u<.50f){p.brush=1f;p.roof*=.4f;p.tale+=", swept clean";}
            if(R()<.10f)p.creep=.55f+.25f*R();
            p.side=.05f+.35f*R()*R();p.ice=.18f+.30f*R();p.slush=.80f+.15f*R();
        }
        // How dirty the road has made it (Grime.h). One that has stood under deep snow was put there clean or dirty long ago.
        {float g=R(),r2=R();p.grime=type==3?0f:Lim(parked?p.kind==3?.50f+.5f*g:.12f+.82f*g*(.55f+.45f*r2):.48f+.50f*g+.02f*p.hours);}
        {float g=R(),r2=R();p.bank=!parked||p.kind==3||type==3||g<.18f?0f:Lim((.2f+.8f*r2)*snow*9f);}
        if(snow<.03f){p.grime*=.4f;p.since=Math.Max(p.since,parked?snow*(.6f+.6f*R()):snow*.35f*R());p.load=0;p.roof=p.hood=p.rear=p.glass=p.back=0;p.brush=p.hole=p.creep=0;p.kind=0;}      // all of it is new: it grows from specks
        return p;
    }
#if LAB
    static void Main(string[] a){
        // pasts.exe SNOW GALE FIRST COUNT p|t : one line per car for coatff scripts
        var c=System.Globalization.CultureInfo.InvariantCulture;float snow=float.Parse(a[0],c),gale=float.Parse(a[1],c);int from=int.Parse(a[2]),n=int.Parse(a[3]);
        int near=0;var last=new System.Collections.Generic.List<int>();
        for(int k=0;k<n;k++){near=0;foreach(int q in last)near|=1<<q;bool parked=a[4]=="p"||a[4]=="m"&&k%4!=3;var p=Of(1000+from+k*37,from*7+k,parked,snow,1.1f+(float)Math.Sin(k*2.1)*.3f,gale,near,a.Length>6?a[6][k%a[6].Length]-48:0,from*131+k/5);if(p.kind>0){last.Add(p.kind);if(last.Count>(a.Length>5?13:5))last.RemoveAt(0);}
            Console.WriteLine(string.Format(c,"{0:0.###} {1:0.###} {2:0.###} {3:0.###} {4:0.###} {5:0.###} {6} {7:0.###}|{8} {9:0.###} {10:0.###} {11:0.###} {12:0.###} {13:0.###} {14:0.###} {15:0.###} {16:0.###} {17:0.###} {18:0.####}|{19:0.###} {20:0.###}|{21:0.###}|{22}|{23:0.##}",
                p.load/.13f,p.roof,p.hood,p.rear,p.glass,p.back,p.wipe,p.ice,p.seed,p.age,p.kind+Math.Min(.99f,p.dirt),p.wind,p.drift,p.brush,p.tree,p.creep,p.hole,p.heat,p.since,p.aside*Math.Cos(p.wind),p.aside*Math.Sin(p.wind)-p.push,p.side,p.tale,p.grime));}
    }
#endif
}
