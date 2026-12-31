using System;
namespace IV6.Audio {
    // GTA Complete Edition's ScriptHook sometimes returns zero RPM throughout a moving
    // run. In that case estimate the soundtrack's revs from measured speed and pedal.
    // No physics or gearbox state is written to GTA.
    public sealed class DriveSense {
        // Sound-only gearing estimates in engine rpm per m/s. The A80 turbo
        // baseline uses V160 ratios with 3.266 final, 255/40R17 nominal size.
        // Other profiles are listening choices, not claimed build specs.
        static readonly double[] normal={0,1,.622,.443,.340,.269,.215};
        static readonly double[] close={0,1,.684,.511,.399,.313,.249};
        static readonly double[] wide={0,1,.568,.379,.286,.225,.181};
        static readonly double[] supra={0,1,.61667,.44029,.34282,.26130,.20721};
        static double First(string f,string key){
            switch(f){
                case "iv6sup":return key==""?366:375.45;
                case "iv6r33":return 394;
                case "iv6r34":return 413;
                case "iv6r35":return 361;
                case "iv6rx7":return 419;
                case "iv6rx8":return 488;
                case "iv6s14":return 406;
                case "iv6s15":return key==""?410:434;
                case "iv6s2k":return 488;
                case "iv6evo7":return 469;
                case "iv6evo9":return 458;
                case "iv6ej1":return 438;
                case "iv6ecl":return 421;
                case "iv6spy":return 355;
                case "iv6brz":return 447;
                case "iv6z33":return 372;
                case "iv6chal":return 306;
                case "iv6chg":return key=="chgh"?343:285;
                case "iv6fox":return 327;
                case "iv6lp":return 340;
                default:return 399;
            }
        }
        string bank;
        int handle,gear;
        double threshold,load,previous,standstill;
        int last;
        bool native;
        public void Reset(){handle=gear=0;load=previous=threshold=standstill=0;native=false;}
        public RecordedFeed.Reading Observe(RecordedFeed feed,int id,string family,string key,double rpm,double pedal,double speed,int tick){
            if(!(Math.Abs(speed)<300 && pedal>=0 && pedal<=1) || id==0){Reset();return new RecordedFeed.Reading();}
            speed=Math.Abs(speed);
            var info=feed.Sample(id,family,key,.11,pedal,1,speed);
            if(!info.Running){Reset();return info;}
            var ratios=family=="iv6sup"&&key!=""?supra:
                family=="iv6chg"||family=="iv6fox"||family=="iv6chal"?wide:
                family=="iv6s2k"||family=="iv6rx8"||family=="iv6evo9"?close:normal;
            double wheel=speed*First(family,key)/info.Redline;
            uint step=unchecked((uint)(tick-last));
            if(handle!=id || bank!=info.BankId || step>480){
                Reset();bank=info.BankId;handle=id;gear=1;
                while(gear<6 && wheel*ratios[gear]>.985)gear++;
                previous=speed;step=16;
            }
            last=tick;
            if(rpm>=.025 && rpm<=1.25 || rpm>=500 && rpm<=10000){
                native=true;return feed.Sample(id,family,key,rpm,pedal,0,speed);
            }
            // Once valid tach readings have established a working sensor, zero means stopped.
            if(native && speed<.5 && pedal<.01)return new RecordedFeed.Reading();
            double dt=Math.Min(.15,step*.001);
            double slope=(speed-previous)/Math.Max(.005,dt);
            previous=speed;
            load+=(pedal-load)*(1-Math.Exp(-dt*(pedal>load?10:6)));
            threshold-=dt;
            if(threshold<=0){
                if(gear<6 && wheel*ratios[gear]>(.56+.407*load) && slope>-.15 && (load>.08 || slope>.25)){gear++;threshold=.33;}
                else if(gear>1 && wheel*ratios[gear-1]<(.531+.185*load)){gear--;threshold=.38;}
            }
            double norm=wheel*ratios[gear];
            double idle=Math.Min(.125,Math.Max(.101,805.0/info.Redline));
            double tach=Math.Max(idle,norm);
            standstill=Math.Min(1.13,Math.Max(0,standstill+dt*(speed<.45 && pedal>.1?1:-2.3)));
            if(gear==1){
                double slip=Math.Min(1,Math.Max(0,(.48-norm)/.33));
                // Slip brings the engine above idle on launch. Fade clutch speed
                // offset to zero before first gear reaches its power band.
                // Separate a held stationary rev from the delay while the car
                // starts rolling. A normal launch should not blip or dump boost.
                double free=Math.Max(0,Math.Min(1,(standstill-.36)/.74));
                double flare=idle+(.164+.535*free*free*(3-2*free))*load;
                tach=Math.Max(tach,Math.Sqrt(norm*norm+slip*slip*flare*flare*Math.Min(1,load*7)));

            }
            info.Gear=gear;info.Revs=Math.Min(.996,tach);return info;
        }
    }
}
