// iFruitRT.asi - the modern phone's screen resolution.
// GTA IV (1.2.0.59) creates the PHONE_SCREEN render target at 256x256: every phone screen is drawn into that and stretched
// over the phone's display, so the iFruit UI came out blurry. This changes the two size immediates of that one call to 2048
// (the game halves it: the target ends up 1024 x 1024). Only when the bytes are exactly the expected ones.
// DllMain does the least possible: no CRT, no threads, no other DLL - a memory check and a 10-byte patch, plus (1.2) one small
// ini read and at most three renames with kernel32 alone.
//
// (1.2, Nexus: "you can't disable the GTA VI phone for real: with it off GTA IV's own phone is bugged, you can't see what you're
// selecting") Enabled = 0 in scripts\iFruitOS.ini stopped the phone's SCRIPT only. Two things stayed: this patch (GTA IV's own
// phone screen drawn for a 256 px target, stretched into a 2048 px one) and the iFruit phone MODEL (update\ModernPhone\<episode>\
// ModernPhone.img, whose display is cut for the iFruit's page, not for GTA IV's menus). Now, at the game start - before the game
// opens any archive - Enabled = 0 leaves the render target alone and sets the model aside (ModernPhone.img -> ModernPhone.img.off),
// so GTA IV's phone is GTA IV's phone again; Enabled = 1 puts the model back. That is the switch's "from the next start".
#include <windows.h>

