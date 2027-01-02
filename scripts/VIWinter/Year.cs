// The year of New York, laid over the calendar of the game. Winter is December to February. Only its snow is more than New York really gets: it
// starts as a dusting and grows through the whole winter to about twice the depth set in the options, then it melts in March.
// VIWinter.ini [Winter] Season: 0 winter all year, 1 the living year, 2 spring, 3 summer, 4 autumn. SeasonDays: days of the game a season takes; 91 = the
// real calendar. The living year begins with winter on the first day it is seen (day0 in year.txt), whatever the date of the save is.
// Trees and streets are chosen when the game starts (Year.h reads snow= there). So a season that begins or ends in the middle of a session waits for the
// next start: never snowy trees over a summer street. LivingWater reads shown= for its weather.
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
    int yearZero=-1;                            // day of the year the living year began, -1 = not known yet
    int yearStart=-1;                          // 1 = this session has the trees and streets of winter, 0 = without snow
    static readonly int[] before={0,31,59,90,120,151,181,212,243,273,304,334};
    static float Soft(float x){x=Math.Max(0,Math.Min(1,x));return x*x*(3-2*x);}
    /// <summary>month 0..12 and how deep the snow lies, as a share of the setting. 0 = no snow.</summary>
    internal static void YearOf(int mode,int days,int day,int month,int zero,out float m,out float share){
        int n=before[Math.Max(1,Math.Min(12,month))-1]+Math.Max(1,Math.Min(31,day))-1;
        if(mode==2){m=3.6f;share=0;return;}
        if(mode==3){m=6.5f;share=0;return;}
        if(mode==4){m=9.7f;share=0;return;}
        if(mode!=1){                            // winter for ever: it snows in for three weeks, then a few milder days let it settle
            m=.7f;int k=n%28;share=k<22?1+Soft(k/21f):2-Soft((k-21)/7f);return;
        }
        m=days>=91?n/365f*12:(11+12f*((((n-Math.Max(0,zero))%(4*days))+4*days)%(4*days))/(4f*days))%12;
        float w=(m+1)%12;                       // months since the first of December
        if(w<3)share=.60f+1.40f*Soft(w/3+.08f);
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
        YearFile(mode);
        if(mode==1&&days<91&&yearZero<0)yearZero=before[month-1]+Math.Min(31,day)-1;
        float m,share;YearOf(mode,days,day,month,days<91?yearZero:0,out m,out share);
        bool next=share>0;                      // what the next start takes in
        if(mode==1&&yearStart==1&&!next){m=2.9f;share=.60f;}
        if(mode==1&&yearStart==0&&next){m=10.9f;share=0;}
        bool snow=share>0,turned=snow!=yearSnow||mode!=yearMode;
        float was=snowShare;
        yearMode=mode;yearDays=days;yearMonth=m;yearSnow=snow;snowShare=snow?share:1;
        if(Math.Abs(was-snowShare)>.004f&&winter&&!turned)YearDepth(was);
        int mark=(int)(m*100)+(next?10000:0)+mode*100000;
        if(mark!=yearWritten){
            yearWritten=mark;
            try{File.WriteAllText(yearFile,string.Format(CultureInfo.InvariantCulture,"snow={0}\r\nshown={1:0.00}\r\nmode={2}\r\nday0={3}\r\n",next?1:0,m,mode,yearZero));}catch(Exception){}
        }
        return turned;
    }
    // Once a session: what the file said before we wrote to it. The scripts can be loaded again while the game runs, so the process keeps the answer.
    void YearFile(int mode){
        if(yearStart>=0)return;
        int snow=1,zero=-1;
        try{
            foreach(string l in File.Exists(yearFile)?File.ReadAllLines(yearFile):new string[0]){
                string[] p=l.Split('=');int v;
                if(p.Length!=2||!int.TryParse(p[1].Trim(),out v))continue;
                if(p[0]=="snow")snow=v;else if(p[0]=="day0")zero=v;
            }
        }catch(Exception){}
        string kept=Environment.GetEnvironmentVariable("IV6_YEAR_START");
        if(kept!="0"&&kept!="1"){kept=mode==0||(mode==1&&snow!=0)?"1":"0";Environment.SetEnvironmentVariable("IV6_YEAR_START",kept);}
        yearStart=kept=="1"?1:0;yearZero=zero>=0&&zero<366?zero:-1;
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
