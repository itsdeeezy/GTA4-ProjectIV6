#include "weather.hpp"
#include "game.hpp"
#include "log.hpp"
#include "natives.hpp"
#include "weather_sim.hpp"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace lw::weather
{
	namespace
	{
		using iv6rt::WeatherPage;

		std::wstring g_dir, g_winter_ini, g_own_ini;
		std::atomic<bool> g_on = true, g_water = true, g_forces = true, g_winter = false, g_ready = false, g_sky = false;
		std::atomic<float> g_rain = 0.0f; // mm an hour that fall where the camera is
		std::atomic<float> g_cam[3];
		std::atomic<float> g_hour = 12.0f;
		// The moon goes round in 29.53 days of the game's calendar.
		float moon_age(int month, int day)
		{
			const float days = static_cast<float>(month - 1) * 30.44f + static_cast<float>(day) + 4.0f;
			return std::fmod(days, 29.53f) / 29.53f;
		}
		// The year of New York over the calendar of the game: the same sums as in the winter script (VIWinter, Year.cs).
		struct year_s { float month; bool snow; };
		year_s year_of(int mode, int days, int day, int month)
		{
			static const int before[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
			const int n = before[std::clamp(month, 1, 12) - 1] + std::clamp(day, 1, 31) - 1;
			if (mode == 2) { return { 3.6f, false }; }
			if (mode == 3) { return { 6.5f, false }; }
			if (mode == 4) { return { 9.7f, false }; }
			if (mode != 1) { return { 0.7f, true }; }
			days = std::clamp(days, 1, 91);
			const float m = days >= 91 ? static_cast<float>(n) / 365.0f * 12.0f
				: std::fmod(11.0f + 12.0f * static_cast<float>(n % (4 * days)) / (4.0f * static_cast<float>(days)), 12.0f);
			const float w = std::fmod(m + 1.0f, 12.0f);
			return { m, w < 3.33f || w > 11.88f };
		}
		std::atomic<bool> g_drift{true};
		std::atomic<int> g_inside{0}; // 1 in a building, 2 in the open
		std::atomic<int> g_season = 0, g_season_days = 7;
		std::atomic<float> g_dull = 0.0f;
		std::atomic<float> g_shown = -1.0f; // month of the living year as the winter script shows it (VIWinter\year.txt), -1 = it has not said
		std::atomic<int> g_kind = 1, g_month = 6, g_day = 15;
		std::atomic<bool> g_clock = false;

		std::mutex g_view_mutex;             // what the game thread reads of the simulation
		std::unique_ptr<iv6w::Sim> g_view;

		std::mutex g_sea_mutex;
		sea_s g_sea;

		std::mutex g_page_mutex;             // one writer at a time; readers go by the sequence number
		WeatherPage* g_page = nullptr;

		struct writing_s
		{
			std::lock_guard<std::mutex> lock { g_page_mutex };
			writing_s() { InterlockedIncrement(&g_page->seq); }
			~writing_s() { InterlockedIncrement(&g_page->seq); }
		};

		// The script knows more than the date: on which day the year began, and that a season waits for the next start of the game.
		void read_year()
		{
			float shown = -1.0f;
			const size_t at = g_winter_ini.find_last_of(L'\\');
			FILE* f = nullptr;
			if (g_season == 1 && at != std::wstring::npos && !_wfopen_s(&f, (g_winter_ini.substr(0, at + 1) + L"year.txt").c_str(), L"r") && f)
			{
				char line[64];
				int mode = -1;
				while (std::fgets(line, sizeof(line), f))
				{
					std::sscanf(line, "shown=%f", &shown);
					std::sscanf(line, "mode=%d", &mode);
				}
				std::fclose(f);
				if (mode != 1 || !(shown >= 0.0f && shown <= 12.0f)) {
					shown = -1.0f;
				}
			}

			g_shown = shown;
		}

		void read_switches()
		{
			const auto get = [](const wchar_t* key, const int def)
				{
					const int own = static_cast<int>(GetPrivateProfileIntW(L"LivingWater", key, def, g_own_ini.c_str()));
					return static_cast<int>(GetPrivateProfileIntW(L"Winter", key, own, g_winter_ini.c_str()));
				};

			g_on = get(L"LocalWeather", 1) != 0;
			g_water = get(L"LivingWater", 0) != 0;
			g_forces = get(L"WindForces", 1) != 0;
			g_winter = GetFileAttributesW(g_winter_ini.c_str()) != INVALID_FILE_ATTRIBUTES && GetPrivateProfileIntW(L"Winter", L"Enabled", 1, g_winter_ini.c_str()) != 0;
			g_season = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Winter", L"Season", 0, g_winter_ini.c_str())), 0, 4);
			g_sky = GetPrivateProfileIntW(L"Winter", L"Sky", 0, g_winter_ini.c_str()) != 0;
			g_drift = GetPrivateProfileIntW(L"Winter", L"Drift", 1, g_winter_ini.c_str()) != 0;
			g_season_days = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Winter", L"SeasonDays", 7, g_winter_ini.c_str())), 1, 91);
			read_year();
		}

		bool open_page()
		{
			wchar_t name[64];
			swprintf_s(name, L"Local\\IV6Weather_%lu", GetCurrentProcessId());
			const HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(WeatherPage), name);
			if (!map) {
				return false;
			}

			g_page = static_cast<WeatherPage*>(MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(WeatherPage)));
			return g_page != nullptr;
		}

		/// how far the water reaches upwind of a place, and how much of the ocean it sees
		void look_over_water(const iv6w::Sim& s, const float x, const float y, const float dir, float& fetch, float& open)
		{
			const auto reach = [&](const float a, const float most)
				{
					const float dx = -std::cos(a), dy = -std::sin(a);
					bool seen = false;
					float d = 0.0f;
					for (; d < most; d += 60.0f)
					{
						const float px = x + dx * d, py = y + dy * d;
						if (std::abs(px) > 7900.0f || std::abs(py) > 7900.0f) {
							return most;
						}

						// a camera on the quay looks at the water in front of it
						const bool land = iv6w::Sim::cell(s.land, px, py) > 0.5f;
						if (!land) {
							seen = true;
						} else if (seen || d > 300.0f) {
							break;
						}
					}

					return d;
				};

			// waves come in from a fan around the wind, each direction counts with the square of its cosine
			float sum = 0.0f, weight = 0.0f;
			for (int i = -4; i <= 4; i++)
			{
				const float off = static_cast<float>(i) * 0.17453f, c = std::cos(off);
				sum += reach(dir + off, 25000.0f) * c * c;
				weight += c * c;
			}

			fetch = std::clamp(sum / weight, 250.0f, 25000.0f);

			// the Atlantic lies to the south and east
			float o = 0.0f;
			for (int i = 0; i < 7; i++) {
				o += std::min(1.0f, reach(1.5708f + 0.6f - static_cast<float>(i) * 0.1f + (i > 3 ? 0.9f : 0.0f), 5000.0f) / 5000.0f);
			}
			open = o / 7.0f;
		}

		void loop()
		{
			SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);

			auto sim = std::make_unique<iv6w::Sim>();
			{
				char path[MAX_PATH * 2] = {};
				WideCharToMultiByte(CP_ACP, 0, (g_dir + L"\\LivingWater.city").c_str(), -1, path, sizeof(path) - 1, nullptr, nullptr);
				if (!sim->open(path)) {
					log::write("Weather: LivingWater.city is missing or damaged, the wind knows no houses and no shore");
				}
			}

			{
				auto view = std::make_unique<iv6w::Sim>(*sim);
				std::lock_guard lock(g_view_mutex);
				g_view = std::move(view);
			}

			const auto local = std::make_unique<WeatherPage>();
			std::memset(static_cast<void*>(local.get()), 0, sizeof(WeatherPage));

			auto last = std::chrono::steady_clock::now();
			float hour_before = -1.0f, sea_x = 0.0f, sea_y = 0.0f, ms = 0.0f;
			int step = 0;
			bool sea_known = false;

			while (true)
			{
				Sleep(500);
				if (step++ % 4 == 0) {
					read_switches();
				}

				const auto now = std::chrono::steady_clock::now();
				const float dt = std::min(std::chrono::duration<float>(now - last).count(), 1.0f);
				last = now;

				if (!g_clock.exchange(false)) {
					continue; // paused or loading: the sky waits as well
				}

				if (!g_on)
				{
					if (g_ready.exchange(false))
					{
						writing_s w;
						g_page->magic = 0;
					}
					continue;
				}

				const float hour = g_hour;
				float passed = hour_before < 0.0f ? 0.0f : std::fmod(hour - hour_before + 24.0f, 24.0f) * 3600.0f;
				hour_before = hour;
				if (passed > 12.0f * 3600.0f) {
					passed = 0.0f; // the clock was set back
				}

				year_s year = year_of(g_season, g_season_days, g_day, g_month);
				if (const float shown = g_shown; shown >= 0.0f)
				{
					const float w = std::fmod(shown + 1.0f, 12.0f);
					year = { shown, w < 3.33f || w > 11.88f };
				}

				const bool winter = g_winter && year.snow;
				sim->cold_mode = winter ? 1 : 0;
				const float date = g_season != 0 ? year.month : winter ? 0.7f : static_cast<float>(g_month - 1) + static_cast<float>(g_day) / 31.0f;

				const auto t0 = std::chrono::steady_clock::now();
				if (!g_ready) {
					// the day is already going on when a game is loaded
					for (int i = 0; i < 90; i++) { sim->tick(1.0f, 30.0f, g_kind, hour, date); }
				}
				sim->tick(std::max(dt, 0.1f), passed, g_kind, hour, date);

				// the game changes its weather within a minute: the air needs some of its own time to follow, so it gets it
				{
					static int kind_before = -1;
					static float hurry = 0.0f;
					if (kind_before != g_kind) { kind_before = g_kind; hurry = 25.0f; }
					if (hurry > 0.0f)
					{
						hurry -= std::max(dt, 0.1f);
						for (int i = 0; i < 2; i++) { sim->tick(1.0f, 12.0f, g_kind, hour, date); }
					}
				}

				{
					std::lock_guard lock(g_view_mutex);
					g_view->w = sim->w; g_view->cold = sim->cold;
					g_view->now = sim->now; g_view->windDir = sim->windDir; g_view->breeze = sim->breeze;
					g_view->slow[0] = sim->slow[0]; g_view->slow[1] = sim->slow[1];
				}

				const float x = g_cam[0], y = g_cam[1];

				// the sea follows the wind over minutes; a new place has its own sea
				{
					sea_s want;
					float wx, wy;
					sim->wind(x, y, 10.0f, wx, wy);
					want.wind = std::hypot(wx, wy) * (1.0f + 0.35f * iv6w::Sim::cell(sim->land, x, y)); // over the water, not over the houses beside it
					want.dir = std::atan2(wy, wx);
					look_over_water(*sim, x, y, want.dir, want.fetch, want.open);

					std::lock_guard lock(g_sea_mutex);
					const bool jump = !sea_known || std::hypot(x - sea_x, y - sea_y) > 250.0f;
					const float e = jump ? 1.0f : 1.0f - std::exp(-dt / 70.0f);
					g_sea.wind += (want.wind - g_sea.wind) * e;
					g_sea.dir += std::remainder(want.dir - g_sea.dir, 6.2831853f) * e;
					g_sea.fetch += (want.fetch - g_sea.fetch) * (jump ? 1.0f : 1.0f - std::exp(-dt / 20.0f));
					g_sea.open += (want.open - g_sea.open) * (jump ? 1.0f : 1.0f - std::exp(-dt / 20.0f));
					sea_known = true;
					sea_x = x; sea_y = y;
				}

				sim->page(*local, x, y);
				local->winter = winter ? 1.0f : 0.0f; local->month = date;
				local->clarity = 1.2f; // the harbour: about a metre of sight

				{
					writing_s w;
					constexpr size_t head = offsetof(WeatherPage, hour), sea_at = offsetof(WeatherPage, seaHeight);
					std::memcpy(reinterpret_cast<char*>(g_page) + head, reinterpret_cast<const char*>(local.get()) + head, sea_at - head);
					g_page->seaWind[0] = local->seaWind[0]; g_page->seaWind[1] = local->seaWind[1];
					g_page->winter = local->winter; g_page->clarity = local->clarity; g_page->moon = moon_age(g_month, g_day); g_page->month = local->month; g_page->season = static_cast<float>(g_season); g_page->drift = g_drift ? 1.0f : 0.0f; g_page->inside = static_cast<float>(g_inside.load()); g_page->dull = g_dull.load();
					std::memcpy(g_page->sky, local->sky, sizeof(local->sky));
					std::memcpy(g_page->ground, local->ground, sizeof(local->ground));
					g_page->magic = iv6rt::WEATHER_MAGIC;
				}
				g_rain = winter ? -1.0f : local->rain;
				g_ready = true;

				ms += (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count() - ms) * 0.1f;
				if (step % 60 == 0)
				{
					log::write("Weather %d at %.1f h: %.1f C, humidity %.0f %%, wind %.1f m/s, sea breeze %.1f, heat island %.1f, cover %.2f, rain %.1f snow %.1f mm/h, fog %.2f; sea wind %.1f fetch %.0f m open %.2f; %.1f ms a step",
						g_kind.load(), hour, local->temperature, local->humidity * 100.0f, std::hypot(local->wind[0][0], local->wind[0][1]), sim->breeze, sim->city4,
						local->cover, local->rain, local->snow, local->fog, g_sea.wind, g_sea.fetch, g_sea.open, ms);
				}
			}
		}

		// ---- what the wind does to the vehicle of the player ---------------------------------------------------------------

		struct ride_s
		{
			int car = 0;
			bool heli = false, boat = false, plane = false;
			float mass = 0.0f, side = 4.0f;  // kg, m2 seen from the side
			float ax = 0.0f, ay = 0.0f, az = 0.0f;
		};

		ride_s g_ride;

		void push_ride(const float dt, const int ped)
		{
			int car = 0;
			if (ped && natives::is_char_in_any_car(ped)) {
				natives::get_car_char_is_using(ped, &car);
			}

			if (!car)
			{
				g_ride = {};
				return;
			}

			if (car != g_ride.car)
			{
				g_ride = {};
				g_ride.car = car;
				std::uint32_t model = 0u;
				natives::get_car_model(car, &model);
				g_ride.heli = natives::is_this_model_a_heli(model);
				g_ride.boat = natives::is_this_model_a_boat(model);
				g_ride.plane = natives::is_this_model_a_plane(model);
				natives::get_car_mass(car, &g_ride.mass);
				natives::vec3_s mn, mx;
				natives::get_model_dimensions(model, &mn, &mx);
				g_ride.side = std::clamp((mx.y - mn.y) * (mx.z - mn.z) * 0.45f, 2.0f, 60.0f);
			}

			if (!(g_ride.heli || g_ride.boat || g_ride.plane) || g_ride.mass < 100.0f || dt <= 0.0f) {
				return;
			}

			natives::vec3_s p, v;
			natives::get_car_coordinates(car, &p.x, &p.y, &p.z);
			natives::get_car_speed_vector(car, &v);

			float ground = 0.0f;
			if (!natives::get_ground_z_for_3d_coord(p.x, p.y, p.z + 0.5f, &ground)) {
				ground = 0.0f;
			}

			if ((g_ride.heli || g_ride.plane) && p.z - ground < 2.5f)
			{
				g_ride.ax = g_ride.ay = g_ride.az = 0.0f;
				return;
			}

			float shake = 0.1f;
			iv6w::V3 w;
			{
				std::lock_guard lock(g_view_mutex);
				if (!g_view) {
					return;
				}

				w = g_view->air(p.x, p.y, p.z, std::max(ground, 0.0f), shake);
				const float s = std::hypot(w.x, w.y), rel = std::hypot(v.x - w.x, v.y - w.y);
				g_view->gusts(dt, std::max(s, rel));
				const float a = shake * std::max(s, 1.0f);
				w.x += g_view->turb[0] * a; w.y += g_view->turb[1] * a; w.z += g_view->turb[2] * a * 0.55f;
			}

			// the game flies and sails in still air: only what the moving air adds
			const float rx = w.x - v.x, ry = w.y - v.y, r = std::hypot(rx, ry), still = std::hypot(v.x, v.y);
			const float drag = 0.5f * 1.2f * g_ride.side * (g_ride.boat ? 0.9f : 0.8f) / g_ride.mass;
			float ax = drag * (rx * r + v.x * still), ay = drag * (ry * r + v.y * still), az = 0.0f;
			if (g_ride.heli)
			{
				// the rotor is carried along with the air (a hovering machine drifts up to the speed of the wind in about 12 s),
				// rising air under the disc lifts it: thrust changes by about w / 2.6 vi, vi near 10 m/s
				ax += w.x / 12.0f;
				ay += w.y / 12.0f;
				az = 9.81f * w.z / 26.0f;
			}
			else if (g_ride.plane) {
				az = 9.81f * 0.5f * 1.2f * std::hypot(v.x, v.y) * 5.0f * w.z / 3000.0f;
			}

			const float most = g_ride.boat ? 1.2f : 3.0f, m = std::sqrt(ax * ax + ay * ay + az * az);
			const float k = m > most ? most / m : 1.0f, e = 1.0f - std::exp(-dt / 0.15f);
			g_ride.ax += (ax * k - g_ride.ax) * e;
			g_ride.ay += (ay * k - g_ride.ay) * e;
			g_ride.az += (az * k - g_ride.az) * e;
			natives::push_car(car, g_ride.ax, g_ride.ay, g_ride.az, g_ride.mass, dt, g_ride.boat ? 0.3f : 0.4f);

			static float since = 0.0f;
			if ((since += dt) > 5.0f)
			{
				since = 0.0f;
				log::write("Wind on the %s: %.1f %.1f %.1f m/s, shake %.2f, pushes %.2f %.2f %.2f m/s2, speed %.1f %.1f %.1f, %.0f kg", g_ride.boat ? "boat" : g_ride.heli ? "helicopter" : "plane",
					w.x, w.y, w.z, shake, g_ride.ax, g_ride.ay, g_ride.az, v.x, v.y, v.z, g_ride.mass);
			}
		}

		/// ForceTest=1: what one push does, once, to the car the player sits in
		void force_test(const float dt, const int ped)
		{
			static int phase = GetPrivateProfileIntW(L"LivingWater", L"ForceTest", 0, g_own_ini.c_str()) ? 0 : 99;
			static float t = 0.0f;
			static natives::vec3_s before;
			static float mass = 0.0f;
			if (phase >= 8 || !ped || !natives::is_char_in_any_car(ped)) {
				return;
			}

			int car = 0;
			natives::get_car_char_is_using(ped, &car);
			natives::vec3_s v;
			natives::get_car_speed_vector(car, &v);
			if ((phase & 1) == 0)
			{
				if ((t += dt) < 2.0f) {
					return;
				}

				t = 0.0f;
				before = v;
				natives::get_car_mass(car, &mass);
				natives::raw_push(car, phase / 2, 0.0f, 0.0f, phase / 2 == 0 ? mass * 20.0f : phase / 2 == 1 ? 1.0f : phase / 2 == 2 ? mass : 1.0f);
				phase++;
			}
			else if ((t += dt) > 0.03f)
			{
				log::write("Force test, type %d, mass %.0f: vertical speed %.3f -> %.3f after %.3f s", phase / 2, mass, before.z, v.z, t);
				t = 0.0f;
				phase++;
			}
		}
	}

	void start(const wchar_t* dir)
	{
		g_dir = dir;
		g_own_ini = g_dir + L"\\LivingWater.ini";
		g_winter_ini = g_dir + L"\\VIWinter\\VIWinter.ini";
		read_switches();
		if (!open_page())
		{
			log::write("Weather: no shared page, it stays off");
			return;
		}

		std::thread([]
			{
				try {
					loop();
				}
				catch (const std::exception& e)
				{
					log::write("Weather stopped: %s", e.what());
					g_ready = false;
				}
			}).detach();
	}

	bool water_on() { return g_water; }
	bool on() { return g_ready; }

	void camera(const float x, const float y, const float z)
	{
		g_cam[0] = x;
		g_cam[1] = y;
		g_cam[2] = z;
	}

	void frame(const float dt, const int ped)
	{
		// in a building or in the open: the renderer lets the sky into dark places only where its rays know all walls
		static float look = 0.0f;
		if (ped && (look -= dt) <= 0.0f)
		{
			look = 0.3f;
			int room = 0;
			natives::get_interior_from_char(ped, &room);
			g_inside = room ? 1 : 2;
		}

		static float since = 1.0f;
		if ((since += dt) > 0.25f)
		{
			since = 0.0f;
			std::uint32_t h = 12u, m = 0u, kind = 1u, day = 15u, month = 6u;
			natives::get_time_of_day(&h, &m);
			natives::get_current_weather(&kind);
			natives::get_current_date(&day, &month);
			if (h < 24u && m < 60u) { g_hour = static_cast<float>(h) + static_cast<float>(m) / 60.0f; }
			if (kind < 8u)
			{
				g_kind = static_cast<int>(kind);
				const float want = kind >= 3u ? 1.0f : kind == 2u ? 0.35f : 0.0f, was = g_dull.load(); // the game fades from one weather to the next
				g_dull = was + (want - was) * 0.03f;
			}
			if (month >= 1u && month <= 12u && day >= 1u && day <= 31u) { g_month = static_cast<int>(month); g_day = static_cast<int>(day); }
			g_clock = true;
		}

		// The shower over this street decides how hard it rains here, not the weather of the whole city. In winter it snows: the snow does that.
		if (game::addr.rain && g_ready && g_on && g_sky && g_rain >= 0.0f)
		{
			static float falls = 0.0f;
			const float want = std::clamp(std::pow(g_rain.load() / 9.0f, 0.6f), 0.0f, 1.0f);
			falls += (want - falls) * std::min(1.0f, dt / 3.0f);
			*game::addr.rain = falls < 0.02f ? 0.0f : falls;
		}

		force_test(dt, ped);
		if (g_ready && g_forces) {
			push_ride(dt, ped);
		}
	}

	bool sea(sea_s& out)
	{
		if (!g_ready) {
			return false;
		}

		std::lock_guard lock(g_sea_mutex);
		out = g_sea;
		return true;
	}

	void publish_waves(const float* grid, const unsigned char* foam, const int bx, const int by, const float hs, const float whitecaps, const float level)
	{
		if (!g_page || !g_ready) {
			return;
		}

		writing_s w;
		g_page->waveX = bx;
		g_page->waveY = by;
		g_page->seaHeight = hs;
		g_page->whitecaps = whitecaps;
		g_page->seaLevel = level;
		// switched off, the game has its own water and the renderer must not see ours
		if (g_water)
		{
			std::memcpy(g_page->waves, grid, sizeof(g_page->waves));
			std::memcpy(g_page->foam, foam, sizeof(g_page->foam));
		}
		else
		{
			std::memset(g_page->waves, 0, sizeof(g_page->waves));
			std::memset(g_page->foam, 0, sizeof(g_page->foam));
		}
	}
}
