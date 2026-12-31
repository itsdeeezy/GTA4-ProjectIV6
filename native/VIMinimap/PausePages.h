// Included after the frontend shader and font decoders in VIMinimap.cpp.
#pragma once
namespace PausePages {
static int frameId = -1;
static DWORD heartbeat = 0;
static IDirect3DSurface9* target = nullptr; // identity only, never dereferenced across calls
static bool incomplete = false;

// Only the device's own back buffer may contribute to this page. The game
// also draws the UI shaders into textures, including after the fade quad.
static bool OnTarget(IDirect3DDevice9* d)
{
    IDirect3DSurface9* rt = nullptr;
    if (FAILED(d->GetRenderTarget(0, &rt)) || !rt) return false;
    const bool same = rt == target;
    rt->Release();
    return same;
}

// A child with no known tab may still draw a native question or slot
// picker. Keep its full geometry and legends. Never invent a tab for it.
static bool session = false;
static bool Eligible(int id)
{
    if (id < 0 || id == 3 || id == 9 || (id >= 59 && id <= 63)) return false;
    return MenuTabOfId(id) > 0 || id == 15 || session;
}
static bool Candidate()
{
    if (g_mbDone || !cfg.pauseMap || !g_pauseUp || g_pgOurs || !g_pageBackdrop || !g_mbTex || !g_pmtPtr || g_pmLoading) return false;
    // Keep the first 250 ms of a real pause. A new script tick still
    // disarms us before the first resumed Present.
    return heartbeat == g_frameTick && Eligible(ReadMenuId(g_pmtPtr));
}

static void Begin(IDirect3DDevice9* d)
{
    if (!Candidate()) return;
    IDirect3DSurface9* bb = nullptr;
    if (FAILED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) return;
    target = bb;
    D3DSURFACE_DESC rd = {};
    bb->GetDesc(&rd);
    bb->Release();
    if (rd.Width < 640 || rd.Height < 360 || !OnTarget(d)) return;
    const int id = ReadMenuId(g_pmtPtr), tab = MenuTabOfId(id);
    if (!Eligible(id)) return;
    g_mbDone = true; // also guards our own DPUP inside Flush
    if (!MenuBackdropDraw(d, (float)rd.Width, (float)rd.Height)) return;
    frameId = id;
    g_mbTab = tab;
    g_mbArm = g_mbDrew = true;
    if (tab > 0 && !g_mbSeen[tab]) {
        g_mbSeen[tab] = 1;
        Log("menu backdrop: drawn under page %d (%ux%u, %s, id %d)",
        tab, rd.Width, rd.Height, IsRemix() ? "fade" : "first UI draw", id);
    }
}

static void Rebind(IDirect3DDevice9* d)
{
    IDirect3DVertexBuffer9* vb = nullptr;
    UINT off = 0, stride = 0;
    if (SUCCEEDED(d->GetStreamSource(0, &vb, &off, &stride)) && vb) {
        d->SetStreamSource(0, nullptr, 0, 0);
        d->SetStreamSource(0, vb, off, stride);
        vb->Release();
    }
}

static bool Collecting()
{
    return g_stablePages && g_pfOn && g_ptOn && g_f2Ok && g_f2Tex && g_mbTab > 0;
}
static bool Deferred() { return Collecting() && g_mbTab >= 3; }
static bool NativeBands() { return incomplete || !Collecting() || !g_ptN; }

// Keyboard and pad walk by category index. FusionFix's 35.1px pitch
// would turn Crimes (cy 282.1) into Vehicles with the stock 23.23px pitch.
static int StatsRow(float cy,float S)
{
    const int stock=(int)std::floor((cy-ST_ROW0)/23.23f+.5f);
    if (frameId!=4 || NativeBands()) return stock;
    float rows[CARD_N]; int count=0;
    for (int k=0; k<g_ptN; ++k) {
        const PtG& q=g_ptG[k];
        if (q.x0<4 || q.x0>=400*S || q.y0<205*S || q.y0>872*S || q.y1-q.y0<8*S) continue;
        const float y=(q.y0+q.y1)*.5f;
        int i=0;
        while (i<count && fabsf(rows[i]-y)>2*S) ++i;
        if (i<count) continue;
        if (count==CARD_N) return stock;
        rows[count++]=y;
    }
    if (count!=CARD_N) return stock;
    std::sort(rows,rows+count);
    for (int i=0;i<count;++i) if (fabsf(rows[i]-cy*S)<=2*S) return i;
    return stock;
}

// A successful draw at the frontend boundary doesn't protect its pixels
// from later native passes. Composite a complete deferred page in one pass
// at Present. Keep the original body on native fallbacks and binding tables.
static bool FullPage(float S)
{
    if (!g_pageComposite || NativeBands() || frameId < 0) return false;
    if (g_mbTab != 3) return true;
    // Controls lists begin at x127. Key maps and diagrams have native
    // sprites between the text runs and need the early backdrop instead.
    for (int k=0; k<g_ptN; ++k) {
        const PtG& q = g_ptG[k];
        if (q.x0 >= 4 && q.x0 < 150*S && q.y0 >= 205*S && q.y0 < 872*S) return true;
    }
    return false;
}

// Only a complete, solid black flat quad spanning the page body.
// Leave bars, dialogs, gradients and textured images alone.
static bool PageFill(const PfV* q, UINT n, const D3DVIEWPORT9& vp)
{
    if (!g_pageComposite || g_mbTab <= 0 || n < 4 || !vp.Width || !vp.Height) return false;
    unsigned mask = 0;
    for (UINT k=0; k<n; ++k) {
        if (q[k].c != 0xFF000000) return false;
        const float x = q[k].x, y = q[k].y;
        if ((x > 1 && x < vp.Width-1.f) || (y > vp.Height*0.201f && y < vp.Height*0.774f)) return false;
        mask |= 1u << ((x > 1 ? 1 : 0) + (y > vp.Height*0.5f ? 2 : 0));
    }
    if (mask != 15) return false;
    static unsigned logged = 0;
    if (logged++ < 8) Log("menu backdrop: consumed black page fill id %d (%u vertices)",frameId,n);
    return true;
}

// Never use the preceding frame's spread, scroll or row names in a DP.
// Keep slider parts in native coordinates until all glyph batches arrive.
struct Slider { float left, right, cy; DWORD color; bool track; };
static Slider sliders[96];
static int sliderN = 0;
static bool SliderDraw(float x0, float x1, float y0, float y1, DWORD c, float S)
{
    const float w = (x1-x0)/S, h = (y1-y0)/S;
    if (y0 < 205*S || y1 > 880*S || w < 0 || w > 420 || h < 4 || h > 26) return false;
    // MF2: match the native slider colours even during the alpha ramp.
    const DWORD rgb = c & 0xFFFFFF;
    if (!rgb && w > 150 && h > 10) return true; // native frame
    const bool track = rgb == 0x282828 && w > 150 && h > 6;
    const int r = rgb >> 16, g = (rgb >> 8) & 255, b = rgb & 255;
    if (h >= 20 || (!track && !(r == g && g == b && r > 0x60 && r < 0xC0)
            && !(r > 190 && g > 100 && g < 205 && b < 76))) return false;
    if (sliderN >= 96) return false;
    sliders[sliderN++] = {x0, x1, (y0+y1)*0.5f, c, track};
    return true;
}

// If any font batch fails to decode, leave it to GTA IV. Put the other
// batches back at their original positions using that same atlas. Never
// spread one half of the page on top of a native half.
static IDirect3DBaseTexture9* atlas = nullptr;
static UIRect glyphUV[sizeof(g_ptG)/sizeof(g_ptG[0])];
static void KeepGlyph(const PfV* v, int index)
{
    UIRect& uv = glyphUV[index];
    uv = { v->u, v->v, v->u, v->v };
    for (int i=1; i<6; ++i) {
        uv.u0 = std::min(uv.u0,v[i].u); uv.v0 = std::min(uv.v0,v[i].v);
        uv.u1 = std::max(uv.u1,v[i].u); uv.v1 = std::max(uv.v1,v[i].v);
    }
}

// Keep only the retry policy across Presents. No pointer to a game
// resource and no glyph data outlive this frame.
struct Capture {
    int batches=0, firstGlyphs=0;
    const char* failure=nullptr;
    UINT pc=0, firstPC=0;
    bool reported=false, retried=false, started=false;
};
static Capture capture;
struct CaptureWatch {
    int id=-1;
    DWORD since=0, lastLog=0;
    bool bad=false, retry=false;
};
static CaptureWatch watch;
static bool Retry()
{
    if (watch.id!=frameId || frameId<0) return false;
    if (capture.started) return watch.retry;
    capture.started=true;
    // Stay on the working path for this visit. Otherwise a successful
    // retry can be followed by another 100 ms of native rows.
    if (watch.bad && GetTickCount()-watch.since>=100) watch.retry=true;
    return watch.retry;
}

static void CheckCapture(float S)
{
    if (!Deferred() || !IsRemix() || MenuMouse::index(frameId)<3) return;
    capture.reported=true;
    // A missing first draw can also leave a nonempty suffix. Don't make
    // Saturation mouse slot zero when the first two tracks have no labels.
    unsigned tracks=0, labels=0;
    if (frameId==8 && (!MenuMouse::enabled || (MenuMouse::display.logical<256 && !MenuMouse::state.modal))) {
        for (int row=0;row<3;++row) {
            const float y=(230.f+35.f*row)*S;
            for (int i=0;i<sliderN;++i)
                if (sliders[i].track && fabsf(sliders[i].cy-y-19*S)<5*S) tracks |= 1u<<row;
            for (int i=0;i<g_ptN;++i) {
                const PtG& q=g_ptG[i];
                if (q.x0>=4 && q.x0<500*S && fabsf(q.y0-y)<5*S) { labels |= 1u<<row; break; }
            }
        }
        if (tracks==7 && labels!=7) incomplete=true;
    }
    const bool entry=watch.id!=frameId;
    if (entry) { watch={}; watch.id=frameId; }
    const DWORD now=GetTickCount();
    const bool bad=NativeBands();
    if (bad && !watch.bad) watch.since=now;
    const DWORD age=watch.bad ? now-watch.since : 0;
    if ((entry && MenuMouse::testing) || bad!=watch.bad ||
        (bad && now-watch.lastLog >= (watch.lastLog==watch.since ? 100u : 2000u))) {
        Log("page capture: id %d tab %d %s age %lu ms incomplete %d glyphs %d atlas %d batches %d firstPC/glyphs %u/%d sliders %d tracks/labels %X/%X fail %s pc %u retry %d reread %d",
            frameId,g_mbTab,bad ? "native" : watch.bad ? "recovered" : "styled",age,(int)incomplete,g_ptN,
            (int)(atlas!=nullptr),capture.batches,capture.firstPC,capture.firstGlyphs,sliderN,tracks,labels,
            capture.failure ? capture.failure : "-",capture.pc,(int)watch.retry,(int)capture.retried);
        watch.lastLog=now;
    }
    watch.bad=bad;
}

static void End()
{
    if (!g_pauseUp || g_pmLoading || !cfg.pauseMap) session = false;
    else if (MenuTabOfId(g_pageSubId) >= 0) session = true;
    if (!capture.reported || !g_pauseUp || g_pmLoading || !cfg.pauseMap) watch={};
    capture={};
    heartbeat = g_frameTick;
    g_mbDone = !g_pauseUp || !cfg.pauseMap || !g_pmtPtr || g_pmLoading;
    g_ptN = g_pfStripeN = 0;
    g_stPillNow = g_pfPillDone = false;
    if (!g_pauseUp) g_setScroll = g_setMax = 0.f;
    frameId = -1;
    target = nullptr;
    if (atlas) { atlas->Release(); atlas = nullptr; }
    incomplete = false;
    sliderN = g_pgRcN = 0;
    g_stHdr[0] = 0;
    g_ptAlert = false;
    LogoRelease();
    g_logoY = -1.f;
}

// The input hooks still check LivePage. A late id change between the UI
// draws and Present must not reinterpret those draws as another layout.
static int PresentedId(int live)
{
    return g_mbDrew && g_mbTab > 0 && MenuTabOfId(live) > 0 ? frameId : live;
}

// For settings the label is authoritative, even if the value came in
// another batch. Match its original highlight before changing any colour.
static bool Highlight(DWORD c)
{
    const int r = (c>>16)&255, g = (c>>8)&255;
    return r > 190 && g > 100 && g < 205 && (c&255) < 76;
}

static void Separator(Batch& out, float l, float r, float y, float S, float fade)
{
    const UIRect uv = WhiteUV();
    const DWORD c = RGBA(255,255,255,0.23f*fade);
    V q[4] = {{l,y,0,1,c,uv.u0,uv.v0,0,0},{r,y,0,1,c,uv.u0,uv.v0,0,0},
              {r,y+1.6f*S,0,1,c,uv.u0,uv.v0,0,0},{l,y+1.6f*S,0,1,c,uv.u0,uv.v0,0,0}};
    out.FanN(q,4,false);
}

static void Pieces(Batch& out)
{
    const UIRect uv = WhiteUV();
    for (int pass = 0; pass < 2; ++pass) for (int k = 0; k < g_pgRcN; ++k) {
        const PgRc& r = g_pgRc[k];
        if (r.bar != (pass == 0)) continue;
        V q[4] = {{r.x0,r.y0,0,1,r.c0,uv.u0,uv.v0,0,0}, {r.x1,r.y0,0,1,r.c1,uv.u0,uv.v0,0,0},
                  {r.x1,r.y1,0,1,r.c1,uv.u0,uv.v0,0,0}, {r.x0,r.y1,0,1,r.c0,uv.u0,uv.v0,0,0}};
        out.FanN(q,4,false);
    }
    g_pgRcN = 0;
}

static void PlaceSliders(float S)
{
    for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < sliderN; ++i) {
        const Slider& q = sliders[i];
        if (q.track != (pass == 0)) continue;
        const float dx = SetSpreadNow() ? SET_DXS*S : 0.f;
        const float cy = q.cy + SetDY(q.cy,S);
        const float fade = SetVis(cy,S) * ((q.color>>24)/255.f);
        if (fade < 0.01f) continue;
        auto rect = [&](float l, float r, float h, DWORD c) {
            c = (c&0xFFFFFF) | (DWORD((c>>24)*fade)<<24);
            PgRcAdd(l+dx,cy-h*S,r+dx,cy+h*S,c,c);
        };
        if (q.track) {
            MenuMouse::value(q.left+dx,q.right+dx,cy,.5f*(q.left+q.right)+dx);
            const bool selected = g_pfPillDone && q.cy >= g_pfPillY0 && q.cy <= g_pfPillY1;
            rect(q.left-1.5f*S,q.right+1.5f*S,6.f,selected ? 0x5A221B2E : 0xC8381E3A);
            rect(q.left,q.right,4.5f,selected ? 0xFFCDBDD0 : 0xFFAF93B0);
        } else if (q.right-q.left > 0.5f*S) {
            rect(q.left,q.right,4.5f,0xFFFEAED6);
            rect(q.right-3.5f*S,q.right+3.5f*S,9.f,0xE6381E3A);
            rect(q.right-2.f*S,q.right+2.f*S,7.5f,0xFFFEAED6);
        }
    }
}

