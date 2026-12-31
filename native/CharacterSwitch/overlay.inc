// ---- the switch's screen effects (GTA 6 switch language, studied frame by frame from ref\Agp1izQAJmw.mp4):
// exposure punches to warm white, radial zoom blur, horizontal whip streaks and RGB lens fringing, all around hard
// cuts; plus the picker (blurred, darkened world + portrait strip). Drawn at the SWAP CHAIN's Present (the game never
// calls the device's Present) as pre-transformed fixed-function quads, which Remix rasterizes like UI.
// Base images: a GDI copy of the game window taken at the start of each effect, while nothing of ours is on screen
// (a copy taken while we draw would feed our effect back into itself).
#include <d3d9.h>
#include <math.h>
static uintptr_t g_devGlobal;
static IDirect3DDevice9* g_hookedDev;
static HWND g_gameWnd;      // from the device (GetWindowText from the script thread deadlocks the game)
static CRITICAL_SECTION g_ovCs;

static float g_coverT, g_stillZ = 1.f, g_stillR; static DWORD g_lastDraw; static bool g_texDefault = true; static bool g_uiTrigger = true;
static volatile LONG g_frameLog; static bool g_frameLogOpt; static DWORD g_frameLogT0;
static volatile LONG g_reupSoft, g_atlasDirty; static DWORD g_reupAgainAt;
enum Fx { FX_NONE, FX_PICKER, FX_RISE, FX_HOLD, FX_WHIP, FX_COVER, FX_ARRIVE, FX_DIVE, FX_FADE };
static volatile LONG g_fx = FX_NONE; static DWORD g_fxAt;
static volatile LONG g_pickSel, g_pickCur, g_pickClosing; static DWORD g_pickCloseAt;

// captured frames: base (full 1920x1080: the still that holds through the load must stay crisp) + a heavy blur (120x68)
static const int CW = 1920, CH = 1080, BW_ = 120, BH_ = 68, BS_ = CW / BW_;
static unsigned* g_capPix; static unsigned* g_blurPix; static volatile LONG g_capNew;
static IDirect3DTexture9 *g_texBase, *g_texBlur, *g_texAtlas;
static unsigned* g_atlasPix; static int g_atlasW, g_atlasH;
static int g_fxLogged;

static int Capture() {
    HWND w = g_gameWnd; if (!w || !IsWindow(w)) { Log("capture: no game window yet"); return 0; }
    RECT r; GetClientRect(w, &r); POINT o = { 0, 0 }; ClientToScreen(w, &o);
    int sw = r.right - r.left, sh = r.bottom - r.top; if (sw < 64 || sh < 64) return 0;
    DWORD t0 = GetTickCount();
    HDC sdc = GetDC(0), mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = CW; bi.bmiHeader.biHeight = -CH; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = 0; HBITMAP bm = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, 0, 0);
    HGDIOBJ old = SelectObject(mdc, bm);
    BOOL ok;
    if (sw == CW && sh == CH) ok = BitBlt(mdc, 0, 0, CW, CH, sdc, o.x, o.y, SRCCOPY);
    else { SetStretchBltMode(mdc, HALFTONE); SetBrushOrgEx(mdc, 0, 0, 0); ok = StretchBlt(mdc, 0, 0, CW, CH, sdc, o.x, o.y, sw, sh, SRCCOPY); }
    GdiFlush();
    unsigned* pix = (unsigned*)malloc(CW * CH * 4); memcpy(pix, bits, CW * CH * 4);
    SelectObject(mdc, old); DeleteObject(bm); DeleteDC(mdc); ReleaseDC(0, sdc);
    double lum = 0;
    for (int i = 0; i < CW * CH; i++) { pix[i] |= 0xFF000000; lum += ((pix[i] >> 16) & 255) + ((pix[i] >> 8) & 255) + (pix[i] & 255); }
    unsigned* blur = (unsigned*)malloc(BW_ * BH_ * 4);      // BS_ x BS_ box down, then two 3x3 passes
    for (int y = 0; y < BH_; y++) for (int x = 0; x < BW_; x++) {
        unsigned r2 = 0, g2 = 0, b2 = 0, n = 0;
        for (int j = 0; j < BS_; j += 2) for (int i = 0; i < BS_; i += 2) { int yy = y * BS_ + j, xx = x * BS_ + i; if (yy >= CH) continue; unsigned p = pix[yy * CW + xx]; r2 += (p >> 16) & 255; g2 += (p >> 8) & 255; b2 += p & 255; n++; }
        if (!n) { blur[y * BW_ + x] = y ? blur[(y - 1) * BW_ + x] : 0xFF000000; continue; }
        blur[y * BW_ + x] = 0xFF000000 | ((r2 / n) << 16) | ((g2 / n) << 8) | (b2 / n);
    }
    unsigned* t = (unsigned*)malloc(BW_ * BH_ * 4);
    for (int pass = 0; pass < 2; pass++) {
        memcpy(t, blur, BW_ * BH_ * 4);
        for (int y = 0; y < BH_; y++) for (int x = 0; x < BW_; x++) {
            unsigned r2 = 0, g2 = 0, b2 = 0, n = 0;
            for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { int xx = x + i, yy = y + j; if (xx < 0 || yy < 0 || xx >= BW_ || yy >= BH_) continue; unsigned p = t[yy * BW_ + xx]; r2 += (p >> 16) & 255; g2 += (p >> 8) & 255; b2 += p & 255; n++; }
            blur[y * BW_ + x] = 0xFF000000 | ((r2 / n) << 16) | ((g2 / n) << 8) | (b2 / n);
        }
    }
    free(t);
    EnterCriticalSection(&g_ovCs);
    free(g_capPix); free(g_blurPix); g_capPix = pix; g_blurPix = blur; g_capNew = 1;
    LeaveCriticalSection(&g_ovCs);
    Log("frame captured %dx%d (stretch %d, mean %.0f, %u ms)", sw, sh, ok, lum / (CW * CH * 3.0), GetTickCount() - t0);
    return ok && lum / (CW * CH * 3.0) > 2 ? 1 : 0;
}
static void LoadAtlas() {
    char p[MAX_PATH]; _snprintf(p, MAX_PATH, "%sCharacterSwitch\\picker.rgba", g_dir);
    FILE* f = fopen(p, "rb"); if (!f) { Log("no %s", p); return; }
    unsigned wh[2]; fread(wh, 4, 2, f); g_atlasW = wh[0]; g_atlasH = wh[1];
    g_atlasPix = (unsigned*)malloc(g_atlasW * g_atlasH * 4); fread(g_atlasPix, 4, g_atlasW * g_atlasH, f); fclose(f);
}

