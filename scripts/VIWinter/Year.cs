// The year of New York, laid over the calendar of the game. Winter is December to February. Only its snow is more than New York really gets: it
// starts as a dusting and grows through the whole winter to about twice the depth set in the options, then it melts in March.
// VIWinter.ini [Winter] Season: 0 winter all year, 1 the living year, 2 spring, 3 summer, 4 autumn. SeasonDays: days of the game a season takes; 91 = the
// real calendar. The same sums are in LivingWater (weather) and in Year.h (what a start takes in).
using System;
using System.Globalization;
using System.IO;
using GTA;
using GTA.Native;

public partial class VIWinter {
    const string yearFile=@"VIWinter\year.txt";
    int yearMode=-1,yearDays=7,yearAt,yearWritten=-1;
    float yearMonth=-1;                        // 0..12, 0 = the first of January
    float snowShare=1;                         // of the depth in the options
    bool yearSnow=true;
    static readonly int[] before={0,31,59,90,120,151,181,212,243,273,304,334};
    static float Soft(float x){x=Math.Max(0,Math.Min(1,x));return x*x*(3-2*x);}
    /// <summary>month 0..12 and how deep the snow lies, as a share of the setting. 0 = no snow.</summary>
    internal static void YearOf(int mode,int days,int day,int month,out float m,out float share){
        int n=before[Math.Max(1,Math.Min(12,month))-1]+Math.Max(1,Math.Min(31,day))-1;
        if(mode==2){m=3.6f;share=0;return;}
        if(mode==3){m=6.5f;share=0;return;}
        if(mode==4){m=9.7f;share=0;return;}
        if(mode!=1){                            // winter for ever: it snows in for three weeks, then a few milder days let it settle
            m=.7f;int k=n%28;share=k<22?1+Soft(k/21f):2-Soft((k-21)/7f);return;
        }
        m=days>=91?n/365f*12:(11+12f*(n%(4*days))/(4f*days))%12;
        float w=(m+1)%12;                       // months since the first of December
        if(w<3)share=.30f+1.70f*Soft(w/3+.08f);
        else if(w<3.4f)share=2*(1-Soft((w-3)/.4f));
        else share=w>11.8f?.3f*Soft((w-11.8f)/.2f):0;
        if(share<.04f)share=0;
    }
    // True when something changed that the options have to be read again for.
    bool Year(){
        int mode=(int)Slider("Season",0,0,4),days=(int)Slider("SeasonDays",7,1,91);
        int now=Environment.TickCount;
        if(mode==yearMode&&days==yearDays&&yearMonth>=0&&unchecked(now-yearAt)<0)return false;
        yearAt=unchecked(now+3000);
        int day=0,month=0;
        try{
            var d=new Pointer(typeof(int));var k=new Pointer(typeof(int));
            Function.Call("GET_CURRENT_DATE",d,k);day=(int)d;month=(int)k;
        }catch(Exception){}
        if(month<1||month>12||day<1)return false;       // no game yet
        float m,share;YearOf(mode,days,day,month,out m,out share);
        bool snow=share>0,turned=snow!=yearSnow||mode!=yearMode;
        float was=snowShare;
        yearMode=mode;yearDays=days;yearMonth=m;yearSnow=snow;snowShare=snow?share:1;
        if(Math.Abs(was-snowShare)>.004f&&winter&&!turned)YearDepth(was);
        int mark=(int)(m*100)+(snow?10000:0);
        if(mark!=yearWritten){
            yearWritten=mark;
            try{File.WriteAllText(yearFile,string.Format(CultureInfo.InvariantCulture,"snow={0}\r\nmonth={1:0.00}\r\nmode={2}\r\n",snow?1:0,m,mode));}catch(Exception){}
        }
        return turned;
    }
    // The snow on the ground goes with the season, centimetre by centimetre; what has fallen or blown away meanwhile stays as it is.
    void YearDepth(float was){
        float before_=startDepth;Depths();
        activeDepth=Math.Max(0,Math.Min(.40f,activeDepth+startDepth-before_));
    }
    void Depths(){
        startDepth=Math.Min(.34f,Slider("DepthCm",13,0,30)*.01f*snowShare);
        maxDepth=Math.Min(.40f,Math.Max(startDepth*1.25f,Slider("MaxDepthCm",26,0,40)*.01f*Math.Min(1,snowShare)));
    }
}
