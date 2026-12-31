#pragma once
#include "Skate.h"
#include "Folk.h"
#include "Torches.h"
// What stands beside the ice: the resurfacing machine in its corner by the south-east stairs. It drove as long as its driver and the people waiting for it were only drawn;
// without a real driver of the game it stays parked. Who skates: Folk.h.
namespace Party {
static bool live=false;static float rnd(){static unsigned h=0x6d2b79f5u;h^=h<<13;h^=h>>17;h^=h<<5;return float(h>>8)/16777216.f;}
struct Machine{P at={-107.55f,461.02f,8.56f};float yaw=1.5708f,v=0,roll=0,steer=0;bool wet=false;};static Machine machine;
}
extern "C" __declspec(dllexport) int __cdecl IV6RinkLamps(float* o,int most){auto& L=Frost::Torches::list();int n=0;for(auto& l:L){if(n>=most)break;memcpy(o+8*n++,&l,32);}return n;}