// (1209, Nexus P10: "it doesn't change characters and it just changes between borderless and windowed") the picker is
// held on Left Alt, so an Enter pressed to choose reached the game as Alt+Enter - its window-mode switch. While the
// picker is up, Enter is ours: the window never sees it, and the script takes it as "switch to this one".
// Also: a lone Alt tap (the switch key let go) asks Windows for the window's system menu (SC_KEYMENU, lParam 0), which
// stops a windowed game's message loop until the next key - never wanted in the game, so it is dropped.
static WNDPROC g_oldProc; static volatile LONG g_enterHit; static volatile DWORD g_pickShutAt;
static volatile DWORD g_scriptPickAt;      // (1209b, Nexus P10) ScriptPicker=1: the script draws the picker - it says so every frame (CS_PickerKeys)
static LRESULT CALLBACK CsWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    bool pickUp = (g_fx == FX_PICKER && !g_pickClosing) || (g_scriptPickAt && GetTickCount() - g_scriptPickAt < 400);
    bool justShut = !pickUp && g_pickShutAt && GetTickCount() - g_pickShutAt < 600;      // (Enter a moment after the picker shut: still not the game's)
    if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN) { static int seen; if (seen++ < 12) Log("window: key message %s 0x%02X (picker %s)", m == WM_KEYDOWN ? "KEYDOWN" : "SYSKEYDOWN", (unsigned)w, pickUp ? "up" : "away"); }      // (1209b) diagnostics
    if ((m == WM_SYSKEYDOWN || m == WM_SYSKEYUP || m == WM_SYSCHAR || m == WM_KEYDOWN || m == WM_KEYUP || m == WM_CHAR) && w == VK_RETURN && (pickUp || justShut)) {
        if (pickUp && (m == WM_SYSKEYDOWN || m == WM_KEYDOWN) && !(l & 0x40000000)) { InterlockedExchange(&g_enterHit, 1); Log("picker: Enter taken (the game's Alt+Enter window switch kept out)"); }
        return 0;
    }
    if (m == WM_SYSCOMMAND && (w & 0xFFF0) == SC_KEYMENU && l == 0) { static int said; if (said++ < 3) Log("window: a lone Alt asked for the system menu - dropped"); return 0; }
    return CallWindowProcW(g_oldProc, h, m, w, l);
}
static void HookWndProc() {
    if (!g_gameWnd || !IsWindow(g_gameWnd)) return;
    if (g_oldProc) {      // (1209b) is it still ours on top? (a later subclass that does not chain to us would keep Enter from us)
        WNDPROC cur = (WNDPROC)GetWindowLongPtrW(g_gameWnd, GWLP_WNDPROC);
        static WNDPROC told; if (cur != CsWndProc && cur != told) { told = cur; Log("window: the window procedure is now %p, not ours (%p) - another mod subclassed it after us", (void*)cur, (void*)CsWndProc); }
        return;
    }
    g_oldProc = (WNDPROC)SetWindowLongPtrW(g_gameWnd, GWLP_WNDPROC, (LONG_PTR)CsWndProc);
    if (g_oldProc) Log("window %p: Enter is the picker's while it is up, a lone Alt opens no system menu (was %p)", (void*)g_gameWnd, (void*)g_oldProc); else Log("window: could not take Enter (%lu)", GetLastError());
}
extern "C" __declspec(dllexport) int CS_EnterHit() { return (int)InterlockedExchange(&g_enterHit, 0); }
// (1209b, Nexus P10: Enter did nothing on the picker) with ScriptPicker=1 (the package's default) CS_Picker is never called,
// so the window never knew the picker was up and Enter went to the game. The script calls this each frame its picker is up
// (1) and once when it goes (0); a script that stops calling lets Enter go back to the game after 0.4 s.
extern "C" __declspec(dllexport) void CS_PickerKeys(int up) {
    if (up) { if (!g_scriptPickAt || GetTickCount() - g_scriptPickAt >= 400) { InterlockedExchange(&g_enterHit, 0); HookWndProc(); Log("picker (script's): Enter is the picker's"); } g_scriptPickAt = GetTickCount() | 1; }
    else if (g_scriptPickAt) { g_scriptPickAt = 0; g_pickShutAt = GetTickCount(); }
}
// the script drives these
extern "C" __declspec(dllexport) void CS_Picker(int open, int sel, int cur) {
    if (open) {
        if (g_fx != FX_PICKER) { Capture(); g_fx = FX_PICKER; g_fxAt = GetTickCount(); g_pickClosing = 0; HookWndProc(); InterlockedExchange(&g_enterHit, 0); }
        g_pickSel = sel; g_pickCur = cur;
    } else if (g_fx == FX_PICKER && !g_pickClosing) { g_pickClosing = 1; g_pickCloseAt = GetTickCount(); g_pickShutAt = GetTickCount(); }
}
// kinds: 2 rise (uses the picker's frame), 3 hold (warm clear-up), 5 still (captures the clear top-down: holds through
// the load), 6 bridge (the still whips away into the live top-down over the new man), 7 dive (captures that view),
// 8 fade (warm white -> clear while he plays), 0 off. (4 whip: old, unused)
extern "C" __declspec(dllexport) void CS_Fx(int kind) {
    if (g_fx == FX_PICKER && kind != FX_PICKER) g_pickShutAt = GetTickCount();
    if (kind == FX_WHIP || kind == FX_DIVE || kind == FX_COVER) Capture();
    if (kind == FX_RISE && (g_fx != FX_PICKER || !g_capPix)) Capture();      // (the picker already took the clean world)
    if (kind == FX_ARRIVE && !g_texDefault) { g_reupSoft = 1; }
    if (kind == FX_RISE && g_frameLogOpt) { g_frameLogT0 = GetTickCount(); g_frameLog = 45; }      // (the still is sent again as the whip starts: see hReset)
    g_fx = kind; g_fxAt = GetTickCount(); g_pickClosing = 0; g_lastDraw = 0;
    if (g_fxLogged++ < 400) Log("fx %d", kind);
}
extern "C" __declspec(dllexport) int CS_FxKind() { return g_fx; }
extern "C" __declspec(dllexport) void CS_FxRefresh() { if (!g_texDefault) { g_reupSoft = 1; g_reupAgainAt = GetTickCount() + 300; } }
extern "C" __declspec(dllexport) int CS_CaptureSky() { return Capture(); }      // (old exports kept for the test channel)
extern "C" __declspec(dllexport) void CS_Overlay(int on) { CS_Fx(on ? FX_COVER : FX_NONE); }

