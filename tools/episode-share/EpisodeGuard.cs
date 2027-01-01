// Optional, read-only CE preflight. Build with EpisodePrep.cs and call
// EpisodeGuard.Check(root) before creating the overlay, or run standalone:
// csc /define:EPISODE_GUARD_EXE EpisodeGuard.cs
// EpisodeGuard.exe <GTAIV folder> [--quick]
// Full check is suitable at install/update. Quick check still fingerprints
// tables but compares only IMG file sizes. Neither mode changes game files.
using System;
using System.IO;
using System.Collections.Generic;
using System.Security.Cryptography;
using System.Text.RegularExpressions;

public static class EpisodeGuard
{
    // One tested CE 1.2.0.59 reference. A different fingerprint is unverified,
    // not proof of corruption. Keep IV6 itself usable when sharing is skipped.
    static readonly Dictionary<string,string> Tables = new Dictionary<string,string> {
        {@"TLAD\common\data\vehOff.csv", "f4640bc654e4d9536ca064a8405bc86e38cfb483083cd944c2d8b27b6fc8903d"},
        {@"TBoGT\common\data\vehOff.csv", "dcb58b5659399d17af29186f4491a359e805962df79102c801c7a95151869546"},
        {@"TBoGT\common\data\VehicleExtras.dat", "4c312e8624a827acc1d9de66c7995454534f743324bec07ca6e77671301bd73a"},
        {@"common\data\vehicles.ide", "66af4929c4d12672d45ebe7bada3ba9fd609d87c10a5c09fc9cd3a2c587d3e8e"},
        {@"common\data\handling.dat", "a6fa49ca549dcc5a19b3432e546afc3c536a49e9c38dc3fabcd054156914dc8d"},
        {@"common\data\carcols.dat", "fde62f4af106d81634a26a18b39dee7f3c58fda3ccca7fd4f41df863eef78907"},
        {@"common\data\animgrp.dat", "4ff39aeb9884f6e0e9704c52adef42354c6d01cd67ebeeb64228bca6ca1e0002"},
        {@"common\data\WeaponInfo.xml", "2fd327ea9d442bbd46eeeaed04b75d251ae0c1ab5671e68fc6152f65f7d201f3"},
        {@"common\data\default.ide", "a8394622abde2697fb76c431eac5bb26116e66c240c180d599e5e5625c0629b9"},
        {@"common\data\effects\explosionFx.dat", "4d94104cfed42b27cf962c72c0edbda1d2f3a7a7c2d7b6c6c7f4212893a51b60"},
        {@"common\data\images.txt", "ed05f278e0b8ca1f3c2715ce93258f1f4a6534ce2e12fc6c7847ffd509194486"},
        {@"common\data\default.dat", "46bbc678b8ae5240e0a63f9108648c86d41c6abc613b24f384d6c3a1dbe3340f"},
        {@"common\data\gta.dat", "936f5fd91c3fd0b4b54f7a486f57c9afe25d3840ce7a6cbe7d39267f022fc024"},
        {@"TLAD\common\data\vehicles.ide", "5e115cc1aaca49b86e045fb06364e6f5e190db342a50797d4cfdc1d29f61b491"},
        {@"TLAD\common\data\handling.dat", "7bb312e5959c42b09a5f50adc3899e0650a6ed6a38b0af90cf09f9e2e7706fa6"},
        {@"TLAD\common\data\carcols.dat", "dad579c33e8653f803145d2caeb451863bbdd4a1d0b6445db45b2ebf4cf7ae6c"},
        {@"TLAD\common\data\animgrp.dat", "a5f866a20cbca5ea47f2b0bfe538137d5fa4404e500ad1ec0c9936950ad116d3"},
        {@"TLAD\common\data\WeaponInfo.xml", "be4f2cb55ef4c48e7b8bd571958521605ead6667209a686a18bd72368474dc76"},
        {@"TLAD\common\data\default.ide", "04f13d9d625a9b924f1741db18077d356caf66747ece9fbb5dd99c26372adb2b"},
        {@"TLAD\common\data\effects\explosionFx.dat", "f4c293e8e4346b0e4061b851c0c6e4cccf844b42160dc5a85c46c5a3e0f8f469"},
        {@"TLAD\common\data\images.txt", "e739157f89a8dfc794f38deee7188e7eea8297ea7f3c48bdc7d52b67226c5032"},
        {@"TLAD\content.dat", "355501cd80c1b516b82387ff8e5bff062cc9ab762191142094342a89d71f2954"},
        {@"TBoGT\common\data\vehicles.ide", "b3de585d2e193573874df42e657127ee18baef7d877f5f801a261853101ac5c6"},
        {@"TBoGT\common\data\handling.dat", "68b8bd6ac555f739953dd417c65433e5cb7be0d3fbc00bca9b10f14822660aa0"},
        {@"TBoGT\common\data\carcols.dat", "179279705dcee24424c3cbd004ed4688a096cbbd6478a9d60a36afa4f6e91cd0"},
        {@"TBoGT\common\data\animgrp.dat", "2da44fba51bf08ef0b0f57ad8a922eb180be377ddb887aa215a8a8bf296c3a92"},
        {@"TBoGT\common\data\WeaponInfo.xml", "d0662bfb082ec5b4d484efe120c1bf519695b667a340ba75dabbb48871a55336"},
        {@"TBoGT\common\data\default.ide", "0aa70c31c95b04d8c4782bf56cb0369d201208993ee2d4a9e1533370ac9a86bd"},
        {@"TBoGT\common\data\effects\explosionFx.dat", "9d0889cb9bd2ab24c939d03d706d104cf6e5926d5483c6a80ed9275de9449745"},
        {@"TBoGT\common\data\images.txt", "44e352f4e692e81c6121b86a90b2615edfa3244a01caccc7bea7200a227a6848"},
        {@"TBoGT\content.dat", "21f9b939f62159e7e9eb16005376f24fd7733f6869b5dfd8e2ac0c199465c6f6"},
        {@"TBoGT\pc\data\maps\props\e2_xref.ide", "58e7b5eed3124338337a3bf1597f087669b3d49a15a25f0eef1bad3bebdcefcb"},
    };
    static readonly Dictionary<string,long> Sizes = new Dictionary<string,long> {
        {@"pc\models\cdimages\vehicles.img", 85622784L},
        {@"pc\models\cdimages\weapons.img", 5556224L},
        {@"pc\anim\anim.img", 82358272L},
        {@"TLAD\pc\models\cdimages\vehicles.img", 24721408L},
        {@"TLAD\pc\models\cdimages\weapons_e1.img", 1757184L},
        {@"TLAD\pc\anim\anim.img", 19124224L},
        {@"TBoGT\pc\models\cdimages\vehicles.img", 30183424L},
        {@"TBoGT\pc\models\cdimages\weapons_e2.img", 3807232L},
        {@"TBoGT\pc\anim\anim.img", 63600640L},
        {@"TBoGT\pc\data\maps\props\e2_xref.img", 45051904L},
    };
    static readonly Dictionary<string,string> Images = new Dictionary<string,string> {
        {@"pc\models\cdimages\vehicles.img", "fd49465c905dc01c43d13c424ab643164a565720e3e5ccf04c59eb7d853a36b0"},
        {@"pc\models\cdimages\weapons.img", "b734fe16cc2ffce1c8fb3f7a15b2304abcb154fc0d73b84c83707445b6d53e8b"},
        {@"pc\anim\anim.img", "526b1e14aa7dc40c3f23e4f4748b481db95c13e79bca712698361c356c692a08"},
        {@"TLAD\pc\models\cdimages\vehicles.img", "0dc624999700d4bfc64d1d47eb2a1315876f23663beffd0a5fb79e3bc30075fb"},
        {@"TLAD\pc\models\cdimages\weapons_e1.img", "65134907f196db1ff04c91f29a7a20c82f6b8a527f4c224c62c9ea3e0521d25a"},
        {@"TLAD\pc\anim\anim.img", "b3001162174f216bbca5b5b59d178e2a6b4c0ab59cf5227fc9a6fc8964ac8813"},
        {@"TBoGT\pc\models\cdimages\vehicles.img", "2ae5cc096f0267aae96eda9ffc0a9e473012784531504ba436377c69c2f85497"},
        {@"TBoGT\pc\models\cdimages\weapons_e2.img", "097dcc3b333ba35d90b44ae6eaf88ae5be8c945bae1b365c66417f3271374cc1"},
        {@"TBoGT\pc\anim\anim.img", "06ac0ab6cbd0170caab88a2ab016b87f63ecad46beb499bf6a742be47e9532fc"},
        {@"TBoGT\pc\data\maps\props\e2_xref.img", "601cb991a2c6c80fd473eff47fac208f9e86586bc76426c65759557df1a76777"},
    };

