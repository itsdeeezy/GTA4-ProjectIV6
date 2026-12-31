module;

#include <common.hxx>
#include <cstdarg>
#include <atomic>
#include "iv6/iv6fix_api.h"
#include "iv6/aside.h"

export module iv6;

import common;

// IV6 Fix, what is ours and not FusionFix's: the log, the rule for two fixes in one game, the takeover of an existing
// settings file, and the numbers the interface (iv6fix_api.h) hands out. No other module is needed here, so every module
// may import it.
export namespace IV6
{
    std::atomic<uint32_t> nFlags{ 0 };

    // The last scene camera (shaders.ixx, where the constants of the logarithmic depth are set)
    std::atomic<float> fNearClip{ 0.0f };
    std::atomic<float> fFarClip{ 0.0f };

    // memory.ixx
    std::atomic<uint32_t> nFree{ 0 }, nRoom{ 0 }, nLargest{ 0 }, nBlock{ 160 };
    std::atomic<uint32_t> nCopies{ 0 };
    std::atomic<int64_t> nCopyBytes{ 0 };
    std::atomic<float> fScale{ 1.0f }, fVariety{ 1.0f };
    // Whether another plug-in moves the world's budget: -1 not asked, 0 no, 1 yes
    std::atomic<int> nOwner{ -1 };

    std::filesystem::path Folder()
    {
        static const auto folder = GetThisModulePath();
        return folder;
    }

    // plugins\IV6Fix.log: a few lines a session
    void Log(const char* format, ...)
    {
        static std::mutex lock;
        std::lock_guard guard(lock);
        static FILE* file = _wfopen((Folder() / L"IV6Fix.log").c_str(), L"w");
        if (!file)
            return;
        SYSTEMTIME now;
        GetLocalTime(&now);
        fprintf(file, "%02u:%02u:%02u.%03u ", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
        va_list args;
        va_start(args, format);
        vfprintf(file, format, args);
        va_end(args);
        fputc('\n', file);
        fflush(file);
    }

    // Two fixes in one game would patch the same places twice. Asked before the constructors already (aside.cpp), and again
    // at the start: the other one may have come in between.
    bool OtherFix(std::wstring& where)
    {
        static wchar_t path[MAX_PATH * 2];
        if (!IV6AnotherFix(path))
            return false;
        where = path;
        return true;
    }

    // The player's settings of FusionFix are kept: with no settings file of our own yet, theirs is copied (it stays).
    // Two settings of 5.1.2 and older have another name and form now; without this a player's window would come back as
    // fullscreen.
    void TakeOverSettings()
    {
        std::error_code ec;
        auto own = Folder() / GetThisModuleName().replace_extension(L".cfg");
        auto old = Folder() / L"GTAIV.EFLC.FusionFix.cfg";
        if (std::filesystem::exists(own, ec) || !std::filesystem::exists(old, ec))
            return;
        if (!CopyFileW(old.c_str(), own.c_str(), TRUE))
        {
            Log("settings: GTAIV.EFLC.FusionFix.cfg could not be copied (error %lu), defaults", GetLastError());
            return;
        }
        auto Read = [&](const wchar_t* section, const wchar_t* name) { return int(GetPrivateProfileIntW(section, name, -1, old.c_str())); };
        auto Write = [&](const wchar_t* section, const wchar_t* name, int value) { WritePrivateProfileStringW(section, name, std::to_wstring(value).c_str(), own.c_str()); };

        int mode = Read(L"MAIN", L"WindowMode"), windowed = Read(L"MAIN", L"Windowed"), borderless = Read(L"MAIN", L"BorderlessWindowed");
        if (mode < 0 && windowed >= 0)
            Write(L"MAIN", L"WindowMode", mode = !windowed ? 0 : borderless == 0 ? 1 : 2);
        int borders = Read(L"MISC", L"CutsceneBorders"), letterbox = Read(L"MISC", L"Letterbox"), pillarbox = Read(L"MISC", L"Pillarbox");
        if (borders < 0 && (letterbox >= 0 || pillarbox >= 0))
            Write(L"MISC", L"CutsceneBorders", borders = (letterbox != 0 ? 1 : 0) | (pillarbox != 0 ? 2 : 0));
        Log("settings: taken over from GTAIV.EFLC.FusionFix.cfg, the old file stays; window mode %d, cutscene borders %d", mode, borders);
    }

    // IV6's winter moves the same budget by what its own map needs (VIWinter.ini MapMemory): one hand on the valve only
    bool OtherMovesBudget()
    {
        auto owner = nOwner.load();
        if (owner >= 0)
            return owner == 1;
        if (!GetModuleHandleW(L"VIMinimap.asi"))
            return false;
        auto ini = (GetExeModulePath() / L"VIWinter" / L"VIWinter.ini").wstring();
        return GetPrivateProfileIntW(L"Winter", L"Enabled", 1, ini.c_str()) != 0 && GetPrivateProfileIntW(L"Winter", L"MapMemory", 6000, ini.c_str()) != 0 &&
            GetFileAttributesW(ini.c_str()) != INVALID_FILE_ATTRIBUTES;
    }

    std::function<std::string(std::string_view)> GetSettingText;
}

namespace
{
    uint32_t __cdecl ApiFlags() { return IV6::nFlags.load(); }

    int __cdecl ApiGetSetting(const char* id, char* out, int bytes)
    {
        if (!id || !IV6::GetSettingText)
            return 0;
        auto value = IV6::GetSettingText(id);
        if (out && bytes > 0)
        {
            auto n = std::min<size_t>(value.size(), size_t(bytes) - 1);
            memcpy(out, value.data(), n);
            out[n] = 0;
        }
        return int(value.size());
    }

    int __cdecl ApiDepth(IV6FixDepth* out)
    {
        auto nearClip = IV6::fNearClip.load(), farClip = IV6::fFarClip.load();
        if (!out || nearClip <= 0.0f || farClip <= nearClip)
            return 0;
        *out = { nearClip, farClip, 0.0f, (IV6::nFlags.load() & IV6FIX_LOG_DEPTH) ? 1u : 0u };
        return 1;
    }

    int __cdecl ApiMemory(IV6FixMemory* out)
    {
        if (!out)
            return 0;
        *out = { IV6::nFree.load(), IV6::nRoom.load(), IV6::nLargest.load(), IV6::nCopies.load(), uint32_t(IV6::nCopyBytes.load() >> 20), IV6::nBlock.load(), IV6::fScale.load(), IV6::fVariety.load() };
        return 1;
    }

    int __cdecl ApiOwnWorldBudget(int mine) { return IV6::nOwner.exchange(mine ? 1 : 0) == 1; }

    const IV6FixApi Api = { sizeof(IV6FixApi), 1, ApiFlags, ApiGetSetting, ApiDepth, ApiMemory, ApiOwnWorldBudget };
}

extern "C" __declspec(dllexport) const IV6FixApi* __cdecl IV6Fix_GetApi(uint32_t version)
{
    return version >= 1 ? &Api : nullptr;
}
