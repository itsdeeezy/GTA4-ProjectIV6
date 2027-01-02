#include "natives.hpp"
#include "log.hpp"

#include <windows.h>
#include <cstddef>
#include <cstring>
#include <type_traits>

// GTA IV hands a native one pointer to a call context (cdecl):
//   +0x00 return values, +0x04 argument count, +0x08 arguments (4 bytes each), +0x0C count of vector arguments,
//   +0x10 the caller's Vector3 pointers (4), +0x20 aligned Vector4 copies the native works on (4 x 16 bytes).
// Natives with Vector3* arguments copy them into the aligned slots, write their results there (all 16 bytes) and leave
// the copy back to the caller (the script VM does it after every native): we do the same after each call.

namespace lw::natives
{
	namespace
	{
		struct alignas(16) vec4_s
		{
			float x, y, z, w;
		};

		struct context_s
		{
			std::uint32_t* ret;
			std::uint32_t arg_count;
			std::uint32_t* args;
			std::uint32_t vec_count;
			float* vec_dst[4];
			vec4_s vec_tmp[4];
		};

		static_assert(offsetof(context_s, ret) == 0x00);
		static_assert(offsetof(context_s, arg_count) == 0x04);
		static_assert(offsetof(context_s, args) == 0x08);
		static_assert(offsetof(context_s, vec_count) == 0x0C);
		static_assert(offsetof(context_s, vec_dst) == 0x10);
		static_assert(offsetof(context_s, vec_tmp) == 0x20);
		static_assert(sizeof(void*) == 4, "GTA IV is 32 bit");

		using handler_t = void(__cdecl*)(context_s*);
		using lookup_t = handler_t(__stdcall*)(std::uint32_t);

		enum id_e
		{
			GET_PLAYER_ID,
			CONVERT_INT_TO_PLAYERINDEX,
			GET_PLAYER_CHAR,
			IS_PLAYER_PLAYING,
			IS_CHAR_DEAD,
			IS_CHAR_IN_ANY_CAR,
			IS_CHAR_SWIMMING,
			GET_CHAR_COORDINATES,
			GET_INTERIOR_FROM_CHAR,
			GET_CHAR_HEADING,
			GET_CHAR_VELOCITY,
			GET_CAR_COORDINATES,
			GET_CAR_MODEL,
			GET_CAR_MASS,
			GET_DRIVER_OF_CAR,
			GET_OBJECT_COORDINATES,
			GET_OBJECT_MODEL,
			GET_OBJECT_MASS,
			GET_MODEL_DIMENSIONS,
			IS_THIS_MODEL_A_BOAT,
			IS_THIS_MODEL_A_HELI,
			IS_THIS_MODEL_A_PLANE,
			GET_WATER_HEIGHT_NO_WAVES,
			GET_GROUND_Z_FOR_3D_COORD,
			GET_CAR_CHAR_IS_USING,
			GET_CAR_SPEED_VECTOR,
			APPLY_FORCE_TO_CAR,
			GET_TIME_OF_DAY,
			GET_CURRENT_WEATHER,
			GET_CURRENT_DATE,
			NATIVE_COUNT
		};

		struct native_s
		{
			const char* name;
			std::uint32_t hash;
		};

		constexpr native_s NATIVES[NATIVE_COUNT] =
		{
			{ "GET_PLAYER_ID", 0x62E319C6u },
			{ "CONVERT_INT_TO_PLAYERINDEX", 0x5996315Eu },
			{ "GET_PLAYER_CHAR", 0x511454A9u },
			{ "IS_PLAYER_PLAYING", 0x08274BA4u },
			{ "IS_CHAR_DEAD", 0x6A6B4F18u },
			{ "IS_CHAR_IN_ANY_CAR", 0x71184DA3u },
			{ "IS_CHAR_SWIMMING", 0x75D21B78u },
			{ "GET_CHAR_COORDINATES", 0x2B5C06E6u },
			{ "GET_INTERIOR_FROM_CHAR", 0x028227F7u },
			{ "GET_CHAR_HEADING", 0x057A3AC7u },
			{ "GET_CHAR_VELOCITY", 0x3B977FD4u },
			{ "GET_CAR_COORDINATES", 0x2D432EABu },
			{ "GET_CAR_MODEL", 0x5FF84497u },
			{ "GET_CAR_MASS", 0x5D7C4F08u },
			{ "GET_DRIVER_OF_CAR", 0x22457083u },
			{ "GET_OBJECT_COORDINATES", 0x49DA4F9Eu },
			{ "GET_OBJECT_MODEL", 0x5CC55619u },
			{ "GET_OBJECT_MASS", 0x0B8B3941u },
			{ "GET_MODEL_DIMENSIONS", 0x191B7021u },
			{ "IS_THIS_MODEL_A_BOAT", 0x43CC0913u },
			{ "IS_THIS_MODEL_A_HELI", 0x62EA75E0u },
			{ "IS_THIS_MODEL_A_PLANE", 0x176F4D4Cu },
			{ "GET_WATER_HEIGHT_NO_WAVES", 0x67C82864u },
			{ "GET_GROUND_Z_FOR_3D_COORD", 0x6D902EE3u },
			{ "GET_CAR_CHAR_IS_USING", 0x1B067237u },
			{ "GET_CAR_SPEED_VECTOR", 0x112E7FB1u },
			{ "APPLY_FORCE_TO_CAR", 0x434611A3u },
			{ "GET_TIME_OF_DAY", 0x384B3876u },
			{ "GET_CURRENT_WEATHER", 0x27E421EAu },
			{ "GET_CURRENT_DATE", 0x2E5B068Fu },
		};