    static string Digest(string file)
    {
        using(var sha = SHA256.Create())
        using(var input = File.OpenRead(file))
            return BitConverter.ToString(sha.ComputeHash(input)).Replace("-", "").ToLowerInvariant();
    }

    static readonly Regex OtherPack = new Regex(
        @"(^|[ _.-])(tace|the[ _.-]*actual[ _.-]*complete[ _.-]*edition)([ _.-]|$)",
        RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);

    static void Scan(string root, string rel, bool update, List<string> issues)
    {
        string dir = Path.Combine(root, rel);
        if (!Directory.Exists(dir)) return;
        foreach (var path in Directory.EnumerateFileSystemEntries(dir))
        {
            string name = Path.GetFileName(path), r = Path.Combine(rel, name);
            FileAttributes attr = File.GetAttributes(path);
            bool folder = (attr & FileAttributes.Directory) != 0;
            if (OtherPack.IsMatch(name) && (folder || Regex.IsMatch(name,
                    @"\.(asi|dll|ini|img|xml|dat|ide|wpl)$", RegexOptions.IgnoreCase)))
                issues.Add("Possible episode pack: " + r);
            if (!update) continue;
            if (folder)
            {
                if (name.Equals("iv6episodes", StringComparison.OrdinalIgnoreCase))
                    issues.Add("Existing overlay redirect: " + r);
                else if ((attr & FileAttributes.ReparsePoint) != 0)
                    issues.Add("Unverified update link: " + r);
                else Scan(root, r, true, issues);
            }
            // The stock FusionFix distribution includes its own TBoGT colour correction.
            // Other locations, modified copies and file links still count as overrides.
            else if (r.Equals(@"update\TBoGT\common\data\carcols.dat",StringComparison.OrdinalIgnoreCase) &&
                     (attr & FileAttributes.ReparsePoint)==0 && new FileInfo(path).Length==4331 &&
                     Digest(path)=="f0b5e4818a44e9ffdbf169f0579533dc11bfb4d2a248292a31c9a268de52e7f9")
                continue;
            else if (OverrideNames.Contains(name))
                issues.Add("Possible override: " + r);
        }
    }

