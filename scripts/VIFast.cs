// VIFast: native calls of every .NET script run directly instead of through ScriptHookDotNet's thread hand-off
// (native side and the reason: native\VIMinimap\FastCalls.h). Installs only when ScriptHookDotNet looks exactly as
// expected and a self-test gives the same answers both ways; anything else keeps the old path.
// Off: VIMinimap\VIMinimap.ini [Safety] FastScripts = 0.
using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Reflection.Emit;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Security;
using System.Threading;
using GTA;
using GTA.Native;
using Pointer = GTA.Native.Pointer;

public unsafe class VIFast : Script {
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl), SuppressUnmanagedCodeSecurity] static extern int* IV6FastOpen();
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl), SuppressUnmanagedCodeSecurity] static extern void IV6FastProbe();
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl), SuppressUnmanagedCodeSecurity] static extern uint IV6FastCall(IntPtr fn, int* args);
    [DllImport("ScriptHook.dll", EntryPoint = "?GetNativeAddress@Game@@SAPAXPBD@Z", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)] static extern IntPtr Address(string name);
    [DllImport("kernel32.dll")] static extern bool VirtualProtect(IntPtr p, IntPtr n, uint now, out uint old);

    delegate void ArgFn(Parameter p, IntPtr cxt);
    delegate object ResultFn(Type t);
    delegate object RaiseFn(int id, object[] args);
    delegate Thread ThreadFn();

    const BindingFlags ANY = BindingFlags.Static | BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
    static readonly IntPtr SLOW = IntPtr.Zero, MISSING = (IntPtr)1;
    static readonly Dictionary<string, IntPtr> known = new Dictionary<string, IntPtr>(StringComparer.Ordinal);
    static readonly Dictionary<IntPtr, IntPtr> knownRaw = new Dictionary<IntPtr, IntPtr>();
    static readonly Dictionary<string, int> slowNames = new Dictionary<string, int>();
    static readonly HashSet<string> faults = new HashSet<string>();
    static int* open; static int* cxt; static bool on, count;
    static ArgFn push, after; static ResultFn result; static RaiseFn raise; static ThreadFn running;
    static int evCall, evInvoke; static long nFast, nSlow; static int started;
    static readonly string logPath = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "scripts\\VIFast.log");
    int frames, step, nextReport;

    static void Log(string s) { try { File.AppendAllText(logPath, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }

    // ---- (25 Dec) files asked for by all scripts (scripts\shared\Disk.cs) -----------------------------------------------------
    // About eighteen of our scripts look ten times a second whether a test order lies in the game folder, and every two seconds whether their ini was changed. In the game one
    // such question holds the game's thread for about 0.1 ms. This thread asks instead, ten times a second for each file somebody wanted to know about.
    [StructLayout(LayoutKind.Sequential, Pack = 4)] struct FileData { public uint attributes; public long made, read, written; public uint high, low; }
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, EntryPoint = "GetFileAttributesExW"), SuppressUnmanagedCodeSecurity] static extern bool FileInfoOf(string path, int level, out FileData d);
    sealed class Asked { public string path; public long stamp; public volatile int at, turn; public volatile bool again; }
    // No script ever waits for the helper: the table is only read, a new file makes a new table; turn = the stamp was renewed or the file written since the helper began to look.
    static readonly object adding = new object(); static volatile Dictionary<string, Asked> asked = new Dictionary<string, Asked>(StringComparer.OrdinalIgnoreCase); static Thread diskThread; static volatile string keysNow; static bool keysRun;
    static readonly string root = AppDomain.CurrentDomain.BaseDirectory;
    static long Stamp(string path) { FileData d; return FileInfoOf(path, 0, out d) && (d.attributes & 0x10) == 0 ? d.written + 504911232000000000L : 0; }      // UTC ticks as File.GetLastWriteTimeUtc
    static bool oldAsk;
    static long AskDisk(string path) {
        if (oldAsk) return -1; Asked a; bool have = asked.TryGetValue(path, out a);
        if (have && !a.again) { a.at = Environment.TickCount; return Interlocked.Read(ref a.stamp); }
        if (have) { a.turn++; a.again = false; }
        long s = Stamp(path);
        if (have) { Interlocked.Exchange(ref a.stamp, s); a.at = Environment.TickCount; return s; }
        lock (adding) if (!asked.ContainsKey(path)) { var more = new Dictionary<string, Asked>(asked, StringComparer.OrdinalIgnoreCase); more[path] = new Asked { path = path, stamp = s, at = Environment.TickCount }; asked = more; }
        return s;
    }
    static void WroteFile(string path) { Asked a; if (asked.TryGetValue(path, out a)) { a.turn++; a.again = true; } }
    static void DiskLoop() {
        string keyFile = Path.Combine(root, "headless_keys.txt"); int next = Environment.TickCount; int trimAt = Environment.TickCount;
        while (true) {
            try {
                if (keysRun) try { keysNow = Stamp(keyFile) != 0 ? " " + File.ReadAllText(keyFile).Trim().ToUpperInvariant() + " " : null; } catch { }
                int t = Environment.TickCount;
                if (unchecked(t - next) >= 0) {
                    next = t + 100;
                    foreach (Asked a in asked.Values) { if (unchecked(t - a.at) >= 60000) { a.again = true; continue; } int turn = a.turn; long s = Stamp(a.path); if (!a.again && a.turn == turn) Interlocked.Exchange(ref a.stamp, s); }
                }
                if (unchecked(t - trimAt) >= 0) { trimAt = t + 300000; Trim(); }
            } catch (ThreadAbortException) { throw; } catch { }
            Thread.Sleep(keysRun ? 10 : 50);
        }
    }
    // Our logs may not grow for ever on a player's disk: over 2 MB the newest 500 KB stay.
    static readonly string[] LOGS = { "CharacterSwitch", "Gunplay", "iFruitOS", "VIAtms", "VIBank", "VIBody", "VICityEvents", "VIDrive", "VIDriveCam", "VIDrugs", "VIExtras", "VIFast", "VIFuel", "VIGarage", "VIHost", "VIHud",
        "VIMinimap", "VIModShop", "VIOptions", "VIPlaces", "VIPolice", "VIRadio", "VIRob", "VIRyde", "VISafe", "VIScenes", "VISkills", "VISling", "VIStreet", "VITrunk", "VIWaink", "VIWinter" };
    static void Trim() {
        if (count) return;      // a test run is read afterwards as a whole
        foreach (string n in LOGS) try {
            string p = Path.Combine(root, "scripts\\" + n + ".log"); var f = new FileInfo(p); if (!f.Exists || f.Length < 2000000) continue;
            using (var s = new FileStream(p, FileMode.Open, FileAccess.ReadWrite, FileShare.Read)) {
                byte[] b = new byte[500000]; s.Position = s.Length - b.Length; int k = 0, r; while (k < b.Length && (r = s.Read(b, k, b.Length - k)) > 0) k += r;
                int from = Array.IndexOf(b, (byte)10, 0, k) + 1; s.Position = 0; s.Write(b, from, k - from); s.SetLength(k - from);
            }
        } catch { }
    }
    static bool Wanted(string key) {      // VIMinimap\VIMinimap.ini [Safety] key = 0
        try {
            string part = ""; foreach (string raw in File.ReadAllLines(Path.Combine(root, "VIMinimap\\VIMinimap.ini"))) {
                string l = raw.Split(';')[0].Replace(" ", "").Replace("\t", "").ToLowerInvariant(); if (l.StartsWith("[")) part = l; else if (part == "[safety]" && l == key.ToLowerInvariant() + "=0") return false; }
        } catch { }
        return true;
    }
    static void StartDisk() {
        if (diskThread != null && diskThread.IsAlive) return;
        if (!Wanted("QuietDisk")) { Log("files: every script asks the disk itself (QuietDisk = 0)"); return; }
        keysRun = File.Exists(Path.Combine(root, "headless_dell.txt"));
        AppDomain.CurrentDomain.SetData("IV6.disk", new Func<string, long>(AskDisk)); AppDomain.CurrentDomain.SetData("IV6.wrote", new Action<string>(WroteFile));
        AppDomain.CurrentDomain.SetData("IV6.keys", new Func<string>(delegate { return keysNow; }));      // a player has no such file: always "nothing", without asking
        diskThread = new Thread(DiskLoop); diskThread.IsBackground = true; diskThread.Priority = ThreadPriority.BelowNormal; diskThread.Start();
    }

    // ---- (25 Dec) people and cars -------------------------------------------------------------------------------------------
    // World.GetPeds / GetVehicles hand the thread over once to read the game's list. It is read here on the script's own thread, by ScriptHookDotNet's own reader and the same two questions a
    // person / car. Used only after three lists of each kind came out the same both ways. Off: [Safety] DirectLists = 0.
    delegate int[] ListFn(); static ListFn pedList, carList; static IntPtr pedPool, carPool; static int evPeds, evCars, listTrust; static bool lists; static int listNext, listBad; static readonly int* own = (int*)Marshal.AllocHGlobal(512);
    static int[] Peds(Model m) { int[] r = lists && listTrust >= 6 ? Near(pedList, "DOES_CHAR_EXIST", "GET_CHAR_MODEL", m) : null; return r ?? raise(evPeds, new object[] { m }) as int[] ?? new int[0]; }
    static int[] Cars(Model m) { int[] r = lists && listTrust >= 6 ? Near(carList, "DOES_VEHICLE_EXIST", "GET_CAR_MODEL", m) : null; return r ?? raise(evCars, new object[] { m }) as int[] ?? new int[0]; }
    static int[] Near(ListFn list, string exists, string model, Model m) {
        if (oldAsk || !Direct()) return null;
        IntPtr e = Find(exists), g = Find(model); if (e == SLOW || e == MISSING || g == SLOW || g == MISSING) return null;
        if (*(int*)(list == pedList ? pedPool : carPool) == 0) return null;      // no list yet (loading)
        int[] all = list(); if (all == null) return null; int n = 0, want = m.Hash; int* c = own, a = own + 32, r = own + 64;      // a native's call: where the answer goes, how many arguments, the arguments
        for (int i = 0; i < all.Length; i++) {
            int id = all[i]; c[0] = (int)r; c[1] = 1; c[2] = (int)a; c[3] = 0; a[0] = id; r[0] = 0; if (IV6FastCall(e, c) != 0) return null;
            if ((r[0] & 0xFF) == 0) continue;
            c[0] = (int)r; c[1] = 2; c[2] = (int)a; c[3] = 0; a[0] = id; a[1] = (int)(r + 8); r[8] = 0; if (IV6FastCall(g, c) != 0) return null;
            if (r[8] != 0 && (want == 0 || want == r[8])) all[n++] = id;
        }
        Array.Resize(ref all, n); return all;
    }
    static bool SameList(ListFn list, string exists, string model, int ev) {
        int[] a = Near(list, exists, model, Model.Null), b = raise(ev, new object[] { Model.Null }) as int[]; if (a == null || b == null || a.Length != b.Length) return false;
        for (int i = 0; i < a.Length; i++) if (a[i] != b[i]) return false; return true;
    }
    static void InstallLists() {
        if (!Wanted("DirectLists")) { Log("lists of people and cars: the old way (DirectLists = 0)"); return; }
        Assembly a = typeof(Function).Assembly; Type mem = Need(a.GetType("unmanaged.MemoryAccess"), "MemoryAccess"), ev = Need(a.GetType("GTA.RemoteEvent"), "RemoteEvent");
        pedList = (ListFn)Delegate.CreateDelegate(typeof(ListFn), Need(mem.GetMethod("GetPedHandleList", ANY), "GetPedHandleList")); carList = (ListFn)Delegate.CreateDelegate(typeof(ListFn), Need(mem.GetMethod("GetVehicleHandleList", ANY), "GetVehicleHandleList"));
        evPeds = (int)Enum.Parse(ev, "GetValidPedHandles"); evCars = (int)Enum.Parse(ev, "GetValidVehicleHandles");
        MethodInfo p = Need(typeof(World).GetMethod("GetValidPedHandles", ANY, null, new[] { typeof(Model) }, null), "GetValidPedHandles"), c = Need(typeof(World).GetMethod("GetValidVehicleHandles", ANY, null, new[] { typeof(Model) }, null), "GetValidVehicleHandles");
        uint pa = (uint)Need(mem.GetField("ADDRESS_PEDPOOL", ANY), "ADDRESS_PEDPOOL").GetValue(null), ca = (uint)Need(mem.GetField("ADDRESS_VEHICLEPOOL", ANY), "ADDRESS_VEHICLEPOOL").GetValue(null);
        if (pa == 0 || ca == 0) { Log("lists of people and cars: no address for this game, the old way stays"); return; } pedPool = (IntPtr)(int)pa; carPool = (IntPtr)(int)ca;
        if (p.ReturnType != typeof(int[]) || c.ReturnType != typeof(int[])) throw new Exception("lists of another kind");
        for (int i = 0; i < 128; i++) own[i] = 0; RuntimeHelpers.PrepareMethod(typeof(VIFast).GetMethod("Near", ANY).MethodHandle);
        Replace(p, "Peds"); Replace(c, "Cars"); lists = true; listNext = 0;
    }
    static void TrustLists() {      // three times each, a second apart and with somebody there
        if (!lists || listTrust >= 6 || !on || listNext != 0 && unchecked(Environment.TickCount - listNext) < 0) return; listNext = Environment.TickCount + 1000;
        if (SameList(pedList, "DOES_CHAR_EXIST", "GET_CHAR_MODEL", evPeds) && SameList(carList, "DOES_VEHICLE_EXIST", "GET_CAR_MODEL", evCars)) { listTrust += 2; if (listTrust >= 6) Log("lists of people and cars: read directly"); }
        else { listTrust = 0; if (++listBad > 5) { lists = false; Log("lists of people and cars came out different: the old way stays"); } }
    }

    public VIFast() {
        try { File.Delete(logPath); } catch { }
        started = Environment.TickCount; count = File.Exists("winter_test.flag");
        try { Install(); } catch (Exception e) { Log("not installed: " + e); }
        try { StartDisk(); } catch (Exception e) { Log("files: " + e.Message); }
        try { if (raise != null) InstallLists(); } catch (Exception e) { Log("lists: " + e.Message); }
        Interval = 0; Tick += OnTick;
    }

    // Questions and per-frame drawing go direct. Everything that creates, deletes or streams keeps the old path.
    static bool Safe(string n) {
        return n.StartsWith("GET_", StringComparison.Ordinal) || n.StartsWith("IS_", StringComparison.Ordinal) || n.StartsWith("HAS_", StringComparison.Ordinal)
            || n.StartsWith("DOES_", StringComparison.Ordinal) || n.StartsWith("HAVE_", StringComparison.Ordinal) || n.StartsWith("DRAW_", StringComparison.Ordinal)
            || n.StartsWith("SET_TEXT_", StringComparison.Ordinal) || wide && Array.IndexOf(MORE, n) >= 0;
    }
    // Small things that are told the game in every frame while a text, a camera of ours or the phone is on the screen; each cost two thread switches.
    static readonly string[] MORE = { "DISPLAY_TEXT", "DISPLAY_TEXT_WITH_LITERAL_STRING", "DISPLAY_TEXT_WITH_LITERAL_SUBSTRING", "DISPLAY_TEXT_WITH_TWO_LITERAL_STRINGS", "DISPLAY_TEXT_WITH_NUMBER", "DISPLAY_TEXT_WITH_FLOAT",
        "DISPLAY_HUD", "DISPLAY_RADAR", "ARE_WIDESCREEN_BORDERS_ACTIVE", "SET_CAM_POS", "SET_CAM_ROT", "SET_CAM_FOV", "SET_CAM_ACTIVE", "SET_CAM_PROPAGATE", "SET_CAM_ATTACH_OFFSET", "POINT_CAM_AT_COORD", "ACTIVATE_SCRIPTED_CAMS",
        "BEGIN_CAM_COMMANDS", "END_CAM_COMMANDS", "SET_GAME_CAM_HEADING", "SET_GAME_CAM_PITCH", "SET_CAR_TRACTION", "SET_CHAR_ANIM_SPEED", "SET_CHAR_ANIM_CURRENT_TIME", "SET_VEHICLE_STEER_BIAS", "HIDE_HELP_TEXT_THIS_FRAME", "SET_SPRITES_DRAW_BEFORE_FADE",
        "CAM_IS_SPHERE_VISIBLE", "ATTACH_OBJECT_TO_CAR", "SET_OBJECT_VISIBLE", "SET_CHAR_MOVE_ANIM_SPEED_MULTIPLIER" };
    static bool wide = true;
    // Texts handed to a native were never given back (one small block a text and frame). Two generations of 30 s: nothing of ours keeps a Parameter that long.
    static List<IntPtr> texts, oldTexts = new List<IntPtr>(); static int textsNext; static long textsFreed;
    static void Texts() {
        if (texts == null || Environment.TickCount - textsNext < 30000) return; textsNext = Environment.TickCount;
        foreach (IntPtr t in oldTexts) Marshal.FreeHGlobal(t); textsFreed += oldTexts.Count;
        oldTexts.Clear(); oldTexts.AddRange(texts); texts.Clear();
    }

    static IntPtr Find(string name) {
        IntPtr fn;
        if (known.TryGetValue(name, out fn)) return fn;
        fn = SLOW;
        if (Safe(name)) {
            fn = Address(name);
            if (fn == IntPtr.Zero) {                                        // a native this game does not have: answer 0 without asking again
                if (Environment.TickCount - started < 60000) return SLOW;
                fn = MISSING; Log("not in this game: " + name);
            }
        }
        known[name] = fn; return fn;
    }

    static readonly Dictionary<int, int> byThread = new Dictionary<int, int>(); static int traces;
    static string Threads() { string t = ""; foreach (var k in byThread) t += " " + k.Key + ":" + k.Value; return t; }
    static void Where() {      // diagnostics: which script calls while the window is shut
        int id = Thread.CurrentThread.ManagedThreadId, k; byThread.TryGetValue(id, out k); byThread[id] = k + 1;
        if (traces < 14 && (k == 0 || k == 3000)) {
            traces++; string t = ""; var st = new System.Diagnostics.StackTrace(false);
            for (int i = 2; i < st.FrameCount && i < 16; i++) { MethodBase m = st.GetFrame(i).GetMethod(); t += " < " + (m.DeclaringType == null ? "?" : m.DeclaringType.Name) + "." + m.Name; }
            Log("shut, thread " + id + t); IV6FastProbe();
        }
    }
    static int noOwner, noOpen, noThread, noOther, noRun;
    static bool Direct() {
        if (!on) return false;
        if (*open == 0) { noOpen++; if (count) { if (running() != Thread.CurrentThread) noOwner++; Where(); } return false; }
        Thread t = running();
        if (t == Thread.CurrentThread) return true;
        if (t == null) noThread++; else noOther++;
        return false;
    }

    static void Fault(string name, uint code) { if (faults.Add(name)) Log(name + " raised " + code.ToString("X8") + ": back to the old path"); known[name] = SLOW; }

    static bool Run(string name, Parameter[] args) {
        IntPtr fn = Find(name);
        if (fn == SLOW) return false;
        int* c = cxt; c[1] = 0; c[3] = 0; c[76] = 0; c[60] = 0; c[61] = 0; c[62] = 0;
        if (fn == MISSING) return true;
        for (int i = 0; i < args.Length; i++) push(args[i], (IntPtr)c);
        uint bad = IV6FastCall(fn, c);
        if (bad == 1) { noRun++; return false; }
        if (bad != 0) { Fault(name, bad); c[60] = 0; return true; }
        for (int i = 0; i < args.Length; i++) if (args[i] is Pointer) after(args[i], (IntPtr)c);
        return true;
    }

    static void Slow(string name) { nSlow++; if (count) { int k; slowNames.TryGetValue(name, out k); slowNames[name] = k + 1; } }

    // the bodies that replace ScriptHookDotNet's
    static void CallV(string name, Parameter[] args) {
        if (Direct() && Run(name, args)) { nFast++; return; }
        Slow(name); raise(evCall, new object[] { new Template(name, args) });
    }
    static object CallR(string name, Type type, Parameter[] args) {
        if (Direct() && Run(name, args)) { nFast++; return result(type); }
        Slow(name); return raise(evCall, new object[] { new Template(name, type, args) });
    }
    static void Invoke3(sbyte* name, int* c) {
        IntPtr fn;
        if (!knownRaw.TryGetValue((IntPtr)name, out fn)) {
            string s = new string(name); fn = Find(s);
            if (known.ContainsKey(s)) knownRaw[(IntPtr)name] = fn;
        }
        if (fn == MISSING) return;
        if (fn != SLOW && Direct()) {
            uint bad = IV6FastCall(fn, c);
            if (bad == 0) { nFast++; return; }
            if (bad != 1) { string s = new string(name); Fault(s, bad); knownRaw[(IntPtr)name] = SLOW; c[24] = 0; return; }
        }
        string n = new string(name); IntPtr f = Address(n); if (f == IntPtr.Zero) return;
        Slow(n);
        byte[] data = new byte[66]; Marshal.Copy((IntPtr)(c + 24), data, 0, 64);
        object r = raise(evInvoke, new object[] { (int)f, data, c[1] });
        c[24] = r is int ? (int)r : 0;
    }

    static T Emit<T>(Type ret, Type[] args, Action<ILGenerator> body) where T : class {
        var m = new DynamicMethod("VIFast" + typeof(T).Name, ret, args, typeof(Function).Module, true); body(m.GetILGenerator());
        return (T)(object)m.CreateDelegate(typeof(T));
    }

    static byte* Body(MethodBase m) {
        RuntimeHelpers.PrepareMethod(m.MethodHandle);
        byte* p = (byte*)m.MethodHandle.GetFunctionPointer();
        for (int i = 0; i < 4 && p[0] == 0xE9; i++) p += 5 + *(int*)(p + 1);      // stub -> compiled code
        return p;
    }
    static void Replace(MethodBase from, string with) {
        byte* a = Body(from), b = Body(typeof(VIFast).GetMethod(with, ANY)); uint old;
        if (a[0] == 0xE8 || a[0] == 0xCC) throw new Exception(from.Name + " is not compiled code");
        if (!VirtualProtect((IntPtr)a, (IntPtr)8, 0x40, out old)) throw new Exception("protect");
        *(int*)(a + 1) = (int)(b - a) - 5; a[0] = 0xE9;
        VirtualProtect((IntPtr)a, (IntPtr)8, old, out old);
    }
    static T Need<T>(T x, string what) where T : class { if (x == null) throw new Exception("ScriptHookDotNet has no " + what); return x; }

    static MethodInfo Plain(string name, Type ret, params Type[] args) {      // not the generic overload of the same name
        foreach (MethodInfo m in typeof(Function).GetMethods(ANY)) {
            if (m.Name != name || m.IsGenericMethod || m.ReturnType != ret) continue;
            var p = m.GetParameters(); bool ok = p.Length == args.Length;
            for (int i = 0; ok && i < p.Length; i++) ok = p[i].ParameterType == args[i];
            if (ok) return m;
        }
        return null;
    }

    static void Install() {
        Assembly a = typeof(Function).Assembly;
        Type hook = Need(a.GetType("GTA.NetHook"), "NetHook"), ev = Need(a.GetType("GTA.RemoteEvent"), "RemoteEvent");
        Type rem = Need(a.GetType("GTA.RemoteScriptDomain"), "RemoteScriptDomain"), net = Need(a.GetType("GTA.NetThread"), "NetThread");
        if ((bool)Need(hook.GetProperty("isPrimary", ANY), "isPrimary").GetValue(null, null)) throw new Exception("not the script domain");
        evCall = (int)Enum.Parse(ev, "NativeCall"); evInvoke = (int)Enum.Parse(ev, "NativeInvoke");
        MethodInfo callV = Need(Plain("Call", typeof(void), typeof(string), typeof(Parameter[])), "Call");
        MethodInfo callR = Need(Plain("Call", typeof(object), typeof(string), typeof(Type), typeof(Parameter[])), "Call(type)");
        MethodInfo inv = null;
        foreach (MethodInfo m in typeof(Function).Module.GetMethods(ANY)) {
            var p = m.GetParameters();
            if (m.Name.EndsWith("NativeContext3.Invoke") && m.ReturnType == typeof(void) && p.Length == 2 && p[0].ParameterType == typeof(sbyte*) && p[1].ParameterType.IsPointer) inv = m;
        }
        Need(inv, "NativeContext3.Invoke");
        MethodInfo mPush = Need(typeof(Parameter).GetMethod("Push", ANY), "Push"), mAfter = Need(typeof(Parameter).GetMethod("AfterExec", ANY), "AfterExec");
        MethodInfo mRes = Need(Plain("GetResult", typeof(object), typeof(Type)), "GetResult");
        MethodInfo mRaise = Need(hook.GetMethod("RaiseEventInLocalScriptDomain", ANY), "RaiseEvent"), mInst = Need(rem.GetMethod("get_Instance", ANY), "Instance");
        FieldInfo fCur = Need(rem.GetField("pCurrentThread", ANY), "pCurrentThread"), fThr = Need(net.GetField("tThread", ANY), "tThread"), fCxt = Need(typeof(Function).GetField("cxt", ANY), "cxt");
        ArgIL(mPush, out push); ArgIL(mAfter, out after);
        result = Emit<ResultFn>(typeof(object), new[] { typeof(Type) }, g => { g.Emit(OpCodes.Ldarg_0); g.Emit(OpCodes.Call, mRes); g.Emit(OpCodes.Ret); });
        raise = Emit<RaiseFn>(typeof(object), new[] { typeof(int), typeof(object[]) }, g => { g.Emit(OpCodes.Ldarg_0); g.Emit(OpCodes.Ldarg_1); g.Emit(OpCodes.Call, mRaise); g.Emit(OpCodes.Ret); });
        running = Emit<ThreadFn>(typeof(Thread), Type.EmptyTypes, g => {
            Label none = g.DefineLabel(), none1 = g.DefineLabel();
            g.Emit(OpCodes.Call, mInst); g.Emit(OpCodes.Dup); g.Emit(OpCodes.Brfalse, none);
            g.Emit(OpCodes.Ldfld, fCur); g.Emit(OpCodes.Dup); g.Emit(OpCodes.Brfalse, none);
            g.Emit(OpCodes.Ldfld, fThr); g.Emit(OpCodes.Ret);
            g.MarkLabel(none); g.Emit(OpCodes.Pop); g.Emit(OpCodes.Ldnull); g.Emit(OpCodes.Ret); });
        var getCxt = new DynamicMethod("VIFastCxt", typeof(IntPtr), Type.EmptyTypes, typeof(Function).Module, true);
        var il = getCxt.GetILGenerator(); il.Emit(OpCodes.Ldsfld, fCxt); il.Emit(OpCodes.Ret);
        cxt = (int*)((Func<IntPtr>)getCxt.CreateDelegate(typeof(Func<IntPtr>)))();
        texts = Need(typeof(Function).GetField("stringsToUnpin", ANY), "stringsToUnpin").GetValue(null) as List<IntPtr>; textsNext = Environment.TickCount;
        open = IV6FastOpen();
        if (cxt == null || open == null) throw new Exception("no context");
        foreach (string s in new[] { "Run", "Find", "Direct", "Slow", "Safe", "Fault" }) RuntimeHelpers.PrepareMethod(typeof(VIFast).GetMethod(s, ANY).MethodHandle);
        Replace(callV, "CallV"); Replace(callR, "CallR"); Replace(inv, "Invoke3");
        Log("installed, waiting for the self-test");
    }
    static void ArgIL(MethodInfo m, out ArgFn f) {
        f = Emit<ArgFn>(typeof(void), new[] { typeof(Parameter), typeof(IntPtr) }, g => { g.Emit(OpCodes.Ldarg_0); g.Emit(OpCodes.Ldarg_1); g.Emit(OpCodes.Callvirt, m); g.Emit(OpCodes.Ret); });
    }

    static string Ask() {
        Pointer ped = new Pointer(typeof(int)), x = new Pointer(typeof(float)), y = new Pointer(typeof(float)), z = new Pointer(typeof(float));
        int id = Function.Call<int>("GET_PLAYER_ID");
        Function.Call("GET_PLAYER_CHAR", id, ped);
        Function.Call("GET_CHAR_COORDINATES", (int)ped, x, y, z);
        float heading = 0; Pointer h = new Pointer(typeof(float)); Function.Call("GET_CHAR_HEADING", (int)ped, h); heading = (float)h;
        Pointer hour = new Pointer(typeof(int)), min = new Pointer(typeof(int)); Function.Call("GET_TIME_OF_DAY", hour, min);
        return id + " " + (int)ped + " " + ((float)x).ToString("0.00") + " " + ((float)y).ToString("0.00") + " " + ((float)z).ToString("0.00") + " " + heading.ToString("0.0")
            + " " + Function.Call<bool>("IS_PLAYER_PLAYING", id) + " " + (int)hour + " " + Function.Call<bool>("DOES_CHAR_EXIST", (int)ped) + " " + Function.Call<bool>("IS_CHAR_IN_ANY_CAR", (int)ped);
    }

    void OnTick(object s, EventArgs e) {
        frames++; Texts(); try { TrustLists(); } catch (Exception x) { lists = false; Log("lists of people and cars: " + x.Message + ", the old way stays"); }
        int[] ab = count ? AppDomain.CurrentDomain.GetData("IV6.ab") as int[] : null;      // tests: 1=1 the calls of MORE the old way again
        if (ab != null) oldAsk = ab[0] != 0;      // 0=1 files and lists of people the old way again
        if (ab != null && wide != (ab[1] == 0)) { wide = ab[1] == 0; known.Clear(); knownRaw.Clear(); }
        if (step == 0 && raise != null && frames > 5) {
            step = 1;
            try {
                bool same = true;
                for (int k = 0; k < 3 && same; k++) {
                    on = false; string a = Ask(); on = true; long before = nFast; string b = Ask(); on = false;
                    same = a == b && nFast - before >= 8; Log("self-test " + a + " | " + b + (same ? " same" : " DIFFERENT, " + (nFast - before) + " direct"));
                }
                on = same; Log(same ? "on" : "off: the old path stays");
            } catch (Exception x) { on = false; Log("off: " + x.Message); }
            var w = System.Diagnostics.Stopwatch.StartNew(); bool was = on;
            for (int i = 0; i < 200; i++) Function.Call<int>("GET_PLAYER_ID"); double d = w.Elapsed.TotalMilliseconds * 5;
            on = false; w.Restart(); for (int i = 0; i < 200; i++) Function.Call<int>("GET_PLAYER_ID"); double o = w.Elapsed.TotalMilliseconds * 5; on = was;
            Log("one call: " + d.ToString("0.00") + " us, the old way " + o.ToString("0.00") + " us");
            frames = 0; nFast = nSlow = 0; slowNames.Clear(); nextReport = Environment.TickCount + 15000;
        }
        if (count && step == 1 && Environment.TickCount > nextReport) {
            nextReport = Environment.TickCount + 15000;
            var top = new List<KeyValuePair<string, int>>(slowNames); top.Sort((a, b) => b.Value - a.Value);
            string t = ""; for (int i = 0; i < top.Count && i < 14; i++) t += " " + top[i].Key + " " + (top[i].Value / (double)frames).ToString("0.0");
            Log("per frame: " + (nFast / (double)frames).ToString("0") + " direct, " + textsFreed + " texts given back, " + (nSlow / (double)frames).ToString("0") + " the old way:" + t + " | closed " + noOpen + " (" + noOwner + " not current, threads" + Threads() + ") " + " no thread " + noThread + " other thread " + noOther + " refused " + noRun);
            byThread.Clear(); noOwner = noOpen = noThread = noOther = noRun = 0;
            frames = 0; nFast = nSlow = 0; slowNames.Clear();
        }
    }
}
