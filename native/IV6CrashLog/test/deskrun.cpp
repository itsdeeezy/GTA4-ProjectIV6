// deskrun.exe <timeoutSec> <clickAfterMs|-1> <command line...>
// Runs a program on a private, invisible desktop so no window can appear on the user's screens.
// Reports every dialog that shows up there (title + text) and presses OK after clickAfterMs.
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static HDESK g_desk;
static volatile bool g_stop;
static int g_clickAfter;

struct Seen { HWND h; DWORD first; bool clicked; };
static Seen g_seen[32]; static int g_nseen;

static BOOL CALLBACK EnumCb(HWND h, LPARAM)
{
    if (!IsWindowVisible(h)) return TRUE;
    wchar_t cls[64]; GetClassNameW(h, cls, 64);
    if (wcscmp(cls, L"#32770")) return TRUE;
    int i = 0; for (; i < g_nseen; i++) if (g_seen[i].h == h) break;
    if (i == g_nseen && g_nseen < 32) {
        wchar_t title[256] = L"", text[2048] = L"";
        DWORD_PTR r;
        SendMessageTimeoutW(h, WM_GETTEXT, 256, (LPARAM)title, SMTO_ABORTIFHUNG, 2000, &r);
        HWND st = GetDlgItem(h, 0xFFFF);
        if (st) SendMessageTimeoutW(st, WM_GETTEXT, 2048, (LPARAM)text, SMTO_ABORTIFHUNG, 2000, &r);
        DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
        LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
        printf("DIALOG pid=%lu topmost=%s title=[%ls]\nDIALOG text=[%ls]\n", pid, (ex & WS_EX_TOPMOST) ? "yes" : "no", title, text);
        fflush(stdout);
        g_seen[g_nseen].h = h; g_seen[g_nseen].first = GetTickCount(); g_seen[g_nseen].clicked = false; g_nseen++;
    } else if (i < g_nseen && !g_seen[i].clicked && g_clickAfter >= 0 && GetTickCount() - g_seen[i].first >= (DWORD)g_clickAfter) {
        HWND btn = FindWindowExW(h, NULL, L"Button", NULL);
        printf("DIALOG pressing OK after %lu ms (button %p id %d)\n", GetTickCount() - g_seen[i].first, btn, btn ? GetDlgCtrlID(btn) : -1); fflush(stdout);
        if (btn) PostMessageW(btn, BM_CLICK, 0, 0); else PostMessageW(h, WM_COMMAND, IDOK, 0);
        g_seen[i].clicked = true; g_seen[i].first = GetTickCount();
    } else if (i < g_nseen && g_seen[i].clicked && GetTickCount() - g_seen[i].first > 3000) {
        printf("DIALOG still open 3 s after OK - sending WM_CLOSE\n"); fflush(stdout);
        PostMessageW(h, WM_CLOSE, 0, 0); g_seen[i].first = GetTickCount();
    }
    return TRUE;
}

static DWORD WINAPI Watch(void*)
{
    if (!SetThreadDesktop(g_desk)) { printf("SetThreadDesktop failed %lu\n", GetLastError()); return 1; }
    while (!g_stop) { EnumDesktopWindows(g_desk, EnumCb, 0); Sleep(100); }
    return 0;
}

int wmain(int argc, wchar_t** argv)
{
    if (argc < 4) { printf("usage: deskrun <timeoutSec> <clickAfterMs|-1> <cmdline>\n"); return 2; }
    int timeout = _wtoi(argv[1]); g_clickAfter = _wtoi(argv[2]);
    // rebuild the command line from argv[3..]
    wchar_t cmd[4096] = L"";
    for (int i = 3; i < argc; i++) {
        if (i > 3) wcscat(cmd, L" ");
        bool q = wcschr(argv[i], L' ') != NULL;
        if (q) wcscat(cmd, L"\""); wcscat(cmd, argv[i]); if (q) wcscat(cmd, L"\"");
    }
    g_desk = CreateDesktopW(L"IV6CrashTestDesk", NULL, NULL, 0, GENERIC_ALL, NULL);
    if (!g_desk) { printf("CreateDesktop failed %lu\n", GetLastError()); return 3; }
    HANDLE th = CreateThread(NULL, 0, Watch, NULL, 0, NULL);

    STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
    si.lpDesktop = (LPWSTR)L"IV6CrashTestDesk";
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE), dup = NULL;
    if (DuplicateHandle(GetCurrentProcess(), out, GetCurrentProcess(), &dup, 0, TRUE, DUPLICATE_SAME_ACCESS)) {
        si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = dup; si.hStdError = dup; si.hStdInput = NULL;
    }
    if (!CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { printf("CreateProcess failed %lu\n", GetLastError()); return 4; }
    DWORD r = WaitForSingleObject(pi.hProcess, timeout * 1000);
    if (r == WAIT_TIMEOUT) { printf("TIMEOUT - killing the test process\n"); TerminateProcess(pi.hProcess, 0xDEAD); WaitForSingleObject(pi.hProcess, 5000); }
    DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code);
    Sleep(300);
    g_stop = true; WaitForSingleObject(th, 2000);
    printf("EXIT code=0x%08lX\n", code); fflush(stdout);
    CloseDesktop(g_desk);
    return 0;
}
