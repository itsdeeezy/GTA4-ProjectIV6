// Compiled into every script (build.cmd). Questions to the disk without the game's thread waiting for them.
// VIFast has one helper thread that looks at each asked file ten times a second and publishes the answer as AppDomain data "IV6.disk" (path -> 0 not there, else its write time in UTC ticks).
// A file that is there, or an ini that is not as the script knows it, is always asked for directly again, so nobody acts on an old answer; what this saves is the "still nothing" of every script.
// Without VIFast, or with VIMinimap.ini [Safety] QuietDisk = 0, every question goes to the disk as before.
using System;
using System.IO;

static class Disk
{
    static Func<string, long> ask; static int looked;
    static long Known(string path)
    {
        if (ask == null) { if (looked > 2000) return -1; looked++; ask = AppDomain.CurrentDomain.GetData("IV6.disk") as Func<string, long>; if (ask == null) return -1; }
        return ask(path);
    }
    // as File.Exists
    public static bool There(string path) { return Known(path) != 0 && File.Exists(path); }
    // true: the file still has this write time (DateTime.MinValue = it is not there), nothing to read. false: look at it as before
    public static bool Same(string path, DateTime stamp) { long k = Known(path); return k > 0 ? k == stamp.Ticks : k == 0 && stamp == DateTime.MinValue; }
    // this script has just written the file itself: the next question of anybody is answered from the disk
    public static void Wrote(string path) { try { var w = AppDomain.CurrentDomain.GetData("IV6.wrote") as Action<string>; if (w != null) w(path); } catch { } }
    // tests: the runner's key file, " 1C 39 " or null; the helper thread reads it every 10 ms for all
    static Func<string> keys;
    public static string Keys(string path)
    {
        if (keys == null) keys = AppDomain.CurrentDomain.GetData("IV6.keys") as Func<string>;
        if (keys != null) return keys();
        return File.Exists(path) ? " " + File.ReadAllText(path).Trim().ToUpperInvariant() + " " : null;
    }
    // the game folder of a test run: lines that only tell how long something took are for those
    public static readonly bool Tests = File.Exists(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "winter_test.flag"));
}
