#include "settings.hpp"
#include "log.hpp"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace lw::settings
{
	namespace
	{
		settings_s g_settings;

		constexpr const wchar_t* SECTION = L"LivingWater";

		constexpr const char* DEFAULT_INI =
			"; Living Water - interactive water for GTA IV (Complete Edition, 1.2.0.59)\r\n"
			"[LivingWater]\r\n"
			"; 1 = on, 0 = off (nothing is hooked)\r\n"
			"Enabled=1\r\n"
			"; strength of everything that disturbs the water: boats, cars, swimming, explosions, helicopters (0 - 4)\r\n"
			"Strength=1.0\r\n"
			"; waves driven by the game's wind: calm water on still days, a choppy harbour in a storm (1 = on, 0 = off)\r\n"
			"WindWaves=1\r\n"
			"; height multiplier of the wind waves (0 - 4)\r\n"
			"WindWaveScale=1.0\r\n";

		float read_float(const std::wstring& path, const wchar_t* key, const float def)
		{
			wchar_t buf[64] = {};
			GetPrivateProfileStringW(SECTION, key, L"", buf, 64, path.c_str());
			if (!buf[0]) {
				return def;
			}

			wchar_t* end = nullptr;
			const float v = std::wcstof(buf, &end);
			return end != buf && std::isfinite(v) ? v : def;
		}

		bool read_bool(const std::wstring& path, const wchar_t* key, const bool def) {
			return GetPrivateProfileIntW(SECTION, key, def ? 1 : 0, path.c_str()) != 0;
		}
	}

	void load(const std::wstring& dir)
	{
		const std::wstring path = dir + L"\\LivingWater.ini";

		if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
		{
			if (const HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr); f != INVALID_HANDLE_VALUE)
			{
				DWORD written = 0;
				WriteFile(f, DEFAULT_INI, static_cast<DWORD>(strlen(DEFAULT_INI)), &written, nullptr);
				CloseHandle(f);
				log::write("LivingWater.ini was missing, wrote the defaults");
			}
		}

		auto& s = g_settings;
		s.enabled = read_bool(path, L"Enabled", s.enabled);
		s.strength = std::clamp(read_float(path, L"Strength", s.strength), 0.0f, 4.0f);
		s.wind_waves = read_bool(path, L"WindWaves", s.wind_waves);
		s.wind_wave_scale = std::clamp(read_float(path, L"WindWaveScale", s.wind_wave_scale), 0.0f, 4.0f);
		s.observe = read_bool(path, L"Observe", false);

		log::write("Settings: Enabled=%d Strength=%.2f WindWaves=%d WindWaveScale=%.2f", s.enabled ? 1 : 0, s.strength, s.wind_waves ? 1 : 0, s.wind_wave_scale);
	}

	const settings_s& get() {
		return g_settings;
	}
}
