using System;
using System.Collections.Generic;
using GTA;
using GTA.Native;

// GTA IV CE. All components, props and animation clips used here belong to the
// installed game. There are no replacements of ped models or shared tables.
public partial class VIWinter : GTA.Script {
    struct Layers {
        public readonly int coat, hat, scarf, lower;
        public Layers(int c,int h,int s,int l){ coat=c; hat=h; scarf=s; lower=l; }
    }
    // Keyed by model instead of pedestrian class. IDs differ between models.
    static readonly Dictionary<uint,Layers> winterFits=new Dictionary<uint,Layers> {
        { 0xeb320486u, new Layers( 1,-1,-1,-1) }, // f_o_pharbron_01
        { 0x0a047a8fu, new Layers( 1,-1,-1,-1) }, // f_y_pharlem_01
        { 0x110c2243u, new Layers( 1,-1,-1, 1) }, // f_y_street_05
        { 0x4cef5cf5u, new Layers( 1,-1,-1,-1) }, // f_y_street_30
        { 0x894a8cb2u, new Layers( 1,-1,-1,-1) }, // m_m_gaymid
        { 0xd36d1b5du, new Layers( 1,-1,-1,-1) }, // m_y_gayyoung
        { 0x8e96352cu, new Layers( 0,-1,-1, 0) }, // m_y_gymguy_01
        { 0x1d55921cu, new Layers( 0,-1,-1,-1) }, // m_y_glat_lo_01
        { 0x8d32f1d9u, new Layers( 1,-1,-1, 0) }, // m_y_glat_lo_02
        { 0xa691bed3u, new Layers( 1,-1,-1,-1) }, // m_y_gjam_lo_01
        { 0xcb77889eu, new Layers( 1,-1,-1,-1) }, // m_y_gjam_lo_02
        { 0x10b7b44bu, new Layers( 1,-1,-1,-1) }, // m_y_giri_lo_01
        { 0xf62b4836u, new Layers( 0,-1,-1,-1) }, // m_y_gtri_lo_02
        { 0x093e163cu, new Layers(-1,-1, 1, 1) }, // f_m_business_01
        { 0x1780b2c1u, new Layers(-1,-1, 1, 1) }, // f_m_business_02
        { 0x51fff4a5u, new Layers( 1,-1,-1,-1) }, // f_m_chinatown
        { 0x2864b0dcu, new Layers( 0, 0,-1, 0) }, // f_m_peasteuro_01
        { 0xb92ce9ddu, new Layers( 0,-1,-1, 0) }, // f_m_pharbron_01
        { 0xaf1ef9d8u, new Layers( 1,-1,-1, 1) }, // f_m_pjersey_02
        { 0x3067da63u, new Layers( 0, 0,-1, 0) }, // f_m_platin_01
        { 0xf84bea2cu, new Layers( 0,-1,-1, 1) }, // f_m_platin_02
        { 0x32cef1d1u, new Layers(-1,-1, 0,-1) }, // f_m_pmanhat_01
        { 0x81ba39a8u, new Layers( 1,-1,-1,-1) }, // f_m_porient_01
        { 0x605df31fu, new Layers( 0, 0, 0, 1) }, // f_m_prich_01
        { 0xf3d9c032u, new Layers( 1, 1,-1,-1) }, // f_o_peasteuro_01
        { 0x0b50ef20u, new Layers( 0,-1,-1,-1) }, // f_o_peasteuro_02
        { 0xf92630a4u, new Layers( 1,-1,-1, 1) }, // f_o_pjersey_01
        { 0x9ad4be64u, new Layers( 0, 0,-1, 1) }, // f_o_porient_01
        { 0x0600a909u, new Layers(-1, 0,-1,-1) }, // f_o_rich_01
        { 0xaecac8c7u, new Layers( 0,-1,-1,-1) }, // f_y_pbronx_01
        { 0x9568444cu, new Layers( 0, 0, 0,-1) }, // f_y_pcool_01
        { 0xa52ae3d1u, new Layers( 0,-1,-1, 1) }, // f_y_pcool_02
        { 0xc760585bu, new Layers( 0,-1,-1, 0) }, // f_y_peasteuro_01
        { 0x8d2ac355u, new Layers( 1,-1,-1,-1) }, // f_y_pharbron_01
        { 0x0006bc78u, new Layers( 0,-1,-1,-1) }, // f_y_pjersey_02
        { 0xee8d8d80u, new Layers( 1,-1,-1, 1) }, // f_y_platin_02
        { 0x67f08048u, new Layers( 1,-1,-1,-1) }, // f_y_platin_03
        { 0x6392d986u, new Layers( 1,-1,-1, 0) }, // f_y_pmanhat_01
        { 0x50b8b3d2u, new Layers( 1, 0,-1, 0) }, // f_y_pmanhat_02
        { 0x3efe105du, new Layers( 0, 0,-1, 1) }, // f_y_pmanhat_03
        { 0xb8da98d7u, new Layers( 0, 0,-1,-1) }, // f_y_porient_01
        { 0x2a8a0ff0u, new Layers( 1,-1,-1,-1) }, // f_y_pqueens_01
        { 0x95e177f9u, new Layers( 1,-1, 0, 0) }, // f_y_prich_01
        { 0xc73eced1u, new Layers( 0,-1,-1, 1) }, // f_y_pvillbo_02
        { 0x9a8cfcfdu, new Layers( 0, 0,-1, 1) }, // f_y_shopper_05
        { 0xca5194cbu, new Layers( 1,-1,-1, 1) }, // f_y_street_02
        { 0x57d62fd6u, new Layers( 1,-1,-1,-1) }, // f_y_street_09
        { 0x91afe421u, new Layers( 1,-1,-1,-1) }, // f_y_street_12
        { 0x6f96222eu, new Layers( 0,-1,-1,-1) }, // f_y_street_34
        { 0x6892a334u, new Layers( 1,-1,-1,-1) }, // f_y_tourist_01
        { 0x2d6795bau, new Layers( 0,-1,-1,-1) }, // f_y_villbo_01
        { 0xda0e92d1u, new Layers( 0,-1,-1,-1) }, // m_m_business_02
        { 0x976c0d95u, new Layers( 0,-1,-1,-1) }, // m_m_business_03
        { 0x2d243defu, new Layers( 1,-1,-1,-1) }, // m_m_chinatown_01
        { 0x9313c198u, new Layers( 0,-1,-1,-1) }, // m_m_crackhead
        { 0xbf963ce7u, new Layers( 1, 1,-1,-1) }, // m_m_genbum_01
        { 0x918dd1cfu, new Layers( 0,-1,-1,-1) }, // m_m_lawyer_01
        { 0x89bc811fu, new Layers( 1, 0,-1,-1) }, // m_m_midtown_01
        { 0x3f688d84u, new Layers( 0,-1,-1,-1) }, // m_m_pbusiness_01
        { 0x0c717bceu, new Layers( 0, 0,-1,-1) }, // m_m_peasteuro_01
        { 0xc3306a8cu, new Layers( 0, 1,-1,-1) }, // m_m_pharbron_01
        { 0x301d7295u, new Layers( 1, 0,-1,-1) }, // m_m_pindus_01
        { 0x6a3b66ccu, new Layers( 1,-1,-1,-1) }, // m_m_pindus_02
        { 0xac686ec9u, new Layers( 1, 0,-1,-1) }, // m_m_pitalian_01
        { 0x9ef053d9u, new Layers( 1,-1,-1,-1) }, // m_m_pitalian_02
        { 0x450e5dbfu, new Layers( 1, 1,-1,-1) }, // m_m_platin_01
        { 0x75633e74u, new Layers( 1,-1,-1,-1) }, // m_m_platin_02
        { 0x60ad1508u, new Layers( 1,-1,-1,-1) }, // m_m_platin_03
        { 0xd8cf835du, new Layers( 0,-1,-1,-1) }, // m_m_pmanhat_01
        { 0xb217b5e2u, new Layers( 1, 0,-1,-1) }, // m_m_pmanhat_02
        { 0x2bc50fd3u, new Layers( 0,-1,-1,-1) }, // m_m_porient_01
        { 0xef0cf791u, new Layers(-1, 1,-1,-1) }, // m_m_postal_01
        { 0x6f2ae4dbu, new Layers( 1,-1,-1,-1) }, // m_m_prich_01
        { 0x907af88du, new Layers( 1,-1,-1,-1) }, // m_m_securityman
        { 0x0085dceeu, new Layers( 1, 0,-1,-1) }, // m_m_taxidriver
        { 0x46b50eaau, new Layers(-1, 1,-1,-1) }, // m_m_telephone
        { 0xf7835a1au, new Layers(-1, 1,-1,-1) }, // m_m_trampblack
        { 0xfd3979fdu, new Layers( 1,-1,-1,-1) }, // m_m_trucker_01
        { 0xe6372469u, new Layers( 1, 0,-1,-1) }, // m_o_easteuro_01
        { 0x793f36b1u, new Layers( 1, 1,-1,-1) }, // m_o_peasteuro_02
        { 0x4e76bdf6u, new Layers( 1, 0,-1,-1) }, // m_o_pharbron_01
        { 0x3a78ba45u, new Layers( 1,-1,-1,-1) }, // m_o_pjersey_01
        { 0xb29788abu, new Layers( 1, 0,-1,-1) }, // m_o_street_01
        { 0xa8b24166u, new Layers( 1,-1,-1,-1) }, // m_y_airworker
        { 0x7c54115fu, new Layers(-1, 0,-1,-1) }, // m_y_boho_01
        { 0x0d2ff2bfu, new Layers( 1,-1,-1,-1) }, // m_y_bohoguy_01
        { 0x95dcb0f5u, new Layers( 1,-1,-1,-1) }, // m_y_bouncer_01
        { 0x031ee9e3u, new Layers( 0,-1,-1,-1) }, // m_y_bronx_01
        { 0x2dcd7f4cu, new Layers( 1,-1,-1,-1) }, // m_y_chinvend_01
        { 0xdf0c7d56u, new Layers( 1, 1,-1,-1) }, // m_y_chopshop_02
        { 0x2851c93cu, new Layers( 1,-1,-1,-1) }, // m_y_clubfit
        { 0xd4f6da2au, new Layers( 1,-1,-1,-1) }, // m_y_construct_01
        { 0xc371b720u, new Layers( 0,-1,-1,-1) }, // m_y_construct_02
        { 0xd56ddb14u, new Layers( 1,-1,-1,-1) }, // m_y_construct_03
        { 0xae46285du, new Layers(-1, 1,-1,-1) }, // m_y_courier
        { 0xb380c536u, new Layers( 0,-1,-1,-1) }, // m_y_dealer
        { 0xbe9a3cd6u, new Layers( 1,-1,-1,-1) }, // m_y_dodgy_01
        { 0x962996e4u, new Layers( 1,-1,-1,-1) }, // m_y_dork_02
        { 0x47f77fc9u, new Layers( 1,-1,-1,-1) }, // m_y_downtown_01
        { 0x5971a2b9u, new Layers( 0,-1,-1,-1) }, // m_y_downtown_02
        { 0x236bb6b2u, new Layers( 0, 0,-1,-1) }, // m_y_downtown_03
        { 0x565a4099u, new Layers( 1,-1,-1, 1) }, // m_y_drug_01
        { 0xd7a357edu, new Layers( 0,-1,-1,-1) }, // m_y_genstreet_11
        { 0x3af39d6cu, new Layers( 0, 1,-1,-1) }, // m_y_genstreet_20
        { 0x4658b34eu, new Layers( 0,-1,-1,-1) }, // m_y_genstreet_34
        { 0xab537ad4u, new Layers( 0, 0,-1,-1) }, // m_y_hardman_01
        { 0xb71b0f29u, new Layers( 0,-1,-1, 1) }, // m_y_harlem_01
        { 0x97ebd0cbu, new Layers(-1, 0,-1,-1) }, // m_y_harlem_02
        { 0x7d701bd4u, new Layers( 0, 0,-1,-1) }, // m_y_harlem_04
        { 0x90442a67u, new Layers( 1,-1,-1,-1) }, // m_y_hasid_01
        { 0xc1181556u, new Layers( 0, 0,-1,-1) }, // m_y_leastside_01
        { 0xeaba11b9u, new Layers( 1, 0,-1,-1) }, // m_y_mechanic_02
        { 0x22522444u, new Layers( 1,-1,-1, 0) }, // m_y_pbronx_01
        { 0xf45e1b4eu, new Layers( 1, 1,-1,-1) }, // m_y_pcool_02
        { 0x298f268au, new Layers( 1,-1,-1,-1) }, // m_y_peasteuro_01
        { 0x27f5967bu, new Layers( 1,-1,-1,-1) }, // m_y_pharbron_01
        { 0x01961e02u, new Layers( 0,-1,-1,-1) }, // m_y_pharlem_01
        { 0x1ddebbcfu, new Layers( 1, 1,-1, 0) }, // m_y_pindus_01
        { 0x0b1f9651u, new Layers( 0, 1,-1,-1) }, // m_y_pindus_02
        { 0xf958f2c4u, new Layers( 1,-1,-1,-1) }, // m_y_pindus_03
        { 0x5bf734c6u, new Layers( 1,-1,-1,-1) }, // m_y_pjersey_01
        { 0x944d1a30u, new Layers( 1, 2,-1,-1) }, // m_y_platin_01
        { 0xc30777a4u, new Layers( 1, 5,-1,-1) }, // m_y_platin_02
        { 0xb0f0d377u, new Layers( 1,-1,-1,-1) }, // m_y_platin_03
        { 0x243bd606u, new Layers( 1, 0,-1,-1) }, // m_y_pmanhat_01
        { 0x7554785au, new Layers( 0,-1,-1,-1) }, // m_y_pmanhat_02
        { 0xeb7ce59fu, new Layers( 0,-1,-1,-1) }, // m_y_porient_01
        { 0x21673b90u, new Layers( 0,-1,-1,-1) }, // m_y_pqueens_01
        { 0x509627d1u, new Layers( 1,-1,-1,-1) }, // m_y_prich_01
        { 0x0d55caacu, new Layers( 1, 1,-1,-1) }, // m_y_pvillbo_01
        { 0xb5559aadu, new Layers( 1,-1,-1,-1) }, // m_y_pvillbo_02
        { 0xa2e575d9u, new Layers( 0, 1,-1,-1) }, // m_y_pvillbo_03
        { 0x48e8ee31u, new Layers(-1, 1,-1,-1) }, // m_y_queensbridge
        { 0xa7aba2bau, new Layers( 1, 1,-1,-1) }, // m_y_runner
        { 0xb73d062fu, new Layers( 0,-1,-1,-1) }, // m_y_shady_02
        { 0x68a019eeu, new Layers( 1, 1,-1,-1) }, // m_y_skatebike_01
        { 0x03b99de1u, new Layers( 0,-1,-1,-1) }, // m_y_street_01
        { 0x1f3854deu, new Layers( 0,-1,-1,-1) }, // m_y_street_03
        { 0x3082f773u, new Layers( 1,-1,-1,-1) }, // m_y_street_04
        { 0xa37b1794u, new Layers( 1,-1,-1, 1) }, // m_y_streetblk_02
        { 0xd939030fu, new Layers( 1,-1,-1,-1) }, // m_y_streetblk_03
        { 0xd3e34abau, new Layers( 1, 0,-1,-1) }, // m_y_streetpunk_02
        { 0x8d1cbd36u, new Layers( 1, 1,-1,-1) }, // m_y_streetpunk_04
        { 0x51e946d0u, new Layers( 1,-1,-1,-1) }, // m_y_streetpunk_05
        { 0xbc0dde62u, new Layers( 1,-1,-1,-1) }, // m_y_tough_05
        { 0x303963d0u, new Layers( 1,-1,-1, 1) }, // m_y_tourist_02
    };
    // These own nothing but bare legs or bare shoulders: the streets go without
    // them while it is winter, and get them back when it is not.
    static readonly uint[] summerOnly={0x844ea438u/*f_m_pjersey_01*/,0x0600a909u/*f_o_rich_01*/,0x1b0dcc86u/*f_y_business_01*/,0x3120fc7fu/*f_y_cdress_01*/,0x507aac5bu/*f_y_gymgal_01*/,0x4680c12eu/*f_y_socialite*/,0xe96555e2u/*m_m_tennis*/,0xae46285du/*m_y_courier*/};
    struct LayerEdit {
        public int prior, priorTex, current, currentTex;
        public bool changed;
        public void Wear(Ped ped,int slot,int drawable,int seed) {
            if(drawable<0 || drawable>=Function.Call<int>("GET_NUMBER_OF_CHAR_DRAWABLE_VARIATIONS",ped,slot))return;
            prior=Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION",ped,slot);
            if(prior==drawable || prior<0)return;
            priorTex=Function.Call<int>("GET_CHAR_TEXTURE_VARIATION",ped,slot);
            if(priorTex<0)return;
            int n=Function.Call<int>("GET_NUMBER_OF_CHAR_TEXTURE_VARIATIONS",ped,slot,drawable);
            if(n<1 || n>128)return;
            current=drawable;currentTex=seed%n;
            Function.Call("SET_CHAR_COMPONENT_VARIATION",ped,slot,current,currentTex);
            changed=true;
        }
        public void Restore(Ped ped,int slot) {
            if(!changed || Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION",ped,slot)!=current ||
               Function.Call<int>("GET_CHAR_TEXTURE_VARIATION",ped,slot)!=currentTex)return;
            Function.Call("SET_CHAR_COMPONENT_VARIATION",ped,slot,prior,priorTex);
        }
    }
    sealed class Walker {
        public Ped ped;
        public int id;
        public uint model;
        public bool examined,ambient,outside;
        public float exert,exertAt=-1,breathAt,gestureAt,stepAt,roomAt,beat,secondBreath;
        public int wisps;
        public int seen;
        public float range;
    }
    const string coldDict="amb@cold";
    const int maxWalkers=40, maxRetained=192;
    readonly Walker[] nearWalkers=new Walker[maxWalkers];
    readonly Dictionary<int,Walker> walkers=new Dictionary<int,Walker>(maxRetained);
    readonly List<int> expiredWalkers=new List<int>(maxRetained);
    readonly System.Random peopleRng=new System.Random(131119);
    Walker playerAir;
    float pedestrianTime,scanAt,globalIdleAt,dictAt;
    int pedEpoch,numNear,inspectIndex,stepIndex,peopleFaults;
    bool winterClothing,exhale,coldIdles,pedSteps,coldRequested,peopleActive;
    bool PeopleOption(string name) {
        string value=Setting(name,"1");
        return value!="0" && !String.Equals(value,"false",StringComparison.OrdinalIgnoreCase)
          && !String.Equals(value,"off",StringComparison.OrdinalIgnoreCase);
    }
    void PeopleError(Exception e) {
        if(peopleFaults++<3)Log("Winter pedestrians "+e.GetType().Name+" "+e.Message);
    }
    static int WalkerId(Ped ped){return ((GTA.@base.iHandleObject)ped).Handle;}
    static int Headwear(Ped p){
        GTA.Native.Pointer prop=typeof(int);
        Function.Call("GET_CHAR_PROP_INDEX",p,0,prop);
        return (int)prop;
    }
    static bool OnStreet(Ped ped) {
        if(!ped.isAlive || ped.isInVehicle() || ped.isSwimming || ped.isRagdoll)return false;
        GTA.Native.Pointer room=typeof(int);
        Function.Call("GET_INTERIOR_FROM_CHAR",ped,room);
        return (int)room==0;
    }
    static bool OrdinaryWalker(Ped ped) {
        if(ped.isRequiredForMission)return false;
        PedType t=ped.PedType;
        return t==PedType.CivFemale || t==PedType.CivMale || t==PedType.Bum;
    }
    void Outfit(Walker a) {
        Ped p=a.ped;
        if(a.examined || !a.outside || !p.Exists())return;
        a.examined=true;
        a.model=unchecked((uint)p.Model.Hash);
        a.ambient=OrdinaryWalker(p) && !p.isInCombat;
    }
    // Clothes reach further than breath and footprints: a man in shorts is seen
    // from across the square. Everybody is dressed once, far away, and stays so.
    sealed class Dress { public Ped ped; public uint model; public LayerEdit coat,scarf,lower; public int hat=-1; }
    const float dressRange=130f;
    readonly Dictionary<int,Dress> dressed=new Dictionary<int,Dress>(256);
    readonly Queue<Ped> undressed=new Queue<Ped>(64);
    readonly List<int> leftPeds=new List<int>(64);
    float dressAt,suppressAt; bool suppressed; int dressCount,dressLogged;
    static bool Dressable(Ped p) {
        if(p.isRequiredForMission)return false;
        PedType t=p.PedType;
        return t==PedType.CivFemale || t==PedType.CivMale || t==PedType.Bum || t==PedType.Criminal || t==PedType.Dealer ||
          ((int)t>=(int)PedType.ItalianMafia && (int)t<=(int)PedType.Gang_PuertoRican);
    }
    void Wear(Ped p,int id) {
        Dress d=new Dress{ped=p,model=unchecked((uint)p.Model.Hash)};
        dressed[id]=d;
        Layers outfit;
        if(!Dressable(p) || !winterFits.TryGetValue(d.model,out outfit))return;
        // The same person keeps the same colours.
        int seed=(int)(unchecked((uint)id*2654435761u ^ d.model)>>1);
        d.coat.Wear(p,1,outfit.coat,seed);
        d.lower.Wear(p,2,outfit.lower,seed>>4);
        d.scarf.Wear(p,3,outfit.scarf,seed>>8);
        if(outfit.hat>=0 && (seed>>16)%5!=0 && Headwear(p)==-1){
            Function.Call("SET_CHAR_PROP_INDEX",p,0,outfit.hat);
            d.hat=outfit.hat;
        }
        dressCount++;
    }
    void Wardrobe(Ped player) {
        if(pedestrianTime>=suppressAt) {
            // Missions clear this list, so it is said again now and then.
            suppressAt=pedestrianTime+20f;suppressed=true;
            foreach(uint m in summerOnly)Function.Call("SUPPRESS_PED_MODEL",unchecked((int)m));
        }
        if(undressed.Count==0 && pedestrianTime>=dressAt) {
            dressAt=pedestrianTime+0.8f;
            if(dressed.Count>160) {
                leftPeds.Clear();
                foreach(KeyValuePair<int,Dress> kv in dressed)if(!kv.Value.ped.Exists())leftPeds.Add(kv.Key);
                foreach(int id in leftPeds)dressed.Remove(id);
            }
            Ped[] all=World.GetPeds(player.Position,dressRange);
            if(all!=null)foreach(Ped p in all)if(p!=null && !dressed.ContainsKey(WalkerId(p)))undressed.Enqueue(p);
        }
        for(int n=0;n<4 && undressed.Count>0;n++) {
            Ped p=undressed.Dequeue();
            int id=WalkerId(p);
            if(!p.Exists() || id==WalkerId(player) || dressed.ContainsKey(id))continue;
            Wear(p,id);
            if(qa && dressLogged<60) {
                dressLogged++;Dress d=dressed[id];
                Log("dress 0x"+d.model.ToString("x8")+" type "+p.PedType+" at "+(p.Position-player.Position).Length().ToString("0")+" m, coat "+
                    Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION",p,1)+(d.coat.changed?" changed":"")+", lower "+
                    Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION",p,2)+(d.lower.changed?" changed":"")+(p.isRequiredForMission?", mission":""));
            }
        }
    }
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions,System.Security.SecurityCritical]
    void PutBack() {
        foreach(KeyValuePair<int,Dress> kv in dressed) {
            Dress d=kv.Value;Ped p=d.ped;
            try{
                if(d.hat<0 && !d.coat.changed && !d.scarf.changed && !d.lower.changed)continue;
                if(!p.Exists() || WalkerId(p)!=kv.Key || unchecked((uint)p.Model.Hash)!=d.model || p.isRequiredForMission)continue;
                if(d.hat>=0 && Headwear(p)==d.hat)Function.Call("CLEAR_CHAR_PROP",p,0);
                d.scarf.Restore(p,3); d.lower.Restore(p,2); d.coat.Restore(p,1);
            }catch(Exception e){PeopleError(e);}
        }
        dressed.Clear();undressed.Clear();
        if(suppressed) {
            suppressed=false;
            foreach(uint m in summerOnly)try{Function.Call("DONT_SUPPRESS_PED_MODEL",unchecked((int)m));}catch(Exception e){PeopleError(e);}
        }
    }
    Walker NewWalker(Ped p,int id) {
        return new Walker {ped=p,id=id,breathAt=pedestrianTime+(float)peopleRng.NextDouble()*2.5f,
           gestureAt=pedestrianTime+1f+(float)peopleRng.NextDouble()*17f};
    }
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions,System.Security.SecurityCritical]
    void FindWalkers(Ped player) {
        scanAt=pedestrianTime+0.5f;
        ++pedEpoch; numNear=0;
        // Stale handles can never drive component writes. Retain live ownership
        // for pedestrians who have just moved beyond the visible effect radius.
        expiredWalkers.Clear();
        foreach(KeyValuePair<int,Walker> kv in walkers) {
            Walker w=kv.Value;
            if(w.seen>=pedEpoch-2)continue;
            try{
                if(w.ped.Exists() && w.seen>=pedEpoch-20)continue;
            }catch(Exception e){PeopleError(e);}
            expiredWalkers.Add(kv.Key);
        }
        foreach(int id in expiredWalkers)walkers.Remove(id);
        Vector3 centre=player.Position;
        Ped[] nearby=World.GetPeds(centre,38f);
        if(nearby==null)return;
        int owner=WalkerId(player);
        foreach(Ped ped in nearby) {
            if(ped==null)continue;
            try{
                int id=WalkerId(ped);
                if(id==owner || Lost(id) || !ped.Exists() || ped.isInVehicle())continue;
                Vector3 v=ped.Position-centre;
                float r2=v.X*v.X+v.Y*v.Y+v.Z*v.Z;
                if(!(r2<38f*38f) || (numNear==maxWalkers && nearWalkers[numNear-1].range<=r2))continue;
                Walker a;
                if(!walkers.TryGetValue(id,out a)) {
                    if(walkers.Count>=maxRetained)continue;
                    walkers.Add(id,a=NewWalker(ped,id));
                }
                if(a.seen==pedEpoch)continue;
                a.range=r2; a.seen=pedEpoch;
                int j=Math.Min(numNear,maxWalkers-1);
                for(;j>0 && nearWalkers[j-1].range>r2;j--)nearWalkers[j]=nearWalkers[j-1];
                nearWalkers[j]=a;
                if(numNear<maxWalkers)numNear++;
            }catch(Exception e){PeopleError(e);}
        }
    }
    void Exhalation(Walker a) {
        if(!exhale || a.range>625 || pedestrianTime<a.breathAt)return;
        Ped p=a.ped;
        if(!p.Exists() || !OnStreet(p)) {a.wisps=0; a.secondBreath=0; a.breathAt=pedestrianTime+0.65f;return;}
        Vector3 velocity=p.Velocity;
        // Getting out of breath takes some seconds of running, getting it back twenty more.
        float pace=Math.Min(1f,Math.Max(0,velocity.Length()-.9f)/4.4f),since=a.exertAt<0?0:Math.Min(6f,pedestrianTime-a.exertAt);a.exertAt=pedestrianTime;
        a.exert+=(pace-a.exert)*(1-(float)Math.Exp(-since/(pace>a.exert?7f:20f)));
        float effort=a.exert,chilly=.80f+.10f*Clamp01(storm)+.25f*blizzard;
        if(a.wisps==0) {
            a.wisps=(a.range>196 ? 1 : 4)+(int)(2.4f*effort);
            a.beat=(3.45f+0.95f*(float)peopleRng.NextDouble())*(1f-0.68f*effort);
        }
        // Char_Head's local +X goes up and +Y faces forward. Sample both so
        // exhalations stay aligned during head turns, talking and hand warming.
        GTA.Native.Pointer point=typeof(Vector3);
        Function.Call("GET_PED_BONE_POSITION",p,1205,-0.015f,0.137f,0f,point);
        Vector3 mouth=(Vector3)point;
        Vector3 dir=mouth-p.GetBonePosition(Bone.Head);
        float d=dir.Length();
        if(d>0.06f && d<0.23f && (mouth-p.Position).Length()<1.65f) {
            // One breath is a string of soft puffs: the first go furthest, the last hang at the mouth. The wind takes them all.
            float lead=0.42f+effort*0.75f+0.10f*a.wisps;
            Vector3 plume=dir*(lead/d)+velocity*0.80f+new Vector3(.06f*((float)peopleRng.NextDouble()-.5f),.06f*((float)peopleRng.NextDouble()-.5f),0.05f);
            BreathPuff(mouth,plume,0.050f+0.022f*effort,1.05f+0.10f*a.wisps+0.40f*effort,(0.30f+0.12f*effort)*chilly);
        }
        a.breathAt=pedestrianTime+(--a.wisps==0 ? a.beat : 0.115f-.03f*effort);
        if(a.wisps==0 && a.secondBreath>0) {
            if(a.secondBreath>pedestrianTime)a.breathAt=a.secondBreath;
            a.secondBreath=0;
        }
    }
    void Shiver(Walker a) {
        if(!coldIdles || !a.ambient || a.range>22f*22f || pedestrianTime<globalIdleAt ||
            pedestrianTime<a.gestureAt)return;
        Ped p=a.ped;
        a.gestureAt=pedestrianTime+3.25f;
        if(!p.Exists() || WalkerId(p)!=a.id || !OrdinaryWalker(p) || p.isInCombat || p.isRagdoll || p.isInVehicle() ||
           p.isSwimming || p.Velocity.Length()>1.85f || (int)p.Weapons.Current.Type!=0 ||
           Function.Call<bool>("GET_MISSION_FLAG") || Function.Call<bool>("IS_PED_FLEEING",p) ||
           Function.Call<bool>("IS_CHAR_IN_AIR",p) || Function.Call<bool>("IS_CHAR_GETTING_IN_TO_A_CAR",p) ||
           Function.Call<bool>("IS_AMBIENT_SPEECH_PLAYING",p) || !OnStreet(p))return;
        int held=Function.Call<int>("GET_MODEL_PED_IS_HOLDING",p);
        if(held!=0 && held!=-1)return;
        if(!Function.Call<bool>("HAVE_ANIMS_LOADED",coldDict)){
            if(pedestrianTime>=dictAt) {
                Function.Call("REQUEST_ANIMS",coldDict);
                coldRequested=true;dictAt=pedestrianTime+4f;
            }
            a.gestureAt=pedestrianTime+0.6f;return;
        }
        if(Digs(a.id)){a.gestureAt=pedestrianTime+8f;return;}
        bool moving=p.Velocity.Length()>0.38f;
        bool warmHands=peopleRng.Next(2)==0;
        string clip=moving?(warmHands?"walk_blowhands":"walk_rubarms"):
                           (warmHands?"stand_blowhands":"stand_rubarms");
        // One interruptible secondary gesture only. Never clear the ped's tasks.
        Function.Call("TASK_PLAY_ANIM_SECONDARY_UPPER_BODY",p,clip,coldDict,4f,0,0,0,0,warmHands?5000:5333);
        globalIdleAt=pedestrianTime+4.2f;
        a.gestureAt=pedestrianTime+26f+peopleRng.Next(30);
        // In both clips the hands meet the mouth twice, measured on the IV rig.
        if(warmHands){a.wisps=0;a.breathAt=pedestrianTime+0.92f;a.secondBreath=pedestrianTime+3.04f;}
    }
    [System.Runtime.ExceptionServices.HandleProcessCorruptedStateExceptions,System.Security.SecurityCritical]
    void People(Ped player,float dt,bool active) {
        if(!active) {
            if(!peopleActive)return;
            PutBack();HabitsEnd();LifeEnd();PropsGone(true);
            walkers.Clear(); Array.Clear(nearWalkers,0,maxWalkers);
            numNear=0;playerAir=null;peopleActive=false;
            if(coldRequested) {
                coldRequested=false;
                try{Function.Call("REMOVE_ANIMS",coldDict);}catch(Exception e){PeopleError(e);}
            }
            return;
        }
        if(!peopleActive){
            winterClothing=PeopleOption("WinterWardrobe"); coldIdles=PeopleOption("ColdIdles");
            exhale=PeopleOption("ColdBreath"); pedSteps=PeopleOption("PedFootprints");
            peopleActive=true;scanAt=globalIdleAt=dictAt=dressAt=suppressAt=pedestrianTime;
        }
        if(!(winterClothing || coldIdles || exhale || pedSteps) || player==null || dt<=0)return;
        pedestrianTime+=Math.Min(0.15f,dt);
        try{
            if(playerAir==null || playerAir.id!=WalkerId(player))playerAir=NewWalker(player,WalkerId(player));
            Sub(-1);if(!apart)Exhalation(playerAir);Sub(13);
            if(winterClothing)Wardrobe(player);Sub(10);
            if(pedestrianTime>=scanAt)FindWalkers(player);Sub(11);
        }catch(Exception e){PeopleError(e);}
        if(numNear==0)return;
        // Two street/wardrobe checks per tick maximum, even on a crowded block.
        for(int i=0;i<Math.Min(2,numNear);i++) {
            if(inspectIndex>=numNear)inspectIndex=0;
            Walker a=nearWalkers[inspectIndex++];
            try{
                if(pedestrianTime>=a.roomAt) {
                    a.roomAt=pedestrianTime+(a.range>196 ? 2f : 0.65f);
                    a.outside=a.ped.Exists() && OnStreet(a.ped);
                }
                if(!a.outside)continue;
                if(coldIdles)Outfit(a);
                Shiver(a);
            }catch(Exception e){PeopleError(e);}
        }
        Sub(12);int breathBudget=2;
        for(int j=0;exhale && j<numNear && breathBudget>0;j++) {
            Walker a=nearWalkers[j];
            if(a.range>625)break;
            if(a.breathAt>pedestrianTime)continue;
            breathBudget--;
            try{Exhalation(a);}catch(Exception e){a.breathAt=pedestrianTime+1;PeopleError(e);}
        }
        Sub(13);int stepBudget=2,close=Math.Min(8,numNear);
        for(int i=0;pedSteps && i<close && stepBudget>0;i++){
            if(stepIndex>=close)stepIndex=0;
            Walker a=nearWalkers[stepIndex++];
            if(!a.outside || a.range>14f*14f || a.stepAt>pedestrianTime)continue;
            stepBudget--;a.stepAt=pedestrianTime+0.077f;
            try{if(a.ped.Exists() && !a.ped.isInVehicle())Steps(a.ped);}
            catch(Exception e){PeopleError(e);}
        }Sub(14);
    }
}