struct OV { float x, y, z, w; D3DCOLOR c; float u, v; };
static float g_W, g_H;
static void Quad(IDirect3DDevice9* d, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, D3DCOLOR c) {
    OV q[4] = { { x0 - .5f, y0 - .5f, 0, 1, c, u0, v0 }, { x1 - .5f, y0 - .5f, 0, 1, c, u1, v0 }, { x0 - .5f, y1 - .5f, 0, 1, c, u0, v1 }, { x1 - .5f, y1 - .5f, 0, 1, c, u1, v1 } };
    d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(OV));
}
// DEFAULT-pool dynamic textures (DefaultPoolTextures=1): the game's session restart throws away MANAGED ones under the
// Remix bridge (they draw as nothing) and every re-send left a frame with nothing of ours on screen (x59's "kick": Remix's
// stale picture of the old sky view). Default-pool ones only go on a device Reset (released before it, see hReset).
static IDirect3DTexture9* Upload(IDirect3DDevice9* d, IDirect3DTexture9* t, const unsigned* px, int w, int h) {
    if (!t) {
        HRESULT hr = g_texDefault ? d->CreateTexture(w, h, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &t, 0) : E_FAIL;
        if (FAILED(hr)) { if (g_texDefault) { Log("fx: dynamic texture %dx%d failed (%08X) - managed ones", w, h, (unsigned)hr); g_texDefault = false; }
                          if (FAILED(d->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t, 0))) { Log("fx: CreateTexture %dx%d failed", w, h); return 0; } }
    }
    D3DLOCKED_RECT lr;
    if (SUCCEEDED(t->LockRect(0, &lr, 0, g_texDefault ? D3DLOCK_DISCARD : 0))) { for (int y = 0; y < h; y++) memcpy((char*)lr.pBits + y * lr.Pitch, px + y * w, w * 4); t->UnlockRect(0); }
    else { Log("fx: LockRect failed on a %dx%d texture - making a new one", w, h); t->Release(); t = 0; if (FAILED(d->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t, 0))) return 0;
           if (SUCCEEDED(t->LockRect(0, &lr, 0, 0))) { for (int y = 0; y < h; y++) memcpy((char*)lr.pBits + y * lr.Pitch, px + y * w, w * 4); t->UnlockRect(0); } }
    return t;
}
static float Cl(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }
static float Sm(float t) { t = Cl(t); return t * t * (3 - 2 * t); }
static float In(float t) { t = Cl(t); return t * t; }
static float Out(float t) { t = Cl(t); return 1 - (1 - t) * (1 - t); }
static unsigned A8(float a) { int v = (int)(Cl(a) * 255); return (unsigned)v << 24; }
static void Blend(IDirect3DDevice9* d) { d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA); }

