// GunplayMirror.asi for the Gunplay mod (GTA IV 1.2.0.59, single player).
// While the Gunplay script says the aim camera is over Niko's LEFT shoulder, the picture of him is mirrored left-right
// (gun in the left hand, stance mirrored) and the gun in his hand is mirrored with him. Only what is DRAWN changes:
// the skinning matrices copied for the draw commands. The game's own skeleton, animation, aiming and the gun object
// stay as they are. Without the script's calls (GM_Set, every frame) the plugin does nothing; deleting this file
// removes it (the script then keeps the camera-only shoulder swap).
//
// How (the address is for 1.2.0.59 and is checked by its bytes before it is hooked):
//   0x8DFE10  the callback that fills the skinning matrices (grmMatrixSet) of a ped or a skinned object from its
//             skeleton when its draw command is made: args {set, skeleton, flags}; model index = flags >> 16 for peds,
//             0 for objects (the gun in his hand is one: it is drawn from its own little skeleton).
//             set: +0x00 bone count, +0x10 origin (xyz), +0x20 matrices, 48 bytes each = 3 rows of [r r r t], world
//             axes, translation relative to the origin.
//             skeleton: +0x04 data (bones 0xE0 bytes each, name pointer first), +0x08 parent matrix, +0x10 bone
//             count, +0x14 world matrices (64 bytes each).
//   ped +0x20 matrix pointer (rows right / forward / up / position), +0x2E model index, +0x2C4 the weapon object
//             (its matrix pointer at +0x20 too).
// Mirror: plane through the ped (under his head, followed slowly), normal = his right axis. A vertex v of the model
// goes to  S_world * K[partner] * S_model * v : left bones take the mirrored right ones and the reverse, so the mesh is
// not turned inside out (S_model = his own left-right, x; for the gun its own left-right, y, flipped about the gun
// model's centre line rather than y = 0 - see GunCentre - or his mirrored hands miss the mirrored gun by centimetres).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include "MinHook.h"

static uintptr_t g_base; static FILE* g_log; static int g_lines;
static volatile LONG g_on; static DWORD g_beat, g_ped, g_lastTick; static int g_flags, g_fault, g_mirrored, g_gun;
static const BYTE* g_pairData; static int g_pairN, g_head = -1; static unsigned char g_pair[256];
static float g_cs, g_tmp[256 * 12];
static int g_rh = -1, g_lh = -1; static DWORD g_geoAt; static float g_gunCy;      // (flag 8: log the gun's matrices and his hands, for the offline maths)

static void Log(const char* fmt, ...)
{
    if (g_lines > 2000) return;
    if (!g_log) { char p[MAX_PATH]; GetModuleFileNameA(NULL, p, MAX_PATH); strcpy(strrchr(p, '\\') + 1, "GunplayMirror.log"); g_log = fopen(p, "w"); if (!g_log) return; }
    va_list ap; va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap); fputc('\n', g_log); fflush(g_log); g_lines++;
}
static bool Active() { return g_on && g_ped && GetTickCount() - g_beat < 250; }

#include "../Sites.h"      // every change of ours in the game's code: look first, step back, say so
struct FillArgs { BYTE* set; DWORD* skel; unsigned flags; };
typedef void(__cdecl* Fill_t)(FillArgs*);
typedef int(__cdecl* PropCount_t)(void*, void*, void*, void*);
typedef int(__cdecl* PropFill_t)(float*, void*, void*, void*);
static Fill_t Fill_og; static PropCount_t PropCount_og; static PropFill_t PropFill_og;
static DWORD* g_playerSkel; static int g_propCount, g_props, g_propLogs;
static DWORD g_phPed, g_phBeat; static int g_phFlags, g_phPosed, g_phObj, g_phLogs; static float g_phP[8];
static bool PhoneActive(); static void PosePhone(FillArgs* a); static void PosePhoneObject(FillArgs* a);
static DWORD g_thPed, g_thBeat; static bool ThumbActive(); static void PoseThumb(FillArgs* a);

