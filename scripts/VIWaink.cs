// VI WAiNK (GTA 6 bundle, 2026-11-27): GTA 6's car-theft side of the WAiNK app for GTA IV (gta6_bundle\WAINK_PLAN.md).
//  - every car gets a PROFILE the first time it is asked for: class, access (LOCKED / UNLOCKED / KEY CLONER), security
//    (ALARMED / NONE), tracker (NONE / STANDARD / ADVANCED; police cars ADVANCED), sell value (by model, x condition),
//    cost to register (= VIGarage's fee). iFruit's WAiNK scanner asks for it: AppDomain "VI.Waink.Profile"
//    (Func<Vehicle, string>): "maker|model|class|classIdx|access|security|tracker|sell|register|condition|buyer|keyMODEL".
//  - TRACKERS on the car he drives (not one of his registered cars - VIGarage publishes "VI.GarageMine"): STANDARD pings
//    the police when the car stands still ~6 s (1 star); ADVANCED fills a bar while slower than ~55 km/h (~5 s), full =
//    a ping (2 stars), drains when fast; grey (off) near Exotic Exports. HUD state: "VI.Waink.Hud" = "tier|bar|grey|ping".
//  - SHOPS (GTA 6: Moses, Pay 'n' Spray, Randy's wish list): the 4 Pay 'n' Sprays (map data, waink\find_sprays.py), a
//    Bohan chop shop (untracked only, ~$1k, closed 90 s after a sale) and Exotic Exports (Alderney docks, a 15-car wish
//    list, advanced trackers welcome, $30k+). Stop there in a car -> "VI.Waink.Shop" = "title|sub|opt~label~price~on|...";
//    iFruit draws the menu, takes the keys and answers "VI.Waink.ShopCmd" = "sell" / "register" / "respray" / "leave".
//    Payouts go to BuckMe (cash + VIBank.Transfer deposit). Pay 'n' Spray: 3 stolen cars per game day.
// Log scripts\VIWaink.log, state scripts\VIWaink.state (sales per day, the wish list left).
// (patch_waink9, 2026-12-03) GTA 6's shop rules: recognition (a respray lowers it, stars no longer cleared), no shop while
//    wanted (IV's own resprays off outside missions), the tracker progression (3 Exotic Exports deliveries = Pay 'n' Sprays
//    take advanced trackers), Randy repairs / resprays / buys tracked cars, his showroom blocks advanced signals, fences marked.
using System;
using System.IO;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class VIWaink : Script
{
    class Prof { public Vehicle v; public int model, access, alarm, tracker, value, reg; public string key, maker, name, cls; public int clsIdx; public DateTime seen; public bool cloned, tripped, opened, smash, parked, needHot, hotDone, wasRunning, known, advTold; public int lockSet = -1; public bool entrySeal; }      // (patch_entry6: opened = slim jim, smash = window, parked = a street car he reached for)
    class Shop { public string id, name, kind, area; public Vector3 p, inside, cam, door, inward, entry, entIn; public float inR, halfW, depth, bay; public Blip blip; public int blipH; public DateTime closedTill = DateTime.MinValue; public bool copNote; public int mark; DateTime logAt; public DateTime LogAt { get { return logAt; } set { logAt = value; } } }
    readonly List<Prof> profs = new List<Prof>();
    readonly List<Shop> shops = new List<Shop>();
    readonly Random rnd = new Random();
    string logPath, statePath;
    // tracker
    Vehicle trVeh; int trTier; float trBar, trStill; Vector3 trStart; DateTime trPingAt = DateTime.MinValue, lastTick = DateTime.Now; bool trGrey;
    readonly List<Vehicle> cleared = new List<Vehicle>();      // trackers gone (registered at a Pay 'n' Spray)
    // shops
    DateTime wishPubAt = DateTime.MinValue;
    Shop atShop; bool shopShown; Vehicle shopVeh; int salesDay = -1, salesToday; List<string> wish = new List<string>();
    // (patch_waink9) the tracker progression (1 = Pay 'n' Sprays take untracked + standard; 2 = advanced too, Randy any advanced
    // tracker - after 3 deliveries to Exotic Exports), recognition, the signal blocked at Randy's, the fence marks
    int pnsLevel = 1, exportDone, noResp = -1; bool sigNoted, blipAlphaDead, noRespDead; float rcNear; Vehicle rcVeh; string fenceSig = "";
    DateTime rcAt = DateTime.MinValue, rcStarAt = DateTime.MinValue, fenceAt = DateTime.MinValue, noRespAt = DateTime.MinValue;
    static readonly List<string> POLICE_CARS = new List<string> { "POLICE", "POLICE2", "POLICE3", "POLICE4", "POLICEB", "POLPAT", "NOOSE", "FBI", "PSTOCK", "NSTOCK" };

    // ---- the IV models: class + base sell value (GTA 6: Grouse $125, Montagne $550, Riata $1,800; wish-list cars $30k+)
    static readonly string[] CLS = { "Compacts", "Sedans", "SUVs", "Coupes", "Muscle", "Sports Classics", "Sports", "Super", "Motorcycles", "Vans", "Pickups", "Commercial", "Emergency", "Service" };
    // <CARS> (gen_cars.py from vehicles.ide: display key -> class, base value; makers)
    static readonly Dictionary<string, int[]> CAR = new Dictionary<string, int[]> {
        { "ADMIRAL", new[] { 1, 600 } },      // admiral - Declasse
        { "AIRTUG", new[] { 11, 0 } },      // airtug
        { "AKUMA", new[] { 8, 400 } },      // akuma
        { "ALBANY", new[] { 1, 400 } },      // rom
        { "AMBULAN", new[] { 12, 0 } },      // ambulance - Brute
        { "ANGEL", new[] { 8, 400 } },      // angel
        { "APC", new[] { 12, 0 } },      // apc - HVY
        { "AVAN", new[] { 9, 400 } },      // avan
        { "BANSHEE", new[] { 6, 5200 } },      // banshee - Bravado
        { "BATI", new[] { 8, 2600 } },      // bati - Pegassi
        { "BATI2", new[] { 8, 2600 } },      // bati2 - Pegassi
        { "BENSON", new[] { 11, 700 } },      // benson - Vapid
        { "BIFF", new[] { 11, 800 } },      // biff - Brute
        { "BLISTA", new[] { 0, 450 } },      // blista - Dinka
        { "BOBBER", new[] { 8, 400 } },      // bobber
        { "BOBCAT", new[] { 10, 600 } },      // bobcat - Vapid
        { "BOXVLE", new[] { 9, 500 } },      // boxville - Brute
        { "BUCCNEER", new[] { 4, 900 } },      // buccaneer - Albany
        { "BUFFALO", new[] { 6, 3200 } },      // buffalo - Bravado
        { "BULLET", new[] { 7, 12500 } },      // bullet - Vapid
        { "BURRITO", new[] { 9, 450 } },      // burrito - Declasse
        { "BURRITO2", new[] { 9, 450 } },      // burrito2 - Declasse
        { "BUS", new[] { 13, 600 } },      // bus - Brute
        { "CABBY", new[] { 13, 200 } },      // cabby - Vapid
        { "CADDY", new[] { 1, 400 } },      // caddy
        { "CAVCADE", new[] { 1, 400 } },      // cavalcade2
        { "CHAV", new[] { 1, 400 } },      // chavos - Dinka
        { "COGNONTI", new[] { 1, 2400 } },      // cognoscenti - Enus
        { "COMET", new[] { 6, 6200 } },      // comet - Pfister
        { "CONTENDER", new[] { 1, 400 } },      // e109
        { "COQUETTE", new[] { 6, 5800 } },      // coquette - Invetero
        { "DAEMON", new[] { 8, 400 } },      // daemon
        { "DF8", new[] { 1, 900 } },      // df8 - Dinka
        { "DIABO", new[] { 8, 400 } },      // diabolus
        { "DILANTE", new[] { 0, 300 } },      // dilettante - Karin
        { "DOUBLE", new[] { 8, 400 } },      // double
        { "DOUBLE2", new[] { 8, 400 } },      // double2
        { "DUKES", new[] { 4, 1300 } },      // dukes - Imponte
        { "EMPEROR", new[] { 1, 250 } },      // emperor - Albany
        { "EMPEROR2", new[] { 1, 180 } },      // emperor2 - Albany
        { "ESPERNTO", new[] { 1, 220 } },      // esperanto - Albany
        { "F620", new[] { 7, 9800 } },      // f620 - Ocelot
        { "FACTION", new[] { 4, 800 } },      // faction - Willard
        { "FAGGIO", new[] { 8, 400 } },      // faggio2
        { "FBI", new[] { 12, 0 } },      // fbi - Bravado
        { "FELTZER", new[] { 3, 3600 } },      // feltzer - Benefactor
        { "FEROCI", new[] { 1, 500 } },      // feroci - Imponte
        { "FEROCI2", new[] { 1, 400 } },      // feroci2
        { "FIRETRUK", new[] { 12, 0 } },      // firetruk - MTL
        { "FLATBED", new[] { 11, 900 } },      // flatbed - MTL
        { "FORK", new[] { 11, 300 } },      // forklift - HVY
        { "FORTUNE", new[] { 3, 1100 } },      // fortune - Imponte
        { "FUTO", new[] { 3, 700 } },      // futo - Karin
        { "FXT", new[] { 2, 1600 } },      // fxt - Mammoth
        { "GBURRITO", new[] { 9, 400 } },      // gburrito
        { "HABANRO", new[] { 2, 800 } },      // habanero - Emperor
        { "HAKUCH", new[] { 8, 400 } },      // hakuchou
        { "HAKUCH2", new[] { 8, 400 } },      // hakuchou2
        { "HAKUMAI", new[] { 1, 350 } },      // hakumai - Dinka
        { "HELLFURY", new[] { 8, 1400 } },      // hellfury - Western
        { "HEXER", new[] { 8, 400 } },      // hexer
        { "HUNT", new[] { 2, 2600 } },      // huntley - Enus
        { "INFERNUS", new[] { 7, 14500 } },      // infernus - Pegassi
        { "INGOT", new[] { 1, 300 } },      // ingot - Vulcar
        { "INNOV", new[] { 8, 400 } },      // innovation
        { "INTRUD", new[] { 1, 450 } },      // intruder - Karin
        { "LANSTALK", new[] { 2, 1000 } },      // landstalker - Dundreary
        { "LIMO2", new[] { 1, 400 } },      // limo2
        { "LOKUS", new[] { 1, 1500 } },      // lokus - Dewbauchee
        { "LYCAN", new[] { 8, 400 } },      // lycan
        { "MANANA", new[] { 5, 600 } },      // manana - Albany
        { "MARBELLA", new[] { 1, 260 } },      // marbella - Willard
        { "MERIT", new[] { 1, 450 } },      // merit - Declasse
        { "MINVAN", new[] { 9, 380 } },      // minivan - Vapid
        { "MOONB", new[] { 9, 420 } },      // moonbeam - Declasse
        { "MRTASTY", new[] { 9, 300 } },      // mrtasty - Vapid
        { "MULE", new[] { 11, 650 } },      // mule - Maibatsu
        { "NIGHTBL", new[] { 8, 400 } },      // nightblade
        { "NOOSE", new[] { 12, 0 } },      // noose - Vapid
        { "NRG900", new[] { 8, 2400 } },      // nrg900 - Maibatsu
        { "NSTOCK", new[] { 12, 0 } },      // nstockade - Brute
        { "ORACLE", new[] { 1, 1600 } },      // oracle - Ubermacht
        { "PACKER", new[] { 11, 400 } },      // packer2
        { "PATRIOT", new[] { 2, 1800 } },      // patriot - Mammoth
        { "PBUS", new[] { 13, 400 } },      // pbus
        { "PCJ", new[] { 8, 1800 } },      // pcj - Shitzu
        { "PEREN", new[] { 1, 300 } },      // perennial - Vapid
        { "PEREN2", new[] { 1, 300 } },      // perennial2 - Vapid
        { "PEYOTE", new[] { 5, 800 } },      // peyote - Vapid
        { "PHANTOM", new[] { 11, 1500 } },      // phantom - Jobuilt
        { "PINCLE", new[] { 1, 900 } },      // pinnacle - Ubermacht
        { "PMP600", new[] { 1, 1800 } },      // pmp600 - Schyster
        { "POLICE", new[] { 12, 0 } },      // police - Vapid
        { "POLICE2", new[] { 12, 0 } },      // police2 - Vapid
        { "POLICE3", new[] { 12, 0 } },      // policew
        { "POLICE4", new[] { 12, 0 } },      // police4 - Vapid
        { "POLICEB", new[] { 8, 400 } },      // policeb
        { "POLPAT", new[] { 12, 0 } },      // polpatriot - Mammoth
        { "PONY", new[] { 9, 400 } },      // pony - Brute
        { "PREMIER", new[] { 1, 400 } },      // premier - Declasse
        { "PRES", new[] { 1, 400 } },      // pres
        { "PRIMO", new[] { 1, 380 } },      // primo - Albany
        { "PSTOCK", new[] { 12, 0 } },      // pstockade - Brute
        { "RANCHER", new[] { 10, 700 } },      // rancher - Declasse
        { "REBLA", new[] { 2, 900 } },      // rebla - Dinka
        { "REGINA", new[] { 1, 400 } },      // regina
        { "REVENANT", new[] { 8, 400 } },      // revenant
        { "RHAPSODY", new[] { 1, 400 } },      // rhapsody
        { "RIPLEY", new[] { 11, 0 } },      // ripley
        { "ROMERO", new[] { 13, 600 } },      // romero - Chariot
        { "RUINER", new[] { 4, 1500 } },      // ruiner - Imponte
        { "SABRE", new[] { 4, 900 } },      // sabre - Declasse
        { "SABRE2", new[] { 4, 1600 } },      // sabre2 - Declasse
        { "SABREGT", new[] { 4, 1600 } },      // sabregt - Declasse
        { "SANCHEZ", new[] { 8, 900 } },      // sanchez - Maibatsu
        { "SCHAFTE2", new[] { 6, 3400 } },      // schafter2 - Benefactor
        { "SCHAFTE3", new[] { 1, 400 } },      // schafter3
        { "SCHAFTER", new[] { 1, 2200 } },      // schafter - Benefactor
        { "SENTINEL", new[] { 3, 1400 } },      // sentinel - Ubermacht
        { "SERRANO", new[] { 2, 1500 } },      // serrano2 - Benefactor
        { "SLAMVAN", new[] { 9, 600 } },      // slamvan - Vapid
        { "SOLAIR", new[] { 1, 380 } },      // solair - Dundreary
        { "SPEEDO", new[] { 9, 450 } },      // speedo - Vapid
        { "STALION", new[] { 4, 1000 } },      // stalion - Declasse
        { "STEED", new[] { 9, 420 } },      // steed - Vapid
        { "STOCK", new[] { 11, 2000 } },      // stockade - Brute
        { "STRATUM", new[] { 1, 400 } },      // stratum - Zirconium
        { "STRETCH", new[] { 1, 3000 } },      // stretch - Dundreary
        { "SULTAN", new[] { 6, 1600 } },      // sultan - Karin
        { "SULTANRS", new[] { 6, 5400 } },      // sultanrs - Karin
        { "SUPER", new[] { 6, 8400 } },      // supergt - Grotti
        { "SUPERD", new[] { 1, 400 } },      // superd
        { "SUPERD2", new[] { 1, 400 } },      // superd2
        { "TAMPA", new[] { 1, 400 } },      // tampa
        { "TAXI", new[] { 13, 200 } },      // taxi - Vapid
        { "TAXI2", new[] { 13, 200 } },      // taxi2 - Declasse
        { "TOWTRUCK", new[] { 1, 400 } },      // towtruck
        { "TRUSH", new[] { 11, 400 } },      // trash - Brute
        { "TURISMO", new[] { 7, 13800 } },      // turismo - Grotti
        { "URANUS", new[] { 0, 700 } },      // uranus - Vapid
        { "VADER", new[] { 8, 400 } },      // vader
        { "VIGERO", new[] { 4, 1100 } },      // vigero - Declasse
        { "VIGERO2", new[] { 1, 400 } },      // vigero2
        { "VINCENT", new[] { 1, 420 } },      // vincent - Maibatsu
        { "VIRGO", new[] { 5, 500 } },      // virgo - Albany
        { "VOODOO", new[] { 4, 700 } },      // voodoo - Declasse
        { "WASHINGTON", new[] { 1, 550 } },      // washington - Albany
        { "WAYFAR", new[] { 8, 400 } },      // wayfarer
        { "WILARD", new[] { 1, 260 } },      // willard - Declasse
        { "WOLFS", new[] { 8, 400 } },      // wolfsbane
        { "YANKEE", new[] { 11, 700 } },      // yankee - Brute
        { "YANKEE2", new[] { 11, 700 } },      // yankee2 - Brute
        { "ZOMB", new[] { 8, 1200 } },      // zombieb - Western
    };
    static readonly Dictionary<string, string> MAKER = new Dictionary<string, string> {
        { "ADMIRAL", "Declasse" },
        { "AMBULAN", "Brute" },
        { "APC", "HVY" },
        { "BANSHEE", "Bravado" },
        { "BATI", "Pegassi" },
        { "BATI2", "Pegassi" },
        { "BENSON", "Vapid" },
        { "BIFF", "Brute" },
        { "BLISTA", "Dinka" },
        { "BOBCAT", "Vapid" },
        { "BOXVLE", "Brute" },
        { "BUCCNEER", "Albany" },
        { "BUFFALO", "Bravado" },
        { "BULLET", "Vapid" },
        { "BURRITO", "Declasse" },
        { "BURRITO2", "Declasse" },
        { "BUS", "Brute" },
        { "CABBY", "Vapid" },
        { "CHAV", "Dinka" },
        { "COGNONTI", "Enus" },
        { "COMET", "Pfister" },
        { "COQUETTE", "Invetero" },
        { "DF8", "Dinka" },
        { "DILANTE", "Karin" },
        { "DUKES", "Imponte" },
        { "EMPEROR", "Albany" },
        { "EMPEROR2", "Albany" },
        { "ESPERNTO", "Albany" },
        { "F620", "Ocelot" },
        { "FACTION", "Willard" },
        { "FBI", "Bravado" },
        { "FELTZER", "Benefactor" },
        { "FEROCI", "Imponte" },
        { "FIRETRUK", "MTL" },
        { "FLATBED", "MTL" },
        { "FORK", "HVY" },
        { "FORTUNE", "Imponte" },
        { "FUTO", "Karin" },
        { "FXT", "Mammoth" },
        { "HABANRO", "Emperor" },
        { "HAKUMAI", "Dinka" },
        { "HELLFURY", "Western" },
        { "HUNT", "Enus" },
        { "INFERNUS", "Pegassi" },
        { "INGOT", "Vulcar" },
        { "INTRUD", "Karin" },
        { "LANSTALK", "Dundreary" },
        { "LOKUS", "Dewbauchee" },
        { "MANANA", "Albany" },
        { "MARBELLA", "Willard" },
        { "MERIT", "Declasse" },
        { "MINVAN", "Vapid" },
        { "MOONB", "Declasse" },
        { "MRTASTY", "Vapid" },
        { "MULE", "Maibatsu" },
        { "NOOSE", "Vapid" },
        { "NRG900", "Maibatsu" },
        { "NSTOCK", "Brute" },
        { "ORACLE", "Ubermacht" },
        { "PATRIOT", "Mammoth" },
        { "PCJ", "Shitzu" },
        { "PEREN", "Vapid" },
        { "PEREN2", "Vapid" },
        { "PEYOTE", "Vapid" },
        { "PHANTOM", "Jobuilt" },
        { "PINCLE", "Ubermacht" },
        { "PMP600", "Schyster" },      // (the game's own name: "Schyster PMP 600", h84)
        { "POLICE", "Vapid" },
        { "POLICE2", "Vapid" },
        { "POLICE4", "Vapid" },
        { "POLPAT", "Mammoth" },
        { "PONY", "Brute" },
        { "PREMIER", "Declasse" },
        { "PRIMO", "Albany" },
        { "PSTOCK", "Brute" },
        { "RANCHER", "Declasse" },
        { "REBLA", "Dinka" },
        { "ROMERO", "Chariot" },
        { "RUINER", "Imponte" },
        { "SABRE", "Declasse" },
        { "SABRE2", "Declasse" },
        { "SABREGT", "Declasse" },
        { "SANCHEZ", "Maibatsu" },
        { "SCHAFTE2", "Benefactor" },
        { "SCHAFTER", "Benefactor" },
        { "SENTINEL", "Ubermacht" },
        { "SERRANO", "Benefactor" },
        { "SLAMVAN", "Vapid" },
        { "SOLAIR", "Dundreary" },
        { "SPEEDO", "Vapid" },
        { "STALION", "Declasse" },
        { "STEED", "Vapid" },
        { "STOCK", "Brute" },
        { "STRATUM", "Zirconium" },
        { "STRETCH", "Dundreary" },
        { "SULTAN", "Karin" },
        { "SULTANRS", "Karin" },
        { "SUPER", "Grotti" },
        { "TAXI", "Vapid" },
        { "TAXI2", "Declasse" },
        { "TRUSH", "Brute" },
        { "TURISMO", "Grotti" },
        { "URANUS", "Vapid" },
        { "VIGERO", "Declasse" },
        { "VINCENT", "Maibatsu" },
        { "VIRGO", "Albany" },
        { "VOODOO", "Declasse" },
        { "WASHINGTON", "Albany" },
        { "WILARD", "Declasse" },
        { "YANKEE", "Brute" },
        { "YANKEE2", "Brute" },
        { "ZOMB", "Western" },
    };
    // </CARS>
    static readonly string[] WISH = { "INFERNUS", "TURISMO", "SUPER", "COMET", "COQUETTE", "BANSHEE", "SULTANRS", "FELTZER", "HUNT", "COGNONTI", "SCHAFTER", "PMP600", "STRETCH", "NRG900", "BATI" };      // (display keys: vehicles.ide)

    bool TransferFilm(Vehicle old,Vehicle next) {
        return TransferBay(old,next,false);
    }
    bool TransferBay(Vehicle old,Vehicle next,bool paintCheckout) {
        if(!wkOn || !wkShops || !shopShown || shopVeh!=old || atShop==null || atShop.kind!="pns" ||
           entExit || (entState!=0 && (entState!=2 || entVeh!=old)) || repairV!=null ||
           (paintVeh!=null && !(paintCheckout && next==null && paintVeh==old && paintO1>=0 && paintO2>=0)) ||
           Mission() || Player.WantedLevel>0)return false;
        if(next==null)return old==Player.Character.CurrentVehicle && InShop(atShop,Player.Character);
        if(next!=Player.Character.CurrentVehicle || next.GetPedOnSeat(VehicleSeat.Driver)!=Player.Character)return false;
        shopVeh=next;
        if(entVeh==old) {
            entVeh=next;
            if(entState==2)EntryHold(Player.Character,600000);
        }
        return true;
    }

    static readonly int[] FilmModels=new int[]{unchecked((int)0x40B920AA),unchecked((int)0x7B87978E),unchecked((int)0x77C52EF6),unchecked((int)0xDA8CD64E),unchecked((int)0xD5F861A1),unchecked((int)0x5E298EBB),unchecked((int)0x703D32DE),unchecked((int)0x4AF5684B),unchecked((int)0xC7F914D5),unchecked((int)0x368C721E),unchecked((int)0xA81B7936),unchecked((int)0xAAB1854C),unchecked((int)0x3F353D0B),unchecked((int)0x93FD75C4),unchecked((int)0x3A93A3BE),unchecked((int)0x87473D32),unchecked((int)0xF6D81EC6),unchecked((int)0x16740AFE),unchecked((int)0x705D338E),unchecked((int)0x0C86D528),unchecked((int)0x3C8F4320),unchecked((int)0xFE371BA3),unchecked((int)0xFA039338),unchecked((int)0x178CCE4A),unchecked((int)0xED4579C0),unchecked((int)0x5E725C1C),unchecked((int)0x89F23463),unchecked((int)0xFB9A17B1),unchecked((int)0x0A02B482),unchecked((int)0x329C05B8),unchecked((int)0xC07B2174),unchecked((int)0xF0C59934),unchecked((int)0x7DB2D1E7),unchecked((int)0xBBA10710),unchecked((int)0xD5D2EB14),unchecked((int)0x23DD91C9),unchecked((int)0xD6DCEF7A),unchecked((int)0xB94D345B),unchecked((int)0x995BF4ED),unchecked((int)0x70212204),unchecked((int)0x4FF0E218),unchecked((int)0x87C64E72),unchecked((int)0xD0EA60AD),unchecked((int)0xE151018A),unchecked((int)0x3A48B378),unchecked((int)0x9700ECDB),unchecked((int)0xEFB69EFD),unchecked((int)0x10CA6124),unchecked((int)0xBF2ABE16),unchecked((int)0x4B2855DF),unchecked((int)0x78D4B16B),unchecked((int)0x105D1FEF),unchecked((int)0x54ADA893),unchecked((int)0x6266C405),unchecked((int)0x475A0DE8),unchecked((int)0xAB9A566B),unchecked((int)0x5E753B7A),unchecked((int)0x076C8D66),unchecked((int)0xF1026092),unchecked((int)0x15BF2A2F),unchecked((int)0xBAEC7467),unchecked((int)0x5A9161EE),unchecked((int)0xCC254514),unchecked((int)0xFDC6A856),unchecked((int)0x38BC1E44),unchecked((int)0x9AB86233),unchecked((int)0x2151EF64),unchecked((int)0xC417B4F1),unchecked((int)0x9545D752),unchecked((int)0xCA414144),unchecked((int)0x3FBAAC51),unchecked((int)0xB9CE1D1A),unchecked((int)0x83BB30F5),unchecked((int)0x98F95B71),unchecked((int)0xC018A9AB),unchecked((int)0x379498A5),unchecked((int)0x06C7B810),unchecked((int)0xD2814F84),unchecked((int)0x7BBDA202),unchecked((int)0x1583D588),unchecked((int)0x6764F965),unchecked((int)0x54B759BE),unchecked((int)0xC17EB25B),unchecked((int)0xD3C056DE),unchecked((int)0x8A1AC388),unchecked((int)0xFE99AC84),unchecked((int)0xCBFD486C),unchecked((int)0x678E7F9C),unchecked((int)0x50D7522E),unchecked((int)0x9A7AE574),unchecked((int)0x282600C0),unchecked((int)0x30068D25),unchecked((int)0xDE0AE933),unchecked((int)0xCAD8C2CF),unchecked((int)0xA3197345),unchecked((int)0xF3B01471),unchecked((int)0x988EDF50),unchecked((int)0xEB3A04B1),unchecked((int)0xFC70A71E),unchecked((int)0xC2013240),unchecked((int)0x336C150C),unchecked((int)0x1F6DA45C),unchecked((int)0x93C40D0F),unchecked((int)0x9DFE2183),unchecked((int)0x6716B3B5),unchecked((int)0x617FA897),unchecked((int)0x2F784111),unchecked((int)0x9B0C9840),unchecked((int)0xCD887D37),unchecked((int)0x868CEF41),unchecked((int)0xBB4058BF),unchecked((int)0xBE03E3CE),unchecked((int)0xDA529C6B),unchecked((int)0x489CF8FE),unchecked((int)0xAA95BCF2),unchecked((int)0x80DA6980),unchecked((int)0xEF7C3A86),unchecked((int)0xFB6FD265),unchecked((int)0xAD3FB606),unchecked((int)0xFDA856DE),unchecked((int)0x649024A8),unchecked((int)0x3F00E816),unchecked((int)0xA903BC22),unchecked((int)0xF730D877),unchecked((int)0x30624AD9),unchecked((int)0x66B1377E),unchecked((int)0xE5573164),unchecked((int)0x7AEBDC93),unchecked((int)0x88B8782C),unchecked((int)0x4216EAE2),unchecked((int)0x09A379E8),unchecked((int)0xA1DC53F0),unchecked((int)0x7CFE8A35),unchecked((int)0x3D3E8AAA),unchecked((int)0x472B9E8C),unchecked((int)0xF2037439),unchecked((int)0x644B5E93),unchecked((int)0x2ABEEB7B),unchecked((int)0xA79FE503),unchecked((int)0xC0BF1741),unchecked((int)0x72C9FB54),unchecked((int)0x4E5EA31A),unchecked((int)0x6FDDE618),unchecked((int)0xD2CCABF8),unchecked((int)0x19E43A26),unchecked((int)0x8FF6A64D),unchecked((int)0x370002F9),unchecked((int)0xD444BD88),unchecked((int)0xC6D6A26C),unchecked((int)0x2362DBBF),unchecked((int)0x83AF9C1F),unchecked((int)0xF390EFBC),unchecked((int)0xD033A902),unchecked((int)0x783A7911),unchecked((int)0x372376E4),unchecked((int)0xB137EB0F)};
    bool NotifyPaint(Vehicle v,int mode){
        try{
            var fn=AppDomain.CurrentDomain.GetData("VI.ModShop.FilmPreview") as Func<Vehicle,int,bool>;
            if(v==null || !v.Exists() || Array.IndexOf(FilmModels,v.Model.Hash)<0)return true;
            return fn!=null && fn(v,mode);
        }catch{return false;}
    }
    bool FilmRespray(Vehicle v,int colour) {
        // Keep the neutral map mounted while committing a live preview.
        int id=GarageId(v);
        var commit=AppDomain.CurrentDomain.GetData("VI.Garage.StyleCommit") as Func<Vehicle,int,string,string,int,bool>;
        if(id<=0 || commit==null || !TransferBay(v,null,true) || Player.Money<100){
            ShopNote("Check registration, funds and workshop access");return false;
        }
        GTA.Native.Pointer a=typeof(int),b=typeof(int);
        Function.Call("GET_CAR_COLOURS",v,a,b);
        int old1=paintVeh==v?paintO1:(int)a,old2=paintVeh==v?paintO2:(int)b;
        var custom=AppDomain.CurrentDomain.GetData("VI.Garage.CustomPaint") as Func<Vehicle,bool>;
        if(old1==colour && old2==colour && custom!=null && custom(v)){ShopNote("Colour already installed");return false;}
        if(!NotifyPaint(v,1)){
            NotifyPaint(v,-1);
            ShopNote("The paint is still loading. Please select the colour again.");return false;
        }
        bool saved=false;
        try {
            Function.Call("CHANGE_CAR_COLOUR",v,colour,colour);
            saved=commit(v,id,"colour",colour.ToString(),100);
            if(saved)NotifyPaint(v,-1);
            if(saved)Log("movie: paint="+colour+" gid="+id+" cash="+Player.Money);
            return saved;
        } catch(Exception e){Log("movie: paint failed "+e.Message);return false;}
        finally {
            if(!saved){
                try{Function.Call("CHANGE_CAR_COLOUR",v,old1,old2);}catch{}
                NotifyPaint(v,-1);ShopNote("Respray not saved. No charge.");
            }
        }
    }

    public VIWaink()
    {
        logPath = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "scripts\\VIWaink.log");
        statePath = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "scripts\\VIWaink.state");
        try { File.WriteAllText(logPath, DateTime.Now.ToString("HH:mm:ss") + " VI WAiNK started\r\n"); } catch { }
        AppDomain.CurrentDomain.SetData("VI.Waink.Film",new Func<Vehicle,Vehicle,bool>(TransferFilm));
        AppDomain.CurrentDomain.SetData("VI.Waink.FilmNote",new Action<string>(ShopNote));
        AddShop("pns_bohan", "Pay 'n' Spray", "pns", 711.4f, 1509.0f, 14.0f);
        AddShop("pns_broker", "Pay 'n' Spray", "pns", 1058.0f, -290.0f, 21.0f);
        AddShop("pns_algonquin", "Pay 'n' Spray", "pns", -528.0f, 376.0f, 5.0f);
        AddShop("pns_alderney", "Pay 'n' Spray", "pns", -1300.0f, 278.0f, 11.0f);
        AddShop("chop", "Bohan Chop Shop", "chop", 937.0f, 1547.0f, 15.0f);
        AddShop("export", "Exotic Exports", "export", -1091.0f, 658.0f, 6.0f);
        // (patch_price1) the garages' doors (the map's door models) and which way is in: the menu needs the car inside
        Door("pns_broker", 1058.2f, -290.6f, 21.0f, 0f, -1f, 2.6f, 8.5f);      // bs3respraydoor, the shutter on the north front
        Door("pns_alderney", -1300.2f, 278.2f, 11.0f, 0f, 1f, 2.6f, 8.5f);      // NJ03pnsgrgdoor01, the shutter on the south front (patch_pdoor2)
        Door("pns_bohan", 708.0f, 1501.5f, 14.0f, 0f, 1f, 8.0f, 14f);      // (patch_pdoor) garage_Pspray: an open shed, its floor
        PDoorAdd("pns_broker", "bs3respraydoor", 1058.2f, -290.6f, 22.3f, 0f, 0f, 1f);
        // (patch_drivein) each Pay 'n' Spray's way in: the middle of its opening, which way is in, how far in the bay is
        Entry("pns_broker", 1058.2f, -290.6f, 21.0f, 0f, -1f, 5.4f);
        Entry("pns_alderney", -1300.2f, 278.2f, 11.0f, 0f, 1f, 5.4f);
        Entry("pns_bohan", 711.3f, 1501.5f, 14.0f, 0f, 1f, 7.5f);
        PDoorAdd("pns_alderney", "NJ03pnsgrgdoor01", -1300.2f, 278.2f, 11.9f, 180f, 0f, -1f);

        Load();
        try { AppDomain.CurrentDomain.SetData("VI.Waink.Profile", new Func<Vehicle, string>(ProfileString)); } catch { }
        try { AppDomain.CurrentDomain.SetData("VI.Waink.Clone", new Func<Vehicle, bool>(Clone)); } catch { }
        try { AppDomain.CurrentDomain.SetData("VI.Waink.Park", new Func<Vehicle, string>(ParkBlock)); } catch { }      // (patch_waink11: VIGarage asks)
        try { AppDomain.CurrentDomain.SetData("VI.Waink.RegFee", new Func<Vehicle, int>(delegate (Vehicle rv) { string k = Key(rv); int[] cv; return CAR.TryGetValue(k, out cv) && cv[0] == 12 ? 0 : RegFee(k); })); } catch { }      // (patch_price1: VIGarage's fee)
        OptInit(); LoadIni();
        Interval = wkOn ? 50 : 250; Tick += OnTick;
    }
    void Log(string s) { try { File.AppendAllText(logPath, DateTime.Now.ToString("HH:mm:ss") + " " + s + "\r\n"); } catch { } }
    static float D2(Vector3 a, Vector3 b) { float dx = a.X - b.X, dy = a.Y - b.Y; return (float)Math.Sqrt(dx * dx + dy * dy); }
    // ---- (patch_pdoor) the Pay 'n' Spray doors: open as you drive up, closed behind you (VIGarage's roller recipe)
    class PDoor { public string shop, model; public Vector3 pos, outward, c0, cl; public float[] q; public float h, t; public int hash, obj; public bool made, dimsOk; public DateTime hideAt, wantUntil; public string why = ""; }
    readonly List<PDoor> pdoors = new List<PDoor>();
    void PDoorAdd(string shop, string model, float x, float y, float z, float yawDeg, float ox, float oy)
    {
        PDoor d = new PDoor(); d.shop = shop; d.model = model; d.pos = new Vector3(x, y, z); d.outward = new Vector3(ox, oy, 0f);
        double a = yawDeg * Math.PI / 360.0; d.q = new float[] { 0f, 0f, (float)Math.Sin(a), (float)Math.Cos(a) };
        pdoors.Add(d);
    }
    static float[] PQMul(float[] a, float[] b)
    {
        return new float[] { a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
            a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2] };
    }
    static Vector3 PQRot(float[] q, Vector3 v) { float[] r = PQMul(PQMul(q, new float[] { v.X, v.Y, v.Z, 0f }), new float[] { -q[0], -q[1], -q[2], q[3] }); return new Vector3(r[0], r[1], r[2]); }
    void PDoorPose(PDoor d)
    {   // a roller shutter: 35 cm back behind the wall face, then up into the lintel (the wall above hides it)
        float k = d.t * d.t * (3f - 2f * d.t);
        float din = 0.35f * Math.Min(1f, k / 0.1f), u = (d.h + 0.1f) * Math.Max(0f, (k - 0.08f) / 0.92f);
        Vector3 cp = d.c0 - d.outward * din + new Vector3(0f, 0f, u), o = cp - PQRot(d.q, d.cl);
        Function.Call("SET_OBJECT_COORDINATES", d.obj, o.X, o.Y, o.Z);
        Function.Call("SET_OBJECT_QUATERNION", d.obj, d.q[0], d.q[1], d.q[2], d.q[3]);
    }
    void PDoorHide(PDoor d)
    {   // ours out of the way for the call (the closest object of the type must be the map's), the map's panel hidden, ours back
        if (d.obj != 0) Function.Call("SET_OBJECT_COORDINATES", d.obj, d.pos.X, d.pos.Y, d.pos.Z + 60f);
        Function.Call("SET_VISIBILITY_OF_CLOSEST_OBJECT_OF_TYPE", d.pos.X, d.pos.Y, d.pos.Z, 0.5f, d.hash, false);
        Function.Call("SET_USES_COLLISION_OF_CLOSEST_OBJECT_OF_TYPE", d.pos.X, d.pos.Y, d.pos.Z, 0.5f, d.hash, false);
        if (d.obj != 0) PDoorPose(d);
    }
    void PDoors(Ped me, float dt)
    {
        Vector3 p = me.Position; Vehicle v = null; try { if (me.isInVehicle()) v = me.CurrentVehicle; } catch { }
        int wlD = 0; try { wlD = Player.WantedLevel; } catch { } bool misD = Mission();      // (patch_waink9)
        foreach (PDoor d in pdoors)
        {
            try
            {
                float dist = p.DistanceTo(d.pos);
                if (d.hash == 0) d.hash = Function.Call<int>("GET_HASH_KEY", d.model);
                if (dist > 140f)
                {
                    if (d.made) { GTA.Native.Pointer op = typeof(int); op.Value = d.obj; Function.Call("DELETE_OBJECT", op); d.obj = 0; d.made = false; }
                    continue;
                }
                if (dist > 90f && !d.made) continue;
                if (!d.made)
                {
                    Function.Call("REQUEST_MODEL", d.hash);
                    if (!Function.Call<bool>("HAS_MODEL_LOADED", d.hash)) continue;
                    if (!d.dimsOk)
                    {   // the panel's own size: its centre and height
                        Vector3 a = new Vector3(), b = new Vector3(); try { new Model(d.hash).GetDimensions(ref a, ref b); } catch { }
                        if (b.Z - a.Z < 0.5f) { a = new Vector3(-2f, -0.1f, -1.8f); b = new Vector3(2f, 0.1f, 1.8f); }
                        d.cl = (a + b) * 0.5f; d.h = b.Z - a.Z; d.c0 = d.pos + PQRot(d.q, d.cl); d.dimsOk = true;
                        Log("spray door " + d.shop + ": " + d.model + " " + (b.X - a.X).ToString("0.0") + " x " + (b.Y - a.Y).ToString("0.0") + " x " + d.h.ToString("0.0") + " m");
                    }
                    GTA.Native.Pointer op2 = typeof(int);
                    Function.Call("CREATE_OBJECT_NO_OFFSET", d.hash, d.pos.X, d.pos.Y, d.pos.Z, op2, true); d.obj = op2;
                    if (d.obj == 0) continue;
                    d.made = true; Function.Call("FREEZE_OBJECT_POSITION", d.obj, true); d.t = 0f; PDoorPose(d); PDoorHide(d); d.hideAt = DateTime.Now.AddSeconds(0.5);
                    Log("spray door " + d.shop + ": ours made, " + (int)dist + " m away");
                }
                // who wants it open: a car driving up to it (facing it, in front), or one inside
                bool want = false;
                if (v != null)
                {
                    Vector3 r = v.Position - d.pos; float ao = r.X * d.outward.X + r.Y * d.outward.Y, lat = Math.Abs(r.X * d.outward.Y - r.Y * d.outward.X);
                    Vector3 fw = v.Direction; float face = -(fw.X * d.outward.X + fw.Y * d.outward.Y);
                    if (Math.Abs(r.Z) < 4f && lat < 6f && ((ao > 0f && ao < 22f && face > 0.35f) || (ao <= 0f && ao > -10f))) { want = true; d.why = ao > 0f ? "a car driving up" : "a car inside"; }
                    if (want && ao > 3f && wlD > 0 && !misD) { want = false; if (ao < 14f) CopNote(ShopOf(d.shop), wlD, "the shutter stays down"); }      // (patch_waink9: wanted - not in)
                }
                if (entState == 2 && entShop != null && entShop.id == d.shop) want = false;      // (patch_drivein: shut behind you)
                if ((entState == 1 || entState == 3) && entShop != null && entShop.id == d.shop) { want = true; d.why = "the drive-in"; }
                if (want) d.wantUntil = DateTime.Now.AddSeconds(2.5);
                else if (entState == 2 && entShop != null && entShop.id == d.shop) d.wantUntil = DateTime.MinValue;
                float target = DateTime.Now < d.wantUntil ? 1f : 0f, was = d.t;
                if (d.t != target) d.t = target > d.t ? Math.Min(1f, d.t + dt / 3.2f) : Math.Max(0f, d.t - dt / 3.6f);
                if ((was == 0f && d.t > 0f) || (was == 1f && d.t < 1f)) Log("spray door " + d.shop + ": " + (d.t > was ? "opening (" + d.why + ")" : "closing"));
                if (d.t != was) PDoorPose(d);
                if (DateTime.Now > d.hideAt) { d.hideAt = DateTime.Now.AddSeconds(0.5); PDoorHide(d); }
            }
            catch (Exception ex) { Log("spray door " + d.shop + ": " + ex.Message); }
        }
    }
    // ---- (patch_drivein) GTA 6's entrance: the game drives you in, a camera you can turn round the car, it drives you out
    void Entry(string id, float x, float y, float z, float ix, float iy, float bay)
    {
        foreach (Shop s in shops) if (s.id == id) { s.entry = new Vector3(x, y, z); s.entIn = new Vector3(ix, iy, 0f); s.bay = bay; }
    }
    Vector3 entCamPos; int entState, entCam; Shop entShop; Vehicle entVeh; float entSpd; bool entExit, entTasked, entHold, entTurned; DateTime entAt, entStill, entCool = DateTime.MinValue;
    static float HeadingOf(float dx, float dy) { return (float)(Math.Atan2(-dx, dy) * 180.0 / Math.PI); }
    void EntryCam(bool on)
    {   // beside the door, just outside it, low: the car rolls in (and out) past it
        if (!on || entShop == null || entVeh == null)
        {
            if (entCam != 0) { try { Function.Call("SET_CAM_ACTIVE", entCam, false); Function.Call("SET_CAM_PROPAGATE", entCam, false); if (shopCam == 0) Function.Call("ACTIVATE_SCRIPTED_CAMS", false, false); Function.Call("DESTROY_CAM", entCam); } catch { } entCam = 0; }
            return;
        }
        try
        {
            Vector3 c = entVeh.Position;
            if (entCam == 0)
            {
                GTA.Native.Pointer cp = typeof(int); Function.Call("CREATE_CAM", 14, cp); entCam = (int)cp; if (entCam == 0) return;
                Vector3 pos = entCamPos;      // (patch_drivein3: behind where it was taken over, on the road it came along)
                Function.Call("SET_CAM_POS", entCam, pos.X, pos.Y, pos.Z); Function.Call("SET_CAM_FOV", entCam, 55f);
                Function.Call("SET_CAM_ACTIVE", entCam, true); Function.Call("SET_CAM_PROPAGATE", entCam, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true);
            }
            Function.Call("POINT_CAM_AT_COORD", entCam, c.X, c.Y, c.Z + 0.2f);
        }
        catch (Exception ex) { Log("drive-in cam: " + ex.Message); entCam = 0; }
    }
    void EntryEnd(string why)
    {
        EntryCam(false);
        try { Ped me = Player.Character; if (me != null && me.Exists()) Function.Call("CLEAR_CHAR_TASKS", me); } catch { }      // (patch_drivein2: the AI lets go)
        try { Function.Call("SET_PLAYER_CONTROL", Player, true); } catch { }
        if (shopCam == 0) Interval = 50;      // (patch_drivein3: back to the normal tick)
        Log("drive-in: control back (" + why + ")");
        entState = 0; entShop = null; entVeh = null; entExit = false; entCool = DateTime.Now.AddSeconds(8);
    }
    void ShopLights(Shop s)
    {   // (patch_drivein3) the garage lit inside while the scene is on (IV's are dark): two warm ceiling lights over the bay
        if (s == null || s.bay <= 0f) return; bool shut = false; foreach (PDoor x in pdoors) if (x.shop == s.id) shut = true; if (!shut) return;
        for (int i = 0; i < 2; i++)
        {
            Vector3 l = s.entry + s.entIn * (s.bay + (i == 0 ? -1.6f : 1.6f)) + new Vector3(0f, 0f, 3.0f);
            try { Function.Call("DRAW_LIGHT_WITH_RANGE", l.X, l.Y, l.Z, 255, 236, 212, 1.7f, 8.5f); } catch { }
        }
    }
    PDoor EntryDoor() { if (entShop == null) return null; foreach (PDoor x in pdoors) if (x.shop == entShop.id) return x; return null; }
    void EntryGo(Ped me, Vector3 to, float speed, float stop)
    {   // (patch_drivein2) the game's AI drives his car there: real physics, the wheels turning
        try { Function.Call("TASK_CAR_DRIVE_TO_COORD", me, entVeh, to.X, to.Y, to.Z, speed, 0, 0, 0, stop, -1); } catch (Exception ex) { Log("drive-in task: " + ex.Message); }
    }
    void EntryHold(Ped me, int ms) { try { Function.Call("TASK_CAR_TEMP_ACTION", me, entVeh, 1, ms); } catch { } }
    void EntryTick(Ped me, Vehicle v, float dt)
    {
        try
        {
            if (entState == 0)
            {
                if (v == null || DateTime.Now < entCool || Mission()) return;
                foreach (Shop s in shops)
                {
                    if (s.bay <= 0f) continue;
                    Vector3 r = v.Position - s.entry; float a = r.X * s.entIn.X + r.Y * s.entIn.Y, lat = Math.Abs(r.X * s.entIn.Y - r.Y * s.entIn.X);
                    if (a < -15f || a > 1.0f || lat > 3.2f || Math.Abs(r.Z) > 4f) continue;
                    Vector3 fw = v.Direction; float face = fw.X * s.entIn.X + fw.Y * s.entIn.Y, spd = v.Speed;
                    if (face < 0.6f || spd < 0.3f || spd > 18f) continue;
                    int wl0 = 0; try { wl0 = Player.WantedLevel; } catch { }
                    if (wl0 > 0) { CopNote(s, wl0, "at the door - the AI stays out"); continue; }      // (patch_waink9) GTA 6: no shop while wanted
                    entState = 1; entShop = s; entVeh = v; entSpd = spd; entExit = false; entTasked = entHold = entTurned = false; entAt = entStill = DateTime.Now;
                    Interval = 0;      // (patch_drivein3: every frame while the scene is on - smooth cameras, steady lights)
                    { Vector3 side = new Vector3(s.entIn.Y, -s.entIn.X, 0f); entCamPos = v.Position - s.entIn * 4.5f + side * 1.3f + new Vector3(0f, 0f, 2.2f); }
                    crCar = null;      // (a test cruise hands over)
                    try { Function.Call("SET_PLAYER_CONTROL", Player, false); } catch { }
                    Log("drive-in: " + s.id + " takes the wheel (" + (-a).ToString("0.0") + " m out, " + lat.ToString("0.0") + " m aside, " + spd.ToString("0.0") + " m/s)");
                    return;
                }
                return;
            }
            if (entVeh == null || !entVeh.Exists() || entShop == null) { EntryEnd("no car"); return; }
            ShopLights(entShop);
            if (entState == 1)
            {   // rolling in: the AI drives him to the bay once the shutter is up
                try { AppDomain.CurrentDomain.SetData("VI.ShopOpen", Environment.TickCount); } catch { }      // (VIMinimap / VI HUD stay away)
                EntryCam(true);
                Vector3 bayP = entShop.entry + entShop.entIn * entShop.bay, q = entVeh.Position, r0 = q - entShop.entry;
                float a0 = r0.X * entShop.entIn.X + r0.Y * entShop.entIn.Y, left = (bayP - q).X * entShop.entIn.X + (bayP - q).Y * entShop.entIn.Y;
                PDoor pd = EntryDoor();
                if (pd != null && pd.t < 0.75f && a0 > -7f) { if (!entHold) { entHold = true; entTasked = false; EntryHold(me, 6000); Log("drive-in: waiting for the shutter"); } }
                else if (!entTasked) { entTasked = true; entHold = false; EntryGo(me, bayP, 4.5f, 0.8f); Log("drive-in: driving to the bay at " + entShop.id); }
                float spd = entVeh.Speed; if (spd > 0.4f || !entTasked) entStill = DateTime.Now;
                if ((left < 1.2f && spd < 0.7f) || left < 0.3f || (entTasked && (DateTime.Now - entStill).TotalSeconds > 3.0) || (DateTime.Now - entAt).TotalSeconds > 16)
                {
                    EntryHold(me, 600000); entState = 2; entAt = DateTime.Now;
                    Log("drive-in: in the bay at " + entShop.id + " (" + left.ToString("0.0") + " m to go, " + spd.ToString("0.0") + " m/s)");
                }
                return;
            }
            if (entState == 2)
            {   // the screen (Shops opens it once the car stands in the shop); Leave starts the way out
                if (entExit) { entState = 3; entAt = DateTime.Now; entSpd = 0f; entTasked = false; entTurned = false; try { Function.Call("DO_SCREEN_FADE_OUT", 300); } catch { } return; }
                if (atShop == null && (DateTime.Now - entAt).TotalSeconds > 3) EntryEnd("no shop");
                return;
            }
            if (entState == 3)
            {   // faded: turned to face out (standing still, unseen); the shutter rises; the AI drives him out past the door
                double t = (DateTime.Now - entAt).TotalSeconds;
                if (t < 0.45) return;
                if (!entTurned)
                {
                    entTurned = true; entVeh.Heading = HeadingOf(-entShop.entIn.X, -entShop.entIn.Y); EntryHold(me, 600000);
                    try { Function.Call("DO_SCREEN_FADE_IN", 450); } catch { }
                    Log("drive-in: turned to face out");
                }
                EntryCam(true);
                PDoor pd = EntryDoor();
                Vector3 outP = entShop.entry - entShop.entIn * 9f, r = entVeh.Position - entShop.entry;
                float a = r.X * entShop.entIn.X + r.Y * entShop.entIn.Y;
                if (!entTasked)
                {
                    if ((pd != null && pd.t < 0.85f) || t < 1.2) return;
                    entTasked = true; EntryGo(me, outP, 4.5f, 1.5f); entStill = DateTime.Now; Log("drive-in: driving out");
                }
                if (entVeh.Speed > 0.4f) entStill = DateTime.Now;
                if (a < -7.5f || (DateTime.Now - entStill).TotalSeconds > 3.0 || t > 16) EntryEnd(a < -7.5f ? "out" : "stopped on the way out");
                return;
            }
        }
        catch (Exception ex) { Log("drive-in: " + ex.Message); EntryEnd("error"); }
    }
    float orbYaw = 30f; DateTime orbInputAt = DateTime.MinValue, orbLast = DateTime.Now; bool orbMouse = true;
    void Door(string id, float x, float y, float z, float ix, float iy, float halfW, float depth)
    {
        foreach (Shop s in shops) if (s.id == id) { s.door = new Vector3(x, y, z); s.inward = new Vector3(ix, iy, 0f); s.halfW = halfW; s.depth = depth; }
    }
    void AddShop(string id, string name, string kind, float x, float y, float z) { Shop s = new Shop(); s.id = id; s.name = name; s.kind = kind; s.p = new Vector3(x, y, z); shops.Add(s); }
    void Load()
    {
        wish = new List<string>(WISH);
        try
        {
            if (!File.Exists(statePath)) return;
            bool hasL = false;
            foreach (string l in File.ReadAllLines(statePath))
            {
                string[] a = l.Split('|');
                if (a[0] == "D" && a.Length > 2) { int.TryParse(a[1], out salesDay); int.TryParse(a[2], out salesToday); }
                else if (a[0] == "W") { wish = new List<string>(); for (int i = 1; i < a.Length; i++) if (a[i].Length > 0) wish.Add(a[i]); }
                else if (a[0] == "L" && a.Length > 2) { int.TryParse(a[1], out pnsLevel); int.TryParse(a[2], out exportDone); hasL = true; }      // (patch_waink9)
            }
            if (!hasL) { exportDone = Math.Max(0, WISH.Length - wish.Count); Log("state: no progression line yet - " + exportDone + " deliveries counted from the wish list"); }
            pnsLevel = Math.Max(1, Math.Min(2, pnsLevel));
        }
        catch (Exception ex) { Log("load: " + ex.Message); }
    }
    void Save() { try { File.WriteAllText(statePath, "D|" + salesDay + "|" + salesToday + "\r\nW|" + string.Join("|", wish.ToArray()) + "\r\nL|" + pnsLevel + "|" + exportDone + "\r\n"); } catch { } }
    void Notice(string title, string text)
    {
        try { string nq0 = AppDomain.CurrentDomain.GetData("VI.NoticeQ") as string; AppDomain.CurrentDomain.SetData("VI.NoticeQ", (nq0 ?? "") + (title + "|" + text).Replace("\n", " ") + "\n"); } catch { }
        Log("notice: " + text);
    }

    // ---- profiles
    static string Key(Vehicle v) { try { return (Function.Call<string>("GET_DISPLAY_NAME_FROM_VEHICLE_MODEL", v.Model.Hash) ?? "CAR").ToUpperInvariant(); } catch { return "CAR"; } }
    static string Gxt(string key) { try { string t = Function.Call<string>("GET_STRING_FROM_TEXT_FILE", key); return t != null && t != key && t.Length > 0 && !t.StartsWith("NULL") ? t : ""; } catch { return ""; } }
    // (1209, B16 "scanning a police car shows ALL STAGES OF WANTED BY PROFILE and some stars") the card's name line is the
    // ONLY text on that card that comes from the game rather than from this script: the model's display key looked up in
    // the game's text (GET_STRING_FROM_TEXT_FILE). The sentence is in no script here, so it came from that lookup - a
    // modded or translated text file holding something else under POLICE, its ~ tokens or letters the phone's font lacks
    // drawn as symbols (a guess at the exact source: not reproduced). The emergency vehicles now get fixed names, and a
    // looked-up name that is not a plain short name (a ~ token, a | that would split the phone's card, letters past Latin,
    // longer than any car name) is not used: the key is shown instead.
    static readonly Dictionary<string, string> FIXED_NAMES = new Dictionary<string, string> {
        { "POLICE", "Police Cruiser" }, { "POLICE2", "Police Cruiser" }, { "POLICE3", "Police Cruiser" }, { "POLICE4", "Police Cruiser" },
        { "POLPAT", "Police Patriot" }, { "POLICEB", "Police Bike" }, { "NOOSE", "NOOSE Cruiser" }, { "FBI", "FIB Buffalo" },
        { "PSTOCK", "Police Stockade" }, { "NSTOCK", "NOOSE Stockade" }, { "AMBULAN", "Ambulance" }, { "FIRETRUK", "Fire Truck" },
        { "APC", "APC" }, { "ROMAN", "Roman's Taxi" }, { "ALBANY", "Roman's Taxi" },      // (w1634) rom's game name is ALBANY (vehicles.ide), ROMAN is its handling id
    };
    static string VehName(string key)
    {
        string f; if (key != null && FIXED_NAMES.TryGetValue(key, out f)) return f;
        string t = Gxt(key);
        if (t.Length > 24 || t.IndexOf('~') >= 0 || t.IndexOf('|') >= 0 || t.IndexOf('\n') >= 0) return "";
        foreach (char ch in t) if (ch > (char)0x24F || ch < (char)0x20) return "";
        return t;
    }
    // (patch_price1) each model's market value, USD - what it costs new. The prices follow it like GTA 6's own cards:
    // a stolen sale at a Pay 'n' Spray ~1.85 % (Pegassi Vitello $8,050), registering 10 % (its cost to register $43,750),
    // selling your own registered car ~8 % (Lucia's 8F Drafter $10,285), a chop shop 3 %, all by condition.
    static readonly Dictionary<string, int> MARKET = new Dictionary<string, int> {
        { "ADMIRAL", 9000 }, { "AIRTUG", 0 }, { "AKUMA", 9000 }, { "ALBANY", 30000 }, { "AMBULAN", 0 }, { "ANGEL", 18000 }, { "APC", 0 }, { "AVAN", 30000 },
        { "BANSHEE", 95000 }, { "BATI", 16000 }, { "BATI2", 16000 }, { "BENSON", 45000 }, { "BIFF", 80000 }, { "BLISTA", 14000 }, { "BOBBER", 15000 }, { "BOBCAT", 18000 },
        { "BOXVLE", 35000 }, { "BUCCNEER", 14000 }, { "BUFFALO", 36000 }, { "BULLET", 155000 }, { "BURRITO", 26000 }, { "BURRITO2", 26000 }, { "BUS", 60000 }, { "CABBY", 14000 },
        { "CADDY", 30000 }, { "CAVCADE", 60000 }, { "CHAV", 18000 }, { "COGNONTI", 240000 }, { "COMET", 105000 }, { "CONTENDER", 42000 }, { "COQUETTE", 70000 }, { "DAEMON", 15000 },
        { "DF8", 30000 }, { "DIABO", 22000 }, { "DILANTE", 24000 }, { "DOUBLE", 17000 }, { "DOUBLE2", 17000 }, { "DUKES", 32000 }, { "EMPEROR", 7000 }, { "EMPEROR2", 3500 },
        { "ESPERNTO", 4500 }, { "F620", 180000 }, { "FACTION", 14000 }, { "FAGGIO", 3000 }, { "FBI", 0 }, { "FELTZER", 110000 }, { "FEROCI", 22000 }, { "FEROCI2", 20000 },
        { "FIRETRUK", 0 }, { "FLATBED", 60000 }, { "FORK", 25000 }, { "FORTUNE", 16000 }, { "FUTO", 12000 }, { "FXT", 45000 }, { "GBURRITO", 22000 }, { "HABANRO", 38000 },
        { "HAKUCH", 18000 }, { "HAKUCH2", 18000 }, { "HAKUMAI", 18000 }, { "HELLFURY", 25000 }, { "HEXER", 20000 }, { "HUNT", 90000 }, { "INFERNUS", 430000 }, { "INGOT", 10000 },
        { "INNOV", 22000 }, { "INTRUD", 22000 }, { "LANSTALK", 55000 }, { "LIMO2", 120000 }, { "LOKUS", 65000 }, { "LYCAN", 14000 }, { "MANANA", 18000 }, { "MARBELLA", 5000 },
        { "MERIT", 14000 }, { "MINVAN", 22000 }, { "MOONB", 20000 }, { "MRTASTY", 30000 }, { "MULE", 40000 }, { "NIGHTBL", 20000 }, { "NOOSE", 0 }, { "NRG900", 14000 },
        { "NSTOCK", 0 }, { "ORACLE", 65000 }, { "PACKER", 110000 }, { "PATRIOT", 65000 }, { "PBUS", 80000 }, { "PCJ", 11000 }, { "PEREN", 8000 }, { "PEREN2", 8000 },
        { "PEYOTE", 45000 }, { "PHANTOM", 120000 }, { "PINCLE", 24000 }, { "PMP600", 40000 }, { "POLICE", 0 }, { "POLICE2", 0 }, { "POLICE3", 0 }, { "POLICE4", 0 },
        { "POLICEB", 0 }, { "POLPAT", 0 }, { "PONY", 25000 }, { "PREMIER", 18000 }, { "PRES", 40000 }, { "PRIMO", 14000 }, { "PSTOCK", 0 }, { "RANCHER", 16000 },
        { "REBLA", 55000 }, { "REGINA", 6000 }, { "REVENANT", 18000 }, { "RHAPSODY", 10000 }, { "RIPLEY", 0 }, { "ROMERO", 35000 }, { "RUINER", 22000 }, { "SABRE", 15000 },
        { "SABRE2", 28000 }, { "SABREGT", 28000 }, { "SANCHEZ", 7000 }, { "SCHAFTE2", 95000 }, { "SCHAFTE3", 70000 }, { "SCHAFTER", 60000 }, { "SENTINEL", 45000 }, { "SERRANO", 55000 },
        { "SLAMVAN", 40000 }, { "SOLAIR", 12000 }, { "SPEEDO", 28000 }, { "STALION", 25000 }, { "STEED", 24000 }, { "STOCK", 150000 }, { "STRATUM", 16000 }, { "STRETCH", 150000 },
        { "SULTAN", 26000 }, { "SULTANRS", 60000 }, { "SUPER", 220000 }, { "SUPERD", 300000 }, { "SUPERD2", 300000 }, { "TAMPA", 22000 }, { "TAXI", 15000 }, { "TAXI2", 15000 },
        { "TOWTRUCK", 60000 }, { "TRUSH", 140000 }, { "TURISMO", 240000 }, { "URANUS", 9000 }, { "VADER", 12000 }, { "VIGERO", 20000 }, { "VIGERO2", 6000 }, { "VINCENT", 14000 },
        { "VIRGO", 18000 }, { "VOODOO", 15000 }, { "WASHINGTON", 32000 }, { "WAYFAR", 18000 }, { "WILARD", 8000 }, { "WOLFS", 14000 }, { "YANKEE", 60000 }, { "YANKEE2", 60000 },
        { "ZOMB", 16000 },
    };
    static int Market(string key)
    {
        int m; if (key != null && MARKET.TryGetValue(key, out m)) return m;
        int[] cv; if (key != null && CAR.TryGetValue(key, out cv)) return cv[1] * 30;
        return 15000;
    }
    static int RegFee(string key) { int m = Market(key); return m <= 0 ? 0 : (int)Math.Round(Math.Max(750.0, m * 0.10) / 250.0) * 250; }
    Prof P(Vehicle v)
    {
        if (v == null) return null;
        int mh0 = 0; try { mh0 = v.Model.Hash; } catch { }
        for (int i = 0; i < profs.Count; i++)
        {   // (patch_entry7) the game reuses a gone car's handle (wk1: a NOOSE car got a SULTANRS profile) - the model must match too
            Prof q = profs[i]; if (q.v != v) continue;
            if (q.model != 0 && mh0 != 0 && q.model != mh0) { profs.RemoveAt(i); break; }
            q.seen = DateTime.Now; return q;
        }
        Prof p = new Prof(); p.v = v; p.seen = DateTime.Now;
        try { p.model = v.Model.Hash; } catch { }
        p.key = Key(v);
        int[] cv; if (!CAR.TryGetValue(p.key, out cv)) { cv = new[] { 1, 500 }; try { if (Function.Call<bool>("IS_THIS_MODEL_A_BIKE", p.model)) cv = new[] { 8, 900 }; } catch { } }
        p.clsIdx = cv[0]; p.cls = CLS[cv[0]];
        p.value = cv[1] <= 0 ? 0 : (int)(cv[1] * (0.85 + rnd.NextDouble() * 0.3) / 5) * 5;
        p.maker = MAKER.ContainsKey(p.key) ? MAKER[p.key] : "";
        string nm = VehName(p.key); if (nm.Length == 0) nm = p.key;
        if (p.maker.Length > 0 && nm.StartsWith(p.maker + " ", StringComparison.OrdinalIgnoreCase)) nm = nm.Substring(p.maker.Length + 1);
        p.name = nm;
        bool cop = cv[0] == 12; double r = rnd.NextDouble(); int val = cv[1], mk = Market(p.key);
        // (patch_entry6) trackers by quality - the dearer the car, the better its tracker (GTA 6: "High-end vehicles are often
        // fitted with advanced trackers"); military vehicles a military one ("Cops will always be able to locate it")
        if (MIL.Contains(p.key)) p.tracker = 3;
        else if (cop) p.tracker = 2;
        else if (mk >= 150000) p.tracker = r < 0.80 ? 2 : r < 0.98 ? 1 : 0;
        else if (mk >= 60000) p.tracker = r < 0.50 ? 2 : r < 0.90 ? 1 : 0;
        else if (mk >= 30000) p.tracker = r < 0.15 ? 2 : r < 0.60 ? 1 : 0;
        else if (mk >= 15000) p.tracker = r < 0.03 ? 2 : r < 0.33 ? 1 : 0;
        else p.tracker = r < 0.08 ? 1 : 0;
        double ra = rnd.NextDouble(); p.alarm = mk >= 60000 ? (ra < 0.85 ? 1 : 0) : mk >= 30000 ? (ra < 0.6 ? 1 : 0) : mk >= 15000 ? (ra < 0.35 ? 1 : 0) : (ra < 0.12 ? 1 : 0);
        int lk = 0; try { GTA.Native.Pointer ptr = typeof(int); Function.Call("GET_CAR_DOOR_LOCK_STATUS", v, ptr); lk = ptr; } catch { }
        double rk = rnd.NextDouble();      // keyless: supercars always, high-end mostly, upper-middle sometimes
        p.access = cv[0] == 7 || (mk >= 60000 && rk < 0.75) || (mk >= 30000 && rk < 0.25) ? 2 : lk > 1 ? 1 : (rnd.NextDouble() < 0.7 ? 1 : 0);
        p.needHot = p.access == 1 || (p.access == 0 && rnd.NextDouble() < 0.5);      // GTA 6: "If the engine isn't running, you might need to hotwire it"
        int seats = 4; try { GTA.Native.Pointer ps = typeof(int); Function.Call("GET_MAXIMUM_NUMBER_OF_PASSENGERS", v, ps); seats = (int)ps + 1; } catch { }
        p.reg = cop ? 0 : RegFee(p.key);      // (patch_price1: 10 % of the market value; VIGarage charges the same)
        profs.Add(p);
        if (profs.Count > 160) profs.RemoveAll(delegate (Prof q) { bool gone = true; try { gone = q.v == null || !q.v.Exists(); } catch { } return gone || (DateTime.Now - q.seen).TotalMinutes > 20; });
        return p;
    }
    static int Health(Vehicle v) { try { return Math.Max(0, Math.Min(1000, v.Health)); } catch { return 1000; } }
    static int CondIdx(Vehicle v) { int h = Health(v); return h >= 950 ? 0 : h >= 750 ? 1 : h >= 450 ? 2 : 3; }
    static readonly string[] COND = { "PERFECT", "GOOD", "DAMAGED", "WRECKED" };
    // GTA 6's stats card (patch_shop6; gen_stats.py from IV's handling.dat): speed, acceleration, asphalt handling, off-road
    // handling, strength (x 10) and the off-road / asphalt ratings
    static readonly Dictionary<string, int[]> STATS = new Dictionary<string, int[]> {
// <STATS>
        { "ADMIRAL", new[] { 42, 38, 42, 24, 35, 335, 403 } },
        { "AIRTUG", new[] { 42, 15, 38, 11, 27, 221, 307 } },
        { "AKUMA", new[] { 50, 100, 85, 41, 0, 519, 738 } },
        { "ALBANY", new[] { 62, 33, 58, 16, 38, 351, 497 } },
        { "AMBULAN", new[] { 42, 33, 38, 55, 50, 455, 384 } },
        { "ANGEL", new[] { 29, 71, 66, 18, 0, 313, 516 } },
        { "APC", new[] { 0, 0, 34, 54, 100, 338, 136 } },
        { "AVAN", new[] { 8, 7, 27, 31, 87, 280, 166 } },
        { "BANSHEE", new[] { 67, 83, 73, 18, 27, 475, 719 } },
        { "BATI", new[] { 50, 100, 89, 50, 0, 550, 747 } },
        { "BATI2", new[] { 50, 100, 89, 50, 0, 550, 747 } },
        { "BENSON", new[] { 21, 1, 22, 5, 93, 212, 181 } },
        { "BIFF", new[] { 17, 0, 22, 54, 90, 365, 160 } },
        { "BLISTA", new[] { 31, 57, 69, 12, 13, 281, 484 } },
        { "BOBBER", new[] { 29, 82, 66, 42, 0, 427, 554 } },
        { "BOBCAT", new[] { 32, 5, 42, 29, 57, 280, 264 } },
        { "BOXVLE", new[] { 17, 17, 15, 7, 60, 195, 185 } },
        { "BUCCNEER", new[] { 40, 49, 41, 22, 32, 346, 429 } },
        { "BUFFALO", new[] { 54, 61, 54, 23, 35, 418, 554 } },
        { "BULLET", new[] { 61, 66, 69, 23, 30, 442, 634 } },
        { "BURRITO", new[] { 33, 27, 31, 10, 50, 260, 313 } },
        { "BURRITO2", new[] { 38, 14, 42, 39, 66, 367, 320 } },
        { "BUS", new[] { 38, 1, 26, 26, 93, 328, 249 } },
        { "CABBY", new[] { 52, 19, 42, 17, 47, 306, 378 } },
        { "CADDY", new[] { 0, 100, 42, 11, 0, 289, 455 } },
        { "CAVCADE", new[] { 38, 18, 34, 41, 63, 378, 313 } },
        { "CHAV", new[] { 42, 31, 46, 11, 27, 261, 383 } },
        { "COGNONTI", new[] { 56, 22, 38, 9, 53, 306, 396 } },
        { "COMET", new[] { 58, 69, 66, 27, 29, 456, 625 } },
        { "CONTENDER", new[] { 42, 64, 48, 22, 32, 393, 508 } },
        { "COQUETTE", new[] { 65, 82, 62, 19, 28, 475, 683 } },
        { "DAEMON", new[] { 29, 88, 66, 18, 0, 353, 573 } },
        { "DF8", new[] { 57, 35, 46, 29, 41, 392, 455 } },
        { "DIABO", new[] { 29, 82, 66, 42, 0, 427, 554 } },
        { "DILANTE", new[] { 53, 14, 53, 27, 48, 336, 392 } },
        { "DOUBLE", new[] { 50, 100, 69, 45, 0, 532, 699 } },
        { "DOUBLE2", new[] { 58, 100, 69, 45, 0, 553, 728 } },
        { "DUKES", new[] { 46, 53, 46, 12, 35, 343, 479 } },
        { "EMPEROR", new[] { 40, 29, 56, 29, 32, 323, 399 } },
        { "EMPEROR2", new[] { 33, 23, 31, 22, 43, 283, 296 } },
        { "ESPERNTO", new[] { 25, 24, 42, 20, 32, 242, 294 } },
        { "F620", new[] { 67, 59, 54, 10, 37, 404, 593 } },
        { "FACTION", new[] { 46, 55, 54, 39, 32, 437, 503 } },
        { "FAGGIO", new[] { 0, 55, 73, 32, 0, 252, 377 } },
        { "FBI", new[] { 49, 42, 42, 24, 35, 363, 442 } },
        { "FELTZER", new[] { 50, 55, 50, 9, 27, 333, 505 } },
        { "FEROCI", new[] { 48, 31, 46, 11, 35, 289, 409 } },
        { "FEROCI2", new[] { 48, 31, 46, 11, 35, 289, 409 } },
        { "FIRETRUK", new[] { 42, 10, 15, 30, 93, 374, 266 } },
        { "FLATBED", new[] { 8, 1, 58, 45, 84, 307, 220 } },
        { "FORK", new[] { 0, 100, 19, 5, 0, 268, 397 } },
        { "FORTUNE", new[] { 55, 43, 42, 30, 35, 401, 465 } },
        { "FUTO", new[] { 42, 55, 32, 27, 32, 385, 433 } },
        { "FXT", new[] { 38, 18, 66, 23, 63, 315, 391 } },
        { "GBURRITO", new[] { 33, 27, 31, 10, 50, 260, 313 } },
        { "HABANRO", new[] { 43, 18, 31, 66, 47, 456, 316 } },
        { "HAKUCH", new[] { 50, 100, 69, 45, 0, 532, 699 } },
        { "HAKUCH2", new[] { 58, 100, 69, 45, 0, 553, 728 } },
        { "HAKUMAI", new[] { 38, 31, 46, 11, 35, 262, 372 } },
        { "HELLFURY", new[] { 29, 82, 58, 41, 0, 423, 534 } },
        { "HEXER", new[] { 29, 82, 77, 46, 0, 440, 583 } },
        { "HUNT", new[] { 46, 37, 38, 50, 56, 465, 412 } },
        { "INFERNUS", new[] { 62, 68, 91, 33, 35, 494, 701 } },
        { "INGOT", new[] { 33, 28, 42, 10, 32, 237, 337 } },
        { "INNOV", new[] { 29, 82, 66, 44, 0, 432, 554 } },
        { "INTRUD", new[] { 50, 50, 58, 16, 50, 382, 520 } },
        { "LANSTALK", new[] { 38, 15, 31, 41, 57, 360, 287 } },
        { "LIMO2", new[] { 42, 20, 15, 20, 50, 300, 280 } },
        { "LOKUS", new[] { 46, 28, 42, 19, 40, 311, 384 } },
        { "LYCAN", new[] { 29, 82, 66, 44, 0, 432, 554 } },
        { "MANANA", new[] { 42, 38, 38, 14, 35, 301, 393 } },
        { "MARBELLA", new[] { 37, 30, 34, 9, 43, 262, 342 } },
        { "MERIT", new[] { 42, 27, 43, 26, 39, 320, 366 } },
        { "MINVAN", new[] { 33, 18, 37, 22, 47, 278, 297 } },
        { "MOONB", new[] { 33, 14, 27, 21, 50, 267, 258 } },
        { "MRTASTY", new[] { 17, 8, 11, 44, 57, 301, 145 } },
        { "MULE", new[] { 8, 2, 26, 20, 81, 217, 143 } },
        { "NIGHTBL		VEH@BIKE_FREEWAY", new[] { 29, 82, 66, 42, 0, 427, 554 } },
        { "NOOSE", new[] { 58, 53, 55, 26, 35, 420, 546 } },
        { "NRG900", new[] { 50, 100, 89, 50, 0, 550, 747 } },
        { "NSTOCK", new[] { 25, 1, 27, 51, 95, 387, 205 } },
        { "ORACLE", new[] { 50, 38, 39, 17, 41, 340, 426 } },
        { "PACKER", new[] { 12, 0, 26, 31, 100, 291, 160 } },
        { "PATRIOT", new[] { 42, 25, 34, 67, 68, 502, 352 } },
        { "PBUS", new[] { 42, 10, 19, 61, 93, 484, 276 } },
        { "PCJ", new[] { 42, 100, 66, 44, 0, 507, 660 } },
        { "PEREN", new[] { 35, 19, 42, 17, 47, 265, 319 } },
        { "PEREN2", new[] { 35, 19, 42, 17, 47, 265, 319 } },
        { "PEYOTE", new[] { 38, 49, 42, 34, 35, 388, 427 } },
        { "PHANTOM", new[] { 38, 3, 42, 34, 100, 369, 296 } },
        { "PINCLE", new[] { 42, 42, 42, 24, 29, 335, 412 } },
        { "PMP600", new[] { 50, 47, 39, 16, 39, 356, 454 } },
        { "POLICE", new[] { 50, 49, 54, 25, 35, 388, 500 } },
        { "POLICE2", new[] { 50, 49, 54, 28, 35, 397, 500 } },
        { "POLICE3", new[] { 49, 42, 42, 24, 35, 363, 442 } },
        { "POLICE4", new[] { 58, 60, 64, 17, 45, 422, 597 } },
        { "POLICEB", new[] { 33, 88, 77, 46, 0, 464, 616 } },
        { "POLPAT", new[] { 38, 18, 34, 41, 63, 378, 313 } },
        { "PONY", new[] { 21, 14, 27, 28, 50, 258, 213 } },
        { "PREMIER", new[] { 33, 49, 50, 23, 35, 338, 432 } },
        { "PRES", new[] { 50, 33, 41, 21, 45, 349, 414 } },
        { "PRIMO", new[] { 42, 27, 31, 19, 35, 289, 334 } },
        { "PSTOCK", new[] { 25, 1, 27, 51, 95, 387, 205 } },
        { "RANCHER", new[] { 32, 15, 46, 35, 63, 334, 309 } },
        { "REBLA", new[] { 42, 24, 58, 36, 50, 365, 400 } },
        { "REGINA", new[] { 32, 28, 42, 0, 32, 200, 334 } },
        { "REVENANT", new[] { 33, 100, 66, 29, 0, 434, 631 } },
        { "RHAPSODY", new[] { 33, 31, 46, 26, 27, 293, 353 } },
        { "RIPLEY", new[] { 0, 7, 53, 24, 100, 252, 210 } },
        { "ROMERO", new[] { 25, 16, 31, 20, 54, 253, 245 } },
        { "RUINER", new[] { 42, 57, 48, 22, 35, 376, 482 } },
        { "SABRE", new[] { 38, 49, 42, 34, 35, 388, 427 } },
        { "SABRE2", new[] { 33, 27, 31, 40, 50, 365, 312 } },
        { "SABREGT", new[] { 42, 64, 48, 22, 32, 393, 508 } },
        { "SANCHEZ", new[] { 33, 82, 62, 48, 0, 455, 559 } },
        { "SCHAFTE2", new[] { 75, 35, 50, 26, 41, 428, 530 } },
        { "SCHAFTE3", new[] { 75, 35, 50, 26, 41, 428, 530 } },
        { "SCHAFTER", new[] { 75, 35, 50, 26, 41, 428, 530 } },
        { "SENTINEL", new[] { 56, 31, 42, 6, 34, 288, 427 } },
        { "SERRANO", new[] { 46, 39, 43, 44, 57, 451, 433 } },
        { "SLAMVAN", new[] { 29, 33, 38, 16, 50, 288, 340 } },
        { "SOLAIR", new[] { 32, 28, 42, 0, 32, 200, 334 } },
        { "SPEEDO", new[] { 29, 17, 31, 32, 50, 304, 264 } },
        { "STALION", new[] { 58, 48, 47, 25, 37, 409, 508 } },
        { "STEED", new[] { 8, 2, 30, 32, 100, 290, 162 } },
        { "STOCK", new[] { 25, 1, 27, 51, 95, 387, 205 } },
        { "STRATUM", new[] { 41, 28, 42, 10, 32, 256, 363 } },
        { "STRETCH", new[] { 42, 20, 15, 20, 50, 300, 280 } },
        { "SULTAN", new[] { 57, 35, 46, 29, 41, 392, 455 } },
        { "SULTANRS", new[] { 50, 49, 54, 25, 35, 388, 500 } },
        { "SUPER", new[] { 67, 59, 54, 10, 37, 404, 593 } },
        { "SUPERD", new[] { 58, 50, 54, 25, 50, 433, 538 } },
        { "SUPERD2", new[] { 58, 50, 54, 25, 50, 433, 538 } },
        { "TAMPA", new[] { 46, 57, 54, 23, 35, 388, 512 } },
        { "TAXI", new[] { 42, 38, 42, 24, 35, 335, 403 } },
        { "TAXI2", new[] { 38, 27, 38, 21, 35, 288, 339 } },
        { "TOWTRUCK", new[] { 29, 20, 34, 21, 50, 273, 285 } },
        { "TRUSH", new[] { 10, 0, 22, 30, 87, 262, 136 } },
        { "TURISMO", new[] { 66, 64, 66, 19, 30, 436, 635 } },
        { "URANUS", new[] { 50, 40, 34, 8, 32, 301, 416 } },
        { "VADER", new[] { 53, 100, 77, 48, 0, 550, 730 } },
        { "VIGERO", new[] { 42, 49, 42, 21, 35, 354, 442 } },
        { "VIGERO2", new[] { 38, 34, 34, 20, 43, 313, 357 } },
        { "VINCENT", new[] { 33, 40, 46, 19, 31, 298, 389 } },
        { "VIRGO", new[] { 31, 29, 38, 21, 39, 282, 323 } },
        { "VOODOO", new[] { 38, 26, 34, 14, 18, 232, 316 } },
        { "WASHINGTON", new[] { 48, 22, 49, 20, 45, 314, 390 } },
        { "WAYFAR", new[] { 29, 71, 66, 18, 0, 313, 516 } },
        { "WILARD", new[] { 56, 39, 52, 9, 37, 324, 480 } },
        { "WOLFS", new[] { 29, 88, 66, 28, 0, 388, 573 } },
        { "YANKEE", new[] { 29, 0, 38, 35, 93, 334, 244 } },
        { "YANKEE2", new[] { 33, 25, 38, 35, 68, 370, 333 } },
        { "ZOMB", new[] { 29, 82, 66, 42, 0, 427, 554 } },
        // </STATS>
    };
    static readonly double[] COND_K = { 1.0, 0.85, 0.6, 0.3 };
    bool IsMine(Vehicle v)
    {
        try { Vehicle[] m = AppDomain.CurrentDomain.GetData("VI.GarageMine") as Vehicle[]; if (m != null) foreach (Vehicle x in m) if (x != null && x == v) return true; } catch { }
        return false;
    }
    int Tracker(Prof p) { if (p == null) return 0; foreach (Vehicle c in cleared) if (c == p.v) return 0; if (Story(p)) return 0; return IsMine(p.v) ? 0 : p.tracker; }
    // (1209, P17 "Roman's car is flagged as stolen after the mission") story vehicles have no tracker: Roman's taxi (model
    // "rom", display name ROMAN - not in the price list, so it rolled a 1-in-3 tracker like any $15,000 car), and any car the
    // game had marked as a mission car while he drove it - once the mission ended the flag went and the tracker came on
    static readonly List<string> STORY_KEYS = new List<string> { "ROMAN", "ALBANY" };      // (w1634: the test parked "a ALBANY" - rom's game name; ROMAN never matched, the taxi kept its tracker. Only rom is ALBANY in IV)
    readonly List<Vehicle> story = new List<Vehicle>();
    bool Story(Prof p)
    {
        if (p == null) return false;
        if (STORY_KEYS.Contains(p.key)) return true;
        foreach (Vehicle c in story) if (c == p.v) return true;
        return false;
    }
    void StoryMark(Vehicle v)
    {   // remembered for the session (the game reuses handles: P() drops a profile whose model changed, the list is capped)
        if (v == null || story.Contains(v) || !MissionCar(v)) return;
        story.Add(v); if (story.Count > 30) story.RemoveAt(0);
        Log("story vehicle: " + Key(v) + " is a mission car - no tracker, not recognised, for this session");
    }
    string Buyer(Prof p, int tr)
    {
        if (p.v != null && IsMine(p.v)) return p.clsIdx == 12 ? "NONE" : "PAY 'N' SPRAY";      // (patch_audit2: his registered car)
        if (p.clsIdx == 12 || tr == 3) return "NONE";      // (patch_waink9: military - nobody)
        if (wish.Contains(p.key)) return "EXOTIC EXPORTS";
        if (tr == 2) return pnsLevel >= 2 ? "EXOTIC EXPORTS" : "NONE";      // (patch_waink9: from level 2 Randy pays the most for these)
        return tr == 0 && p.value < 1200 ? "CHOP SHOP" : "PAY 'N' SPRAY";
    }
    static string BuyerKind(string b) { return b == "EXOTIC EXPORTS" ? "export" : b == "CHOP SHOP" ? "chop" : "pns"; }      // (the card shows what its best buyer pays)
    int SellPrice(Prof p, string kind)
    {
        double k = COND_K[CondIdx(p.v)] * (p.tripped ? 0.9 : 1.0);      // (a smashed window costs 10 %)
        if (kind == "export")
        {   // (patch_waink9) Randy: the wish list at its premium; tracked vehicles at the Pay 'n' Spray's price + 15 % (standard) / + 35 % (advanced)
            if (wish.Contains(p.key)) return (int)((30000 + p.value) * k / 50) * 50;
            int tr = Tracker(p); double up = tr == 1 ? 1.15 : tr == 2 ? 1.35 : 0.0;
            return up <= 0.0 ? 0 : (int)(Math.Max(100.0, Market(p.key) * 0.0185) * k * up / 25) * 25;
        }
        if (kind == "chop") return (int)(Math.Max(250.0, Market(p.key) * 0.03) * k / 25) * 25;      // (patch_price1)
        return (int)(Math.Max(100.0, Market(p.key) * 0.0185) * k / 25) * 25;
    }
    string ParkBlock(Vehicle v)
    {   // (patch_waink11) GTA 6: "This vehicle contains an advanced tracker and can't be parked." - null = it may be parked
        try
        {
            if (!wkOn || !wkTrackers || v == null || !v.Exists() || IsMine(v)) return null;      // (opt)
            Prof p = P(v); int tr = Tracker(p);
            if (tr < 2) return null;      // none / standard (our progression starts where GTA 6 lets you save standard trackers)
            Log("park refused: " + p.key + " (tracker " + tr + ")");
            return tr == 3 ? "This vehicle has a military tracker installed and can't be parked." : "This vehicle contains an advanced tracker and can't be parked.";
        }
        catch { return null; }
    }
    string ProfileString(Vehicle v)
    {
        try
        {
            if (v == null || !v.Exists()) return "";
            if (!wkOn) { string pk = Key(v), pn = VehName(pk); return (MAKER.ContainsKey(pk) ? MAKER[pk] : "") + "|" + (pn.Length > 0 ? pn : pk) + "||1|LOCKED|NONE|NONE|0|0|GOOD|-|" + pk; }      // (opt) off: iFruit's own plain facts
            Prof p = P(v); int tr = Tracker(p); bool mine = IsMine(v);
            string[] acc = { "UNLOCKED", "LOCKED", "KEY CLONER" }, trs = { "NONE", "STANDARD", "ADVANCED", "MILITARY" };
            int scanned = 0, total = 0; Scanned(p.key, p.clsIdx, out scanned, out total);
            return p.maker + "|" + p.name + "|" + p.cls + " " + scanned + " / " + total + "|" + p.clsIdx + "|" + (mine ? "YOURS" : p.cloned ? "CLONED" : acc[p.access]) + "|" + (p.alarm == 1 ? "ALARMED" : "NONE") + "|" + trs[tr]
                + "|" + (p.clsIdx == 12 || Buyer(p, tr) == "NONE" ? 0 : mine ? StoredPrice(p.key, Health(v)) : SellPrice(p, BuyerKind(Buyer(p, tr)))) + "|" + (mine ? 0 : p.reg) + "|" + COND[CondIdx(v)] + "|" + Buyer(p, tr) + "|" + p.key;      // (patch_audit2)
        }
        catch (Exception ex) { Log("profile: " + ex.Message); return ""; }
    }
    // the scanned checklist: iFruit writes scripts\iFruitWaink.txt (one model key per line); totals from the class table
    DateTime scanRead = DateTime.MinValue; readonly List<string> scannedSet = new List<string>();
    void Scanned(string key, int cls, out int have, out int total)
    {
        if ((DateTime.Now - scanRead).TotalSeconds > 2)
        {
            scanRead = DateTime.Now; scannedSet.Clear();
            try { string f = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "scripts\\iFruitWaink.txt"); if (File.Exists(f)) foreach (string l in File.ReadAllLines(f)) { string t = l.Trim().ToUpperInvariant(); if (t.Length > 0 && !scannedSet.Contains(t)) scannedSet.Add(t); } } catch { }
        }
        have = 0; total = 0;
        foreach (KeyValuePair<string, int[]> kv in CAR) if (kv.Value[0] == cls) { total++; if (scannedSet.Contains(kv.Key)) have++; }
        if (!scannedSet.Contains(key) && CAR.ContainsKey(key)) have++;      // (this one counts the moment it is scanned)
        have = Math.Min(have, total);
    }

    // ---- the tick
    // (opt 2026-12-03) the in-game options (VIOptions: hold V / pad Back, OPTIONS) write scripts\VIWaink.ini: it is read
    // again within 2 s of a change (its write time); Enabled=0 cleans up and the script rests until Enabled=1
    string optIni; DateTime optStamp; int optAt;
    DateTime OptStampNow() { try { if (Disk.Same(optIni, optStamp)) return optStamp; return File.Exists(optIni) ? File.GetLastWriteTimeUtc(optIni) : DateTime.MinValue; } catch { return optStamp; } }
    void OptInit() { optIni = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"scripts\VIWaink.ini"); optStamp = OptStampNow(); optAt = Environment.TickCount; }
    bool OptChanged()
    {
        int t = Environment.TickCount; if (unchecked(t - optAt) < 2000) return false; optAt = t;
        DateTime st = OptStampNow(); if (st == optStamp) return false; optStamp = st; return true;
    }
    bool wkOn = true, wkBreakIns = true, wkTrackers = true, wkShops = true, wkShopLights = true;      // (1.2: ShopLights)      // (opt) Enabled, BreakIns, Trackers, Shops (EasyMinigames: EasyMg)
    void LoadIni()
    {
        try
        {
            if (File.Exists(optIni)) foreach (string ln in File.ReadAllLines(optIni))
            {
                string[] kv = ln.Split('='); if (kv.Length != 2) continue; string k = kv[0].Trim().ToLowerInvariant(), v = kv[1].Split(';')[0].Trim().ToLowerInvariant();
                bool bv = v == "1" || v == "true" || v == "on";
                if (k == "enabled") wkOn = bv;
                if (k == "breakins") wkBreakIns = bv;
                if (k == "trackers") wkTrackers = bv;
                if (k == "shops") wkShops = bv;
                if (k == "shoplights") wkShopLights = bv;
            }
        }
        catch { optStamp = DateTime.MinValue; }
    }
    void OptApply(Ped me)
    {
        bool was = wkOn, wasT = wkTrackers, wasB = wkBreakIns, wasS = wkShops; LoadIni();
        if (was && !wkOn)
        {
            TrackersOff(); BreakOff(me); ShopsOff();
            Interval = 250; Log("switched off in the options"); return;
        }
        if (!was && wkOn) { Interval = 50; lastTick = DateTime.Now; Log("switched on in the options"); }
        if (!wkOn) return;
        if (wasT && !wkTrackers) TrackersOff();
        if (wasB && !wkBreakIns) BreakOff(me);
        if (wasS && !wkShops) ShopsOff();
        if (!was || wasT != wkTrackers || wasB != wkBreakIns || wasS != wkShops) Log("options: break-ins " + wkBreakIns + ", trackers " + wkTrackers + ", shops " + wkShops);
    }
    void TrackersOff()
    {   // (opt) the tracker icon off the HUD, no ping or recognition to come
        Publish(0, 0f, false); trVeh = null; trTier = 0; trBar = 0f; trStill = 0f; rcVeh = null; rcNear = 0f;
    }
    void BreakOff(Ped me)
    {   // (opt) a break-in / mini-game stopped (his control back; in the seat the engine is his), our locked doors back to
        // IV's own breakable lock, no alarm still to go off
        if ((mgKind == 3 || mgKind == 4) && mgCar != null) { try { P(mgCar).hotDone = true; } catch { } Engine(mgCar, true); }
        if (bkSt != 0 || mgKind != 0) BkEnd(me, true);
        FastTick(false);
        foreach (Prof q in profs) { RetireSeal(q); if (!q.entrySeal) q.lockSet=-1; }
        tripCar = null; tripAt = DateTime.MinValue; witnessAt = DateTime.MinValue; seatCar = null;
        if (heldCar != null) { try { if (heldCar.Exists()) heldCar.FreezePosition = false; } catch { } heldCar = null; }
    }
    void ShopsOff()
    {   // (opt) the drive-in and the shop screen ended (control, camera, fade back), our shutters gone and the map's own
        // back, the map icons gone, IV's own respray garages back on
        if (entState == 3) { try { Function.Call("DO_SCREEN_FADE_IN", 300); } catch { } }
        if (entState != 0) EntryEnd("switched off in the options");
        atShop = null; shopShown = false; shopVeh = null;
        Menu(null);
        try { AppDomain.CurrentDomain.SetData("VI.Waink.ShopCmd", null); } catch { }
        foreach (PDoor d in pdoors)
        {
            try
            {
                if (d.made && d.obj != 0) { GTA.Native.Pointer op = typeof(int); op.Value = d.obj; Function.Call("DELETE_OBJECT", op); }
                d.obj = 0; d.made = false; d.t = 0f; d.wantUntil = DateTime.MinValue;
                if (d.hash != 0)
                {
                    Function.Call("SET_VISIBILITY_OF_CLOSEST_OBJECT_OF_TYPE", d.pos.X, d.pos.Y, d.pos.Z, 0.5f, d.hash, true);
                    Function.Call("SET_USES_COLLISION_OF_CLOSEST_OBJECT_OF_TYPE", d.pos.X, d.pos.Y, d.pos.Z, 0.5f, d.hash, true);
                }
            }
            catch { }
        }
        foreach (Shop s in shops) { if (s.blipH > 0) { try { Function.Call("REMOVE_BLIP", s.blipH); } catch { } } s.blipH = 0; s.mark = 0; s.copNote = false; }
        try { AppDomain d2 = AppDomain.CurrentDomain; d2.SetData("VI.Waink.ShopPos", null); d2.SetData("VI.Waink.ShopMark", null); d2.SetData("VI.Waink.Wish", null); } catch { }
        if (noResp == 1) { try { Function.Call("SET_NO_RESPRAYS", false); } catch { } Log("IV's respray garages back on"); }
        noResp = -1; fenceSig = "";
    }
    void OnTick(object sender, EventArgs e)
    {
        DateTime now = DateTime.Now; float dt = (float)Math.Min(0.25, (now - lastTick).TotalSeconds); lastTick = now;
        Ped me = Player.Character; if (me == null || !me.Exists()) return;
        Vehicle v = null; try { if (me.isInVehicle() && me.CurrentVehicle.GetPedOnSeat(VehicleSeat.Driver) == me) v = me.CurrentVehicle; } catch { }
        if (OptChanged()) OptApply(me);      // (opt)
        if (!wkOn) return;
        int pm = DateTime.Now < dbgUntil ? dbgMask : 0;      // (patch_waink12, tests: "pause <mask> <s>")
        if (pm == 0 && dbgMask != 0) { Log("test: pause " + dbgMask + " over"); dbgMask = 0; }
        if ((pm & 1) == 0 && wkTrackers) try { Trackers(me, v, dt); } catch (Exception ex) { Log("tracker: " + ex.Message); }
        if ((pm & 2) == 0 && wkShops) try { Shops(me, v); } catch (Exception ex) { Log("shop: " + ex.Message); }
        if (repairAt != DateTime.MinValue) try { RepairTick(); } catch (Exception ex) { Log("repair tick: " + ex.Message); repairAt = DateTime.MinValue; }
        if ((pm & 4) == 0) try { Rules(me, v); } catch (Exception ex) { Log("rules: " + ex.Message); }      // (patch_waink9)
        if ((pm & 8) == 0 && wkShops) PDoors(me, dt);      // (patch_pdoor)
        if ((pm & 16) == 0 && wkShops) EntryTick(me, v, dt);      // (patch_drivein)
        if ((pm & 32) == 0 && wkShops) try { Blips(); } catch { }
        if ((pm & 64) == 0 && wkBreakIns) try { Entry(me, v); } catch (Exception ex) { Log("entry: " + ex.Message); }
        if ((pm & 128) == 0 && wkBreakIns) try { BreakTick(me, v, dt); } catch (Exception ex) { Log("break-in: " + ex.Message + " " + ex.StackTrace); try { BkEnd(me, true); } catch { } }      // (patch_entry6; Keyless() retired)
        try { TestHook(me); } catch (Exception ex) { Log("test: " + ex.Message); }
        if ((pm & 256) != 0) return;
        CruiseTick();      // (patch_price1)
        if (wkShops && (DateTime.Now - wishPubAt).TotalSeconds > 2)
        {   // the wish list for the phone's Reminders (GTA 6: Randy's tips)
            wishPubAt = DateTime.Now; List<string> nm = new List<string>();
            foreach (string k in wish) { string t = VehName(k); nm.Add(t.Length > 0 ? t : k); }
            try { AppDomain.CurrentDomain.SetData("VI.Waink.Wish", string.Join(",", nm.ToArray())); } catch { }
        }
    }
    static bool Mission() { try { return Function.Call<bool>("GET_MISSION_FLAG"); } catch { return false; } }
    static bool MissionCar(Vehicle c) { try { return c != null && (c.isRequiredForMission || Function.Call<bool>("IS_CAR_A_MISSION_CAR", c)); } catch { return false; } }
    void Trackers(Ped me, Vehicle v, float dt)
    {
        if (v != null && Mission()) StoryMark(v);      // (1209, P17)
        if (v != null && v == trVeh && trTier != 0) { Prof sp = P(v); if (Story(sp)) { trTier = 0; Log("tracker off: " + sp.key + " is a story vehicle"); } }
        if (v != trVeh)
        {
            trVeh = v; trBar = 0f; trStill = 0f; try { if (v != null) trStart = v.Position; } catch { }
            if (v != null && !driven.Contains(v)) { driven.Add(v); if (driven.Count > 40) driven.RemoveAt(0); }      // (his own cars are never re-locked)
            Prof p = v != null ? P(v) : null; trTier = Tracker(p);

            if (v != null) Log("in " + (p != null ? p.key : "?") + ": tracker " + trTier + (IsMine(v) ? " (yours)" : ""));
            if (v != null && p != null && trTier == 2 && !p.advTold && !Mission())
            {   // (patch_waink9) GTA 6, on getting in: "This Zorrusso has an advanced tracker installed. ..."
                p.advTold = true; Notice("WAiNK", "This " + p.name + " has an advanced tracker installed. It will ping your location to the cops if you drive too slowly.");
            }
        }
        if (v == null || trTier == 0) { Publish(0, 0f, false); return; }
        if (Mission()) { Publish(trTier, trBar, true); return; }      // (patch_audit1: quiet during a mission)
        float spd = 0f; try { spd = v.Speed; } catch { }
        Shop ex = null; float exD = 1e9f;
        foreach (Shop s in shops) { float d0 = D2(s.p, me.Position); if ((s.kind == "export" && d0 < 90f) || d0 < 25f) ex = s; if (s.kind == "export") exD = Math.Min(exD, d0); }
        bool away = false; try { away = D2(v.Position, trStart) > 40f; } catch { }
        bool blocked = trTier == 2 && exD < 180f;      // (patch_waink9) GTA 6: "The advanced tracker signal is blocked near Randy's showroom."
        if (blocked && !sigNoted) { sigNoted = true; Notice("WAiNK", "The advanced tracker signal is blocked near Exotic Exports."); Log("signal blocked: advanced tracker " + (int)exD + " m from Exotic Exports"); }
        trGrey = ex != null || !away || blocked;      // (GTA 6: quiet until the car is taken away from where it was found; off at a buyer)
        int wl = Player.WantedLevel;
        if (!trGrey && (DateTime.Now - trPingAt).TotalSeconds > 20)
        {
            if (trTier == 1)
            {   // (patch_waink10) standard = GTA 6's "cheap tracker": it never calls the police (only advanced trackers do) -
                // it only limits who buys, registers and parks the car
                trStill = 0f;
            }
            else if (trTier == 3)
            {   // (patch_entry6) military: the police know where it is - two stars as soon as it is taken, again whenever they drop
                if (wl < 2) Ping(2, "This vehicle has a military tracker installed. Cops will always be able to locate it.");
            }
            else
            {   // advanced: too slow and the bar fills
                if (spd < 15.3f) trBar = Math.Min(1f, trBar + dt / 5f); else trBar = Math.Max(0f, trBar - dt / 2.5f);
                if (trBar >= 1f) { trBar = 0.35f; Ping(2, "The tracker gave your position to the police."); }
            }
        }
        else if (trTier == 2 && (spd >= 15.3f || blocked)) trBar = Math.Max(0f, trBar - dt / 2.5f);      // (patch_waink9: blocked = it drains)
        Publish(trTier, trBar, trGrey);
    }
    static void Direct(int lv) { try { AppDomain.CurrentDomain.SetData("VI.WantedDirect", new int[] { Environment.TickCount, lv }); } catch { } }      // (patch_entry8d) VI HUD: no witness for this one
    void Ping(int stars, string why)
    {
        trPingAt = DateTime.Now;
        try { if (Player.WantedLevel < stars) { Direct(stars); Function.Call("ALTER_WANTED_LEVEL", Player, stars); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", Player); } } catch { }
        try { if (trVeh != null) { Prof rp = P(trVeh); if (!rp.known) { rp.known = true; Log("recognised: " + rp.key + " - its tracker pinged the police"); } } } catch { }      // (patch_waink9)
        Notice("WAiNK", why); Log("ping: " + stars + " stars - " + why);
    }
    void Publish(int tier, float bar, bool grey)
    {
        int ago = (int)Math.Min(99, (DateTime.Now - trPingAt).TotalSeconds);
        string hv = tier + "|" + bar.ToString("0.00", System.Globalization.CultureInfo.InvariantCulture) + "|" + (grey ? 1 : 0) + "|" + ago;
        bool mm = false; try { object o = AppDomain.CurrentDomain.GetData("VI.Minimap.Row"); mm = o is int && unchecked(Environment.TickCount - (int)o) < 1500; } catch { }      // (2026-11-28) VIMinimap draws it in GTA 6's status row
        try { AppDomain.CurrentDomain.SetData("VI.Waink.Hud", mm ? "" : hv); AppDomain.CurrentDomain.SetData("VI.Minimap.Tracker", mm ? hv : ""); } catch { }
    }

    // ==== (patch_waink9) GTA 6's shop rules ========================================================================
    Shop ShopOf(string id) { foreach (Shop s in shops) if (s.id == id) return s; return null; }
    void CopNote(Shop s, int wl, string where)
    {   // no shop while wanted - said once per approach (reset 45 m away)
        if (s == null || s.copNote) return; s.copNote = true;
        Notice(s.name, "Lose the cops before entering " + (s.kind == "export" ? s.name : "the " + s.name) + ".");
        Log("shop refused: " + s.id + " - wanted level " + wl + " (" + where + ")");
    }
    string WontBuy(Shop s, Prof p, int tr, bool mine, bool cop)
    {   // null = this shop buys the vehicle (the menu's Sell row and the map's fence marks), else why not
        if (s.kind == "pns")
        {
            if (cop) return "Police vehicles can't be sold";
            if (mine) return null;
            if (tr == 3) return "Military tracker - nobody will touch it";
            if (tr == 2 && pnsLevel < 2) return wish.Contains(p.key) ? "Advanced tracker - Exotic Exports wants it" : "Advanced tracker - Pay 'n' Spray won't buy it yet";
            if ((GameDay() == salesDay ? salesToday : 0) >= 3) return "No more stolen vehicles today";
            return null;
        }
        if (s.kind == "chop")
        {
            if (DateTime.Now < s.closedTill) return "Closed for a bit - come back later";
            if (tr > 0) return "Won't take vehicles with trackers";
            if (mine) return "Won't buy a registered vehicle";
            if (cop) return "Won't touch a police vehicle";
            return null;
        }
        // Randy: "Randy will buy tracked vehicles at his showroom, paying more for those with advanced trackers"
        if (mine) return "Randy won't buy a registered vehicle";
        if (cop) return "Police vehicles can't be sold";
        if (tr == 3) return "Military tracker - nobody will touch it";
        if (wish.Contains(p.key)) return null;
        if (tr == 0) return "Randy only deals in tracked vehicles";
        if (tr == 2 && pnsLevel < 2) return "Advanced trackers only for cars on the list";
        return null;
    }
    void LevelUp(string why)
    {   // GTA 6: "Pay 'n' Sprays will now buy and register any vehicle that has an advanced tracker"
        if (pnsLevel >= 2) { Log("progression: already level 2 (" + why + ")"); return; }
        pnsLevel = 2; Save();
        Notice("WAiNK", "Pay 'n' Sprays will now buy and register any vehicle that has an advanced tracker.");
        Notice("Exotic Exports", "Randy just let you know he can take care of any advanced trackers on vehicles you deliver.");
        Log("progression: level 2 reached (" + why + ", " + exportDone + " deliveries) - Pay 'n' Sprays buy + register advanced trackers, Randy takes any advanced tracker");
    }
    void Rules(Ped me, Vehicle v)
    {
        if (wkShops) NoResprays();      // (opt)
        Vector3 mp = me.Position;
        foreach (Shop s in shops)
        {
            float d = D2(s.p, mp);
            if (s.copNote && d > 45f) { s.copNote = false; Log("shop " + s.id + ": approach over (" + (int)d + " m)"); }
            if (s.kind == "export" && sigNoted && d > 220f) { sigNoted = false; Log("signal: away from Exotic Exports (" + (int)d + " m)"); }
        }
        if (pnsLevel < 2 && exportDone >= 3) LevelUp(exportDone + " deliveries to Exotic Exports");
        if (wkTrackers) Recog(v);
        if (wkShops) FenceMarks(v);
    }
    void NoResprays()
    {   // IV's own respray garages would clear his stars when he drives in himself: off outside story missions
        if (noRespDead) return;
        int want = Mission() ? 0 : 1;
        if (want == noResp && (want == 0 || (DateTime.Now - noRespAt).TotalSeconds < 5)) return;      // (outside missions: said again every 5 s)
        noRespAt = DateTime.Now;
        try { Function.Call("SET_NO_RESPRAYS", want == 1); }
        catch (Exception ex) { noRespDead = true; Log("SET_NO_RESPRAYS failed (" + ex.Message + ") - IV's own respray garages stay on"); return; }
        if (want != noResp) Log(want == 1 ? "IV's respray garages off (SET_NO_RESPRAYS true)" : "a story mission: IV's respray garages back on (SET_NO_RESPRAYS false)");
        noResp = want;
    }
    static bool CopPed(Vector3 c, float r) { try { return Function.Call<bool>("IS_COP_PED_IN_AREA_3D_NO_SAVE", c.X - r, c.Y - r, c.Z - r * 0.5f, c.X + r, c.Y + r, c.Z + r * 0.5f); } catch { return false; } }
    static bool PoliceCar(Vehicle v, float r)
    {   // a police car with someone at the wheel (not his own)
        try { foreach (Vehicle q in World.GetVehicles(v.Position, r)) if (q != null && q != v && q.Exists() && POLICE_CARS.Contains(Key(q)) && Driver(q) != null) return true; } catch { }
        return false;
    }
    void Recog(Vehicle v)
    {   // GTA 6: a car seen while he is wanted is recognised; driving it near the police later = a star, until it is resprayed
        double gap = (DateTime.Now - rcAt).TotalSeconds; if (gap < 0.25) return; rcAt = DateTime.Now;
        float step = (float)Math.Min(0.6, gap);
        if (v != rcVeh) { rcVeh = v; rcNear = 0f; }
        if (v == null || Mission() || MissionCar(v) || entState != 0 || (atShop != null && shopShown)) { rcNear = 0f; return; }
        Prof p = P(v); int wl = 0; try { wl = Player.WantedLevel; } catch { }
        if (Story(p)) { rcNear = 0f; return; }      // (1209, P17: a story car is his, the police don't look for it)
        Vector3 c = v.Position;
        if (wl > 0)
        {
            rcNear = 0f;
            if (!p.known && CopPed(c, 40f)) { p.known = true; Log("recognised: " + p.key + " - seen by the police while wanted (" + wl + " stars, cops within 40 m)"); }
            return;
        }
        if (!p.known) { rcNear = 0f; return; }
        string who = CopPed(c, 20f) ? "a cop" : PoliceCar(v, 25f) ? "a police car" : null;
        if (who == null) { rcNear = Math.Max(0f, rcNear - step); return; }
        rcNear += step;
        if (rcNear < 2f || (DateTime.Now - rcStarAt).TotalSeconds < 30) return;
        rcNear = 0f; rcStarAt = DateTime.Now;
        try { Direct(1); Function.Call("ALTER_WANTED_LEVEL", Player, 1); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", Player); } catch { }
        Notice("WAiNK", "The cops recognized your vehicle.");
        Log("recognised: " + p.key + " spotted by " + who + " for 2 s - 1 star");
    }
    void FenceMarks(Vehicle v)
    {   // GTA 6: "Any fences who are interested in the vehicle you're driving will be marked" - the others dimmed; on foot all shown
        if ((DateTime.Now - fenceAt).TotalSeconds < 0.5) return; fenceAt = DateTime.Now;
        Prof p = v != null && !Mission() ? P(v) : null;
        int tr = Tracker(p); bool mine = p != null && IsMine(v), cop = p != null && p.clsIdx == 12;
        string yes = "", no = ""; int[] marks = new int[shops.Count];
        for (int i = 0; i < shops.Count; i++)
        {
            Shop s = shops[i];
            int m = p == null ? 0 : ((mine ? (s.kind == "pns" && !cop) : (WontBuy(s, p, tr, false, cop) == null)) ? 1 : 2);      // 0 on foot, 1 a buyer, 2 dimmed
            marks[i] = m;
            if (m == 1) yes += (yes.Length > 0 ? ", " : "") + s.id; else if (m == 2) no += (no.Length > 0 ? ", " : "") + s.id;
            if (s.blipH <= 0 || m == s.mark) continue;
            bool was = s.mark == 2; s.mark = m;
            if (was != (m == 2)) BlipDim(s, m == 2);
        }
        try { AppDomain.CurrentDomain.SetData("VI.Waink.ShopMark", marks); } catch { }
        string sig = p == null ? "on foot" : p.key + "|" + tr + "|" + yes;
        if (sig != fenceSig)
        {
            fenceSig = sig;
            Log(p == null ? "fences: on foot - all shops shown" : "fences for " + p.key + " (tracker " + tr + (mine ? ", yours" : "") + ", level " + pnsLevel + "): buyers " + (yes.Length > 0 ? yes : "none") + "; dimmed " + (no.Length > 0 ? no : "none"));
        }
    }
    void BlipDim(Shop s, bool dim)
    {   // CHANGE_BLIP_ALPHA (IV has it); if that fails, CHANGE_BLIP_SCALE smaller
        if (!blipAlphaDead)
        {
            try { Function.Call("CHANGE_BLIP_ALPHA", s.blipH, dim ? 80 : 255); return; }
            catch (Exception ex) { blipAlphaDead = true; Log("CHANGE_BLIP_ALPHA: " + ex.Message + " - dimming by scale instead"); }
        }
        try { Function.Call("CHANGE_BLIP_SCALE", s.blipH, dim ? 0.55f : 1.0f); } catch (Exception ex) { Log("CHANGE_BLIP_SCALE: " + ex.Message); }
    }

    // ---- break-ins (GTA 6): locks by the card, alarms, the key cloner
    readonly List<Vehicle> driven = new List<Vehicle>(), testCars = new List<Vehicle>();
    int dbgMask; DateTime dbgUntil = DateTime.MinValue;      // (patch_waink12)
    DateTime entryAt = DateTime.MinValue, keylessAt = DateTime.MinValue, tripAt = DateTime.MinValue, witnessAt = DateTime.MinValue, testAt = DateTime.MinValue;
    Vehicle tripCar, keylessCar, heldCar; bool wasGettingIn;
    static Ped Driver(Vehicle c) { try { Ped d = c.GetPedOnSeat(VehicleSeat.Driver); return d != null && d.Exists() ? d : null; } catch { return null; } }
    // The driver seat is briefly empty while two pedestrians change places.
    // Do not turn a street vehicle into a parked-car interaction mid-animation.
    readonly Dictionary<Vehicle,DateTime> occupiedUntil = new Dictionary<Vehicle,DateTime>();
    DateTime occupiedSweep;
    bool BusyCar(Vehicle c)
    {
        DateTime now=DateTime.Now,until;
        if(now>=occupiedSweep) {
            occupiedSweep=now.AddSeconds(5);
            foreach(Vehicle v in new List<Vehicle>(occupiedUntil.Keys))
                if(occupiedUntil[v]<now)occupiedUntil.Remove(v);
        }
        bool occupied;
        try {
            Ped d=c.GetPedOnSeat(VehicleSeat.Driver);
            occupied=d!=null && d.Exists();
            int seats=occupied?0:Math.Min(8,(int)c.PassengerSeats);
            for(int i=0;i<seats&&!occupied;i++)occupied=!c.isSeatFree((VehicleSeat)i);
        } catch { return true; }
        if(occupied){occupiedUntil[c]=now.AddSeconds(6);return true;}
        return occupiedUntil.TryGetValue(c,out until) && until>now;
    }
    // Relinquish only a lock this script actually applied. The car may
    // now have a driver or passengers, or belong to a mission.
    void RetireSeal(Prof p)
    {
        if(!p.entrySeal || p.lockSet!=4)return;
        try {
            Vehicle v=p.v;
            if(v!=null && v.Exists() && v.Model.Hash==p.model && !MissionCar(v) && LockOf(v)==4) {
                Function.Call("LOCK_CAR_DOORS",v,BusyCar(v)?0:7);
                if(LockOf(v)==4)return;
            }
            p.entrySeal=false;p.lockSet=-1;
        } catch {}
    }
    void ReleaseEntrySeal(Vehicle v)
    {
        if(v==null || !v.Exists())return;
        foreach(Prof p in profs)if(p.v==v && p.entrySeal && p.lockSet==4 && p.model==v.Model.Hash){
            if(MissionCar(v))return;
            int current=LockOf(v);
            if(current==4) {
                Function.Call("LOCK_CAR_DOORS",v,0);
                if(LockOf(v)==4)return;
                Log("entry: released our parked-car lock on driver change");
            }
            p.entrySeal=false;p.lockSet=-1;
            return;
        }
    }
    bool Ambient(Vehicle c)
    {   // a parked, empty car of the street: not his, not a mission's
        if (c == null || !c.Exists() || BusyCar(c) || driven.Contains(c) || IsMine(c)) return false;
        if (testCars.Contains(c)) return true;
        try { if (c.isRequiredForMission || Function.Call<bool>("IS_CAR_A_MISSION_CAR", c)) return false; } catch { return false; }
        // (1209b) HAS_CAR_BEEN_OWNED_BY_PLAYER is not in this game: it only wrote ~2,000 errors a run to scripthook.log; his cars are in driven / IsMine
        return true;
    }
    void Entry(Ped me, Vehicle inCar)
    {
        DateTime now = DateTime.Now;
        if (tripCar != null && tripAt != DateTime.MinValue && now >= tripAt)
        {   // the window goes: the alarm
            tripAt = DateTime.MinValue; witnessAt = now.AddSeconds(1.5);
            try { if (tripCar.Exists()) { Function.Call("SET_VEH_ALARM", tripCar, true); Function.Call("SET_VEH_ALARM_DURATION", tripCar, 25000); Function.Call("TRIGGER_VEH_ALARM", tripCar); } } catch (Exception ex) { Log("alarm: " + ex.Message); }
            Log("alarm on: " + Key(tripCar));
        }
        if (tripCar != null && witnessAt != DateTime.MinValue && now >= witnessAt)
        {   // who heard it
            witnessAt = DateTime.MinValue; Vector3 c = me.Position; int seen = 0; bool cop = false;
            try { foreach (Ped q in World.GetPeds(c, 30f)) if (q != null && q.Exists() && q != me && q.isAlive) seen++; } catch { }
            try { cop = Function.Call<bool>("IS_COP_PED_IN_AREA_3D_NO_SAVE", c.X - 60f, c.Y - 60f, c.Z - 20f, c.X + 60f, c.Y + 60f, c.Z + 20f); } catch { }
            if (seen > 0 || cop)
            {
                try { if (Player.WantedLevel < 1) { Direct(1); Function.Call("ALTER_WANTED_LEVEL", Player, 1); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", Player); } } catch { }
                try { if (tripCar.Exists()) { Prof ap = P(tripCar); if (!ap.known) { ap.known = true; Log("recognised: " + ap.key + " - its alarm was called in"); } } } catch { }      // (patch_waink9)
                Notice("WAiNK", cop ? "A cop heard the car alarm." : "Someone heard the car alarm and called the police.");
            }
            else Notice("WAiNK", "Car alarm! Nobody around - get moving.");
            Log("alarm heard by " + seen + " people" + (cop ? " + police" : "")); tripCar = null;
        }
        bool mission = false; try { mission = Function.Call<bool>("GET_MISSION_FLAG"); } catch { }
        // CurrentVehicle also covers passengers. A seat change can precede
        // the driver tick, or the first tick after a mission starts.
        if (me.isInVehicle()) ReleaseEntrySeal(me.CurrentVehicle);
        if (mission || (now - entryAt).TotalMilliseconds < 150) return;
        entryAt = now;
        bool getIn = false; try { getIn = Function.Call<bool>("IS_CHAR_GETTING_IN_TO_A_CAR", me); } catch { }
        if (getIn && !wasGettingIn) GetIn(me, now);
        wasGettingIn = getIn;
        if(inCar!=null)return;
        if (getIn || me.isInVehicle()) return;
        foreach (Vehicle c in World.GetVehicles(me.Position, 10f)) Prep(c);
    }
    void Prep(Vehicle c)
    {   // the car's lock as its card says
        if (!Ambient(c)) return;
        Prof p = P(c); if (p.clsIdx >= 12) return;
        int cur = LockOf(c);
        if(cur<0 || (cur!=0 && cur!=1 && cur!=7 && !(cur==4 && p.entrySeal)))return;
        if (p.access == 0 && !p.cloned && cur == 7) p.access = 1;      // (locked by the game or another mod: the card says so)
        int want = p.cloned || p.opened ? 0 : p.smash ? 7 : p.access >= 1 ? (uiDead ? 7 : 4) : -1;      // (patch_entry6: the handle first, then the Break In choice; without VI Minimap IV's own breakable lock)
        if (want < 0) return;
        if (p.lockSet == want && ((want != 4 && want != 0) || cur == want)) return;      // (a keyless car's seal and a cloned car's opening go back on)
        if (cur!=want) {
            try { Function.Call("LOCK_CAR_DOORS", c, want); } catch { return; }
            if (LockOf(c)!=want) return; // keep the old ownership until confirmed
        }
        if (p.alarm == 1 && !p.cloned && !p.opened && p.access >= 1) { try { Function.Call("SET_VEH_ALARM", c, true); } catch { } }
        p.entrySeal=want==4;
        p.lockSet = want; Log("lock " + p.key + ": " + cur + " -> " + want + (p.alarm == 1 ? " (alarmed)" : ""));
    }
    static int LockOf(Vehicle c) { try { GTA.Native.Pointer ptr = typeof(int); Function.Call("GET_CAR_DOOR_LOCK_STATUS", c, ptr); return ptr; } catch { return 0; } }
    void GetIn(Ped me, DateTime now)
    {   // he reaches for a door: the car nearest to him
        Vehicle c = null; float bd = 5f;
        try { foreach (Vehicle q in World.GetVehicles(me.Position, 5f)) { float d = q.Position.DistanceTo(me.Position); if (d < bd) { bd = d; c = q; } } } catch { }
        if (c == null || !Ambient(c)) return;
        Prof p = P(c); if (p.clsIdx >= 12) return;
        int lk = LockOf(c);
        if (!p.parked) { p.parked = true; try { p.wasRunning = c.EngineRunning; } catch { } }      // (patch_entry6) a street car: its engine may need a hotwire
        Log("getting in " + p.key + ": access " + p.access + " alarm " + p.alarm + " lock " + lk + (p.cloned ? " cloned" : "") + (p.opened ? " opened" : "") + (p.smash ? " smash" : "") + (p.wasRunning ? " running" : ""));
        if (p.smash && p.alarm == 1 && !p.cloned && !p.tripped) { p.tripped = true; tripCar = c; tripAt = now.AddSeconds(0.9); }      // the window goes: the alarm (a slim jim or the cloner: none)
        else if (p.access >= 1 && !p.cloned && !p.opened && !p.smash && bkSt == 0 && !uiDead) { bkCar = c; bkSt = 1; bkAt = now; Log("break-in: " + p.key + " - the handle (locked)"); }
    }
    void Keyless(Vehicle v)
    {   // in a keyless car he got into without its key: the engine won't start
        bool hold = false;
        if (v != null && keylessCar != null && v == keylessCar) { Prof p = P(v); hold = p.access == 2 && !p.cloned; }
        if (hold && heldCar != v)
        {
            heldCar = v; try { v.FreezePosition = true; Function.Call("SET_CAR_ENGINE_ON", v, false, false); } catch { }
            Notice("WAiNK", "Keyless ignition - the engine won't start. Clone the key with WAiNK.");
            Log("keyless: " + Key(v) + " held (no key)");
        }
        else if (!hold && heldCar != null)
        {
            try { if (heldCar.Exists()) heldCar.FreezePosition = false; } catch { }
            Log("keyless: let go"); heldCar = null;
        }
        if (hold) { try { if (v.EngineRunning) Function.Call("SET_CAR_ENGINE_ON", v, false, false); } catch { } }
    }
    bool Clone(Vehicle v)
    {   // the WAiNK key cloner (iFruit): unlocked, no alarm
        try
        {
            if (!wkOn || !wkBreakIns || v == null || !v.Exists()) return false;      // (opt)
            Prof p = P(v); if (p.access != 2) return false;
            if (p.cloned) return true;
            p.cloned = true; p.lockSet = 0;
            try { Function.Call("LOCK_CAR_DOORS", v, 0); } catch { }
            try { Function.Call("SET_VEH_ALARM", v, false); } catch { }
            Log("key cloned: " + p.key);      // (the card turns to CLONED)
            return true;
        }
        catch (Exception ex) { Log("clone: " + ex.Message); return false; }
    }
    Vehicle crCar; float crSpd, crLeft; Vector3 crLast; DateTime crEnd = DateTime.MinValue;
    void CruiseTick()
    {   // (patch_price1, tests) the cruise: up to its speed, the last 7 m slowing down, then stopped
        if (crCar == null) return;
        try
        {
            if (!crCar.Exists() || DateTime.Now > crEnd) { crCar = null; Log("test: cruise ended"); return; }
            Vector3 q = crCar.Position; crLeft -= (q - crLast).Length(); crLast = q;
            if (crLeft <= 0f) { Function.Call("SET_CAR_FORWARD_SPEED", crCar, 0f); Log("test: cruise done at " + q.X.ToString("0.0") + " " + q.Y.ToString("0.0") + " " + q.Z.ToString("0.0")); crCar = null; return; }
            float target = crLeft < 7f ? Math.Max(1.0f, crSpd * crLeft / 7f) : crSpd, cur = crCar.Speed;
            if (Math.Abs(cur - target) > 0.2f) Function.Call("SET_CAR_FORWARD_SPEED", crCar, cur + Math.Sign(target - cur) * Math.Min(Math.Abs(target - cur), 0.45f));
        }
        catch (Exception ex) { Log("test cruise: " + ex.Message); crCar = null; }
    }
    void TestHook(Ped me)
    {   // phone_wkspawn.txt (tests): park a car in front of him with a given card; "clear" = no wanted level
        if ((DateTime.Now - testAt).TotalMilliseconds < 500) return;
        testAt = DateTime.Now;
        string f = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "phone_wkspawn.txt");
        if (!Disk.There(f)) return;
        string[] a = File.ReadAllText(f).Trim().Split(' '); try { File.Delete(f); } catch { }
        if (a.Length == 0 || a[0].Length == 0) return;
        if (a[0] == "pause" && a.Length > 2) { int pmk; float ps; int.TryParse(a[1], out pmk); float.TryParse(a[2], System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out ps); dbgMask = pmk; dbgUntil = DateTime.Now.AddSeconds(ps); Log("test: pause " + pmk + " for " + ps + " s"); return; }      // (patch_waink12)
        if (a[0] == "clear") { try { Function.Call("CLEAR_WANTED_LEVEL", Player); } catch { } Log("test: wanted cleared"); return; }
        if (a[0] == "clearcars")
        {   // (w1636, tests) the parked cars round him go (not his, not the test cars): w1634's scan ray hit a parked Sabre first
            float r = 14f; if (a.Length > 1) float.TryParse(a[1], System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out r);
            Vehicle cur = null; try { if (me.isInVehicle()) cur = me.CurrentVehicle; } catch { }
            int n = 0;
            try { foreach (Vehicle q in World.GetVehicles(me.Position, r)) { if (q == null || !q.Exists() || q == cur || testCars.Contains(q)) continue; bool occ = false; try { occ = q.GetPedOnSeat(VehicleSeat.Driver) != null; } catch { } if (occ) continue; q.Delete(); n++; } } catch { }
            Log("test: cleared " + n + " parked cars within " + r + " m"); return;
        }
        if (a[0] == "purge")
        {   // (patch_entry8c) the cars the tests parked go (not the one he is in)
            Vehicle cur = null; try { if (me.isInVehicle()) cur = me.CurrentVehicle; } catch { }
            int n = 0;
            foreach (Vehicle q in testCars) { try { if (q != null && q.Exists() && q != cur) { q.Delete(); n++; } } catch { } }
            testCars.Clear(); if (cur != null) testCars.Add(cur);
            Log("test: purged " + n + " test cars"); return;
        }
        if (a[0] == "atdoor" && a.Length > 1)
        {   // (w1650, tests) the car he drives set 9 m outside a shop's door, facing in (a cruise after it rolls it in): the drive-in
            // takes it from there - w1650 spawned the car past the bay, so no shop screen and no sale
            Vehicle cv = null; try { if (me.isInVehicle()) cv = me.CurrentVehicle; } catch { }
            Shop ds = null; foreach (Shop q in shops) if (q.id == a[1]) ds = q;
            if (cv == null || ds == null || ds.bay <= 0f) { Log("test: atdoor - " + (cv == null ? "not in a car" : "no drive-in shop " + a[1])); return; }
            Vector3 dp = ds.entry - ds.entIn * 9f;
            try { cv.Position = dp; cv.Heading = HeadingOf(ds.entIn.X, ds.entIn.Y); Function.Call("SET_CAR_ON_GROUND_PROPERLY", cv); } catch (Exception ex) { Log("test atdoor: " + ex.Message); }
            Log("test: atdoor " + ds.id + " - 9 m out at " + dp.X.ToString("0.0") + " " + dp.Y.ToString("0.0") + ", facing in"); return;
        }
        if (a[0] == "cruise" && a.Length > 2)
        {   // (patch_price1) roll the car he drives straight ahead a number of metres, then brake to a stop
            float sp, m; float.TryParse(a[1], System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out sp);
            float.TryParse(a[2], System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out m);
            Vehicle cv = null; try { if (me.isInVehicle()) cv = me.CurrentVehicle; } catch { }
            if (cv != null) { crCar = cv; crSpd = sp; crLeft = m; crLast = cv.Position; crEnd = DateTime.Now.AddSeconds(40); Log("test: cruise " + sp + " m/s for " + m + " m from " + crLast.X.ToString("0.0") + " " + crLast.Y.ToString("0.0")); }
            return;
        }
        if (a[0] == "damage" && a.Length > 1)
        {
            int hp; int.TryParse(a[1], out hp); Vehicle cv = null; try { if (me.isInVehicle()) cv = me.CurrentVehicle; } catch { }
            if (cv != null) { try { cv.Health = hp; cv.EngineHealth = hp; } catch (Exception ex) { Log("test damage: " + ex.Message); } Log("test: car health " + hp); }
            return;
        }
        if (a[0] == "settracker" && a.Length > 1)
        {
            int tt; int.TryParse(a[1], out tt); Vehicle cv = null; try { if (me.isInVehicle()) cv = me.CurrentVehicle; } catch { }
            if (cv != null) { Prof pp = P(cv); pp.tracker = tt; cleared.Remove(cv); trVeh = null; Log("test: " + pp.key + " tracker " + tt); }
            return;
        }
        if (a[0] == "wanted" && a.Length > 1) { int wl; int.TryParse(a[1], out wl); try { Direct(wl); Function.Call("ALTER_WANTED_LEVEL", Player, wl); Function.Call("APPLY_WANTED_LEVEL_CHANGE_NOW", Player); } catch { } Log("test: wanted " + wl); return; }
        if (a[0] == "pnslevel" && a.Length > 1)
        {   // (patch_waink9) the tracker progression: 1 = untracked + standard at the Pay 'n' Sprays, 2 = advanced too
            int lv; int.TryParse(a[1], out lv);
            if (lv >= 2) { exportDone = Math.Max(exportDone, 3); LevelUp("test"); }
            else { pnsLevel = 1; exportDone = 0; Save(); Log("test: pnslevel 1 - Pay 'n' Sprays back to untracked + standard (deliveries 0)"); }
            fenceSig = ""; fenceAt = DateTime.MinValue; return;
        }
        if (a[0] == "shopdump") { Log("shop dump:\r\n" + (shopDump ?? "(no menu)")); return; }      // (1207e, tests)
        if (a[0] == "shopcmd" && a.Length > 1)
        {   // (1207e, tests) send any shop command exactly as iFruit would (paint 12 / respray 12 / paintnext / leave ...)
            string shc = string.Join(" ", a, 1, a.Length - 1);
            try { AppDomain.CurrentDomain.SetData("VI.Waink.ShopCmd", shc); } catch { }
            Log("shop cmd " + shc); return;
        }
        if (a[0] == "shopsel" && a.Length > 1) { int si; int.TryParse(a[1], out si); shopSelIdx = si; Log("shop sel " + si + " = " + (si >= 0 && si < shopRowIds.Count ? shopRowIds[si] : "?")); return; }
        if (a[0] == "shopconfirm")
        {   // pick the row shopsel named, exactly as iFruit would
            string id = (shopSelIdx >= 0 && shopSelIdx < shopRowIds.Count) ? shopRowIds[shopSelIdx] : null;
            if (id == null) { Log("shop confirm: no row " + shopSelIdx); return; }
            try { AppDomain.CurrentDomain.SetData("VI.Waink.ShopCmd", id); } catch { }
            Log("shop confirm " + shopSelIdx + " = " + id); return;
        }
        if (a[0] == "pricebycar")
        {   // (1207e, tests) the numbers the screen would show for the car he is in
            Vehicle cv = null; try { if (me.isInVehicle()) cv = me.CurrentVehicle; } catch { }
            if (cv == null) { Log("pricebycar: not in a car"); return; }
            Prof pp = P(cv); int hp = Health(cv), eng = 1000; try { eng = (int)cv.EngineHealth; } catch { }
            int dmg = Math.Max(0, 1000 - Math.Min(hp, Math.Max(0, eng)));
            int rep = dmg < 8 ? 0 : 50 + (int)Math.Round(dmg * 0.9 / 5.0) * 5;
            Log("pricebycar " + pp.key + " dmg " + dmg + " repair " + rep + " respray 100 sell " + SellPrice(pp, "pns") + " colours " + PalCount());
            return;
        }
        if (a[0] == "known" || a[0] == "unknown")
        {   // (patch_waink9) the car he is in: recognised by the cops or not
            Vehicle cv = null; try { if (me.isInVehicle()) cv = me.CurrentVehicle; } catch { }
            if (cv == null) { Log("test: " + a[0] + " - not in a car"); return; }
            Prof kp = P(cv); kp.known = a[0] == "known"; rcNear = 0f; rcStarAt = DateTime.MinValue;
            Log("test: " + kp.key + (kp.known ? " recognised by the cops" : " not recognised")); return;
        }
        if (BkTest(me, a)) return;      // (patch_entry6)
        Model sm = new Model(a[0]);
        Function.Call("REQUEST_MODEL", sm.Hash);
        for (int i = 0; i < 40 && !Function.Call<bool>("HAS_MODEL_LOADED", sm.Hash); i++) Wait(50);      // (1207g) v1220: an unloaded model made CreateVehicle return null
        double h = me.Heading * Math.PI / 180.0; Vector3 fw = new Vector3((float)-Math.Sin(h), (float)Math.Cos(h), 0f);
        // (w1636, tests) on the nearest road lane ahead when there is one within 10 m, along the lane (w1634: 5 m ahead of him
        // was a wall - the taxi stood on its nose against it and he never got in)
        Vector3 tsp = me.Position + fw * 6f; float sh = me.Heading + 90f; bool onRoad = false;
        try
        {
            GTA.Native.Pointer nx = typeof(float), ny = typeof(float), nz = typeof(float), nh = typeof(float);
            Function.Call("GET_CLOSEST_CAR_NODE_WITH_HEADING", tsp.X, tsp.Y, tsp.Z, nx, ny, nz, nh);
            Vector3 nd = new Vector3(nx, ny, nz);
            if (nd.Length() > 1f && nd.DistanceTo(me.Position) < 10f && nd.DistanceTo(me.Position) > 3f) { tsp = nd + new Vector3(0f, 0f, 0.5f); sh = nh; onRoad = true; }
        }
        catch { }
        Vehicle c = World.CreateVehicle(sm, tsp);
        if (c == null || !c.Exists()) { Log("test: no " + a[0] + " (model " + (Function.Call<bool>("HAS_MODEL_LOADED", sm.Hash) ? "loaded" : "not loaded") + ")"); return; }
        try { Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED", sm.Hash); } catch { }
        c.Heading = sh; testCars.Add(c); Log("test: spawned " + (onRoad ? "on the road lane " : "in front of him ") + c.Position.DistanceTo(me.Position).ToString("0.0") + " m away");
        try { Function.Call("SET_CAR_ON_GROUND_PROPERLY", c); } catch { }      // (2026-11-28: made at his hip height it hung in the air - h117)
        Prof p = P(c); int x;
        if (a.Length > 1 && int.TryParse(a[1], out x)) p.access = x;
        if (a.Length > 2 && int.TryParse(a[2], out x)) p.alarm = x;
        if (a.Length > 3 && int.TryParse(a[3], out x)) p.tracker = x;
        if (a.Length > 4 && int.TryParse(a[4], out x)) p.needHot = x == 1;      // (patch_entry6)
        try { c.NoLongerNeeded(); } catch { }
        Log("test: parked a " + p.key + " access " + p.access + " alarm " + p.alarm + " tracker " + p.tracker);
    }

    // ==== (patch_entry6) GTA 6's way into a parked car ==============================================================
    static readonly List<string> MIL = new List<string> { "APC", "NOOSE", "NSTOCK" };
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)] static extern void MM_UI(int slot, string cmds);
    [StructLayout(LayoutKind.Sequential)] struct XPad { public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [StructLayout(LayoutKind.Sequential)] struct XState { public uint packet; public XPad pad; }
    [StructLayout(LayoutKind.Sequential)] struct XVib { public ushort l, r; }
    [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XGet(uint i, out XState st);
    [DllImport("xinput9_1_0.dll", EntryPoint = "XInputSetState")] static extern uint XSet(uint i, ref XVib v);
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    const ushort PA = 0x1000, PB = 0x2000, PX = 0x4000, PY = 0x8000;
    // keys: 0 F, 1 E, 2 Backspace, 3 W, 4 S, 5 A, 6 D, 7 Up, 8 Down, 9 Left, 10 Right (VK codes; headless runs: scan codes)
    static readonly int[] KVK = { 0x46, 0x45, 0x08, 0x57, 0x53, 0x41, 0x44, 0x26, 0x28, 0x25, 0x27 };
    static readonly int[] KSC = { 0x21, 0x12, 0x0E, 0x11, 0x1F, 0x1E, 0x20, 0xC8, 0xD0, 0xCB, 0xCD };
    readonly bool[] kNow = new bool[11], kPrev = new bool[11], kAuto = new bool[11];
    int padSlot = -1, padScanAt, rumbleSent = -1; uint myPid; bool padDead, uiDead, padSeen, mouseOk = true, ui7On;
    ushort padB, padPrev; float pLx, pLy, pRx, pRy, mDx, mDy;
    // test: a virtual pad (wk "vpad"), the autopilot ("bkauto 1" pad / 2 keyboard)
    bool vpOn; ushort vpB; float vpLx, vpLy, vpRx, vpRy; int autoMode; float autoA, autoL = 90f, autoR = 270f; bool autoHold, autoHoldR;      // (patch_entry8: the autopilot sweeps, then holds)
    bool Fg() { try { if (myPid == 0) myPid = (uint)System.Diagnostics.Process.GetCurrentProcess().Id; uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid == myPid; } catch { return false; } }
    void ReadInput()
    {
        padPrev = padB; padB = 0; pLx = pLy = pRx = pRy = 0f;
        if (!padDead)
        {
            try
            {
                XState st = new XState(); bool ok = false;
                if (padSlot >= 0) { if (XGet((uint)padSlot, out st) == 0) ok = true; else padSlot = -1; }
                if (!ok && unchecked(Environment.TickCount - padScanAt) > 2000)
                {   // the first connected pad in any slot (Steam Input / DS4Windows may not use slot 0)
                    padScanAt = Environment.TickCount;
                    for (uint i = 0; i < 4; i++) if (XGet(i, out st) == 0) { padSlot = (int)i; ok = true; break; }
                }
                if (ok)
                {
                    padB = st.pad.buttons; pLx = st.pad.lx / 32767f; pLy = st.pad.ly / 32767f; pRx = st.pad.rx / 32767f; pRy = st.pad.ry / 32767f;
                    if (padB != 0 || pLx * pLx + pLy * pLy > 0.25f || pRx * pRx + pRy * pRy > 0.25f) padSeen = true;
                }
            }
            catch (Exception ex) { padDead = true; Log("pad: " + ex.Message); }
        }
        if (vpOn) { padB = vpB; pLx = vpLx; pLy = vpLy; pRx = vpRx; pRy = vpRy; padSeen = true; }
        bool fg = Fg(); string hk = null;
        try { string hf = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "headless_keys.txt"); hk = Disk.Keys(hf); } catch { }
        for (int i = 0; i < KVK.Length; i++)
        {
            kPrev[i] = kNow[i];
            kNow[i] = (fg && (GetAsyncKeyState(KVK[i]) & 0x8000) != 0) || (hk != null && hk.Contains(" " + KSC[i].ToString("X2") + " ")) || kAuto[i];
            if (kNow[i] && !kPrev[i] && !kAuto[i]) padSeen = false;
        }
        mDx = mDy = 0f;
        if (mouseOk) { try { GTA.Native.Pointer mx = typeof(int), my = typeof(int); Function.Call("GET_MOUSE_INPUT", mx, my); mDx = (int)mx; mDy = (int)my; } catch { mouseOk = false; } }
        if (Math.Abs(mDx) + Math.Abs(mDy) > 6f && !vpOn) padSeen = false;
    }
    bool PEdge(ushort b) { return (padB & b) != 0 && (padPrev & b) == 0; }
    bool KEdge(int i) { return kNow[i] && !kPrev[i]; }
    void Rumble(int l, int r)
    {
        if (padDead || padSlot < 0) return;
        l = Math.Max(0, Math.Min(65535, l)); r = Math.Max(0, Math.Min(65535, r)); int k = (l >> 6) * 1031 + (r >> 6);
        if (k == rumbleSent) return; rumbleSent = k;
        try { XVib v = new XVib(); v.l = (ushort)l; v.r = (ushort)r; XSet((uint)padSlot, ref v); } catch { }
    }
    static float Ang(float x, float y) { float a = (float)(Math.Atan2(x, y) * 180.0 / Math.PI); return a < 0f ? a + 360f : a; }      // clockwise from up
    static float Norm(float a) { a %= 360f; return a < 0f ? a + 360f : a; }
    static float ADiff(float a, float b) { float d = Norm(a - b); return d > 180f ? 360f - d : d; }
    float R01() { return (float)rnd.NextDouble(); }

    // ---- the drawing (MM_UI slot 7, 1280 x 720 units)
    readonly System.Text.StringBuilder ui7 = new System.Text.StringBuilder();
    static readonly System.Globalization.CultureInfo IC = System.Globalization.CultureInfo.InvariantCulture;
    static string Fs(float v) { return v.ToString("0.##", IC); }
    // (1210) no world prompt over the WASTED / BUSTED screens or the crash camera (VI Extras sets AppDomain "VI.Cinema"),
    // nor while he is dead or being arrested (w1622: OPEN TRUNK was drawn across the WASTED word)
    bool Hush() { try { object c = AppDomain.CurrentDomain.GetData("VI.Cinema"); if (c is bool && (bool)c) return true; } catch { } try { Ped p = Player.Character; if (p == null || !p.Exists() || !p.isAlive || p.Health <= 0) return true; return Function.Call<bool>("IS_PLAYER_BEING_ARRESTED"); } catch { return false; } }
    void UiFlush()
    {
        if (Hush()) ui7.Length = 0;
        if (!uiDead)
        {
            try { if (ui7.Length > 0) { MM_UI(7, ui7.ToString()); ui7On = true; } else if (ui7On) { MM_UI(7, ""); ui7On = false; } }
            catch (Exception ex) { uiDead = true; Log("MM_UI: " + ex.GetType().Name + " " + ex.Message); }
        }
        ui7.Length = 0;
    }
    void UArc(float cx, float cy, float rad, float th, float a0, float a1, int r, int g, int b, float al)
    {
        if (a1 - a0 < 0.4f || al <= 0.01f) return;
        ui7.Append("A ").Append(Fs(cx)).Append(' ').Append(Fs(cy)).Append(' ').Append(Fs(rad)).Append(' ').Append(Fs(th)).Append(' ').Append(Fs(a0)).Append(' ').Append(Fs(a1))
           .Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(Fs(al)).Append('\n');
    }
    void URect(float x, float y, float w, float h, int r, int g, int b, float al, float rd)
    {
        ui7.Append("P ").Append(Fs(x)).Append(' ').Append(Fs(y)).Append(' ').Append(Fs(w)).Append(' ').Append(Fs(h)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(Fs(al)).Append(' ').Append(Fs(rd)).Append('\n');
    }
    void UDisc(float cx, float cy, float rad, int r, int g, int b, float al) { UArc(cx, cy, rad * 0.5f, rad, 0f, 360f, r, g, b, al); }      // (patch_entry7d: a full arc = smooth, anti-aliased disc)
    void UText(float x, float y, float cap, int r, int g, int b, float al, int align, string t)
    {
        ui7.Append("T ").Append(Fs(x)).Append(' ').Append(Fs(y)).Append(' ').Append(Fs(cap)).Append(' ').Append(r).Append(' ').Append(g).Append(' ').Append(b).Append(' ').Append(Fs(al)).Append(' ').Append(align).Append('|').Append(t).Append('\n');
    }
    void UHelp(string t) { ui7.Append("H -1||").Append(t).Append('\n'); }
    void UGlyph(float cx, float cy, string pad, string kb)
    {   // GTA 6: an outlined button disc, the symbol in white; keyboard: a white key cap
        if (padSeen) { UDisc(cx, cy, 8.4f, 0, 0, 0, 0.30f); UArc(cx, cy, 7.8f, 1.5f, 0f, 360f, 242, 242, 244, 0.95f); UText(cx, cy, 7.2f, 242, 242, 244, 1f, 21, pad); }
        else { float w = Math.Max(16f, kb.Length * 6.6f + 8f); URect(cx - w / 2f, cy - 8f, w, 16f, 242, 242, 244, 0.95f, 3.5f); UText(cx, cy, 7.2f, 22, 22, 26, 1f, 21, kb); }
    }
    void UAlarm(float cx, float cy)
    {   // GTA 6's alarm badge: a red shield, a white mark
        ui7.Append("Q 214 44 60 1 5 ").Append(Fs(cx - 5.2f)).Append(' ').Append(Fs(cy - 6.4f)).Append(' ').Append(Fs(cx + 5.2f)).Append(' ').Append(Fs(cy - 6.4f)).Append(' ')
           .Append(Fs(cx + 5.2f)).Append(' ').Append(Fs(cy + 0.9f)).Append(' ').Append(Fs(cx)).Append(' ').Append(Fs(cy + 6.8f)).Append(' ').Append(Fs(cx - 5.2f)).Append(' ').Append(Fs(cy + 0.9f)).Append('\n');
        UText(cx, cy - 0.4f, 7f, 255, 238, 240, 1f, 21, "!");
    }
    void UMouse(float cx, float cy, float k)
    {   // a little mouse (keyboard and mouse players) inside a knob
        URect(cx - 2.4f * k, cy - 3.4f * k, 4.8f * k, 6.8f * k, 26, 24, 30, 1f, 2.4f * k);
        URect(cx - 0.35f * k, cy - 3.0f * k, 0.7f * k, 2.2f * k, 242, 242, 244, 1f, 0.3f);
    }
    void UKnob(float x, float y, float rad, bool on, float tint, string padL, string kbL, bool mouse)
    {
        int r = on ? 242 : (int)(245 - 3 * tint), g = on ? 176 : (int)(245 - 69 * tint), b = on ? 228 : (int)(247 - 19 * tint);
        UDisc(x + 0.6f, y + 0.8f, rad + 1.3f, 0, 0, 0, 0.28f); UDisc(x, y, rad + 1.3f, 20, 16, 22, 0.95f); UDisc(x, y, rad, r, g, b, 1f);      // (patch_entry7c: GTA 6's firm dark rim)
        if (padSeen) { UText(x + 0.35f, y, rad * 0.98f, 14, 12, 16, 1f, 11, padL); UText(x, y, rad * 0.98f, 14, 12, 16, 1f, 11, padL); }      // a heavy dark letter (drawn twice, a hair apart)
        else if (mouse) UMouse(x, y, rad / 6.6f);
        else UText(x, y, rad * (kbL.Length > 2 ? 0.62f : 0.82f), 30, 26, 34, 1f, 21, kbL);
    }
    void TextSh(float x, float y, string t) { UText(x + 0.8f, y + 0.9f, 10.5f, 0, 0, 0, 0.55f, 10, t); UText(x, y, 10.5f, 250, 250, 250, 1f, 10, t); }

    // ---- where on screen: the driver's window / over the roof
    float bkAspect = 16f / 9f, ancX = -1f, ancY;
    bool BkCam(out Vector3 pos, out Vector3 fwd, out Vector3 right, out Vector3 up, out float fov)
    {
        pos = fwd = right = up = Vector3.Zero; fov = 50f;
        try
        {
            GTA.Native.Pointer c = typeof(int); Function.Call("GET_GAME_CAM", c); int cam = (int)c; if (cam == 0) return false;
            GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float), rx = typeof(float), ry = typeof(float), rz = typeof(float), f = typeof(float);
            Function.Call("GET_CAM_POS", cam, x, y, z); Function.Call("GET_CAM_ROT", cam, rx, ry, rz); Function.Call("GET_CAM_FOV", cam, f);
            pos = new Vector3((float)x, (float)y, (float)z); fov = (float)f; if (fov < 1f) return false;
            double p = (float)rx * Math.PI / 180.0, yw = (float)rz * Math.PI / 180.0;
            fwd = new Vector3((float)(-Math.Sin(yw) * Math.Cos(p)), (float)(Math.Cos(yw) * Math.Cos(p)), (float)Math.Sin(p));
            right = new Vector3(fwd.Y, -fwd.X, 0f); right.Normalize(); up = Vector3.Cross(right, fwd);
            return true;
        }
        catch { return false; }
    }
    bool Anchor(Vehicle c, bool roof, float dt, float fx, float fy, out float ax, out float ay)
    {
        ax = fx; ay = fy;
        try { System.Drawing.Size res = Game.Resolution; if (res.Height > 0) bkAspect = (float)res.Width / res.Height; } catch { }
        Vector3 mn = new Vector3(-0.95f, -2.3f, -0.6f), mx = new Vector3(0.95f, 2.3f, 0.85f);
        try { Vector3 a = new Vector3(), b = new Vector3(); c.Model.GetDimensions(ref a, ref b); if (b.Y - a.Y > 1f) { mn = a; mx = b; } } catch { }
        Vector3 w;
        float ly = (mn.Y + mx.Y) * 0.5f + (mx.Y - mn.Y) * 0.12f;
        if (!roof)
        {   // (patch_entry7c) along the car where he stands, kept on the front door's window
            try
            {
                Vector3 dd = Player.Character.Position - c.Position; double hh = c.Heading * Math.PI / 180.0;
                float py = (float)(dd.X * -Math.Sin(hh) + dd.Y * Math.Cos(hh)), mid = (mn.Y + mx.Y) * 0.5f, len = mx.Y - mn.Y;
                ly = Math.Max(mid - len * 0.06f, Math.Min(mid + len * 0.2f, py + 0.12f));
            }
            catch { }
        }
        try { w = roof ? c.GetOffsetPosition(new Vector3(0f, (mn.Y + mx.Y) * 0.5f, mx.Z + 0.55f)) : c.GetOffsetPosition(new Vector3(mn.X - 0.04f, ly, mx.Z - 0.36f)); }
        catch { return false; }
        Vector3 cp, f, r, u; float fov; if (!BkCam(out cp, out f, out r, out u, out fov)) return false;
        Vector3 d = w - cp; float depth = Vector3.Dot(d, f); if (depth < 0.3f) return false;
        float th = (float)Math.Tan(fov * Math.PI / 360.0);
        float sx = 0.5f + 0.5f * Vector3.Dot(d, r) / (depth * th * bkAspect), sy = 0.5f - 0.5f * Vector3.Dot(d, u) / (depth * th);
        if (sx < 0.04f || sx > 0.96f || sy < 0.06f || sy > 0.94f) return false;
        float tx = sx * 1280f, ty = sy * 720f;
        if (ancX < 0f || dt <= 0f) { ancX = tx; ancY = ty; } else { float k = Math.Min(1f, dt * 14f); ancX += (tx - ancX) * k; ancY += (ty - ancY) * k; }
        ax = ancX; ay = ancY; return true;
    }

    // ---- the state: 0 off, 1 the handle, 2 the choice, 3 going in, 4 a door game; mgKind 1 slim jim, 2 key cloner (door), 3 hotwire, 4 key cloner (seat)
    Vehicle bkCar, mgCar, seatCar; int bkSt, mgKind; DateTime bkAt = DateTime.MinValue;
    // (patch_entry8) GTA 6's lock_pick state: mgFill = its progress, mgSpot (one stick) / hwSL, hwSR (the hotwire's two) = the hidden
    // targets in our degrees, mgVx / mgVy = the keyboard + mouse virtual stick, mgIdle = the idle timer, mgDoneT = the done delay (-1 = running)
    float mgFill, mgSpot, mgVx, mgVy, mgAge, mgIdle, mgTimeout, mgDoneDelay, mgDoneT = -1f, mgProx; bool mgHit, mgEasy, mgHalf, mgArcReq; float[] mgCfg = MG1; int mgKey;
    bool hwDual, hwHitL, hwHitR; float hwSL, hwSR, hwTL = 0.5f, hwTR = 0.5f, hwAL, hwAR, hwPxL, hwPxR, hwSqL, hwSqR; bool hwKbL, hwKbR;
    bool ctrlTaken, fastOn, missionWas; string animDict, animClip; bool animCar, animOn; float animWait;
    int nSlim, nClone, nSmash, nHot;
    void Take(bool on)
    {
        if (on == ctrlTaken) return; ctrlTaken = on;
        try { Player.CanControlCharacter = !on; } catch (Exception ex) { Log("control: " + ex.Message); }
    }
    void Anim(string dict, string clip, bool inCar) { animDict = dict; animClip = clip; animCar = inCar; animOn = false; animWait = 0f; }
    void AnimTick(Ped me, float dt)
    {
        if (animDict == null || animOn) return;
        try
        {
            Function.Call("REQUEST_ANIMS", animDict);
            if (!Function.Call<bool>("HAVE_ANIMS_LOADED", animDict)) { animWait += dt; if (animWait > 2.5f) { Log("anim: " + animDict + " does not load"); animDict = null; } return; }
            Function.Call(animCar ? "TASK_PLAY_ANIM_SECONDARY_IN_CAR" : "TASK_PLAY_ANIM", me, animClip, animDict, 4.0f, 1, 0, 0, 0, -1);
            animOn = true; Log("anim: " + animDict + " / " + animClip);
        }
        catch (Exception ex) { Log("anim: " + ex.Message); animDict = null; }
    }
    void AnimStop(Ped me)
    {
        if (animDict != null && animOn) { try { if (animCar) Function.Call("CLEAR_CHAR_SECONDARY_TASK", me); else me.Task.ClearAll(); } catch { } }
        animDict = null; animOn = false;
    }
    static void Engine(Vehicle v, bool on) { try { if (v != null && v.Exists()) Function.Call("SET_CAR_ENGINE_ON", v, on, false); } catch { } }
    void BkEnd(Ped me, bool cancel)
    {
        Rumble(0, 0); AnimStop(me); Take(false);
        if (mgKind != 0 || bkSt != 0) Log("break-in: end" + (cancel ? " (stopped)" : ""));
        mgKind = 0; bkSt = 0; bkCar = null; mgCar = null; ancX = -1f;
        UiFlush();
    }
    void FaceCar(Ped me, Vehicle c)
    {
        try
        {
            Vector3 d = c.Position - me.Position; float want = (float)(Math.Atan2(-d.X, d.Y) * 180.0 / Math.PI);
            if (ADiff(Norm(want), Norm(me.Heading)) > 25f) me.Heading = want;
        }
        catch { }
    }

    bool uiProbed;
    void BreakTick(Ped me, Vehicle inCar, float dt)
    {
        if (!uiProbed) { uiProbed = true; try { MM_UI(7, ""); Log("break-in: drawn by VI Minimap (slot 7)"); } catch (Exception ex) { uiDead = true; Log("break-in: no VI Minimap (" + ex.GetType().Name + ") - IV's own locks"); } }
        ReadInput();
        if (KEdge(0) || PEdge(PY))
        {   // (patch_entry8b, test aid) F / Y in a car: did it reach us, and whose is his control?
            try { if (me.isInVehicle()) { bool cc = true; try { cc = Player.CanControlCharacter; } catch { } Log("input: " + (KEdge(0) ? "F" : "pad Y") + " in " + Key(me.CurrentVehicle) + " (game " + mgKind + ", break-in " + bkSt + ", control taken " + ctrlTaken + ", can control " + cc + ", anim " + (animDict ?? "-") + ")"); } } catch { }
        }
        bool mis = Mission(), dead = false; try { dead = !me.isAlive; } catch { }
        if (mis && !missionWas)
        {   // a mission: our shut doors go back to IV's breakable lock
            foreach (Prof q in profs) RetireSeal(q);
        }
        missionWas = mis;
        if (mis || dead) { if (bkSt != 0 || mgKind != 0) { Log("break-in: stopped (" + (dead ? "dead" : "mission") + ")"); BkEnd(me, true); } FastTick(false); return; }
        if (inCar == null) seatCar = null;
        else if (mgKind == 0 && inCar != seatCar) { seatCar = inCar; SeatCheck(me, inCar); }
        if (mgKind == 3 || mgKind == 4) SeatTick(me, inCar, dt);
        else if (bkSt != 0) DoorTick(me, inCar, dt);
        AnimTick(me, dt);
        UiFlush();
        FastTick(bkSt == 2 || bkSt == 4 || mgKind != 0);
    }
    void FastTick(bool on)
    {   // every frame while a choice or a game is up (smooth rings); back to the normal tick after
        if (on) { Interval = 0; fastOn = true; }
        else if (fastOn) { fastOn = false; if (shopCam == 0 && entState == 0) Interval = 50; }
    }

    // ---- at the door
    void DoorTick(Ped me, Vehicle inCar, float dt)
    {
        DateTime now = DateTime.Now; double age = (now - bkAt).TotalSeconds;
        if (bkCar == null || !bkCar.Exists()) { BkEnd(me, true); return; }
        Prof p = P(bkCar);
        float dist = 99f; try { dist = me.Position.DistanceTo(bkCar.Position); } catch { }
        if (bkSt == 1)
        {   // the handle: IV's locked-door try plays out, then the choice
            bool getting = false; try { getting = Function.Call<bool>("IS_CHAR_GETTING_IN_TO_A_CAR", me); } catch { }
            if (inCar != null) { BkEnd(me, false); return; }
            if ((age > 0.45 && !getting) || age > 1.9) { bkSt = 2; bkAt = now; ancX = -1f; Log("break-in: the choice (" + (p.access == 2 ? "KEY CLONER" : "SLIM JIM") + " / SMASH WINDOW" + (p.alarm == 1 ? ", alarmed" : "") + ")"); }
            return;
        }
        if (bkSt == 2)
        {
            if (inCar != null || dist > 4.2f || age > 14 || PEdge(PB) || KEdge(2)) { Log("break-in: choice dropped" + (dist > 4.2f ? " (walked off)" : age > 14 ? " (timed out)" : "")); BkEnd(me, true); return; }
            float ax, ay; Anchor(bkCar, false, (float)Math.Min(0.1, age), 700f, 330f, out ax, out ay);
            float x = Math.Max(20f, Math.Min(1090f, ax + 22f)), y = Math.Max(40f, Math.Min(660f, ay - 12f));
            UGlyph(x + 9f, y, "Y", "F"); TextSh(x + 24f, y, p.access == 2 ? "KEY CLONER" : "SLIM JIM");
            float y2 = y + 24f, tx = x + 24f; UGlyph(x + 9f, y2, "X", "E");
            if (p.alarm == 1) { UAlarm(x + 30f, y2); tx = x + 41f; }
            TextSh(tx, y2, "SMASH WINDOW");
            if (PEdge(PY) || KEdge(0)) { DoorGame(me, p.access == 2 ? 2 : 1); return; }
            if (PEdge(PX) || KEdge(1)) { Smash(me, p); return; }
            return;
        }
        if (bkSt == 3)
        {   // going in: until he sits (the seat takes over) or gives up
            if (inCar == bkCar || age > 9) { bkSt = 0; bkCar = null; }
            return;
        }
        if (bkSt == 4) GameTick(me, p, dt, false);
    }
    void Smash(Ped me, Prof p)
    {
        p.smash = true; nSmash++;
        try { Function.Call("LOCK_CAR_DOORS", bkCar, 7); } catch { } p.lockSet = 7;
        if (p.alarm == 1) { try { Function.Call("SET_VEH_ALARM", bkCar, true); } catch { } }
        try { Function.Call("SET_NEEDS_TO_BE_HOTWIRED", bkCar, false); } catch (Exception ex) { Log("hotwire flag: " + ex.Message); }      // ours, not IV's automatic one
        try { me.Task.ClearAll(); me.Task.EnterVehicle(bkCar, VehicleSeat.Driver); } catch (Exception ex) { Log("smash: " + ex.Message); }
        Log("break-in: SMASH WINDOW " + p.key + (p.alarm == 1 ? " (the alarm will go)" : ""));
        bkSt = 3; bkAt = DateTime.Now; ancX = -1f;
    }
    // ==== (patch_entry8) GTA 6's own break-in mini-games: one C++ "lock_pick" stick engine (MINIGAME_FINDINGS.md). Its table
    // (PSO 1aad2000), per stick: AngleMin, AngleMax (rad; GTA's angle = atan2(-x, y): 0 up, counter-clockwise - ours = 360 - its
    // degrees), the zone half-width ec and the sweet half-width e10 (rad), the fastest fill e14 and the off-spot fill e18 (s)
    static readonly float[] MG1 = { 1.5f, 4.8f, 0.5f, 0.2f, 0.25f, 17.8f };        // key 1: slim jim (the bottom half)
    static readonly float[] MG2 = { 1.5f, 4.8f, 1.8f, 0.8f, 0.25f, 17.8f };        // key 2: slim jim, easy - key 6 (the easy one-stick hotwire) is the same
    static readonly float[] MG3 = { 0f, 6.28f, 0.9f, 0.2f, 2.0f, 12f };            // key 3: key cloner (the full ring; GTA 6 makes no easy twin of it)
    static readonly float[] MG5L = { 3.15f, 6.2f, 0.8f, 0.2f, 0.25f, 17.8f };      // key 5: hotwire, the LEFT stick (the right half of its ring)
    static readonly float[] MG5R = { 0.02f, 3.12f, 0.8f, 0.2f, 0.25f, 17.8f };     // key 5: hotwire, the RIGHT stick (the left half)
    const float MG_DEAD = 0.0625f, MG_FULL = 0.9375f, MG_DRAIN = 2.5f, MG_DONE = 0.92f;      // pushed: x*x + y*y > 0.0625; on the spot: |stick| >= 0.9375
    static float Deg(float rad) { return (float)(rad * 180.0 / Math.PI); }
    static float ArcLo(float[] c) { return Norm(360f - Deg(c[1])); }      // in our degrees the arc runs clockwise from ArcLo for ArcSpan
    static float ArcSpan(float[] c) { return Deg(c[1] - c[0]); }
    static bool InArc(float[] c, float a) { return Norm(a - ArcLo(c)) <= ArcSpan(c); }
    static float MgProx(float ad, float ec, float e10)
    {   // 1 inside the sweet spot, falling to 0 at the zone's edge
        float lo = Math.Min(e10, ec); if (ec - lo < 0.001f) return ad <= ec ? 1f : 0f;
        return (ec - Math.Max(lo, Math.Min(ec, ad))) / (ec - lo);
    }
    static float MgFillTime(float e14, float e18, bool zone, float prox)
    {   // seconds for a full bar: on the spot 1.5 s at the zone's edge down to 0.4 s at the sweet spot (never under e14); off it e18
        if (!zone) return e18; float a = Math.Max(e14, 1.5f), b = Math.Max(e14, 0.4f); return a + (b - a) * prox;
    }
    static int MgFeel(float prox, float prog) { return prox <= 0f ? 0 : (int)((0.3f + 0.7f * prox) * (16000f + 12000f * Math.Min(1f, prog))); }      // rumble: rises near the spot, and with the bar
    float MgPick(float[] c)
    {   // GTA 6's 0x36f3fc0: uniform over the arc, kept ec inside its ends, fixed for the whole attempt; returned in our degrees
        float lo = c[0], hi = c[1], ec = c[2], v = lo + (float)(rnd.Next(32768) / 32767.0) * (hi - lo);
        float t = v < lo + ec ? lo + ec : Math.Min(hi - ec, v);
        return Norm(360f - Deg(t));
    }
    bool EasyMg()
    {   // GTA 6's easy mini-games setting: scripts\VIWaink.ini "EasyMinigames=1" (no file or no line = off), read at each start
        try
        {
            string f = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "scripts\\VIWaink.ini");
            if (File.Exists(f)) foreach (string ln in File.ReadAllLines(f))
            {
                string[] kv = ln.Split('='); if (kv.Length != 2 || kv[0].Trim().ToLowerInvariant() != "easyminigames") continue;
                string v = kv[1].Split(';')[0].Trim().ToLowerInvariant(); return v == "1" || v == "true" || v == "on";
            }
        }
        catch { }
        return false;
    }
    void MgStart(int key, float[] cfg, float timeout, float done, bool easy, bool arcReq)
    {
        mgKey = key; mgCfg = cfg; mgTimeout = timeout; mgDoneDelay = done; mgEasy = easy; mgArcReq = arcReq; mgHalf = ArcSpan(cfg) < 300f;
        mgFill = 0f; mgAge = 0f; mgIdle = 0f; mgDoneT = -1f; mgProx = 0f; mgHit = false; mgVx = mgVy = 0f;      // the virtual stick starts at rest
        mgSpot = MgPick(cfg); autoA = ArcLo(cfg) + 0.5f; autoHold = false;
    }
    string MgDesc()
    {
        float lo = ArcLo(mgCfg);
        return "key " + mgKey + (mgEasy ? " (easy mode on)" : "") + ", target " + mgSpot.ToString("0") + " deg (zone +-" + Deg(mgCfg[2]).ToString("0") + ", sweet +-" + Deg(mgCfg[3]).ToString("0")
            + ", arc " + lo.ToString("0") + "-" + (lo + ArcSpan(mgCfg)).ToString("0") + "), " + (mgTimeout > 0f ? "idle timeout " + mgTimeout.ToString("0") + " s" : "no timeout") + (padSeen ? " (pad)" : " (keyboard + mouse)");
    }
    // one frame of GTA 6's one-stick loop (0x36f2920); sx, sy = the stick (x right, y up). 1 = done, -1 = the idle timeout, 0 = on
    int MgStep1(float sx, float sy, float dt)
    {
        float sq = sx * sx + sy * sy, a = Ang(sx, sy), ad = ADiff(a, mgSpot), ec = Deg(mgCfg[2]);
        bool pushed = sq > MG_DEAD;
        mgHit = pushed && ad <= ec && sq >= MG_FULL * MG_FULL;
        mgProx = pushed ? MgProx(ad, ec, Deg(mgCfg[3])) : 0f;
        if (!pushed)
        {   // at rest: the bar drains (a full one in 0.4 s) and the idle timer runs
            mgFill = Math.Max(0f, mgFill - MG_DRAIN * dt); mgIdle += dt;
            return mgTimeout > 0f && mgIdle >= mgTimeout ? -1 : 0;
        }
        mgIdle = 0f;
        if (mgArcReq && !InArc(mgCfg, a)) mgFill = Math.Max(0f, mgFill - MG_DRAIN * dt);      // the hotwire's flag 4: outside its half = drain
        else mgFill += dt / MgFillTime(mgCfg[4], mgCfg[5], mgHit, mgProx);                 // pushed anywhere creeps (e18), on the spot fills fast
        if (mgFill < MG_DONE) return 0;
        mgFill = 1f; return 1;
    }
    void KbStick(float dt)
    {   // keyboard + mouse: the mouse moves a virtual stick that stays where it is put (at most fully pushed); A / D or Left / Right
        // turn the knob fully pushed (a bottom half ring: A to the left, D to the right along it, kept on it; the full ring: D clockwise)
        if (Math.Abs(mDx) + Math.Abs(mDy) > 0.5f)
        {
            mgVx += mDx * 0.025f; mgVy -= mDy * 0.025f; float l = (float)Math.Sqrt(mgVx * mgVx + mgVy * mgVy);
            if (l > 1f) { mgVx /= l; mgVy /= l; }
        }
        float turn = 0f; if (kNow[5] || kNow[9]) turn -= 1f; if (kNow[6] || kNow[10]) turn += 1f;
        if (turn == 0f) return;
        float lo = ArcLo(mgCfg), sp = ArcSpan(mgCfg);
        float a = mgVx * mgVx + mgVy * mgVy > MG_DEAD ? Ang(mgVx, mgVy) : (mgHalf ? lo + sp * 0.5f : 0f);      // from rest: the half's middle / the top
        a = Norm(a + (mgHalf ? -turn : turn) * 150f * dt);
        if (mgHalf) { float d = Norm(a - lo); if (d > sp) a = d > sp + (360f - sp) * 0.5f ? lo : lo + sp; }
        mgVx = (float)Math.Sin(a * Math.PI / 180.0); mgVy = (float)Math.Cos(a * Math.PI / 180.0);
    }
    void MgRing(float cx, float cy, float R, float a0, float span, float fill, bool cw, float lerp)
    {   // GTA 6's MeterMicrogame: diameter 180, ring 26, stroke 3 (dark), the track at 0.7, a half ring's other half a ghost at 0.15,
        // the fill (180 or 360 x progress) from white (245,245,247) to the accent pink (242,176,228); R = the ring's centre line here
        float ro = R * 90f / 77f, th = ro * 26f / 90f, st = ro * 3f / 90f;
        if (span >= 359f) UArc(cx, cy, R, th + 2f * st, 0f, 360f, 20, 16, 22, 0.85f);
        else
        {
            float ea = st / R * 57.2958f;
            UArc(cx, cy, R, th, a0 + span, a0 + 360f, 146, 128, 142, 0.15f);
            UArc(cx, cy, R, th + 2f * st, a0 - ea, a0 + span + ea, 20, 16, 22, 0.85f);
        }
        UArc(cx, cy, R, th, a0, a0 + span, 146, 128, 142, 0.7f);
        float f = Math.Max(0f, Math.Min(1f, fill)), t = Math.Max(0f, Math.Min(1f, lerp));
        int r = (int)(245f - 3f * t), g = (int)(245f - 69f * t), b = (int)(247f - 19f * t);
        if (f > 0.003f) { if (cw) UArc(cx, cy, R, th, a0, a0 + span * f, r, g, b, 0.97f); else UArc(cx, cy, R, th, a0 + span * (1f - f), a0 + span, r, g, b, 0.97f); }
    }

    void DoorGame(Ped me, int kind)
    {   // GTA 6: the slim jim = key 1 (easy mode: key 2), the key cloner = key 3; one hidden spot per attempt that never moves
        mgKind = kind; mgCar = bkCar; ancX = -1f;
        bool easy = EasyMg();
        if (kind == 1) MgStart(easy ? 2 : 1, easy ? MG2 : MG1, 7f, 0f, easy, false);
        else MgStart(3, MG3, 7f, 0.01f, easy, false);
        Take(true);
        try { me.Task.ClearAllImmediately(); } catch { }
        FaceCar(me, mgCar);
        if (kind == 1) Anim("missray1", "locked_door_loop", false); else animDict = null;
        bkSt = 4; bkAt = DateTime.Now;
        Log("break-in: " + (kind == 1 ? "SLIM JIM" : "KEY CLONER") + " on " + Key(mgCar) + " - " + MgDesc());
    }
    // one stick (R) on one ring: the slim jim (a bottom half ring on the window), the key cloner (a full ring + its target zone),
    // the easy one-stick hotwire (a bottom half ring over the roof)
    void GameTick(Ped me, Prof p, float dt, bool seat)
    {
        mgAge += dt;
        bool hot = mgKind == 3; string nm = mgKind == 1 ? "slim jim" : hot ? "hotwire" : "key cloner";
        if (!seat && (PEdge(PB) || KEdge(2))) { Log("break-in: " + nm + " given up"); BkEnd(me, true); return; }
        float e10 = Deg(mgCfg[3]);
        if (autoMode != 0 && mgAge < (seat ? 2.2f : 1.6f)) { if (autoMode == 1) { vpRx = 0f; vpRy = 0f; } else for (int i = 0; i < kAuto.Length; i++) kAuto[i] = false; }      // (patch_entry7) the test player looks first
        else if (autoMode == 1)
        {   // (test) fully pushed, swept along the arc until within the sweet spot (e10) of the target, then held
            if (!autoHold) { autoA = Math.Min(ArcLo(mgCfg) + ArcSpan(mgCfg), autoA + 75f * dt); if (ADiff(autoA, mgSpot) <= e10) autoHold = true; }
            vpRx = (float)Math.Sin(autoA * Math.PI / 180.0); vpRy = (float)Math.Cos(autoA * Math.PI / 180.0);
        }
        else if (autoMode == 2)
        {   // (test) the same with A / D
            for (int i = 0; i < kAuto.Length; i++) kAuto[i] = false;
            bool kon = mgVx * mgVx + mgVy * mgVy > MG_DEAD; float ka = Ang(mgVx, mgVy);
            if (kon && ADiff(ka, mgSpot) <= e10) autoHold = true;
            if (!autoHold) { bool cw = !kon || Norm(mgSpot - ka) < 180f; kAuto[(mgHalf ? !cw : cw) ? 6 : 5] = true; }
        }
        float sx, sy;
        if (padSeen) { sx = pRx; sy = pRy; }
        else { KbStick(dt); sx = mgVx; sy = mgVy; }
        int res = 0; bool fin = false;
        if (mgDoneT < 0f) { res = MgStep1(sx, sy, dt); if (res == 1) mgDoneT = Math.Max(0f, mgDoneDelay); }
        else { mgDoneT -= dt; fin = mgDoneT <= 0f; }
        if (res == -1)
        {   // GTA 6's idle timeout (fail 0x11f)
            Rumble(0, 0);
            if (seat)
            {   // the keyless car still needs its key: a new try
                Log("seat: " + nm + " failed - the stick rested " + mgTimeout.ToString("0") + " s (GTA 6's idle timeout), a new try");
                MgStart(mgKey, mgCfg, mgTimeout, mgDoneDelay, mgEasy, mgArcReq); Log("seat: " + nm + " on " + Key(mgCar) + " - " + MgDesc());
                return;
            }
            Log("break-in: " + nm + " failed - the stick rested " + mgTimeout.ToString("0") + " s (GTA 6's idle timeout) - back to the choice");
            AnimStop(me); Take(false); mgKind = 0; mgCar = null; bkSt = 2; bkAt = DateTime.Now; ancX = -1f;
            return;
        }
        if (mgDoneT >= 0f) Rumble(0, 0); else { int fe = MgFeel(mgProx, mgFill); Rumble(fe, mgHit ? fe * 3 / 5 : 0); }
        // draw: the slim jim on the window, the seat's rings over the roof
        float ax, ay; Anchor(mgCar, seat, (float)Math.Min(0.1, dt), 640f, seat ? 250f : 330f, out ax, out ay);
        ax = Math.Max(60f, Math.Min(1220f, ax)); ay = Math.Max(60f, Math.Min(660f, ay));
        float R = hot ? 37f : 25f, KO = hot ? 16.6f : 13.5f, lerp = mgHit ? mgProx : 0f;
        if (mgHalf) MgRing(ax, ay, R, 90f, 180f, mgFill, true, lerp);
        else
        {
            MgRing(ax, ay, R, 0f, 360f, mgFill, true, lerp);
            float ro = R * 90f / 77f, ec = Deg(mgCfg[2]);
            UArc(ax, ay, ro * 98f / 90f, ro * 8f / 90f, mgSpot - ec, mgSpot + ec, 242, 176, 228, 0.95f);      // the target zone ring (8 thick at the diameter + 16): the spot +- ec
        }
        float kx = sx, ky = sy, km = (float)Math.Sqrt(kx * kx + ky * ky); if (km > 1f) { kx /= km; ky /= km; }
        UKnob(ax + KO * kx, ay - KO * ky, hot ? 14f : 9.5f, mgDoneT >= 0f, lerp, "R", "", true);      // the knob = the stick, raw
        if (mgKind == 1) UHelp(padSeen ? "Use R to find the right spot to pop the lock." : "Use the mouse or A/D to find the right spot to pop the lock.");
        else if (hot) UHelp(padSeen ? "Use R to fill the semi-circle and hotwire the vehicle." : "Use the mouse or A/D to fill the semi-circle and hotwire the vehicle.");
        else UHelp(padSeen ? "Use R to line up and fill the circle to clone the key." : "Use the mouse or A/D to line up and fill the circle to clone the key.");
        if (!fin) return;
        // done
        Rumble(0, 0); AnimStop(me); Take(false); ancX = -1f;
        if (hot)
        {
            p.hotDone = true; nHot++; Engine(mgCar, true);
            Log("seat: hotwired " + p.key + " in " + mgAge.ToString("0.0") + " s - vehicles hotwired: " + nHot);
            mgKind = 0; mgCar = null; return;
        }
        if (mgKind == 1)
        {
            p.opened = true; p.lockSet = 0; nSlim++;
            try { Function.Call("LOCK_CAR_DOORS", mgCar, 0); Function.Call("SET_VEH_ALARM", mgCar, false); } catch { }
            Log("break-in: slim jim popped " + p.key + " in " + mgAge.ToString("0.0") + " s (no alarm) - stolen with a slim jim: " + nSlim);
        }
        else { Clone(mgCar); nClone++; p.hotDone = true; Log("break-in: key cloned " + p.key + " in " + mgAge.ToString("0.0") + " s (" + nClone + ")"); }
        if (seat) { Engine(mgCar, true); mgKind = 0; mgCar = null; return; }      // the cloner starts the engine
        try { me.Task.EnterVehicle(mgCar, VehicleSeat.Driver); } catch (Exception ex) { Log("enter: " + ex.Message); }
        mgKind = 0; bkSt = 3; bkAt = DateTime.Now;
    }

    // ---- in the seat: hotwire (or a keyless car he smashed into: the key cloner)
    void SeatCheck(Ped me, Vehicle v)
    {
        Prof p = P(v); if (p == null || p.clsIdx >= 12 || IsMine(v) || MissionCar(v)) return;
        bool keyless = p.access == 2 && !p.cloned;
        if (!p.parked || p.wasRunning || p.hotDone || !(keyless || p.needHot)) return;
        Engine(v, false); Take(true); mgCar = v; ancX = -1f; bkSt = 0; bkCar = null;
        bool easy = EasyMg();
        if (keyless)
        {   // "Keyless vehicles can't be started without a key cloner" - GTA 6's key 3
            mgKind = 4; MgStart(3, MG3, 7f, 0.01f, easy, false); animDict = null;
            Log("seat: " + p.key + " keyless - the KEY CLONER, " + MgDesc());
            return;
        }
        mgKind = 3; hwDual = !easy;      // GTA 6: key 5 = two sticks; key 6 (only in easy mode) = one stick
        if (hwDual)
        {
            MgStart(5, MG5L, -1f, 0.01f, false, true);
            hwSL = mgSpot; hwSR = Norm(360f - hwSL);      // the right stick's spot = 2 pi - the left one's: the two point at each other
            hwTL = hwTR = 0.5f; hwKbL = hwKbR = false; hwSqL = hwSqR = 0f; hwPxL = hwPxR = 0f; hwHitL = hwHitR = false;      // (patch_entry7c) keyboard knobs rest until moved
            autoL = ArcLo(MG5L) + 0.5f; autoR = ArcLo(MG5R) + 0.5f; autoHold = autoHoldR = false;
        }
        else MgStart(6, MG2, -1f, 0.01f, true, true);      // one stick on the bottom half, kept inside it (the hotwire's flag 4)
        Anim("veh@std", "hotwire", true);
        if (hwDual) Log("seat: hotwire " + p.key + " - key 5, two sticks: L target " + hwSL.ToString("0") + " deg (arc " + ArcLo(MG5L).ToString("0") + "-" + (ArcLo(MG5L) + ArcSpan(MG5L)).ToString("0")
            + "), R target " + hwSR.ToString("0") + " deg (arc " + ArcLo(MG5R).ToString("0") + "-" + (ArcLo(MG5R) + ArcSpan(MG5R)).ToString("0") + "), zone +-" + Deg(MG5L[2]).ToString("0")
            + ", sweet +-" + Deg(MG5L[3]).ToString("0") + ", no timeout" + (padSeen ? " (pad)" : " (keyboard + mouse)"));
        else Log("seat: hotwire " + p.key + " - one stick, " + MgDesc());
    }
    void SeatTick(Ped me, Vehicle inCar, float dt)
    {
        if (inCar == null || inCar != mgCar || mgCar == null || !mgCar.Exists()) { Log("seat: left before the engine started"); BkEnd(me, true); return; }
        Engine(mgCar, false);
        if (PEdge(PY) || KEdge(0))
        {   // out again (his control is ours while he works on it)
            BkEnd(me, true); try { Function.Call("TASK_LEAVE_CAR", me, inCar); } catch { } return;
        }
        Prof p = P(mgCar);
        if (mgKind == 4 || !hwDual) { GameTick(me, p, dt, true); return; }
        // GTA 6's hotwire (key 5): two sticks, each on its own half, the spots mirror images; one shared bar, no timeout
        mgAge += dt;
        float loL = ArcLo(MG5L), spL = ArcSpan(MG5L), loR = ArcLo(MG5R), spR = ArcSpan(MG5R);
        if (autoMode != 0 && mgAge < 2.2f) { if (autoMode == 1) { vpLx = 0f; vpLy = 0f; vpRx = 0f; vpRy = 0f; } }      // (patch_entry7) the test player looks first
        else if (autoMode != 0)
        {   // (test) both fully pushed, each swept along its half until within the sweet spot of its target, then held
            if (!autoHold) { autoL = Math.Min(loL + spL, autoL + 70f * dt); if (ADiff(autoL, hwSL) <= Deg(MG5L[3])) autoHold = true; }
            if (!autoHoldR) { autoR = Math.Min(loR + spR, autoR + 55f * dt); if (ADiff(autoR, hwSR) <= Deg(MG5R[3])) autoHoldR = true; }
            if (autoMode == 1) { vpLx = (float)Math.Sin(autoL * Math.PI / 180.0); vpLy = (float)Math.Cos(autoL * Math.PI / 180.0); vpRx = (float)Math.Sin(autoR * Math.PI / 180.0); vpRy = (float)Math.Cos(autoR * Math.PI / 180.0); }
            else { hwTL = (autoL - loL) / spL; hwTR = (loR + spR - autoR) / spR; hwKbL = hwKbR = true; }
        }
        float lx, ly, rx, ry;
        if (padSeen) { lx = pLx; ly = pLy; rx = pRx; ry = pRy; }
        else
        {   // W / S walk the left knob along its half, the mouse (or Up / Down) the right one; moved once = fully pushed from then on
            if (autoMode == 0)
            {
                if (kNow[3]) hwTL -= dt * 0.8f; if (kNow[4]) hwTL += dt * 0.8f;
                hwTR += mDy * 0.0045f; if (kNow[7]) hwTR -= dt * 0.8f; if (kNow[8]) hwTR += dt * 0.8f;
                if (kNow[3] || kNow[4]) hwKbL = true;
                if (kNow[7] || kNow[8] || Math.Abs(mDy) > 0.5f) hwKbR = true;
            }
            hwTL = Math.Max(0f, Math.Min(1f, hwTL)); hwTR = Math.Max(0f, Math.Min(1f, hwTR));
            hwAL = loL + hwTL * spL; hwAR = loR + spR - hwTR * spR;      // 0 = the top of each half, 1 = the bottom
            lx = ly = rx = ry = 0f;
            if (hwKbL) { lx = (float)Math.Sin(hwAL * Math.PI / 180.0); ly = (float)Math.Cos(hwAL * Math.PI / 180.0); }
            if (hwKbR) { rx = (float)Math.Sin(hwAR * Math.PI / 180.0); ry = (float)Math.Cos(hwAR * Math.PI / 180.0); }
        }
        // GTA 6's two-stick loop: a stick counts only pushed and not being let go (its x*x + y*y not falling more than 0.0625 a frame)
        float sqL = lx * lx + ly * ly, sqR = rx * rx + ry * ry, aL = Ang(lx, ly), aR = Ang(rx, ry);
        bool actL = sqL > MG_DEAD && (sqL - hwSqL >= 0f || Math.Abs(sqL - hwSqL) <= MG_DEAD), actR = sqR > MG_DEAD && (sqR - hwSqR >= 0f || Math.Abs(sqR - hwSqR) <= MG_DEAD);
        hwSqL = sqL; hwSqR = sqR;
        float ecL = Deg(MG5L[2]), ecR = Deg(MG5R[2]), dL = ADiff(aL, hwSL), dR = ADiff(aR, hwSR);
        hwHitL = actL && dL <= ecL && sqL >= MG_FULL * MG_FULL; hwHitR = actR && dR <= ecR && sqR >= MG_FULL * MG_FULL;
        hwPxL = actL ? MgProx(dL, ecL, Deg(MG5L[3])) : 0f; hwPxR = actR ? MgProx(dR, ecR, Deg(MG5R[3])) : 0f;
        bool fin = false;
        if (mgDoneT < 0f)
        {
            if (!actL || !actR || !InArc(MG5L, aL) || !InArc(MG5R, aR)) mgFill = Math.Max(0f, mgFill - MG_DRAIN * dt);      // either let go or off its half: drain
            else mgFill += dt / MgFillTime((MG5L[4] + MG5R[4]) * 0.5f, (MG5L[5] + MG5R[5]) * 0.5f, hwHitL && hwHitR, Math.Min(1f, (hwPxL + hwPxR) * 0.5f));
            if (mgFill >= MG_DONE) { mgFill = 1f; mgDoneT = Math.Max(0f, mgDoneDelay); }
        }
        else { mgDoneT -= dt; fin = mgDoneT <= 0f; }
        if (mgDoneT >= 0f) Rumble(0, 0); else Rumble(MgFeel(hwPxL, mgFill), MgFeel(hwPxR, mgFill));      // each stick's own motor
        // draw: ") (" over the car - L's ring on the left (its stick on the right half), R's on the right; the fill climbs from the bottom
        float ax, ay; Anchor(mgCar, true, (float)Math.Min(0.1, dt), 640f, 250f, out ax, out ay);
        ax = Math.Max(110f, Math.Min(1170f, ax)); ay = Math.Max(60f, Math.Min(640f, ay));
        const float R = 37f, KO = 16.6f;
        float off = R * 100f / 77f, cL = ax - off, cR = ax + off, lL = hwHitL ? hwPxL : 0f, lR = hwHitR ? hwPxR : 0f;      // GTA 6: the centres at -100 / +100 on a 180 diameter
        MgRing(cL, ay, R, 0f, 180f, mgFill, false, lL);
        MgRing(cR, ay, R, 180f, 180f, mgFill, true, lR);
        float k1 = lx, k2 = ly, km = (float)Math.Sqrt(k1 * k1 + k2 * k2); if (km > 1f) { k1 /= km; k2 /= km; }
        UKnob(cL + KO * k1, ay - KO * k2, 14f, mgDoneT >= 0f, lL, "L", "W/S", false);
        k1 = rx; k2 = ry; km = (float)Math.Sqrt(k1 * k1 + k2 * k2); if (km > 1f) { k1 /= km; k2 /= km; }
        UKnob(cR + KO * k1, ay - KO * k2, 14f, mgDoneT >= 0f, lR, "R", "", true);
        UHelp(padSeen ? "Bring together L and R at the right spots to fill the semi-circles." : "Bring together W/S and the mouse at the right spots to fill the semi-circles.");
        if (!fin) return;
        p.hotDone = true; nHot++;
        Rumble(0, 0); AnimStop(me); Take(false); Engine(mgCar, true);
        Log("seat: hotwired " + p.key + " in " + mgAge.ToString("0.0") + " s - vehicles hotwired: " + nHot);
        mgKind = 0; mgCar = null; ancX = -1f;
    }

    // ---- tests (phone_wkspawn.txt): "enter", "vpad <buttons hex> <lx> <ly> <rx> <ry>" / "vpad off", "bkauto 0|1|2"
    bool BkTest(Ped me, string[] a)
    {
        System.Globalization.CultureInfo ic = System.Globalization.CultureInfo.InvariantCulture;
        if (a[0] == "leave")
        {   // (patch_entry8b) still in a car? say so, then out beside it
            Vehicle cv = null; try { if (me.isInVehicle()) cv = me.CurrentVehicle; } catch { }
            if (cv == null) { Log("test: leave - already out"); return true; }
            bool cc = true; try { cc = Player.CanControlCharacter; } catch { }
            Log("test: leave - STILL IN " + Key(cv) + " (game " + mgKind + ", control taken " + ctrlTaken + ", can control " + cc + ", anim " + (animDict ?? "-") + ") - warped out");
            if (mgKind != 0 || bkSt != 0) BkEnd(me, true);
            Take(false);
            try { Vector3 o = cv.GetOffsetPosition(new Vector3(-2.6f, 0f, 0f)); Function.Call("WARP_CHAR_FROM_CAR_TO_COORD", me, o.X, o.Y, o.Z); } catch (Exception ex) { Log("leave: " + ex.Message); }
            return true;
        }
        if (a[0] == "enter")
        {
            Vehicle c = null; float bd = 9f;
            Vehicle cur = null; try { if (me.isInVehicle()) cur = me.CurrentVehicle; } catch { }
            for (int i = testCars.Count - 1; i >= 0 && c == null; i--) { try { Vehicle q = testCars[i]; if (q != null && q.Exists() && q != cur && q.Position.DistanceTo(me.Position) < 30f) c = q; } catch { } }      // (patch_entry7; w1653: 12 m missed the spawned car and a passing CABBY was taken)
            if (c == null) try { foreach (Vehicle q in World.GetVehicles(me.Position, 9f)) { if (q == cur) continue; float d = q.Position.DistanceTo(me.Position); if (d < bd) { bd = d; c = q; } } } catch { }
            bool warp = a.Length > 1 && a[1] == "warp";      // (NX3) the enter task stuck at the Infernus' open door once: "enter warp"
            if (warp && cur != null) { Log("test: enter warp - already in " + Key(cur)); return true; }      // (in: never into another car)
            if (c != null) { try { if (warp) me.WarpIntoVehicle(c, VehicleSeat.Driver); else me.Task.EnterVehicle(c, VehicleSeat.Driver); } catch (Exception ex) { Log("test: enter - " + ex.Message); } Log("test: enter " + (warp ? "(warp) " : "") + Key(c)); } else Log("test: enter - " + (cur != null ? "already in " + Key(cur) : "no car"));
            return true;
        }
        if (a[0] == "wander")
        {   // (patch_entry7b) drive the streets with IV's own AI
            float sp = 10f; if (a.Length > 1) float.TryParse(a[1], System.Globalization.NumberStyles.Float, ic, out sp);
            Vehicle cv = null; try { if (me.isInVehicle()) cv = me.CurrentVehicle; } catch { }
            if (cv != null) { try { Function.Call("TASK_CAR_DRIVE_WANDER", me, cv, sp, 2); } catch (Exception ex) { Log("test wander: " + ex.Message); } Log("test: wander " + sp + " m/s"); }
            else Log("test: wander - not in a car");
            return true;
        }
        if (a[0] == "stopdrive") { try { me.Task.ClearAll(); } catch { } Log("test: stopdrive"); return true; }
        if (a[0] == "vpad")
        {
            if (a.Length > 1 && a[1] == "off") { vpOn = false; vpB = 0; Log("test: vpad off"); return true; }
            vpOn = true; try { vpB = Convert.ToUInt16(a[1], 16); } catch { vpB = 0; }
            float[] st = new float[4]; for (int i = 0; i < 4; i++) if (a.Length > 2 + i) float.TryParse(a[2 + i], System.Globalization.NumberStyles.Float, ic, out st[i]);
            vpLx = st[0]; vpLy = st[1]; vpRx = st[2]; vpRy = st[3]; Log("test: vpad " + a[1]); return true;
        }
        if (a[0] == "bkauto") { int m = 0; if (a.Length > 1) int.TryParse(a[1], out m); autoMode = m; if (m == 1) vpOn = true; if (m == 2) { vpOn = false; padSeen = false; } for (int i = 0; i < kAuto.Length; i++) kAuto[i] = false; Log("test: autopilot " + m); return true; }
        return false;
    }

    // ---- the shops
    void Blips()
    {
        bool made = false;
        foreach (Shop s in shops)
        {
            if (s.blipH != 0) continue;
            try
            {   // (patch_shop6c) the game's own sprite numbers: 75 spray shop, 79 car, 32 Brucie
                GTA.Native.Pointer bp = typeof(int); Function.Call("ADD_BLIP_FOR_COORD", s.p.X, s.p.Y, s.p.Z, bp); s.blipH = bp;
                if (s.blipH == 0) { s.blipH = -1; continue; }
                int spr = s.kind == "pns" ? 75 : s.kind == "chop" ? 79 : 78;      // (patch_audit3: export = IV's dollar)
                Function.Call("CHANGE_BLIP_SPRITE", s.blipH, spr);
                Function.Call("CHANGE_BLIP_NAME_FROM_ASCII", s.blipH, s.name);
                Function.Call("SET_BLIP_AS_SHORT_RANGE", s.blipH, false);
                made = true; Log("blip " + s.id + ": sprite " + spr + " (" + s.blipH + ")");
            }
            catch (Exception ex) { Log("blip " + s.id + ": " + ex.Message); s.blipH = -1; }
        }
        if (made)
        {   // VIMinimap keeps these on the minimap
            float[] sp = new float[shops.Count * 2]; for (int i = 0; i < shops.Count; i++) { sp[i * 2] = shops[i].p.X; sp[i * 2 + 1] = shops[i].p.Y; }
            try { AppDomain.CurrentDomain.SetData("VI.Waink.ShopPos", sp); } catch { }
        }
    }
    int GameDay() { try { return Function.Call<int>("GET_CURRENT_DAY_OF_WEEK"); } catch { return 0; } }
    // ---- the shop screen (patch_shop6: GTA 6's Pay 'n' Spray)
    static readonly int[] PAINT = { 27, 89, 112, 12, 63, 0 };      // (iFruit's swatches: red, taxi yellow, white, silver, striking blue, black - IV's carcols.dat)
    // (1207e) GTA 6's respray is a GRID of the game's own colours, named. IV's carcols.dat IS that table, so read it
    // once (index = the colour id CHANGE_CAR_COLOUR takes, name = the file's own name) and fall back to PAINT.
    static List<int> palId; static List<string> palName;
    void PalLoad()
    {
        if (palId != null) return;
        palId = new List<int>(); palName = new List<string>();
        try
        {
            string p = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"common\data\carcols.dat");
            if (File.Exists(p))
            {
                bool inCol = false; int idx = 0;
                foreach (string raw in File.ReadAllLines(p))
                {
                    string ln = raw.Trim();
                    if (ln.Length == 0 || ln.StartsWith("#")) continue;
                    if (ln == "col") { inCol = true; continue; }
                    if (ln == "car" || ln.StartsWith("car ") || ln.StartsWith("car\t")) { inCol = false; break; }
                    if (!inCol) continue;
                    string[] a = ln.Split(new char[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
                    if (a.Length < 4) continue;
                    // the comment is "<index> <colour name>"; multi-colour entries (1,2,3,4, RGB lists) are not swatches
                    string name = null; int h = raw.IndexOf('#');
                    if (h >= 0) { name = raw.Substring(h + 1).Trim(); int t = name.IndexOf('\t'); if (t > 0) name = name.Substring(0, t).Trim(); }
                    if (string.IsNullOrEmpty(name)) name = a[a.Length - 1];
                    if (name.IndexOf(',') >= 0) { idx++; continue; }
                    string[] nt = name.Split(new char[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
                    int first = 0; if (nt.Length > 1) { bool allDig = true; foreach (char ch in nt[0]) if (ch < '0' || ch > '9') { allDig = false; break; } if (allDig) first = 1; }
                    if (nt.Length > first) name = string.Join(" ", nt, first, nt.Length - first);
                    if (name.Length == 0) { idx++; continue; }
                    palId.Add(idx); palName.Add(name);
                    idx++;
                }
            }
        }
        catch (Exception ex) { Log("palette: " + ex.Message); }
        if (palId.Count == 0)
        {
            for (int i = 0; i < PAINT.Length; i++) { palId.Add(PAINT[i]); palName.Add("Colour " + (i + 1)); }
        }
        if (palId.Count > 64) { palId.RemoveRange(64, palId.Count - 64); palName.RemoveRange(64, palName.Count - 64); }      // the grid stays a screen
        Log("respray palette: " + palId.Count + " colours from carcols.dat");
    }
    int PalCount() { PalLoad(); return palId.Count; }
    int PalId(int i) { PalLoad(); return (i >= 0 && i < palId.Count) ? palId[i] : 0; }
    string PalName(int i) { PalLoad(); return (i >= 0 && i < palName.Count) ? palName[i] : ""; }
    List<string> shopRowIds = new List<string>(); string shopDump = null; int shopSelIdx;
    Vehicle repairV; DateTime repairAt = DateTime.MinValue; int repairCost0;
    int paintO1 = -1, paintO2 = -1; int paintIdx = -1; Vehicle paintVeh; int shopCam; Shop camShop;
    string shopNote, regNoteWas; DateTime shopNoteAt = DateTime.MinValue, regAt = DateTime.MinValue;
    void ShopNote(string t) { shopNote = t; shopNoteAt = DateTime.Now; Log("shop note: " + t); }
    static string GarageNote() { try { return AppDomain.CurrentDomain.GetData("VI.GarageNote") as string; } catch { return null; } }
    string ShopArea(Shop s)
    {
        if (s.area == null)
        {
            string k = ""; try { k = Function.Call<string>("GET_NAME_OF_ZONE", s.p.X, s.p.Y, s.p.Z) ?? ""; } catch { }
            string t = Gxt(k); s.area = (t.Length > 0 ? t : k).ToUpperInvariant(); Log("shop " + s.id + " area: " + k + " = " + s.area);
        }
        return s.area;
    }
    // (1209, P8) what he can pay with: the wallet + VI Bank's account (Balance already holds what a card put in the wallet,
    // so the wallet part is VIBank.Wallet then); no VI Bank = the cash. -1 = not known
    long Funds()
    {
        try
        {
            AppDomain d = AppDomain.CurrentDomain; object al = d.GetData("VIBank.Alive");
            long cash = Math.Max(0, (long)Player.Money);
            if (!(al is int) || Math.Abs(Environment.TickCount - (int)al) > 3000) return cash;
            object b = d.GetData("VIBank.Balance"), w = d.GetData("VIBank.Wallet");
            long bl = b is long ? (long)b : b is int ? (int)b : 0, wl = w is long ? (long)w : w is int ? (int)w : cash;
            return Math.Max(0, wl) + Math.Max(0, bl);
        }
        catch { return -1; }
    }
    void GarageSlots(out int slots, out int used)
    {   // his garages (VIGarage's feed G|id|name|area|price|slots|owned|used|...)
        slots = 0; used = 0; string g = null; try { g = AppDomain.CurrentDomain.GetData("VI.Garage") as string; } catch { }
        if (g == null) return;
        foreach (string ln in g.Split('\n'))
        {
            if (!ln.StartsWith("G|")) continue; string[] a = ln.Split('|'); if (a.Length < 8 || a[6] != "1") continue;
            int sl, us; int.TryParse(a[5], out sl); int.TryParse(a[7], out us); slots += sl; used += us;
        }
    }
    static string Clean(string t) { return (t ?? "").Replace("|", " ").Replace("\n", " "); }
    // ---- (1209b, Nexus P5, Fantajii: "a mod shop at the Pay 'n' Spray - nitrous, engine upgrades, neon") VI Drive fits the parts and
    // runs them; this menu sells them. Parts stay on registered vehicles (VI Drive keeps them per garage car), a stolen one keeps
    // them while he has it. No rows when VI Drive (or its parts) is off.
    static readonly int[] ENGINE_PRICE = { 1500, 3000, 5000 };
    const bool NeonReady = true;      // (1210 e) held back from 1.1; (1.2, 1211) back: his "fix the underlight"
    const int NITRO_PRICE = 5000, NEON_PRICE = 1000, NEON_CHANGE = 250;      // (1210) nitrous at GTA 6's $5,000
    bool ModState(Vehicle v, out int engine, out bool nitro, out int neon, out string neonName)
    {
        engine = 0; nitro = false; neon = -1; neonName = "";
        Func<Vehicle, string> pf = null; try { pf = AppDomain.CurrentDomain.GetData("VI.Drive.Parts") as Func<Vehicle, string>; } catch { }
        if (pf == null) return false;
        string s = null; try { s = pf(v); } catch (Exception ex) { Log("parts: " + ex.Message); return false; }
        if(s==null)return false;
        string[] a = s.Split('|');
        if (a.Length > 0) int.TryParse(a[0], out engine);
        nitro = a.Length > 1 && a[1] == "1";
        if (a.Length > 2 && !int.TryParse(a[2], out neon)) neon = -1;
        neonName = a.Length > 3 ? a[3] : "";
        return true;
    }
    int ModPrice(string part, int engine, bool nitro, int neon)
    {
        if (part == "engine") return engine >= 3 ? 0 : ENGINE_PRICE[Math.Max(0, engine)];
        if (part=="lift")return 1200;
        if (part=="standard")return 0;
        if (part == "nitro") return nitro ? 0 : NITRO_PRICE;
        if (part == "neon") return neon >= 0 ? NEON_CHANGE : NEON_PRICE;
        return 0;
    }
    void ModRows(System.Text.StringBuilder sb, Vehicle v, bool mine, bool cop)
    {
        int en, ne; bool nx; string nn;
        if (!ModState(v, out en, out nx, out ne, out nn)) return;
        long funds = Funds();
        string keep = mine ? "Stays on this registered vehicle" : "Register the vehicle to keep its parts";
        int pe = ModPrice("engine", en, nx, ne), pn = ModPrice("nitro", en, nx, ne), pl = ModPrice("neon", en, nx, ne);
        bool be = !cop && pe > 0 && (funds < 0 || funds >= pe), bn = !cop && pn > 0 && (funds < 0 || funds >= pn), bl = !cop && (funds < 0 || funds >= pl);
        string poor = "Not enough money - you have $" + Math.Max(0, funds).ToString("N0") + " (cash + bank)";
        Row(sb, "mod_engine", "Engine", pe, be, en >= 3 ? "check" : be ? "" : "lock", "ENGINE",
            "Three matched stages of engine tuning, shift assist and cornering grip.", en >= 3 ? "check" : cop ? "lock" : be ? "car" : "warn",
            cop ? "Police vehicles can't be modified" : en >= 3 ? "Stage 3 of 3 - fully tuned" : pe > 0 && !be ? poor : "Stage " + en + " of 3 - " + keep, "cost");
        Row(sb, "mod_nitro", "Nitrous", pn, bn, nx ? "check" : bn ? "" : "lock", "NITROUS",
            "A nitrous kit: hold Left Shift (pad A) at full throttle - blue flames and a burst of speed. It refills by itself.", nx ? "check" : cop ? "lock" : bn ? "car" : "warn",
            cop ? "Police vehicles can't be modified" : nx ? "Fitted" : !bn ? poor : keep, "cost");
        var stance=AppDomain.CurrentDomain.GetData("VI.Drive.Lift") as Func<Vehicle,int>;
        int state=-1;try{if(stance!=null && !cop)state=stance(v);}catch{}
        if(state>=0){
            bool lift=state==0;
            int cost=ModPrice(lift?"lift":"standard",en,nx,ne);
            bool ok=funds<0 || funds>=cost;
            Row(sb,lift?"mod_lift":"mod_standard",lift?"Lift kit":"Remove lift",cost,ok,ok?"":"lock","SUSPENSION",
                lift?"Raise the body 35 mm. Remove lowering kits first. Visual only.":"Return to standard height.",ok?"car":"lock",ok?keep:poor,"cost");
        }
        if (NeonReady) Row(sb, "mod_neon", ne >= 0 ? "Neon colour" : "Neon", pl, bl, bl ? "" : "lock", "NEON",
            ne >= 0 ? "Change the underglow colour." : "Underglow lights under the vehicle.", cop ? "lock" : bl ? (ne >= 0 ? "check" : "car") : "warn",
            cop ? "Police vehicles can't be modified" : !bl ? poor : ne >= 0 ? "Now " + nn + " - next colour on Enter" : keep, "cost");
    }
    void ModBuy(Vehicle v, string part, bool cop)
    {
        int en, ne; bool nx; string nn;
        if (part == "neon" && !NeonReady) { Log("mod neon refused (held back)"); return; }
        if (cop || !ModState(v, out en, out nx, out ne, out nn)) { Log("mod " + part + " refused (" + (cop ? "police vehicle" : "VI Drive off") + ")"); return; }
        int price = ModPrice(part, en, nx, ne); if (price <= 0 && part!="standard") { Log("mod " + part + ": nothing to fit"); return; }
        Func<Vehicle, string, string> fit = null; try { fit = AppDomain.CurrentDomain.GetData("VI.Drive.Fit") as Func<Vehicle, string, string>; } catch { }
        if (fit == null) { ShopNote("Parts are off - turn them on in Options"); return; }
        string label = part=="lift"?"Lift kit":part=="standard"?"Standard height": part == "engine" ? "Engine stage " + (en + 1) : part == "nitro" ? "Nitrous kit" : ne >= 0 ? "Neon colour" : "Neon";
        if (price>0 && !Pay(price, label)) { ShopNote("Not enough money"); return; }
        string note = null; try { note = fit(v, part); } catch (Exception ex) { Log("fit " + part + ": " + ex.Message); }
        if (note == null) { if(price>0)Deposit(price, label + " refund"); ShopNote("Couldn't fit that - refunded"); Log("mod " + part + ": not fitted, $" + price + " back"); return; }
        ShopNote(note); Log("mod " + part + ": $" + price + " - " + note);
    }
    void Row(System.Text.StringBuilder sb, string id, string label, int price, bool on, string icon, string title, string desc, string sicon, string stext, string pkind)
    { sb.Append("S|" + id + "|" + label + "|" + price + "|" + (on ? 1 : 0) + "|" + icon + "|" + title + "|" + Clean(desc) + "|" + sicon + "|" + Clean(stext) + "|" + pkind + "\n"); shopRowIds.Add(id); }      // (1207e) the order iFruit lists them in, so tests can pick a row by index
    void RepairTick()
    {   // (1207e) the dip is over: car fixed, screen back
        if (DateTime.Now < repairAt) return;
        repairAt = DateTime.MinValue;
        Vehicle v = repairV; repairV = null;
        try { if (v != null && v.Exists()) Function.Call("FIX_CAR", v); } catch { }
        try { Function.Call("DO_SCREEN_FADE_IN", 300); } catch { }
        ShopNote("Repaired for $" + repairCost0.ToString("N0")); Log("repair done: " + repairCost0);
    }
    bool InShop(Shop s, Ped me)
    {   // inside the shop: past its door when it has one (patch_price1), by its inside point, else near it
        if (s.depth > 0f)
        {
            Vector3 q = me.Position; try { if (me.isInVehicle()) q = me.CurrentVehicle.Position; } catch { }
            Vector3 r = q - s.door; float a = r.X * s.inward.X + r.Y * s.inward.Y, lat = Math.Abs(r.X * s.inward.Y - r.Y * s.inward.X);
            bool inside = a > 1.6f && a < s.depth && lat < s.halfW && Math.Abs(r.Z) < 4f;
            if (a > -30f && a < s.depth + 6f && lat < 12f && Math.Abs(r.Z) < 6f && (DateTime.Now - s.LogAt).TotalSeconds > 1.0)
            { s.LogAt = DateTime.Now; Log("door " + s.id + ": car " + a.ToString("0.0") + " m in, " + lat.ToString("0.0") + " m aside" + (inside ? " - INSIDE" : "")); }
            return inside;
        }
        if (s.inR > 0f) return D2(s.inside, me.Position) < s.inR && Math.Abs(s.inside.Z - me.Position.Z) < 4f;
        return D2(s.p, me.Position) < 13f && Math.Abs(s.p.Z - me.Position.Z) < 8f;
    }
    void Shops(Ped me, Vehicle v)
    {
        Shop near = null;
        if (mgKind != 0 || bkSt != 0)
        {   // (1207g) a hotwire / break-in is on screen: the shop waits for it (v1219 drew both at once)
            if (shopShown) { shopShown = false; shopVeh = null; Menu(null); Log("shop: closed - the car is being broken into"); }
            return;
        }
        if (v != null && Mission()) v = null;      // (patch_audit1: no shop for a mission car / during a mission)
        if (v != null) foreach (Shop s in shops) if (InShop(s, me)) near = s;
        float spd = 0f; try { if (v != null) spd = v.Speed; } catch { }
        if (near != atShop) { atShop = near; shopShown = false; shopVeh = null; }
        if (atShop == null || v == null) { Menu(null); return; }
        int wanted = 0; try { wanted = Player.WantedLevel; } catch { }
        if (wanted > 0)
        {   // (patch_waink9) GTA 6: no shop while the cops are after you - the screen closes, the drive-in takes him out again
            if (shopShown && shopVeh == v)
            {
                Log("shop: " + atShop.id + " closed - wanted level " + wanted);
                try { AppDomain.CurrentDomain.SetData("VI.Waink.ShopCmd", null); } catch { }
                shopVeh = null; if (entState == 2) entExit = true; else shopShown = false;
            }
            else if (entState == 2 && !entExit) { entExit = true; Log("shop: " + atShop.id + " - wanted in the bay, driving out"); }
            if (entState == 0 || entState == 2) CopNote(atShop, wanted, entState == 2 ? "in the bay" : "inside");
            Menu(null); return;
        }
        // (1207e) GTA 6's drive-in prompt: rolling up to the bay in a car, before the screen takes over
        if (!shopShown && spd < 9f && entState == 0 && mgKind == 0 && bkSt == 0)
        {
            try
            {
                UHelp(atShop.kind == "pns" ? "PAY 'N' SPRAY - DRIVE IN" : atShop.kind == "chop" ? "CHOP SHOP - DRIVE IN" : "EXOTIC EXPORTS - STOP HERE");
                UiFlush();
            }
            catch { }
        }
        if (!shopShown && spd < 1.5f && entState != 1 && entState != 3) { shopShown = true; shopVeh = v; Log("at " + atShop.id + " in " + Key(v) + " (tracker " + tr0(v) + ", level " + pnsLevel + (P(v).known ? ", recognised" : "") + ")"); }
        if (!shopShown || shopVeh != v) { Menu(null); return; }
        Prof p = P(v); int tr = Tracker(p); bool mine = IsMine(v); int day = GameDay();
        if (day != salesDay) { salesDay = day; salesToday = 0; Save(); }
        bool cop = p.clsIdx == 12, canSell = false, canReg = false;      // (patch_waink9: no "hot" - no shop while wanted)
        int hp = Health(v), eng = 1000; try { eng = (int)v.EngineHealth; } catch { }
        int dmg = Math.Max(0, 1000 - Math.Min(hp, Math.Max(0, eng)));
        if(Array.IndexOf(new int[]{unchecked((int)0x917E23EE),unchecked((int)0x40B920AA),unchecked((int)0x7B87978E),unchecked((int)0x07809DE6),unchecked((int)0x9000BBE9),unchecked((int)0xF23344D4),unchecked((int)0xA0D79A5A),unchecked((int)0xA3B3FAE1),unchecked((int)0xFF6173DF),unchecked((int)0xCF90F7CC),unchecked((int)0xCAD11693),unchecked((int)0xAF435F78),unchecked((int)0xB5F6F3A6),unchecked((int)0x186A3FB9),unchecked((int)0x8A215C1F),unchecked((int)0x63A8A015),unchecked((int)0x59552979),unchecked((int)0x2CC72055),unchecked((int)0x52B49A84),unchecked((int)0x77C52EF6),unchecked((int)0xDA8CD64E),unchecked((int)0xD5F861A1),unchecked((int)0x5E298EBB),unchecked((int)0x703D32DE),unchecked((int)0x4AF5684B),unchecked((int)0xC7F914D5),unchecked((int)0x368C721E),unchecked((int)0xA81B7936),unchecked((int)0xAAB1854C),unchecked((int)0x3F353D0B),unchecked((int)0x93FD75C4),unchecked((int)0x3A93A3BE),unchecked((int)0x87473D32),unchecked((int)0xF6D81EC6),unchecked((int)0x16740AFE),unchecked((int)0x705D338E),unchecked((int)0x0C86D528),unchecked((int)0x3C8F4320),unchecked((int)0x39B62575),unchecked((int)0x5D30EC6A),unchecked((int)0x2B0C0821),unchecked((int)0x02C0378A),unchecked((int)0x7E22AE71),unchecked((int)0xFE371BA3),unchecked((int)0xFA039338),unchecked((int)0x178CCE4A),unchecked((int)0xED4579C0),unchecked((int)0x5E725C1C),unchecked((int)0x89F23463),unchecked((int)0xFB9A17B1),unchecked((int)0x0A02B482),unchecked((int)0x329C05B8),unchecked((int)0xC07B2174),unchecked((int)0x78BE7972),unchecked((int)0xC80BC6E7),unchecked((int)0x4F3BE810),unchecked((int)0xF0C59934),unchecked((int)0x7DB2D1E7),unchecked((int)0xBBA10710),unchecked((int)0xD5D2EB14),unchecked((int)0x23DD91C9),unchecked((int)0x11A31988),unchecked((int)0xE7C34605),unchecked((int)0xF743E506),unchecked((int)0x4A8D0B97),unchecked((int)0xDC982FAB),unchecked((int)0xFB886FCB),unchecked((int)0x024E7D53),unchecked((int)0x5AB3AE20),unchecked((int)0x8BA9900B),unchecked((int)0x762C650D),unchecked((int)0x79A36F0F),unchecked((int)0x77586A75),unchecked((int)0xF98BEEDE),unchecked((int)0x024C805F),unchecked((int)0x27184A0E),unchecked((int)0xEFE25ABF),unchecked((int)0x9793AA1F),unchecked((int)0x4D0C1511),unchecked((int)0x8613871F),unchecked((int)0x6AC4507D),unchecked((int)0x3FB3746C),unchecked((int)0x389F6640),unchecked((int)0x604A3595),unchecked((int)0x0B720BE6),unchecked((int)0x026CF9E0),unchecked((int)0x2EF9ED39),unchecked((int)0x52E9B548),unchecked((int)0x1A4CC40F),unchecked((int)0x63625639),unchecked((int)0xF1A772C5),unchecked((int)0xC3D71A55),unchecked((int)0x4248976E),unchecked((int)0x791B8517),unchecked((int)0x5413BB04),unchecked((int)0x9F56D151),unchecked((int)0x7BDD896F),unchecked((int)0x8F22AFFD),unchecked((int)0xBB0D07D1),unchecked((int)0x81D79567),unchecked((int)0xEBA76909),unchecked((int)0x2191BD09),unchecked((int)0x9D7934DE),unchecked((int)0x48B08B4E),unchecked((int)0x90621AB0),unchecked((int)0x7D9E7525),unchecked((int)0x64FC3867),unchecked((int)0xF231D2D0),unchecked((int)0xC510788E),unchecked((int)0x7496579F),unchecked((int)0xE644BAFA),unchecked((int)0xCAA28242),unchecked((int)0xEF404B7D),unchecked((int)0xA3E2B4BB),unchecked((int)0x119D903B),unchecked((int)0xDCC02675),unchecked((int)0x9B7E9E3F),unchecked((int)0x29C2BACD),unchecked((int)0x73A6CE94),unchecked((int)0xA8E03906),unchecked((int)0x1A6F1C2A),unchecked((int)0x411AE871),unchecked((int)0xE0B6A7A2),unchecked((int)0xBD1CE073),unchecked((int)0xA9AF3994),unchecked((int)0x17BE95B9),unchecked((int)0xA7CDB91D),unchecked((int)0x1B1D9FC3),unchecked((int)0x240AB19D),unchecked((int)0xE306AF92),unchecked((int)0x710DCBA6),unchecked((int)0xCB01FE79),unchecked((int)0xA614349E),unchecked((int)0x4761F73F),unchecked((int)0xEC1840A5),unchecked((int)0x7E076489),unchecked((int)0x102AE139),unchecked((int)0x81F8C4D3),unchecked((int)0x8FA36028),unchecked((int)0xD89EF21E),unchecked((int)0x76A7AE3D),unchecked((int)0xD6DCEF7A),unchecked((int)0xB94D345B),unchecked((int)0x995BF4ED),unchecked((int)0x70212204),unchecked((int)0x4FF0E218),unchecked((int)0x87C64E72),unchecked((int)0xD0EA60AD),unchecked((int)0xE151018A),unchecked((int)0x3A48B378),unchecked((int)0x9700ECDB),unchecked((int)0xEFB69EFD),unchecked((int)0x10CA6124),unchecked((int)0xBF2ABE16),unchecked((int)0x4B2855DF),unchecked((int)0x78D4B16B),unchecked((int)0x105D1FEF),unchecked((int)0x54ADA893),unchecked((int)0x6266C405),unchecked((int)0x475A0DE8),unchecked((int)0xAB9A566B),unchecked((int)0x5E753B7A),unchecked((int)0x076C8D66),unchecked((int)0xF1026092),unchecked((int)0x15BF2A2F),unchecked((int)0xBAEC7467),unchecked((int)0x5A9161EE),unchecked((int)0xCC254514),unchecked((int)0xFDC6A856),unchecked((int)0x38BC1E44),unchecked((int)0x9AB86233),unchecked((int)0x2151EF64),unchecked((int)0xC417B4F1),unchecked((int)0x9545D752),unchecked((int)0xCA414144),unchecked((int)0x3FBAAC51),unchecked((int)0xB9CE1D1A),unchecked((int)0x83BB30F5),unchecked((int)0x98F95B71),unchecked((int)0xC018A9AB),unchecked((int)0x379498A5),unchecked((int)0x06C7B810),unchecked((int)0xD2814F84),unchecked((int)0x7BBDA202),unchecked((int)0x1583D588),unchecked((int)0x6764F965),unchecked((int)0x54B759BE),unchecked((int)0xC17EB25B),unchecked((int)0xD3C056DE),unchecked((int)0x8A1AC388),unchecked((int)0xFE99AC84),unchecked((int)0xCBFD486C),unchecked((int)0x678E7F9C),unchecked((int)0x50D7522E),unchecked((int)0x9A7AE574),unchecked((int)0x282600C0),unchecked((int)0x30068D25),unchecked((int)0xDE0AE933),unchecked((int)0xCAD8C2CF),unchecked((int)0xA3197345),unchecked((int)0xF3B01471),unchecked((int)0x988EDF50),unchecked((int)0xEB3A04B1),unchecked((int)0xFC70A71E),unchecked((int)0xC2013240),unchecked((int)0x336C150C),unchecked((int)0x1F6DA45C),unchecked((int)0x93C40D0F),unchecked((int)0x9DFE2183),unchecked((int)0x6716B3B5),unchecked((int)0x617FA897),unchecked((int)0x2F784111),unchecked((int)0x9B0C9840),unchecked((int)0xCD887D37),unchecked((int)0x868CEF41),unchecked((int)0xBB4058BF),unchecked((int)0xBE03E3CE),unchecked((int)0xDA529C6B),unchecked((int)0x489CF8FE),unchecked((int)0xAA95BCF2),unchecked((int)0x80DA6980),unchecked((int)0xEF7C3A86),unchecked((int)0xFB6FD265),unchecked((int)0xAD3FB606),unchecked((int)0xFDA856DE),unchecked((int)0x649024A8),unchecked((int)0x3F00E816),unchecked((int)0xA903BC22),unchecked((int)0xF730D877),unchecked((int)0x30624AD9),unchecked((int)0x66B1377E),unchecked((int)0xE5573164),unchecked((int)0x7AEBDC93),unchecked((int)0x88B8782C),unchecked((int)0x4216EAE2),unchecked((int)0x09A379E8),unchecked((int)0xFB4F5108),unchecked((int)0x5EDF982B),unchecked((int)0x711D3CA6),unchecked((int)0xB137BCDA),unchecked((int)0x156F8574),unchecked((int)0xD215847D),unchecked((int)0xF2FEC603),unchecked((int)0xE16922D8),unchecked((int)0xBFB45FBB),unchecked((int)0x2A54B4AE),unchecked((int)0x5F0F179A),unchecked((int)0x7BC65108),unchecked((int)0x90757A66),unchecked((int)0xB74CC814),unchecked((int)0x069DE6A9),unchecked((int)0xA1DC53F0),unchecked((int)0x7CFE8A35),unchecked((int)0x3D3E8AAA),unchecked((int)0x472B9E8C),unchecked((int)0xF2037439),unchecked((int)0x644B5E93),unchecked((int)0x2ABEEB7B),unchecked((int)0xA79FE503),unchecked((int)0xC0BF1741),unchecked((int)0x72C9FB54),unchecked((int)0x4E5EA31A),unchecked((int)0x6FDDE618),unchecked((int)0xD2CCABF8),unchecked((int)0x19E43A26),unchecked((int)0x8FF6A64D),unchecked((int)0x370002F9),unchecked((int)0xD444BD88),unchecked((int)0xC6D6A26C),unchecked((int)0x2362DBBF),unchecked((int)0x83AF9C1F),unchecked((int)0xF390EFBC),unchecked((int)0xD033A902),unchecked((int)0x783A7911),unchecked((int)0x372376E4),unchecked((int)0xB137EB0F)},v.Model.Hash)>=0){
            try{
                bool fault=dmg>0 || v.EngineHealth<999.99f || Function.Call<float>("GET_PETROL_TANK_HEALTH",v)<999.99f;
                foreach(int d in new int[]{0,1,4,5})if(Function.Call<bool>("IS_CAR_DOOR_DAMAGED",v,d) || Function.Call<bool>("IS_CAR_TYRE_BURST",v,d))fault=true;
                foreach(int n in new int[]{0,1})if(!Function.Call<bool>("IS_VEH_WINDOW_INTACT",v,n))fault=true;
                if(fault)dmg=Math.Max(8,dmg);
            }catch{}
        }
        int repCost = dmg < 8 ? 0 : 50 + (int)Math.Round(dmg * 0.9 / 5.0) * 5;
        System.Text.StringBuilder sb = new System.Text.StringBuilder();
        shopRowIds.Clear();
        sb.Append("H|" + (atShop.kind == "pns" ? "PAY 'N' SPRAY" : atShop.kind == "chop" ? "CHOP SHOP" : "EXOTIC EXPORTS") + " - " + ShopArea(atShop) + "\n");
        sb.Append("K|" + atShop.kind + "\n");
        int[] st; STATS.TryGetValue(p.key, out st);
        sb.Append("V|" + Clean(p.maker) + "|" + Clean(p.name)); if (st != null) foreach (int x in st) sb.Append("|" + x); sb.Append("\n");
        int myId = mine ? GarageId(v) : 0;
        if (atShop.kind != "chop")
        {   // (patch_waink9) GTA 6: Randy "also offers repairs and resprays" - the same rows as the Pay 'n' Spray
            Row(sb, "repair", "Repair", repCost, repCost > 0, repCost > 0 ? "" : "check", "REPAIR", "Repairs engine and collision damage.", repCost > 0 ? "warn" : "check", repCost > 0 ? (dmg > 550 ? "Badly damaged" : "Damaged") : "Repaired", "cost");
            Row(sb, "respray", "Respray", 100, true, "", "RESPRAY", "Change the vehicle color to reduce recognition.", p.known ? "heat" : "check", p.known ? "The cops recognize this vehicle" : "The cops don't recognize this vehicle", "cost");
        }
        if (atShop.kind == "pns")
        {
            int slots, used; GarageSlots(out slots, out used);
            bool trOk = tr < 2 || (tr == 2 && pnsLevel >= 2);      // (patch_waink9: advanced trackers from level 2; military never)
            canReg = !mine && !cop && trOk && slots > used;
            // (1209, P8 "can't register at the Pay 'n' Spray") the locked row said only "1/1 Stored vehicles" when the garages were
            // full (the free Hove Beach garage holds one car), "No garage" when VI Garage was switched off, and nothing about
            // money: each now says why, and what to do
            bool garOn = false; try { garOn = AppDomain.CurrentDomain.GetData("VI.Garage") is string; } catch { }
            long funds = Funds(); bool broke = canReg && p.reg > 0 && funds >= 0 && funds < p.reg;
            string rStat = mine ? "This vehicle is registered" : cop ? "Police vehicles can't be registered" : tr == 3 ? "Tracker can't be removed" : !trOk ? "Advanced tracker - can't be removed here yet"
                : !garOn ? "Garages are off - turn VI Garage on in Options" : slots == 0 ? "No garage - buy one in Real Estate"
                : used >= slots ? "Garage full (" + used + "/" + slots + ") - sell a stored vehicle or buy a garage"
                : broke ? "Not enough money - you have $" + funds.ToString("N0") + " (cash + bank)" : used + "/" + slots + " Stored vehicles";
            if (broke) canReg = false;
            string rDesc = mine || cop ? "Register this vehicle as yours." : tr == 3 ? "This vehicle has a military tracker installed. Cops will always be able to locate it."
                : !trOk ? "This vehicle has an advanced tracker installed. You can't add your own." : tr > 0 ? "Register this vehicle as yours. Registering removes its tracker." : "Register this vehicle as yours.";
            Row(sb, "register", "Register", mine ? 0 : p.reg, canReg, mine ? "check" : canReg ? "" : "lock", "REGISTER", rDesc, mine ? "check" : canReg ? "car" : "lock", rStat, "cost");
            string why = mine ? null : WontBuy(atShop, p, tr, false, cop);
            canSell = mine ? myId > 0 : why == null;
            int price = mine ? (myId > 0 ? StoredPrice(p.key, hp) : 0) : (cop ? 0 : SellPrice(p, "pns"));
            // (1.5, Nexus ValeriaVerao 23 Dec "30k on the scan, 300 at the Pay 'n' Spray") the scan shows the best buyer's price: said here as well
            int best = !mine && !cop && Buyer(p, tr) == "EXOTIC EXPORTS" ? SellPrice(p, "export") : 0; if (canSell && best > price) why = "Exotic Exports pays $" + best.ToString("N0") + " for this one";
            string sStat = mine ? "Your registered vehicle - selling frees its space" : (why ?? ((3 - salesToday) + " of 3 stolen vehicles left today"));
            Row(sb, mine ? "sellmine" : "sell", "Sell", price, canSell, canSell ? "" : "lock", "SELL", mine ? "Sell your registered vehicle to the garage." : pnsLevel >= 2 ? "Sell this vehicle to the garage. Standard and advanced trackers welcome." : "Sell this vehicle to the garage. Standard trackers welcome.", canSell ? "car" : "lock", sStat, "gain");
            ModRows(sb, v, mine, cop);
            sb.Append(StoredLines(v));
        }
        else if (atShop.kind == "chop")
        {
            string why = WontBuy(atShop, p, tr, mine, cop); canSell = why == null;
            Row(sb, "sell", "Sell", cop ? 0 : SellPrice(p, "chop"), canSell, canSell ? "" : "lock", "SELL", "Older vehicles without a tracker, broken down for parts.", canSell ? "car" : "lock", why ?? "No questions asked", "gain");
        }
        else
        {   // (patch_waink9) Randy: the wish list, and tracked vehicles (advanced ones only from the list until level 2)
            bool deliver = wish.Contains(p.key) && !mine && !cop && tr < 3;
            string why = WontBuy(atShop, p, tr, mine, cop); canSell = why == null;
            string stat = why ?? (deliver ? "On the wish list - " + COND[CondIdx(v)].ToLowerInvariant() + " condition" : tr == 2 ? "Advanced tracker - 35% over Pay 'n' Spray" : "Standard tracker - 15% over Pay 'n' Spray");
            Row(sb, "sell", deliver ? "Deliver" : "Sell", cop || mine ? 0 : SellPrice(p, "export"), canSell, canSell ? "" : "lock", deliver ? "DELIVER" : "SELL",
                deliver ? "High-end vehicles from the wish list. Advanced trackers welcome." : "Randy buys tracked vehicles, paying more for those with advanced trackers.", canSell ? "car" : "lock", stat, "gain");
        }
        if (regAt != DateTime.MinValue)
        {   // the garage's answer to Register
            string gn = GarageNote();
            if (gn != null && gn != regNoteWas) { ShopNote(gn); regAt = DateTime.MinValue; }
            else if ((DateTime.Now - regAt).TotalSeconds > 4) regAt = DateTime.MinValue;
        }
        // (1207e) the respray grid: the game's own colours, named, the previewed one marked - P|index|name|selected
        if (atShop.kind != "export")
        {
            int np = PalCount(); int show = np;      // (1207g) the whole palette: a pick past 24 had no row to mark, so the phone blanked the grid
            for (int ci = 0; ci < show; ci++) sb.Append("P|" + ci + "|" + Clean(PalName(ci)) + "|" + (paintVeh == v && paintIdx == ci ? 1 : 0) + "\n");
        }
        if (shopNote != null && (DateTime.Now - shopNoteAt).TotalSeconds < 3.5) sb.Append("N|" + Clean(shopNote) + "\n");
        shopDump = sb.ToString();
        Menu(shopDump);
        ShopCam(v, true);
        // the choice
        string cmd = null; try { cmd = AppDomain.CurrentDomain.GetData("VI.Waink.ShopCmd") as string; } catch { }
        if (string.IsNullOrEmpty(cmd)) return;
        try { AppDomain.CurrentDomain.SetData("VI.Waink.ShopCmd", null); } catch { }
        Log("cmd " + cmd + " at " + atShop.id);
        if (cmd == "leave") { shopVeh = null; Menu(null); if (entState == 2) entExit = true; return; }      // (patch_drivein: it drives you out)
        if (cmd.StartsWith("paint "))
        {   // a swatch previewed on the car (the old colours kept until he buys or backs out)
            int i; int.TryParse(cmd.Substring(6), out i); if (i < 0 || i >= PalCount()) return;
            if (paintVeh != v) { PaintBack(); GTA.Native.Pointer c1 = typeof(int), c2 = typeof(int); try { Function.Call("GET_CAR_COLOURS", v, c1, c2); paintO1 = c1; paintO2 = c2; paintVeh = v; } catch { return; } }
            paintIdx = i; try { Function.Call("CHANGE_CAR_COLOUR", v, PalId(i), PalId(i)); } catch { } NotifyPaint(v,1);
            Log("paint preview " + i + " " + PalName(i));
            return;
        }
        if (cmd == "paintnext" || cmd == "paintprev")
        {
            int n = PalCount(); if (n <= 0) return;
            int i = paintIdx < 0 ? 0 : (paintIdx + (cmd == "paintnext" ? 1 : n - 1)) % n;
            if (paintVeh != v) { PaintBack(); GTA.Native.Pointer c1 = typeof(int), c2 = typeof(int); try { Function.Call("GET_CAR_COLOURS", v, c1, c2); paintO1 = c1; paintO2 = c2; paintVeh = v; } catch { return; } }
            paintIdx = i; try { Function.Call("CHANGE_CAR_COLOUR", v, PalId(i), PalId(i)); } catch { } NotifyPaint(v,1);
            ShopNote(PalName(i)); Log("paint preview " + i + " " + PalName(i) + " (next)");
            return;
        }
        if (cmd == "paintback") { PaintBack(); return; }
        if (cmd.StartsWith("respray "))
        {
            int i; if(!int.TryParse(cmd.Substring(8), out i) || i < 0 || i >= PalCount()){PaintBack();return;}
            if(Array.IndexOf(FilmModels,v.Model.Hash)>=0) {
                bool committed=false;
                try{committed=FilmRespray(v,PalId(i));}
                catch(Exception err){Log("movie: checkout cancelled "+err.Message);}
                finally{if(!committed)PaintBack();}
                if(!committed)return;
            } else {
                if (!Pay(100, "Respray")) { PaintBack(); ShopNote("Not enough money"); return; }
                try { Function.Call("CHANGE_CAR_COLOUR", v, PalId(i), PalId(i)); } catch { }
            }
            paintVeh = null;      // (bought: no going back)
            bool was = p.known; p.known = false;      // (patch_waink9) GTA 6: a respray lowers recognition - it no longer clears the wanted level
            Log("respray: " + p.key + (was ? " - recognition cleared" : " (the cops did not recognise it)") + " at " + atShop.id);
            ShopNote(was ? "Resprayed - the cops won't recognize it now" : "Resprayed");
            return;
        }
        if (cmd == "repair")
        {   // (1207e) GTA 6's black beat: the screen dips, the car comes back repaired
            if (repCost <= 0) return;
            if (!Pay(repCost, "Repair")) { ShopNote("Not enough money"); return; }
            repairV = v; repairCost0 = repCost; repairAt = DateTime.Now.AddMilliseconds(420);
            try { Function.Call("DO_SCREEN_FADE_OUT", 350); } catch { }
            Log("repair: $" + repCost + " - fading out");
            return;
        }
        if (cmd.StartsWith("mod_") && atShop.kind == "pns") { ModBuy(v, cmd.Substring(4), cop); return; }
        if ((cmd == "sell" || cmd == "sellmine") && mine && atShop.kind == "pns") cmd = "sellstored " + myId;      // (his registered car: the stored-car sale)
        if (cmd.StartsWith("sellstored ") && atShop.kind == "pns") { SellStored(me, v, cmd.Substring(11).Trim()); return; }
        if (cmd == "register")
        {
            if (!canReg) { Log("register refused: " + p.key + " (tracker " + tr + ", level " + pnsLevel + ")"); return; }      // (patch_waink9: the row's own rule)
            regNoteWas = GarageNote(); regAt = DateTime.Now;
            try { AppDomain.CurrentDomain.SetData("VI.GarageCmd", "register"); } catch { }
            if (tr == 1 || tr == 2) { cleared.Add(v); Log("register: " + p.key + " - its " + (tr == 2 ? "advanced" : "standard") + " tracker removed"); }      // GTA 6: "Registering a vehicle at a Pay 'n' Spray will remove its tracker."
            trVeh = null; return;      // (the menu stays - his car now: Sell / Respray)
        }
        if (cmd == "sell")
        {
            if (!canSell) { Log("sell refused: " + p.key + " at " + atShop.id + " (tracker " + tr + ", level " + pnsLevel + ")"); return; }      // (patch_waink9)
            string kind = atShop.kind == "export" ? "export" : atShop.kind;
            int price = SellPrice(p, kind);
            if (price <= 0) return;
            string what = (p.maker.Length > 0 ? p.maker + " " : "") + p.name;
            Shop at = atShop; PaintBack();
            Menu(null); Sell(me, v);
            Deposit(price, what);
            if (at.kind == "pns") { salesToday++; Save(); }
            if (at.kind == "chop") at.closedTill = DateTime.Now.AddSeconds(90);
            if (at.kind == "export")
            {   // (patch_waink9) every vehicle Randy takes counts - 3 and the Pay 'n' Sprays handle advanced trackers (Rules says so next tick)
                bool listed = wish.Remove(p.key); exportDone++; Save();
                Log("export delivery " + exportDone + ": " + p.key + (listed ? " (wish list)" : " (tracker " + tr + ")"));
            }
            Notice(at.name, "Sold the " + what + " for $" + price.ToString("N0"));
            Log("sold " + p.key + " for " + price + " at " + at.id);
            shopVeh = null; atShop = null;
        }
    }
    int tr0(Vehicle v) { return Tracker(P(v)); }
    void PaintBack()
    {
        if (paintVeh == null) return;
        NotifyPaint(paintVeh,-1);
        try { if (paintVeh.Exists() && paintO1 >= 0) Function.Call("CHANGE_CAR_COLOUR", paintVeh, paintO1, paintO2); } catch { }
        paintVeh = null;
    }
    void ShopCam(Vehicle v, bool on)
    {   // GTA 6: the shop's own camera on the car while the screen is open
        if (!on || v == null || atShop == null)
        {
            if (shopCam != 0 && entState == 0) Interval = 50;      // (patch_drivein3)
            if (shopCam != 0) { try { Function.Call("SET_CAM_ACTIVE", shopCam, false); Function.Call("SET_CAM_PROPAGATE", shopCam, false); Function.Call("ACTIVATE_SCRIPTED_CAMS", false, false); Function.Call("DESTROY_CAM", shopCam); } catch { } shopCam = 0; Log("shop cam off"); }
            return;
        }
        if (shopCam != 0 && camShop == atShop) { try { OrbitCam(v); if (entState == 0) ShopLights(atShop); } catch { } return; }
        EntryCam(false);      // (patch_drivein: the door camera hands over)
        try
        {
            GTA.Native.Pointer cp = typeof(int); Function.Call("CREATE_CAM", 14, cp); shopCam = (int)cp; if (shopCam == 0) return;
            Vector3 c = v.Position; camShop = atShop;
            Vector3 camP = atShop.cam;
            if (camP == Vector3.Zero)
            {   // just ahead of the nose, to its left, and up (GTA 6's front-left shot, inside the shop's walls)
                double h = v.Heading * Math.PI / 180.0; Vector3 f = new Vector3((float)-Math.Sin(h), (float)Math.Cos(h), 0f), r = new Vector3((float)Math.Cos(h), (float)Math.Sin(h), 0f);
                camP = c + f * 3.1f - r * 1.5f + new Vector3(0f, 0f, 2.3f);
            }
            Function.Call("SET_CAM_POS", shopCam, camP.X, camP.Y, camP.Z);
            Function.Call("POINT_CAM_AT_COORD", shopCam, c.X, c.Y, c.Z + 0.1f);
            Function.Call("SET_CAM_FOV", shopCam, 52f);
            orbYaw = 32f; orbLast = DateTime.Now; orbInputAt = DateTime.MinValue; ocInit = false; ocMod = false; ocFovSet = 52f; OrbitCam(v);      // (patch_drivein: it circles the car)
            Interval = 0;      // (patch_drivein3: the circling camera every frame)
            Function.Call("SET_CAM_ACTIVE", shopCam, true); Function.Call("SET_CAM_PROPAGATE", shopCam, true); Function.Call("ACTIVATE_SCRIPTED_CAMS", true, true);
            Log("shop cam on at " + atShop.id);
        }
        catch (Exception ex) { Log("shop cam: " + ex.Message); shopCam = 0; }
    }
    // (1.2) VI Mod Shop's framing of the part being looked at (car space: camera x y z, target x y z, fov) while its MODS tab is open;
    // the camera eases there and back
    float[] lastModView; float modOrbit;
    Vector3 ocPos, ocLook; float ocFov = 52f, ocFovSet = -1f; bool ocInit, ocMod; DateTime ocEaseUntil = DateTime.MinValue;
    static float[] ModShopCam()
    {
        try
        {
            object op = AppDomain.CurrentDomain.GetData("VI.ModShop.Open"); if (!(op is int) || Math.Abs(unchecked(Environment.TickCount - (int)op)) > 500) return null;
            float[] c = AppDomain.CurrentDomain.GetData("VI.ModShop.Cam") as float[]; return c != null && c.Length >= 7 ? c : null;
        }
        catch { return null; }
    }
    void OrbitCam(Vehicle v)
    {   // (patch_drivein) round the car: mouse / right stick turn it, idle it drifts; kept inside the garage's walls
        float dt = (float)Math.Min(0.1, (DateTime.Now - orbLast).TotalSeconds); orbLast = DateTime.Now;
        float[] mc = ModShopCam();
        if (mc == null && ocMod && ocInit)
        {   // (1.2) back from a mod shop close-up: the circling picks up from the angle the camera is at
            Vector3 c0 = v.Position; double h0 = v.Heading * Math.PI / 180.0; Vector3 rel = ocPos - c0;
            Vector3 f0 = new Vector3((float)-Math.Sin(h0), (float)Math.Cos(h0), 0f), l0 = new Vector3((float)-Math.Cos(h0), (float)-Math.Sin(h0), 0f);
            orbYaw = (float)(Math.Atan2(Vector3.Dot(rel, l0), Vector3.Dot(rel, f0)) * 180.0 / Math.PI); if (orbYaw < 0f) orbYaw += 360f;
            ocEaseUntil = DateTime.Now.AddSeconds(1.2);
        }
        ocMod = mc != null;
        float turn = 0f;
        if (orbMouse && !(AppDomain.CurrentDomain.GetData("VI.Vinyl.Drag") is bool)) { try { GTA.Native.Pointer mx = typeof(int), my = typeof(int); Function.Call("GET_MOUSE_INPUT", mx, my); turn += (int)mx * 0.25f; } catch { orbMouse = false; } }
        try { GTA.Native.Pointer lx = typeof(int), ly = typeof(int), rx = typeof(int), ry = typeof(int); Function.Call("GET_POSITION_OF_ANALOGUE_STICKS", 0, lx, ly, rx, ry); int sx = rx; if (Math.Abs(sx) > 24) turn += sx / 128f * 110f * dt; } catch { }
        if (mc!=lastModView) { lastModView=mc; modOrbit=0f; }
        if (mc!=null && Math.Abs(turn)>.01f) modOrbit=Math.Max(-52f,Math.Min(52f,modOrbit+turn));
        if (Math.Abs(turn) > 0.01f) orbInputAt = DateTime.Now;
        else if ((DateTime.Now - orbInputAt).TotalSeconds > 2.5) turn = 6f * dt;
        orbYaw += turn; if (orbYaw > 360f) orbYaw -= 360f; if (orbYaw < 0f) orbYaw += 360f;
        Vector3 c = v.Position; double h = v.Heading * Math.PI / 180.0, a = orbYaw * Math.PI / 180.0;
        Vector3 f = new Vector3((float)-Math.Sin(h), (float)Math.Cos(h), 0f), left = new Vector3((float)-Math.Cos(h), (float)-Math.Sin(h), 0f);
        Vector3 pos = c + f * (float)(Math.Cos(a) * 4.7) + left * (float)(Math.Sin(a) * 4.7) + new Vector3(0f, 0f, 1.55f);
        Shop s = atShop;
        if (s != null && s.depth > 0f)
        {   // inside the shop's floor box (a little off its walls)
            Vector3 r = pos - s.door; float ia = r.X * s.inward.X + r.Y * s.inward.Y, lat = r.X * s.inward.Y - r.Y * s.inward.X;
            float ia2 = Math.Max(0.5f, Math.Min(s.depth - 0.4f, ia)), lat2 = Math.Max(-(s.halfW - 0.4f), Math.Min(s.halfW - 0.4f, lat));
            pos = s.door + s.inward * ia2 + new Vector3(s.inward.Y, -s.inward.X, 0f) * lat2 + new Vector3(0f, 0f, r.Z);
        }
        Vector3 look = c + new Vector3(0f, 0f, 0.15f); float fov = 52f;
        if (mc != null)
        {   // (1.2) the mod shop's close-up (kept inside the shop's floor box too)
            look = v.GetOffsetPosition(new Vector3(mc[3], mc[4], mc[5])); fov = mc[6]; Vector3 mp = v.GetOffsetPosition(new Vector3(mc[0], mc[1], mc[2]));
            if (Math.Abs(modOrbit)>.1f)
            {
                double angle=modOrbit*Math.PI/180; Vector3 d=mp-look;
                mp=look+new Vector3((float)(d.X*Math.Cos(angle)-d.Y*Math.Sin(angle)),(float)(d.X*Math.Sin(angle)+d.Y*Math.Cos(angle)),d.Z);
            }
            if (s != null && s.depth > 0f)
            {
                Vector3 r = mp - s.door; float ia = r.X * s.inward.X + r.Y * s.inward.Y, lat = r.X * s.inward.Y - r.Y * s.inward.X;
                float ia2 = Math.Max(0.5f, Math.Min(s.depth - 0.4f, ia)), lat2 = Math.Max(-(s.halfW - 0.4f), Math.Min(s.halfW - 0.4f, lat));
                mp = s.door + s.inward * ia2 + new Vector3(s.inward.Y, -s.inward.X, 0f) * lat2 + new Vector3(0f, 0f, r.Z);
            }
            pos = mp; ocEaseUntil = DateTime.Now.AddSeconds(1.2); orbInputAt = DateTime.Now;
        }
        if (!ocInit || DateTime.Now > ocEaseUntil) { ocPos = pos; ocLook = look; ocFov = fov; }
        else {
            float k = 1f - (float)Math.Exp(-dt * (mc==null?5.0:8.8));
            // Orbit the car on a change of end. A straight line from the front to the
            // boot would drive the camera through the windscreen and the roof.
            Vector3 d0=ocPos-c,d1=pos-c;
            double phi=Math.Atan2(d0.Y,d0.X),delta=Math.Atan2(d1.Y,d1.X)-phi;
            delta=Math.Atan2(Math.Sin(delta),Math.Cos(delta));
            if(mc!=null && Math.Abs(delta)>.16)
            {
                double radius=(1-k)*Math.Sqrt(d0.X*d0.X+d0.Y*d0.Y)+k*Math.Sqrt(d1.X*d1.X+d1.Y*d1.Y);
                phi+=k*delta;
                ocPos=c+new Vector3((float)(radius*Math.Cos(phi)),(float)(radius*Math.Sin(phi)),(1-k)*d0.Z+k*d1.Z);
                if(s!=null && s.depth>0f)
                {
                    Vector3 rel=ocPos-s.door;
                    float along=rel.X*s.inward.X+rel.Y*s.inward.Y,across=rel.X*s.inward.Y-rel.Y*s.inward.X;
                    float limit=s.halfW-.32f;
                    ocPos=s.door+s.inward*Math.Max(.45f,Math.Min(s.depth-.32f,along))+new Vector3(s.inward.Y,-s.inward.X,0f)*Math.Max(-limit,Math.Min(limit,across))+new Vector3(0,0,rel.Z);
                }
            }
            else ocPos+=(pos-ocPos)*k;
            ocLook+=(look-ocLook)*k;ocFov+=(fov-ocFov)*k;
        }
        ocInit = true;
        Function.Call("SET_CAM_POS", shopCam, ocPos.X, ocPos.Y, ocPos.Z);
        Function.Call("POINT_CAM_AT_COORD", shopCam, ocLook.X, ocLook.Y, ocLook.Z);
        if (Math.Abs(ocFov - ocFovSet) > 0.05f) { ocFovSet = ocFov; Function.Call("SET_CAM_FOV", shopCam, ocFov); }
        ShopLights(v, s);
    }
    // (1.2) a studio light round the car while the shop's screen is up: with its shutter down the Pay 'n' Spray is near black under
    // RTX and the mod shop's parts could not be seen (S11). Car space: over the roof, both front corners, behind; kept inside the
    // shop's floor box. ShopLights=0 in VIWaink.ini turns it off.
    static readonly Vector3[] SHOPLIT = { new Vector3(0f, 0.3f, 2.5f), new Vector3(-2.4f, 2.8f, 1.6f), new Vector3(2.4f, 2.8f, 1.6f), new Vector3(0f, -3.8f, 1.8f), new Vector3(-2.2f,.18f,1.19f), new Vector3(2.2f,-.18f,1.19f) };
    static readonly float[] SHOPLITK = { 2.35f, 1.66f, 1.66f, 2.22f, 2.78f, 2.78f };
    void ShopLights(Vehicle v, Shop s)
    {
        if (!wkShopLights || v == null) return;
        float[] focus=ModShopCam();
        bool dim=focus!=null && focus[6]==58.125f;
        // Bring the two existing side lamps down to bench height for the nose
        // or tail only. Keep the original light budget, room clipping,
        // vinyl, full-build and underglow exposure.
        bool bench = focus != null && !dim && Math.Abs(focus[1])>3.0f &&
            Math.Abs(focus[4])>1.3f && Math.Abs(focus[3])<.22f && focus[5]<.25f;
        float benchY=bench ? focus[4]+(focus[4]>0f ? 1.48f : -1.48f) : 0f;
        for (int i = 0; i < SHOPLIT.Length; i++)
        {
            bool taskLamp=bench && i>=4;
            Vector3 p = v.GetOffsetPosition(taskLamp ?
                new Vector3(i==4 ? -1.19f : 1.19f,benchY,focus[5]+.55f) : SHOPLIT[i]);
            if (s != null && s.depth > 0f)
            {
                Vector3 r = p - s.door; float ia = r.X * s.inward.X + r.Y * s.inward.Y, lat = r.X * s.inward.Y - r.Y * s.inward.X;
                float ia2 = Math.Max(0.4f, Math.Min(s.depth - 0.3f, ia)), lat2 = Math.Max(-(s.halfW - 0.3f), Math.Min(s.halfW - 0.3f, lat));
                p = s.door + s.inward * ia2 + new Vector3(s.inward.Y, -s.inward.X, 0f) * lat2 + new Vector3(0f, 0f, r.Z);
            }
            try { Function.Call("DRAW_LIGHT_WITH_RANGE", p.X, p.Y, p.Z, taskLamp?244:i>=4?210:255, taskLamp?248:i>=4?232:244, i>=4?255:228, taskLamp?2.18f:SHOPLITK[i], dim?.82f:taskLamp?4.5f:i>=4?7.5f:8f); } catch { }
        }
    }
    void Menu(string s) { try { AppDomain.CurrentDomain.SetData("VI.Waink.Shop", s); if (s != null) AppDomain.CurrentDomain.SetData("VI.ShopOpen", Environment.TickCount); } catch { } if (s == null) { Stored(null); PaintBack(); ShopCam(null, false); } }
    // ---- the Pay 'n' Spray's STORED VEHICLES tab (patch_stored)
    class StoredCar { public int id, price, state; public string name, where, key; public bool on, cur; }
    readonly List<int> soldIds = new List<int>();
    void Stored(string s) { try { AppDomain.CurrentDomain.SetData("VI.Waink.ShopStored", s); } catch { } }
    static int GarageId(Vehicle v) { try { Func<Vehicle, int> f = AppDomain.CurrentDomain.GetData("VI.Garage.IdOf") as Func<Vehicle, int>; return f != null && v != null ? f(v) : 0; } catch { return 0; } }
    int StoredPrice(string key, int hp)
    {   // (patch_price1) ~8 % of the market value by condition: more than a stolen sale, less than registering cost
        int[] cv; if (CAR.TryGetValue(key, out cv) && cv[0] == 12) return 0;
        int ci = hp >= 950 ? 0 : hp >= 750 ? 1 : hp >= 450 ? 2 : 3;
        return (int)(Math.Max(150.0, Market(key) * 0.08) * COND_K[ci] / 25) * 25;
    }
    string CarName(string key)
    {
        string mk = MAKER.ContainsKey(key) ? MAKER[key] : "", nm = VehName(key); if (nm.Length == 0) nm = key;
        if (mk.Length > 0 && nm.StartsWith(mk + " ", StringComparison.OrdinalIgnoreCase)) nm = nm.Substring(mk.Length + 1);
        return (mk.Length > 0 ? mk + " " : "") + nm;
    }
    List<StoredCar> StoredCars(Vehicle cur)
    {   // his registered cars, from VIGarage's phone feed (C|id|key|garage|state|fee|nick|impounded|fee2|health; D|id|phase)
        List<StoredCar> l = new List<StoredCar>();
        string g = null; try { g = AppDomain.CurrentDomain.GetData("VI.Garage") as string; } catch { }
        if (g == null) return null;
        int curId = GarageId(cur), delId = -1; List<int> present = new List<int>();
        foreach (string ln in g.Split('\n')) if (ln.StartsWith("D|")) { string[] d = ln.Split('|'); if (d.Length > 1) int.TryParse(d[1], out delId); }
        foreach (string ln in g.Split('\n'))
        {
            if (!ln.StartsWith("C|")) continue;
            string[] a = ln.Split('|'); if (a.Length < 9) continue;
            StoredCar c = new StoredCar(); int.TryParse(a[1], out c.id); int.TryParse(a[4], out c.state); present.Add(c.id);
            if (soldIds.Contains(c.id)) continue;
            string key = a[2].ToUpperInvariant(); int hp = 1000; if (a.Length > 9) int.TryParse(a[9], out hp); c.key = key;
            c.cur = c.id == curId && curId > 0; if (c.cur) hp = Health(cur);
            c.name = (a[6].Length > 0 ? a[6] : CarName(key)).Replace("~", " ").Replace("|", " ");
            c.on = true;
            if (c.state == 2) { c.where = "Impounded"; c.on = false; }
            else if (c.state == 3) { c.where = "Destroyed"; c.on = false; }
            else if (c.id == delId) { c.where = "On its way with Scooter Bros"; c.on = false; }
            else if (c.cur) c.where = "Your current vehicle";
            else if (c.state == 1) c.where = "Parked out in the city";
            else c.where = "Stored at " + a[3].Replace("~", " ").Replace("|", " ");
            c.price = c.on ? StoredPrice(key, hp) : 0; if (c.price <= 0) c.on = false;
            l.Add(c);
        }
        soldIds.RemoveAll(delegate (int id) { return !present.Contains(id); });      // (gone from VIGarage: its id may come back for a new car)
        return l;
    }
    string StoredLines(Vehicle cur)
    {   // (patch_shop6) T|sub  A|count|total  C|id|name|price|on|where|cur
        List<StoredCar> l = StoredCars(cur);
        if (l == null) return "";      // (no VI Garage: no tab)
        int all0 = 0, total0 = 0; System.Text.StringBuilder sb = new System.Text.StringBuilder();
        List<StoredCar> ord0 = new List<StoredCar>(); foreach (StoredCar c in l) if (c.on) ord0.Add(c); foreach (StoredCar c in l) if (!c.on) ord0.Add(c);
        foreach (StoredCar c in ord0)
        {
            if (c.on && !c.cur) { all0++; total0 += c.price; }
            sb.Append("C|" + c.id + "|" + Clean(c.name) + "|" + c.price + "|" + (c.on ? 1 : 0) + "|" + Clean(c.where) + "|" + (c.cur ? 1 : 0));
            // (patch_shop7) the stats card: maker | model | stats
            string mk = c.key != null && MAKER.ContainsKey(c.key) ? MAKER[c.key] : "", full = c.key != null ? CarName(c.key) : c.name;
            string md = mk.Length > 0 && full.StartsWith(mk + " ", StringComparison.OrdinalIgnoreCase) ? full.Substring(mk.Length + 1) : full;
            sb.Append("|" + Clean(mk) + "|" + Clean(md)); int[] st; if (c.key != null && STATS.TryGetValue(c.key, out st)) foreach (int x in st) sb.Append("|" + x);
            sb.Append("\n");
        }
        return "T|" + (l.Count == 0 ? "No registered vehicles" : "Selling frees its garage space") + "\n" + "A|" + all0 + "|" + total0 + "\n" + sb.ToString();
    }
    void StoredTab(Vehicle cur)
    {
        List<StoredCar> l = StoredCars(cur);
        if (l == null) { Stored(null); return; }      // (no VI Garage)
        int all = 0, total = 0, on = 0; List<string> rows = new List<string>();
        List<StoredCar> ord = new List<StoredCar>(); foreach (StoredCar c in l) if (c.on) ord.Add(c); foreach (StoredCar c in l) if (!c.on) ord.Add(c);      // (sellable first)
        foreach (StoredCar c in ord)
        {
            if (c.on) on++;
            if (c.on && !c.cur) { all++; total += c.price; }
            rows.Add(c.id + "~" + c.name + "~" + c.where + "~" + c.price + "~" + (c.on ? 1 : 0));
        }
        string sub = l.Count == 0 ? "No registered vehicles" : on == 0 ? "Nothing here can be sold" : "Selling frees its garage space";
        Stored(sub + "|" + all + "~" + total + (rows.Count > 0 ? "|" + string.Join("|", rows.ToArray()) : ""));
    }
    void SellStored(Ped me, Vehicle v, string arg)
    {
        Func<int, bool> sell = null; try { sell = AppDomain.CurrentDomain.GetData("VI.Garage.Sell") as Func<int, bool>; } catch { }
        List<StoredCar> l = StoredCars(v);
        if (sell == null || l == null) { ShopNote("Your garage isn't answering"); return; }
        int id = -1; if (arg != "all") int.TryParse(arg, out id);
        int total = 0, n = 0; string last = ""; bool soldCur = false;
        foreach (StoredCar c in l)
        {
            if (!c.on || (arg == "all" ? c.cur : c.id != id)) continue;
            if (c.cur) { Sell(me, v); soldCur = true; }      // (he steps out, the car goes)
            bool ok = false; try { ok = sell(c.id); } catch (Exception ex) { Log("garage sell: " + ex.Message); }
            if (!ok) { Log("garage refused to sell car " + c.id); continue; }
            soldIds.Add(c.id); total += c.price; n++; last = c.name;
            Log("sold registered car " + c.id + " (" + c.name + ") for " + c.price + " at " + atShop.id);
        }
        if (n == 0) { ShopNote("That vehicle can't be sold right now"); return; }
        Deposit(total, n == 1 ? last : n + " vehicles");
        string msg = (n == 1 ? "Sold your " + last : "Sold " + n + " vehicles") + " for $" + total.ToString("N0");
        if (soldCur) Notice(atShop.name, msg); else ShopNote(msg);
        if (soldCur) { shopVeh = null; atShop = null; Menu(null); }
    }
    void Sell(Ped me, Vehicle v)
    {   // he steps out; the car is taken away
        if (atShop != null && atShop.bay > 0f)
        {   // (round 1207, bugs 1187399 / 1187178) sold inside the bay: the shutter only opens for a car driving in or out,
            // so stepping him out behind the sold car left him locked in the building - put him on the road outside.
            // (1209, B19) out of the seat with the game's own warp first (as the shops without a bay do): setting his
            // position while he still sat in the car is not proven to take him out of it
            Vector3 o = atShop.entry - atShop.entIn * 3.5f + new Vector3(0f, 0f, 1.0f);
            try { Function.Call("WARP_CHAR_FROM_CAR_TO_COORD", me, o.X, o.Y, o.Z); } catch { }
            try { if (me.isInVehicle() || (me.Position - o).Length() > 3f) me.Position = o; } catch { try { me.Position = v.Position + new Vector3(0f, 0f, 2f); } catch { } }
            try { me.Heading = HeadingOf(-atShop.entIn.X, -atShop.entIn.Y); } catch { }
            try { Function.Call("SET_CAM_BEHIND_PED", me); Function.Call("SET_GAME_CAM_PITCH", 0f); } catch { }      // (w1652) GTA 6: out on the pavement with the camera behind him, facing the street (it stayed in front of him, looking down)
            Log("sold in the bay: out at " + (int)o.X + "," + (int)o.Y + " outside " + atShop.id + "'s door");
        }
        else
        try
        {
            Vector3 r = new Vector3((float)Math.Cos((v.Heading) * Math.PI / 180.0), (float)Math.Sin((v.Heading) * Math.PI / 180.0), 0f);
            Vector3 at = v.Position - r * 2.6f;
            Function.Call("WARP_CHAR_FROM_CAR_TO_COORD", me, at.X, at.Y, at.Z);
        }
        catch { try { me.Position = v.Position + new Vector3(0f, 0f, 2f); } catch { } }
        try { v.Delete(); } catch { try { v.NoLongerNeeded(); } catch { } }
        trVeh = null;
    }
    bool Pay(int amount, string what)
    {   // (1209, B3) a Pay 'n' Spray bill: the wallet first, the bank (VIBank.Pay) what the wallet can't cover - refused only
        // when both together are short. An older VI Bank: its Charge (account only), then cash; no VI Bank: cash.
        if (amount <= 0) return true;
        try
        {
            AppDomain d = AppDomain.CurrentDomain; object al = d.GetData("VIBank.Alive");
            bool live = al is int && Math.Abs(Environment.TickCount - (int)al) < 3000;
            Func<long, string, bool, bool> pay = d.GetData("VIBank.Pay") as Func<long, string, bool, bool>;
            if (live && pay != null) { bool ok = pay(amount, what, false); Log((ok ? "paid $" : "not paid: $") + amount + " for " + what + " (VI Bank, wallet first)"); return ok; }
            Func<long, string, bool> ch = d.GetData("VIBank.Charge") as Func<long, string, bool>;
            if (live && ch != null && ch(amount, what)) return true;
        }
        catch { }
        if (Player.Money < amount) return false;
        Player.Money -= amount; return true;
    }
    void Deposit(int amount, string what)
    {   // GTA 6: the money goes into BuckMe (VI Bank) - as cash, then the bank takes it in
        try
        {   // (patch_credit) straight into the account when VI Bank is there - never through IV's capped cash
            AppDomain d = AppDomain.CurrentDomain; object al = d.GetData("VIBank.Alive");
            Func<long, string, bool> cr = d.GetData("VIBank.Credit") as Func<long, string, bool>;
            if (cr != null && al is int && Math.Abs(Environment.TickCount - (int)al) < 3000 && cr(amount, what)) { Log("deposit $" + amount + " (" + what + "): credited"); return; }
        }
        catch { }
        Player.Money += amount;
        try
        {
            Func<int, long, string> tf = AppDomain.CurrentDomain.GetData("VIBank.Transfer") as Func<int, long, string>;
            if (tf != null) { string n = tf(1, amount);      /* (kind 1 = into the bank; 0 took money out - h77) */ Log("deposit $" + amount + " (" + what + "): " + (n ?? "")); }
        }
        catch (Exception ex) { Log("deposit: " + ex.Message); }
    }
}
