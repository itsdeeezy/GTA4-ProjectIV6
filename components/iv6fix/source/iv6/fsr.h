// AMD FSR of Project IV6's 64-bit renderer on the game's Graphics page. The renderer and the
// other menus keep the two values in VIWinter\\VIWinter.ini, so this file only carries them
// over, in both directions, while the game runs. No file there: no rows here.
#pragma once
#include <windows.h>
#include <atomic>
#include <filesystem>

namespace IV6Fsr
{
    constexpr const char* Mode = "UPSCALING.FSR";
    constexpr const char* Generation = "UPSCALING.FrameGeneration";
    constexpr const char* Upscaler = "UPSCALING.Upscaler";    // 0 AMD FSR, 1 NVIDIA DLSS
    constexpr const char* Rays = "UPSCALING.RayTracing";      // 0 off, 1 lamp shadows, 2 full, 3 path tracing
    constexpr const char* Filter = "UPSCALING.TextureFilter"; // 0 the game's own, 1 to 4 = 2x, 4x, 8x, 16x
    constexpr const char* Preset = "UPSCALING.Preset";        // 0 custom, 1 to 5 the columns of Presets below

    inline std::atomic<int> mode{ 0 };      // 0 off, 1 native AA, 2 quality, 3 balanced, 4 performance

    inline const std::filesystem::path& Folder()
    {
        static const std::filesystem::path folder = []
        {
            wchar_t exe[MAX_PATH * 4]{};
            GetModuleFileNameW(nullptr, exe, MAX_PATH * 4);
            return std::filesystem::path(exe).parent_path();
        }();
        return folder;
    }

    inline const std::wstring& File()
    {
        static const std::wstring file = (Folder() / L"VIWinter" / L"VIWinter.ini").wstring();
        return file;
    }

    inline bool Present()
    {
        static const bool present = []
        {
            std::error_code ec;
            return std::filesystem::exists(Folder() / L"IV6Render64" / L"amd_fidelityfx_upscaler_vk.dll", ec) &&
                std::filesystem::exists(Folder() / L"0_iv6_render64.asi", ec) && std::filesystem::exists(File(), ec);
        }();
        return present;
    }

    inline int Read(const wchar_t* key, int most, int other = 0)
    {
        auto value = static_cast<int>(GetPrivateProfileIntW(L"Winter", key, other, File().c_str()));
        return value < 0 || value > most ? other : value;
    }

    inline void Write(const wchar_t* key, int most, int value)
    {
        wchar_t text[2] = { static_cast<wchar_t>(L'0' + value), 0 };
        if (value >= 0 && value <= most && Read(key, most) != value)
            WritePrivateProfileStringW(L"Winter", key, text, File().c_str());
    }

    // Everything of Project IV6 that costs frames, by the speed of the PC. The launcher has the same table (launcher/src/settings.rs).
    //                          performance, balanced, high, ultra, path tracing
    struct Line { const wchar_t* key; const wchar_t* value[5]; };
    inline constexpr Line Presets[] = {
        { L"Upscaler",      { L"1", L"1", L"1", L"1", L"1" } },
        { L"FSRMode",       { L"2", L"1", L"1", L"1", L"1" } },
        { L"RayTracing",    { L"0", L"0", L"1", L"2", L"3" } },
        { L"CarPaint",      { L"0", L"1", L"1", L"1", L"1" } },
        { L"Sky",           { L"0", L"1", L"1", L"1", L"1" } },
        { L"TextureFilter", { L"3", L"4", L"4", L"4", L"4" } },
        { L"Quality",       { L"0.55", L"1", L"1", L"1", L"1" } },
        { L"FlakeCount",    { L"0.35", L"1", L"1", L"1", L"1" } },
        { L"SnowRange",     { L"0.7", L"1", L"1", L"1", L"1" } },
    };

    inline std::atomic<int> preset{ 0 };
    inline FILETIME seen{};
    inline DWORD asked = 0;

    inline bool Holds(const Line& line, int column)
    {
        wchar_t text[16]{};
        GetPrivateProfileStringW(L"Winter", line.key, L"", text, 16, File().c_str());
        return !wcscmp(text, line.value[column]);
    }

    inline int FindPreset()
    {
        for (int column = 0; column < 5; column++)
        {
            bool all = true;
            for (auto& line : Presets)
                all = all && Holds(line, column);
            if (all)
                return column + 1;
        }
        return 0;
    }

    inline void Apply(int value)
    {
        if (value < 1 || value > 5)
            return;
        for (auto& line : Presets)
            if (!Holds(line, value - 1))
                WritePrivateProfileStringW(L"Winter", line.key, line.value[value - 1], File().c_str());
        seen = {};
        asked = 0;      // the other rows follow at once
    }

    // True when the file was changed since the last call: by us, another menu or the launcher
    inline bool Changed()
    {
        const auto now = GetTickCount();
        if (asked && now - asked < 500)
            return false;
        asked = now ? now : 1;
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (!GetFileAttributesExW(File().c_str(), GetFileExInfoStandard, &data) || !CompareFileTime(&data.ftLastWriteTime, &seen))
            return false;
        seen = data.ftLastWriteTime;
        return true;
    }
}