// the whole screen from a texture, zoomed about the centre by z and slid by su (texture units), alpha a, tint rgb
static float g_rot;      // rotation for Img (radians), set by the caller
static void Img(IDirect3DDevice9* d, IDirect3DTexture9* t, float z, float su, float sv, float a, unsigned rgb) {
    d->SetTexture(0, t);
    if (g_rot == 0.f) {
        float hu = 0.5f / z, hv = 0.5f / z;
        Quad(d, 0, 0, g_W, g_H, 0.5f - hu + su, 0.5f - hv + sv, 0.5f + hu + su, 0.5f + hv + sv, A8(a) | (rgb & 0xFFFFFF));
        return;
    }
    float c = cosf(g_rot), s = sinf(g_rot); OV q[4]; const float cx[4] = { 0, 1, 0, 1 }, cy[4] = { 0, 0, 1, 1 };
    for (int i = 0; i < 4; i++) {
        float px = (cx[i] - 0.5f) * g_W, py = (cy[i] - 0.5f) * g_H;
        float rx = c * px - s * py, ry = s * px + c * py;
        q[i].x = cx[i] * g_W - .5f; q[i].y = cy[i] * g_H - .5f; q[i].z = 0; q[i].w = 1; q[i].c = A8(a) | (rgb & 0xFFFFFF);
        q[i].u = 0.5f + rx / (g_W * z) + su; q[i].v = 0.5f + ry / (g_H * z) + sv;
    }
    d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(OV));
}
// the frame through a lens: radial zoom blur (n copies from z to z * (1 + blur)), RGB fringing (each channel at its
// own scale) and a horizontal streak (copies slid along u); opaque result
static void Lens(IDirect3DDevice9* d, IDirect3DTexture9* t, float z, float blur, float fringe, float streak, float slide) {
    const DWORD masks[3] = { D3DCOLORWRITEENABLE_RED, D3DCOLORWRITEENABLE_GREEN, D3DCOLORWRITEENABLE_BLUE };
    const float chs[3] = { 1.f + fringe, 1.f, 1.f - fringe };
    const int n = streak > 0.004f ? 36 : blur > 0.004f ? 40 : 1;
    for (int c = 0; c < 3; c++) {
        d->SetRenderState(D3DRS_COLORWRITEENABLE, masks[c]);
        for (int k = 0; k < n; k++) {
            float f = n > 1 ? (float)k / (n - 1) : 0.f;
            float zz = z * chs[c] * (1.f + blur * f), su = slide + streak * (f - 0.5f) * (c == 0 ? 1.08f : c == 2 ? 0.92f : 1.f);
            if (k == 0) { d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE); Img(d, t, zz, su, 0, 1.f, 0xFFFFFF); d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE); Blend(d); }
            else Img(d, t, zz, su, 0, 1.f / (k + 1), 0xFFFFFF);      // running average
        }
    }
    d->SetRenderState(D3DRS_COLORWRITEENABLE, 7);
}
static void Solid(IDirect3DDevice9* d, float a, unsigned rgb) { if (a <= 0.003f) return; d->SetTexture(0, 0); d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2); d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2); Quad(d, 0, 0, g_W, g_H, 0, 0, 1, 1, A8(a) | rgb); d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE); d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE); }
static const unsigned WARM = 0xFFE9CC;      // the overexposure tint (warm white)
// exposure: the warm light ADDED to the picture (dest + c*a, a may go past 1): highlights clip to white first, the darks
// keep some colour - the look of an overexposed camera, not of a white sheet fading in
static void Expose(IDirect3DDevice9* d, float a, unsigned rgb) {
    if (a <= 0.003f) return;
    d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
    while (a > 0.003f) { float s = a > 1.f ? 1.f : a; Solid(d, s, rgb); a -= s; }
    Blend(d);
}
// GTA 6's zoom: one sharp copy zoomed z, a soft defocus (the heavy-blur texture at the same zoom) with weight df, a light
// colour split fr (red / blue drawn a little larger / smaller), the exposure ex on top
static void Zoom(IDirect3DDevice9* d, float z, float df, float fr, float ex) {
    if (g_texBase) {
        if (fr > 0.0005f) Lens(d, g_texBase, z, 0, fr, 0, 0);      // (no blur, no streak: one copy per colour channel)
        else { d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE); Img(d, g_texBase, z, 0, 0, 1.f, 0xFFFFFF); d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE); Blend(d); }
    }
    if (g_texBlur && df > 0.003f) Img(d, g_texBlur, z, 0, 0, df, 0xFFFFFF);
    Expose(d, ex, WARM);
}

