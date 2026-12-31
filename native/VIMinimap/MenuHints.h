#pragma once

// FusionFix MenuDraw -> next pause Present. Never infer a page or a row from the glyphs.
// The sender lends UTF-16 strings only during the call. All D3D work stays at Present.
namespace MenuHints {
constexpr int height = 640;
struct Panel {
    std::wstring title, body, note;
    std::vector<DWORD> pixels;
    int used = 0, noteTop = 0;
};
static std::mutex lock;
static DWORD readyAt = 0;
static bool hints = false, controls = false, opened = false, categoryFocus = false;
static int width = 0, host = -1, owner = -1, pageId = -1, lastPage = -1;
static float column = 0;
static std::shared_ptr<Panel> cached, pending, active, uploaded;
static IDirect3DTexture9* texture = nullptr;

static std::wstring plain(const std::wstring& text)
{
    std::wstring result;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'~' && i + 2 < text.size() && text[i+2] == L'~') {
            const wchar_t code = text[i+1];
            if (code == L'n' || code == L'N') result += L'\n';
            else if (!wcschr(L"rgybwpsohRGYBWPSOH", code)) { result += text[i]; continue; }
            i += 2;
        } else result += text[i];
    }
    return result;
}

// GLY2/3 only contain ASCII. Measure with the same Unicode fonts and break rules
// used for drawing. DT_EDITCONTROL also wraps tokens longer than a whole line.
static bool raster(Panel& p)
{
    std::wstring line[] = { plain(p.title), plain(p.body), plain(p.note) };
    if (line[1].empty() && line[2].empty()) return false;
    CharUpperBuffW(line[0].data(), (DWORD)line[0].size());
    p.pixels.resize(width * height);
    BITMAPINFO bi = {};
    bi.bmiHeader = { sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB };
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return false;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bm) { DeleteDC(dc); return false; }
    HGDIOBJ prior = SelectObject(dc, bm);
    SetTextColor(dc, RGB(255,255,255));
    SetBkMode(dc, TRANSPARENT);
    const UINT flags = DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX;
    int rule = 0;
    for (int px = 29; px >= 4; --px) {
        int y = 0;
        HFONT fonts[3] = {};
        RECT box[3] = {};
        bool fits = true;
        for (int i = 0; i < 3 && fits; ++i) {
            if (line[i].empty()) continue;
            bool japanese = false;
            for (wchar_t ch : line[i]) if (ch >= 0x3000 && ch <= 0x9fff) { japanese = true; break; }
            fonts[i] = CreateFontW(-(i ? px : px + 5), 0, 0, 0, i ? FW_NORMAL : FW_BOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
                japanese ? L"Yu Gothic UI" : i ? L"Segoe UI" : L"Bahnschrift Condensed");
            if (!fonts[i]) { fits = false; break; }
            if (i == 2 && !line[1].empty()) y += 12;
            auto old = SelectObject(dc, fonts[i]);
            RECT size = { 0, 0, width - 8, 0 };
            int h = DrawTextW(dc, line[i].c_str(), -1, &size, flags | DT_CALCRECT);
            SelectObject(dc, old);
            box[i] = { 4, y, width - 4, y + h + 1 };
            y += h;
            if (!i) { rule = y + 5; y += 21; }
            fits = h > 0 && size.right <= width - 8 && y + 2 <= height;
        }
        if (fits) {
            memset(bits, 0, p.pixels.size() * sizeof(DWORD));
            for (int i = 0; i < 3; ++i) if (fonts[i]) {
                auto old = SelectObject(dc, fonts[i]);
                if (!DrawTextW(dc, line[i].c_str(), -1, &box[i], flags)) fits = false;
                SelectObject(dc, old);
            }
            GdiFlush();
            p.used = y + 2;
            p.noteTop = fonts[2] ? box[2].top : p.used;
        }
        for (auto font : fonts) if (font) DeleteObject(font);
        if (fits) break;
        p.used = 0;
    }
    // White-on-black coverage becomes straight alpha. Tint the note at draw time.
    for (int i = 0; i < width * p.used; ++i)
        p.pixels[i] = (((DWORD*)bits)[i] << 24) | 0x00ffffff;
    if (p.used && rule) std::fill_n(p.pixels.data() + rule * width, width * 2, 0x73ffd6ec);
    SelectObject(dc, prior);
    DeleteObject(bm);
    DeleteDC(dc);
    return p.used != 0;
}

static bool live() { return readyAt && GetTickCount() - readyAt <= 250; }
static bool settings(int id) {
    return id == 0 || id == 5 || id == 7 || id == 8 || id == 49 ||
           ((id == 71 || id == 72) && MenuTabOfId(id) == 3);
}
static void release()
{
    std::lock_guard<std::mutex> guard(lock);
    readyAt = 0;
    host = owner = lastPage = -1;
    cached.reset(); pending.reset(); active.reset(); uploaded.reset();
    if (texture) { texture->Release(); texture = nullptr; }
}

static void layout(float W, float S)
{
    // A page hosted on Display can open while Display is scrolled several rows.
    // Its recorded bar already has that offset baked in. Undo it with the text.
    opened = pageId >= 256 && pageId != lastPage;
    lastPage = pageId;
    if (!SetSpreadNow()) return;
    const float split = column * W + (SET_DXL - 10.f) * S;
    for (int k = 0; k < g_pgRcN; ++k) {
        auto& r = g_pgRc[k];
        if (opened) { r.y0 += g_setScroll; r.y1 += g_setScroll; }
        // Plugins shows its categories and their settings side by side. Keep
        // the white selection in the focused column, leaving the preview readable.
        if (!r.bar || column <= 0 || split <= 31*S || split >= 600*S) continue;
        if (categoryFocus) {
            r.x0 = std::min(r.x0, split);
            r.x1 = std::min(r.x1, split);
            if (r.x0 < split) r.x0 = 10*S; // include the category arrow
        } else r.x0 = std::max(r.x0, split);
    }
    if (opened) g_setScroll = 0.f;
}

