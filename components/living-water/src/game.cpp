#include "game.hpp"
#include "log.hpp"

#include <windows.h>
#include <cstring>
#include <optional>
#include <string_view>
#include <vector>

namespace lw::game
{
	addresses_s addr;

	namespace
	{
		constexpr std::uintptr_t PREFERRED_BASE = 0x400000u;

		struct range_s
		{
			std::uintptr_t lo = 0u, hi = 0u;
			bool contains(const std::uintptr_t a, const std::size_t size = 1u) const { return a >= lo && a + size <= hi; }
		};

		std::uintptr_t g_base = 0u;
		range_s g_image;   // whole mapped image
		range_s g_code;    // .text

		/// "8B 0D ? ? ? ?" -> bytes + mask (? = any byte)
		struct pattern_s
		{
			std::vector<std::uint8_t> bytes;
			std::vector<bool> any;

			explicit pattern_s(const std::string_view text)
			{
				std::size_t i = 0u;
				while (i < text.size())
				{
					if (text[i] == ' ') {
						i++;
						continue;
					}

					if (text[i] == '?')
					{
						bytes.push_back(0u);
						any.push_back(true);
						i += (i + 1u < text.size() && text[i + 1u] == '?') ? 2u : 1u;
						continue;
					}

					const auto nibble = [](const char c) -> int
						{
							if (c >= '0' && c <= '9') return c - '0';
							if (c >= 'a' && c <= 'f') return c - 'a' + 10;
							if (c >= 'A' && c <= 'F') return c - 'A' + 10;
							return 0;
						};

					bytes.push_back(static_cast<std::uint8_t>(nibble(text[i]) << 4 | nibble(text[i + 1u])));
					any.push_back(false);
					i += 2u;
				}
			}

			bool matches(const std::uint8_t* p) const
			{
				for (std::size_t k = 0u; k < bytes.size(); k++)
				{
					if (!any[k] && p[k] != bytes[k]) {
						return false;
					}
				}

				return true;
			}
		};

		std::vector<std::uintptr_t> scan(const pattern_s& pat, const range_s& r)
		{
			std::vector<std::uintptr_t> out;
			if (pat.bytes.empty() || r.hi - r.lo < pat.bytes.size()) {
				return out;
			}

			// first fixed byte as the anchor for memchr
			std::size_t anchor = 0u;
			while (anchor < pat.bytes.size() && pat.any[anchor]) {
				anchor++;
			}

			const auto* p = reinterpret_cast<const std::uint8_t*>(r.lo);
			const std::size_t len = r.hi - r.lo - pat.bytes.size() + 1u;

			if (anchor == pat.bytes.size())
			{
				for (std::size_t i = 0u; i < len; i++) {
					out.push_back(r.lo + i);
				}

				return out;
			}

			std::size_t i = 0u;
			while (i < len)
			{
				const void* hit = std::memchr(p + i + anchor, pat.bytes[anchor], len - i);
				if (!hit) {
					break;
				}

				const std::size_t at = static_cast<std::size_t>(static_cast<const std::uint8_t*>(hit) - p) - anchor;
				if (at >= len) {
					break;
				}

				if (pat.matches(p + at)) {
					out.push_back(r.lo + at);
				}

				i = at + 1u;
			}

			return out;
		}

		/// unrebased address, as it appears in IDA / the 1.2.0.59 exe
		std::uintptr_t unrebased(const std::uintptr_t a) {
			return a - static_cast<std::uintptr_t>(aslr_delta());
		}

		/// one unique match, else the match at the rebased fallback address
		std::optional<std::uintptr_t> find(const char* name, const char* text, const std::uintptr_t fallback, const range_s& r, const bool quiet = false)
		{
			const pattern_s pat(text);
			const auto hits = scan(pat, r);
			const std::uintptr_t rebased = fallback + static_cast<std::uintptr_t>(aslr_delta());

			if (hits.size() == 1u)
			{
				if (!quiet) {
					log::write("  found   %-28s at 0x%08X (0x%08X)", name, static_cast<unsigned>(hits[0]), static_cast<unsigned>(unrebased(hits[0])));
				}

				return hits[0];
			}

			for (const auto h : hits)
			{
				if (h == rebased)
				{
					if (!quiet) {
						log::write("  found   %-28s at 0x%08X (0x%08X), %u matches, picked the 1.2.0.59 address", name, static_cast<unsigned>(h),
							static_cast<unsigned>(unrebased(h)), static_cast<unsigned>(hits.size()));
					}

					return h;
				}
			}

			if (!quiet) {
				log::write("  MISSING %-28s (%u matches)", name, static_cast<unsigned>(hits.size()));
			}

			return std::nullopt;
		}

		std::uint32_t read32(const std::uintptr_t a) {
			std::uint32_t v;
			std::memcpy(&v, reinterpret_cast<const void*>(a), sizeof(v));
			return v;
		}