// "2560 x 1440 (240 Hz)" is on a line of its own beside its slider and long enough to be centred on the page: it is a value,
// not a title. Without this it stayed at its native place, on top of the moved slider (Deezy's picture, Snow1769).
static bool BesideSlider(float x0, float cy, float S)
{
    if (x0 < 500*S || !SetSpreadNow()) return false;
    for (int i=0; i<sliderN; ++i)
        if (sliders[i].track && fabsf(sliders[i].cy-cy) < 34*S) return true;
    return false;
}

// A native list or FF category column has its own independent row pitch.
static bool TwoColumns(float S)
{
    if (!Deferred()) return false;
    if (frameId == 13 || frameId == 14) return true;
    // FF DrawCategories prints a separate '>' just left of the category.
    if (frameId == 8 || frameId == 49) for (int i=0; i<g_ptN; ++i) {
        const PtG& q = g_ptG[i];
        if (q.ch == '>' && q.x0 < 125*S && q.y0 >= 205*S && q.y0 <= 872*S) return true;
    }
    return false;
}

// Load also submits Game's value column at x=543. Its 34px "On"
// at y=300 overlaps the 27px slot at y=306 (Snow1761 and Snow1764).
// Require a matching left label before hiding a right-hand value.
static bool hasSlots = false;
static bool ParentRow(const PtG& a, float S)
{
    if (frameId == 13) return !g_pageLists && g_pfPillDone && a.x0 < 500*S;
    if (frameId != 14 || !hasSlots) return false;
    if (a.x0 < 500*S) return true;
    if (a.x0 > 700*S || a.y1-a.y0 < 31*S) return false;
    for (int k=0; k<g_ptN; ++k) {
        const PtG& q = g_ptG[k];
        if (q.x0 < 500*S && fabsf(q.y0-a.y0) < 2*S && fabsf(q.y1-a.y1) < 2*S) return true;
    }
    return false;
}

