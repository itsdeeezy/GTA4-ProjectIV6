// Compile with .NET Framework csc alongside EpisodeGuard.cs. Reads only local plain-text definitions.
// Usage: EpisodePrep.exe <Complete Edition GTAIV folder> <NEW private overlay folder> [IV6 installer staging root]
// Never include generated files in a download. Do not run on a modified source.
using System;
using System.IO;
using System.Xml;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

class EpisodePrep
{
    static readonly string[] game={"IV","TLAD","TBoGT"};
    static string root, dest;
    static string Dir(int i){return i==0 ? root : Path.Combine(root,game[i]);}
    static string PathFor(int i,string name){return Path.Combine(Dir(i),"common","data",name);}
    static string[] Lines(int i,string name){
        return File.ReadAllLines(PathFor(i,name),Encoding.GetEncoding(1252));
    }
    static string Clean(string s){return s.Split('#',';')[0].Trim();}
    static string[] Fields(string s){return Regex.Split(Clean(s).ToLowerInvariant(),@"[\s,]+");}
    static IEnumerable<string> Sect(int i,string file,string section){
        bool on=false;
        foreach(string raw in Lines(i,file)){
            string s=Clean(raw);
            if(s=="")continue;
            if(!s.Contains(",") && !s.Contains(" ") && !s.Contains("\t")){
                on=s.Equals(section,StringComparison.OrdinalIgnoreCase);continue;
            }
            if(on)yield return s;
        }
    }
    static void Save(string name,IEnumerable<string> data){
        File.WriteAllLines(Path.Combine(dest,name),data,Encoding.GetEncoding(1252));
    }
    static IEnumerable<string> Handle(int i){
        return Lines(i,"handling.dat").Select(Clean).Where(x=>x.Length>0 && !x.StartsWith("/"));
    }
    static string HKey(string row){
        string[] f=Fields(row);
        return f.Length>1 && "!$%^*".Contains(f[0])?f[1]:f[0];
    }
    static void Need(bool test,string why){ if(!test) throw new InvalidDataException(why); }
    static XmlDocument ReadXml(int i){
        var doc=new XmlDocument{XmlResolver=null};
        using(var r=XmlReader.Create(PathFor(i,"WeaponInfo.xml"),new XmlReaderSettings{
          DtdProcessing=DtdProcessing.Prohibit,XmlResolver=null,MaxCharactersInDocument=2097152})){doc.Load(r);}
        return doc;
    }
    static readonly string[] labels={"Unarmed","Baseball bat","Pool cue","Knife","Grenade","Molotov","","Pistol","","Combat pistol","Pump shotgun","Combat shotgun","Micro SMG","SMG","Assault rifle","Carbine rifle","Combat sniper","Sniper rifle","Rocket launcher","","","Grenade launcher","Assault shotgun","","Broken pool cue","","Sawed-off shotgun","Automatic 9mm","Pipe bomb",".44 pistol","Explosive shotgun","Automatic shotgun","Assault SMG","Gold SMG","Light machine gun","Advanced sniper","Sticky bomb"};
    // Supplemental camera and boarding data are separate loader entries.
    static void VehicleSupport(int ep,int[] donors,Dictionary<string,int> origin){
        var offsets=new List<string>();
        var seen=new HashSet<string>();
        foreach(int i in donors)foreach(string raw in Lines(i,"vehOff.csv")){
            string line=Clean(raw);if(line.Length==0)continue;
            var f=Fields(line);
            Need(f.Length==14 && f[0]=="vehicle" && f[2]=="field" && f[4]=="pos"
                && f[8]=="angles" && f[12]=="fov","Bad camera row in "+game[i]);
            // TLAD contains unrelated cars. BUZZARD repeats BUMPER with a
            // generic fallback. Keep its first, authored offset. No POLICEW row.
            if(!origin.ContainsKey(f[1]) || origin[f[1]]!=i || !seen.Add(f[1]+"|"+f[3]))continue;
            offsets.Add(line);
        }
        Need(offsets.Count==new[]{1019,519,380}[ep],"Incomplete episode camera offsets");
        Save("vehOff.csv",offsets);
        if(ep==2)return;
        var board=new List<string>{"START_BOARDING_POINTS"};
        var boats=new HashSet<string>();
        int left=0;
        foreach(string raw in Lines(2,"VehicleExtras.dat")){
            string line=Clean(raw);if(line.Length==0)continue;
            var f=Fields(line);
            if(f[0]=="start_boarding_points")continue;
            if(f[0]=="end_boarding_points")break;
            if(f[0]=="boat_name"){
                Need(left==0 && f.Length==8 && f[2]=="num_boarding_points" && boats.Add(f[1]) &&
                    origin.ContainsKey(f[1]) && origin[f[1]]==2 && int.TryParse(f[3],out left) && left>0,
                    "Invalid donor boat");
            }else{
                Need(left>0 && f.Length==8 && f[0]=="x" && f[2]=="y" && f[4]=="z" &&
                    f[6]=="heading","Bad boarding point");
                --left;
            }
            board.Add(line);
        }
        Need(boats.Count==3 && left==0 && board.Count==24,"Incomplete boarding data");
        board.Add("END_BOARDING_POINTS");
        Save("VehicleExtras.dat",board);
    }
    static void Build(int ep){
        var donors=new[]{1,2}.Where(i=>i!=ep).ToArray();
        var active=new[]{0,ep}.Distinct().ToArray();
        var seen=new HashSet<string>();
        var handles=new HashSet<string>(active.SelectMany(i=>Handle(i)).Select(HKey));
        var need=new HashSet<string>();
        var catalog=new List<string>();
        var vehicles=new List<string>{"cars"};
        var origin=new Dictionary<string,int>();
        foreach(int i in active.Concat(donors)){
            foreach(var row in Sect(i,"vehicles.ide","cars")){
                var f=Fields(row);
                Need(f.Length>=5 && Regex.IsMatch(f[0],"^[a-z0-9_]+$"),"bad vehicle in "+game[i]+" "+f[0]);
                if(!seen.Add(f[0]))continue;
                origin[f[0]]=i;
                catalog.Add("V|"+f[0]+"|"+f[2]+"|"+game[i]);
                if(!donors.Contains(i))continue;
                vehicles.Add(row);
                if(!handles.Contains(f[3]))need.Add(f[3]);
            }
        }
        Need(seen.Count==179,"Expected 179 distinct Complete Edition vehicles. Found "+seen.Count+". Use original vehicle tables.");
        vehicles.Add("end");
        int addedVehicles=vehicles.Count-2;
        // Each DLC repeats the base vehshare_truck parent. Keep only the
        // missing child links belonging to the cars added by this overlay.
        var parents=new HashSet<string>();
        var linksToAdd=new List<string>();
        foreach(int i in active.Concat(donors)){
            foreach(string row in Sect(i,"vehicles.ide","txdp")){
                var f=Fields(row);
                if(!parents.Add(f[0]) || !donors.Contains(i))continue;
                if(origin.ContainsKey(f[0]) && origin[f[0]]==i){
                    Need(f.Length==2 && parents.Contains(f[1]),"Missing texture parent for "+f[0]);
                    linksToAdd.Add(row);
                }
            }
        }
        if(linksToAdd.Count>0){vehicles.Add("txdp");vehicles.AddRange(linksToAdd);vehicles.Add("end");}
        Save("vehicles.ide",vehicles);
        VehicleSupport(ep,donors,origin);
        var handling=new List<string>();
        foreach(int i in donors){
            var lines=Handle(i).ToList();
            var provide=new HashSet<string>(lines.Select(HKey).Where(need.Contains));
            handling.AddRange(lines.Where(x=>provide.Contains(HKey(x))));
            need.ExceptWith(provide);
        }
        Need(need.Count==0,"Unresolved handling "+String.Join(",",need));
        handling.Add(";the end");
        Save("handling.dat",handling);
        var cols=new List<string>();
        // SUPERD2 refers to palette indices 134 and 136. Keep the index order,
        // including 135. Luis already has these colours in his active table.
        int palette=active.Sum(i=>Sect(i,"carcols.dat","col").Count());
        if(ep!=2){
            var extra=Sect(2,"carcols.dat","col").ToList();
            Need(palette==134 && extra.Count==3,"Unexpected vehicle colour palette");
            cols.Add("col");cols.AddRange(extra);cols.Add("end");
            palette+=extra.Count;
        }
        Need(palette==137,"Incomplete vehicle colour palette");
        foreach(string group in new[]{"car","car3","car4"}){
            var data=new List<string>();
            foreach(int i in donors)foreach(string row in Sect(i,"carcols.dat",group)){
                var f=Fields(row);var k=f[0];if(!origin.ContainsKey(k)||origin[k]!=i)continue;
                // CE's Blade has 89.113 where the last colour quartet needs two indices.
                // Repair that delimiter only on the imported copy.
                string line=k=="blade" && group=="car4" ? row.Replace("89.113,","89,113,") : row;
                var values=Fields(line).Skip(1).Where(v=>v.Length>0).ToList();
                int stride=group=="car4"?4:group=="car3"?3:2;
                Need(values.Count>0 && values.Count%stride==0,"Incomplete colour group for "+k);
                foreach(string value in values){
                    int index;
                    Need(int.TryParse(value,out index) && index>=0 && index<palette,"Unknown colour for "+k);
                }
                data.Add(line);
            }
            if(data.Count>0){cols.Add(group);cols.AddRange(data);cols.Add("end");}
        }
        Save("colours.dat",cols);
        var effects=new List<string>{"1.0","EXPLOSIONFX_TABLE_START"};
        if(ep!=2){
            // Niko uses the TLAD launcher and pipe bomb. Johnny already has both.
            // Keep their slots. Only add missing explosive effects from Luis.
            var have=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach(int i in active.Concat(donors)){
                foreach(string raw in Lines(i,@"effects\explosionfx.dat")){
                    string key=Fields(raw)[0];
                    if(key.StartsWith("episodic_") && have.Add(key) && donors.Contains(i))effects.Add(raw);
                }
            }
            effects.Add("EXPLOSIONFX_TABLE_END");
            Save("effects.dat",effects);
        }
        var anim=new List<string>{"Version(3)"};
        var links=new List<string>();
        var used=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var weap=new List<string>{"weap"};
        var amat=new List<string>{"amat"};
        var weaponModels=new HashSet<string>();
        var slots=new HashSet<string>();
        var xml=new List<string>{"<weaponinfo version=\"1\">"};
        foreach(int i in active.Concat(donors)){
            foreach(var line in Lines(i,"animgrp.dat")){
                var s=Clean(line);
                if(s.StartsWith("VehicleToDrivebyLink(")){
                    if(s.Contains("veh@drivebybk_") && used.Add(Regex.Replace(s,@"\s","")) && donors.Contains(i))links.Add(s);
                    continue;
                }
                if(!s.StartsWith("WeaponGroup(") && !s.StartsWith("VehicleGroup(") &&
                  !(s.StartsWith("VehicleDrivebyGroup(") && s.Contains("veh@drivebybk_")))continue;
                var bits=s.Split(',',')'); if(bits.Length<3)continue;
                if(used.Add(bits[1].Trim()) && donors.Contains(i))anim.Add(s);
            }
            foreach(XmlElement node in ReadXml(i).SelectNodes("/weaponinfo/weapon")){
                var slot=node.GetAttribute("type");
                if(!slot.StartsWith("EPISODIC_") || !slots.Add(slot) || !donors.Contains(i))continue;
                // TBoGT owns every episode effect slot. Keep its launcher intact.
                // Reuse the base grenade effect for this one imported pipe bomb.
                if(ep==2 && slot=="EPISODIC_8"){
                    var fx=node.SelectSingleNode(".//explosion[@type='EPISODIC_1']") as XmlElement;
                    if(fx!=null)fx.SetAttribute("type","GRENADE");
                }
                xml.Add(node.OuterXml);
                var asset=node["assets"];
                if(asset!=null)weaponModels.Add(asset.GetAttribute("model").ToLowerInvariant());
            }
        }
        xml.Add("</weaponinfo>");
        Need(slots.Contains("EPISODIC_21"),"No parachute definition");
        Save("weapons.xml",xml);
        Save("anim.dat",anim.Concat(links));
        foreach(int i in donors){
            foreach(var s in Sect(i,"default.ide","weap"))if(weaponModels.Contains(Fields(s)[0]))weap.Add(s);
            foreach(var s in Sect(i,"default.ide","amat"))if(weaponModels.Contains(Fields(s)[0]))amat.Add(s);
        }
        weap.Add("end");
        if(ep!=2){
            weap.Add("objs");
            var props=new HashSet<string>{"e2_para_pack_dyn","e2_parachute","e2_parachute_f","e2_parachute_pack"};
            var materials=new HashSet<string>{"e2_para_pack_dyn","e2_parachute"};
            bool inMaterials=false;
            foreach(string r in File.ReadLines(Path.Combine(Dir(2),@"pc\data\maps\props\e2_xref.ide"))){
                var s=Clean(r);
                if(s=="amat"){inMaterials=true;continue;}
                if(s=="end"){inMaterials=false;continue;}
                var key=Fields(s)[0];
                if(inMaterials){if(materials.Remove(key))amat.Add(s);}
                else if(props.Remove(key))weap.Add(s);
            }
            Need(materials.Count==0 && props.Count==0,"Parachute assets incomplete");
            weap.Add("end");
        }
        amat.Add("end");
        Save("items.ide",weap.Concat(amat));
        for(int type=1;type<labels.Length;type++)if(labels[type]!=""){
            if(type>20)Need(slots.Contains("EPISODIC_"+(type-20)),"Missing type "+type);
            string from=type<20?"IV":(type>=29||(type==21&&ep==2))?"TBoGT":"TLAD";
            catalog.Add("W|"+type+"|"+labels[type]+"|"+from);
        }
        Save("catalog.txt",catalog);
        Console.WriteLine("{0} +{1} vehicles, +{2} weapon definitions, {3} animation groups, {4} choices",
            game[ep],addedVehicles,xml.Count-2,anim.Count-1,catalog.Count);
    }
    static int Main(string[] args){
        try{
            if(args.Length<2 || args.Length>3)throw new ArgumentException("Expected GTAIV, a new output directory and an optional IV6 staging root");
            root=Path.GetFullPath(args[0]);
            var issues=EpisodeGuard.Check(root,false,args.Length==3 ? Path.GetFullPath(args[2]) : null);
            Need(issues.Count==0,String.Join(" | ",issues));
            string stage=Path.GetFullPath(args[1]);
            Need(!Directory.Exists(stage) && !File.Exists(stage),"Use a new staging directory");
            foreach(int i in new[]{1,2})foreach(var name in new[]{@"pc\models\cdimages\vehicles.img",@"pc\models\cdimages\weapons_e"+i+".img",@"pc\anim\anim.img",@"pc\data\effects\gta_ep"+i+".wpfl","content.dat"}){
                Need(File.Exists(Path.Combine(Dir(i),name)),game[i]+" missing "+name);
            }
            Need(File.Exists(Path.Combine(Dir(2),@"pc\data\maps\props\e2_xref.img")),"No canopy archive");
            string folder=Path.Combine(stage,@"common\data\iv6episodes");
            for(int i=0;i<3;i++){dest=Path.Combine(folder,"e"+i);Directory.CreateDirectory(dest);Build(i);}
            File.WriteAllText(Path.Combine(folder,"v1.ready"),"[IV6Episodes]\r\nEnabled=1\r\n",Encoding.ASCII);
            return 0;
        }catch(Exception e){Console.Error.WriteLine("Episode sharing skipped. "+e.Message);return 1;}
    }
}