// atlas sprite: source rect in atlas pixels -> screen rect
static void Spr(IDirect3DDevice9* d, float x, float y, float w, float h, int sx, int sy, int sw, int sh, float a, unsigned rgb) {
    if (!g_texAtlas) return;
    d->SetTexture(0, g_texAtlas);
    Quad(d, x, y, x + w, y + h, (float)sx / g_atlasW, (float)sy / g_atlasH, (float)(sx + sw) / g_atlasW, (float)(sy + sh) / g_atlasH, A8(a) | rgb);
}
static void Box(IDirect3DDevice9* d, float x, float y, float w, float h, float a, unsigned rgb) { Spr(d, x, y, w, h, 772, 4, 8, 8, a, rgb); }

static void DrawPicker(IDirect3DDevice9* d, DWORD now) {
    float t = (now - g_fxAt) / 1000.f, a = Out(t / 0.14f);
    if (g_pickClosing) { a *= 1.f - Cl((now - g_pickCloseAt) / 120.f); if (a <= 0) { g_fx = FX_NONE; return; } }
    // the world behind: out of focus and darker (GTA 6: deep blur + vignette, the portraits sharp on top)
    if (g_texBase) Img(d, g_texBase, 1.f, 0, 0, g_pickClosing ? a : 1.f, 0xFFFFFF);      // the world as it was, opaque: the sky camera is already up behind it
    if (g_texBlur) Img(d, g_texBlur, 1.f, 0, 0, a * 0.92f, 0xD8D8D8);
    Solid(d, a * 0.30f, 0x0A0C10);
    float s = g_H / 1080.f, ps = 104 * s, gap = 10 * s, x0 = g_W - 44 * s - 3 * ps - 2 * gap, y0 = g_H - 70 * s - ps;
    for (int i = 0; i < 3; i++) {
        float x = x0 + i * (ps + gap); bool sel = i == g_pickSel;
        Box(d, x, y0, ps, ps, a * (sel ? 0.95f : 0.80f), sel ? 0x5C5E62 : 0x1E2024);
        Spr(d, x, y0, ps, ps, 256 * i, 0, 256, 256, a * (sel ? 1.f : 0.55f), 0xFFFFFF);
        if (sel) { float b = 2.5f * s; Box(d, x - b, y0 - b, ps + 2 * b, b, a, 0xFFFFFF); Box(d, x - b, y0 + ps, ps + 2 * b, b, a, 0xFFFFFF); Box(d, x - b, y0, b, ps, a, 0xFFFFFF); Box(d, x + ps, y0, b, ps, a, 0xFFFFFF); }
        float nw = ps * 1.2f, nh = nw * 48 / 256;
        Spr(d, x + ps / 2 - nw / 2, y0 + ps + 6 * s, nw, nh, 256 * i, 256, 256, 48, a * (sel ? 1.f : 0.6f), 0xFFFFFF);
        if (i == g_pickCur) Box(d, x + ps * 0.35f, y0 + ps + 6 * s + nh + 3 * s, ps * 0.3f, 3 * s, a, 0x97C9CE);      // IV blue under the one you are now
    }
    float ew = 3 * ps + 2 * gap, eh = ew * 40 / 1024 * 2.2f;
    Spr(d, x0 + ew / 2 - ew * 0.75f, y0 - eh - 8 * s, ew * 1.5f, eh, 0, 304 + 40 * g_pickSel, 1024, 40, a * 0.9f, 0xFFFFFF);
}