// Snow1766 s02: native slot names and dates share y, but the fading
// Game values use a different baseline. Use only the actual name rows.
static float slotY[16], slotPitch;
static int slotN;
static bool singlePlugin;
static int SlotIndex(float y, float S)
{
    for (int i=0; i<slotN; ++i) if (fabsf(slotY[i]-y)<2*S) return i;
    return -1;
}
static float SlotCenter(int i, float S) { return 214*S + (i+0.5f)*slotPitch; }

static void PrepareLists(float S)
{
    slotN = 0;
    singlePlugin = false;
    if (!g_pageLists) return;
    if (frameId == 13 || (frameId == 14 && hasSlots)) {
        for (int k=0; k<g_ptN; ++k) {
            const PtG& q = g_ptG[k];
            // Snow1769: episodes start at x127, h34. Load names at x543, h27.
            if (q.y0 < 205*S || q.y0 >= 872*S || SlotIndex(q.y0,S)>=0) continue;
            if (frameId == 13) {
                if (q.x0 < 4 || q.x0 >= 200*S || q.y1-q.y0 < 31*S || q.y1-q.y0 > 38*S) continue;
            } else if (q.x0 < 500*S || q.x0 >= 600*S || q.y1-q.y0 <= 20*S || q.y1-q.y0 >= 31*S) continue;
            if (slotN == 16) { slotN=0; return; }
            slotY[slotN++] = q.y0;
        }
        std::sort(slotY,slotY+slotN);
        // 68 px where it fits, 56 px for the twelve CE slots.
        slotPitch = std::min(68.f,672.f/std::max(1,slotN))*S;
    } else if ((frameId == 8 || frameId == 49) && !sliderN) {
        // Only expand the observed single category + preset line.
        // Additional plugin groups keep their independent native pitches.
        unsigned parts = 0;
        for (int k=0; k<g_ptN; ++k) {
            const PtG& q = g_ptG[k];
            if (q.y0 < 205*S || q.y0 >= 872*S || q.x0 >= 950*S) continue;
            if (fabsf(q.y0-230*S)>3*S) return;
            parts |= q.x0 < 320*S ? 1u : q.x0 < 500*S ? 2u : 4u;
        }
        singlePlugin = parts == 7;
    }
}

