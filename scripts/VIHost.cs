// VIHost: our scripts take their turn one after another on ONE thread.
// Why: ScriptHookDotNet gives every script its own thread and hands the game's thread over to each of them in every frame, due or not: two thread switches a script.
// Here those scripts stay the same objects with the same events, keys and intervals (ScriptHookDotNet's own Script.DoTick is called), only the hand-over happens once.
// A script that calls Wait() keeps the thread it waits on; the second host goes on with the others in the same frame, and a script that waits again and again gets its own thread back.
// Nothing found as expected in ScriptHookDotNet = nothing is changed. Off: VIMinimap\VIMinimap.ini [Safety] ScriptsTogether = 0.
using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Reflection.Emit;
using System.Runtime.ExceptionServices;
using System.Threading;
using GTA;

static class Together
{
    sealed class Guest { public Script s; public object own; public string name; public int frame = -1, waits; public DateTime waited; public volatile bool busy; public bool gone; }
    static readonly string[] OURS = { "CharacterSwitch", "Gunplay", "iFruitOS", "VIAtms", "VIBank", "VIBody", "VIRaces", "VIDrive", "VIDriveCam", "VIDrugs", "VIExtras", "VIFast", "VIFuel", "VIGarage", "VIHud",
        "VIMinimap", "VIModShop", "VIOptions", "VIPlaces", "VIPolice", "VIRadio", "VIRecordedCars", "VIRob", "VIRyde", "VISafe", "VIScenes", "VISkills", "VISling", "VIStreet", "VITrunk", "VIWaink", "VIWinter" };
    const BindingFlags ANY = BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;
    delegate int FrameFn(object domain); delegate object ThreadFn(Script s); delegate void SetThreadFn(Script s, object t); delegate void TickFn(Script s); delegate void CurrentFn(object domain, Script s);
    static FrameFn frameNo; static ThreadFn threadOf; static SetThreadFn setThread; static TickFn doTick; static CurrentFn current; static MethodInfo scriptError, abort; static FieldInfo runs; static int faults;
    static FieldInfo scriptOf; static object domain; static IList threads; static List<Guest> guests; static int state; static DateTime began = DateTime.MinValue; static bool wanted = true; static int said;
    static readonly string logPath = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "scripts\\VIHost.log");
    static void Log(string s) { if (said++ < 200) try { File.AppendAllText(logPath, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }

    static T Need<T>(T x, string what) where T : class { if (x == null) throw new Exception("ScriptHookDotNet has no " + what); return x; }
    static T Emit<T>(Type ret, Type[] args, Action<ILGenerator> body) where T : class
    { var m = new DynamicMethod("VIHost" + typeof(T).Name, ret, args, typeof(Script).Module, true); body(m.GetILGenerator()); return (T)(object)m.CreateDelegate(typeof(T)); }

    // The native crash code alone cannot tell which managed method failed.
    // Keep this local and bounded. Do not include messages, arguments or file paths.
    static readonly object failureGate = new object();
    static int listening;
    static void WatchFailures()
    {
        if (Interlocked.Exchange(ref listening, 1) != 0) return;
        try { AppDomain.CurrentDomain.UnhandledException += LastError; }
        catch { Interlocked.Exchange(ref listening, 0); }
    }
    static void LastError(object sender, UnhandledExceptionEventArgs e)
    {
        try { ReportError("unhandled (terminating " + e.IsTerminating + ")", e.ExceptionObject as Exception); }
        catch { }
    }
    static void ReportError(string context, Exception error)
    {
        try {
            var text = new System.Text.StringBuilder(512);
            text.Append(DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss.fff")).Append(" ").Append(context);
            for (int n = 0; n < 3 && error != null; n++, error = error.InnerException)
            {
                text.Append(n == 0 ? " " : " caused by ").Append(error.GetType().FullName);
                var trace = new System.Diagnostics.StackTrace(error, false);
                for (int i = 0; i < Math.Min(trace.FrameCount, 6); i++)
                {
                    var frame = trace.GetFrame(i);
                    MethodBase method = frame == null ? null : frame.GetMethod();
                    if (method == null) continue;
                    text.Append(" <- ");
                    if (method.DeclaringType != null) text.Append(method.DeclaringType.FullName).Append(".");
                    text.Append(method.Name);
                }
            }
            var line = text.ToString(0, Math.Min(text.Length, 2048)).Replace('\n', ' ').Replace('\r', ' ') + Environment.NewLine;
            // Prepare replaces VIHost.log next launch. Keep bounded failure
            // metadata across retries. Never copy exception messages or paths.
            try { File.AppendAllText(logPath, line); } catch { }
            string history = Path.ChangeExtension(logPath, "failures.log");
            if (!Monitor.TryEnter(failureGate, 20)) return;
            try {
                using (var file = new FileStream(history, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.Read)) {
                    const int limit = 32768;
                    var bytes = System.Text.Encoding.UTF8.GetBytes(line);
                    if (file.Length > limit) return;
                    if (file.Length + bytes.Length > limit) file.SetLength(0);
                    file.Position = file.Length;
                    file.Write(bytes, 0, bytes.Length);
                    file.Flush();
                }
            }
            finally { Monitor.Exit(failureGate); }
        } catch { }
    }

    // a loaded save ends all scripts and starts them anew, with new threads: nothing of the old list may stay
    public static void Begin() { WatchFailures(); state = 0; faults = 0; guests = null; began = DateTime.MinValue; domain = null; threads = null; }
    static void Prepare()
    {
        try { if (File.Exists(logPath) && File.GetLastWriteTime(logPath) < System.Diagnostics.Process.GetCurrentProcess().StartTime) File.Delete(logPath); } catch { }      // one log a game, all its loads in it
        string ini = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "VIMinimap\\VIMinimap.ini"), part = "";
        if (File.Exists(ini)) foreach (string raw in File.ReadAllLines(ini))
        {
            string l = raw.Split(';')[0].Replace(" ", "").Trim().ToLowerInvariant();
            if (l.StartsWith("[")) part = l; else if (part == "[safety]" && l == "scriptstogether=0") wanted = false;
        }
        Assembly a = typeof(Script).Assembly;
        Type rem = Need(a.GetType("GTA.RemoteScriptDomain"), "RemoteScriptDomain"), thr = Need(a.GetType("GTA.ScriptThread"), "ScriptThread");
        domain = Need(Need(rem.GetField("pInstance", ANY), "pInstance").GetValue(null), "running domain");
        threads = Need(Need(rem.GetField("scriptThreadList", ANY), "scriptThreadList").GetValue(domain) as IList, "thread list");
        scriptOf = Need(thr.GetField("script", ANY), "ScriptThread.script");
        FieldInfo num = Need(rem.GetField("FrameNum", ANY), "FrameNum"), mine = Need(typeof(Script).GetField("myThread", ANY), "myThread");
        MethodInfo tick = Need(typeof(Script).GetMethod("DoTick", ANY, null, Type.EmptyTypes, null), "DoTick"), cur = Need(rem.GetMethod("SetCurrentScript", ANY, null, new[] { typeof(Script) }, null), "SetCurrentScript");
        abort = Need(typeof(Script).GetMethod("Abort", ANY, null, Type.EmptyTypes, null), "Abort");
        scriptError = rem.GetMethod("ScriptError", ANY, null, new[] { typeof(Script), typeof(string), typeof(Exception) }, null);
        runs = Need(Need(a.GetType("GTA.NetThread"), "NetThread").GetField("bRunning", ANY), "bRunning"); if (runs.FieldType != typeof(int)) throw new Exception("bRunning of another kind");
        if (num.FieldType != typeof(int) || mine.FieldType != thr) throw new Exception("fields of another kind");
        frameNo = Emit<FrameFn>(typeof(int), new[] { typeof(object) }, g => { g.Emit(num.IsStatic ? OpCodes.Nop : OpCodes.Ldarg_0); if (!num.IsStatic) g.Emit(OpCodes.Castclass, rem); g.Emit(num.IsStatic ? OpCodes.Ldsfld : OpCodes.Ldfld, num); g.Emit(OpCodes.Ret); });
        threadOf = Emit<ThreadFn>(typeof(object), new[] { typeof(Script) }, g => { g.Emit(OpCodes.Ldarg_0); g.Emit(OpCodes.Ldfld, mine); g.Emit(OpCodes.Ret); });
        setThread = Emit<SetThreadFn>(typeof(void), new[] { typeof(Script), typeof(object) }, g => { g.Emit(OpCodes.Ldarg_0); g.Emit(OpCodes.Ldarg_1); g.Emit(OpCodes.Castclass, thr); g.Emit(OpCodes.Stfld, mine); g.Emit(OpCodes.Ret); });
        doTick = Emit<TickFn>(typeof(void), new[] { typeof(Script) }, g => { g.Emit(OpCodes.Ldarg_0); g.Emit(OpCodes.Callvirt, tick); g.Emit(OpCodes.Ret); });
        current = Emit<CurrentFn>(typeof(void), new[] { typeof(object), typeof(Script) }, g => { g.Emit(OpCodes.Ldarg_0); g.Emit(OpCodes.Castclass, rem); g.Emit(OpCodes.Ldarg_1); g.Emit(OpCodes.Callvirt, cur); g.Emit(OpCodes.Ret); });
    }

    // Only the last one in the list may change it: ScriptHookDotNet walks from the end to 0, so after place 0 nothing of this frame reads it any more.
    static bool Last(Script me)
    {
        object t = threadOf(me); int at = threads.IndexOf(t); if (at < 0) return false; if (at == 0) return true;
        object first = threads[0]; threads[0] = t; threads[at] = first; return false;      // our turn comes again at place 0
    }
    static void Collect()
    {
        guests = new List<Guest>(); var stay = new List<string>();
        for (int i = threads.Count - 1; i > 0; i--)
        {
            Script s = scriptOf.GetValue(threads[i]) as Script; if (s == null) continue; string n = s.GetType().Name;
            if (Array.IndexOf(OURS, n) < 0) { if (!(s is VIHostB)) stay.Add(n); continue; }
            guests.Insert(guests.Count, new Guest { s = s, own = threads[i], name = n });
        }
        foreach (Guest g in guests) threads.Remove(g.own);
        Log("together: " + guests.Count + " scripts take their turn on one thread; on their own: " + (stay.Count == 0 ? "none" : string.Join(" ", stay.ToArray())));
    }
    static void Release(Guest g) { g.gone = true; if (threads.IndexOf(g.own) < 0) threads.Add(g.own); }

    [HandleProcessCorruptedStateExceptions]
    static void Turn(Guest g, object host)
    {
        g.busy = true;
        try { setThread(g.s, host); current(domain, g.s); doTick(g.s); }
        catch (ThreadAbortException)
        {   // a load while this script waited here: the abort meant for it hit the host's thread. Its own thread has to end by itself, or ScriptHookDotNet waits 10 s for it
            try { runs.SetValue(g.own, 0); Log(g.name + " waited while the scripts were ended: its own thread ends too"); } catch { }
            throw;
        }
        catch (Exception x)
        {                                                                   // as ScriptHookDotNet does it: say so, end this one script, the others go on
            g.gone = true; ReportError(g.name + " ended by an error", x); setThread(g.s, g.own);
            try { if (scriptError != null) scriptError.Invoke(domain, new object[] { g.s, "Tick", x }); } catch { }
            try { abort.Invoke(g.s, null); } catch { }
        }
        finally { if (!g.gone) setThread(g.s, g.own); g.busy = false; }
    }

    // An error in here must not end a host: with both gone nobody would run the others any more. Three errors = every script gets its thread back for good.
    public static void Tick(Script me, bool first)
    {
        if (faults >= 3) { if (guests != null && !first) try { if (Last(me)) { for (int i = guests.Count - 1; i >= 0; i--) if (!guests[i].gone && !guests[i].busy) Release(guests[i]); guests.RemoveAll(q => q.gone); if (guests.Count == 0) { guests = null; state = -1; } } } catch { } return; }
        try { Run(me, first); }
        catch (ThreadAbortException) { throw; }
        catch (Exception x) { faults++; ReportError("host tick " + faults, x); }
    }
    static void Run(Script me, bool first)
    {
        if (state < 0) return;
        if (state == 0)
        {
            if (first) return;
            if (began == DateTime.MinValue) { began = DateTime.Now; try { Prepare(); if (!wanted) { state = -1; Log("off (ScriptsTogether = 0)"); } } catch (Exception x) { state = -1; ReportError("host prepare, separate threads", x); } return; }
            if ((DateTime.Now - began).TotalSeconds < 4) return;            // every script has begun and VIFast has tested itself
            state = 1;
        }
        object off = AppDomain.CurrentDomain.GetData("IV6.apart"); bool apart = off is int && (int)off != 0;      // tests: both ways in one drive
        if (guests == null)
        {
            if (first || apart || !Last(me)) return;
            try { Collect(); } catch (Exception x) { state = -1; ReportError("host collect, separate threads", x); if (guests != null) foreach (Guest g in guests) Release(g); }
            return;
        }
        if (apart)
        {
            if (first || !Last(me)) return;
            foreach (Guest g in guests) if (g.busy) return;
            for (int i = guests.Count - 1; i >= 0; i--) if (!guests[i].gone) Release(guests[i]); guests = null; Log("apart again"); return;      // backwards: the list is walked from its end, so everybody keeps his place
        }
        int f = frameNo(domain); object host = threadOf(me); bool any = false;
        for (int i = 0; i < guests.Count; i++)
        {
            Guest g = guests[i]; if (g.gone) { any = true; continue; }
            if (g.busy) continue;                                           // it waits on the other host's thread
            if (g.frame == f) { if (!first && g.waits >= 4 && threads.IndexOf(host) == 0) { Release(g); any = true; Log(g.name + " waits often: it has its own thread again"); } continue; }
            g.frame = f; Turn(g, host); if (guests == null) return;
            int after = frameNo(domain); if (after == f) continue;          // it waited: the other host has gone on with the rest meanwhile
            DateTime now = DateTime.Now; g.waits = (now - g.waited).TotalSeconds > 60 ? 1 : g.waits + 1; g.waited = now; f = after;
        }
        current(domain, me);
        if (any && !first) guests.RemoveAll(q => q.gone && !q.busy);
    }
}

public class VIHost : Script { public VIHost() { Together.Begin(); Interval = 0; Tick += delegate { Together.Tick(this, false); }; } }
public class VIHostB : Script { public VIHostB() { Interval = 0; Tick += delegate { Together.Tick(this, true); }; } }