		/// absolute pointer operand inside the code, must point into the image (globals)
		template <typename T>
		T* global_at(const char* name, const std::uintptr_t operand, const std::size_t size = 4u)
		{
			const std::uintptr_t p = read32(operand);
			if (!g_image.contains(p, size))
			{
				log::write("  BAD     %-28s pointer 0x%08X is outside of the game image", name, static_cast<unsigned>(p));
				return nullptr;
			}

			log::write("          %-28s = 0x%08X (0x%08X)", name, static_cast<unsigned>(p), static_cast<unsigned>(unrebased(p)));
			return reinterpret_cast<T*>(p);
		}

		void find_menu_flag(const bool quiet)
		{
			auto at = find("CMenuManager::m_MenuActive", "80 3D ? ? ? ? ? 74 4B E8 ? ? ? ? 84 C0", 0x47D0A1u, g_code, quiet);
			if (!at) {
				at = find("CMenuManager::m_MenuActive#2", "80 3D ? ? ? ? ? 74 ? E8 ? ? ? ? 6A ? 6A", 0x481BA3u, g_code, quiet);
			}

			if (at) {
				addr.menu_active = global_at<std::uint8_t>("menu active flag", *at + 2u, 1u);
			}
		}

		bool init_ranges()
		{
			g_base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
			const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base);
			if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
				return false;
			}

			const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(g_base + static_cast<std::uintptr_t>(dos->e_lfanew));
			if (nt->Signature != IMAGE_NT_SIGNATURE) {
				return false;
			}

			g_image = { g_base, g_base + nt->OptionalHeader.SizeOfImage };

