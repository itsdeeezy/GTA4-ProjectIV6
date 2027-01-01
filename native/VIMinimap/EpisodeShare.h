// Optional IV6 episode sharing. No third-party pack and no game table edits.
// EpisodePrep reads the owner's CE data locally. This pass adds only missing
// definitions, preserving the numbers the original missions and saves use.
namespace IV6Episodes
{
    static volatile LONG queued=-1, mounted=-1;
    static bool enabled = false;
    static const char* const folders[] = {"", "TLAD\\", "TBoGT\\"};
    static bool Has(const std::string& root,const std::string& rel) {
        WIN32_FILE_ATTRIBUTE_DATA fd = {};
        return GetFileAttributesExA((root + rel).c_str(),GetFileExInfoStandard,&fd)
            && !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (fd.nFileSizeLow || fd.nFileSizeHigh);
    }
    using ImageAdd=void(__cdecl*)(const char*,char,int);
    static ImageAdd addImg=nullptr;
    static bool registered[3]={};
    static void __cdecl CheckImage(const char* name,char a,int b) {
        const int ep=GameEp();
        if (ep>=0 && ep<=2 && queued==ep && !registered[ep] && name &&
            (!_strnicmp(name,"update:/",8) || !_strnicmp(name,"platformimg:/",13))) {
            // In the expansions, update archives can precede the first IDE.
            // In that case catch the base platform list after definitions.
            registered[ep]=true;
            for(int i=1;i<=2;i++)if(ep!=i) {
                addImg(i==1?"e1:/pc/models/cdimages/vehicles.img":"e2:/pc/models/cdimages/vehicles.img",1,-1);
                addImg(i==1?"e1:/pc/models/cdimages/weapons_e1.img":"e2:/pc/models/cdimages/weapons_e2.img",1,-1);
                addImg(i==1?"e1:/pc/anim/anim.img":"e2:/pc/anim/anim.img",1,-1);
                if(i==2)addImg("e2:/pc/data/maps/props/e2_xref.img",1,-1);
                Log("IV6 episodes: campaign %d registered local archives from %d",ep,i);
            }
            InterlockedExchange(&mounted,ep);
        }
        if(Frost::Dry::on) Frost::Dry::taken(name,a,b);
        else addImg(name,a,b);
    }
    // One archive hook handles both options. A game with no episode catalog
    // continues through the normal winter switch.
    static void Start() {
        if(!enabled){if(Frost::Dry::on)Frost::Dry::archives();return;}
        BYTE want[15]={0x83,0xEC,0x08,0xA1,0,0,0,0,0x53,0x56,0xC6,0x44,0x24,0x0C,0x01};
        const DWORD held=DWORD(uintptr_t(VA(0x17AD180)));memcpy(want+4,&held,4);
        if(Site::hook(0xA95AA0,want,sizeof want,(void*)&CheckImage,(void**)&addImg,"episode archives","cross-campaign content unavailable")) {
            Frost::Dry::add=addImg;
        } else {
            enabled=false;
            addImg=nullptr;
            if(Frost::Dry::on)Frost::Dry::archives();
        }
    }
    static std::string Folder(int ep) {return "common\\data\\iv6episodes\\e" + std::to_string(ep) + "\\";}
    // CE 1.2.0.59. The game constructs 160 standard handling records by
    // default. IV6 Fix's ExtendedLimits adjusts both storage and this count.
    // Read the live constructor bound after the plugins have initialized.
    // A cfg file may be ignored or superseded, so never use it as proof.
    static int HandlingCapacity() {
        __try {
            auto b=(const unsigned char*)VA(0xE6B2D7);
            if (b[0]!=0xBF || b[5]!=0x8D || b[6]!=0x64 || b[7]!=0x24 ||
                b[9]!=0x8B || b[10]!=0xCE || b[11]!=0xE8 || b[16]!=0x81 || b[17]!=0xC6) return 0;
            unsigned bound=0; memcpy(&bound,b+1,4);
            return (bound==159 || bound==319 || bound==639) ? int(bound+1) : 0;
        } __except(EXCEPTION_EXECUTE_HANDLER) {return 0;}
    }
    static int HandlingRows(const std::string& file) {
        FILE* f=nullptr;
        if(fopen_s(&f,file.c_str(),"r") || !f)return -1;
        int n=0; char line[2048];
        while(fgets(line,sizeof line,f)){
            const char* p=line+strspn(line," \t\r\n");
            if (!*p || strchr(";/#!$%^&",*p))continue;
            if(!strchr(p,' ') && !strchr(p,'\t')){n=-1;break;}
            ++n;
        }
        if(ferror(f))n=-1;
        fclose(f);
        return n;
    }
    // Older IV6Fix builds can have room for handling but no additional
    // animation slots. Confirm the actual allocation before any data lines.
    static int AnimCapacity() {
        HMODULE dll=GetModuleHandleA("IV6Fix.asi");
        if (!dll) return 0;
        using Capacity=int(__cdecl*)();
        Capacity capacity=(Capacity)GetProcAddress(dll,"IV6Fix_EpisodeAnimCapacity");
        return capacity ? capacity() : 0;
    }
    static bool Fits(const std::string& root,int ep) {
        int animations=AnimCapacity();
        Log("IV6 episodes: expanded Anim Manager capacity %d",animations);
        if(animations<3000) {
            Log("IV6 episodes: expected at least 3000 animation slots, sharing skipped");
            return false;
        }
        const int base=HandlingRows(root+"common\\data\\handling.dat");
        const int dlc=ep ? HandlingRows(root+folders[ep]+"common\\data\\handling.dat") : 0;
        const int imported=HandlingRows(root+Folder(ep)+"handling.dat");
        const int room=HandlingCapacity(), need=base+dlc+imported;
        Log("IV6 episodes: handling ep%d %d base + %d native + %d extra = %d, capacity %d",ep,base,dlc,imported,need,room);
        if (base!=125 || (ep==1 && dlc!=23) || (ep==2 && dlc!=24) ||
            imported<0 || need>room || (imported!=(ep ? 17 : 40))) {
            Log("IV6 episodes: unsafe handling count, sharing skipped. Check IV6 Fix ExtendedLimits and original CE data.");
            return false;
        }
        return true;
    }
    // Only enable the optional module on the complete set tested on CE.
    // A leftover marker and a nonempty but truncated file must not start a partial mount.
    struct Part {int episode; const char* file; unsigned size, checksum;};
    static bool Intact(const std::string& path,unsigned size,unsigned expected){
        FILE* fp=nullptr;
        if(fopen_s(&fp,path.c_str(),"rb")||!fp)return false;
        unsigned char block[4096];unsigned left=size,crc=~0u;
        while(left){
            const unsigned count=left<sizeof block ? left : sizeof block;
            if(fread(block,1,count,fp)!=count)break;
            for(unsigned j=0;j<count;j++){
                crc^=block[j];
                for(int bit=0;bit<8;bit++)crc=(crc>>1)^(crc&1u?0xedb88320u:0u);
            }
            left-=count;
        }
        const bool ok=!left && fgetc(fp)==EOF && !ferror(fp) && ~crc==expected;
        fclose(fp);return ok;
    }
    static bool Complete(const std::string& root){
        static const Part parts[]={
            {0,"anim.dat",1523u,0xbb10e1e4u},
            {0,"catalog.txt",4023u,0x44cd7314u},
            {0,"colours.dat",4808u,0x97d177bfu},
            {0,"effects.dat",1464u,0x422ef23cu},
            {0,"handling.dat",10498u,0xf0b6875au},
            {0,"items.ide",2151u,0x503c6f3au},
            {0,"VehicleExtras.dat",1039u,0x32af4a4eu},
            {0,"vehicles.ide",6378u,0xd0e595b2u},
            {0,"vehOff.csv",115664u,0x12858707u},
            {0,"weapons.xml",16907u,0x61b315b3u},
            {1,"anim.dat",230u,0x69f28e65u},
            {1,"catalog.txt",4023u,0x44cd7314u},
            {1,"colours.dat",2792u,0x7cb920dfu},
            {1,"effects.dat",946u,0x9241aa0au},
            {1,"handling.dat",4452u,0x57447739u},
            {1,"items.ide",1454u,0x702bae2cu},
            {1,"VehicleExtras.dat",1039u,0x32af4a4eu},
            {1,"vehicles.ide",3198u,0x39801d34u},
            {1,"vehOff.csv",58824u,0x79020267u},
            {1,"weapons.xml",10823u,0xf501d801u},
            {2,"anim.dat",127u,0x3a53a57cu},
            {2,"catalog.txt",4030u,0x6440d2f1u},
            {2,"colours.dat",1395u,0x01634a8eu},
            {2,"handling.dat",4494u,0xa2441ceau},
            {2,"items.ide",489u,0x7914c0d6u},
            {2,"vehicles.ide",2484u,0xb2209e31u},
            {2,"vehOff.csv",43348u,0x7ef1a961u},
            {2,"weapons.xml",4572u,0xfc8f71cdu},
        };
        for(const auto& p:parts){
            const std::string name=Folder(p.episode)+p.file;
            if(!Intact(root+name,p.size,p.checksum)){
                Log("IV6 episodes: incomplete or different local data at %s, disabled",name.c_str());return false;
            }
        }
        return true;
    }
    static bool Prepared(const std::string& path)
    {
        const std::string cfg = path+"common\\data\\iv6episodes\\v1.ready";
        if(GetPrivateProfileIntA("IV6Episodes","Enabled",0,cfg.c_str())!=1)return false;
        if (g_safety.safeMode || !g_safety.extraModels || !g_safety.modelsLast || !g_hasFusionFix) {
            Log("IV6 episodes: disabled by safety settings or missing loader");
            return false;
        }
        if(!Complete(path))return false;
        for(const auto* mod:{"TACE.asi","plugins\\TACE.asi","scripts\\TACE.asi",
                             "update\\common\\data\\handling.dat","update\\common\\data\\WeaponInfo.xml",
                             "update\\common\\data\\default.ide","update\\common\\data\\animgrp.dat"})
            if(Has(path,mod)){Log("IV6 episodes: conflict %s, disabled",mod);return false;}
        for (int i=1;i<=2;i++) {
            const std::string ep=folders[i];
            if (!Has(path,ep+"pc\\data\\effects\\gta_ep"+std::to_string(i)+".wpfl") ||
                !Has(path,ep+"pc\\models\\cdimages\\vehicles.img") ||
                !Has(path,ep+"pc\\models\\cdimages\\weapons_e"+std::to_string(i)+".img") ||
                !Has(path,ep+"pc\\anim\\anim.img")) return false;
        }
        if (!Has(path,"TBoGT\\pc\\data\\maps\\props\\e2_xref.img")) return false;
        // A merged or replaced vehicle list may already include the same names.
        if (Has(path,"update\\common\\data\\vehicles.ide") ||
            CountIdeCars(path+"common\\data\\vehicles.ide")!=127 ||
            CountIdeCars(path+Folder(0)+"vehicles.ide")!=52 ||
            CountIdeCars(path+Folder(1)+"vehicles.ide")!=27 ||
            CountIdeCars(path+Folder(2)+"vehicles.ide")!=19) {
            Log("IV6 episodes: different vehicle definitions, sharing disabled");
            return false;
        }
        return true;
    }
    static bool Add(const char* command)
    {
        char buf[160]={}; if (strcpy_s(buf,command)) return false;
        __try { ((DataLine_t)VA(0x9DA1E0))(*(void**)VA(0x1BB5628),buf); return true; }
        __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    static void Load(int ep)
    {
        InterlockedExchange(&mounted,-1);
        InterlockedExchange(&queued,-1);
        if (!enabled || ep<0 || ep>2 || !DataLineReady()) return;
        if(!addImg)return;
        registered[ep]=false;
        if(!Fits(g_game,ep))return;
        const std::string p=" common:/data/iv6episodes/e"+std::to_string(ep)+"/";
        // Only references to locally installed archives. Never move or edit an IMG.
        int lines=0;
        auto queue=[&](const std::string& s) {
            if (!Add(s.c_str())) {Log("IV6 episodes: failed to register %s",s.c_str());return false;}
            ++lines; return true;
        };
        {
            if (!Has(g_game,Folder(ep)+"vehOff.csv") || (ep!=2 && !Has(g_game,Folder(ep)+"VehicleExtras.dat")))return;
            for(int i=1;i<=2;i++)if(i!=ep && !Has(g_game, std::string(folders[i])+"pc\\data\\effects\\gta_ep"+std::to_string(i)+".wpfl")) return;
            for(int i=1;i<=2;i++)if(i!=ep){
                const std::string s=std::to_string(i);
                if(!queue("RMPTFX e"+s+":/pc/data/effects/gta_ep"+s+".wpfl"))return;
            }
            if (!queue("VEHOFF"+p+"vehOff.csv") || (ep!=2 && !queue("VEHICLEEXTRAS"+p+"VehicleExtras.dat")))return;
        }
        if (!queue("HANDLING"+p+"handling.dat"))return;
        if(!queue("ANIMGRP"+p+"anim.dat") ||
            (ep!=2 && !queue("EXPLOSIONFX"+p+"effects.dat")) ||
            !queue("WEAPONINFO"+p+"weapons.xml") || !queue("DELAYED_IDE"+p+"items.ide"))return;
        if(!queue("DELAYED_IDE"+p+"vehicles.ide") || !queue("CARCOLS"+p+"colours.dat")) return;
        InterlockedExchange(&queued,ep);
        Log("IV6 episodes: campaign %d queued %d data lines",ep,lines);
    }
}
extern "C" __declspec(dllexport) int __cdecl MM_Episodes()
{
    return (int)InterlockedCompareExchange(&IV6Episodes::mounted,-1,-1);
}
