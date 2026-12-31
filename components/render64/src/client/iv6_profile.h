#pragma once
// IV6: where does the thread that draws spend its time? Off unless the file iv6_profile.flag lies in the game's folder.
// About 1000 times a second the thread is stopped for a moment and its instruction address noted; the list goes to IV6_Logs\bridge_profile.txt.
#include <windows.h>
#include <timeapi.h>
#include <algorithm>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>
#pragma comment(lib, "winmm.lib")

namespace iv6_profile {
  struct Target { HANDLE thread = nullptr; DWORD id = 0; const char* name = ""; std::unordered_map<uint32_t, uint32_t> where, from; uint32_t samples = 0; ULONGLONG cpu0 = 0; };
  inline Target g_targets[2];
  inline HMODULE g_self = nullptr;

  inline ULONGLONG cpu(HANDLE t) {
    FILETIME a, b, k, u;
    if (!GetThreadTimes(t, &a, &b, &k, &u)) return 0;
    return (((ULONGLONG) k.dwHighDateTime << 32) | k.dwLowDateTime) + (((ULONGLONG) u.dwHighDateTime << 32) | u.dwLowDateTime);
  }

  inline std::string place(uint32_t ip) {
    HMODULE m = nullptr;
    char path[MAX_PATH] = "?", text[400];
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR) (uintptr_t) ip, &m);
    if (m) GetModuleFileNameA(m, path, MAX_PATH);
    const char* leaf = strrchr(path, '\\');
    _snprintf_s(text, _TRUNCATE, "%s+0x%X", leaf ? leaf + 1 : path, ip - (uint32_t) (uintptr_t) m);
    return text;
  }

  inline void write(const std::string& file, double seconds) {
    FILE* f = nullptr;
    if (fopen_s(&f, file.c_str(), "a") || !f) return;
    for (auto& t : g_targets) {
      if (!t.thread || !t.samples) continue;
      const ULONGLONG c = cpu(t.thread);
      fprintf(f, "THREAD %s id %lu samples %u seconds %.1f busy %.1f%%\n", t.name, t.id, t.samples, seconds, (c - t.cpu0) / 1e5 / seconds);
      t.cpu0 = c;
      for (int k = 0; k < 2; k++) {
        auto& map = k ? t.from : t.where;
        std::vector<std::pair<uint32_t, uint32_t>> v(map.begin(), map.end());
        std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second > b.second; });
        for (size_t i = 0; i < v.size() && i < 6000; i++) fprintf(f, "%s %u %s\n", k ? "F" : "E", v[i].second, place(v[i].first).c_str());
        map.clear();
      }
      t.samples = 0;
    }
    fclose(f);
  }

  inline DWORD WINAPI run(void*) {
    char exe[MAX_PATH] = "";
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::string dir(exe);
    dir = dir.substr(0, dir.find_last_of('\\') + 1) + "IV6_Logs";
    CreateDirectoryA(dir.c_str(), nullptr);
    const std::string file = dir + "\\bridge_profile.txt";
    const uint32_t lo = (uint32_t) (uintptr_t) g_self;
    const uint32_t hi = lo + ((IMAGE_NT_HEADERS*) ((uint8_t*) g_self + ((IMAGE_DOS_HEADER*) g_self)->e_lfanew))->OptionalHeader.SizeOfImage;
    timeBeginPeriod(1);
    ULONGLONG t0 = GetTickCount64();
    for (auto& t : g_targets) if (t.thread) t.cpu0 = cpu(t.thread);
    for (;;) {
      Sleep(1);
      for (auto& t : g_targets) {
        if (!t.thread) continue;
        CONTEXT c = {};
        c.ContextFlags = CONTEXT_CONTROL;
        uint32_t stack[96] = {};
        bool ok = false;
        if (SuspendThread(t.thread) != (DWORD) -1) {   // nothing between here and ResumeThread may allocate or take a lock
          ok = GetThreadContext(t.thread, &c) != 0;
          if (ok) { SIZE_T got = 0; ReadProcessMemory(GetCurrentProcess(), (void*) (uintptr_t) c.Esp, stack, sizeof stack, &got); }
          ResumeThread(t.thread);
        }
        if (!ok) continue;
        t.samples++;
        t.where[(uint32_t) c.Eip]++;
        if ((uint32_t) c.Eip < lo || (uint32_t) c.Eip >= hi) {   // outside the bridge: called from it?
          for (const uint32_t v : stack) if (v >= lo && v < hi) { t.from[v]++; break; }
        }
      }
      const ULONGLONG now = GetTickCount64();
      if (now - t0 > 15000) { write(file, (now - t0) / 1000.0); t0 = GetTickCount64(); }
    }
  }

  inline void onPresent() {
    static bool s_asked = false;
    if (s_asked) return;
    s_asked = true;
    char exe[MAX_PATH] = "";
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::string flag(exe);
    flag = flag.substr(0, flag.find_last_of('\\') + 1) + "iv6_profile.flag";
    if (GetFileAttributesA(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR) &onPresent, &g_self);
    g_targets[0].id = GetCurrentThreadId();
    g_targets[0].name = "present";
    DWORD other = 0;
    EnumWindows([](HWND w, LPARAM p) -> BOOL {
      DWORD pid = 0;
      const DWORD tid = GetWindowThreadProcessId(w, &pid);
      if (pid == GetCurrentProcessId() && IsWindowVisible(w)) { *(DWORD*) p = tid; return FALSE; }
      return TRUE;
    }, (LPARAM) &other);
    if (other && other != g_targets[0].id) { g_targets[1].id = other; g_targets[1].name = "window"; }
    for (auto& t : g_targets) if (t.id) t.thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, t.id);
    CloseHandle(CreateThread(nullptr, 0, run, nullptr, 0, nullptr));
  }
}
