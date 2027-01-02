Living Water 1.0.0 - interactive water for GTA IV
==================================================

GTA IV: Complete Edition (Steam, 1.2.0.59, 32 bit). Needs an ASI loader
(Ultimate ASI Loader / FusionFix's dinput8.dll).

What it does
------------
- Everything rigid that touches the water disturbs it from its own shape and
  motion: boats, cars, people and loose objects press on the surface with
  their real draft, leave a wake when they move (kelvin wake, bow wave, also
  in turns) and send out rings when they fall in.
- A wake or a blast rolling in rocks a parked boat.
- Swimming, treading water, wading and jumping in make ripples and splashes.
- Explosions near the water send out waves, helicopters push the water down.
- A wind sea with swell follows the game's weather wind: calm water on still
  days, a choppy harbour in a storm. Waves calm down at beaches.
- A new seamless water ripple texture (generated from a real short-wave
  spectrum, with mip levels: no tiling seam, no shimmer in the distance).
- Boats and bodies float on the simulated surface: the heights are written into
  the game's own wave grid, which buoyancy and the water surface read.

Install
-------
1. Copy LivingWater.asi and LivingWater.ini next to GTAIV.exe (or into the
   plugins folder your ASI loader uses). LivingWater.log is written next to the asi.
2. Optional, the new water texture: copy the "update" folder into your GTA IV
   folder (FusionFix loads update\pc\textures\water.wtd instead of the game's
   own; the original file is not touched). Without FusionFix, back up
   pc\textures\water.wtd and replace it with this one.

RTX compatibility mod (gta4-rtx) users: Living Water switches itself off when
a_gta4-rtx.asi is loaded, because both hook the same water functions. An RTX
version of this water has been proposed to the gta4-rtx project itself.

Settings (LivingWater.ini)
--------------------------
Enabled=1          1 = on, 0 = off (nothing is hooked)
Strength=1.0       strength of everything that disturbs the water (0 - 4)
WindWaves=1        wind sea + swell from the game's wind (1 = on, 0 = off)
WindWaveScale=1.0  height multiplier of the wind waves (0 - 4)

How it works
------------
- Game thread (detour of the function that starts the game's dynamic water
  task each frame): reads the player, the vehicles near him (vehicle pool +
  script natives), explosions and the wind, and hands them over.
- Simulation thread: eWave fields (wakes 256 m at 1 m, ripples 128 m at 0.5 m)
  around the camera plus an FFT wind sea, stepped at 30 Hz by game time, then
  resampled onto the game's 100 x 100 grid (2 unit cells).
- The game's water task (detour of CWater::UpdateDynamicWater): after the
  game's own step, our heights replace the grid and its velocities are zeroed.
- Paused game or menu: nothing moves.

Build
-----
powershell -ExecutionPolicy Bypass -File build.ps1   ->  build\LivingWater.asi
Needs Visual Studio or the Build Tools with the C++ workload (x86 toolset).

Licence
-------
GPL-3.0-or-later for our code (src/), MinHook BSD-2 and pocketfft BSD-3, see LICENSE.