// Consume once, including on a page mismatch. Mouse Back also needs the
// logical page on Display. The physical id still guards every input pulse.
static int begin(IDirect3DDevice9* dev, int id, int tab, float W, float S)
{
    static const bool show = IniF("Pause", "MenuHints", 1) > .5f;
    static const bool titles = IniF("Pause", "MenuHeadings", 1) > .5f;
    static const bool columns = IniF("Pause", "MenuLayout", 1) > .5f;
    static const bool back = IniF("Pause", "ControlsReturn", 1) > .5f;
    int w = std::min(1024, int((.965f * W - std::max(.615f * W, 1008.f * S)) / S));
    if (w != width) release();
    if (show && !texture && w >= 160 && g_mbTex) {
        if (FAILED(Raw::of(dev)->CreateTexture(w, height, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8,
                    D3DPOOL_DEFAULT, &texture, nullptr))) texture = nullptr;
    }
    std::lock_guard<std::mutex> guard(lock);
    width = w;
    hints = show && texture && g_mbTex;
    controls = back;
    active.reset();
    opened = false;
    const bool matched = host == id && live();
    MenuMouse::displayHint(id, matched ? pageId : -1, owner, column > 0 && !categoryFocus);
    if (matched) {
        active.swap(pending);
        if (titles && id == 8 && owner >= 3 && owner <= 7) tab = owner;
        if (columns) layout(W, S);
    } else if (id != 8) lastPage = -1;
    readyAt = GetTickCount();
    pending.reset();
    host = owner = -1;
    return tab;
}

// Plain letters go into the page's own panel and faces (PageTextDraw). True = that panel shows this text now.
static bool own = false;
static bool ascii(std::string& body, std::string& note)
{
    own = false;
    if (!active) return false;
    std::string out[2]; int i = 0;
    for (const std::wstring& w : { plain(active->body), plain(active->note) }) {
        for (wchar_t c : w) {
            if (c == 0x2019 || c == 0x2018) c = L'\''; else if (c == 0x2013 || c == 0x2014) c = L'-'; else if (c == L'\r') continue;
            if (c != L'\n' && (c < 32 || c > 126)) return false;
            out[i] += (char)c;
        }
        ++i;
    }
    if (out[0].empty() && out[1].empty()) return false;
    body.swap(out[0]); note.swap(out[1]);
    return own = true;
}

static void draw(IDirect3DDevice9* dev, float W, float S)
{
    const bool shown = own; own = false;
    if (shown || !active || !texture) return;
    if (uploaded != active) {
        D3DLOCKED_RECT lr = {};
        if (FAILED(texture->LockRect(0, &lr, nullptr, D3DLOCK_DISCARD))) { release(); return; }
        for (int y = 0; y < active->used; ++y)
            memcpy((BYTE*)lr.pBits + y * lr.Pitch, active->pixels.data() + y * width, width * sizeof(DWORD));
        if (FAILED(texture->UnlockRect(0))) { release(); return; }
        uploaded = active;
    }
    const float x = std::max(.615f * W, 1008.f * S) - .5f, r = x + width * S;
    static Batch batch;
    auto strip = [&](int from, int to, DWORD c) {
        if (from >= to) return;
        float y = (223 + from) * S - .5f, b = (223 + to) * S - .5f;
        float v = float(from) / height, t = float(to) / height;
        V q[4] = { {x,y,0,1,c,0,v}, {r,y,0,1,c,1,v}, {r,b,0,1,c,1,t}, {x,b,0,1,c,0,t} };
        batch.FanN(q, 4, false);
    };
    strip(0, active->noteTop, RGBA(246,244,252,.97f));
    strip(active->noteTop, active->used, Acc(.55f, 1.f));
    dev->SetTexture(0, texture); UiSampler(dev); Flush(dev, batch);
    dev->SetTexture(0, g_uiTex); UiSampler(dev);
}
}

extern "C" __declspec(dllexport) int __cdecl IV6MenuHintV1(int page, int root, int logical, int row, float split, int focus,
    const wchar_t* title, const wchar_t* body, const wchar_t* note)
{
    using namespace MenuHints;
    if (!settings(page)) return 0;
    try {
        std::lock_guard<std::mutex> guard(lock);
        pending.reset();
        if (!live()) return 0;
        host = page;
        owner = MenuTabOfId(root);
        pageId = logical;
        column = split;
        categoryFocus = focus != 0;
        if (!hints || row < 0 || !title || !body || !note) return 0;
        if (!cached || cached->title != title || cached->body != body || cached->note != note) {
            auto panel = std::make_shared<Panel>();
            panel->title = title; panel->body = body; panel->note = note;
            if (!raster(*panel)) return 0;
            cached = std::move(panel);
        }
        pending = cached;
        return 1;
    } catch (...) { return 0; }
}

extern "C" __declspec(dllexport) int __cdecl IV6ControlsReturnV1()
{
    std::lock_guard<std::mutex> guard(MenuHints::lock);
    return MenuHints::controls && MenuHints::live();
}
