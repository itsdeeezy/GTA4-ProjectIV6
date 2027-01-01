#pragma once
#include "water_physics.hpp"

namespace lw::water_dynamics
{
	/// Interactive water and wind sea (physics in water_physics.hpp):
	/// - game thread (detour of the function that starts the game's dynamic water task, every frame): collects the sources -
	///   vehicles near the player (vehicle pool), the player in the water, explosions (CExplosion::AddExplosion) and the wind -
	///   and hands them to the simulation thread
	/// - simulation thread: wave fields that follow the camera and the FFT wind sea, stepped by game time.
	///   It resamples them onto the game's 100 x 100 wave grid (2 unit cells)
	/// - the game's dynamic water task (detour of CWater::UpdateDynamicWater): after the game's own step our heights replace
	///   the grid and its velocities are zeroed, so buoyancy and the water surface follow our fields

	/// creates and enables the hooks and starts the simulation thread, false when a hook failed (nothing is left enabled)
	bool init();

	struct stats_s
	{
		int hulls = 0;
		int bodies = 0;
		int explosions = 0;     // near water, since start
		int splashes = 0;       // since start
		int vehicles_seen = 0;  // live vehicles in the pool
		float wind = 0.0f;
		float ocean_hs = 0.0f;
		float wake_rms = 0.0f;
		float ripple_rms = 0.0f;
		float sim_ms = 0.0f;    // cpu time of the last simulation update
		bool pool_ok = false;
		bool coupled = false;   // our heights reached the game's grid
	};

	stats_s get_stats();
}
