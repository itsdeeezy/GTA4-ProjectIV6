#pragma once
#include <windows.h>
#include <cmath>

namespace IV6Amd {
// VIWinter/VIWinter.ini, section [Winter]. Written by the game's Graphics page, by
// Options > IV6 Mods and by the launcher. Read again while the game runs.
struct Options {
    // FSRMode: 0 off, 1 native AA, 2 quality, 3 balanced, 4 performance.
    // From 2 on the game really draws the scene smaller (FsrScale.h).
    int mode = 0;
    int frameGen = 0;  // FSRFrameGeneration: generated frames between two real ones, 1 to 3. More than one only with DLSS
    int rays = 0;      // RayTracing: 1 = every lamp throws real shadows, 2 = and what glows lights its surroundings, 3 = whole paths of light
    bool sky = false;  // Sky: clouds, air and weather of our own (needs LivingWater.asi, which knows the weather)
    bool paint = true; // CarPaint: lacquer, flakes and traced reflections on cars (with RayTracing 2 or 3)
    int dlss = 0;      // Upscaler: 0 = AMD FSR, 1 = NVIDIA DLSS where the card has it
    int filter = 0;    // TextureFilter: 0 the game's own, 1 to 4 = 2x, 4x, 8x, 16x anisotropic
    float ratio() const {
        static const float by[] = {1.f, 1.f, 1.5f, 1.7f, 2.f};
        return by[mode];
    }
    unsigned size(unsigned full) const { return mode < 2 ? full : unsigned(std::lround(full / ratio())); }
    bool operator==(const Options& o) const { return mode == o.mode && frameGen == o.frameGen && rays == o.rays && dlss == o.dlss && sky == o.sky && paint == o.paint && filter == o.filter; }
};

inline Options read(const wchar_t* ini) {
    if (!ini || !*ini) return {};
    Options o;
    o.mode = (int)GetPrivateProfileIntW(L"Winter", L"FSRMode", 0, ini);
    if (o.mode < 0 || o.mode > 4) o.mode = 0;
    o.frameGen = (int)GetPrivateProfileIntW(L"Winter", L"FSRFrameGeneration", 0, ini);
    if (o.frameGen < 0 || o.frameGen > 3) o.frameGen = 0;
    o.rays = (int)GetPrivateProfileIntW(L"Winter", L"RayTracing", 0, ini);
    if (o.rays < 0 || o.rays > 3) o.rays = 0;
    o.sky = GetPrivateProfileIntW(L"Winter", L"Sky", 0, ini) != 0;
    o.paint = GetPrivateProfileIntW(L"Winter", L"CarPaint", 1, ini) != 0;
    o.dlss = GetPrivateProfileIntW(L"Winter", L"Upscaler", 0, ini) == 1;
    o.filter = (int)GetPrivateProfileIntW(L"Winter", L"TextureFilter", 4, ini);
    if (o.filter < 0 || o.filter > 4) o.filter = 4;
    // What the rays add comes after the game has smoothed its edges. Without an upscaler every outline of it would show steps,
    // so the finished picture gets native anti-aliasing at full size: DLAA on a GeForce RTX, FSR on the others.
    // RayEdges=0 leaves it out, for those who want the bare picture.
    if (o.rays && !o.mode && GetPrivateProfileIntW(L"Winter", L"RayEdges", 1, ini)) { o.mode = 1; o.dlss = 1; }
    return o;
}

// Looks at the file's time twice a second. Both settings can be changed in the middle of a game.
struct OptionFile {
    wchar_t path[1024]{};
    FILETIME seen{};
    DWORD at = 0;
    Options now;
    bool poll() {
        const DWORD t = GetTickCount();
        if (!path[0] || (at && t - at < 500)) return false;
        at = t ? t : 1;
        WIN32_FILE_ATTRIBUTE_DATA a{};
        if (!GetFileAttributesExW(path, GetFileExInfoStandard, &a) || !CompareFileTime(&a.ftLastWriteTime, &seen)) return false;
        seen = a.ftLastWriteTime;
        const Options next = read(path);
        if (next == now) return false;
        now = next;
        return true;
    }
};
} // namespace IV6Amd