static void DrawFx(IDirect3DDevice9* d) {
    DWORD now = GetTickCount();
    // the effect clocks stand still while the game stalls (no frames presented): after the stall the effect goes on from
    // where the screen froze instead of jumping ahead (the still's drift, the fade after the dive's camera cut)
    if (!g_lastDraw && g_fx != FX_PICKER) g_fxAt = now;      // the effect's first drawn frame is its t = 0
    if (g_lastDraw && now - g_lastDraw > 100 && now - g_lastDraw < 30000) { g_fxAt += now - g_lastDraw - 16; if (g_pickClosing) g_pickCloseAt += now - g_lastDraw - 16; }
    g_lastDraw = now;
    float t = (now - g_fxAt) / 1000.f;
    switch (g_fx) {
    case FX_PICKER: DrawPicker(d, now); break;
    case FX_RISE: {      // 0.3 s: GTA 6's push - a sharp accelerating zoom, exposure blowing out, defocus + colour split at the end
        float u = Cl(t / 0.3f);
        Zoom(d, 1.f + 0.28f * u * u, 0.85f * Sm((u - 0.45f) / 0.55f), 0.012f * Sm((u - 0.5f) / 0.5f), 1.25f * Sm((u - 0.05f) / 0.95f));
        if (t > 0.3f) { g_fx = FX_HOLD; g_fxAt = now; }
        break; }
    case FX_HOLD: {      // the top-down view comes out of the overexposure (GTA 6: ~0.5 s)
        Expose(d, 1.15f * (1.f - Sm(t / 0.45f)), WARM);
        if (t > 0.45f) g_fx = FX_NONE;
        break; }
    case FX_WHIP: {      // 0.45 s: the sky view tears sideways (streak + fringe) into warm white
        float k = In(t / 0.38f);
        if (g_texBase) Lens(d, g_texBase, 1.f + 0.06f * k, 0, 0.05f * k, 0.42f * k, 0.32f * k);      // (a short slide: no mirrored copy shows)
        Solid(d, 0.90f * k * k, WARM);
        if (t > 0.38f) { g_fx = FX_COVER; g_fxAt = now; }
        break; }
    case FX_COVER: {     // STILL: the clear top-down he left, held through the load (GTA 6's top-down hold), carrying on the
                         // camera's slow drop and easing to rest (so the main thread's stalls show no jump), a slight turn
        g_coverT = t; g_stillZ = 1.f + 0.10f * Sm(t / 7.f); g_stillR = 0.025f * Sm(t / 7.f);      // eases in from rest (the live view was still)
        g_rot = g_stillR;
        if (g_texBase) Img(d, g_texBase, g_stillZ, 0, 0, 1.f, 0xFFFFFF);
        g_rot = 0;
        if (t > 75.f) { g_fx = FX_NONE; Log("fx: no arrival after 75 s - still off by itself"); }      // never leave the screen covered
        break; }
    case FX_ARRIVE: {    // BRIDGE: 0.2 s the still whips sideways (streaks + fringe) into warm white, then the live top-down over
                         // the new man comes out of it (0.42 s clearing) - GTA 6's whip between the two top-downs
        if (t < 0.25f) {
            float k = In(t / 0.25f); g_rot = g_stillR;
            if (g_texBase) Lens(d, g_texBase, g_stillZ * (1.f + 0.05f * k), 0, 0.06f * k, 0.5f * k, 0.35f * k);
            g_rot = 0; Solid(d, 0.9f * k, WARM);
        } else Expose(d, 1.15f * (1.f - Sm((t - 0.25f) / 0.45f)), WARM);      // his top-down out of the overexposure
        if (t > 0.7f) g_fx = FX_NONE;
        break; }
    case FX_DIVE: {      // 0.55 s: GTA 6's dive - the sharp top-down zooming in faster and faster, blowing out, defocus +
                         // colour split in the last part, the script cuts behind the white
        float u = Cl(t / 0.55f);
        Zoom(d, 1.f + 0.55f * u * u, 0.9f * Sm((u - 0.5f) / 0.5f), 0.016f * Sm((u - 0.55f) / 0.45f), 1.35f * Sm((u - 0.08f) / 0.92f));
        if (t > 0.55f) { g_fx = FX_FADE; g_fxAt = now; }
        break; }
    case FX_FADE: {      // on the ground behind him: warm overexposure clearing (0.6 s), he already plays
        Expose(d, 1.3f * (1.f - Sm((t - 0.12f) / 0.6f)), WARM);      // overexposed, clearing (a beat of full white first: the street view is settling)
        if (t > 0.75f) g_fx = FX_NONE;
        break; }
    default: break;
    }
}
static LONG g_lastFx = -1; static DWORD g_drawSec, g_drawN;
// the session restart of an episode switch frees the game's resources and Remix drops its copy of our textures with
// them (they then draw as nothing): rebuild them from the CPU copies we keep
static volatile LONG g_reupload;
extern "C" void FxReupload() { if (!g_texDefault) g_reupload = 1; if (g_frameLogOpt) { g_frameLogT0 = GetTickCount(); g_frameLog = 70; } }
static IDirect3DSwapChain9* g_curSc;      // the swap chain being presented right now (drawn into its own back buffer)
// (2026-12-02) the draw pass's state block lives here so a device Reset can release it first (alt-tab out of full
// screen: Reset fails while any state block is alive)
static IDirect3DStateBlock9* g_rsSb; static IDirect3DDevice9* g_rsSbDev;
static void Render(IDirect3DDevice9* d) {
    if (g_reupload) {
        g_reupload = 0;
        if (g_capPix) g_capNew = 1;
        g_atlasDirty = 1;
        Log("fx: textures re-sent after the session restart (same objects)");
    }
    if (g_reupAgainAt && GetTickCount() >= g_reupAgainAt) { g_reupAgainAt = 0; g_reupSoft = 1; }
    if (g_reupSoft) {      // same texture objects, contents sent again (LockRect path of Upload)
        g_reupSoft = 0;
        if (g_capPix) g_capNew = 1;
        g_atlasDirty = 1;
        static int n; if (n++ < 40) Log("fx: effect textures re-sent");
    }
    if (g_atlasDirty && g_texAtlas && g_atlasPix) { g_atlasDirty = 0; Upload(d, g_texAtlas, g_atlasPix, g_atlasW, g_atlasH); }
    if (g_fx != g_lastFx) { Log("fx state %ld -> %ld (base %p)", g_lastFx, (LONG)g_fx, g_texBase); g_lastFx = g_fx; }
    if (g_fx != FX_NONE) { g_drawN++; DWORD s = GetTickCount() / 1000; if (s != g_drawSec) { if (g_drawSec && g_fx == FX_COVER) Log("cover frames last second: %lu", g_drawN); g_drawSec = s; g_drawN = 0; } }
    if (g_capNew) { EnterCriticalSection(&g_ovCs); g_texBase = Upload(d, g_texBase, g_capPix, CW, CH); g_texBlur = Upload(d, g_texBlur, g_blurPix, BW_, BH_); g_capNew = 0; LeaveCriticalSection(&g_ovCs); }
    if (!g_texAtlas && g_atlasPix) g_texAtlas = Upload(d, 0, g_atlasPix, g_atlasW, g_atlasH);
    if (g_fx == FX_NONE) { g_lastDraw = 0; return; }
    IDirect3DStateBlock9*& sb = g_rsSb; IDirect3DDevice9*& sbDev = g_rsSbDev;      // (2026-12-02: released before a Reset)
    if (sbDev != d) { if (sb) sb->Release(); sb = 0; d->CreateStateBlock(D3DSBT_ALL, &sb); sbDev = d; } else if (sb) sb->Capture();
    // draw into the back buffer at full size, whatever target / viewport the game left bound (in the first frames of a
    // new session it leaves another one, and our quads went there instead of the screen)
    IDirect3DSurface9 *bb = 0, *oldRt = 0;
    d->GetRenderTarget(0, &oldRt);
    if (SUCCEEDED(g_curSc ? g_curSc->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &bb) : d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) && bb) {
        D3DSURFACE_DESC sd; bb->GetDesc(&sd);
        if (bb != oldRt) { static int n; if (n++ < 20) Log("fx: the game left another render target bound (%p) - drawing to the back buffer", oldRt); }
        d->SetRenderTarget(0, bb);
        D3DVIEWPORT9 full = { 0, 0, sd.Width, sd.Height, 0.f, 1.f }; d->SetViewport(&full);
        g_W = (float)sd.Width; g_H = (float)sd.Height;
    } else { D3DVIEWPORT9 vp; d->GetViewport(&vp); g_W = (float)vp.Width; g_H = (float)vp.Height; }
    d->SetVertexShader(0); d->SetPixelShader(0); d->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    d->SetRenderState(D3DRS_ZENABLE, FALSE); d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE); d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    d->SetRenderState(D3DRS_LIGHTING, FALSE); d->SetRenderState(D3DRS_FOGENABLE, FALSE); d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    d->SetRenderState(D3DRS_STENCILENABLE, FALSE); d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE); d->SetRenderState(D3DRS_COLORWRITEENABLE, 7);
    d->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE); d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE); d->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD); Blend(d);
    d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE); d->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE); d->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE); d->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE); d->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    d->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE); d->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    d->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); d->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); d->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_MIRROR); d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_MIRROR); d->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
    if (g_uiTrigger) {
        struct OX { float x, y, z; D3DCOLOR c; } t[3] = { { 0.f, 0.f, 0.5f, 0 }, { 1.f, 0.f, 0.5f, 0 }, { 0.f, 1.f, 0.5f, 0 } };
        D3DMATRIX id = {}; id._11 = id._22 = id._33 = id._44 = 1.f;
        D3DMATRIX pr = {}; pr._11 = 2.f / g_W; pr._22 = -2.f / g_H; pr._33 = 1.f; pr._41 = -1.f; pr._42 = 1.f; pr._44 = 1.f;
        d->SetTransform(D3DTS_WORLD, &id); d->SetTransform(D3DTS_VIEW, &id); d->SetTransform(D3DTS_PROJECTION, &pr);
        d->SetTexture(0, 0); d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2); d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
        d->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE); d->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, t, sizeof(OX));
        d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE); d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
        d->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    }
    DrawFx(d);
    if (oldRt) { d->SetRenderTarget(0, oldRt); oldRt->Release(); }
    if (bb) bb->Release();
    if (sb) sb->Apply();      // (after the target: setting a target resets the viewport)
}
// at Present the game is normally outside a scene, but in the first frames of a new session it presents from inside
// one (BeginScene fails there): draw anyway, inside its scene
static volatile LONG g_inSceneDraws;
static void DrawNow(IDirect3DDevice9* d) {
    HRESULT hr = d->BeginScene();
    if (FAILED(hr) && InterlockedIncrement(&g_inSceneDraws) % 30 == 1) Log("fx: BeginScene failed (0x%08X) - drawing inside the game's scene (%ld times)", (unsigned)hr, g_inSceneDraws);
    Render(d);
    if (SUCCEEDED(hr)) d->EndScene();
}
#include "remixfg.inc"
typedef HRESULT(__stdcall* ScPresent_t)(IDirect3DSwapChain9*, const RECT*, const RECT*, HWND, const RGNDATA*, DWORD);
static ScPresent_t oScPresent; static volatile LONG g_scPresents;
static HRESULT __stdcall hScPresent(IDirect3DSwapChain9* sc, const RECT* s, const RECT* r, HWND w, const RGNDATA* rg, DWORD f) {
    if (InterlockedIncrement(&g_scPresents) == 1) Log("first swap chain Present (thread %lu)", GetCurrentThreadId());
    __try { FgApply(g_fx != FX_NONE); RtApply(); } __except (1) { static int k; if (k++ < 3) Log("fx: frame generation / ray tracing switch failed"); }
    if ((g_fx != FX_NONE || g_capNew || g_lastFx != FX_NONE) && g_hookedDev) {
        if (g_frameLog > 0) {      // (FrameLog=1) every present around the restart end / the rise: what is presented, what we draw
            InterlockedDecrement(&g_frameLog); IDirect3DSwapChain9* sc0 = 0; g_hookedDev->GetSwapChain(0, &sc0);
            Log("FRAME +%4lu ms sc %p (chain 0 %p) fx %ld t %lu", GetTickCount() - g_frameLogT0, sc, sc0, (LONG)g_fx, GetTickCount() - g_fxAt); if (sc0) sc0->Release();
        }
        g_curSc = sc;
        __try { DrawNow(g_hookedDev); }
        __except (1) { static int k; if (k++ < 3) Log("fx: exception while drawing"); }
        g_curSc = 0;
    }
    return oScPresent(sc, s, r, w, rg, f);
}
typedef HRESULT(__stdcall* DevPresent_t)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
static DevPresent_t oDevPresent; static volatile LONG g_devPresents;
static HRESULT __stdcall hDevPresent(IDirect3DDevice9* d, const RECT* s, const RECT* r, HWND w, const RGNDATA* rg) {      // backstop: the game presents through the swap chain, but just in case
    if (InterlockedIncrement(&g_devPresents) == 1) Log("first device Present (thread %lu)", GetCurrentThreadId());
    if ((g_fx != FX_NONE || g_capNew || g_lastFx != FX_NONE) && g_hookedDev) {
        __try { DrawNow(d); }
        __except (1) { static int k; if (k++ < 3) Log("fx: exception while drawing (device)"); }
    }
    return oDevPresent(d, s, r, w, rg);
}
// a device Reset (ScriptHookDotNet does one when it loads its scripts: "Resetting Direct3D device!") leaves our managed
// textures EMPTY under the Remix bridge: what was uploaded before draws as nothing after it (x45: the still vanished ~0.3 s
// after the script load, the untextured white kept drawing). Re-upload the CPU copies into the same objects after each
// Reset, and once more a moment later.
extern "C" void FxReuploadSoft() { if (!g_texDefault) g_reupSoft = 1; }
typedef HRESULT(__stdcall* Reset_t)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*); static Reset_t oReset;
static HRESULT __stdcall hReset(IDirect3DDevice9* d, D3DPRESENT_PARAMETERS* pp) {
    if (g_texDefault) {
        if (g_texBase) { g_texBase->Release(); g_texBase = 0; } if (g_texBlur) { g_texBlur->Release(); g_texBlur = 0; } if (g_texAtlas) { g_texAtlas->Release(); g_texAtlas = 0; }
        if (g_capPix) g_capNew = 1;      // (the atlas is made again from its CPU copy on the next draw)
    }
    if (g_rsSb) { g_rsSb->Release(); g_rsSb = 0; } g_rsSbDev = 0;      // (2026-12-02: state blocks must go before a Reset)
    HRESULT r = oReset(d, pp);
    static int n; if (n++ < 40) Log("device Reset (thread %lu) -> %08X: re-uploading the effect textures", GetCurrentThreadId(), (unsigned)r);
    g_reupSoft = 1; g_reupAgainAt = GetTickCount() + 300;
    return r;
}
static void HookPresent() {      // once the game has its device (device global: VIMinimap's pattern)
    if (g_hookedDev) return;
    if (!g_devGlobal) {
        static bool tried; if (tried) return; tried = true;
        uintptr_t at = FindPattern("FF 35 ? ? ? ? C7 44 24 ? ? ? ? ? E8 ? ? ? ? 83 C4 ? 85 C0");
        if (at) g_devGlobal = *(uintptr_t*)(at + 2);
        Log("device global %p", (void*)g_devGlobal);
        if (!g_devGlobal) return;
        LoadAtlas();
    }
    IDirect3DDevice9* d = *(IDirect3DDevice9**)g_devGlobal; if (!d) return;
    g_hookedDev = d;
    D3DDEVICE_CREATION_PARAMETERS cp; if (SUCCEEDED(d->GetCreationParameters(&cp))) g_gameWnd = cp.hFocusWindow; HookWndProc();      // (1209) Enter / lone Alt, see CsWndProc
    void* rp = (*(void***)d)[16];
    if (MH_CreateHook(rp, (LPVOID)hReset, (LPVOID*)&oReset) == MH_OK && MH_EnableHook(rp) == MH_OK) Log("device Reset hooked");
    void* dp = (*(void***)d)[17];
    if (MH_CreateHook(dp, (LPVOID)hDevPresent, (LPVOID*)&oDevPresent) == MH_OK && MH_EnableHook(dp) == MH_OK) Log("device Present hooked too");
    IDirect3DSwapChain9* sc = 0;
    if (SUCCEEDED(d->GetSwapChain(0, &sc)) && sc) {
        void* scp = (*(void***)sc)[3];
        if (MH_CreateHook(scp, (LPVOID)hScPresent, (LPVOID*)&oScPresent) == MH_OK && MH_EnableHook(scp) == MH_OK) Log("swap chain Present hooked (device %p, window %p)", d, g_gameWnd);
        else Log("swap chain Present hook failed");
        sc->Release();
    }
}
