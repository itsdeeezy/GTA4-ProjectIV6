/* IV6 Fix: what other plug-ins may ask it. One export of plugins\IV6Fix.asi, plain C, nothing shared but numbers.

   This one file is under the MIT licence, so that a plug-in under any licence may include it (IV6 Fix itself is GPL-3.0):
   Copyright (c) 2026 Project IV6. Permission is hereby granted, free of charge, to any person obtaining a copy of this file, to
   deal in it without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute,
   sublicense and/or sell copies, provided that this notice stays in all copies. The file is provided "as is", without warranty
   of any kind.

   Use:  HMODULE m = GetModuleHandleA("IV6Fix.asi");
         auto get = m ? (IV6Fix_GetApi_t)GetProcAddress(m, "IV6Fix_GetApi") : nullptr;
         const IV6FixApi* fix = get ? get(1) : nullptr;                       NULL: not there, or too old
   The table grows only at its end: compare size before using a later entry. */
#ifndef IV6FIX_API_H
#define IV6FIX_API_H
#include <stdint.h>

#define IV6FIX_LOG_DEPTH      1u   /* the game's shaders write log2(w / near) / log2(far / near) into the depth buffer */
#define IV6FIX_TEXTURE_COPIES 2u   /* the game's copies of its textures are kept outside the 32-bit address space */
#define IV6FIX_WORLD_BUDGET   4u   /* the fix moves the game's budget for the world itself; 0: somebody else does */
#define IV6FIX_STOOD_ASIDE    8u   /* another FusionFix is loaded: this one does nothing */

typedef struct IV6FixDepth  { float nearClip, farClip, frame; uint32_t kind; } IV6FixDepth;   /* of the last scene camera; kind 1 = log, 0 = ordinary */
typedef struct IV6FixMemory { uint32_t freeMB, roomMB, largestMB;   /* address space: free now; free or reserved and unused; largest free piece */
                              uint32_t copies, copiesMB;            /* texture copies kept outside */
                              uint32_t blockMB;                     /* the loader's block, as asked for */
                              float    scale, variety; } IV6FixMemory;

typedef struct IV6FixApi {
  uint32_t size, version;
  uint32_t (__cdecl *Flags)(void);
  int      (__cdecl *GetSetting)(const char* id, char* out, int bytes);   /* "MISC.Buttons" -> "9"; length, 0 = not known */
  int      (__cdecl *Depth)(IV6FixDepth* out);                            /* 1 = filled in */
  int      (__cdecl *Memory)(IV6FixMemory* out);
  int      (__cdecl *OwnWorldBudget)(int mine);                           /* 1: the caller moves the world's budget, the fix keeps its hands off; returns what was before */
} IV6FixApi;

typedef const IV6FixApi* (__cdecl *IV6Fix_GetApi_t)(uint32_t version);
#endif