static void ListLines(Batch& out, float W, float S)
{
    for (int i=0; i+1<slotN; ++i)
        Separator(out,31*S,W-31*S,SlotCenter(i,S)+0.5f*slotPitch-S,S,0.75f);
    if (singlePlugin) {
        Separator(out,31*S,972*S,280*S,S,0.75f);
        Separator(out,31*S,972*S,348*S,S,0.75f);
    }
}

static bool ListText(Batch& out, const PtG& a, const char* text, DWORD color, float W, float S)
{
    const int row = SlotIndex(a.y0,S);
    if (row < 0 && (!singlePlugin || a.x0>=950*S || fabsf(a.y0-230*S)>3*S)) return false;
    const bool slot = row >= 0, right = slot ? a.x0 > W*0.70f : a.x0 >= 500*S;
    const bool side = !slot && a.x0 < 320*S;
    const float cy = slot ? SlotCenter(row,S) : (side ? 247.f : 315.f)*S;
    const float left = slot ? (right ? W-450*S : 50*S) : (right ? 600.f : 50.f)*S;
    const float end = slot ? W-((right || frameId==13) ? 50.f : 480.f)*S : (side || right ? 952.f : 580.f)*S;
    const float px = 25.f*S, top = cy-px*0.5f;
    const float saved = g_textSX;
    g_textSX = 1.f;
    const float width = TextWidthG(GLY3,text,px/29.1f);
    if (width > end-left && end>left) g_textSX = (end-left)/width;
    if (right) PauseTextR(out,GLY3,text,end,top,px,color);
    else PauseText(out,GLY3,text,left,top,px,color);
    g_textSX = saved;
    // Use the drawn row, never a save name (duplicates) or the Game parent.
    const auto& m=MenuMouse::state;
    if (slot && !right && m.id==frameId && m.body && m.rows==slotN && (m.choices & (1u<<row)))
        MenuMouse::hit(MenuMouse::Row,row,31*S,cy-slotPitch*.5f+S,W-31*S,cy+slotPitch*.5f-S);
    if (!slot && !side && !right) MenuMouse::row(text,31*S,972*S,cy,32*S,-1.f,0.f);
    return true;
}

