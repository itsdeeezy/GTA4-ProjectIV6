// Two fixes in one game would patch the same places twice. Parts of the fix change the game while the plug-in is still
// being loaded (constructors of global objects), so this is decided before any of them: a C initializer (.CRT$XI?) that
// returns something else than 0 ends the loading with ERROR_DLL_INIT_FAILED, which the ASI loader takes as "wants no
// part in this" without a message. iv6.ixx asks again when the plug-in is started.
//
// Only Win32 here: nothing of the plug-in's own C++ exists yet.
#include <windows.h>
#include <psapi.h>
#include <cstring>
#include "aside.h"

namespace
{
    wchar_t folder[MAX_PATH * 2];   // of this plug-in, with the last backslash
    wchar_t game[MAX_PATH * 2];

    bool FolderOf(HMODULE module, wchar_t* path)
    {
        auto length = GetModuleFileNameW(module, path, MAX_PATH);
        while (length && path[length - 1] != L'\\')
            length--;
        path[length] = 0;
        return length != 0;
    }

    void Say(const wchar_t* path)
    {
        wchar_t file[MAX_PATH * 2];
        lstrcpyW(file, folder);
        lstrcatW(file, L"IV6Fix.log");
        auto handle = CreateFileW(file, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE)
            return;
        char text[MAX_PATH * 4 + 200] = "IV6 Fix: another FusionFix is here: ";
        auto length = lstrlenA(text);
        length += WideCharToMultiByte(CP_UTF8, 0, path, -1, text + length, MAX_PATH * 4, nullptr, nullptr) - 1;
        lstrcpyA(text + length, ". Two of them would change the same places, so this one is not loaded\r\n");
        DWORD written = 0;
        WriteFile(handle, text, lstrlenA(text), &written, nullptr);
        CloseHandle(handle);
    }

    // A FusionFix by its exports, whatever its file is called. Our stand-in under the old file name has none of them.
    bool FileIsFusionFix(const wchar_t* path)
    {
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES)
            return false;
        auto image = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);   // read only, none of its code runs
        if (!image)
            return false;
        bool found = false;
        auto base = reinterpret_cast<const BYTE*>(reinterpret_cast<ULONG_PTR>(image) & ~ULONG_PTR(3));
        auto nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
        auto& entry = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        if (nt->FileHeader.Machine == IMAGE_FILE_MACHINE_I386 && entry.VirtualAddress)
        {
            auto exports = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + entry.VirtualAddress);
            auto names = reinterpret_cast<const DWORD*>(base + exports->AddressOfNames);
            for (DWORD i = 0; i < exports->NumberOfNames && !found; i++)
            {
                auto name = reinterpret_cast<const char*>(base + names[i]);
                found = !strcmp(name, "ToggleSnow") || !strcmp(name, "InitializeASI");
            }
        }
        FreeLibrary(image);
        return found;
    }
}

bool IV6AnotherFix(wchar_t* where)
{
    static HMODULE modules[1024];
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&IV6AnotherFix), &self);
    if (!self || !FolderOf(self, folder) || !FolderOf(nullptr, game))
        return false;

    DWORD bytes = 0;
    if (K32EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &bytes))
    {
        for (DWORD i = 0; i < min(bytes, DWORD(sizeof(modules))) / sizeof(HMODULE); i++)
        {
            if (modules[i] != self && GetProcAddress(modules[i], "IsSnowEnabled") && GetProcAddress(modules[i], "ToggleSnow"))
            {
                where[0] = 0;
                GetModuleFileNameW(modules[i], where, MAX_PATH);
                return true;
            }
        }
    }

    // The loader may bring it only after us
    const wchar_t* places[] = { L"", L"plugins\\", L"scripts\\" };
    for (auto place : places)
    {
        lstrcpyW(where, game);
        lstrcatW(where, place);
        lstrcatW(where, L"GTAIV.EFLC.FusionFix.asi");
        if (FileIsFusionFix(where))
            return true;
    }
    return false;
}

static int __cdecl StandAside()
{
    static wchar_t path[MAX_PATH * 2];
    if (!IV6AnotherFix(path))
        return 0;
    Say(path);
    return 1;
}

#pragma section(".CRT$XIU", long, read)
extern "C" __declspec(allocate(".CRT$XIU")) int(__cdecl* const IV6_StandAside)() = StandAside;
#pragma comment(linker, "/include:_IV6_StandAside")