    static readonly HashSet<string> OverrideNames = MakeNames();
    static HashSet<string> MakeNames()
    {
        var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (string key in Tables.Keys) names.Add(Path.GetFileName(key));
        foreach (string key in Images.Keys) names.Add(Path.GetFileName(key));
        return names;
    }

    internal static void CheckOverrides(string root, List<string> issues)
    {
        foreach (string rel in new[]{"", "plugins", "scripts", "TLAD", "TBoGT"})
            Scan(root, rel, false, issues);
        Scan(root, "update", true, issues);
    }

    public static List<string> Check(string path, bool quick = false, string staging = null)
    {
        var issues = new List<string>();
        try
        {
            string root = Path.GetFullPath(path);
            if (!Directory.Exists(root)) { issues.Add("Missing game directory"); return issues; }
            // A fresh IV6 install may still have the loader in the launcher's
            // verified staging tree. The original CE tables always come from root.
            bool included = staging!=null && File.Exists(Path.Combine(staging,@"plugins\IV6Fix.asi")) &&
                            File.Exists(Path.Combine(staging,@"plugins\GTAIV.EFLC.FusionFix.asi"));
            if (!included && !File.Exists(Path.Combine(root, @"plugins\GTAIV.EFLC.FusionFix.asi")) &&
                !File.Exists(Path.Combine(root, "GTAIV.EFLC.FusionFix.asi")))
                issues.Add("FusionFix was not found");
            CheckOverrides(root, issues);
            foreach (var row in Tables)
            {
                string p = Path.Combine(root, row.Key);
                if (!File.Exists(p)) issues.Add("Missing: " + row.Key);
                else if (new FileInfo(p).Length > 2097152 || Digest(p) != row.Value)
                    issues.Add("Unverified table: " + row.Key);
            }
            foreach (var row in Sizes)
            {
                string p = Path.Combine(root, row.Key);
                if (!File.Exists(p)) issues.Add("Missing: " + row.Key);
                else if (new FileInfo(p).Length != row.Value || (!quick && Digest(p) != Images[row.Key]))
                    issues.Add("Unverified archive: " + row.Key);
            }
        }
        catch (Exception ex) { issues.Add("Preflight could not finish: " + ex.Message); }
        return issues;
    }

#if EPISODE_GUARD_EXE
    public static int Main(string[] args)
    {
        if (args.Length < 1 || args.Length > 2 || (args.Length == 2 && args[1] != "--quick"))
        {
            Console.Error.WriteLine("Usage: EpisodeGuard.exe <GTAIV folder> [--quick]");
            return 2;
        }
        var issues = Check(args[0], args.Length == 2);
        foreach (string issue in issues) Console.Error.WriteLine(issue);
        if (issues.Count != 0) return 1;
        Console.WriteLine("PASS {0} stock tables, {1} archive {2}, no known overrides",
            Tables.Count, Sizes.Count, args.Length == 2 ? "sizes" : "hashes");
        return 0;
    }
#endif
}