static void ColumnLayout(float W, float S)
{
    const bool slots = frameId == 13 || frameId == 14;
    hasSlots = false;
    if (frameId == 14) for (int k=0; k<g_ptN; ++k) {
        const PtG& q = g_ptG[k];
        if (q.x0 >= 500*S && q.x0 < 600*S && q.y0 >= 205*S && q.y0 < 872*S &&
            q.y1-q.y0 > 20*S && q.y1-q.y0 < 31*S) { hasSlots = true; break; }
    }
    PrepareLists(S);
    g_setK = 1.f;
    g_setRowN = g_setLabN = 0;
    g_setScroll = g_setMax = 0.f;
    g_pfPillDone = false;
    for (int i=0; i<g_ptN; ++i) {
        const PtG& q = g_ptG[i];
        if (q.y0 < 205*S || q.y0 > 872*S || !Highlight(q.c) || (q.c>>24) <= 128) continue;
        if (slots && !(frameId==13 && slotN) && (q.x0 < 500*S || ParentRow(q,S))) continue;
        const bool side = !slots && q.x0 < 320*S;
        float x0 = (slots ? 530.f : side ? 85.f : 340.f)*S;
        float x1 = slots ? W-118*S : (side ? 340.f : 935.f)*S;
        float cy = (q.y0+q.y1)*0.5f, hh = std::min(16.f*S, (q.y1-q.y0)*0.5f);
        if (slotN) {
            const int row = SlotIndex(q.y0,S);
            if (row < 0) continue;
            x0=31*S; x1=W-31*S; cy=SlotCenter(row,S); hh=0.5f*slotPitch-S;
        } else if (singlePlugin) {
            x0=31*S; x1=972*S;
            cy=(side ? 247.f : 315.f)*S; hh=33*S;
        }
        PgRcAdd(x0,cy-hh,x1,cy+hh,0xF5FFFFFF,0xC8FFFFFF,true);
        g_pfPillDone = true;
        g_pfPillY0 = q.y0;
        g_pfPillY1 = q.y1;
        break;
    }
    PlaceSliders(S);
}