			const auto* sec = IMAGE_FIRST_SECTION(nt);
			for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++)
			{
				if (std::memcmp(sec->Name, ".text", 5) == 0)
				{
					g_code = { g_base + sec->VirtualAddress, g_base + sec->VirtualAddress + sec->Misc.VirtualSize };
					return true;
				}
			}

			return false;
		}
	}

	std::intptr_t aslr_delta() {
		return static_cast<std::intptr_t>(g_base) - static_cast<std::intptr_t>(PREFERRED_BASE);
	}

	bool find_addresses()
	{
		if (!init_ranges())
		{
			log::write("Could not read the GTAIV.exe headers");
			return false;
		}

		log::write("GTAIV.exe at 0x%08X (ASLR delta %+d), .text 0x%08X - 0x%08X", static_cast<unsigned>(g_base), static_cast<int>(aslr_delta()),
			static_cast<unsigned>(g_code.lo), static_cast<unsigned>(g_code.hi));

		bool ok = true;

		// CWater::UpdateDynamicWater: matched from byte 5 on, so a jump another mod put on its first bytes does not hide it
		//   55 8B EC 83 E4 | F0 83 EC 38 ... mov edi, [base x] ... A3 [base x]
		if (const auto at = find("CWater::UpdateDynamicWater", "F0 83 EC 38 8B 45 08 56 F3 0F 10 40 04 F3 0F 2C 00 57 8B 3D ? ? ? ? 83 E8 64 99 2B C2 83 E0 FE A3", 0xADBA45u, g_code); at)
		{
			addr.water_task = *at - 5u;
			addr.base_x = global_at<int>("dynamic water base x", *at + 20u);

			if (addr.base_x && read32(*at + 34u) != reinterpret_cast<std::uintptr_t>(addr.base_x))
			{
				log::write("  BAD     dynamic water base x: the store does not match the load");
				addr.base_x = nullptr;
			}

			const auto* first = reinterpret_cast<const std::uint8_t*>(addr.water_task);
			if (first[0] == 0xE9) {
				log::write("          CWater::UpdateDynamicWater already starts with a jump (another mod hooks it), chaining onto it");
			}
		}
		ok = ok && addr.water_task && addr.base_x;

		// mov esi, [base y] / mov [esp+14h], esi / mov [base y], ecx
		if (const auto at = find("dynamic water base y", "8B 35 ? ? ? ? 89 74 24 14 89 0D ? ? ? ? 89 15", 0xADBA98u, g_code); at)
		{
			addr.base_y = global_at<int>("dynamic water base y", *at + 2u);
			if (addr.base_y && read32(*at + 12u) != reinterpret_cast<std::uintptr_t>(addr.base_y))
			{
				log::write("  BAD     dynamic water base y: the store does not match the load");
				addr.base_y = nullptr;
			}
		}
		ok = ok && addr.base_y;

		// clears both 10000 float grids: rep stosd into the heights, then the velocities
		if (const auto at = find("dynamic water grids", "57 33 C0 B9 10 27 00 00 BF ? ? ? ? F3 AB B9 10 27 00 00 BF ? ? ? ? F3 AB 5F C3", 0xAD4E80u, g_code); at)
		{
			addr.heights = global_at<float>("dynamic water heights", *at + 9u, 40000u);
			addr.velocities = global_at<float>("dynamic water velocities", *at + 21u, 40000u);
		}
		ok = ok && addr.heights && addr.velocities;

		// game thread: builds the task parameters and starts the task, or copies last frame's grids while paused
		if (const auto at = find("CWater::ProcessDynamicWater", "81 EC B8 00 00 00 A1 ? ? ? ? 33 C4 89 84 24 B4 00 00 00 8B 0D ? ? ? ? 64 A1 2C 00 00 00 56 8B 04 88 57 8B 88 D0 08 00 00", 0xADB776u, g_code); at)
		{
			addr.water_process = *at - 6u;

			// or al, [user pause] / or al, [code pause] / jnz skip: the function's own pause test
			const range_s body = { addr.water_process, addr.water_process + 0x140u };
			if (const auto p = find("pause flags", "0A 05 ? ? ? ? 0A 05 ? ? ? ? 0F 85", 0xADB7FEu, body); p)
			{
				addr.user_pause = global_at<std::uint8_t>("user pause", *p + 2u, 1u);
				addr.code_pause = global_at<std::uint8_t>("code pause", *p + 8u, 1u);
			}
		}
		ok = ok && addr.water_process && addr.user_pause && addr.code_pause;

		// GET_CAR_COORDINATES: mov ecx, [vehicle pool] / call CPool::GetAt / mov eax, [eax+20h] (matrix)
		if (const auto at = find("vehicle pool", "8B 0D ? ? ? ? E8 ? ? ? ? 8B 40 20 F3 0F 10 40 30 F3 0F 10 48 34", 0xBCA504u, g_code); at) {
			addr.vehicle_pool = global_at<void*>("vehicle pool", *at + 2u);
		}
		ok = ok && addr.vehicle_pool;

		// GET_CHAR_COORDINATES / GET_OBJECT_COORDINATES: the same lookup in the ped and object pools (optional)
		if (const auto at = find("ped pool", "8B 0D ? ? ? ? E8 ? ? ? ? F6 80 6C 02 00 00 04 74 0F", 0xBA6744u, g_code); at) {
			addr.ped_pool = global_at<void*>("ped pool", *at + 2u);
		}

		if (const auto at = find("object pool", "8B 0D ? ? ? ? E8 ? ? ? ? 8B 48 20 85 C9 74 05 8D 41 30 EB 03 83 C0 10", 0xA04664u, g_code); at) {
			addr.object_pool = global_at<void*>("object pool", *at + 2u);
		}

		if (const auto at = find("CExplosion::AddExplosion", "F0 81 EC 98 00 00 00 56 BE ? ? ? ? 57 89 74 24 18 8B 36", 0xA66DA5u, g_code); at) {
			addr.add_explosion = *at - 5u;
		}
		ok = ok && addr.add_explosion;

		// movss [wind], xmm1
		if (const auto at = find("weather wind", "F3 0F 10 05 ? ? ? ? 0F 2F C3 F3 0F 11 0D ? ? ? ? 72 08", 0xA2EEE5u, g_code); at) {
			addr.wind = global_at<float>("weather wind", *at + 15u);
		}
		ok = ok && addr.wind;

		if (const auto r = find("CWeather::Rain", "F3 0F 11 05 ? ? ? ? E8 ? ? ? ? 84 C0 74 15 E8 ? ? ? ? 84 C0", 0u, g_code)) {
			addr.rain = global_at<float>("weather rain", *r + 4u);
		}

		// native handler lookup: push hash / call lookup / mov ebx, eax / test ebx, ebx
		if (const auto at = find("native lookup call", "E8 ? ? ? ? 8B D8 85 DB 75 ? 50", 0x86E508u, g_code); at)
		{
			const std::uintptr_t target = *at + 5u + read32(*at + 1u);

			// push esi / mov esi, [table size] / test esi, esi / jnz / xor eax, eax / pop esi / retn 4
			static const pattern_s prologue("56 8B 35 ? ? ? ? 85 F6 75 ? 33 C0 5E C2 04 00");
			if (g_code.contains(target, prologue.bytes.size()) && prologue.matches(reinterpret_cast<const std::uint8_t*>(target)))
			{
				addr.native_lookup = reinterpret_cast<void*>(target);
				addr.native_count = global_at<std::uint32_t>("native table size", target + 3u);
				log::write("          native lookup function at 0x%08X (0x%08X)", static_cast<unsigned>(target), static_cast<unsigned>(unrebased(target)));
			}
			else {
				log::write("  BAD     native lookup call target 0x%08X is not the lookup function", static_cast<unsigned>(target));
			}
		}
		ok = ok && addr.native_lookup && addr.native_count;

		find_menu_flag(false);
		if (!addr.menu_active) {
			log::write("          (the menu flag is optional, the pause flags cover the pause menu; retried while the game starts)");
		}

		return ok;
	}

	void retry_optional()
	{
		if (addr.menu_active) {
			return;
		}

		find_menu_flag(true);
		if (addr.menu_active) {
			log::write("Found the menu flag after the game started");
		}
	}

	bool paused()
	{
		return (addr.user_pause && *addr.user_pause) || (addr.code_pause && *addr.code_pause) || (addr.menu_active && *addr.menu_active);
	}
}
