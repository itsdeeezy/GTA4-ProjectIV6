#pragma once
#include <cstdint>

// calls the game's script natives directly (game thread only)
namespace lw::natives
{
	struct vec3_s
	{
		float x = 0.0f, y = 0.0f, z = 0.0f;
	};

	using player_t = int;
	using ped_t = int;
	using vehicle_t = int;

	/// lookup: the game's __stdcall native handler lookup, count: its hash table size
	void init(void* lookup, const std::uint32_t* count);

	/// natives are registered and none of our calls faulted
	bool ready();

	void get_car_char_is_using(ped_t ped, vehicle_t* car);
	void get_car_speed_vector(vehicle_t car, vec3_s* v);
	void raw_push(vehicle_t car, int type, float x, float y, float z);

	/// what an acceleration (m/s2) adds in one frame, working a little above the centre
	void push_car(vehicle_t car, float ax, float ay, float az, float mass, float dt, float up);
	void get_time_of_day(std::uint32_t* h, std::uint32_t* m);
	void get_current_weather(std::uint32_t* w);
	void get_current_date(std::uint32_t* day, std::uint32_t* month);

	int get_player_id();
	player_t convert_int_to_playerindex(int id);
	void get_player_char(player_t player, ped_t* ped);
	bool is_player_playing(player_t player);
	bool is_char_dead(ped_t ped);
	bool is_char_in_any_car(ped_t ped);
	bool is_char_swimming(ped_t ped);
	void get_interior_from_char(ped_t ped, int* interior);
	void get_char_coordinates(ped_t ped, float* x, float* y, float* z);
	void get_char_heading(ped_t ped, float* heading);
	void get_char_velocity(ped_t ped, float* x, float* y, float* z);
	void get_car_coordinates(vehicle_t car, float* x, float* y, float* z);
	void get_car_model(vehicle_t car, std::uint32_t* model);
	void get_car_mass(vehicle_t car, float* mass);
	void get_driver_of_car(vehicle_t car, ped_t* driver);
	void get_object_coordinates(int object, float* x, float* y, float* z);
	void get_object_model(int object, std::uint32_t* model);
	void get_object_mass(int object, float* mass);
	void get_model_dimensions(std::uint32_t model, vec3_s* min, vec3_s* max);
	bool is_this_model_a_boat(std::uint32_t model);
	bool is_this_model_a_heli(std::uint32_t model);
	bool is_this_model_a_plane(std::uint32_t model);
	bool get_water_height_no_waves(float x, float y, float z, float* height);
	bool get_ground_z_for_3d_coord(float x, float y, float z, float* ground_z);
}