// Read the label column before positioning values, switches or rectangles.
static void Layout(float S)
{
    g_setLabN = 0;
    g_pfPillDone = false;
    int selected = -1;
    DWORD alpha = 0;
    float height = 0.f;
    for (int i = 0; i < g_ptN; ++i) {
        const PtG& q = g_ptG[i];
        if (q.x0 >= 500*S || q.x0 < 4 || q.y1-q.y0 < 8*S) continue;
        int row = 0;
        while (row < g_setRowN && fabsf(g_setRowY[row]-q.y0) > 2.f) ++row;
        if (row == g_setRowN) continue;
        if (Highlight(q.c) && (q.c>>24) > alpha) {
            selected = row;
            alpha = q.c>>24;
            height = q.y1-q.y0;
        }
        if (g_setLabN >= 48 || SetLabelAt(q.y0)) continue;
        const int k = g_setLabN++;
        g_setLabY[k] = q.y0;
        char* text = g_setLabS[k];
        int n = 0;
        float edge = q.x0;
        for (int j=i; j<g_ptN && n<46; ++j) {
            const PtG& b = g_ptG[j];
            const float gap = b.x0-edge, h = q.y1-q.y0;
            if (fabsf(b.y0-q.y0)>1.f || b.c!=q.c || gap < -0.4f*h || gap >= 0.45f*h) break;
            if (gap > 0.12f*h) text[n++]=' ';
            text[n++]=b.ch;
            edge=b.x1;
        }
        text[n]=0;
    }

    if (SetSpreadNow()) {
        // FF may replace the entire list on host 8 without changing id.
        static int previous = -1;
        static char firstLabel[48] = {};
        const char* label = SetLabelAt(g_setTop);
        if (previous != frameId || !label || strcmp(label,firstLabel)) {
            previous = frameId;
            strcpy(firstLabel,label ? label : "");
            g_setScroll = 0.f;
        }
        const int visible = std::max(1,1+(int)floorf(((SET_CUT-20.f)*S-g_setTop-height*0.5f)/g_setPitch));
        const int limit = std::max(0,g_setRowN-visible);
        int first = (int)std::lround(g_setScroll/g_setPitch);
        if (selected < 0) first = 0;
        else if (selected < first+1) first = selected-1;
        else if (selected >= first+visible-1) first = selected+2-visible;
        g_setScroll = std::max(0,std::min(limit,first))*g_setPitch;
        g_setMax = limit*g_setPitch;
    } else g_setScroll = g_setMax = 0.f;

    if (selected >= 0 && alpha > 0x80) {
        const float row = g_setRowY[selected];
        const bool spread = SetSpreadNow();
        const float cy = SetY(row)+height*0.5f;
        const float hh = spread ? 0.5f*g_setPitch-S : 0.5f*height-S;
        const float l = spread ? 31*S : 113*S;
        PgRcAdd(l,cy-hh,600*S,cy+hh,0xF5FFFFFF,0xF5FFFFFF,true);
        PgRcAdd(600*S,cy-hh,972*S,cy+hh,0xF5FFFFFF,0x40FFFFFF,true);
        g_pfPillDone = true;
        g_pfPillY0 = row;
        g_pfPillY1 = row+height;
    }
    PlaceSliders(S);
}

