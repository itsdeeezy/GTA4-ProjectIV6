// VI Bank for GTA IV (ScriptHookDotNet): a Bank of Liberty account used at the game's own ATMs (model CJ_NEW_ATM).
// Stand at an ATM and press E (pad: A). Up / down (arrows, D-pad) choose, E / Enter / A confirm, Backspace / B back.
// The balance is safe when you die or get busted. (1.5) Every save has its own bank: scripts\VIBank_saves\<the save's content>.state, see "one bank
// per save" below. VIBank.ini SharedBank = 1 = one bank for all saves in scripts\VIBank.state, as before.
using System;
using System.IO;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using GTA;
using GTA.Native;

public class VIBank : Script
{
    // The screen's render id. GTA IV hands render ids out as its viewports are made (the screen's is the script viewport's,
    // [0x118D804] + 0x540 in 1.2.0.59), so it is not always 8: it can differ on other setups and change when a load rebuilds
    // the viewports (Nexus 2026-11: everything drawn by the scripts invisible, or gone after a save load / an episode switch).
    static int ridPtr = -1, ridLast = -1;
    static int ScreenRid()
    {
        try
        {
            if (ridPtr < 0)
            {
                ridPtr = 0;
                int b = System.Diagnostics.Process.GetCurrentProcess().MainModule.BaseAddress.ToInt32();
                if (System.Runtime.InteropServices.Marshal.ReadByte((IntPtr)(b + 0x78286E)) == 0xA1 && System.Runtime.InteropServices.Marshal.ReadInt32((IntPtr)(b + 0x78286F)) == b + 0xD8D804) ridPtr = b + 0xD8D804;
            }
            if (ridPtr == 0) return 8;
            int vp = System.Runtime.InteropServices.Marshal.ReadInt32((IntPtr)ridPtr); if (vp == 0) return ridLast >= 0 ? ridLast : 8;
            int id = System.Runtime.InteropServices.Marshal.ReadInt32((IntPtr)(vp + 0x540));
            if (id < 0 || id > 255) return ridLast >= 0 ? ridLast : 8;
            ridLast = id; return id;
        }
        catch { ridPtr = 0; return 8; }
    }
    int UseKey = 0x45;                 // E
    float AtmRange = 1.6f;
    long balance; string account = "";
    int WalletCap = 20000; float ShopRange = 28f; bool CardPayment = true, SharedBank; DateTime bankIniStamp; double bankIniAt;                       // VIBank.ini Cap (0 = off), ShopRange
    readonly System.Collections.Generic.List<string> history = new System.Collections.Generic.List<string>(); string lastVia = "ATM";
    bool menuSaid;
    bool card, nearShop, mission; long cardIn, cardWallet0, cardLeftSaved; double shopAwayAt = -1, lastShop, lastMission;
    // (1209 money) cardOnTicks: when the card went on (UTC, written with the card= line for the log); the loaded wallet's
    // key / cash and the "swept" / "cardsave" journals stop a reload of the same save paying the same money twice
    long cardOnTicks; double missionEndAt = -100, walletStartAt = -1; int loadCash = -1; string loadKey = "";
    readonly System.Collections.Generic.List<string> swept = new System.Collections.Generic.List<string>();
    readonly string dir, log; string stateFile; int stateChar = -1;
    static int CurChar() { try { object o = AppDomain.CurrentDomain.GetData("VI.Character"); if (o is int) { int c = (int)o; return c < 0 ? 0 : c > 7 ? 7 : c; } } catch { } return 0; }
    string StateFile(int c) { return Path.Combine(dir, "scripts\\" + (c == 0 ? "VIBank.state" : "VIBank_c" + c + ".state")); }
    void Rekey(int c)
    {   // the other man's account: save what this one did, then read his own
        if (card) { try { SettleCard("character change"); } catch { } }      // (1209) the card's money back to HIS bank first
        Save();
        stateChar = c; stateFile = StateFile(c);
        ResetReceipts(); balance = 0; account = ""; history.Clear(); swept.Clear(); cardSaves.Clear();
        Load();
        try { AppDomain d = AppDomain.CurrentDomain; d.SetData("VIBank.Account", account); d.SetData("VIBank.History", history.ToArray()); } catch { }
        Log("character " + c + ": bank " + stateFile + " ($" + balance + ")");
    }
    readonly Stopwatch sw = Stopwatch.StartNew();
    int atmHash; bool nearAtm; double lastScan;
    bool open; int page; int cursor; string note = ""; double noteUntil;
    static readonly long[] Amounts = { 100, 500, 1000, 5000, -1 };   // -1 = all
    bool[] prev = new bool[8];
    float aspect = 16f / 9f;

    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [StructLayout(LayoutKind.Sequential)] struct XPad { public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
    [StructLayout(LayoutKind.Sequential)] struct XState { public uint packet; public XPad pad; }
    [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetStateRaw(uint index, out XState st);
    // "slot 0" = the first connected controller in any XInput slot: only slot 0 was read, so a pad that Windows, Steam Input
    // or DS4Windows put in slot 2-4 did nothing. Empty slots are slow to ask: they are scanned every 2 s.
    static int padSlotAny = -1, padScanTick;
    static uint XInputGetState(uint index, out XState st)
    {
        if (index != 0) return XInputGetStateRaw(index, out st);
        if (padSlotAny >= 0) { if (XInputGetStateRaw((uint)padSlotAny, out st) == 0) return 0; padSlotAny = -1; }
        st = new XState();
        if (padScanTick != 0 && unchecked(Environment.TickCount - padScanTick) < 2000) return 1167;
        padScanTick = Environment.TickCount; if (padScanTick == 0) padScanTick = 1;
        for (uint i = 0; i < 4; i++) if (XInputGetStateRaw(i, out st) == 0) { padSlotAny = (int)i; return 0; }
        return 1167;      // ERROR_DEVICE_NOT_CONNECTED
    }
    readonly uint myPid = (uint)Process.GetCurrentProcess().Id; bool padBroken;

    public VIBank()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory;
        // (round 1207, bug 1187794) each character keeps his own bank: VI.Character comes from Character Switch; character 0
        // keeps the old file name so an existing install loses nothing, 1 and 2 get their own
        stateChar = CurChar();
        stateFile = StateFile(stateChar);
        log = Path.Combine(dir, "scripts\\VIBank.log");
        try { if (File.GetLastWriteTimeUtc(log) < Process.GetCurrentProcess().StartTime.ToUniversalTime() || new FileInfo(log).Length > 1000000) File.Delete(log); } catch { }      // (1.5) a load in the same game goes on in the same log
        ReadBankIni();      // (1209, B3) one reader for the start and the live reload (the old start copy skipped Cap too)
        OpenBank();
        Log("start: character " + stateChar + ", bank $" + balance + " (" + Path.GetFileName(stateFile) + "), wallet cap " + WalletCap + ", card " + CardPayment);
        // (1209 money) VIBank.Pay = (amount, payee, bankFirst): one payment from the wallet AND the account - what one side
        // can't cover comes from the other, refused only when both together are short. VIBank.Charge (BuckMe) is the same
        // with the account first.
        try { AppDomain d = AppDomain.CurrentDomain; d.SetData("VIBank.Family",new Func<int,long,long,long>(Family)); d.SetData("VIBank.Transfer", new Func<int, long, string>(ApiTransfer)); d.SetData("VIBank.Charge", new Func<long, string, bool>(ApiCharge)); d.SetData("VIBank.Pay", new Func<long, string, bool, bool>(ApiPay)); d.SetData("VIBank.Credit", new Func<long, string, bool>(ApiCredit)); d.SetData("VIBank.Account", account); d.SetData("VIBank.History", history.ToArray()); d.SetData("VIBank.Cap", WalletCap); } catch { }
        try { atmHash = new Model("CJ_NEW_ATM").Hash; } catch { }
        Interval = 0;
        Tick += OnTick;
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }

    // ---- (1.5) one bank per save ----
    // GTA IV keeps the wallet in the save; the bank now goes with it. Whenever the game has written a save, the bank as it was when the save began is
    // kept in scripts\VIBank_saves under the SHA-1 of the save file, and loading that save brings it back. So a copied save has the same bank as the one
    // it was copied from, and a save put in another one's place finds its own. One never seen before goes on with the last bank known for its place
    // when it is the same game further on (played longer; saved while the mod was out, for one), otherwise it starts empty. Quitting without saving keeps
    // nothing, as with the wallet. In between the bank is in VIBank_now.state (only for a script restart in the same session).
    // The first time, the bank of 1.4 is given to every save there is; VIBank.state itself stays as it was. The saves are only read.
    // Which save it is comes from VIMinimap.asi (MM_SaveBook). Without it, or with SharedBank = 1, there is one bank for all as before.
    [DllImport("VIMinimap.asi", CallingConvention = CallingConvention.Cdecl)] static extern int MM_SaveBook(int[] v, byte[] loaded, byte[] written);
    readonly int[] bv = new int[8]; readonly byte[] bLoaded = new byte[32], bWritten = new byte[32];
    bool noBook, book, own, bankWait, writing; int bookSess = -1, bookSaves = -1; long waitCard; string[] kept; bool testOut; double keepAt = -1; int keepTries;
    string BookDir { get { return Path.Combine(dir, "scripts\\VIBank_saves"); } }
    string NowFile { get { return Path.Combine(dir, "scripts\\VIBank_now.state"); } }
    string PendFile { get { return Path.Combine(BookDir, "being_saved.state"); } }
    bool ReadBook()
    {
        if (noBook) return false;
        try { if (MM_SaveBook(bv, bLoaded, bWritten) == 1) return true; } catch { }
        noBook = true; Log("the game's saves cannot be told apart here (VIMinimap.asi) - one bank for all saves"); return false;
    }
    static string Name(byte[] b) { int n = Array.IndexOf(b, (byte)0); return System.Text.Encoding.ASCII.GetString(b, 0, n < 0 ? b.Length : n); }
    static string Profiles() { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Rockstar Games\\GTA IV\\Profiles"); }
    static byte[] ReadSave(string p)
    {
        using (FileStream f = new FileStream(p, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
        { byte[] b = new byte[(int)f.Length]; int at = 0, r; while (at < b.Length && (r = f.Read(b, at, b.Length - at)) > 0) at += r; return b; }
    }
    static string Key(byte[] save) { using (var h = new System.Security.Cryptography.SHA1CryptoServiceProvider()) return BitConverter.ToString(h.ComputeHash(save)).Replace("-", "").ToLowerInvariant(); }
    string Kept(string key) { return Path.Combine(BookDir, key + ".state"); }
    static System.Collections.Generic.List<string> Saves(string name)
    {
        var l = new System.Collections.Generic.List<string>(); string root = Profiles();
        if (Directory.Exists(root)) foreach (string d in Directory.GetDirectories(root)) foreach (string f in Directory.GetFiles(d, name)) if (f.IndexOf('.', f.LastIndexOf('\\') + 1) < 0) l.Add(f);
        return l;
    }
    static string Newest(System.Collections.Generic.List<string> l) { string b = null; foreach (string f in l) if (b == null || File.GetLastWriteTimeUtc(f) > File.GetLastWriteTimeUtc(b)) b = f; return b; }
    // the file GTA IV has read: by its name; with several profiles the one with the very bytes the game read, else the newest
    string LoadedSave()
    {
        var l = Saves(Name(bLoaded)); if (l.Count < 2) return l.Count == 1 ? l[0] : null;
        ulong want = ((ulong)(uint)bv[6] << 32) | (uint)bv[5];
        foreach (string f in l) if (new FileInfo(f).Length == bv[4]) { ulong h = 14695981039346656037UL; foreach (byte c in ReadSave(f)) h = unchecked((h ^ c) * 1099511628211UL); if (h == want) return f; }
        return Newest(l);
    }
    static int EpisodeOf(byte[] save) { string t = System.Text.Encoding.Unicode.GetString(save, 16, 16); return t.StartsWith("TLAD - ") ? 1 : t.StartsWith("TBoGT - ") ? 2 : 0; }
    // milliseconds played, as GTA IV writes them into every save (0x13D, behind the year 2000 of its clock); -1 = not where it should be
    static long PlayedOf(byte[] s) { return s.Length > 0x141 && System.Text.Encoding.ASCII.GetString(s, 0x110, 5) == "BLOCK" && BitConverter.ToUInt32(s, 0x139) == 2000 ? (long)BitConverter.ToUInt32(s, 0x13D) : -1L; }
    // which save a bank belongs to: "save=profile/SGTA4nn|episode|ms played|file's date|when kept" (UTC ticks)
    static string Place(string f) { return Path.GetFileName(Path.GetDirectoryName(f)) + "/" + Path.GetFileName(f); }
    static string SaveLine(string f, byte[] s) { return "save=" + Place(f) + "|" + EpisodeOf(s) + "|" + PlayedOf(s) + "|" + File.GetLastWriteTimeUtc(f).Ticks + "|" + DateTime.UtcNow.Ticks; }
    static string[] With(string[] lines, string save) { var l = new System.Collections.Generic.List<string>(lines); l.RemoveAll(delegate (string x) { return x.StartsWith("save="); }); l.Add(save); return l.ToArray(); }
    static string Hours(long ms) { return (ms / 3600000.0).ToString("0.00", CultureInfo.InvariantCulture) + " h"; }
    // a save nobody has seen: the last bank kept for the same place and episode, if this is that game further on. Null = start empty. why = the rule, for the log
    string Continues(string f, byte[] s, out string why)
    {
        string best = null; string[] had = null; long newest = -1; string place = Place(f), ep = EpisodeOf(s).ToString();
        foreach (string p in Directory.GetFiles(BookDir, "*.state"))
        {
            if (p == PendFile || !Sound(p)) continue; string l = Array.Find(File.ReadAllLines(p), delegate (string x) { return x.StartsWith("save="); }); if (l == null) continue;
            string[] a = l.Substring(5).Split('|'); long at; if (a.Length < 5 || !string.Equals(a[0], place, StringComparison.OrdinalIgnoreCase) || a[1] != ep || !long.TryParse(a[4], out at) || at <= newest) continue;
            newest = at; best = p; had = a;
        }
        if (best == null) { why = "rule: nothing is known about " + place + ", it starts empty"; return null; }
        long was, date, now = PlayedOf(s); if (!long.TryParse(had[2], out was)) was = -1; if (!long.TryParse(had[3], out date)) date = 0;
        bool on; string how;
        if (was >= 0 && now >= 0) { on = now >= was; how = "played " + Hours(now) + ", the last one known there " + Hours(was); }
        else { on = File.GetLastWriteTimeUtc(f).Ticks >= date; how = "play time not readable, by the file's date"; }
        why = "rule: " + (on ? "goes on with the last bank of " + place : "not the game that was in " + place + " last, it starts empty") + " (" + how + ")"; return on ? best : null;
    }
    void PutFile(string to, string[] lines)
    {
        string tmp = to + ".tmp"; File.WriteAllLines(tmp, lines);
        if (File.Exists(to)) File.Replace(tmp, to, null); else File.Move(tmp, to);
    }
    static bool Sound(string f) { try { return File.Exists(f) && Array.Exists(File.ReadAllLines(f), delegate (string s) { return s.StartsWith("balance="); }); } catch { return false; } }
    void MoveOver()
    {   // once: the bank there was goes to every save there is
        Directory.CreateDirectory(BookDir); string done = Path.Combine(BookDir, "moved.txt"); if (File.Exists(done)) return;
        bool switcher = File.Exists(Path.Combine(dir, "scripts\\CharacterSwitch.net.dll")) || File.Exists(Path.Combine(dir, "scripts\\CharacterSwitch.cs")); int n = 0, bad = 0;
        foreach (string f in Saves("SGTA4*"))
            try
            {
                byte[] s = ReadSave(f); if (s.Length < 64) continue; int ep = EpisodeOf(s); string from = StateFile(switcher ? ep : 0);      // (without Character Switch all three used Niko's)
                if (!Sound(from)) from += ".bak"; if (!Sound(from)) continue;
                string to = Kept(Key(s)); if (!File.Exists(to)) { PutFile(to, With(File.ReadAllLines(from), SaveLine(f, s))); n++; }
            }
            catch (Exception ex) { bad++; Log("bank for " + Path.GetFileName(f) + ": " + ex.Message); }
        if (bad == 0) File.WriteAllText(done, DateTime.Now.ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture) + " the shared bank was given to " + n + " saves; VIBank.state is still the old one\r\n");
        Log("one bank per save: the shared bank was given to " + n + " saves" + (bad > 0 ? ", " + bad + " could not be read (again at the next start)" : ""));
    }
    void EndPending()
    {   // the game stopped between writing a save and our keeping its bank: the save written right after it is the one
        if (!File.Exists(PendFile)) return; DateTime t = File.GetLastWriteTimeUtc(PendFile);
        foreach (string f in Saves("SGTA4*"))
        {
            double s = (File.GetLastWriteTimeUtc(f) - t).TotalSeconds; if (s < -3 || s > 60) continue;
            byte[] sv = ReadSave(f); string to = Kept(Key(sv)); if (!File.Exists(to)) { PutFile(to, With(File.ReadAllLines(PendFile), SaveLine(f, sv))); Log("bank of " + Path.GetFileName(f) + " kept now, the game had stopped right after saving"); }
        }
        File.Delete(PendFile);
    }
    string SessionTag() { Process p = Process.GetCurrentProcess(); return p.Id + "|" + p.StartTime.ToUniversalTime().Ticks + "|" + bv[0]; }
    void OpenBank()
    {   // at the start and whenever another game has begun
        card = false; cardLeftSaved = 0; cardIn = 0; waitCard = 0; loadCash = -1; ResetReceipts(); seenWallet = false; balance = 0; account = ""; history.Clear(); swept.Clear(); cardSaves.Clear();
        book = own = bankWait = false;
        if (ReadBook())
        {
            bookSess = bv[0]; if (bookSaves < 0) bookSaves = bv[2];
            if (!SharedBank && bv[1] == 1) { bankWait = true; return; }      // the save is still being read
        }
        if (SharedBank || noBook) { stateFile = StateFile(stateChar); Load(); return; }
        try
        {
            MoveOver(); if (!writing) EndPending();
            string tag = SessionTag(), from = null, said, taken = null;
            if (File.Exists(NowFile) && Array.IndexOf(File.ReadAllLines(NowFile), "session=" + tag) >= 0) { from = NowFile; said = "same session"; }
            else if (bv[1] == 0) said = "a new game, the bank is empty";
            else
            {
                string f = LoadedSave();
                if (f == null) { Log("the file of the loaded save (" + Name(bLoaded) + ") was not found - one bank for all saves this time"); stateFile = StateFile(stateChar); Load(); return; }
                byte[] s = ReadSave(f); string key = Key(s), why = "rule: its own bank"; from = Kept(key);
                if (!Sound(from)) { from = Continues(f, s, out why); if (from != null) taken = SaveLine(f, s); }
                said = Path.GetFileName(f) + " " + key.Substring(0, 8) + ", " + why;
                if (taken != null)
                {   // this save's own from now on. Its wallet is a later one: the journals of the old one do not fit it, and what the card had put in that wallet has stayed there
                    var l = new System.Collections.Generic.List<string>(File.ReadAllLines(from)); bool his = l.Contains("own=1");
                    l.RemoveAll(delegate (string x) { return x.StartsWith("walletin=") || x.StartsWith("swept=") || x.StartsWith("cardsave=") || (his && x.StartsWith("card=")); });
                    if (!his)
                    {   // (the shared bank's card= is money that never got into a save)
                        long c = 0, m = 0; string cl = l.Find(delegate (string x) { return x.StartsWith("card="); }); if (cl != null) long.TryParse(cl.Substring(5).Split('|')[0], out c); l.RemoveAll(delegate (string x) { return x.StartsWith("card="); });
                        int i = l.FindIndex(delegate (string x) { return x.StartsWith("balance="); }); if (c > 0 && long.TryParse(l[i].Substring(8), out m)) l[i] = "balance=" + (m + c); l.Add("own=1");
                    }
                    from = Kept(key); PutFile(from, With(l.ToArray(), taken));
                }
            }
            book = true; stateFile = NowFile;
            if (from != null) Load(from); else { own = true; family = 0; NewAccount(); }
            Save(); Log("bank of this save: $" + balance + " (" + said + (own ? "" : ", from the shared bank") + ")");
        }
        catch (Exception ex)
        {   // rather one bank for all than an empty one by mistake
            Log("one bank per save: " + ex.Message + " - one bank for all saves this time"); book = own = false; stateFile = StateFile(stateChar);
            ResetReceipts(); seenWallet = false; balance = 0; account = ""; history.Clear(); swept.Clear(); cardSaves.Clear(); Load();
        }
    }
    bool BookTick(double now)
    {   // false = not now, a save is being read
        if (!ReadBook()) return true;
        if (testOut) { bookSaves = bv[2]; writing = false; if (bv[0] == bookSess) return true; testOut = false; }      // (test) as if the mod were not there
        if (bv[3] != 0 && !writing) { writing = true; keepTries = 0; kept = Lines(true); try { Directory.CreateDirectory(BookDir); PutFile(PendFile, kept); } catch (Exception ex) { Log("bank for the save: " + ex.Message); } }
        if (bv[3] == 0 && bv[2] != bookSaves && now >= keepAt)
        {
            if (kept == null) kept = Lines(true);
            try
            {
                string f = Newest(Saves(Name(bWritten))); if (f == null) throw new Exception("the save " + Name(bWritten) + " was not found");
                byte[] s = ReadSave(f); string key = Key(s); Directory.CreateDirectory(BookDir); PutFile(Kept(key), With(kept, SaveLine(f, s)));
                Log("saved: " + Path.GetFileName(f) + " " + key.Substring(0, 8) + " has $" + balance + " in the bank" + (cardLeftSaved > 0 ? " and $" + cardLeftSaved + " on the card" : ""));
                bookSaves = bv[2]; writing = false; kept = null; keepAt = -1; File.Delete(PendFile);
            }
            catch (Exception ex)
            {   // (a cloud program has it open) again for 20 s; being_saved.state stays for the next start
                if (keepTries++ == 0) Log("bank for the save: " + ex.Message); keepAt = now + 0.5; if (keepTries > 40) { bookSaves = bv[2]; writing = false; kept = null; keepAt = -1; Log("bank for the save: given up"); }
            }
        }
        else if (bv[3] == 0 && writing && bv[2] == bookSaves) { writing = false; kept = null; try { File.Delete(PendFile); } catch { } }      // GTA IV did not save
        if (bv[0] != bookSess || bankWait)
        {
            if (bv[1] == 1) return SharedBank && !book;      // (one bank for all switched on while a save had its own: that one ends with this load)
            if (SharedBank && !bankWait && !book) { bookSess = bv[0]; return true; }
            NewSession("another game");
        }
        return true;
    }

    void NewAccount() { Random r = new Random(); account = r.Next(1000, 9999) + "-" + r.Next(100000, 999999); }
    void Load() { Load(null); }
    void Load(string from)
    {
        try
        {
            // (1209, P3) the state is written through a .tmp and File.Replace (the old one kept as .bak): a crash in the middle
            // of a write left an empty file before, and an empty file read as $0 - "I lost all my money"
            string src = from ?? stateFile, bak = src + ".bak";
            // (only a file that is THERE but empty / broken: a deleted state is a fresh account, as before)
            bool there = File.Exists(src), good = false; try { good = there && Array.Exists(File.ReadAllLines(src), delegate (string s0) { return s0.StartsWith("balance="); }); } catch { }
            if (there && !good && File.Exists(bak)) { Log("state " + Path.GetFileName(src) + " empty or broken - read from its .bak"); src = bak; }
            string cardLine = null;
            if (File.Exists(src))
                foreach (string ln in File.ReadAllLines(src))
                {
                    if (ln.StartsWith("balance=")) long.TryParse(ln.Substring(8), out balance);
                    if(ln.StartsWith("family=")){long f;if(long.TryParse(ln.Substring(7),out f) && f>=0) family=f;}
                if(ln.StartsWith("walletin=") && receipts.Count<24)receipts.Add(ln.Substring(9));
                if (ln.StartsWith("account=")) account = ln.Substring(8);
                    if (ln.StartsWith("tx=") && history.Count < 30) history.Add(ln.Substring(3));
                    if (ln.StartsWith("swept=") && swept.Count < 24) swept.Add(ln.Substring(6));
                    if (ln.StartsWith("cardsave=") && cardSaves.Count < 12) cardSaves.Add(ln.Substring(9));
                    if (ln.StartsWith("card=")) cardLine = ln.Substring(5);
                    if (book && ln == "own=1") own = true;
                }
            // (after the balance line, whatever the order) then written straight away without it: never decided twice
            if (cardLine != null) { CardOnLoad(cardLine, src); if (account.Length > 0) Save(); }
        }
        catch { }
        if (account.Length == 0) { NewAccount(); Save(); }
    }
    // (1209, P3 / B17) a card= line = the game stopped (quit, crash, a load) while the card held bank money in the wallet.
    // 1.0 paid it back, and a save made while the card was on then held it twice; 1207 dropped it, and quitting or
    // reloading by a shop lost it. Now it always goes back to the bank (as the card going off does), and a save written
    // WHILE the card was on is remembered ("cardsave" lines, see CardSaveWatch): loading that save takes the card's part
    // out of the loaded wallet again, because the bank already holds it.
    void CardOnLoad(string v, string src)
    {
        string[] a = v.Split('|'); long c; if (!long.TryParse(a[0], out c) || c <= 0) return;
        balance += c; if (book && (own || src == NowFile)) waitCard = c;      // (1.5) that wallet still holds it: taken out once it is there (Wallet)
        Log("card: $" + c + " back to the bank - the game stopped with the card on (" + Path.GetFileName(src) + ")");
    }
    // the newest GTA IV save (Documents\Rockstar Games\GTA IV\Profiles\<id>\SGTA4nn - Character Switch's slots too), UTC
    static DateTime NewestSave()
    {
        DateTime n = DateTime.MinValue;
        try
        {
            string root = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Rockstar Games\\GTA IV\\Profiles");
            if (!Directory.Exists(root)) return n;
            foreach (string d in Directory.GetDirectories(root))
                foreach (string f in Directory.GetFiles(d, "SGTA4*")) { DateTime t = File.GetLastWriteTimeUtc(f); if (t > n) n = t; }
        }
        catch { }
        return n;
    }
    DateTime saveSeen = DateTime.MinValue; double saveCheckAt = -1;
    readonly System.Collections.Generic.List<string> cardSaves = new System.Collections.Generic.List<string>();
    void CardSaveWatch(Ped me, int cash, double now, bool start)
    {   // (1209, B17) the game saved while the card was on: that save's wallet holds the card's money - remember it by its key
        if (start) { saveSeen = NewestSave(); saveCheckAt = now; return; }
        if (book || now - saveCheckAt < 2.0) return; saveCheckAt = now;      // (1.5: the card is kept with the save)
        DateTime ns = NewestSave(); if (ns <= saveSeen) return; saveSeen = ns;
        long left = CardLeft(cash); if (left <= 0) return;
        string k = LoadKey(me, cash);
        cardSaves.Insert(0, k + "|" + left + "|" + DateTime.UtcNow.ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture)); while (cardSaves.Count > 12) cardSaves.RemoveAt(cardSaves.Count - 1);
        Save(); Log("card: the game saved with $" + left + " of the card's bank money in the wallet (" + k + ") - a load of that save gives it back to the bank's side");
    }
    long CardSaveStrip(string key)
    {
        foreach (string s in cardSaves) { string[] a = s.Split('|'); long amt; if (a.Length > 1 && KeyNear(a[0], key) && long.TryParse(a[1], out amt) && amt > 0) return amt; }
        return 0;
    }
    // The game saves cash separately from the per-character bank. Only remember
    // a manual deposit out of the original wallet, never new income or a withdrawal.
    readonly System.Collections.Generic.List<string> receipts=new System.Collections.Generic.List<string>();
    long originalCash, family=-1;
    bool seenWallet;
    string receiptKey="";
    void ResetReceipts() {
        originalCash=0;receiptKey="";family=-1;receipts.Clear();
        // Switching characters is not loading a save file. Do not replay receipts.
        seenWallet=loadCash>=0;
    }
    // (1.5, Nexus 1191439, 1189612) a receipt was found again only when he stood on the very same metre 2.5 s after the load and the newest save
    // had the same file time. One step, or a cloud that writes the files anew, and the banked cash was in the wallet once more. Now: within
    // 12 m, and the saves themselves are compared (name, size, first and last 4 KB) instead of their time. Receipts of 1.4 still count.
    static string SaveSet()
    {
        ulong h = 14695981039346656037UL; int n = 0;
        try
        {
            string root = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Rockstar Games\\GTA IV\\Profiles"); if (!Directory.Exists(root)) return "";
            System.Collections.Generic.List<string> l = new System.Collections.Generic.List<string>(); foreach (string d in Directory.GetDirectories(root)) l.AddRange(Directory.GetFiles(d, "SGTA4*"));
            l.Sort(StringComparer.OrdinalIgnoreCase); byte[] b = new byte[4096];
            foreach (string p in l)
            {
                foreach (char c in Path.GetFileName(p).ToUpperInvariant()) h = (h ^ c) * 1099511628211UL;
                using (FileStream fs = new FileStream(p, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                {
                    long len = fs.Length; h = (h ^ (ulong)len) * 1099511628211UL;
                    for (int part = 0; part < 2; part++) { if (part == 1) fs.Position = Math.Max(0, len - b.Length); int r = fs.Read(b, 0, b.Length); for (int i = 0; i < r; i++) h = (h ^ b[i]) * 1099511628211UL; }
                }
                n++;
            }
        }
        catch { return ""; }
        return n == 0 ? "" : "s" + h.ToString("x16");
    }
    bool FindReceipt(string set, string ticks)
    {   // the receipt written for this loaded game: its key becomes ours, so a further deposit adds to it
        foreach (string r in receipts)
        {
            int bar = r.LastIndexOf('|'), at = r.LastIndexOf('@'); if (at <= 0 || bar <= at) continue;
            string was = r.Substring(at + 1, bar - at - 1); if ((book || was == set || was == ticks) && KeyNear(r.Substring(0, at), loadKey)) { receiptKey = r.Substring(0, bar); return true; }
        }
        return false;
    }
    long AlreadyDeposited() {
        foreach(string r in receipts) {
            long amount;
            if(r.StartsWith(receiptKey+"|") && long.TryParse(r.Substring(receiptKey.Length+1),out amount) && amount>0 && amount<=int.MaxValue)return amount;
        }
        return 0;
    }
    void RememberDeposit(int before,long amount) {
        if(receiptKey=="" || originalCash<=0 || amount<=0)return;
        long left=Math.Max(0,before-amount);
        long used=originalCash-Math.Min(originalCash,left);
        if(used<=0)return;
        long total=AlreadyDeposited()+used;
        originalCash-=used;
        receipts.RemoveAll(delegate(string r){return r.StartsWith(receiptKey+"|");});
        receipts.Insert(0,receiptKey+"|"+total);
        if(receipts.Count>24)receipts.RemoveAt(24);
    }
    // Keep both sides in one account write. The old phone savings file is
    // imported on the first successful transfer, leaving the original intact.
    long Family(int action,long amount,long legacy) {
        long current=family>=0?family:Math.Max(0L,legacy);
        if(action==0)return current;
        if((action!=1 && action!=2) || amount<=0)return -1;
        if(card)SettleCard("family savings");
        bool deposit=action==1;
        if((deposit?balance:current)<amount)return -2;
        if((deposit?current:balance)>long.MaxValue-amount)return -3;
        long old=family, delta=deposit?amount:-amount;
        string[] previous=history.ToArray();
        family=current+delta;balance-=delta;
        AddTx(deposit?"To Family Savings":"From Family Savings",-delta);
        if(!Save()){
            family=old;balance+=delta;history.Clear();history.AddRange(previous);
            try{AppDomain.CurrentDomain.SetData("VIBank.History",previous);}catch{}
            return -4;
        }
        try{AppDomain.CurrentDomain.SetData("VIBank.Balance",balance);}catch{}
        return family;
    }

    // what is written: the bank as it is, or (forSave) the part that goes with a save - the journals below are only for one bank and many saves
    string[] Lines(bool forSave)
    {
            var l = new System.Collections.Generic.List<string>(); l.Add("balance=" + (balance - waitCard)); l.Add("account=" + account); if (waitCard > 0) l.Add("card=" + waitCard + "|0");
            if (book && !forSave) l.Add("session=" + SessionTag()); if (forSave || (book && own)) l.Add("own=1");
            // (1209) the card's money left in the wallet, and since when (see CardOnLoad) - gone again once the card is off
            if (card && cardLeftSaved > 0) l.Add("card=" + cardLeftSaved + "|" + cardOnTicks);
            if(family>=0)l.Add("family="+family);
            if (!forSave) {
            foreach(string r in receipts)l.Add("walletin="+r);
            foreach (string s in swept) l.Add("swept=" + s);
            foreach (string s in cardSaves) l.Add("cardsave=" + s); }
            foreach (string h in history) l.Add("tx=" + h);
            return l.ToArray();
    }
    bool Save()
    {
        try
        {
            string tmp = stateFile + ".tmp";
            File.WriteAllLines(tmp, Lines(false));
            if (File.Exists(stateFile)) { try { File.Replace(tmp, stateFile, stateFile + ".bak", true); } catch { File.Copy(tmp, stateFile, true); try { File.Delete(tmp); } catch { } } }
            else File.Move(tmp, stateFile);
            return true;
        }
        catch { return false; }
    }
    void AddTx(string kind, long amount)
    {
        string gt = ""; try { gt = Function.Call<int>("GET_HOURS_OF_DAY").ToString("00") + ":" + Function.Call<int>("GET_MINUTES_OF_DAY").ToString("00"); } catch { }
        history.Insert(0, DateTime.Now.ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture) + "|" + gt + "|" + kind + "|" + amount + "|" + balance);
        while (history.Count > 30) history.RemoveAt(history.Count - 1);
        try { AppDomain.CurrentDomain.SetData("VIBank.History", history.ToArray()); } catch { }
    }
    // for other scripts (the phone's bank app): 0 = bank -> wallet, 1 = wallet -> bank; -1 = all; returns the message shown
    void SettleCard(string why)
    {
        int cash = Player.Money; long left = CardLeft(cash);
        if (cardIn - left > 0) { long paid = cardIn - left; balance += left; AddTx("Card payment", -paid); balance -= left; }
        card = false; balance += left; cardLeftSaved = 0; cash = (int)Math.Max(0, cash - left); Player.Money = cash; Save();
        try { AppDomain d = AppDomain.CurrentDomain; d.SetData("VIBank.Balance", balance); d.SetData("VIBank.Card", 0L); d.SetData("VIBank.Wallet", (long)cash); } catch { }
        Log("card off (" + why + "): $" + left + " back to the bank, wallet " + cash + ", balance " + balance);
    }
    bool ApiCredit(long amount, string payer)
    {   // (patch_credit) money paid into the account (GTA 6's BuckMe: a car sale, a job) - the history says who paid
        try
        {
            if (amount <= 0) return true;
            if (card) SettleCard("app credit");
            balance += amount; AddTx(string.IsNullOrEmpty(payer) ? "Payment received" : payer, amount); Save();
            try { AppDomain.CurrentDomain.SetData("VIBank.Balance", balance); } catch { }
            Log("credit: $" + amount + " from " + payer + ", balance " + balance);
            return true;
        }
        catch (Exception ex) { Log("credit: " + ex.Message); return false; }
    }
    // an app payment from the account (GTA 6's BuckMe): the balance goes down, the history says who was paid. (1209, B3)
    // what the account can't cover comes out of the wallet - refused only when both together are short (it refused
    // whenever the balance alone was short, and the scripts then tried the capped wallet alone: a $43,000 registration
    // could never be paid with $20,000 cash + $30,000 in the bank)
    bool ApiCharge(long amount, string payee) { return PayCore(amount, payee, true); }
    // (1209, B3) a purchase in the world (Pay 'n' Spray, registering at a garage): the wallet first, the account the rest
    bool ApiPay(long amount, string payee, bool bankFirst) { return PayCore(amount, payee, bankFirst); }
    bool PayCore(long amount, string payee, bool bankFirst)
    {
        try
        {
            if (amount <= 0) return true;
            if (card) SettleCard(bankFirst ? "app payment" : "payment");
            long cash = Math.Max(0, (long)Player.Money);
            if (balance + cash < amount) { Log("pay: $" + amount + " to " + payee + " refused - wallet $" + cash + " + bank $" + balance + " is short"); return false; }
            long fromBank = bankFirst ? Math.Min(Math.Max(0, balance), amount) : Math.Max(0, amount - cash), fromCash = amount - fromBank;
            if (fromCash > 0) { cash -= fromCash; Player.Money = (int)cash; }
            if (fromBank > 0) { balance -= fromBank; AddTx(string.IsNullOrEmpty(payee) ? (bankFirst ? "App payment" : "Payment") : payee, -fromBank); }
            Save();
            try { AppDomain d = AppDomain.CurrentDomain; d.SetData("VIBank.Balance", balance); d.SetData("VIBank.Wallet", cash); } catch { }
            Log("pay: $" + amount + " to " + payee + " - $" + fromCash + " cash, $" + fromBank + " from the bank" + (bankFirst ? " (account first)" : " (wallet first)") + ", balance " + balance);
            return true;
        }
        catch (Exception ex) { Log("pay: " + ex.Message); return false; }
    }
    string ApiTransfer(int kind, long amount)
    {
        try
        {
            if (card) SettleCard("phone");
            note = ""; lastVia = "Phone"; Transfer(kind == 0, amount); lastVia = "ATM";
            return note;
        }
        catch (Exception ex) { lastVia = "ATM"; Log("api: " + ex.Message); return "The bank is not available"; }
    }
    void ReadBankIni()
    {
        try
        {
            string ini = Path.Combine(dir, @"scripts\VIBank.ini"); if (!File.Exists(ini)) return;
            foreach (string ln in File.ReadAllLines(ini))
            {
                // (1209, B3 "I turned this one off but I still can't have more than 20k") the comment is cut BEFORE the split:
                // the Cap line's comment says "(0 = no cap)", so ln.Split('=') made 3 parts and the line was skipped - the cap
                // stayed 20000 whatever VIOptions / the phone wrote. The first '=' splits now.
                string s = ln.Split(';')[0]; int eq = s.IndexOf('='); if (eq <= 0) continue;
                string k = s.Substring(0, eq).Trim(), v = s.Substring(eq + 1).Trim();
                int iv; float fv;
                if (k == "Cap" && int.TryParse(v, NumberStyles.Integer, CultureInfo.InvariantCulture, out iv)) WalletCap = Math.Max(0, iv);
                if (k == "ShopRange" && float.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out fv)) ShopRange = fv;
                if (k == "CardPayment") CardPayment = v == "1" || v.ToLowerInvariant() == "true";
                if (k == "SharedBank") SharedBank = v == "1" || v.ToLowerInvariant() == "true";      // (1.5) changed while playing: from the next load on
            }
        }
        catch { }
    }
    bool CapOn() { if (WalletCap <= 0) return false; try { return AppDomain.CurrentDomain.GetData("VI.Shops") is float[]; } catch { return false; } }
    long CardLeft(int cash)
    {
        long spent = cardWallet0 + cardIn - cash;                        // bought with the wallet first, then the card
        long left = spent > cardWallet0 ? cardIn - (spent - cardWallet0) : cardIn;
        return Math.Max(0, Math.Min(cardIn, left));
    }
    // (1209, B17) the loaded game, as a key: episode, character, wallet, where he stands (a save always loads him at the same
    // spot with the same cash) - "ep:char:cash:x:y"
    string LoadKey(Ped me, int cash)
    {
        int ep = 0; try { ep = Function.Call<int>("GET_CURRENT_EPISODE"); } catch { }
        Vector3 p = Vector3.Zero; try { p = me.Position; } catch { }
        return ep + ":" + stateChar + ":" + cash + ":" + (int)Math.Round(p.X) + ":" + (int)Math.Round(p.Y);
    }
    bool SweptBefore(string key)
    {   // the same save loaded before: its over-cap cash is already banked
        foreach (string s in swept) if (KeyNear(s.Split('|')[0], key)) return true;
        return false;
    }
    static bool KeyNear(string k1, string k2)
    {   // the same game state: same episode, character and cash, standing within 12 m
        string[] a = k1.Split(':'), b = k2.Split(':'); if (a.Length < 5 || b.Length < 5) return false;
        if (b[0] != a[0] || b[1] != a[1] || b[2] != a[2]) return false;
        int ax, ay, bx, by; if (!int.TryParse(a[3], out ax) || !int.TryParse(a[4], out ay) || !int.TryParse(b[3], out bx) || !int.TryParse(b[4], out by)) return false;
        return Math.Abs(ax - bx) <= 12 && Math.Abs(ay - by) <= 12;
    }
    long loadExcess = -1;      // (1209, B17) the loaded wallet's cash over the cap that this session has not banked yet (-1 = not known)
    void Wallet(Ped me, double now)
    {
        int cash; try { cash = Player.Money; } catch { return; }
        float[] shops = null; try { shops = AppDomain.CurrentDomain.GetData("VI.Shops") as float[]; } catch { }
        bool capOn = WalletCap > 0 && shops != null, alive = me.isAlive;
        if (now - lastMission > 1.0) { lastMission = now; bool was = mission; try { mission = Function.Call<bool>("GET_MISSION_FLAG"); } catch { } if (was && !mission) missionEndAt = now; }
        // (1209) no card while arrested (IV / VI HUD take the wallet) or while Character Switch's picker is up (it saves the
        // game), and none for 20 s after a mission (IV autosaves then): a save must never hold the card's bank money
        bool arrested = false; try { arrested = Function.Call<bool>("IS_PLAYER_BEING_ARRESTED", Player); } catch { }
        bool switching = false; try { object pk = AppDomain.CurrentDomain.GetData("CS.Picker"); switching = pk is bool && (bool)pk; } catch { }
        // (1209, B17 "20k bank -> 40k bank + 20k wallet on every reload") the bank lives outside the save, the wallet in it:
        // a save holding $40,000 swept $20,000 into the bank on EVERY load of it. The loaded wallet is remembered (LoadKey)
        // and its over-cap part is banked once per save - the next load of the same save only caps the wallet.
        // (the first 2.5 s after a load the wallet is only watched - the game may still be putting his saved cash in place)
        if (walletStartAt < 0) walletStartAt = now;
        bool settling = now - walletStartAt < 2.5;
        if (loadCash < 0 && !settling)
        {
            loadCash = cash; loadKey = LoadKey(me, cash); Log("session: wallet $" + cash + " at the start (" + loadKey + ")" + (SweptBefore(loadKey) ? " - a save loaded before" : ""));
            long strip = Math.Min(cash, waitCard > 0 ? waitCard : own ? 0 : CardSaveStrip(loadKey)); waitCard = 0;
            if (strip > 0)
            {   // (1209, B17) this save was written while the card had put bank money in the wallet - the bank holds it again
                cash = (int)(cash - strip); Player.Money = cash; loadCash = cash;
                Log("session: this save was made with the card on - its $" + strip + " of bank money is in the bank, not the wallet: wallet $" + cash);
            }
        }
        if(!card && loadCash>=0 && !seenWallet && own) { seenWallet=true; originalCash=0; }      // (1.5) wallet and bank are from the same moment
        if(!card && loadCash>=0 && !seenWallet) {
            seenWallet=true;
            long t=NewestSave().Ticks; string set=SaveSet();
            if(t>0 && set.Length>0 && loadKey.Length>0 && !loadKey.EndsWith(":0:0")) {
                if(!FindReceipt(set,t.ToString(CultureInfo.InvariantCulture)))receiptKey=loadKey+"@"+set;
                long paid=AlreadyDeposited();
                originalCash=capOn ? Math.Min(cash,WalletCap) : cash;
                if(paid>0 && paid<=originalCash){
                    // Preserve the original over-cap portion for the existing sweep.
                    if(capOn && cash>WalletCap && SweptBefore(loadKey)){cash=WalletCap;loadExcess=0;}
                    cash-=(int)paid;Player.Money=cash;originalCash-=paid;
                    Log("session: $"+paid+" already deposited from this wallet");
                }
            }
        }
        if (!card && WalletCap > 0 && loadCash >= 0)
        {
            if (loadExcess < 0) loadExcess = Math.Max(0, (long)loadCash - WalletCap);
            loadExcess = Math.Min(loadExcess, Math.Max(0, (long)cash - WalletCap));      // (spent from the wallet: less of it is left)
        }
        try { AppDomain.CurrentDomain.SetData("VIBank.Cap", capOn ? WalletCap : 0); } catch { }      // (1209, B3: live - the phone said "holds up to $20,000" after the cap went off)
        if (now - lastShop > 0.4)
        {
            lastShop = now; nearShop = false;
            if (shops != null && alive && !mission)
            {
                Vector3 p = me.Position; float r2 = ShopRange * ShopRange;
                for (int i = 0; i + 3 < shops.Length; i += 4) { float dx = shops[i] - p.X, dy = shops[i + 1] - p.Y; if (dx * dx + dy * dy < r2 && Math.Abs(shops[i + 2] - p.Z) < 12f) { nearShop = true; break; } }
            }
        }
        if (card)
        {
            long left = CardLeft(cash);
            if (left != cardLeftSaved) { cardLeftSaved = left; Save(); }
            try { CardSaveWatch(me, cash, now, false); } catch { }
            bool leave = !alive || mission || !capOn || nearAtm || !CardPayment || arrested || switching;
            if (nearShop) shopAwayAt = -1; else if (shopAwayAt < 0) shopAwayAt = now; else if (now - shopAwayAt > 2.0) leave = true;
            if (leave)
            {
                if (cardIn - left > 0) { long paid = cardIn - left; card = false; balance += left; AddTx("Card payment", -paid); balance -= left; }
                card = false; balance += left; cardLeftSaved = 0; cash = (int)Math.Max(0, cash - left); Player.Money = cash; Save();
                Log("card off" + (arrested ? " (arrested)" : switching ? " (character switch)" : "") + ": $" + left + " back to the bank, wallet " + cash + ", balance " + balance);
            }
        }
        // (1209) the wallet's over-cap cash goes to the bank BEFORE a card can start (a card first left the loaded excess in
        // the wallet until it went off again)
        if (!card && capOn && alive && cash > WalletCap && !settling && loadCash >= 0)
        {
            long over = cash - WalletCap, fromLoad = Math.Min(over, Math.Max(0, loadExcess)), credit = over;
            if (fromLoad > 0)
            {   // (1209, B17) the part that came with the loaded save: banked once per save
                if (SweptBefore(loadKey)) { credit = over - fromLoad; Log("wallet full: this save's $" + fromLoad + " over the cap was banked the last time it was loaded (" + loadKey + ") - not paid in again"); }
                else { swept.Insert(0, loadKey + "|" + fromLoad + "|" + DateTime.UtcNow.ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture)); while (swept.Count > 24) swept.RemoveAt(swept.Count - 1); }
                loadExcess -= fromLoad;
            }
            balance += credit; cash = WalletCap; Player.Money = cash; if (credit > 0) AddTx("Wallet full", credit); Save(); Log("wallet full: $" + credit + " to the bank" + (credit != over ? " ($" + over + " over the cap)" : "") + ", balance " + balance);
        }
        if (!card && capOn && CardPayment && nearShop && alive && balance > 0 && !nearAtm && !open && !mission && !arrested && !switching && now - missionEndAt > 20 && !settling && loadCash >= 0)
        {
            long inn = Math.Min(balance, 999999999L - cash);              // GTA IV caps cash at $999,999,999: never past it (m21 lost $1,000)
            if (inn > 0) { card = true; cardIn = inn; cardWallet0 = cash; balance -= inn; cardLeftSaved = inn; cardOnTicks = DateTime.UtcNow.Ticks; cash = (int)(cash + inn); Player.Money = cash; shopAwayAt = -1; try { CardSaveWatch(me, cash, now, true); } catch { } Save(); Log("card on: $" + inn + " from the bank, wallet " + cardWallet0); }
        }
        long cardLeft = card ? CardLeft(cash) : 0, shown = cash - cardLeft;
        originalCash=Math.Max(0L,Math.Min(originalCash,shown));
        try { AppDomain d = AppDomain.CurrentDomain; d.SetData("VIBank.Balance", balance + cardLeft); d.SetData("VIBank.Card", cardLeft); d.SetData("VIBank.Wallet", shown); d.SetData("VIBank.InShop", nearShop && !mission); d.SetData("VIBank.Alive", Environment.TickCount); } catch { }
    }

    bool Fg() { try { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid == myPid; } catch { return false; } }

    // edge-detected buttons: 0 use/confirm, 1 back, 2 up, 3 down
    bool[] Pressed()
    {
        bool[] now = new bool[4];
        if (Fg())
        {
            now[0] = (GetAsyncKeyState(UseKey) & 0x8000) != 0 || (GetAsyncKeyState(0x0D) & 0x8000) != 0;
            now[1] = (GetAsyncKeyState(0x08) & 0x8000) != 0;
            now[2] = (GetAsyncKeyState(0x26) & 0x8000) != 0;
            now[3] = (GetAsyncKeyState(0x28) & 0x8000) != 0;
        }
        if (!padBroken)
        {
            try
            {
                XState st;
                if (XInputGetState(0, out st) == 0)
                {
                    ushort b = st.pad.buttons;
                    now[0] |= (b & 0x1000) != 0; now[1] |= (b & 0x2000) != 0; now[2] |= (b & 0x0001) != 0; now[3] |= (b & 0x0002) != 0;
                }
            }
            catch { padBroken = true; }
        }
        bool[] edge = new bool[4];
        for (int i = 0; i < 4; i++) { edge[i] = now[i] && !prev[i]; prev[i] = now[i]; }
        return edge;
    }

    readonly System.Diagnostics.Stopwatch costSw = new System.Diagnostics.Stopwatch(), costClock = System.Diagnostics.Stopwatch.StartNew(); double costSum, costMax, costLogAt; int costN;
    void CostEnd()
    {
        costSw.Stop(); double ms = costSw.Elapsed.TotalMilliseconds; costSum += ms; if (ms > costMax) costMax = ms; costN++;
        if (costClock.Elapsed.TotalSeconds > costLogAt) { costLogAt = costClock.Elapsed.TotalSeconds + 10; if (costN > 0 && Disk.Tests) Log("cost: avg " + (costSum / costN).ToString("0.000", CultureInfo.InvariantCulture) + " ms, max " + costMax.ToString("0.00", CultureInfo.InvariantCulture) + " ms over " + costN + " frames"); costSum = costMax = 0; costN = 0; }
    }
    // Every script has a thread of its own: handing it the turn and asking the same questions cost the game's thread 0.05 to 0.17 ms in every frame, also with
    // nothing to do. With nothing near it looks 21 times a second instead; the moment there is something it is back to every frame.
    int quietAt = 0;
    void Pace(bool busy) { int t = Environment.TickCount; if (busy) quietAt = t; int w = unchecked((uint)(t - quietAt)) < 1500u ? 0 : 47; if (Interval != w) Interval = w; }
    void OnTick(object sender, EventArgs e)
    {
        costSw.Reset(); costSw.Start();
        try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); }
        CostEnd(); Pace(open || nearAtm);
    }

    int lastGt = -1;
    void NewSession(string why)
    {   // (1.5) a save loaded from the pause menu can leave this script running: what the wallet holds now came with that save, the account is the one on disk
        OpenBank();
        try { AppDomain d = AppDomain.CurrentDomain; d.SetData("VIBank.Account", account); d.SetData("VIBank.History", history.ToArray()); d.SetData("VIBank.Balance", balance); } catch { }
        seenWallet = false; walletStartAt = -1; loadCash = -1; loadKey = ""; loadExcess = -1; missionEndAt = -100; open = false;
        Log("new session (" + why + ") - balance from the file $" + balance);
    }
    void Frame()
    {
        Ped me = Player.Character; if (me == null || !me.Exists()) return;
        int cc = CurChar(); if (cc != stateChar && (book || bankWait)) stateChar = cc;      // (1.5) the bank came with the save, not with the man
        if (cc != stateChar) { try { Rekey(cc); } catch (Exception ex) { Log("rekey: " + ex.Message); } }      // (1207, bug 1187794)
        double now = sw.Elapsed.TotalSeconds;
        if (!BookTick(now)) return;
        int gt = 0; try { gt = Game.GameTime; } catch { } if (!book && lastGt > 0 && gt < lastGt - 1000) NewSession("a save was loaded"); lastGt = gt;
        bool[] k = Pressed();
        TestHook(me, k);
        if (open != menuSaid) { menuSaid = open; try { AppDomain.CurrentDomain.SetData("VI.Menu", open); } catch { } }     // VI HUD keeps its own HUD while the ATM is open
        if (now > bankIniAt)                                                  // VIBank.ini changed: read it again
        {
            bankIniAt = now + 2.0;
            try { string ip = Path.Combine(dir, @"scripts\VIBank.ini"); DateTime st2 = Disk.Same(ip, bankIniStamp) ? bankIniStamp : File.Exists(ip) ? File.GetLastWriteTimeUtc(ip) : DateTime.MinValue; if (bankIniStamp != DateTime.MinValue && st2 != bankIniStamp) { ReadBankIni(); Log("ini reloaded: shared bank " + SharedBank + " (from the next load), cap " + WalletCap + ", card " + CardPayment); } bankIniStamp = st2; } catch { }
        }
        if (!open) Wallet(me, now);
        if (!open && now - lastScan > 0.25)
        {
            lastScan = now; nearAtm = false;
            if (atmHash != 0 && !me.isInVehicle() && me.isAlive)
            {
                Vector3 p = me.Position;
                try { nearAtm = Function.Call<bool>("DOES_OBJECT_OF_TYPE_EXIST_AT_COORDS", p.X, p.Y, p.Z, AtmRange, atmHash); } catch { }
                // the GTA 6 bundle's VI ATMs: the game's own 47 ATMs (gb_cashmachine02, wall units the map places) + its own,
                // published as "VI.Atms" (x, y, z, heading, kind)
                if (!nearAtm)
                {
                    float[] at = null; try { at = AppDomain.CurrentDomain.GetData("VI.Atms") as float[]; } catch { }
                    if (at != null)
                        for (int ak = 0; ak + 4 < at.Length; ak += 5)
                        {
                            float dx = at[ak] - p.X, dy = at[ak + 1] - p.Y, dz = at[ak + 2] - p.Z;
                            if (dx * dx + dy * dy < (AtmRange + 0.2f) * (AtmRange + 0.2f) && Math.Abs(dz) < 1.6f) { nearAtm = true; break; }
                        }
                }
            }
        }
        if (!open)
        {
            if (nearAtm)
            {
                Help("Press ~INPUT_PICKUP~ to use the Bank of Liberty ATM", "Press E to use the Bank of Liberty ATM");
                if (k[0]) { open = true; page = 0; cursor = 0; Log("open, balance " + balance); }
            }
            return;
        }
        // in the menu: the player stands still
        try { Function.Call("SET_PLAYER_CONTROL", Player, false); } catch { }
        if (!nearAtm || !me.isAlive || me.isInVehicle()) { Close(); return; }
        string[] items = page == 0 ? new string[] { "Withdraw", "Deposit", "Exit" } : new string[] { "$100", "$500", "$1,000", "$5,000", page == 1 ? "All of it" : "All my cash", "Back" };
        if (k[2]) cursor = (cursor + items.Length - 1) % items.Length;
        if (k[3]) cursor = (cursor + 1) % items.Length;
        if (k[1]) { if (page == 0) Close(); else { page = 0; cursor = 0; } }
        else if (k[0])
        {
            if (page == 0) { if (cursor == 2) Close(); else { page = cursor + 1; cursor = 0; } }
            else if (cursor == items.Length - 1) { page = 0; cursor = 0; }
            else Transfer(page == 1, Amounts[cursor]);
        }
        if (open) Draw(items, now);
    }

    // test hook (only when <game>\vibank_test.txt exists): "atm" = place an ATM by the player, "money N", "use" = press E once,
    // "pick N" = move to item N and confirm, "back", (1209) "pay N", "charge N", "dump"
    DateTime testStamp;
    int testLook;
    void TestHook(Ped me, bool[] k)
    {
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(dir, "vibank_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            foreach (string raw in File.ReadAllLines(p))
            {
                string[] a = raw.Trim().Split(' '); if (a.Length == 0 || a[0].Length == 0) continue;
                if (a[0] == "atm") { GTA.Object o = World.CreateObject(new Model("CJ_NEW_ATM"), me.Position + me.Direction * 1.0f - new Vector3(0f, 0f, 1f)); if (o != null) o.Heading = me.Heading + 180f; lastScan = -1; }
                if (a[0] == "money") Player.Money = int.Parse(a[1]);
                if (a[0] == "balance") { balance = long.Parse(a[1]); Save(); }     // tests only (the launcher keeps his VIBank.state)
                if (a[0] == "use") k[0] = true;
                if (a[0] == "deposit") Transfer(false, long.Parse(a[1]));
                if (a[0] == "pick") { cursor = int.Parse(a[1]); k[0] = true; }
                if (a[0] == "back") k[1] = true;
                if (a[0] == "give") Player.Money = Player.Money + int.Parse(a[1]);
                if (a[0] == "spend") Player.Money = Math.Max(0, Player.Money - int.Parse(a[1]));
                // (1209) "pay N" = a purchase, wallet first; "charge N" = BuckMe, account first; "dump" = the bank's state
                if (a[0] == "pay") Log("test pay $" + a[1] + ": " + (ApiPay(long.Parse(a[1]), "Test purchase", false) ? "paid" : "refused") + " - wallet " + Player.Money + ", balance " + balance);
                if (a[0] == "charge") Log("test charge $" + a[1] + ": " + (ApiCharge(long.Parse(a[1]), "Test app") ? "paid" : "refused") + " - wallet " + Player.Money + ", balance " + balance);
                // (1210, B17 test) "reload" = what loading a save does to this script (ScriptHook starts it again): the memory gone,
                // the state file read again, the loaded wallet watched 2.5 s and keyed - "reload N": N = the save's wallet
                if (a[0] == "cardpay") CardPayment = a.Length > 1 && a[1] == "1";      // (1210 test) the card off: a test by a shop stays a wallet test
                if (a[0] == "reload") { if (a.Length > 1) Player.Money = int.Parse(a[1]); NewSession("test"); }
                if (a[0] == "nobook") testOut = true;      // (1.5 test) saves are made without the bank noticing until the next load
                if (a[0] == "shared") { string ti = Path.Combine(dir, @"scripts\VIBank.ini"); File.WriteAllText(ti, System.Text.RegularExpressions.Regex.Replace(File.ReadAllText(ti), @"(?m)^SharedBank\s*=\s*\d", "SharedBank = " + a[1])); }
                if (a[0] == "autosave") Function.Call("DO_AUTO_SAVE");      // (1.5 test) GTA IV's own autosave
                if (a[0] == "dump") Log("dump: " + (book ? "own bank" + (own ? "" : " (from the shared one)") : "shared bank") + ", session " + bv[0] + " state " + bv[1] + " " + Name(bLoaded) + ", saves " + bv[2] + ", wallet " + Player.Money + ", balance " + balance + ", cap " + WalletCap + " (on " + CapOn() + "), card " + card + " ($" + cardLeftSaved + "), load " + loadKey + " excess " + loadExcess + ", swept " + swept.Count);
                Log("test: " + raw.Trim());
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }

    void Transfer(bool withdraw, long amount)
    {
        int cash = Player.Money;
        if (withdraw)
        {
            if (balance <= 0) { Note("There is no money in your account"); return; }
            long a = amount < 0 ? balance : amount;
            if (a > balance) { Note("There is not enough money in your account"); return; }
            if (CapOn()) { long room = WalletCap - (long)cash; if (room <= 0) { Note("Your wallet is full"); return; } if (a > room) a = room; }
            if (a > 999999999L - cash) a = Math.Max(0, 999999999L - cash);
            if (a <= 0) { Note("Your wallet is full"); return; }
            balance -= a; Player.Money = (int)(cash + a); Note("Withdrew $" + a.ToString("N0", CultureInfo.InvariantCulture)); AddTx(lastVia == "Phone" ? "Transfer to wallet" : "ATM withdrawal", -a);
        }
        else
        {
            if (cash <= 0) { Note("You have no cash to deposit"); return; }
            long a = amount < 0 ? cash : amount;
            if (a > cash) { Note("You do not have that much cash"); return; }
            if(!seenWallet){Note("Wait for the account to load");return;}
            if(balance>long.MaxValue-a){Note("Account limit reached");return;}
            balance += a; Player.Money = (int)(cash - a); RememberDeposit(cash,a); Note("Deposited $" + a.ToString("N0", CultureInfo.InvariantCulture)); AddTx(lastVia == "Phone" ? "Transfer from wallet" : "ATM deposit", a);
        }
        Save(); Log(note + ", balance " + balance);
        try { Function.Call("PLAY_SOUND_FRONTEND", -1, "FRONTEND_MENU_SELECT"); } catch { }
    }
    void Note(string s) { note = s; noteUntil = sw.Elapsed.TotalSeconds + 2.5; }
    void Close() { open = false; try { Function.Call("SET_PLAYER_CONTROL", Player, true); } catch { } Log("close, balance " + balance); }

    // own prompt (the game's help box needs a text key): a small dark box top left, under where the game's help shows
    void Help(string withButton, string plain)
    {
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        Rect(0.06f, 0.30f, 0.20f, 0.04f, 12, 14, 18, 215);
        Rect(0.066f, 0.307f, 0.016f, 0.026f, 238, 238, 240, 240);
        Txt("E", 0.0695f, 0.308f, 0.30f, 12, 12, 14, 255, false);
        Txt("Use the Bank of Liberty ATM", 0.088f, 0.308f, 0.30f, 238, 238, 240, 255, false);
    }

    void Txt(string s, float x, float y, float sc, int r, int g, int b, int a, bool right)
    {
        Function.Call("SET_TEXT_FONT", 0); Function.Call("SET_TEXT_SCALE", sc, sc); Function.Call("SET_TEXT_COLOUR", r, g, b, a);
        Function.Call("SET_TEXT_CENTRE", false); Function.Call("SET_TEXT_RIGHT_JUSTIFY", right); Function.Call("SET_TEXT_DROPSHADOW", false, 0, 0, 0, 0);
        Function.Call("SET_TEXT_WRAP", 0.0f, right ? x : 1.0f);
        Function.Call("DISPLAY_TEXT_WITH_LITERAL_STRING", right ? 0.0f : x, y, "STRING", s);
    }
    void Rect(float x, float y, float w, float h, int r, int g, int b, int a) { Function.Call("DRAW_RECT", x + w / 2f, y + h / 2f, w, h, r, g, b, a); }

    void Draw(string[] items, double now)
    {
        try { System.Drawing.Size res = Game.Resolution; if (res.Height > 0) aspect = (float)res.Width / res.Height; } catch { }
        Function.Call("SET_TEXT_RENDER_ID", ScreenRid());
        float x = 0.06f, y = 0.30f, w = 0.30f;
        Rect(x, y, w, 0.075f, 18, 52, 104, 235);                                  // Bank of Liberty blue header
        Txt("BANK OF LIBERTY", x + 0.015f, y + 0.012f, 0.42f, 255, 255, 255, 255, false);
        Txt("Account " + account, x + 0.015f, y + 0.045f, 0.26f, 190, 210, 240, 255, false);
        float yy = y + 0.075f;
        Rect(x, yy, w, 0.085f, 12, 14, 18, 225);
        Txt("Balance", x + 0.015f, yy + 0.012f, 0.30f, 170, 176, 186, 255, false);
        Txt("$" + balance.ToString("N0", CultureInfo.InvariantCulture), x + w - 0.015f, yy + 0.008f, 0.40f, 139, 224, 154, 255, true);
        Txt("Cash", x + 0.015f, yy + 0.048f, 0.30f, 170, 176, 186, 255, false);
        Txt("$" + Player.Money.ToString("N0", CultureInfo.InvariantCulture), x + w - 0.015f, yy + 0.046f, 0.34f, 238, 238, 240, 255, true);
        yy += 0.085f;
        string title = page == 0 ? "What would you like to do?" : (page == 1 ? "Withdraw how much?" : "Deposit how much?");
        Rect(x, yy, w, 0.04f, 12, 14, 18, 225);
        Txt(title, x + 0.015f, yy + 0.008f, 0.30f, 238, 238, 240, 255, false);
        yy += 0.04f;
        for (int i = 0; i < items.Length; i++)
        {
            bool on = i == cursor;
            Rect(x, yy, w, 0.038f, on ? 230 : 12, on ? 230 : 14, on ? 232 : 18, on ? 240 : 215);
            Txt(items[i], x + 0.015f, yy + 0.007f, 0.32f, on ? 12 : 238, on ? 12 : 238, on ? 14 : 240, 255, false);
            yy += 0.038f;
        }
        if (now < noteUntil) { Rect(x, yy + 0.008f, w, 0.036f, 18, 52, 104, 230); Txt(note, x + 0.015f, yy + 0.014f, 0.30f, 255, 255, 255, 255, false); }
    }
}
