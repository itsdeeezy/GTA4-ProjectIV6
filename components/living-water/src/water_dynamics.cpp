#include "water_dynamics.hpp"
#include "weather.hpp"

#include "game.hpp"
#include "log.hpp"
#include "natives.hpp"
#include "settings.hpp"

#include <windows.h>
#include <MinHook.h>

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace lw::water_dynamics
{
	namespace
	{
		using natives::vec3_s;

		// sources handed from the game thread to the simulation thread (metres, m/s)
		struct hull_s
		{
			float x, y, dirx, diry, length, beam; // what floats: the water grid under it carries only the tilt of the waves around it
		};

		struct body_s
		{
			float x, y, radius, depth;
			bool wake; // pressed on the 1 m wake field, else on the 0.5 m ripple field
		};

		struct heli_s
		{
			float x, y, altitude;
		};

		struct splash_s
		{
			float x, y, radius, speed; // surface struck down at speed over a patch of radius
		};

		struct blast_s
		{
			float x, y, radius, height;
		};

		struct shared_s
		{
			std::vector<hull_s> hulls;       // latest game frame
			std::vector<body_s> bodies;      // latest game frame
			std::vector<heli_s> helis;       // latest game frame
			std::vector<splash_s> splashes;  // queued until the simulation thread takes them
			std::vector<blast_s> blasts;
			float game_dt = 0.0f;            // game time not yet simulated (0 while paused)
			float cam_x = 0.0f, cam_y = 0.0f;
			bool have_cam = false;
			std::vector<float> depth;        // shore depth map, see depth_grid_s
			int depth_ox = 0, depth_oy = 0;
			std::uint32_t depth_version = 0u;
		};

		std::mutex g_mutex;
		shared_s g_shared;

		// explosions seen by the hook, resolved against the water on the game thread
		struct explosion_s
		{
			float x, y, z, radius;
			int type;
		};

		std::mutex g_explosion_mutex;
		std::vector<explosion_s> g_explosions;

		std::atomic<float> g_wind = 0.0f;
		stats_s g_stats;
		std::mutex g_stats_mutex;

		// camera of the game's dynamic water (the task's parameters), the game's grid is centred on it
		std::atomic<float> g_cam_x = 0.0f, g_cam_y = 0.0f;
		std::atomic<bool> g_have_cam = false;

		// the game's 100 x 100 wave grid (2 unit cells around the camera) is what buoyancy reads and the water surface shows:
		// our heights are written into it after each of its steps (filled by the simulation thread)
		constexpr int GAME_GRID_CELLS = 100;
		std::mutex g_cpl_mutex;
		std::array<float, GAME_GRID_CELLS * GAME_GRID_CELLS> g_cpl;
		float g_water_level = 0.0f;           // level of the water last found under something
		bool g_cpl_valid = false;

		// the game's own wave state, kept running underneath ours: restored before each of its steps, saved after,
		// and what the surface and buoyancy see is the game's waves plus ours
		std::array<float, GAME_GRID_CELLS * GAME_GRID_CELLS> g_game_h, g_game_v;
		bool g_game_valid = false;
		constexpr float GAME_WAVES = 0.6f; // share of the game's own chop kept under ours
		std::atomic<bool> g_coupled = false;

		// ---- hooks -----------------------------------------------------------------------------------------------------

		using water_task_t = void(__cdecl*)(void* params);
		water_task_t g_water_task_og = nullptr;

		/// CWater::UpdateDynamicWater, inside the game's "CWater::UpdateDynamicWaterTask" (worker thread)
		void __cdecl water_task_hk(void* params)
		{
			if (params)
			{
				const auto* cam = static_cast<const float*>(params);
				if (std::isfinite(cam[0]) && std::isfinite(cam[1]))
				{
					g_cam_x.store(cam[0]);
					g_cam_y.store(cam[1]);
					g_have_cam.store(true);
				}
			}

			const bool observe = settings::get().observe;
			if (!observe && g_game_valid)
			{
				std::memcpy(game::addr.heights, g_game_h.data(), sizeof(float) * g_game_h.size());
				std::memcpy(game::addr.velocities, g_game_v.data(), sizeof(float) * g_game_v.size());
			}

			g_water_task_og(params);

			if (!observe)
			{
				std::memcpy(g_game_h.data(), game::addr.heights, sizeof(float) * g_game_h.size());
				std::memcpy(g_game_v.data(), game::addr.velocities, sizeof(float) * g_game_v.size());
				g_game_valid = true;
			}

			if (!observe)
			{
				// the surface and buoyancy see the game's waves plus ours (the game's own state is put back before its next step)
				std::lock_guard lock(g_cpl_mutex);
				if (g_cpl_valid)
				{
					for (size_t i = 0; i < g_cpl.size(); i++) {
						game::addr.heights[i] = g_game_h[i] * GAME_WAVES + g_cpl[i];
					}
					g_coupled.store(true);
				}
			}

			// diagnostic: what the surface reads (height rms / peak, steepest 4 unit step) every ~2 s
			static std::uint32_t calls = 0u;
			if (++calls % 120u == 0u)
			{
				const auto stats = [](const float* f, double& rms, float& peak, float& step)
				{
					double sum = 0.0; peak = 0.0f; step = 0.0f;
					for (int i = 0; i < GAME_GRID_CELLS * GAME_GRID_CELLS; i++)
					{
						sum += static_cast<double>(f[i]) * f[i];
						peak = std::max(peak, std::abs(f[i]));
						if ((i % GAME_GRID_CELLS) + 2 < GAME_GRID_CELLS) { step = std::max(step, std::abs(f[i + 2] - f[i])); }
					}
					rms = std::sqrt(sum / (GAME_GRID_CELLS * GAME_GRID_CELLS));
				};
				double r0, r1; float p0, s0, p1, s1;
				stats(game::addr.heights, r0, p0, s0);
				stats(g_cpl.data(), r1, p1, s1);
				log::write("Grid%s: surface rms %.3f peak %.2f step %.2f | ours rms %.3f peak %.2f step %.2f | base %d %d",
					observe ? " (game's own)" : "", r0, p0, s0, r1, p1, s1, *game::addr.base_x, *game::addr.base_y);
			}
		}

		using add_explosion_t = int(__cdecl*)(int a1, int a2, int type, float radius, float* pos, int a6, int a7, int a8, int a9,
			int a10, int a11, int a12, int a13, int a14, int a15, int a16, int a17, int a18, int a19);
		add_explosion_t g_add_explosion_og = nullptr;

		int __cdecl add_explosion_hk(int a1, int a2, int type, float radius, float* pos, int a6, int a7, int a8, int a9,
			int a10, int a11, int a12, int a13, int a14, int a15, int a16, int a17, int a18, int a19)
		{
			if (pos && std::isfinite(pos[0]) && std::isfinite(pos[1]) && std::isfinite(pos[2]))
			{
				std::lock_guard lock(g_explosion_mutex);
				if (g_explosions.size() < 64u) {
					g_explosions.push_back({ pos[0], pos[1], pos[2], radius, type });
				}
			}

			return g_add_explosion_og(a1, a2, type, radius, pos, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15, a16, a17, a18, a19);
		}

		using water_process_t = void(__cdecl*)();
		water_process_t g_water_process_og = nullptr;

		void update();

		/// game thread, once per frame: the game starts its water task (or skips it while paused), then we gather the sources
		void __cdecl water_process_hk()
		{
			g_water_process_og();

			static bool failed = false;
			if (failed) {
				return;
			}

			try {
				update();
			}
			catch (const std::exception& e)
			{
				failed = true;
				log::write("Game thread update failed (%s), the water keeps only what the simulation has", e.what());
			}
		}

		// ---- simulation thread -----------------------------------------------------------------------------------------

		// the propagator is exact, so 30 Hz shows the same waves as 60 Hz
		constexpr float STEP = 1.0f / 30.0f;

		std::condition_variable g_cv;
		std::atomic<bool> g_work = false;
		std::atomic<float> g_sim_ms = 0.0f;
		std::atomic<float> g_wake_rms = 0.0f, g_ripple_rms = 0.0f, g_ocean_hs = 0.0f;

		water_physics::grid_view_s ocean_view(const std::vector<float>& h)
		{
			constexpr float CELL = water_physics::ocean_s::L / water_physics::ocean_s::N;
			return { water_physics::ocean_s::N, CELL, 0, 0, true, h.data() };
		}

		void name_thread(const wchar_t* name)
		{
			using set_description_t = HRESULT(WINAPI*)(HANDLE, PCWSTR);
			if (const auto k32 = GetModuleHandleW(L"kernel32.dll"); k32)
			{
				if (const auto fn = reinterpret_cast<set_description_t>(reinterpret_cast<void*>(GetProcAddress(k32, "SetThreadDescription"))); fn) {
					fn(GetCurrentThread(), name);
				}
			}
		}

		void sim_loop();

		void sim_thread()
		{
			try {
				sim_loop();
			}
			catch (const std::exception& e)
			{
				// hand the grid back to the game's own simulation
				log::write("Simulation thread stopped: %s", e.what());
				std::lock_guard lock(g_cpl_mutex);
				g_cpl_valid = false;
			}
		}

		void sim_loop()
		{
			SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
			name_thread(L"LivingWater");

			// wakes, blast waves, rotor wash: 256 m at 1 m, waves live ~30 s
			// ripples: 128 m at 0.5 m, effective viscosity of surface films, ~10 s
			water_physics::ewave_s wake, ripple;
			wake.init(256, 1.0f, STEP, 20, 2e-4f, 30.0f);
			ripple.init(256, 0.5f, STEP, 24, 1.5e-3f, 10.0f);

			water_physics::ocean_s ocean;
			ocean.init();

			float acc = 0.0f;

			// shore depth map (1 m cells) and what it does to the wind sea
			constexpr int DEPTH_N = 96;
			std::vector<float> depth, shore;
			std::vector<float> shore_t, shore_s; // what the shore asks for, and what is shown (eased towards it)
			int shown_ox = 0, shown_oy = 0;
			int depth_ox = 0, depth_oy = 0;
			std::uint32_t depth_version_seen = 0u;
			bool shore_dirty = false;
			float shore_hs = -1.0f;

			std::vector<float> grid(static_cast<size_t>(GAME_GRID_CELLS) * GAME_GRID_CELLS, 0.0f);

			const auto depth_at = [&](const float x, const float y) -> float
				{
					if (depth.empty()) {
						return NAN;
					}

					const int i = static_cast<int>(std::floor(x)) - depth_ox, j = static_cast<int>(std::floor(y)) - depth_oy;
					if (i < 0 || j < 0 || i >= DEPTH_N || j >= DEPTH_N) {
						return NAN;
					}

					return depth[static_cast<size_t>(j) * DEPTH_N + i];
				};

			const auto cpu_time = []
				{
					FILETIME c, e, k, u;
					GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u);
					return (static_cast<std::uint64_t>(k.dwHighDateTime) << 32 | k.dwLowDateTime) + (static_cast<std::uint64_t>(u.dwHighDateTime) << 32 | u.dwLowDateTime);
				};

			const auto& gs = settings::get();

			while (true)
			{
				{
					std::unique_lock lock(g_mutex);
					g_cv.wait(lock, [] { return g_work.load(); });
					g_work = false;
				}

				const auto t0 = cpu_time();

				shared_s in;
				{
					std::lock_guard lock(g_mutex);
					in.hulls = g_shared.hulls;
					in.bodies = g_shared.bodies;
					in.helis = g_shared.helis;
					in.splashes.swap(g_shared.splashes);
					in.blasts.swap(g_shared.blasts);
					in.game_dt = g_shared.game_dt;
					g_shared.game_dt = 0.0f;
					in.cam_x = g_shared.cam_x;
					in.cam_y = g_shared.cam_y;
					in.have_cam = g_shared.have_cam;

					if (g_shared.depth_version != depth_version_seen)
					{
						depth = g_shared.depth;
						depth_ox = g_shared.depth_ox;
						depth_oy = g_shared.depth_oy;
						depth_version_seen = g_shared.depth_version;
						shore_dirty = true;
					}
				}

				// the game's water lookup fails now and then in open water, and finds piles, buoys or rocks as dry land: a cell most of
				// its neighbours contradict takes their median (two passes, for pairs). left alone it sinks a hole into the surface
				// around it, or flattens the waves on a patch of open water
				if (shore_dirty && !depth.empty())
				{
					constexpr int N = DEPTH_N;
					for (int pass = 0; pass < 2; pass++)
					{
						std::vector<float> out = depth;
						for (int j = 1; j < N - 1; j++)
						{
							for (int i = 1; i < N - 1; i++)
							{
								const size_t c = static_cast<size_t>(j) * N + i;
								const float d = depth[c];
								if (!(d == -1.0f || (d >= 0.0f && d < 0.3f))) {
									continue;
								}

								float wet[8];
								int n_wet = 0, n_deep = 0;
								for (int dj = -1; dj <= 1; dj++)
								{
									for (int di = -1; di <= 1; di++)
									{
										const float e = depth[c + static_cast<size_t>(dj * N + di)];
										if ((di || dj) && e >= 0.0f)
										{
											wet[n_wet++] = e;
											n_deep += e > 1.0f ? 1 : 0;
										}
									}
								}

								// no water amid water (6 of 8: a lookup that failed), dry or shallow amid deep water (7 of 8: a pile or a
								// buoy, a one cell wide pier keeps its two neighbours on the line)
								if ((d == -1.0f && n_wet >= 6) || (d >= 0.0f && n_deep >= 7))
								{
									std::nth_element(wet, wet + n_wet / 2, wet + n_wet);
									out[c] = wet[n_wet / 2];
								}
							}
						}

						depth.swap(out);
					}
				}

				if (!in.have_cam) {
					continue;
				}

				wake.recenter(in.cam_x, in.cam_y);
				ripple.recenter(in.cam_x, in.cam_y);

				// wind sea, rebuilt when the wind changed noticeably (the phases stay)
				// wind 0.15 (the game's calm) is light air at ~2 m/s, 0.5 a fresh breeze at ~7 m/s, a storm 18 m/s and more
				const bool wind_on = gs.wind_waves;
				const float wind_c = std::clamp(g_wind.load(), 0.0f, 1.2f);
				float u = 1.0f + 17.0f * wind_c * std::sqrt(wind_c);
				float dir = gs.wave_direction * 0.0174532925f;

				// with the city's weather: its wind over the water, the open water it has run over, the ocean it sees
				weather::sea_s sea_now;
				sea_now.fetch = 4000.0f;
				sea_now.open = 1.0f;
				if (weather::sea(sea_now))
				{
					u = std::max(sea_now.wind, 0.5f);
					dir = sea_now.dir;
				}
				const float scale = std::max(gs.wind_wave_scale, 0.0f);

				if (wind_on && (std::abs(u - ocean.wind_speed) > 0.2f || std::abs(std::remainder(dir - ocean.wind_dir, 6.2831853f)) > 0.03f || scale != ocean.scale
					|| std::abs(std::log(sea_now.fetch / std::max(ocean.wind_fetch, 1.0f))) > 0.08f || std::abs(sea_now.open - ocean.openness) > 0.05f))
				{
					ocean.build(u, sea_now.fetch, dir, scale, sea_now.open);
					ocean.evaluate(ocean.time);
				}

				// one-off sources: small ones make ripples, big ones waves
				for (const auto& sp : in.splashes)
				{
					if (sp.radius < 1.0f) {
						ripple.strike(sp.x, sp.y, sp.radius, sp.speed);
					} else {
						wake.strike(sp.x, sp.y, sp.radius, sp.speed);
					}
				}

				// a blast drives the surface down at a few m/s over a crater
				for (const auto& b : in.blasts)
				{
					const float closeness = 1.0f - water_physics::clamp01(b.height / std::max(b.radius * 1.2f, 2.0f));
					if (closeness > 0.0f)
					{
						const float r = std::clamp(b.radius * 0.6f, 2.0f, 6.0f);
						wake.strike(b.x, b.y, r, 10.0f * closeness * std::sqrt(std::clamp(b.radius / 6.0f, 0.3f, 2.0f)));
						ripple.strike(b.x, b.y, r * 0.6f, 3.5f * closeness);
					}
				}

				acc = std::min(acc + in.game_dt, STEP * 4.0f);
				int steps = 0;

				while (acc >= STEP)
				{
					for (const auto& b : in.bodies) {
						(b.wake ? wake : ripple).press(b.x, b.y, b.radius, b.depth);
					}

					// rotor downwash: disk loading ~300 Pa (3 cm of water), spreading out below ~25 m
					for (const auto& hl : in.helis)
					{
						const float k = 1.0f - water_physics::clamp01((hl.altitude - 3.0f) / 22.0f);
						if (k > 0.0f)
						{
							wake.press(hl.x, hl.y, 5.0f, 0.03f * k);
							ripple.press(hl.x, hl.y, 6.0f, 0.01f * k);
						}
					}

					wake.step();
					ripple.step();

					// breaking: crests steeper than the stokes limit (slope ~0.5) lose height instead of piling up,
					// wake waves above 0.8 m are eased towards 1.2 m (soft knee, phi scaled alike)
					{
						const int nn = wake.n;
						const float inv2dx = 0.5f / wake.dx;

						for (int j = 1; j < nn - 1; j++)
						{
							for (int i = 1; i < nn - 1; i++)
							{
								const size_t c = static_cast<size_t>(j) * nn + i;
								const float gx = (wake.h[c + 1] - wake.h[c - 1]) * inv2dx;
								const float gy = (wake.h[c + nn] - wake.h[c - nn]) * inv2dx;
								const float s2 = gx * gx + gy * gy;

								if (s2 > 0.25f)
								{
									const float k = std::max(0.97f, 1.0f - (std::sqrt(s2) - 0.5f) * 0.2f);
									wake.h[c] *= k;
									wake.phi[c] *= k;
								}

								constexpr float T = 0.8f, A = 1.2f;
								const float hv = wake.h[c];
								if (std::abs(hv) > T)
								{
									const float hs = std::copysign(T + (A - T) * std::tanh((std::abs(hv) - T) / (A - T)), hv);
									const float r = hs / hv;
									wake.h[c] = hs;
									wake.phi[c] *= r;
								}
							}
						}
					}

					// beaches absorb wakes and ripples
					if (!depth.empty())
					{
						for (auto* f : { &wake, &ripple })
						{
							for (int j = 0; j < f->n; j++)
							{
								const float y = f->world_y0() + static_cast<float>(j) * f->dx;
								for (int i = 0; i < f->n; i++)
								{
									// deep, unknown or no data
									const float d = depth_at(f->world_x0() + static_cast<float>(i) * f->dx, y);
									if (!(d < 0.4f)) {
										continue;
									}

									const float k = d <= 0.02f ? 0.6f : 0.9f + 0.1f * (d / 0.4f);
									const size_t idx = static_cast<size_t>(j) * f->n + i;
									f->h[idx] *= k;
									f->phi[idx] *= k;
								}
							}
						}
					}

					acc -= STEP;
					steps++;
				}

				if (!steps) {
					continue;
				}

				// the wind sea is synthesised once per update
				if (wind_on && !ocean.calm) {
					ocean.advance(STEP, steps);
				}

				// the wind sea near shores: shoaling (green's law, ~depth^-1/4), broken down where the water is shallower than
				// ~1.3 x the wave height. stored as 1 - factor (0 = untouched)
				if (!depth.empty() && (shore_dirty || std::abs(ocean.hs - shore_hs) > 0.03f))
				{
					shore_dirty = false;
					shore_hs = ocean.hs;
					shore.assign(depth.size(), 0.0f);
					const float db = std::max(1.3f * std::max(ocean.hs, 0.12f), 0.15f);

					for (size_t c = 0; c < depth.size(); c++)
					{
						// unknown or no water
						const float d = depth[c];
						if (!(d >= 0.0f)) {
							continue;
						}

						const float shoal = d < 8.0f ? std::min(std::pow(8.0f / std::max(d, 0.5f), 0.25f), 1.5f) : 1.0f;
						shore[c] = 1.0f - shoal * water_physics::clamp01(d / db);
					}

					// 1 m cells with hard steps between them: one 1-2-1 pass each way
					{
						constexpr int N = DEPTH_N;
						std::vector<float> tmp(shore.size());
						for (int j = 0; j < N; j++)
						{
							for (int i = 0; i < N; i++)
							{
								const size_t c = static_cast<size_t>(j) * N + i;
								tmp[c] = 0.25f * shore[i > 0 ? c - 1 : c] + 0.5f * shore[c] + 0.25f * shore[i < N - 1 ? c + 1 : c];
							}
						}

						for (int j = 0; j < N; j++)
						{
							for (int i = 0; i < N; i++)
							{
								const size_t c = static_cast<size_t>(j) * N + i;
								shore[c] = 0.25f * tmp[j > 0 ? c - N : c] + 0.5f * tmp[c] + 0.25f * tmp[j < N - 1 ? c + N : c];
							}
						}
					}

					shore_t = shore;
				}

				// what is shown eases towards what the shore asks for (~0.6 s): new map data never makes the waves jump
				if (!shore_t.empty())
				{
					constexpr int N = DEPTH_N;
					if (shore_s.size() != shore_t.size())
					{
						shore_s = shore_t;
						shown_ox = depth_ox;
						shown_oy = depth_oy;
					}
					else if (shown_ox != depth_ox || shown_oy != depth_oy)
					{
						std::vector<float> ns = shore_t;
						for (int j = 0; j < N; j++)
						{
							for (int i = 0; i < N; i++)
							{
								const int si = i + depth_ox - shown_ox, sj = j + depth_oy - shown_oy;
								if (si >= 0 && sj >= 0 && si < N && sj < N) {
									ns[static_cast<size_t>(j) * N + i] = shore_s[static_cast<size_t>(sj) * N + si];
								}
							}
						}

						shore_s.swap(ns);
						shown_ox = depth_ox;
						shown_oy = depth_oy;
					}

					const float ease = 1.0f - std::exp(-std::clamp(in.game_dt, 0.0f, 0.25f) / 0.6f);
					for (size_t c = 0; c < shore_s.size(); c++) {
						shore_s[c] += (shore_t[c] - shore_s[c]) * ease;
					}

					shore = shore_s;
				}

				// our heights on the game's 2 unit grid around its base, for buoyancy and the surface
				{
					const int bx = *game::addr.base_x, by = *game::addr.base_y;

					const water_physics::grid_view_s wv = { wake.n, wake.dx, wake.ox, wake.oy, false, wake.h.data() };
					const water_physics::grid_view_s sv = { DEPTH_N, 1.0f, depth_ox, depth_oy, false, shore.data() };
					const auto lv = ocean_view(ocean.long_h);
					const auto mv = ocean_view(ocean.mid_h);
					const bool sea = wind_on && !ocean.calm;

					// the game reads one point per 2 unit cell: average each field over the cell first (1-2-1 binomial at
					// 1 unit steps) so waves shorter than ~4 units fade out instead of aliasing into speckle
					const auto cell_avg = [](const water_physics::grid_view_s& v, const float x, const float y)
					{
						static constexpr float W[3] = { 0.25f, 0.5f, 0.25f };
						float sum = 0.0f, t, a, b;
						for (int i = 0; i < 3; i++)
						{
							for (int j = 0; j < 3; j++)
							{
								v.sample(x + static_cast<float>(i - 1), y + static_cast<float>(j - 1), t, a, b);
								sum += W[i] * W[j] * t;
							}
						}
						return sum;
					};

					// mean height of the wake field along both sides of each hull
					static thread_local std::vector<float> hull_mean;
					hull_mean.assign(in.hulls.size(), 0.0f);
					for (size_t hi = 0; hi < in.hulls.size(); hi++)
					{
						const auto& hl = in.hulls[hi];
						const float reach = hl.beam * 0.5f + 1.5f;
						float sum = 0.0f;
						constexpr int STATIONS = 5;

						for (int st = 0; st < STATIONS; st++)
						{
							const float along = hl.length * (static_cast<float>(st) / (STATIONS - 1) - 0.5f);
							const float cx = hl.x + hl.dirx * along, cy = hl.y + hl.diry * along;
							for (const float sgn : { -1.0f, 1.0f }) {
								sum += cell_avg(wv, cx - hl.diry * reach * sgn, cy + hl.dirx * reach * sgn);
							}
						}

						hull_mean[hi] = sum / (2.0f * STATIONS);
					}

					for (int kx = 0; kx < GAME_GRID_CELLS; kx++)
					{
						const int X = bx + 2 * kx;
						const int ix = ((X / 2) + 100000) % GAME_GRID_CELLS;

						for (int ky = 0; ky < GAME_GRID_CELLS; ky++)
						{
							const int Y = by + 2 * ky;
							const int iy = ((Y / 2) + 100000) % GAME_GRID_CELLS;
							const float fx = static_cast<float>(X), fy = static_cast<float>(Y);
							float h = 0.0f, t, a, b;

							// under something that floats the dent it presses is its own volume: with the dent in the grid it
							// would sink into it. what tilts it are the waves coming in from around it: taken from both sides
							// just outside of it and carried across its beam, so a wake rolling in rolls and pitches it
							const hull_s* under = nullptr;
							float along = 0.0f, across = 0.0f;
							for (const auto& hl : in.hulls)
							{
								const float rx = fx - hl.x, ry = fy - hl.y;
								along = rx * hl.dirx + ry * hl.diry;
								across = -rx * hl.diry + ry * hl.dirx;
								if (std::abs(along) < hl.length * 0.5f + 1.0f && std::abs(across) < hl.beam * 0.5f + 1.0f)
								{
									under = &hl;
									break;
								}
							}

							if (under)
							{
								const float reach = under->beam * 0.5f + 1.5f;
								const float cx = under->x + under->dirx * along, cy = under->y + under->diry * along;
								const float side = water_physics::clamp01((across + reach) / (2.0f * reach));
								const float l = cell_avg(wv, cx + under->diry * reach, cy - under->dirx * reach); // across = -reach
								const float r = cell_avg(wv, cx - under->diry * reach, cy + under->dirx * reach); // across = +reach

								// without the mean along its length: the rings it sends out itself when it bobs would lift and
								// drop it again (a loop that feeds itself through the delay of the coupling)
								// and at 0.7: the coupling runs a frame or two behind, what the hull sends out must not come back whole
								h += 0.7f * (l + (r - l) * side - hull_mean[static_cast<size_t>(under - in.hulls.data())]);
							}
							else {
								h += cell_avg(wv, fx, fy);
							}

							// the ripple field (0.5 unit waves) is finer than the grid can show: it stays out

							if (sea)
							{
								float sf = 1.0f;
								if (!shore.empty())
								{
									sv.sample(fx, fy, t, a, b);
									sf = 1.0f - t;
								}

								lv.sample(fx, fy, t, a, b);
								h += t * sf;
								h += cell_avg(mv, fx, fy) * sf;
							}

							grid[static_cast<size_t>(ix) * GAME_GRID_CELLS + iy] = std::isfinite(h) ? h : 0.0f;
						}
					}

					// white water: the share of the sea that breaks at this wind (Monahan and O'Muircheartaigh 1980,
					// 3.84e-6 U^3.41), taken where the crests are sharpest; behind hulls and blasts where the surface is thrown about;
					// and along the shore where the waves run out of depth. it dies away within a few seconds
					{
						constexpr int C = GAME_GRID_CELLS;
						static thread_local std::vector<float> foam(static_cast<size_t>(C) * C, 0.0f), before(static_cast<size_t>(C) * C, 0.0f), sharp(static_cast<size_t>(C) * C, 0.0f);
						static thread_local std::vector<unsigned char> bytes(static_cast<size_t>(C) * C, 0);
						static thread_local int seen_x = 0, seen_y = 0;
						const bool moved = std::abs(bx - seen_x) > 60 || std::abs(by - seen_y) > 60;
						if (moved) { std::fill(foam.begin(), foam.end(), 0.0f); }
						const float fdt = std::clamp(in.game_dt, 0.001f, 0.1f);
						const float fade = std::exp(-fdt / 3.5f);
						const float white = std::clamp(3.84e-6f * std::pow(u, 3.41f), 0.0f, 0.12f) * (wind_on ? 1.0f : 0.0f);

						double m1 = 0.0, m2 = 0.0;
						const auto at = [](const int a, const int b) { return static_cast<size_t>((a + C) % C) * C + (b + C) % C; };
						for (int a = 0; a < C; a++)
						{
							for (int b = 0; b < C; b++)
							{
								const float c = 4.0f * grid[at(a, b)] - grid[at(a - 1, b)] - grid[at(a + 1, b)] - grid[at(a, b - 1)] - grid[at(a, b + 1)];
								sharp[at(a, b)] = c;
								m1 += c; m2 += static_cast<double>(c) * c;
							}
						}
						const float mean = static_cast<float>(m1 / (C * C)), dev = std::sqrt(std::max(1e-10f, static_cast<float>(m2 / (C * C)) - mean * mean));

						// the height a normal variable exceeds for that share of the surface (Hastings); what is white stays so for a while
						const float share = std::max(white * 0.35f, 1e-7f), q = std::sqrt(-2.0f * std::log(share));
						const float z = q - (2.515517f + 0.802853f * q + 0.010328f * q * q) / (1.0f + 1.432788f * q + 0.189269f * q * q + 0.001308f * q * q * q);

						for (int kx = 1; kx < C - 1; kx++)
						{
							for (int ky = 1; ky < C - 1; ky++)
							{
								const int X = bx + 2 * kx, Y = by + 2 * ky;
								const size_t c = at(((X / 2) + 100000) % C, ((Y / 2) + 100000) % C);
								float f = foam[c] * fade, t, p, r;
								if (white > 5e-5f) { f = std::max(f, water_physics::clamp01(((sharp[c] - mean) / dev - z) * 1.6f + 0.25f) * (sharp[c] > mean + z * dev ? 1.0f : 0.0f)); }

								wv.sample(static_cast<float>(X), static_cast<float>(Y), t, p, r);
								const float rate = moved ? 0.0f : std::abs(t - before[c]) / fdt;
								before[c] = t;
								f = std::max(f, water_physics::clamp01((rate - 0.55f) / 1.3f));

								if (sea && !shore.empty() && ocean.hs > 0.12f)
								{
									sv.sample(static_cast<float>(X), static_cast<float>(Y), t, p, r);
									if (t > 0.15f && t < 0.97f) { f = std::max(f, water_physics::clamp01(ocean.hs * 1.1f) * water_physics::clamp01(grid[c] / (0.3f * ocean.hs) + 0.35f) * 0.8f); }
								}

								foam[c] = f;
								bytes[c] = static_cast<unsigned char>(f * 255.0f + 0.5f);
							}
						}

						// the strip that has just come into the grid starts clean
						for (int a = 0; a < C; a++)
						{
							for (const int k : { 0, C - 1 })
							{
								const size_t c1 = at((((bx + 2 * k) / 2) + 100000) % C, a), c2 = at(a, (((by + 2 * k) / 2) + 100000) % C);
								foam[c1] = foam[c2] = 0.0f; bytes[c1] = bytes[c2] = 0;
							}
						}
						seen_x = bx; seen_y = by;

						weather::publish_waves(grid.data(), bytes.data(), bx, by, wind_on ? ocean.hs : 0.0f, white, g_water_level);
					}

					std::lock_guard lock(g_cpl_mutex);
					std::memcpy(g_cpl.data(), grid.data(), sizeof(float) * g_cpl.size());
					g_cpl_valid = weather::water_on();
				}

				g_wake_rms = wake.rms();
				g_ripple_rms = ripple.rms();
				g_ocean_hs = wind_on ? ocean.hs : 0.0f;

				// cpu time of this update (100 ns units), smoothed
				g_sim_ms = g_sim_ms.load() * 0.9f + static_cast<float>(cpu_time() - t0) * 1e-4f * 0.1f;
			}
		}

		// ---- game thread -----------------------------------------------------------------------------------------------

		/// blast radius by explosion type when the caller passes none
		float default_radius(const int type)
		{
			switch (type)
			{
			case 0: return 5.0f;  // grenade
			case 1: return 2.0f;  // molotov
			case 2: return 6.0f;  // rocket
			case 4: case 5: case 12: return 8.0f; // car, plane, boat
			default: return 4.0f;
			}
		}

		struct pool_s
		{
			std::uint8_t* objects;
			std::int8_t* flags;
			int count;
			int item_size;
		};

		/// a rigid entity followed from frame to frame
		struct track_s
		{
			float pose[16] = {};  // matrix of the last frame (right, forward, up, position rows)
			bool has_pose = false;
			bool model_known = false;
			bool boat = false, heli = false, plane = false;
			float min[3] = { -1.0f, -2.25f, -0.6f }, max[3] = { 1.0f, 2.25f, 1.2f }; // model box
			float mass = 0.0f;    // kg, 0 = unknown
			float vz = 0.0f;      // vertical speed of the last frame
			float lift = 1.0f;    // helicopters: share of the weight the rotor carries (smoothed)
			bool trim_valid = false; // floating hulls: draft and trim the dent follows (eased)
			float still = 0.0f;      // s without moving
			float trim_z = 0.0f, trim_pitch = 0.0f, trim_roll = 0.0f;
			bool wet = false;     // touched the water last frame
			float time = 0.0f;    // g_time of the last pose
			float water = 0.0f;   // level of the calm surface there, looked up every ~0.5 s
			bool has_water = false;
			std::uint32_t water_frame = 0u;
			std::uint32_t seen = 0u;
		};

		// keyed by pool (vehicle 0, ped 1, object 2) << 28 | script handle
		std::unordered_map<std::uint32_t, track_s> g_tracks;
		std::uint32_t g_frame = 0u;
		float g_time = 0.0f;                  // game time of this module (s)
		std::vector<std::uint8_t> g_hot[3];   // per pool slot: in or near the water, looked at every frame
		bool g_pool_checked[3] = {};
		bool g_pool_ok[3] = {};

		const pool_s* entity_pool(void** pool_ptr)
		{
			if (!pool_ptr || !*pool_ptr) {
				return nullptr;
			}

			const auto pool = static_cast<const pool_s*>(*pool_ptr);
			if (!pool->objects || !pool->flags || pool->count <= 0 || pool->count > 16384 || pool->item_size < 0x40 || pool->item_size > 0x10000) {
				return nullptr;
			}

			return pool;
		}

		/// matrix of the entity at slot i (right, forward, up, position rows of 16 bytes), null for one without
		const float* entity_matrix(const pool_s* pool, const int i)
		{
			const auto ent = pool->objects + static_cast<size_t>(i) * pool->item_size;
			return *reinterpret_cast<float* const*>(ent + 0x20);
		}

		/// model box and mass of a vehicle (pool 0), ped (1) or object (2)
		void learn_model(const int pool, const int handle, track_s& t)
		{
			t.model_known = true;

			if (pool == 1)
			{
				// a standing body: the ped's origin is at the hips
				t.min[0] = -0.25f; t.min[1] = -0.18f; t.min[2] = -1.0f;
				t.max[0] = 0.25f; t.max[1] = 0.18f; t.max[2] = 0.8f;
				t.mass = 80.0f;
				return;
			}

			std::uint32_t model = 0u;
			if (pool == 0) {
				natives::get_car_model(handle, &model);
			} else {
				natives::get_object_model(handle, &model);
			}

			if (!model) {
				return;
			}

			if (pool == 0)
			{
				t.boat = natives::is_this_model_a_boat(model);
				t.heli = natives::is_this_model_a_heli(model);
				t.plane = natives::is_this_model_a_plane(model);
			}

			vec3_s mn, mx;
			natives::get_model_dimensions(model, &mn, &mx);
			if (mx.x - mn.x > 0.05f && mx.y - mn.y > 0.05f && mx.z - mn.z > 0.05f && mx.x - mn.x < 80.0f && mx.y - mn.y < 80.0f && mx.z - mn.z < 80.0f)
			{
				t.min[0] = mn.x; t.min[1] = mn.y; t.min[2] = mn.z;
				t.max[0] = mx.x; t.max[1] = mx.y; t.max[2] = mx.z;
			}

			float mass = 0.0f;
			if (pool == 0) {
				natives::get_car_mass(handle, &mass);
			} else {
				natives::get_object_mass(handle, &mass);
			}

			t.mass = std::isfinite(mass) && mass > 0.5f && mass < 500000.0f ? mass : 0.0f;
		}

		/// the box of an entity from its matrix (right, forward, up, position rows of 16 bytes) and its model box
		void pose_box(const float* m, const track_s& t, float axis[3][3], float centre[3], float half[3])
		{
			for (int a = 0; a < 3; a++)
			{
				const float* r = m + a * 4;
				const float len = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
				const float inv = len > 1e-4f ? 1.0f / len : 0.0f;
				axis[a][0] = r[0] * inv; axis[a][1] = r[1] * inv; axis[a][2] = r[2] * inv;
				half[a] = 0.5f * (t.max[a] - t.min[a]);
			}

			for (int k = 0; k < 3; k++)
			{
				centre[k] = m[12 + k];
				for (int a = 0; a < 3; a++) {
					centre[k] += axis[a][k] * 0.5f * (t.max[a] + t.min[a]);
				}
			}
		}

		/// One rigid entity: what its box does to the water this frame, from its pose now and a frame ago.
		/// Returns true when it touches the water.
		bool rigid_entity(const int pool, const int handle, const float* m, const float k,
			std::vector<hull_s>& hulls, std::vector<body_s>& bodies, std::vector<heli_s>& helis, std::vector<splash_s>& splashes)
		{
			auto& t = g_tracks[(static_cast<std::uint32_t>(pool) << 28) | static_cast<std::uint32_t>(handle)];
			if (!t.model_known) {
				learn_model(pool, handle, t);
			}

			t.seen = g_frame;

			// time since its last pose (dry entities are not looked at every frame)
			const float dt = g_time - t.time;
			t.time = g_time;

			water_physics::rigid_body_s b;
			pose_box(m, t, b.axis, b.centre, b.half);
			if (t.has_pose && dt > 0.0f && dt < 0.25f)
			{
				float unused[3];
				pose_box(t.pose, t, b.prev_axis, b.prev_centre, unused);
				b.has_prev = true;
				b.dt = dt;
			}

			// a floating hull presses the dent of its mean draft and trim (eased over ~1.5 s), not every bob and pitch: the rings
			// it sends out pitching would lift and tip it again through the delay of the coupling, a loop that never runs down
			// (a real hull loses that energy into the waves it sends away). heading and position stay live, so wakes and turns
			// are untouched; a fast drop or a capsize takes the real pose
			if (t.boat && b.axis[2][2] > 0.5f)
			{
				const float rawvz = b.has_prev ? (b.centre[2] - b.prev_centre[2]) / dt : 0.0f;
				const float pitch = std::asin(std::clamp(b.axis[1][2], -1.0f, 1.0f));
				const float roll = std::asin(std::clamp(b.axis[0][2], -1.0f, 1.0f));

				// the dent's trim along a heading: forward pitched up by p, right rolled by r, orthonormal again
				const auto trim_axes = [](const float fwd_raw[3], const float p, const float r, float ax[3][3])
					{
						const float hl = std::sqrt(fwd_raw[0] * fwd_raw[0] + fwd_raw[1] * fwd_raw[1]);
						const float fx = hl > 1e-4f ? fwd_raw[0] / hl : 0.0f, fy = hl > 1e-4f ? fwd_raw[1] / hl : 1.0f;
						float f[3] = { fx * std::cos(p), fy * std::cos(p), std::sin(p) };
						float rt[3] = { fy * std::cos(r), -fx * std::cos(r), std::sin(r) };
						const float d = rt[0] * f[0] + rt[1] * f[1] + rt[2] * f[2];
						for (int k = 0; k < 3; k++) { rt[k] -= d * f[k]; }
						const float rl = std::sqrt(rt[0] * rt[0] + rt[1] * rt[1] + rt[2] * rt[2]);
						for (int k = 0; k < 3; k++) { rt[k] /= std::max(rl, 1e-4f); }
						const float u[3] = { rt[1] * f[2] - rt[2] * f[1], rt[2] * f[0] - rt[0] * f[2], rt[0] * f[1] - rt[1] * f[0] };
						for (int k = 0; k < 3; k++) { ax[0][k] = rt[k]; ax[1][k] = f[k]; ax[2][k] = u[k]; }
					};

				if (!t.trim_valid || !b.has_prev || std::abs(rawvz) > 1.5f)
				{
					t.trim_z = b.centre[2];
					t.trim_pitch = pitch;
					t.trim_roll = roll;
					t.trim_valid = true;
				}
				else
				{
					const float prev_z = t.trim_z, prev_pitch = t.trim_pitch, prev_roll = t.trim_roll;
					const float e = 1.0f - std::exp(-dt / 1.5f);
					t.trim_z += (b.centre[2] - t.trim_z) * e;
					t.trim_pitch += (pitch - t.trim_pitch) * e;
					t.trim_roll += (roll - t.trim_roll) * e;

					// the pose a frame ago on its own heading with the eased trim of then: the dent's vertical motion is the eased one
					const float pf[3] = { b.prev_axis[1][0], b.prev_axis[1][1], b.prev_axis[1][2] };
					trim_axes(pf, prev_pitch, prev_roll, b.prev_axis);
					b.prev_centre[2] = prev_z;
				}

				const float cf[3] = { b.axis[1][0], b.axis[1][1], b.axis[1][2] };
				trim_axes(cf, t.trim_pitch, t.trim_roll, b.axis);
				b.centre[2] = t.trim_z;
			}
			else {
				t.trim_valid = false;
			}

			const float vz = b.has_prev ? (b.centre[2] - b.prev_centre[2]) / dt : 0.0f;
			const float az = b.has_prev && std::abs(vz) < 60.0f ? (vz - t.vz) / dt : 0.0f;
			t.vz = std::abs(vz) < 60.0f ? vz : 0.0f;
			std::memcpy(t.pose, m, sizeof(t.pose));
			t.has_pose = true;
			t.wet = false;

			// the water level changes only from one body of water to the next
			if (!t.has_water || g_frame - t.water_frame > 30u)
			{
				t.water_frame = g_frame;
				t.has_water = natives::get_water_height_no_waves(m[12], m[13], m[14], &t.water);
			}

			if (!t.has_water)
			{
				return false;
			}

			const float wh = t.water;
			g_water_level = wh;

			// rotor downwash: the jet leaves along the rotor's axis and lands where that meets the water. the rotor carries
			// the helicopter's weight plus what its climb or sink asks for
			if (t.heli && b.axis[2][2] > 0.3f)
			{
				const float hub[3] = { b.centre[0] + b.axis[2][0] * b.half[2], b.centre[1] + b.axis[2][1] * b.half[2], b.centre[2] + b.axis[2][2] * b.half[2] };
				const float reach = (hub[2] - wh) / b.axis[2][2];
				const float altitude = reach - 2.0f * b.half[2];

				int pilot = 0;
				if (altitude < 45.0f && altitude > -1.0f) {
					natives::get_driver_of_car(handle, &pilot);
				}

				// only a manned helicopter has its rotor turning
				if (pilot)
				{
					const float lift = std::clamp((water_physics::G + az) / (water_physics::G * b.axis[2][2]), 0.6f, 1.6f);
					t.lift += (lift - t.lift) * std::min(dt * 2.0f, 1.0f);

					helis.push_back({ hub[0] - b.axis[2][0] * reach, hub[1] - b.axis[2][1] * reach, altitude });
				}
			}

			// far above or below the surface
			const float reach_z = std::abs(b.axis[0][2]) * b.half[0] + std::abs(b.axis[1][2]) * b.half[1] + std::abs(b.axis[2][2]) * b.half[2];
			if (b.centre[2] - reach_z > wh + 0.5f || b.centre[2] + reach_z < wh - 3.0f) {
				return false;
			}

			// a ped in a vehicle is part of the vehicle
			if (pool == 1 && natives::is_char_in_any_car(handle)) {
				return false;
			}

			b.water = wh;
			b.mass = t.mass;
			b.hull = t.boat;
			b.stagnation = t.boat ? 0.4f : 0.5f;
			b.planing = 0.75f;

			// a helicopter's model box is its rotor disc and tail boom: what sits in the water is the cabin on its skids, about a
			// fifth of the length and a tenth of it wide, a rounded footprint a little ahead of the mast
			if (t.heli)
			{
				const float length = 2.0f * b.half[1];
				const float ahead = 0.05f * length;
				for (int a = 0; a < 3; a++)
				{
					b.centre[a] += b.axis[1][a] * ahead;
					b.prev_centre[a] += b.prev_axis[1][a] * ahead;
				}

				b.half[0] = std::clamp(0.1f * length, 0.8f, 1.4f);
				b.half[1] = std::clamp(0.2f * length, 1.5f, 3.2f);
				b.rounded = true;
			}

			// bodies narrower than 1.5 m go on the 0.5 m ripple field
			float mid = b.half[0] + b.half[1] + b.half[2] - std::max({ b.half[0], b.half[1], b.half[2] }) - std::min({ b.half[0], b.half[1], b.half[2] });
			const bool on_wake = 2.0f * mid >= 1.5f;

			static std::vector<water_physics::press_point_s> press;
			static std::vector<water_physics::strike_point_s> strikes;
			press.clear();
			strikes.clear();

			// 1.4 on what its motion adds: the wave fields do not resolve the sharp pressure edges of a hull, which make
			// most of its wake
			const float wetted = water_physics::rigid_body_sources(b, on_wake ? 1.0f : 0.5f, 1.4f * k, press, strikes);

			// the dent is what holds a body up: only where the water carries it. something fixed or resting on the bottom
			// (props, piles and rocks standing in the water, a helicopter or a car sitting on the ground) has the flat
			// surface around it once it has been still for 2 s, boats always float. and no dent holds more than the body
			// weighs (1.5 x for what its motion adds)
			if (b.has_prev)
			{
				const float mx = b.centre[0] - b.prev_centre[0], my = b.centre[1] - b.prev_centre[1], mz = b.centre[2] - b.prev_centre[2];
				t.still = mx * mx + my * my + mz * mz > (0.15f * b.dt) * (0.15f * b.dt) ? 0.0f : t.still + b.dt;
			}

			float carried = 1.0f;
			if (pool != 1 && !t.boat && t.still > 2.0f) {
				carried = 0.0f;
			}
			else if (t.mass > 0.0f)
			{
				float volume = 0.0f;
				for (const auto& p : press) {
					volume += p.depth * 3.14159265f * p.radius * p.radius;
				}

				const float limit = 1.5f * t.mass / water_physics::RHO;
				if (volume > limit) {
					carried = limit / volume;
				}
			}

			if (carried > 0.0f)
			{
				for (const auto& p : press) {
					bodies.push_back({ p.x, p.y, p.radius, p.depth * carried, on_wake });
				}
			}

			// the game's 2 unit water grid shows the 1 m wave field only: small things strike that too, at half strength
			for (const auto& s : strikes) {
				splashes.push_back({ s.x, s.y, std::max(s.radius, 1.0f), on_wake ? s.speed : s.speed * 0.5f });
			}

			t.wet = wetted > 0.0f || !strikes.empty();

			// what floats: the game's buoyancy does not get the dent under it
			if (pool != 1 && wetted > 0.0f)
			{
				const float fl = std::sqrt(b.axis[1][0] * b.axis[1][0] + b.axis[1][1] * b.axis[1][1]);
				if (fl > 0.1f) {
					hulls.push_back({ b.centre[0], b.centre[1], b.axis[1][0] / fl, b.axis[1][1] / fl, 2.0f * b.half[1], 2.0f * b.half[0] });
				}
			}

			return t.wet;
		}

		/// shore depth map, 96 x 96 one metre cells around the camera from the water level and the collision below it.
		/// -1 = no water, 0 = dry (land or a deck at the water line), else metres (30 = no bottom found)
		struct depth_grid_s
		{
			static constexpr int N = 96;
			int ox = 0, oy = 0;
			bool placed = false;
			std::vector<float> d = std::vector<float>(static_cast<size_t>(N) * N, NAN);
			std::vector<std::uint8_t> recheck = std::vector<std::uint8_t>(static_cast<size_t>(N) * N, 0u); // "no water" asked again
			int cursor = 0;
			int changed = 0;
		};

		depth_grid_s g_depth;

		void update_depth(const float cx, const float cy)
		{
			auto& g = g_depth;
			constexpr int N = depth_grid_s::N;
			const int nox = static_cast<int>(std::floor(cx)) - N / 2, noy = static_cast<int>(std::floor(cy)) - N / 2;

			// right after the camera jumps (teleport, cut scene) the game's water lookup still fails around the new place for
			// a moment: no scanning for a second, or whole bands of open water end up as "no water"
			static int settle = 0;
			if (g.placed && (std::abs(nox - g.ox) > 40 || std::abs(noy - g.oy) > 40)) {
				settle = 60;
			}

			if (!g.placed || std::abs(nox - g.ox) > 8 || std::abs(noy - g.oy) > 8)
			{
				std::vector<float> nd(static_cast<size_t>(N) * N, NAN);
				if (g.placed)
				{
					for (int j = 0; j < N; j++)
					{
						for (int i = 0; i < N; i++)
						{
							const int si = i + nox - g.ox, sj = j + noy - g.oy;
							if (si >= 0 && sj >= 0 && si < N && sj < N) {
								nd[static_cast<size_t>(j) * N + i] = g.d[static_cast<size_t>(sj) * N + si];
							}
						}
					}
				}

				g.d.swap(nd);
				std::fill(g.recheck.begin(), g.recheck.end(), std::uint8_t(0));
				g.ox = nox;
				g.oy = noy;
				g.placed = true;
				g.changed++;
			}

			if (settle > 0)
			{
				settle--;
				return;
			}

			// "no water" is asked again every ~10 s (cheap: one lookup that fails), a wrong answer does not stay. the cell keeps its
			// answer until the new one is in: wiping it would change the shore until the map is scanned again
			static std::uint32_t tick = 0u;
			if (++tick % 600u == 0u)
			{
				for (size_t c = 0; c < g.d.size(); c++) {
					g.recheck[c] = g.d[c] == -1.0f ? 1u : 0u;
				}
			}

			// cells per game frame (up to 3 natives each, two of them ray casts): the map fills in ~10 s, a moving camera adds a strip of ~800 cells every 8 m
			int budget = 16;
			for (int scanned = 0; scanned < N * N && budget > 0; scanned++)
			{
				const int c = g.cursor;
				g.cursor = (g.cursor + 1) % (N * N);
				if (!std::isnan(g.d[c]) && !g.recheck[c]) {
					continue;
				}

				budget--;
				const float before = g.d[c];
				g.recheck[c] = 0u;

				const float x = static_cast<float>(g.ox + c % N) + 0.5f, y = static_cast<float>(g.oy + c / N) + 0.5f;
				float wh = 0.0f, top = -1000.0f, gz = -1000.0f;

				// under bridges and roofs the lookup from high above finds no water: asked again from just above the
				// level of the water around
				bool water = natives::get_water_height_no_waves(x, y, 100.0f, &wh);
				if (!water) {
					water = natives::get_water_height_no_waves(x, y, g_water_level + 1.0f, &wh);
				}

				if (!water) {
					g.d[c] = -1.0f;
				}
				else if (natives::get_ground_z_for_3d_coord(x, y, wh + 60.0f, &top) && top > wh - 0.05f && top < wh + 4.0f) {
					g.d[c] = 0.0f; // land at the water line: beach, bank, low pier
				}
				else if (natives::get_ground_z_for_3d_coord(x, y, wh - 0.05f, &gz) && gz < wh) {
					g.d[c] = std::min(wh - gz, 30.0f);
				}
				else {
					g.d[c] = 30.0f;
				}

				if (!(g.d[c] == before)) {
					g.changed++;
				}
			}
		}

		struct player_s
		{
			bool was_in_water = false;
			float vz = 0.0f;
			bool has_pos = false;
			float last_x = 0.0f, last_y = 0.0f, move_speed = 0.0f;
			std::int64_t entry_ms = 0;
		};

		player_s g_player;

		std::int64_t now_ms() {
			return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		// the player's body in the water: capsules sampled ~25 cm apart, posed from his position, heading, pace and state
		// (front crawl, treading water, wading). every point near the surface pushes on it with
		//  - the dynamic pressure of its motion: p / (rho g) = Cp v^2 / 2g, by its submerged share, fading with depth
		//  - the volume it carries through the surface: + plunging down, - lifting out
		enum body_point_e
		{
			HEAD, NECK, PELVIS,
			L_THIGH, L_CALF, L_FOOT, L_TOE,
			R_THIGH, R_CALF, R_FOOT, R_TOE,
			L_UPPERARM, L_FOREARM, L_HAND,
			R_UPPERARM, R_FOREARM, R_HAND,
		};

		struct part_s
		{
			body_point_e a, b;
			float r;   // capsule radius (m)
			float cp;  // pressure coefficient
		};

		constexpr part_s PARTS[] =
		{
			{ HEAD, HEAD, 0.11f, 1.0f },
			{ PELVIS, NECK, 0.15f, 1.1f },      // trunk
			{ L_THIGH, L_CALF, 0.075f, 0.9f },
			{ R_THIGH, R_CALF, 0.075f, 0.9f },
			{ L_CALF, L_FOOT, 0.055f, 0.9f },
			{ R_CALF, R_FOOT, 0.055f, 0.9f },
			{ L_FOOT, L_TOE, 0.05f, 1.2f },     // flat paddle when kicking
			{ R_FOOT, R_TOE, 0.05f, 1.2f },
			{ L_UPPERARM, L_FOREARM, 0.05f, 0.9f },
			{ R_UPPERARM, R_FOREARM, 0.05f, 0.9f },
			{ L_FOREARM, L_HAND, 0.042f, 0.9f },
			{ R_FOREARM, R_HAND, 0.042f, 0.9f },
			{ L_HAND, L_HAND, 0.065f, 1.3f },   // cupped hand
			{ R_HAND, R_HAND, 0.065f, 1.3f },
		};

		constexpr int MAX_POINTS = 48;

		struct body_track_s
		{
			float px[MAX_POINTS] = {}, py[MAX_POINTS] = {}, pz[MAX_POINTS] = {};
			float vx[MAX_POINTS] = {}, vy[MAX_POINTS] = {}, vz[MAX_POINTS] = {};
			int count = 0;
			bool valid = false;
		};

		body_track_s g_body_track;

		enum class body_mode_e
		{
			NONE,
			CRAWL,
			TREADING,
			WADING,
		};

		struct body_pose_s
		{
			float t = 0.0f;                  // running time (s)
			float px = 0.0f, py = 0.0f, pz = 0.0f, wh = 0.0f;
			float fx = 0.0f, fy = 1.0f;      // heading
			float speed = 0.0f;
			body_mode_e mode = body_mode_e::NONE;
		};

		body_pose_s g_pose;

		vec3_s body_point(const body_point_e point)
		{
			const auto& k = g_pose;
			const float rx = k.fy, ry = -k.fx; // right
			const float two_pi = 6.2831853f;
			const auto at = [&](const float f, const float r, const float z) { return vec3_s { k.px + k.fx * f + rx * r, k.py + k.fy * f + ry * r, z }; };

			// both sides half a cycle apart
			const bool left = point == L_THIGH || point == L_CALF || point == L_FOOT || point == L_TOE || point == L_UPPERARM || point == L_FOREARM || point == L_HAND;
			const float side = left ? -1.0f : 1.0f;
			const float sphase = left ? 0.0f : 0.5f;

			// horizontal just under the surface, alternating arm strokes, flutter kick
			if (k.mode == body_mode_e::CRAWL)
			{
				const float T = std::clamp(1.6f - 0.3f * k.speed, 0.9f, 1.6f);
				const float th = two_pi * (k.t / T + sphase);
				const float kick = 0.15f * std::sin(two_pi * (k.t * 2.4f + sphase));

				switch (point)
				{
				case HEAD: return at(0.75f, 0.0f, k.wh + 0.06f);
				case NECK: return at(0.55f, 0.0f, k.wh + 0.0f);
				case PELVIS: return at(-0.15f, 0.0f, k.wh - 0.08f);
				case L_THIGH: case R_THIGH: return at(-0.2f, side * 0.1f, k.wh - 0.1f);
				case L_CALF: case R_CALF: return at(-0.6f, side * 0.1f, k.wh - 0.18f + kick * 0.5f);
				case L_FOOT: case R_FOOT: return at(-1.0f, side * 0.1f, k.wh - 0.15f + kick);
				case L_TOE: case R_TOE: return at(-1.15f, side * 0.1f, k.wh - 0.12f + kick);
				case L_UPPERARM: case R_UPPERARM: return at(0.45f, side * 0.22f, k.wh);
				case L_FOREARM: case R_FOREARM: return at(0.45f + 0.33f * std::cos(th), side * 0.26f, k.wh + 0.28f * std::sin(th) + 0.1f);
				case L_HAND: case R_HAND: return at(0.45f + 0.65f * std::cos(th), side * 0.28f, k.wh + 0.55f * std::sin(th));
				}
			}

			// upright, head out, sculling hands, eggbeater legs
			if (k.mode == body_mode_e::TREADING)
			{
				const float bob = 0.04f * std::sin(two_pi * 0.7f * k.t);
				const float scull = std::sin(two_pi * (0.8f * k.t + sphase));
				const float egg = std::sin(two_pi * (1.1f * k.t + sphase));

				switch (point)
				{
				case HEAD: return at(0.0f, 0.0f, k.wh + 0.2f + bob);
				case NECK: return at(0.0f, 0.0f, k.wh + 0.02f + bob);
				case PELVIS: return at(0.0f, 0.0f, k.wh - 0.7f + bob);
				case L_THIGH: case R_THIGH: return at(0.0f, side * 0.1f, k.wh - 0.75f + bob);
				case L_CALF: case R_CALF: return at(0.25f * egg, side * 0.3f, k.wh - 1.0f + 0.1f * egg);
				case L_FOOT: case R_FOOT: return at(0.1f * egg, side * 0.25f, k.wh - 1.35f);
				case L_TOE: case R_TOE: return at(0.25f + 0.1f * egg, side * 0.25f, k.wh - 1.35f);
				case L_UPPERARM: case R_UPPERARM: return at(0.0f, side * 0.22f, k.wh - 0.05f + bob);
				case L_FOREARM: case R_FOREARM: return at(0.1f + 0.1f * scull, side * 0.38f, k.wh - 0.15f);
				case L_HAND: case R_HAND: return at(0.2f + 0.22f * scull, side * 0.5f, k.wh - 0.14f + 0.04f * std::cos(two_pi * (0.8f * k.t + sphase)));
				}
			}

			// standing, legs swing at the walking cadence
			if (k.mode == body_mode_e::WADING)
			{
				const float cad = std::max(k.speed * 0.9f, 0.6f);
				const float sw = std::sin(two_pi * (cad * 0.5f * k.t + sphase));
				const float lift = 0.12f * std::max(0.0f, std::cos(two_pi * (cad * 0.5f * k.t + sphase)));
				const float feet = k.pz - 1.0f;

				switch (point)
				{
				case HEAD: return at(0.0f, 0.0f, k.pz + 0.75f);
				case NECK: return at(0.0f, 0.0f, k.pz + 0.55f);
				case PELVIS: return at(0.0f, 0.0f, k.pz);
				case L_THIGH: case R_THIGH: return at(0.0f, side * 0.1f, k.pz - 0.05f);
				case L_CALF: case R_CALF: return at(0.18f * sw, side * 0.11f, feet + 0.5f + lift);
				case L_FOOT: case R_FOOT: return at(0.35f * sw, side * 0.12f, feet + 0.08f + lift);
				case L_TOE: case R_TOE: return at(0.35f * sw + 0.15f, side * 0.12f, feet + 0.05f + lift);
				case L_UPPERARM: case R_UPPERARM: return at(0.0f, side * 0.22f, k.pz + 0.5f);
				case L_FOREARM: case R_FOREARM: return at(-0.1f * sw, side * 0.26f, k.pz + 0.2f);
				case L_HAND: case R_HAND: return at(-0.2f * sw, side * 0.28f, k.pz - 0.1f);
				}
			}

			return vec3_s {};
		}

		/// pressure and impulse sources of the posed body
		void body_sources(const float wh, const float dt, const float k, std::vector<body_s>& bodies, std::vector<splash_s>& splashes)
		{
			if (dt <= 0.0f || g_pose.mode == body_mode_e::NONE) {
				return;
			}

			auto& t = g_body_track;
			int idx = 0;

			// mean motion of the body (last frame): a whole body dropping in is handled once by the entry impulse,
			// here only the motion of the parts relative to it plunges into the water
			float body_vz = 0.0f;
			if (t.valid && t.count > 0)
			{
				for (int q = 0; q < t.count; q++) {
					body_vz += t.vz[q];
				}

				body_vz /= static_cast<float>(t.count);
			}

			const bool falling_in = body_vz < -2.0f || now_ms() - g_player.entry_ms < 400;

			for (const auto& part : PARTS)
			{
				const vec3_s a = body_point(part.a);
				const vec3_s b = part.b != part.a ? body_point(part.b) : a;
				const float len = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
				const int pts = part.a == part.b ? 1 : std::clamp(static_cast<int>(len / 0.25f + 0.5f), 1, 3);

				for (int j = 0; j < pts && idx < MAX_POINTS; j++, idx++)
				{
					const float u = (static_cast<float>(j) + 0.5f) / static_cast<float>(pts);
					const float x = a.x + (b.x - a.x) * u, y = a.y + (b.y - a.y) * u, z = a.z + (b.z - a.z) * u;

					// smoothed velocity of this point, reset after a teleport
					if (t.valid && idx < t.count)
					{
						const float nvx = (x - t.px[idx]) / dt, nvy = (y - t.py[idx]) / dt, nvz = (z - t.pz[idx]) / dt;
						if (nvx * nvx + nvy * nvy + nvz * nvz < 30.0f * 30.0f)
						{
							const float s = std::min(dt * 25.0f, 1.0f);
							t.vx[idx] += (nvx - t.vx[idx]) * s;
							t.vy[idx] += (nvy - t.vy[idx]) * s;
							t.vz[idx] += (nvz - t.vz[idx]) * s;
						}
						else {
							t.vx[idx] = t.vy[idx] = t.vz[idx] = 0.0f;
						}
					}

					t.px[idx] = x;
					t.py[idx] = y;
					t.pz[idx] = z;

					// submerged share of this slice, deeper parts barely move the surface
					const float r = part.r;
					const float d = wh - z;
					const float sub = water_physics::clamp01((d + r) / (2.0f * r));
					const float surf_w = std::exp(-std::max(d - r, 0.0f) / 0.35f);
					if (sub <= 0.0f || surf_w < 0.02f) {
						continue;
					}

					const float vx = t.vx[idx], vy = t.vy[idx], vz = t.vz[idx];
					const float vh2 = vx * vx + vy * vy;
					const float vh = std::sqrt(vh2);

					// dynamic pressure at the leading side + the volume carried through the surface
					const float p_motion = part.cp * vh2 / (2.0f * water_physics::G) * sub * surf_w;
					const float crossing = 4.0f * sub * (1.0f - sub);
					const float p_cross = part.cp * (-vz) * std::abs(vz) / (2.0f * water_physics::G) * std::max(crossing, 0.15f * sub) * surf_w;

					// the footprints of neighbouring points overlap ~2 - 2.5x along a limb
					constexpr float OVERLAP = 0.45f;
					const float p = std::clamp((p_motion + p_cross) * OVERLAP, -0.1f, 0.15f);
					if (falling_in || std::abs(p) < 0.002f) {
						continue;
					}

					const float lead = vh > 0.05f ? r / vh : 0.0f;
					const float footprint = std::max(r * 2.5f, 0.3f);
					bodies.push_back({ x + vx * lead, y + vy * lead, footprint, p * k, false });

					// a fast plunge relative to the body (a hand slapping in, a foot kicking down) also strikes the surface
					const float rel_vz = vz - body_vz;
					if (rel_vz < -1.2f && crossing > 0.3f) {
						splashes.push_back({ x, y, std::max(r * 3.0f, 0.4f), std::min(-rel_vz * 0.4f * (r / 0.1f), 2.0f) * crossing * k });
					}
				}
			}

			t.count = idx;
			t.valid = idx > 0;
		}

		void log_status(const int vehicles_seen)
		{
			static std::uint32_t frames = 0u;
			static bool first = true;
			if (++frames % 1800u != 0u && !first) {
				return;
			}

			first = false;
			const auto s = get_stats();
			log::write("Status: player ok, vehicles in pool %d (handles %s), hulls %d, bodies %d, splashes %d, explosions near water %d, wind %.2f, sea Hs %.2f m, "
				"wake rms %.3f, ripple rms %.3f, sim %.2f ms, grid coupled %s",
				vehicles_seen, s.pool_ok ? "ok" : (g_pool_checked[0] ? "MISMATCH" : "not checked yet"), s.hulls, s.bodies, s.splashes, s.explosions, s.wind,
				s.ocean_hs, s.wake_rms, s.ripple_rms, s.sim_ms, s.coupled ? "yes" : "no");
		}

		void update()
		{
			static auto last = std::chrono::steady_clock::now();
			const auto now = std::chrono::steady_clock::now();
			const float dt = std::clamp(std::chrono::duration<float>(now - last).count(), 0.0f, 0.1f);
			last = now;

			// the sea needs a while to build up and calm down
			if (game::addr.wind)
			{
				const float w = std::clamp(*game::addr.wind, 0.0f, 1.5f);
				const float cur = g_wind.load();
				g_wind.store(cur + (w - cur) * std::min(dt * 0.5f, 1.0f));
			}

			// no natives while the game is still loading
			static std::uint32_t frames_seen = 0u;
			if (frames_seen < 600u)
			{
				frames_seen++;
				return;
			}

			game::retry_optional();

			if (!natives::ready() || game::paused()) {
				return;
			}

			g_frame++;

			const auto player = natives::convert_int_to_playerindex(natives::get_player_id());
			natives::ped_t ped = 0;
			if (natives::is_player_playing(player)) {
				natives::get_player_char(player, &ped);
			}

			weather::frame(dt, ped);

			// the camera of the game's dynamic water
			{
				std::lock_guard lock(g_mutex);
				if (g_have_cam.load())
				{
					g_shared.cam_x = g_cam_x.load();
					g_shared.cam_y = g_cam_y.load();
					g_shared.have_cam = true;
					weather::camera(g_shared.cam_x, g_shared.cam_y, 0.0f);
				}
			}

			// shore depth map around the camera
			{
				float cx = 0.0f, cy = 0.0f;
				bool have = false;
				{
					std::lock_guard lock(g_mutex);
					cx = g_shared.cam_x;
					cy = g_shared.cam_y;
					have = g_shared.have_cam;
				}

				if (have)
				{
					update_depth(cx, cy);

					static std::uint32_t publish_tick = 0u;
					if (g_depth.changed && ++publish_tick % 15u == 0u)
					{
						g_depth.changed = 0;
						std::lock_guard lock(g_mutex);
						g_shared.depth = g_depth.d;
						g_shared.depth_ox = g_depth.ox;
						g_shared.depth_oy = g_depth.oy;
						g_shared.depth_version++;
					}
				}
			}

			std::vector<hull_s> hulls;
			std::vector<body_s> bodies;
			std::vector<heli_s> helis;
			std::vector<splash_s> splashes;
			std::vector<blast_s> blasts;

			float px = 0.0f, py = 0.0f, pz = 0.0f;
			const bool have_player = ped && !natives::is_char_dead(ped);
			if (have_player) {
				natives::get_char_coordinates(ped, &px, &py, &pz);
			}

			const float k = settings::get().strength;

			g_time += dt;

			// everything rigid near the player: vehicles, peds and objects, each from its own pose and motion.
			// the simulation takes a new state 30 times a second: looked at no more often than that, kept in between
			static std::vector<hull_s> kept_hulls;
			static std::vector<body_s> kept_bodies;
			static std::vector<heli_s> kept_helis;
			static int kept_vehicles = 0;
			static float since_entities = 1.0f;
			since_entities += dt;

			int vehicles_seen = 0;
			if (have_player && since_entities < STEP * 0.9f)
			{
				hulls = kept_hulls;
				bodies = kept_bodies;
				helis = kept_helis;
				vehicles_seen = kept_vehicles;
			}
			else if (have_player)
			{
				since_entities = 0.0f;
				static std::uint32_t entity_pass = 0u;
				entity_pass++;
				void** const pools[3] = { game::addr.vehicle_pool, game::addr.ped_pool, game::addr.object_pool };
				constexpr float RANGE[3] = { 170.0f, 90.0f, 70.0f };
				int objects_done = 0;

				for (int pi = 0; pi < 3; pi++)
				{
					const auto pool = entity_pool(pools[pi]);
					if (!pool) {
						continue;
					}

					auto& hot = g_hot[pi];
					if (hot.size() != static_cast<size_t>(pool->count)) {
						hot.assign(static_cast<size_t>(pool->count), 1u);
					}

					for (int i = 0; i < pool->count; i++)
					{
						// free slot
						const std::int8_t flag = pool->flags[i];
						if (flag < 0)
						{
							hot[i] = 1u;
							continue;
						}

						// what is in or near the water is followed every frame, the rest every 4th (vehicles always: wakes
						// need their motion)
						if (pi != 0 && !hot[i] && ((static_cast<std::uint32_t>(i) + entity_pass) & 3u) != 0u) {
							continue;
						}

						const float* m = entity_matrix(pool, i);
						if (!m) {
							continue;
						}

						if (pi == 0) {
							vehicles_seen++;
						}

						const float x = m[12], y = m[13];
						const float ddx = x - px, ddy = y - py;
						if (!std::isfinite(x) || !std::isfinite(y) || ddx * ddx + ddy * ddy > RANGE[pi] * RANGE[pi]) {
							continue;
						}

						const int handle = (i << 8) | static_cast<std::uint8_t>(flag);

						// once per pool: slot + flag has to be the script handle
						if (!g_pool_checked[pi])
						{
							float cx = 0.0f, cy = 0.0f, cz = 0.0f;
							if (pi == 0) {
								natives::get_car_coordinates(handle, &cx, &cy, &cz);
							} else if (pi == 1) {
								natives::get_char_coordinates(handle, &cx, &cy, &cz);
							} else {
								natives::get_object_coordinates(handle, &cx, &cy, &cz);
							}

							// a ped in a vehicle reports the vehicle: checked with the next one
							if (pi == 1 && (std::abs(cx - x) > 0.5f || std::abs(cy - y) > 0.5f) && natives::is_char_in_any_car(handle)) {
								continue;
							}

							g_pool_ok[pi] = std::abs(cx - x) < 0.5f && std::abs(cy - y) < 0.5f;
							g_pool_checked[pi] = true;

							if (!g_pool_ok[pi]) {
								log::write("Entity pool %d: its handles do not match the script handles, these entities do not disturb the water.", pi);
							}
						}

						if (!g_pool_ok[pi]) {
							break;
						}

						// the player has his own body model
						if (pi == 1 && handle == ped) {
							continue;
						}

						// at most 128 objects a frame
						if (pi == 2 && ++objects_done > 128) {
							break;
						}

						hot[i] = rigid_entity(pi, handle, m, k, hulls, bodies, helis, splashes) ? 1u : 0u;
					}
				}

				// forget what is gone
				if (g_frame % 120u == 0u) {
					std::erase_if(g_tracks, [](const auto& it) { return g_frame - it.second.seen > 240u; });
				}

				kept_hulls = hulls;
				kept_bodies = bodies;
				kept_helis = helis;
				kept_vehicles = vehicles_seen;
			}

			// the player in the water
			if (have_player && !natives::is_char_in_any_car(ped))
			{
				float vx = 0.0f, vy = 0.0f, vz = 0.0f;
				natives::get_char_velocity(ped, &vx, &vy, &vz);

				// the velocity native reads ~0 for a swimming ped: horizontal speed from his movement, reset after a teleport
				if (g_player.has_pos && dt > 0.0f)
				{
					const float mx = (px - g_player.last_x) / dt, my = (py - g_player.last_y) / dt;
					if (mx * mx + my * my < 15.0f * 15.0f) {
						g_player.move_speed += (std::sqrt(mx * mx + my * my) - g_player.move_speed) * std::min(dt * 6.0f, 1.0f);
					} else {
						g_player.move_speed = 0.0f;
					}
				}

				g_player.last_x = px;
				g_player.last_y = py;
				g_player.has_pos = true;
				const float speed = std::max(std::sqrt(vx * vx + vy * vy), g_player.move_speed);

				float wh = 0.0f;
				const bool water_here = natives::get_water_height_no_waves(px, py, pz, &wh);
				const bool swimming = natives::is_char_swimming(ped);
				const float feet = pz - 1.0f;
				const float depth = water_here ? wh - feet : -1.0f;
				const bool in_water = swimming || depth > 0.05f;

				// jumped or fell in: the body punches a cavity at most of its entry speed, it rings out in short waves
				if (in_water && !g_player.was_in_water && g_player.vz < -1.5f)
				{
					const float v = std::min(-g_player.vz, 12.0f);
					splashes.push_back({ px, py, 0.7f, v * 0.8f * k });
					g_player.entry_ms = now_ms();
				}

				float heading = 0.0f;
				natives::get_char_heading(ped, &heading);
				const float h = heading * 0.0174532925f;

				g_pose.t += dt;
				g_pose.px = px;
				g_pose.py = py;
				g_pose.pz = pz;
				g_pose.wh = wh;
				g_pose.fx = -std::sin(h);
				g_pose.fy = std::cos(h);
				g_pose.speed = speed;
				g_pose.mode = !water_here ? body_mode_e::NONE
					: swimming ? (speed > 0.4f ? body_mode_e::CRAWL : body_mode_e::TREADING)
					: (in_water && depth < 1.4f) ? body_mode_e::WADING : body_mode_e::NONE;

				body_sources(wh, dt, k, bodies, splashes);

				g_player.was_in_water = in_water;
				g_player.vz = vz;
			}

			// explosions from the hook
			std::vector<explosion_s> explosions;
			{
				std::lock_guard lock(g_explosion_mutex);
				explosions.swap(g_explosions);
			}

			int near_water = 0;
			for (const auto& e : explosions)
			{
				float wh = 0.0f;
				if (!natives::get_water_height_no_waves(e.x, e.y, e.z, &wh)) {
					continue;
				}

				const float radius = e.radius > 0.1f ? e.radius : default_radius(e.type);
				const float height = e.z - wh;
				if (height < radius * 1.2f + 1.0f && height > -6.0f)
				{
					blasts.push_back({ e.x, e.y, radius * std::min(k, 2.0f), std::max(height, 0.0f) });
					near_water++;
				}
			}

			const int hull_count = static_cast<int>(hulls.size()), body_count = static_cast<int>(bodies.size());

			{
				std::lock_guard lock(g_mutex);
				g_shared.hulls = std::move(hulls);
				g_shared.bodies = std::move(bodies);
				g_shared.helis = std::move(helis);

				if (g_shared.splashes.size() < 256u) {
					g_shared.splashes.insert(g_shared.splashes.end(), splashes.begin(), splashes.end());
				}

				g_shared.blasts.insert(g_shared.blasts.end(), blasts.begin(), blasts.end());
				g_shared.game_dt = std::min(g_shared.game_dt + dt, 0.25f);
				g_work = true;
			}

			// the simulation steps by the game time handed over
			g_cv.notify_one();

			{
				std::lock_guard lock(g_stats_mutex);
				g_stats.hulls = hull_count;
				g_stats.bodies = body_count;
				g_stats.vehicles_seen = vehicles_seen;
				g_stats.pool_ok = g_pool_ok[0];
				g_stats.explosions += near_water;
				g_stats.splashes += static_cast<int>(splashes.size());
			}

			if (have_player) {
				log_status(vehicles_seen);
			}

			static bool coupled_logged = false;
			if (!coupled_logged && g_coupled.load())
			{
				coupled_logged = true;
				log::write("Our heights reach the game's water grid");
			}
		}

		bool create_hook(const char* name, const std::uintptr_t target, void* detour, void** original)
		{
			const MH_STATUS s = MH_CreateHook(reinterpret_cast<void*>(target), detour, original);
			if (s != MH_OK)
			{
				log::write("Hook %s at 0x%08X failed: %s", name, static_cast<unsigned>(target), MH_StatusToString(s));
				return false;
			}

			return true;
		}
	}

	bool init()
	{
		if (const MH_STATUS s = MH_Initialize(); s != MH_OK && s != MH_ERROR_ALREADY_INITIALIZED)
		{
			log::write("MinHook could not start: %s", MH_StatusToString(s));
			return false;
		}

		const auto& a = game::addr;
		const bool ok = create_hook("CWater::UpdateDynamicWater", a.water_task, reinterpret_cast<void*>(&water_task_hk), reinterpret_cast<void**>(&g_water_task_og))
			&& create_hook("CExplosion::AddExplosion", a.add_explosion, reinterpret_cast<void*>(&add_explosion_hk), reinterpret_cast<void**>(&g_add_explosion_og))
			&& create_hook("CWater::ProcessDynamicWater", a.water_process, reinterpret_cast<void*>(&water_process_hk), reinterpret_cast<void**>(&g_water_process_og));

		if (!ok)
		{
			MH_RemoveHook(MH_ALL_HOOKS);
			return false;
		}

		// the simulation thread waits for the first game frame
		std::thread(sim_thread).detach();

		if (const MH_STATUS s = MH_EnableHook(MH_ALL_HOOKS); s != MH_OK)
		{
			log::write("Enabling the hooks failed: %s", MH_StatusToString(s));
			MH_DisableHook(MH_ALL_HOOKS);
			MH_RemoveHook(MH_ALL_HOOKS);
			return false;
		}

		log::write("Hooks enabled: CWater::UpdateDynamicWater (task), CWater::ProcessDynamicWater (game thread), CExplosion::AddExplosion");
		return true;
	}

	stats_s get_stats()
	{
		stats_s s;
		{
			std::lock_guard lock(g_stats_mutex);
			s = g_stats;
		}

		s.wind = g_wind.load();
		s.ocean_hs = g_ocean_hs.load();
		s.wake_rms = g_wake_rms.load();
		s.ripple_rms = g_ripple_rms.load();
		s.sim_ms = g_sim_ms.load();
		s.coupled = g_coupled.load();
		return s;
	}
}
