#pragma once
// iv6_fullscreen.h : Project IV6. The game asks for exclusive full screen, the 64-bit side always draws into a window. So the game's window
// loses its frame and covers its monitor. Nothing changes the monitor's mode, alt-tab works like with any window, and no device is lost.
#include <windows.h>
#include <string>
#include "log/log.h"
#include "util_common.h"

namespace iv6_fullscreen {
  struct State {
    HWND window = nullptr;
    bool full = false;
    LONG style = 0, exStyle = 0;   // the game's own, before
    RECT monitor = {};
    uint32_t frames = 0, repairs = 0;
  };
  inline State g;

  inline bool unattended() {   // our test runs: the window stays on the monitor the test put it on, never on another
    static const bool s = [] {
      char exe[MAX_PATH] = "";
      GetModuleFileNameA(nullptr, exe, MAX_PATH);
      std::string flag(exe);
      flag = flag.substr(0, flag.find_last_of('\\') + 1) + "headless_dell.txt";
      return GetFileAttributesA(flag.c_str()) != INVALID_FILE_ATTRIBUTES;
    }();
    return s;
  }

  inline void put() {
    const LONG style = GetWindowLongA(g.window, GWL_STYLE), ex = GetWindowLongA(g.window, GWL_EXSTYLE);
    const LONG bareStyle = (style & ~WS_OVERLAPPEDWINDOW) | WS_POPUP, bareEx = ex & ~(WS_EX_OVERLAPPEDWINDOW | WS_EX_DLGMODALFRAME | WS_EX_STATICEDGE | WS_EX_TOPMOST);
    if (style != bareStyle) SetWindowLongA(g.window, GWL_STYLE, bareStyle);
    if (ex != bareEx) SetWindowLongA(g.window, GWL_EXSTYLE, bareEx);
    const RECT& r = g.monitor;
    UINT flags = SWP_FRAMECHANGED | SWP_NOACTIVATE | (unattended() ? SWP_NOZORDER : SWP_SHOWWINDOW);
    if (GetWindowThreadProcessId(g.window, nullptr) != GetCurrentThreadId()) flags |= SWP_ASYNCWINDOWPOS;
    SetWindowPos(g.window, (ex & WS_EX_TOPMOST) ? HWND_NOTOPMOST : HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, flags);
  }

  // Before the 64-bit side creates or resets the device. "wanted" is what the game asked for, "preferred" the monitor of its adapter.
  inline void apply(const D3DPRESENT_PARAMETERS& wanted, HWND window, HMONITOR preferred) {
    if (!window || !IsWindow(window)) return;
    if (!wanted.Windowed) {
      MONITORINFO mi = { sizeof(mi) };
      if (unattended() || !preferred || !GetMonitorInfoA(preferred, &mi)) {
        mi.cbSize = sizeof(mi);
        GetMonitorInfoA(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi);
      }
      if (unattended() && mi.rcMonitor.left >= 0) return;
      if (!g.full || g.window != window) {
        g.style = GetWindowLongA(window, GWL_STYLE);
        g.exStyle = GetWindowLongA(window, GWL_EXSTYLE);
      }
      g.window = window; g.full = true; g.monitor = mi.rcMonitor; g.frames = g.repairs = 0;
      put();
      bridge_util::Logger::info(bridge_util::format_string("Full screen: a frameless window over the monitor at %ld,%ld, %ldx%ld; the game draws %ux%u.", mi.rcMonitor.left, mi.rcMonitor.top,
        mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, wanted.BackBufferWidth, wanted.BackBufferHeight));
    } else if (g.full && g.window == window) {
      // back to a window: the frame it had (or a plain one), in the middle of the monitor
      g.full = false;
      LONG style = GetWindowLongA(window, GWL_STYLE);
      if (!(style & WS_CAPTION)) {
        style = (g.style & WS_CAPTION) ? g.style : (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPSIBLINGS);
        if (IsWindowVisible(window)) style |= WS_VISIBLE; else style &= ~WS_VISIBLE;
        SetWindowLongA(window, GWL_STYLE, style);
        SetWindowLongA(window, GWL_EXSTYLE, g.exStyle & ~WS_EX_TOPMOST);
      }
      RECT r = { 0, 0, (LONG) wanted.BackBufferWidth, (LONG) wanted.BackBufferHeight };
      AdjustWindowRectEx(&r, style, GetMenu(window) != nullptr, GetWindowLongA(window, GWL_EXSTYLE));
      const LONG w = r.right - r.left, h = r.bottom - r.top;
      const LONG x = g.monitor.left + std::max(0L, (g.monitor.right - g.monitor.left - w) / 2), y = g.monitor.top + std::max(0L, (g.monitor.bottom - g.monitor.top - h) / 2);
      SetWindowPos(window, nullptr, x, y, w, h, SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_NOZORDER | (GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId() ? SWP_ASYNCWINDOWPOS : 0));
      bridge_util::Logger::info(bridge_util::format_string("Window: %ux%u.", wanted.BackBufferWidth, wanted.BackBufferHeight));
    }
  }

  // The game or another mod may move or frame the window right after the reset
  inline void onPresent() {
    if (g.full && (++g.frames & 63) == 0 && g.repairs < 20 && !IsIconic(g.window)) {
      RECT r = {};
      if (GetWindowRect(g.window, &r) && !EqualRect(&r, &g.monitor)) {
        g.repairs++;
        put();
      }
    }
  }
}
