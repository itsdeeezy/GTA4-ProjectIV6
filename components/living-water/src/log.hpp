#pragma once
#include <string>

namespace lw::log
{
	/// opens <dir>\LivingWater.log (truncated on each start)
	void open(const std::wstring& dir);

	/// printf style, one line with a timestamp, flushed at once
	void write(const char* fmt, ...);
}