		lookup_t g_lookup = nullptr;
		const std::uint32_t* g_count = nullptr;
		handler_t g_handlers[NATIVE_COUNT] = {};
		bool g_missing_logged[NATIVE_COUNT] = {};
		bool g_faulted = false;

		/// no C++ objects in here: structured exception handling only
		bool guarded_call(const handler_t fn, context_s* ctx, DWORD* code)
		{
			__try
			{
				fn(ctx);
				return true;
			}
			__except (EXCEPTION_EXECUTE_HANDLER)
			{
				*code = GetExceptionCode();
				return false;
			}
		}

		handler_t handler(const id_e id)
		{
			if (g_handlers[id]) {
				return g_handlers[id];
			}

			if (!g_lookup || !g_count || *g_count == 0u) {
				return nullptr;
			}

			g_handlers[id] = g_lookup(NATIVES[id].hash);
			if (!g_handlers[id] && !g_missing_logged[id])
			{
				g_missing_logged[id] = true;
				log::write("Native %s (0x%08X) is not registered", NATIVES[id].name, NATIVES[id].hash);
			}

			return g_handlers[id];
		}

		class call_s
		{
		public:
			template <typename... A>
			explicit call_s(const A... a)
			{
				static_assert(sizeof...(A) <= 16);
				(push(a), ...);
			}

			/// false when the native is unknown or faulted (results stay 0)
			bool run(const id_e id)
			{
				if (g_faulted) {
					return false;
				}

				const handler_t fn = handler(id);
				if (!fn) {
					return false;
				}

				std::memset(&ctx_, 0, sizeof(ctx_));
				ctx_.ret = ret_;
				ctx_.args = args_;
				ctx_.arg_count = count_;

				DWORD code = 0u;
				if (!guarded_call(fn, &ctx_, &code))
				{
					g_faulted = true;
					log::write("Native %s faulted (exception 0x%08X): no more native calls, the water keeps only the wind sea", NATIVES[id].name, static_cast<unsigned>(code));
					return false;
				}

				// results of Vector3 arguments: xyz back to the caller's vectors
				const std::uint32_t n = ctx_.vec_count < 4u ? ctx_.vec_count : 4u;
				for (std::uint32_t i = 0u; i < n; i++)
				{
					if (float* dst = ctx_.vec_dst[i]; dst)
					{
						dst[0] = ctx_.vec_tmp[i].x;
						dst[1] = ctx_.vec_tmp[i].y;
						dst[2] = ctx_.vec_tmp[i].z;
					}
				}

				return true;
			}

			int ret_int() const { return static_cast<int>(ret_[0]); }
			bool ret_bool() const { return ret_[0] != 0u; }

		private:
			template <typename T>
			void push(const T v)
			{
				static_assert(sizeof(T) <= 4 && std::is_trivially_copyable_v<T>, "native arguments are 4 bytes");
				std::uint32_t slot = 0u;
				std::memcpy(&slot, &v, sizeof(T));
				args_[count_++] = slot;
			}

			context_s ctx_ {};
			std::uint32_t args_[16] = {};
			std::uint32_t ret_[4] = {};
			std::uint32_t count_ = 0u;
		};

		template <typename... A>
		int call_int(const id_e id, const A... a)
		{
			call_s c(a...);
			return c.run(id) ? c.ret_int() : 0;
		}

		template <typename... A>
		bool call_bool(const id_e id, const A... a)
		{
			call_s c(a...);
			return c.run(id) && c.ret_bool();
		}

		template <typename... A>
		void call_void(const id_e id, const A... a)
		{
			call_s c(a...);
			c.run(id);
		}
	}

	void init(void* lookup, const std::uint32_t* count)
	{
		g_lookup = reinterpret_cast<lookup_t>(lookup);
		g_count = count;
	}

