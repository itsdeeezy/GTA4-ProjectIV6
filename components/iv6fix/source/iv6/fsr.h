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
    constexpr const char* Rays = "UPSCALING.RayTracing";      // 0 off, 1 lamp shadows, 2 full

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

    inline int Read(const wchar_t* key, int most)
    {
        auto value = static_cast<int>(GetPrivateProfileIntW(L"Winter", key, 0, File().c_str()));
        return value < 0 || value > most ? 0 : value;
    }

    inline void Write(const wchar_t* key, int most, int value)
    {
        wchar_t text[2] = { static_cast<wchar_t>(L'0' + value), 0 };
        if (value >= 0 && value <= most && Read(key, most) != value)
            WritePrivateProfileStringW(L"Winter", key, text, File().c_str());
    }

    // True when the file was changed since the last call: by us, another menu or the launcher
    inline bool Changed()
    {
        static FILETIME seen{};
        static DWORD asked = 0;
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
