#pragma once
// The lamps of one picture, from the game's side to the 64-bit renderer. Included by both.
#include <windows.h>
namespace iv6rt {
// kind 0 = all around, 2 = a cone (outer, inner: cosines). size: radius of what glows, for the softness of the shadow.
// extra 1: a glowing thing the game itself lights nothing with. fill 1: a light without a lamp, it throws no shadow.
struct Light {float p[3],range,c[3],size,d[3],kind,outer,inner,extra,fill;};
static_assert(sizeof(Light)==64,"");
constexpr UINT LIGHTS=256,PAGES=8;      // the renderer may be a few pictures behind the game
// Name: Local\IV6Lights_<process of the game>. Page of a picture: number % PAGES, valid when frame says so.
struct LightPage {volatile LONG frame;LONG count;float night,pad;Light at[LIGHTS];};
struct LightShare {DWORD magic;volatile LONG now;LightPage page[PAGES];};
constexpr DWORD LIGHT_MAGIC=0x32524C36;
}
