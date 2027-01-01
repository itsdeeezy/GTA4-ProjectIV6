#include "log.hpp"

#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <share.h>
#include <mutex>

namespace lw::log
{
	namespace
	{
		std::mutex g_mutex;
		FILE* g_file = nullptr;
	}

	void open(const std::wstring& dir)
	{
		std::lock_guard lock(g_mutex);
		if (g_file) {
			return;
		}

		const std::wstring path = dir + L"\\LivingWater.log";
		g_file = _wfsopen(path.c_str(), L"wt", _SH_DENYWR); // others may read along
	}

	void write(const char* fmt, ...)
	{
		char text[1024];
		va_list args;
		va_start(args, fmt);
		vsnprintf(text, sizeof(text), fmt, args);
		va_end(args);

		SYSTEMTIME t;
		GetLocalTime(&t);

		std::lock_guard lock(g_mutex);
		if (!g_file) {
			return;
		}

		fprintf(g_file, "[%02u:%02u:%02u.%03u] %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, text);
		fflush(g_file);
	}
}
