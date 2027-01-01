#pragma once
#include <cstdint>

namespace lw::game
{
	/// everything we use in GTAIV.exe (1.2.0.59), found by pattern at runtime
	struct addresses_s
	{
		std::uintptr_t water_task = 0u;        // CWater::UpdateDynamicWater (runs in the "CWater::UpdateDynamicWaterTask" worker task)
		std::uintptr_t water_process = 0u;     // game thread function that kicks that task once per frame (skips it while paused)
		std::uintptr_t add_explosion = 0u;     // CExplosion::AddExplosion

		int* base_x = nullptr;                 // world origin of the 100 x 100 dynamic water grid (2 unit cells)
		int* base_y = nullptr;
		float* heights = nullptr;              // grid heights [ix * 100 + iy]
		float* velocities = nullptr;           // grid vertical velocities
		void** vehicle_pool = nullptr;         // CPool<CVehicle>*
		void** ped_pool = nullptr;             // CPool<CPed>* (optional: without it peds other than the player leave the water alone)
		void** object_pool = nullptr;          // CPool<CObject>* (optional)
		float* wind = nullptr;                 // current weather wind (0 - ~1.5)
		float* rain = nullptr;                 // how hard it rains (0 - 1), set by the game once a frame (optional)
		std::uint8_t* user_pause = nullptr;    // CTimer user pause (pause menu)
		std::uint8_t* code_pause = nullptr;    // CTimer code / script pause
		std::uint8_t* menu_active = nullptr;   // frontend menu active (optional)
		void* native_lookup = nullptr;         // __stdcall handler lookup by native hash
		std::uint32_t* native_count = nullptr; // size of the game's native hash table (0 until the natives are registered)
	};

	extern addresses_s addr;

	/// scans the game's code, logs every pattern, false when a required one is missing
	bool find_addresses();

	/// the optional menu flag sits in code that may still be encrypted early on: retried while waiting for the game
	void retry_optional();

	/// user or code pause, or the frontend menu
	bool paused();

	/// module base - 0x400000
	std::intptr_t aslr_delta();
}
