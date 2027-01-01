#pragma once
#include <string>

namespace lw::settings
{
	struct settings_s
	{
		bool enabled = true;          // Enabled
		float strength = 1.0f;        // Strength: everything that disturbs the water (0 - 4)
		bool wind_waves = true;       // WindWaves: wind sea + swell from the game's wind
		float wind_wave_scale = 1.0f; // WindWaveScale: height multiplier of the wind sea (0 - 4)
		bool observe = false;         // Observe (diagnostic): leave the game's grid alone, log its statistics
		float wave_direction = -70.0f; // degrees, fixed (the PR's default)
	};

	/// reads <dir>\LivingWater.ini, writes it with the defaults when it is missing
	void load(const std::wstring& dir);

	const settings_s& get();
}