// left / right partners by bone name: Char_L_x <-> Char_R_x, L_x <-> R_x, l_x <-> r_x; the rest mirror onto themselves
static void BuildPairs(const BYTE* data, int n)
{
    const BYTE* bones = *(const BYTE**)data; g_head = -1; int pairs = 0;
    for (int i = 0; i < n; i++) g_pair[i] = (unsigned char)i;
    for (int i = 0; i < n; i++)
    {
        const char* nm = *(const char**)(bones + i * 0xE0); char b[64]; strncpy(b, nm, 63); b[63] = 0;
        if (!strcmp(b, "Char_Head")) g_head = i;
        { size_t L = strlen(b); if (L >= 6 && !strcmp(b + L - 6, "R_Hand")) g_rh = i; if (L >= 6 && !strcmp(b + L - 6, "L_Hand")) g_lh = i; }
        char* p;
        if ((p = strstr(b, "_L_")) != NULL) p[1] = 'R'; else if ((p = strstr(b, "_R_")) != NULL) p[1] = 'L';
        else if (b[1] == '_' && b[0] == 'L') b[0] = 'R'; else if (b[1] == '_' && b[0] == 'R') b[0] = 'L';
        else if (b[1] == '_' && b[0] == 'l') b[0] = 'r'; else if (b[1] == '_' && b[0] == 'r') b[0] = 'l';
        else continue;
        for (int j = 0; j < n; j++) if (!strcmp(b, *(const char**)(bones + j * 0xE0))) { g_pair[i] = (unsigned char)j; pairs++; break; }
    }
    g_pairData = data; g_pairN = n;
    if (g_flags & 1) Log("pairs: %d bones, %d paired, head %d", n, pairs, g_head);
}
static void MirrorSet(FillArgs* a, bool gun)
{
    DWORD* skel = a->skel; int n = (int)skel[4]; if (n < 1 || n > 255) return;
    const float* pm = *(const float**)(g_ped + 0x20); if (!pm) return;
    float l = sqrtf(pm[0] * pm[0] + pm[1] * pm[1] + pm[2] * pm[2]); if (l < 0.5f) return;
    float r[3] = { pm[0] / l, pm[1] / l, pm[2] / l };
    if (!gun)
    {
        const BYTE* data = (const BYTE*)skel[1]; if (!data || n < 2) return;
        if (data != g_pairData || n != g_pairN) BuildPairs(data, n);
        const float* glob = (const float*)skel[5];
        if (g_head >= 0 && glob)      // where his head is, sideways from the ped's origin: the plane follows it slowly
        {
            const float* h = glob + g_head * 16 + 12;
            float c = (h[0] - pm[12]) * r[0] + (h[1] - pm[13]) * r[1] + (h[2] - pm[14]) * r[2];
            DWORD now = GetTickCount(); DWORD dt = now - g_lastTick;
            if (dt > 300) g_cs = c; else g_cs += (c - g_cs) * (1.f - expf(-(float)dt / 350.f));
            g_lastTick = now;
        }
    }
    float C[3] = { pm[12] + r[0] * g_cs, pm[13] + r[1] * g_cs, pm[14] + r[2] * g_cs };
    float* O = (float*)(a->set + 0x10); float* K = (float*)(a->set + 0x20);
    static bool bindLogged;
    if (!gun && (g_flags & 8) && !bindLogged && skel[5])
    {
        // his bind pose: each bone's origin in the model space the skinning maps from (B = K^-1 W)
        bindLogged = true;
        const BYTE* bones = *(const BYTE**)skel[1]; const float* W = (const float*)skel[5];
        for (int i = 0; i < n; i++)
        {
            const float* k = K + 12 * i; const float* w = W + 16 * i;
            float d[3] = { w[12] - k[3] - O[0], w[13] - k[7] - O[1], w[14] - k[11] - O[2] };
            // K's 3x3 is a rotation: inverse = transpose (columns of K = model axes in the world)
            float x = k[0] * d[0] + k[4] * d[1] + k[8] * d[2], y = k[1] * d[0] + k[5] * d[1] + k[9] * d[2], z = k[2] * d[0] + k[6] * d[1] + k[10] * d[2];
            Log("bind %d %s pair %d %.4f %.4f %.4f", i, *(const char**)(bones + i * 0xE0), g_pair[i], x, y, z);
        }
    }
    if (gun && (g_flags & 8) && GetTickCount() - g_geoAt > 1500)
    {
        g_geoAt = GetTickCount();
        const BYTE* data = (const BYTE*)skel[1]; const BYTE* bones = data ? *(const BYTE**)data : NULL; const float* W = (const float*)skel[5];
        const float* P = (const float*)skel[2];
        Log("geo gun n %d O %.4f %.4f %.4f C %.4f %.4f %.4f r %.4f %.4f %.4f", n, O[0], O[1], O[2], C[0], C[1], C[2], r[0], r[1], r[2]);
        if (P) Log("geo P %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f", P[0], P[1], P[2], P[3], P[4], P[5], P[6], P[7], P[8], P[9], P[10], P[11], P[12], P[13], P[14], P[15]);
        for (int i = 0; i < n && i < 8; i++)
        {
            const float* k = K + 12 * i;
            Log("geo K %d %s %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f", i, bones ? *(const char**)(bones + i * 0xE0) : "?", k[0], k[1], k[2], k[3], k[4], k[5], k[6], k[7], k[8], k[9], k[10], k[11]);
            if (W) { const float* w = W + 16 * i; Log("geo W %d %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f", i, w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7], w[8], w[9], w[10], w[11], w[12], w[13], w[14], w[15]); }
        }
        if (g_playerSkel && g_playerSkel[5])
        {
            const float* G = (const float*)g_playerSkel[5];
            for (int h = 0; h < 2; h++) { int b = h ? g_lh : g_rh; if (b < 0) continue; const float* w = G + 16 * b; Log("geo hand %c %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f", h ? 'L' : 'R', w[0], w[1], w[2], w[4], w[5], w[6], w[8], w[9], w[10], w[12], w[13], w[14]); }
        }
    }
    float d = 2.f * ((C[0] - O[0]) * r[0] + (C[1] - O[1]) * r[1] + (C[2] - O[2]) * r[2]);
    int flip = gun ? 1 : 0;
    // the gun model's own flip is about ITS centre line (y = g_gunCy in model space, from the model's bounds), not about
    // y = 0: flipping about y = 0 shifts a model whose centre line is off its origin by twice that, off his hands
    float shift = (gun && !(g_flags & 16)) ? 2.f * (g_gunCy + 0.001f * (signed char)((g_flags >> 8) & 0xFF)) : 0.f;      // (flags bits 8-15: a test offset in mm)
    for (int i = 0; i < n; i++)
    {
        const float* s = K + 12 * (gun ? i : g_pair[i]); float* o = g_tmp + 12 * i;
        for (int c = 0; c < 4; c++)
        {
            float v[3] = { s[c], s[4 + c], s[8 + c] };
            if (c == flip) { v[0] = -v[0]; v[1] = -v[1]; v[2] = -v[2]; }
            if (c == 3 && shift != 0.f) { v[0] += shift * s[1]; v[1] += shift * s[5]; v[2] += shift * s[9]; }
            float dot = 2.f * (v[0] * r[0] + v[1] * r[1] + v[2] * r[2]);
            for (int k = 0; k < 3; k++) { v[k] -= dot * r[k]; if (c == 3) v[k] += d * r[k]; }
            o[c] = v[0]; o[4 + c] = v[1]; o[8 + c] = v[2];
        }
    }
    memcpy(K, g_tmp, n * 48);
    if (gun) g_gun++; else g_mirrored++;
}
// The centre line of the gun in his hand, sideways in its model space: (min y + max y) / 2 of the model's bounds, as
// GET_MODEL_DIMENSIONS reads them (0xB96490: model info +0x20 min, +0x30 max; model infos at 0x1295CD8 by the
// entity's model index +0x2E).
static WORD g_gunMi = 0xFFFF;
static void GunCentre(const BYTE* w)
{
    WORD mi = *(const WORD*)(w + 0x2E); if (mi == g_gunMi) return;
    g_gunMi = mi; g_gunCy = -0.010f;
    const BYTE* const* infos = (const BYTE* const*)(g_base + 0x1295CD8 - 0x400000);
    const BYTE* info = (mi < 0x8000 && !IsBadReadPtr(infos + mi, 4)) ? infos[mi] : NULL;
    if (!info || IsBadReadPtr(info + 0x20, 32)) return;
    const float* mn = (const float*)(info + 0x20); const float* mx = (const float*)(info + 0x30);
    // + a constant 1 cm toward the gun's right: measured in the exact mirror test (runs m7, m8: the mirrored picture
    // from the mirrored camera against the real one, same pose) for the pistol, micro SMG, shotgun and M4 alike
    float cy = 0.5f * (mn[1] + mx[1]) - 0.010f;
    if (mx[1] > mn[1] && mx[0] > mn[0] && cy > -0.15f && cy < 0.15f) g_gunCy = cy;
    if (g_flags & 1) Log("gun model %u bounds %.4f %.4f %.4f .. %.4f %.4f %.4f centre y %.4f", mi, mn[0], mn[1], mn[2], mx[0], mx[1], mx[2], g_gunCy);
}
// is this skeleton the gun in his hand? (its parent matrix sits where the weapon object is)
static bool IsGun(FillArgs* a)
{
    BYTE* w = *(BYTE**)(g_ped + 0x2C4); if (!w || *(DWORD*)w != g_base + 0xAAB0DC) return false;
    const float* wm = *(const float**)(w + 0x20); const float* pm = (const float*)a->skel[2]; if (!wm || !pm) return false;
    return fabsf(pm[12] - wm[12]) < 0.01f && fabsf(pm[13] - wm[13]) < 0.01f && fabsf(pm[14] - wm[14]) < 0.01f;
}
// (Tried and dropped, runs j2-j5 and j9: mirroring the gun OBJECT's matrix as well - ped +0x2C4 -> +0x20, written before
// the frame's draw commands are made at 0xA87A20 or in CObject::AddToDrawList 0xB12E80. The picture never uses it (the
// gun is drawn from its skeleton, above) and the muzzle flash does not follow it either: the flash stays at the real
// muzzle, a hand's width from the mirrored one.)
// is this skeleton the object he holds (the gun, or the phone while it is out)? (its parent matrix sits where it is)
static bool IsHeld(FillArgs* a, DWORD ped)
{
    BYTE* w = *(BYTE**)(ped + 0x2C4); if (!w || *(DWORD*)w != g_base + 0xAAB0DC) return false;
    const float* wm = *(const float**)(w + 0x20); const float* pm = (const float*)a->skel[2]; if (!wm || !pm) return false;
    return fabsf(pm[12] - wm[12]) < 0.01f && fabsf(pm[13] - wm[13]) < 0.01f && fabsf(pm[14] - wm[14]) < 0.01f;
}
static void __cdecl Fill_hk(FillArgs* a)
{
    Fill_og(a);
    __try
    {
        if (ThumbActive() && !PhoneActive() && !Active() && a->skel && a->set && (a->flags >> 16) == *(const WORD*)(g_thPed + 0x2E)) PoseThumb(a);
        if (PhoneActive() && !Active() && a->skel && a->set)
        {
            unsigned mi = a->flags >> 16;
            if ((g_phFlags & 2) && g_playerSkel && mi != *(const WORD*)(g_phPed + 0x2E))
            {   // diagnostic (2026-11-25): which object is the phone? every distinct set drawn within 1 m of his right hand
                static int s_n = 0; static unsigned s_seen[64];
                const float* G = (const float*)g_playerSkel[5]; int hb = g_rh >= 0 ? g_rh : 71;
                if (G && s_n < 40 && (int)g_playerSkel[4] > hb)
                {
                    const float* O = (const float*)((const BYTE*)a->set + 0x10); const float* h = G + 16 * hb + 12;
                    float dx = O[0] - h[0], dy = O[1] - h[1], dz = O[2] - h[2], d = sqrtf(dx * dx + dy * dy + dz * dz);
                    unsigned key = (mi << 8) | (a->skel[4] & 0xFF); bool seen = false;
                    for (int i = 0; i < s_n; i++) if (s_seen[i] == key) seen = true;
                    if (d < 1.0f && !seen) { s_seen[s_n++] = key; Log("phone cand: mi %u bones %u d %.3f flags %08X wm %p", mi, a->skel[4], d, a->flags, (void*)a->skel[2]); }
                }
            }
            if (mi == *(const WORD*)(g_phPed + 0x2E)) { g_playerSkel = a->skel; PosePhone(a); }
            else if (mi == 0 && a->skel[4] < 64)
            {
                bool held = IsHeld(a, g_phPed);
                if ((g_phFlags & 1) && g_phObj < 3 && held) Log("phone pose: held object, bones %u", a->skel[4]);
                if (held) PosePhoneObject(a);
            }
        }
        else if (Active() && a->skel && a->set)
        {
            unsigned mi = a->flags >> 16;
            if (mi == *(const WORD*)(g_ped + 0x2E)) { g_playerSkel = a->skel; MirrorSet(a, false); }
            else if (mi == 0 && !(g_flags & 4) && a->skel[4] < 64 && IsGun(a))
            {
                if ((g_flags & 1) && g_gun < 2) Log("gun: bones %u set count %u origin %.2f %.2f %.2f", a->skel[4], *(const DWORD*)a->set, ((float*)(a->set + 0x10))[0], ((float*)(a->set + 0x10))[1], ((float*)(a->set + 0x10))[2]);
                GunCentre(*(const BYTE**)(g_ped + 0x2C4));
                MirrorSet(a, true);
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_fault++; }
}

// Hat and glasses: the ped's props are drawn from their own world matrices (64 bytes each), made by 0xAB9BC0 right
// after 0xAB9B10 has counted them. Each is reflected across the same plane and across its own left-right axis (the
// one that lies along his head's left-right).
static int __cdecl PropCount_hk(void* a, void* b, void* c, void* d) { int n = PropCount_og(a, b, c, d); g_propCount = n; return n; }
static int __cdecl PropFill_hk(float* buf, void* x, void* loc, void* y)
{
    int ret = PropFill_og(buf, x, loc, y);
    __try
    {
        if (Active() && buf && g_playerSkel && (x == (void*)g_playerSkel || y == (void*)g_playerSkel) && g_propCount > 0 && g_propCount <= 8)
        {
            const float* pm = *(const float**)(g_ped + 0x20); const float* glob = (const float*)g_playerSkel[5];
            float l = pm ? sqrtf(pm[0] * pm[0] + pm[1] * pm[1] + pm[2] * pm[2]) : 0.f;
            if (l > 0.5f)
            {
                float r[3] = { pm[0] / l, pm[1] / l, pm[2] / l }, C[3] = { pm[12] + r[0] * g_cs, pm[13] + r[1] * g_cs, pm[14] + r[2] * g_cs };
                const float* lat = (g_head >= 0 && glob) ? glob + g_head * 16 + 8 : r;      // the head bone's z axis is his head's left-right
                for (int p = 0; p < g_propCount; p++)
                {
                    float* m = buf + 16 * p; int j = 0; float best = -1.f;
                    for (int k = 0; k < 3; k++) { float dd = fabsf(m[k * 4] * lat[0] + m[k * 4 + 1] * lat[1] + m[k * 4 + 2] * lat[2]); if (dd > best) { best = dd; j = k; } }
                    for (int k = 0; k < 3; k++)
                    {
                        float* v = m + k * 4; float dot = 2.f * (v[0] * r[0] + v[1] * r[1] + v[2] * r[2]);
                        for (int q = 0; q < 3; q++) { v[q] -= dot * r[q]; if (k == j) v[q] = -v[q]; }
                    }
                    float* xw = m + 12; float dd = 2.f * ((xw[0] - C[0]) * r[0] + (xw[1] - C[1]) * r[1] + (xw[2] - C[2]) * r[2]);
                    for (int q = 0; q < 3; q++) xw[q] -= dd * r[q];
                }
                g_props++;
            }
        }
        else if ((g_flags & 1) && Active() && g_propLogs < 4) { g_propLogs++; Log("props: args %p %p skel %p count %d", x, y, g_playerSkel, g_propCount); }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_fault++; }
    return ret;
}

// ---- GTA 6's phone hold (GTA 6 bundle, 2026-11-25). GTA 6 holds the phone up in the right hand in front of the face,
// screen square to the camera, the world level behind it (gta6ref\focus\KLx_tYcWyaY); IV holds it at the chest, screen
// up. While iFruit's handheld view calls GM_Phone every frame, his right arm is posed on top of the animation - in what is
// drawn only, like the mirror: a 2-bone IK of upper arm + forearm to a hand target in front of his eyes, then the hand
// turned about the wrist (pitch / yaw / roll in his own axes) so the screen faces the eyes. The phone object in his hand
// (drawn from its own matrix set, like the gun) gets the hand's change too.
static const BYTE* g_armData; static int g_armN, g_bUA = -1, g_bFA = -1, g_bH = -1, g_bHead = -1; static unsigned char g_armSet[256];
static float g_phOrigin[3]; static float g_phR[9]; static float g_phPv[3], g_phR2[9], g_phPv2[3], g_phR3[9], g_phPv3[3]; static bool g_phValid;
static bool PhoneActive() { return g_phPed && GetTickCount() - g_phBeat < 250 && g_phP[6] > 0.001f; }
static void ArmSets(const BYTE* data, int n)
{
    const BYTE* bones = *(const BYTE**)data; g_bUA = g_bFA = g_bH = g_bHead = -1;
    for (int i = 0; i < n && i < 256; i++)
    {
        const char* nm = *(const char**)(bones + i * 0xE0); unsigned char s = 0;
        if (!strcmp(nm, "Char_R_UpperArm")) { g_bUA = i; s = 1; }
        else if (!strcmp(nm, "R_UpperArmRoll")) s = 1;
        else if (!strcmp(nm, "Char_R_Forearm")) { g_bFA = i; s = 1 | 2; }
        else if (!strcmp(nm, "Char_R_ForeTwist") || !strcmp(nm, "R_ArmRoll")) s = 1 | 2;
        else if (!strcmp(nm, "Char_R_Hand")) { g_bH = i; s = 1 | 2 | 4; }
        else if (!strncmp(nm, "Char_R_Finger", 13)) s = 1 | 2 | 4;
        else if (!strcmp(nm, "Char_Head")) g_bHead = i;
        g_armSet[i] = s;
    }
    g_armData = data; g_armN = n;
    if (g_phFlags & 1) Log("phone pose: bones %d, upper arm %d, forearm %d, hand %d, head %d", n, g_bUA, g_bFA, g_bH, g_bHead);
}
static void V3Sub(const float* a, const float* b, float* o) { o[0] = a[0] - b[0]; o[1] = a[1] - b[1]; o[2] = a[2] - b[2]; }
static float V3Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float V3Norm(float* a) { float l = sqrtf(V3Dot(a, a)); if (l > 1e-6f) { a[0] /= l; a[1] /= l; a[2] /= l; } return l; }
static void V3Cross(const float* a, const float* b, float* o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static void AxisAngle(const float* ax, float ang, float* R)      // row-major 3x3
{
    float c = cosf(ang), s = sinf(ang), t = 1.f - c, x = ax[0], y = ax[1], z = ax[2];
    R[0] = t * x * x + c; R[1] = t * x * y - s * z; R[2] = t * x * z + s * y;
    R[3] = t * x * y + s * z; R[4] = t * y * y + c; R[5] = t * y * z - s * x;
    R[6] = t * x * z - s * y; R[7] = t * y * z + s * x; R[8] = t * z * z + c;
}
static void FromTo(const float* a0, const float* b0, float k, float* R)      // the rotation taking a toward b, k = share of it
{
    float a[3] = { a0[0], a0[1], a0[2] }, b[3] = { b0[0], b0[1], b0[2] }; V3Norm(a); V3Norm(b);
    float ax[3]; V3Cross(a, b, ax); float s = V3Norm(ax), c = V3Dot(a, b);
    if (s < 1e-5f) { R[0] = R[4] = R[8] = 1.f; R[1] = R[2] = R[3] = R[5] = R[6] = R[7] = 0.f; return; }
    AxisAngle(ax, atan2f(s, c) * k, R);
}
static void MulR(const float* A, const float* B, float* O) { for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) O[i * 3 + j] = A[i * 3] * B[j] + A[i * 3 + 1] * B[3 + j] + A[i * 3 + 2] * B[6 + j]; }
static void ApplyR(const float* R, const float* v, float* o) { float x = v[0], y = v[1], z = v[2]; o[0] = R[0] * x + R[1] * y + R[2] * z; o[1] = R[3] * x + R[4] * y + R[5] * z; o[2] = R[6] * x + R[7] * y + R[8] * z; }
// one skinning matrix (3 rows of [r r r t]) turned by R about pivot p
static void TurnK(float* k, const float* R, const float* p)
{
    float M[9] = { k[0], k[1], k[2], k[4], k[5], k[6], k[8], k[9], k[10] }, N[9]; MulR(R, M, N);
    float t[3] = { k[3] - p[0], k[7] - p[1], k[11] - p[2] }, u[3]; ApplyR(R, t, u);
    k[0] = N[0]; k[1] = N[1]; k[2] = N[2]; k[4] = N[3]; k[5] = N[4]; k[6] = N[5]; k[8] = N[6]; k[9] = N[7]; k[10] = N[8];
    k[3] = u[0] + p[0]; k[7] = u[1] + p[1]; k[11] = u[2] + p[2];
}
static void PosePhone(FillArgs* a)
{
    DWORD* skel = a->skel; int n = (int)skel[4]; if (n < 2 || n > 255) return;
    const BYTE* data = (const BYTE*)skel[1]; const float* W = (const float*)skel[5]; if (!data || !W) return;
    if (data != g_armData || n != g_armN) ArmSets(data, n);
    if (g_bUA < 0 || g_bFA < 0 || g_bH < 0 || g_bHead < 0) return;
    const float* pm = *(const float**)(g_phPed + 0x20); if (!pm) return;
    float r[3] = { pm[0], pm[1], pm[2] }, f[3] = { pm[4], pm[5], pm[6] }, u[3] = { pm[8], pm[9], pm[10] };
    if (V3Norm(r) < 0.5f || V3Norm(f) < 0.5f || V3Norm(u) < 0.5f) return;
    const float* O = (const float*)(a->set + 0x10); float* K = (float*)(a->set + 0x20);
    float S[3], E[3], H[3], hd[3];
    V3Sub(W + 16 * g_bUA + 12, O, S); V3Sub(W + 16 * g_bFA + 12, O, E); V3Sub(W + 16 * g_bH + 12, O, H); V3Sub(W + 16 * g_bHead + 12, O, hd);
    const float k = g_phP[6] > 1.f ? 1.f : g_phP[6];
    // 2026-11-25 GTA 6 bundle: the head bone sways with his idle animation (breathing, weight shift) and the hand target
    // followed it, so the phone bobbed in view. The head's place is kept in HIS frame (ped matrix: position + axes) and
    // smoothed there (~1 s), so standing still the phone holds steady; walking / turning carries it with him at once.
    {
        static float hdL[3]; static DWORD hdT;
        float T0[3] = { pm[12] - O[0], pm[13] - O[1], pm[14] - O[2] }, rel[3]; V3Sub(hd, T0, rel);
        float hl[3] = { V3Dot(rel, r), V3Dot(rel, f), V3Dot(rel, u) };
        DWORD now = GetTickCount();
        if (now - hdT > 500) { hdL[0] = hl[0]; hdL[1] = hl[1]; hdL[2] = hl[2]; }
        else for (int i = 0; i < 3; i++) hdL[i] += (hl[i] - hdL[i]) * 0.02f;
        hdT = now;
        for (int i = 0; i < 3; i++) hd[i] = T0[i] + r[i] * hdL[0] + f[i] * hdL[1] + u[i] * hdL[2];
    }
    // the hand target: params 0..2 = forward / down / right of the eyes (the eyes ~9 cm above and 8 cm in front of the head bone)
    float P[3]; for (int i = 0; i < 3; i++) P[i] = hd[i] + u[i] * 0.09f + f[i] * 0.08f + f[i] * g_phP[0] - u[i] * g_phP[1] + r[i] * g_phP[2];
    // flag 8, the steady hand (GTA 6 bundle 2026-11-25: "niko keep shaking"): the game's phone animation bobs his hand; the
    // target is the hand's OWN place in his frame, smoothed over ~1 s, so it keeps the game's pose but holds still
    if (g_phFlags & 8)
    {
        static float hS[3]; static DWORD hT;
        float T0[3] = { pm[12] - O[0], pm[13] - O[1], pm[14] - O[2] }, rel[3]; V3Sub(H, T0, rel);
        float hl[3] = { V3Dot(rel, r), V3Dot(rel, f), V3Dot(rel, u) };
        DWORD now = GetTickCount();
        if (now - hT > 500) { hS[0] = hl[0]; hS[1] = hl[1]; hS[2] = hl[2]; }
        else for (int i = 0; i < 3; i++) hS[i] += (hl[i] - hS[i]) * 0.02f;
        hT = now;
        for (int i = 0; i < 3; i++) P[i] = T0[i] + r[i] * hS[0] + f[i] * hS[1] + u[i] * hS[2];
        // no IK (n84: re-solving the elbow turned the hand over the screen): the whole arm turned about the shoulder by the
        // small rotation that brings the hand to its smoothed place - the game's own arm shape and grip, minus the bob
        float hv[3], pv[3], Rs[9], I3[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; V3Sub(H, S, hv); V3Sub(P, S, pv); FromTo(hv, pv, k, Rs);
        for (int i = 0; i < n; i++) if (g_armSet[i]) TurnK(K + 12 * i, Rs, S);
        memcpy(g_phR, Rs, sizeof Rs); memcpy(g_phPv, S, sizeof S); memcpy(g_phR2, I3, sizeof I3); memcpy(g_phPv2, S, sizeof S); memcpy(g_phR3, I3, sizeof I3); memcpy(g_phPv3, S, sizeof S);
        g_phOrigin[0] = O[0]; g_phOrigin[1] = O[1]; g_phOrigin[2] = O[2]; g_phValid = true; g_phPosed++;
        return;
    }
    float ua[3], fa[3]; V3Sub(E, S, ua); V3Sub(H, E, fa); float la = sqrtf(V3Dot(ua, ua)), lb = sqrtf(V3Dot(fa, fa));
    float dP[3]; V3Sub(P, S, dP); float d = V3Norm(dP);
    if (d > la + lb - 0.005f) d = la + lb - 0.005f; if (d < fabsf(la - lb) + 0.02f) d = fabsf(la - lb) + 0.02f;
    // the elbow: down and out to his right (param 7 = how far out)
    float q[3]; for (int i = 0; i < 3; i++) q[i] = -u[i] + r[i] * g_phP[7] - f[i] * 0.15f;
    float qd = V3Dot(q, dP); for (int i = 0; i < 3; i++) q[i] -= dP[i] * qd; V3Norm(q);
    float cosA = (la * la + d * d - lb * lb) / (2.f * la * d); if (cosA > 1.f) cosA = 1.f; if (cosA < -1.f) cosA = -1.f;
    float sinA = sqrtf(1.f - cosA * cosA);
    float E2[3], P2[3]; for (int i = 0; i < 3; i++) { E2[i] = S[i] + dP[i] * la * cosA + q[i] * la * sinA; P2[i] = S[i] + dP[i] * d; }
    float e1[3], e2v[3]; V3Sub(E, S, e1); V3Sub(E2, S, e2v);
    float R1[9]; FromTo(e1, e2v, k, R1);
    float Hr[3], H1[3]; V3Sub(H, S, Hr); ApplyR(R1, Hr, H1); for (int i = 0; i < 3; i++) H1[i] += S[i];
    float E1[3]; ApplyR(R1, e1, E1); for (int i = 0; i < 3; i++) E1[i] += S[i];
    float f1[3], f2[3]; V3Sub(H1, E1, f1); V3Sub(P2, E1, f2);
    float R2[9]; FromTo(f1, f2, k, R2);
    float H2[3], hr2[3]; V3Sub(H1, E1, hr2); ApplyR(R2, hr2, H2); for (int i = 0; i < 3; i++) H2[i] += E1[i];
    // the hand about the wrist: pitch about his right, yaw about his up, roll about his forward (params 3..5, degrees)
    float Rp[9], Ry[9], Rr[9], T[9], R3[9];
    AxisAngle(r, g_phP[3] * k * 0.0174533f, Rp); AxisAngle(u, g_phP[4] * k * 0.0174533f, Ry); AxisAngle(f, g_phP[5] * k * 0.0174533f, Rr);
    MulR(Ry, Rp, T); MulR(Rr, T, R3);
    for (int i = 0; i < n; i++)
    {
        unsigned char s = g_armSet[i]; if (!s) continue;
        float* kk = K + 12 * i;
        TurnK(kk, R1, S);
        if (s & 2) TurnK(kk, R2, E1);
        if (s & 4) TurnK(kk, R3, H2);
    }
    memcpy(g_phR, R1, sizeof R1); memcpy(g_phPv, S, sizeof S); memcpy(g_phR2, R2, sizeof R2); memcpy(g_phPv2, E1, sizeof E1); memcpy(g_phR3, R3, sizeof R3); memcpy(g_phPv3, H2, sizeof H2);
    g_phOrigin[0] = O[0]; g_phOrigin[1] = O[1]; g_phOrigin[2] = O[2];
    g_phValid = true; g_phPosed++;
    if ((g_phFlags & 1) && g_phLogs < 6) { g_phLogs++; Log("phone pose: S %.3f %.3f %.3f E %.3f %.3f %.3f H %.3f %.3f %.3f -> P %.3f %.3f %.3f (la %.3f lb %.3f d %.3f k %.2f)", S[0], S[1], S[2], E[0], E[1], E[2], H[0], H[1], H[2], P[0], P[1], P[2], la, lb, d, k); }
}
// the phone object in his hand: the hand's change, in its own set (same origin rule: its translations are relative to
// its own set origin, so the pivots are moved to it)
static void PosePhoneObject(FillArgs* a)
{
    if (!g_phValid) return;
    int n = (int)a->skel[4]; if (n < 1 || n > 63) return;
    const float* O = (const float*)(a->set + 0x10); float* K = (float*)(a->set + 0x20);
    // pivots are relative to the PED's set origin; the object's set has its own origin
    float d[3] = { g_phOrigin[0] - O[0], g_phOrigin[1] - O[1], g_phOrigin[2] - O[2] };
    float p1[3] = { g_phPv[0] + d[0], g_phPv[1] + d[1], g_phPv[2] + d[2] }, p2[3] = { g_phPv2[0] + d[0], g_phPv2[1] + d[1], g_phPv2[2] + d[2] }, p3[3] = { g_phPv3[0] + d[0], g_phPv3[1] + d[1], g_phPv3[2] + d[2] };
    for (int i = 0; i < n; i++) { float* kk = K + 12 * i; TurnK(kk, g_phR, p1); TurnK(kk, g_phR2, p2); TurnK(kk, g_phR3, p3); }
    g_phObj++;
}
// ---- GTA 6's thumb (GTA 6 bundle, 2026-11-25). IV's phone anim lays his right thumb across the screen; GTA 6 rests it
// on the phone's edge. While iFruit's face-on phone view calls GM_Thumb every frame, the thumb chain (Char_R_Finger0 /
// 01 / 02) is turned about its base towards a direction iFruit gives in world axes: the phone's long axis + a share of
// the screen normal (lift) + a share of the phone's side axis. Only the thumb moves: the hand, the arm and the phone stay
// as the game animates them.
static int g_thFlags, g_thPosed, g_thLogs; static float g_thP[12];
static const BYTE* g_thData; static int g_thN, g_bT[3] = { -1, -1, -1 };
static bool ThumbActive() { return g_thPed && GetTickCount() - g_thBeat < 250 && g_thP[9] > 0.001f; }
// The reading camera and case stop at a common sample. Store only the
// final draw of the corresponding hand, in world space relative to its
// original matrix-set origin. Never write back to the animation skeleton.
static int g_gripWrist=-1;
static bool g_gripJoint[256];
static void ReadingHand(const BYTE* data,int n,const float* W,const float* O,float* K)
{
    static int serial, count;
    static DWORD owner, stamp;
    static const BYTE* layout;
    static float sample[256][12], origin[3], wrist[3];
    const int id = (g_thFlags & 0x400) ? (g_thFlags >> 16) : 0;
    if (!id || g_gripWrist<0 || g_gripWrist>=n || n>255) { serial=0; return; }
    const float* hand=W+16*g_gripWrist+12;
    const DWORD now=GetTickCount();
    if (serial!=id || owner!=g_thPed || layout!=data || n!=count || now-stamp>250) {
        memcpy(origin,O,sizeof origin);
        memcpy(wrist,hand,sizeof wrist);
        for (int i=0;i<n;++i) if (g_gripJoint[i]) memcpy(sample[i], K+12*i, sizeof sample[i]);
        owner=g_thPed; layout=data; count=n; serial=id; stamp=now;
        return;
    }
    float shift[3], delta[3]; V3Sub(origin,O,shift); V3Sub(hand,wrist,delta);
    // If another pose has already taken over, yield immediately.
    if (!(V3Dot(delta,delta)<.035f*.035f && V3Dot(shift,shift)<.1f*.1f)) return;
    stamp=now;
    for (int i=0;i<n;++i) if (g_gripJoint[i]) {
        float* out=K+12*i;
        memcpy(out,sample[i],sizeof sample[i]);
        for(int j=0;j<3;++j)out[4*j+3]+=shift[j];
    }
}

static int g_rest[3][3];
static void ThumbBones(const BYTE* data, int n)
{
    const BYTE* bones = *(const BYTE**)data; g_bT[0] = g_bT[1] = g_bT[2] = -1; g_gripWrist=-1;
    for (int f=0; f<3; ++f) for(int j=0;j<3;++j) g_rest[f][j]=-1;
    for (int i = 0; i < n && i < 256; i++)
    {
        const char* nm = *(const char**)(bones + i * 0xE0);
        if (!strcmp(nm, "Char_R_Finger0")) g_bT[0] = i; else if (!strcmp(nm, "Char_R_Finger01")) g_bT[1] = i; else if (!strcmp(nm, "Char_R_Finger02")) g_bT[2] = i;
        const bool wrist=!strcmp(nm,"Char_R_Hand");
        if(wrist)g_gripWrist=i;
        g_gripJoint[i]=wrist || !strncmp(nm,"Char_R_Finger",13);
        if (!strncmp(nm, "Char_R_Finger", 13) && nm[13]>='1' && nm[13]<='3') {
            int j=nm[14]==0?0:(nm[14]>='1' && nm[14]<='2' && nm[15]==0)?nm[14]-'0':-1;
            if (j>=0) g_rest[nm[13]-'1'][j]=i;
        }
        if ((g_thFlags & 1) && !strncmp(nm, "Char_R_Finger", 13)) Log("thumb: bone %d %s", i, nm);
    }
    g_thData = data; g_thN = n;
    Log("thumb: bones %d / %d / %d of %d", g_bT[0], g_bT[1], g_bT[2], n);
}
// These rotations only touch the drawn right-hand fingers in the close-up.
// Use hinge pivots from this frame, turning all distal joints by the same
// angle so that the finger lengths, wrist and attachment bone stay intact.
static void RestFingers(const float* W, const float* O, float* K, float amount)
{
    const bool keypad = (g_thFlags & 0x100) != 0;
    if (!keypad && !(g_thFlags & 0x200)) return;
    for (int f = 0; f < 3; ++f) {
        const int* idx = g_rest[f];
        if (idx[0] < 0 || idx[1] < 0 || idx[2] < 0) continue;
        float p[3]; V3Sub(W + 16 * idx[0] + 12, O, p);
        const float curl = f == 0 ? (keypad ? .215f : .007f) : f == 1 ? (keypad ? -.215f : -.218f) : -.132f;
        const float rise = f == 0 ? .160f : f == 1 ? .070f : .095f;
        float axis[3];
        for (int v=0; v<3; ++v) axis[v] = g_thP[v]*curl - g_thP[6+v]*rise;
        float ang=V3Norm(axis);
        if (!(ang>0.f && ang<.5f)) continue;
        float rot[9]; AxisAngle(axis, ang*amount, rot);
        for (int j=0; j<3; ++j) TurnK(K+12*idx[j], rot, p);
    }
}


static void PoseThumb(FillArgs* a)
{
    DWORD* skel = a->skel; int n = (int)skel[4]; if (n < 2 || n > 255) return;
    const BYTE* data = (const BYTE*)skel[1]; const float* W = (const float*)skel[5]; if (!data || !W) return;
    if (data != g_thData || n != g_thN) ThumbBones(data, n);
    if (g_bT[0] < 0 || g_bT[1] < 0) return;
    const float* O = (const float*)(a->set + 0x10); float* K = (float*)(a->set + 0x20);
    // n33 -> the user: "the thumb looks broken and unnatural". One turn of the whole chain at its root kept the game's
    // curl (the tip hooked, as if pressing the screen) and stretched the thumb's base. Now, like GTA 6's thumb lying
    // straight along the phone's side: the root turns part of the way (BaseShare), then the middle and the tip segments
    // are each laid along the same line - a straight thumb, bent at its knuckles, not at the wrist.
    const float k = g_thP[9] > 1.f ? 1.f : g_thP[9];
    float tgt[3]; for (int i = 0; i < 3; i++) tgt[i] = g_thP[i] + g_thP[3 + i] * g_thP[10] + g_thP[6 + i] * g_thP[11];
    const float BaseShare = 0.65f;
    float P0[3], P1[3], P2[3]; V3Sub(W + 16 * g_bT[0] + 12, O, P0); V3Sub(W + 16 * g_bT[1] + 12, O, P1);
    if (g_bT[2] >= 0) V3Sub(W + 16 * g_bT[2] + 12, O, P2); else { for (int i = 0; i < 3; i++) P2[i] = P1[i] + (P1[i] - P0[i]) * 0.8f; }
    // the tip bone's own length axis: of its three axes, the one closest to the middle segment (it has no child)
    float d1[3]; V3Sub(P2, P1, d1); V3Norm(d1);
    float ax2[3] = { d1[0], d1[1], d1[2] };
    if (g_bT[2] >= 0) { float best = 0.f; for (int r = 0; r < 3; r++) { float a3[3] = { W[16 * g_bT[2] + 4 * r], W[16 * g_bT[2] + 4 * r + 1], W[16 * g_bT[2] + 4 * r + 2] }; V3Norm(a3); float d = V3Dot(a3, d1); if (fabsf(d) > fabsf(best)) { best = d; for (int i = 0; i < 3; i++) ax2[i] = d < 0 ? -a3[i] : a3[i]; } } }
    // 1. the root: part of the way, the whole chain with it
    float s0[3]; V3Sub(P1, P0, s0);
    float R0[9]; FromTo(s0, tgt, k * BaseShare, R0);
    for (int j = 0; j < 3; j++) if (g_bT[j] >= 0) TurnK(K + 12 * g_bT[j], R0, P0);
    float P1a[3], P2a[3], tmp[3];
    V3Sub(P1, P0, tmp); ApplyR(R0, tmp, P1a); for (int i = 0; i < 3; i++) P1a[i] += P0[i];
    V3Sub(P2, P0, tmp); ApplyR(R0, tmp, P2a); for (int i = 0; i < 3; i++) P2a[i] += P0[i];
    float ax2a[3]; ApplyR(R0, ax2, ax2a);
    // 2. the middle segment laid along the line (the tip goes with it)
    float s1[3]; V3Sub(P2a, P1a, s1);
    float R1[9]; FromTo(s1, tgt, k, R1);
    TurnK(K + 12 * g_bT[1], R1, P1a); if (g_bT[2] >= 0) TurnK(K + 12 * g_bT[2], R1, P1a);
    float P2b[3]; V3Sub(P2a, P1a, tmp); ApplyR(R1, tmp, P2b); for (int i = 0; i < 3; i++) P2b[i] += P1a[i];
    float ax2b[3]; ApplyR(R1, ax2a, ax2b);
    // 3. the tip straight too
    if (g_bT[2] >= 0) { float R2[9]; FromTo(ax2b, tgt, k, R2); TurnK(K + 12 * g_bT[2], R2, P2b); }
    RestFingers(W, O, K, k);
    ReadingHand(data,n,W,O,K);
    g_thPosed++;
    if ((g_thFlags & 1) && g_thLogs < 4) { g_thLogs++; Log("thumb: root %.3f %.3f %.3f seg0 %.3f %.3f %.3f seg1 %.3f %.3f %.3f -> %.3f %.3f %.3f k %.2f", P0[0], P0[1], P0[2], s0[0], s0[1], s0[2], d1[0], d1[1], d1[2], tgt[0], tgt[1], tgt[2], k); }
}
// Called by iFruit every frame while the face-on phone view is up. up = the phone's long axis (towards the screen's top),
// n = the screen normal (towards the camera), s = the phone's side axis; amount 0..1, lift / side = shares of n / s.
extern "C" __declspec(dllexport) int __cdecl GM_Thumb(int on, int ped, int flags, float ux, float uy, float uz, float nx, float ny, float nz, float sx, float sy, float sz, float amount, float lift, float side)
{
    g_thPed = on && Fill_og ? (DWORD)ped : 0; g_thFlags = flags; g_thBeat = GetTickCount();
    const float p[12] = { ux, uy, uz, nx, ny, nz, sx, sy, sz, amount, lift, side }; memcpy(g_thP, p, sizeof p);
    return 0x4000000 | (g_thPosed & 0xFFFFF) | (g_bT[0] >= 0 ? 0x100000 : 0) | (g_fault ? 0x1000000 : 0) | (Fill_og ? 0x2000000 : 0);
}

// Called by iFruit's handheld view every frame. on, ped address, flags (1 = log), params: forward / down / right of the
// eyes (m), wrist pitch / yaw / roll (deg), blend 0..1, elbow out. Returns counters.
extern "C" __declspec(dllexport) int __cdecl GM_Phone(int on, int ped, int flags, float fwd, float down, float right, float pitch, float yaw, float roll, float blend, float elbowOut)
{
    g_phPed = on && Fill_og ? (DWORD)ped : 0; g_phFlags = flags; g_phBeat = GetTickCount();
    g_phP[0] = fwd; g_phP[1] = down; g_phP[2] = right; g_phP[3] = pitch; g_phP[4] = yaw; g_phP[5] = roll; g_phP[6] = blend; g_phP[7] = elbowOut;
    if (!on) g_phValid = false;
    return (g_phPosed & 0xFFF) | ((g_phObj & 0xFFF) << 12) | (g_fault ? 0x1000000 : 0) | (Fill_og ? 0x2000000 : 0);
}

// Called by the Gunplay script every frame. on = the aim camera is over the left shoulder; ped = the player ped's
// address; flags: 1 log, 4 leave the gun alone. Returns counters for the script's log.
extern "C" __declspec(dllexport) int __cdecl GM_Set(int on, int ped, int flags, float px, float py, float pz)
{
    g_ped = (DWORD)ped; g_flags = flags; g_beat = GetTickCount(); g_on = on && Fill_og;
    return (g_mirrored & 0xFFF) | ((g_gun & 0xFFF) << 12) | (g_fault ? 0x1000000 : 0) | (Fill_og ? 0x2000000 : 0);
}

static const BYTE kFill[] = { 0x8B, 0x44, 0x24, 0x04, 0x56, 0x8B, 0x10, 0x8B, 0x70, 0x04, 0x8B, 0x40, 0x08, 0x8B, 0xC8, 0xD1, 0xE9 };
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID)
{
    if (why != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(h);
    g_base = (uintptr_t)GetModuleHandleA(NULL);
    MH_Initialize();
    if (!Site::hook(0x8DFE10, kFill, sizeof kFill, (void*)&Fill_hk, (void**)&Fill_og, "pose of a drawn person", "No mirrored aim, no phone pose of the hands")) return TRUE;
    static const BYTE kCount[] = { 0x8B, 0x44, 0x24, 0x10, 0x53, 0x55, 0x8B, 0x6C, 0x24, 0x0C, 0x56, 0x57 };
    static const BYTE kProps[] = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0, 0x81, 0xEC, 0x88, 0x00, 0x00, 0x00, 0x8B, 0x55, 0x14 };
    // hat / glasses: both or none; without them the rest still works
    static const char* const then = "Hat and glasses stay on their own side";
    if (Site::hook(0xAB9BC0, kProps, sizeof kProps, (void*)&PropFill_hk, (void**)&PropFill_og, "place of hat and glasses", then) &&
        !Site::hook(0xAB9B10, kCount, sizeof kCount, (void*)&PropCount_hk, (void**)&PropCount_og, "number of hat and glasses", then)) MH_DisableHook(Site::at(0xAB9BC0));
    return TRUE;
}