// A flat strip sourced from four vertices of a triangle-list glyph
// has only THREE corners (the other triangle is degenerate). MF2 shows
// both halves, at the native font pitch, before Present draws our text.
// Reject only a solid black half-glyph. Keep whole quads and cursors.
static bool HalfGlyph(const PfV* q, int n, float S)
{
    float l=q[0].x, r=l, t=q[0].y, b=t;
    for (int i=0; i<n; ++i) {
        if (q[i].c != 0xFF000000) return false;
        l=std::min(l,q[i].x); r=std::max(r,q[i].x);
        t=std::min(t,q[i].y); b=std::max(b,q[i].y);
    }
    if (t < 205*S || b > 880*S || b-t < 20*S || b-t > 38*S ||
        r-l < 3*S || r-l > 34*S) return false;
    unsigned mask=0;
    for (int i=0; i<n; ++i) {
        if ((q[i].x!=l && q[i].x!=r) || (q[i].y!=t && q[i].y!=b)) return false;
        mask |= 1u << ((q[i].x==r ? 1 : 0) + (q[i].y==b ? 2 : 0));
    }
    // Top right (1|2|8) or bottom left (1|4|8), as in MF2.
    if (mask != 11 && mask != 13) return false;
    static int logged=0;
    if (logged<8) {
        ++logged;
        Log("pause: discarded black half-glyph id %d at %.1f %.1f, %.1f x %.1f (%d vertices)",frameId,l,t,r-l,b-t,n);
    }
    return true;
}

