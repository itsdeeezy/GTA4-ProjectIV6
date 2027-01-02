#pragma once
// The weather of the whole city, from the game's side to the 64-bit renderer. Included by both. Project IV6, our own code.
#include <windows.h>
namespace iv6rt {
constexpr int WEATHER=128;constexpr float WEATHER_CELL=125.f;      // 16 x 16 km round (0,0), world x to the right, y up
constexpr int WAVES=100;
struct WeatherPage {
 DWORD magic;volatile LONG seq;      // odd while it is being written
 float hour,night,temperature,humidity;            // 0..24, 0..1, C, 0..1 at the camera
 float wind[3][2];                                 // m/s: at the ground (10 m), at 1 km, at 3 km
 float gust,cover,rain,snow,fog,base;              // at the camera: m/s on top, 0..1, mm/h, mm/h, 0..1, height of the cloud base in m
 float bolt[4];                                    // x, y, strength, seconds ago
 float seaHeight,whitecaps,seaWind[2],moon,seaLevel,clarity,winter;      // m, share of the surface, m/s, 0..1 age of the moon (0 new, .5 full), z, Secchi depth in m, 1 = our winter is on
 int waveX,waveY;                                  // world corner of the wave grid (2 m cells)
 unsigned char sky[WEATHER*WEATHER*4];             // cover, tower 0..255, rain or snow mm/h*5, fog
 unsigned char ground[WEATHER*WEATHER*4];          // water on asphalt (x/255*1 mm), puddles (x/255 full), roofs, soil
 float waves[WAVES*WAVES];                         // m above the level, [ix*100+iy], as the game has it
 unsigned char foam[WAVES*WAVES];
 float month,season;                               // 0..12 (0 = the first of January), 0 winter all year, 1 the living year, 2 to 4 a fixed season
 float drift,inside;                                      // drift: 1 = falling leaves, petals, fireflies; inside: 1 the player is in a building, 2 in the open, 0 not known
 float dull;                                             // 0..1: how much of its cold green film the game lays over the city (its cloudy, rainy and foggy weathers)
};
constexpr DWORD WEATHER_MAGIC=0x31573649;      // Local\IV6Weather_<process of the game>
}
