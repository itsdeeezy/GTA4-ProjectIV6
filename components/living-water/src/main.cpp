// Living Water - interactive water for GTA IV (Complete Edition, Steam, 1.2.0.59), standalone ASI plugin
#include "game.hpp"
#include "log.hpp"
#include "weather.hpp"
#include "natives.hpp"
#include "settings.hpp"
#include "water_dynamics.hpp"

#include <windows.h>
#include <psapi.h>
#include <cwctype>
#include <string>

#define LW_VERSION "1.0.0"

namespace
{
	HMODULE g_self = nullptr;

	std::wstring own_directory()
	{
		wchar_t path[MAX_PATH] = {};
		const DWORD len = GetModuleFileNameW(g_self, path, MAX_PATH);
		std::wstring dir(path, len);
		if (const auto slash = dir.find_last_of(L"\\/"); slash != std::wstring::npos) {
			dir.resize(slash);
		}

		return dir;
	}

	/// the gta4-rtx compatibility mod brings this water itself (and hooks the same functions)
	const char* rtx_module()
	{
		if (GetModuleHandleW(L"a_gta4-rtx.asi")) {
			return "a_gta4-rtx.asi";
		}

		HMODULE mods[1024];
		DWORD needed = 0u;
		if (K32EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed))
		{
			const DWORD n = needed / sizeof(HMODULE) < 1024u ? needed / sizeof(HMODULE) : 1024u;
			for (DWORD i = 0u; i < n; i++)
			{
				wchar_t name[MAX_PATH] = {};
				if (GetModuleBaseNameW(GetCurrentProcess(), mods[i], name, MAX_PATH))
				{
					std::wstring lower(name);
					for (auto& c : lower) {
						c = static_cast<wchar_t>(towlower(c));
					}

					if (lower.find(L"gta4-rtx") != std::wstring::npos) {
						return "a gta4-rtx module";
					}
				}
			}
		}

		return nullptr;
	}

	DWORD WINAPI init_thread(LPVOID)
	{
		const std::wstring dir = own_directory();
		lw::log::open(dir);
		lw::log::write("Living Water " LW_VERSION " (built " __DATE__ " " __TIME__ ")");

		lw::settings::load(dir);
		if (!lw::settings::get().enabled)
		{
			lw::log::write("Disabled in LivingWater.ini, nothing is hooked");
			return 0;
		}

		if (const char* rtx = rtx_module(); rtx)
		{
			lw::log::write("%s is loaded: the RTX compatibility mod brings the interactive water itself and hooks the same functions. Living Water does nothing.", rtx);
			return 0;
		}

		if (!lw::game::find_addresses())
		{
			lw::log::write("A required pattern is missing (not GTA IV 1.2.0.59?), Living Water stays disabled");
			return 0;
		}

		// wait for the game: the natives are registered once the script system is up (all ASI plugins are loaded long before)
		lw::log::write("Waiting for the game to register its natives");
		for (int waited = 0; *lw::game::addr.native_count == 0u; waited++)
		{
			if (waited > 600 * 4)
			{
				lw::log::write("The game did not register its natives within 10 minutes, Living Water stays disabled");
				return 0;
			}

			Sleep(250);
		}

		lw::log::write("%u natives registered", *lw::game::addr.native_count);

		// a gta4-rtx module loaded after us
		if (const char* rtx = rtx_module(); rtx)
		{
			lw::log::write("%s is loaded: the RTX compatibility mod brings the interactive water itself and hooks the same functions. Living Water does nothing.", rtx);
			return 0;
		}

		lw::natives::init(lw::game::addr.native_lookup, lw::game::addr.native_count);

		if (!lw::water_dynamics::init())
		{
			lw::log::write("Living Water stays disabled");
			return 0;
		}

		lw::log::write("Living Water is running");
		lw::weather::start(dir.c_str());
		return 0;
	}
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
	if (reason == DLL_PROCESS_ATTACH)
	{
		g_self = module;
		DisableThreadLibraryCalls(module);

		if (const HANDLE t = CreateThread(nullptr, 0, init_thread, nullptr, 0, nullptr); t) {
			CloseHandle(t);
		}
	}

	return TRUE;
}