static bool ShortDraw(IDirect3DDevice9* d, D3DPRIMITIVETYPE t, UINT sv, UINT pc, bool flat)
{
    if (pc < 1 || pc > 2 || (t != D3DPT_TRIANGLELIST && t != D3DPT_TRIANGLESTRIP && t != D3DPT_TRIANGLEFAN)) return false;
    IDirect3DVertexBuffer9* vb = nullptr;
    UINT off=0, stride=0;
    if (FAILED(d->GetStreamSource(0,&vb,&off,&stride)) || !vb) return false;
    const UINT n = t == D3DPT_TRIANGLELIST ? pc*3 : pc+2;
    void* data = nullptr;
    bool skip = false;
    if (stride == sizeof(PfV) && SUCCEEDED(vb->Lock(off+sv*stride,n*stride,&data,D3DLOCK_READONLY|D3DLOCK_NOOVERWRITE))) {
        PfV q[6];
        if (data) memcpy(q,data,n*stride);
        vb->Unlock();
        D3DVIEWPORT9 vp = {};
        if (data && SUCCEEDED(d->GetViewport(&vp)) && vp.Height)
            skip = (flat && PageFill(q,n,vp)) || (g_pageGlyphGuard && g_mbTab >= 3 && HalfGlyph(q,n,vp.Height/1080.f));
    }
    vb->Release();
    return skip;
}

// Flat replacements that must remain at the original draw site also
// need the depth test off. Callers restore stream zero after DPUP.
static void Flat(IDirect3DDevice9* d, D3DPRIMITIVETYPE type, UINT pc, const PfV* v, UINT stride)
{
    DWORD test=0, write=0;
    if (g_stablePages) {
        d->GetRenderState(D3DRS_ZENABLE,&test);
        d->GetRenderState(D3DRS_ZWRITEENABLE,&write);
        if (test) d->SetRenderState(D3DRS_ZENABLE,FALSE);
        if (write) d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);
    }
    if (DPUP_og) DPUP_og(d,type,pc,v,stride);
    else d->DrawPrimitiveUP(type,pc,v,stride); // DP can be hooked even if DPUP creation failed
    if (g_stablePages) d->SetStreamSource(0,nullptr,0,0);
    if (write) d->SetRenderState(D3DRS_ZWRITEENABLE,write);
    if (test) d->SetRenderState(D3DRS_ZENABLE,test);
}

static void NativeRows(IDirect3DDevice9* d, float S)
{
    g_setK = 1.f;
    g_setRowN = g_setLabN = 0;
    g_setScroll = g_setMax = 0.f;
    g_pfPillDone = false;
    static Batch b;
    b.v.clear();
    g_pgRcN = 0; // a captured stats pill would be at its spread position
    PlaceSliders(S);
    Pieces(b);
    d->SetTexture(0,g_uiTex); UiSampler(d); Flush(d,b);
    if (!atlas) return;
    for (int i=0; i<g_ptN; ++i) {
        const PtG& q = g_ptG[i];
        if (q.y0 < 205*S || q.y0 > 872*S || q.x0 < 4.f) continue;
        const UIRect& uv = glyphUV[i];
        const DWORD c = q.c;
        V p[4] = {{q.x0,q.y0,0,1,c,uv.u0,uv.v0,0,0},{q.x1,q.y0,0,1,c,uv.u1,uv.v0,0,0},
                  {q.x1,q.y1,0,1,c,uv.u1,uv.v1,0,0},{q.x0,q.y1,0,1,c,uv.u0,uv.v1,0,0}};
        b.FanN(p,4,false);
    }
    d->SetTexture(0,atlas); UiSampler(d); Flush(d,b);
    d->SetTexture(0,g_uiTex); UiSampler(d);
}
} // namespace PausePages
