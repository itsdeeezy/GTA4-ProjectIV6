#pragma once
#include <cstdint>

// The weather over the city (weather_sim.hpp) inside the game: its clock, its thread, the page for the 64-bit renderer,
// and what the wind does to boats and helicopters.
namespace lw::weather
{
	void start(const wchar_t* dir);

	/// the switches, read again while the game runs
	bool water_on();
	bool on();

	/// the camera; any thread
	void camera(float x, float y, float z);

	/// game thread, once per frame outside of the pause menu
	void frame(float dt, int ped);

	struct sea_s
	{
		float wind = 3.0f;     // m/s at 10 m over the open water, as the waves feel it (they take minutes to follow)
		float dir = 0.0f;      // radians, where it blows to
		float fetch = 2000.0f; // m of open water upwind
		float open = 0.5f;     // 0 - 1, how much of the ocean's swell gets here
	};

	/// false while there is no weather (the plugin's own calm sea is used then)
	bool sea(sea_s& out);

	/// simulation thread of the water: heights and foam of the 100 x 100 grid
	void publish_waves(const float* grid, const unsigned char* foam, int bx, int by, float hs, float whitecaps, float level);
}