	bool ready() {
		return g_lookup && g_count && *g_count != 0u && !g_faulted;
	}

	void get_car_char_is_using(const ped_t ped, vehicle_t* car) { call_void(GET_CAR_CHAR_IS_USING, ped, car); }
	void get_car_speed_vector(const vehicle_t car, vec3_s* v)
	{
		call_s c(car, v, 0);
		c.run(GET_CAR_SPEED_VECTOR);
	}
	void raw_push(const vehicle_t car, const int type, const float x, const float y, const float z) {
		call_void(APPLY_FORCE_TO_CAR, car, type, x, y, z, 0.0f, 0.0f, 0.0f, 0, 0, 1, 1);
	}
	void push_car(const vehicle_t car, const float ax, const float ay, const float az, const float mass, const float dt, const float up)
	{
		(void)mass;
		// type 3: a change of speed for the whole body, up = above the centre, it leans with the gust
		call_void(APPLY_FORCE_TO_CAR, car, 3, ax * dt, ay * dt, az * dt, 0.0f, 0.0f, up, 0, 0, 1, 1);
	}
	void get_time_of_day(std::uint32_t* h, std::uint32_t* m) { call_void(GET_TIME_OF_DAY, h, m); }
	void get_current_weather(std::uint32_t* w) { call_void(GET_CURRENT_WEATHER, w); }
	void get_current_date(std::uint32_t* day, std::uint32_t* month) { call_void(GET_CURRENT_DATE, day, month); }

	int get_player_id() { return call_int(GET_PLAYER_ID); }
	player_t convert_int_to_playerindex(const int id) { return call_int(CONVERT_INT_TO_PLAYERINDEX, id); }
	void get_player_char(const player_t player, ped_t* ped) { call_void(GET_PLAYER_CHAR, player, ped); }
	bool is_player_playing(const player_t player) { return call_bool(IS_PLAYER_PLAYING, player); }
	bool is_char_dead(const ped_t ped) { return call_bool(IS_CHAR_DEAD, ped); }
	bool is_char_in_any_car(const ped_t ped) { return call_bool(IS_CHAR_IN_ANY_CAR, ped); }
	bool is_char_swimming(const ped_t ped) { return call_bool(IS_CHAR_SWIMMING, ped); }
	void get_interior_from_char(const ped_t ped, int* interior) { call_void(GET_INTERIOR_FROM_CHAR, ped, interior); }
	void get_char_coordinates(const ped_t ped, float* x, float* y, float* z) { call_void(GET_CHAR_COORDINATES, ped, x, y, z); }
	void get_char_heading(const ped_t ped, float* heading) { call_void(GET_CHAR_HEADING, ped, heading); }
	void get_char_velocity(const ped_t ped, float* x, float* y, float* z) { call_void(GET_CHAR_VELOCITY, ped, x, y, z); }
	void get_car_coordinates(const vehicle_t car, float* x, float* y, float* z) { call_void(GET_CAR_COORDINATES, car, x, y, z); }
	void get_car_model(const vehicle_t car, std::uint32_t* model) { call_void(GET_CAR_MODEL, car, model); }
	void get_car_mass(const vehicle_t car, float* mass) { call_void(GET_CAR_MASS, car, mass); }
	void get_driver_of_car(const vehicle_t car, ped_t* driver) { call_void(GET_DRIVER_OF_CAR, car, driver); }
	void get_object_coordinates(const int object, float* x, float* y, float* z) { call_void(GET_OBJECT_COORDINATES, object, x, y, z); }
	void get_object_model(const int object, std::uint32_t* model) { call_void(GET_OBJECT_MODEL, object, model); }
	void get_object_mass(const int object, float* mass) { call_void(GET_OBJECT_MASS, object, mass); }
	void get_model_dimensions(const std::uint32_t model, vec3_s* min, vec3_s* max) { call_void(GET_MODEL_DIMENSIONS, model, min, max); }
	bool is_this_model_a_boat(const std::uint32_t model) { return call_bool(IS_THIS_MODEL_A_BOAT, model); }
	bool is_this_model_a_heli(const std::uint32_t model) { return call_bool(IS_THIS_MODEL_A_HELI, model); }
	bool is_this_model_a_plane(const std::uint32_t model) { return call_bool(IS_THIS_MODEL_A_PLANE, model); }
	bool get_water_height_no_waves(const float x, const float y, const float z, float* height) { return call_bool(GET_WATER_HEIGHT_NO_WAVES, x, y, z, height); }
	bool get_ground_z_for_3d_coord(const float x, const float y, const float z, float* ground_z) { return call_bool(GET_GROUND_Z_FOR_3D_COORD, x, y, z, ground_z); }
}
