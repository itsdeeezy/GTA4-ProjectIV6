// ---- DLSS Frame Generation off while the switch's effects are on screen (FrameGenOff=1). With DLFG (his user.conf:
// rtx.dlfg.enable = True) every other frame is interpolated from two real ones: across our hard cuts (picker -> white,
// the hold -> the new session, the dive -> play) it makes ghost blends and lets the raw world (the HUD-less scene)
// through for a frame or two (x53/x54: the raw view flashing into the hold ~0.45 s after every restart, a world/white
// blend at the rise). Through the Remix bridge API (the same SetConfigVariable gta4-rtx uses), from the Present hook
// (render thread, where the bridge expects the calls); back on once the effects are over, only if it was on.
#include <bridge_remix_api.h>
static remixapi_Interface g_remix; static bool g_remixTried, g_remixOk, g_fgOpt = true; static int g_fgUser = -1, g_fgState = -1;
static int ConfBool(const char* file, const char* key) {      // last "key = value" in the file: 1 / 0 / -1 none
    char p[MAX_PATH]; _snprintf(p, MAX_PATH, "%s%s", g_dir, file); FILE* f = fopen(p, "rb"); if (!f) return -1;
    char line[512]; int r = -1; size_t kl = strlen(key);
    while (fgets(line, sizeof line, f)) {
        char* s = line; while (*s == ' ' || *s == '\t') s++;
        if (_strnicmp(s, key, kl)) continue; s += kl; while (*s == ' ' || *s == '\t') s++; if (*s != '=') continue; s++; while (*s == ' ' || *s == '\t') s++;
        r = (!_strnicmp(s, "true", 4) || *s == '1') ? 1 : 0;
    }
    fclose(f); return r;
}
static int g_fgType = -1;
static int ConfInt(const char* file, const char* key) {      // last "key = <int>" in the file, -1 none
    char p[MAX_PATH]; _snprintf(p, MAX_PATH, "%s%s", g_dir, file); FILE* f = fopen(p, "rb"); if (!f) return -1;
    char line[512]; int r = -1; size_t kl = strlen(key);
    while (fgets(line, sizeof line, f)) {
        char* s = line; while (*s == ' ' || *s == '	') s++;
        if (_strnicmp(s, key, kl)) continue; s += kl; while (*s == ' ' || *s == '	') s++; if (*s != '=') continue; s++;
        r = atoi(s);
    }
    fclose(f); return r;
}
static DWORD g_fxOffSince;
static void FgApply(bool effectsOn) {      // (render thread) called every Present
    if (!g_fgOpt) return;
    if (effectsOn) g_fxOffSince = 0; else if (!g_fxOffSince) g_fxOffSince = GetTickCount();
    int want = effectsOn || GetTickCount() - g_fxOffSince < 700 ? 0 : 1;      // (back on only once the effects have been over for a moment)
    if (want == g_fgState) return;
    if (want == 0) {      // going off: only if he runs it (user.conf wins over rtx.conf)
        int u = ConfBool("user.conf", "rtx.dlfg.enable"); if (u < 0) u = ConfBool("rtx.conf", "rtx.dlfg.enable");
        int ty = ConfInt("user.conf", "rtx.frameGenerationType"); if (ty < 0) ty = ConfInt("rtx.conf", "rtx.frameGenerationType");
        g_fgUser = u; g_fgType = ty; if (u != 1 && ty <= 0) { g_fgState = 0; return; }
    } else if (g_fgUser != 1 && g_fgType <= 0) { g_fgState = 1; return; }
    if (!g_remixTried) { g_remixTried = true; remixapi_ErrorCode s = remixapi::bridge_initRemixApi(&g_remix); g_remixOk = s == REMIXAPI_ERROR_CODE_SUCCESS && g_remix.SetConfigVariable; Log("remix api %s (%d)", g_remixOk ? "ok" : "not available", (int)s); }
    if (!g_remixOk) { g_fgState = want; return; }
    // his fork runs FSR frame generation (rtx.frameGenerationType = 1, "FSR FG: DxvkFSRFrameGen created"): rtx.dlfg.enable
    // alone never stopped it (x63) - its first generated frame after the restart came from the stale old sky view
    remixapi_ErrorCode s = REMIXAPI_ERROR_CODE_SUCCESS, s2 = REMIXAPI_ERROR_CODE_SUCCESS;
    if (g_fgType > 0) { char v[16]; _snprintf(v, 16, "%d", want ? g_fgType : 0); s2 = g_remix.SetConfigVariable("rtx.frameGenerationType", v); }
    if (g_fgUser == 1) s = g_remix.SetConfigVariable("rtx.dlfg.enable", want ? "True" : "False");
    g_fgState = want; Log("frame generation %s for the switch (dlfg %d, type %d -> %d)", want ? "back on" : "off", (int)s, g_fgType, (int)s2);
}

// ray tracing off from the switch's load until 0.6 s after the restart (under the still): the new session's first frames
// could show Remix's stale path-traced picture of the old sky view (x59: one frame, other zoom, grey holes - his "kick")
static volatile LONG g_rtOffReq, g_rtOn = -1; static DWORD g_rtOnAt; static int g_rtUser = -1;
static DWORD g_rtOffAt;
extern "C" void RtOffForLoad() { g_rtOffReq = 1; g_rtOnAt = 0; g_rtOffAt = GetTickCount(); }
extern "C" void RtOnSoon(DWORD ms) { if (g_rtOffReq) g_rtOnAt = GetTickCount() + ms; }
static void RtApply() {      // (render thread, every Present)
    if (!g_fgOpt) return;
    if (g_rtOffReq && !g_rtOnAt && GetTickCount() - g_rtOffAt > 40000) { g_rtOnAt = GetTickCount(); Log("ray tracing: no restart end seen in 40 s - back on"); }
    int want = (g_rtOffReq && !(g_rtOnAt && GetTickCount() >= g_rtOnAt)) ? 0 : 1;
    if (g_rtOffReq && g_rtOnAt && GetTickCount() >= g_rtOnAt) g_rtOffReq = 0;
    if (want == g_rtOn || (g_rtOn == -1 && want == 1)) return;
    if (want == 0) { int u = ConfBool("user.conf", "rtx.enableRaytracing"); if (u < 0) u = ConfBool("rtx.conf", "rtx.enableRaytracing"); g_rtUser = u; if (u != 1) { g_rtOn = 0; return; } }
    else if (g_rtUser != 1) { g_rtOn = 1; return; }
    if (!g_remixTried) { g_remixTried = true; remixapi_ErrorCode s = remixapi::bridge_initRemixApi(&g_remix); g_remixOk = s == REMIXAPI_ERROR_CODE_SUCCESS && g_remix.SetConfigVariable; Log("remix api %s (%d)", g_remixOk ? "ok" : "not available", (int)s); }
    if (!g_remixOk) { g_rtOn = want; return; }
    remixapi_ErrorCode s = g_remix.SetConfigVariable("rtx.enableRaytracing", want ? "True" : "False");
    g_rtOn = want; Log("ray tracing %s for the load (%d)", want ? "back on" : "off", (int)s);
}