static void patch(void)
{
    BYTE *base = (BYTE *)GetModuleHandleW(NULL);
    BYTE *p = base + (0x5BF73B - 0x400000);              // push 0x100 (height) ; push 0x100 (width) ; push "PHONE_SCREEN"
    static const BYTE expect[] = { 0x68, 0x00, 0x01, 0x00, 0x00, 0x68, 0x00, 0x01, 0x00, 0x00, 0x68 };
    MEMORY_BASIC_INFORMATION mi;
    DWORD old; int i;
    if (!VirtualQuery(p, &mi, sizeof(mi)) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return;
    if ((BYTE *)mi.BaseAddress + mi.RegionSize < p + sizeof(expect)) return;
    for (i = 0; i < (int)sizeof(expect); i++) if (p[i] != expect[i]) return;
    if (!VirtualProtect(p, 10, PAGE_EXECUTE_READWRITE, &old)) return;
    // 2026-11-26 (GTA 6 bundle): the target the game makes is SQUARE, half the WIDTH immediate (VIMinimap's log: 2048 / 1024
    // gave 512 x 512, not 512 x 1024 - the 2026-11-16 "sharper" change halved the screen's vertical resolution). The 935 pt
    // tall page needs ~1.4 px a point on a 1440p screen: 4096 / 4096 -> a 2048 x 2048 target (2.2 px a point down the page).
    *(DWORD *)(p + 1) = 4096;                              // height
    *(DWORD *)(p + 6) = 4096;                              // width (the game halves it: 2048 x 2048)
    VirtualProtect(p, 10, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 10);
}

// the game folder (GTAIV.exe's), with a trailing backslash; 0 = not found
static int gameDir(WCHAR *out, int cap)
{
    int n = (int)GetModuleFileNameW(NULL, out, (DWORD)cap), i;
    if (n <= 0 || n >= cap) return 0;
    for (i = n - 1; i >= 0; i--) if (out[i] == L'\\' || out[i] == L'/') { out[i + 1] = 0; return i + 1; }
    return 0;
}

static void cat(WCHAR *d, const WCHAR *s) { while (*d) d++; while ((*d++ = *s++) != 0) {} }

// scripts\iFruitOS.ini "Enabled = 0" (or false): 0. Anything else, a missing file or line: 1 (the phone on, as it ships)
static int phoneEnabled(const WCHAR *dir)
{
    static WCHAR path[MAX_PATH + 64]; static char buf[4096]; DWORD got = 0; HANDLE h; int i = 0, n;      // static: no CRT, no __chkstk
    path[0] = 0; cat(path, dir); cat(path, L"scripts\\iFruitOS.ini");
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 1;
    if (!ReadFile(h, buf, sizeof(buf) - 1, &got, NULL)) got = 0;
    CloseHandle(h);
    n = (int)got; buf[n] = 0;
    while (i < n) {
        int s = i, e, k; char key[8]; int kl = 0;
        while (i < n && buf[i] != '\n') i++;
        e = i; i++;
        while (s < e && (buf[s] == ' ' || buf[s] == '\t' || buf[s] == '\r' || (BYTE)buf[s] == 0xEF || (BYTE)buf[s] == 0xBB || (BYTE)buf[s] == 0xBF)) s++;
        for (k = s; k < e && kl < 7 && buf[k] != '=' && buf[k] != ' ' && buf[k] != '\t' && buf[k] != ';'; k++) key[kl++] = (char)(buf[k] | 0x20);
        key[kl] = 0;
        if (kl != 7 || key[0] != 'e' || key[1] != 'n' || key[2] != 'a' || key[3] != 'b' || key[4] != 'l' || key[5] != 'e' || key[6] != 'd') continue;
        while (k < e && (buf[k] == ' ' || buf[k] == '\t')) k++;
        if (k >= e || buf[k] != '=') continue;
        k++; while (k < e && (buf[k] == ' ' || buf[k] == '\t')) k++;
        if (k < e && buf[k] == '0') return 0;
        if (k + 4 < e && (buf[k] | 0x20) == 'f' && (buf[k + 1] | 0x20) == 'a' && (buf[k + 2] | 0x20) == 'l' && (buf[k + 3] | 0x20) == 's' && (buf[k + 4] | 0x20) == 'e') return 0;
        return 1;
    }
    return 1;
}

// the iFruit phone model, per episode: aside (on = 0) or back (on = 1). A file in the wanted place already is left alone
static void phoneModel(const WCHAR *dir, int on)
{
    static const WCHAR *ep[3] = { L"IV", L"TLAD", L"TBoGT" };
    int i;
    for (i = 0; i < 3; i++) {
        static WCHAR img[MAX_PATH + 96], off[MAX_PATH + 96];
        img[0] = 0; cat(img, dir); cat(img, L"update\\ModernPhone\\"); cat(img, ep[i]); cat(img, L"\\ModernPhone.img");
        off[0] = 0; cat(off, img); cat(off, L".off");
        if (on) { if (GetFileAttributesW(img) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW(off) != INVALID_FILE_ATTRIBUTES) MoveFileW(off, img); }
        else if (GetFileAttributesW(img) != INVALID_FILE_ATTRIBUTES) {
            if (GetFileAttributesW(off) != INVALID_FILE_ATTRIBUTES) DeleteFileW(off);      // an older copy set aside before: the newer one goes there
            MoveFileW(img, off);
        }
    }
}

// (2026-12-11) the RTX add-on setting too: rtx_comp\addon_settings\ifruit_phone.toml (phone_mode = 2) draws the phone as a flat
// overlay in the iFruit's frame - with the GTA 6 phone off, GTA IV's own phone must be drawn the way gta4-rtx draws it without us.
// a_gta4-rtx.asi reads its add-on files in its own DllMain, before this one: what is done here counts from the next start (the
// phone script renames it the moment the switch changes, so a switch made in game is right at the very next start).
static void phoneToml(const WCHAR *dir, int on)
{
    static WCHAR t[MAX_PATH + 96], off[MAX_PATH + 96];
    t[0] = 0; cat(t, dir); cat(t, L"rtx_comp\\addon_settings\\ifruit_phone.toml");
    off[0] = 0; cat(off, t); cat(off, L".off");
    if (on) { if (GetFileAttributesW(t) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW(off) != INVALID_FILE_ATTRIBUTES) MoveFileW(off, t); }
    else if (GetFileAttributesW(t) != INVALID_FILE_ATTRIBUTES) {
        if (GetFileAttributesW(off) != INVALID_FILE_ATTRIBUTES) DeleteFileW(off);
        MoveFileW(t, off);
    }
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    (void)r;
    if (reason == DLL_PROCESS_ATTACH) {
        WCHAR dir[MAX_PATH + 8]; int on = 1;
        DisableThreadLibraryCalls(h);
        if (gameDir(dir, MAX_PATH)) { on = phoneEnabled(dir); phoneModel(dir, on); phoneToml(dir, on); }
        if (on) patch();
    }
    return TRUE;
}
