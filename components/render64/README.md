# IV6 Render64 · Standard edition 1.6

This is the complete source overlay for the IV6 changes to [gutbash/b-bridge](https://github.com/gutbash/b-bridge), derived from NVIDIA's bridge-remix. The 32-bit client runs in GTA IV and passes rendering commands to a separate 64-bit process. The server chooses between DXVK 3.0.2 and 2.7.1. The RTX Remix edition uses a different renderer.

The 53 changed or added files under `src/` come from the release revision `74206828e68759c38ec56a502ce578827bc850ea`. Both halves of the published 1.5 package carry `remix-main+74206828`. The two configuration files and `LICENSES.txt` are from that package. See also [NVIDIA's license](LICENSE-MIT) and [third-party notices](ThirdPartyLicenses.txt). Keep all notices with redistributions.

## Rebuild the source tree

Use Git, Python 3, Meson, Ninja, a Windows SDK, and MSVC with x86 and x64 C++ support. Use an empty build folder outside your game. In PowerShell from this folder, prepare an upstream checkout with its pinned dependency and overlay the modified sources.

```powershell
$overlay = (Resolve-Path .\src).Path
$build = Join-Path $env:TEMP 'IV6-Render64-1.5'
if (Test-Path $build) { throw 'Choose an empty build location.' }
git clone https://github.com/gutbash/b-bridge.git $build
if ($LASTEXITCODE) { throw 'Clone failed.' }
Set-Location $build
git checkout --detach a771ef1cb75d678b5f11cfd75daab9353e684aa9
if ($LASTEXITCODE) { throw 'Wrong base revision.' }
git submodule update --init --recursive
if ($LASTEXITCODE) { throw 'Dependency checkout failed.' }
Copy-Item "$overlay\*" .\src -Recurse -Force
```

Build in that checkout with an **x86 Native Tools Command Prompt**.

```bat
set CC=cl
set CXX=cl
meson setup --buildtype release --backend ninja -Dwerror=false -Db_ndebug=true --debug _comp_x86
ninja -j 4 -C _comp_x86
```

Use an **x64 Native Tools Command Prompt** in the same checkout for the other half.

```bat
set CC=cl
set CXX=cl
meson setup --buildtype release --backend ninja -Dwerror=false -Db_ndebug=true --debug _comp_x64
ninja -j 4 -C _comp_x64
```

## Package layout

| Output | Relative path in the Standard install |
|---|---|
| `_comp_x86/src/client/d3d9.dll` | `0_iv6_render64.asi` |
| `_comp_x64/src/server/NvRemixBridge.exe` | `IV6Render64/IV6Render64.exe` |
| `render64.conf`, `dxvk.conf`, `LICENSES.txt` | `IV6Render64/` |
| Official DXVK 3.0.2 x64 `d3d9.dll` | `IV6Render64/d3d9vk_x64.dll` |
| Official DXVK 2.7.1 x64 `d3d9.dll` | `IV6Render64/d3d9vk_x64_27.dll` |

[DXVK release links and notices](LICENSES.txt) accompany the configs. Build and test both halves together. Meson embeds the checkout's current Git revision, so a local rebuild will have a different version stamp from the published pair. Mixing a local build with a published half can fail the startup version check.

## Published 1.5 file hashes

These SHA-256 values identify the shipped pair. Local toolchains and version stamps can produce different binaries.

```text
d6da6ec31096ef70027432d6048941a5f6a2eafc87bf15e4a29e3f265ddafdac  0_iv6_render64.asi
b70249407f2e49ccf033bf611775e65fb9243007640be18ee84e7060ee74f192  IV6Render64/IV6Render64.exe
```

## AMD FSR in 1.6

`src/server/fsr` adds AMD FSR with four presets and one generated frame between two real ones. The 32-bit half is unchanged since 1.5, so the server has to carry the same `remix-main+74206828` stamp.

The winter plug-in sends the finished scene, its distance buffer and the camera before the HUD is drawn ([AmdScene.h](../../native/VIMinimap/winter/AmdScene.h)). The server hands them to AMD's Vulkan libraries through DXVK's interop interface. Pixels the game paints afterwards, such as the HUD, are copied onto the generated frame. Without V-Sync the server holds the real frame back for up to half a frame so the generated one is visible.

`FSRMode` in `VIWinter\VIWinter.ini` picks the preset: 0 off (with ray tracing: native AA), 1 native AA, 2 quality (1.5x), 3 balanced (1.7x), 4 performance (2x). `FSRFrameGeneration` is the number of generated frames, 0 to 3. More than one needs DLSS on a GeForce RTX 50 card. The server looks at the file twice a second and changes over while the game runs. The launcher, the game's Graphics page ([fsr.h](../iv6fix/source/iv6/fsr.h)) and the IV6 options all write these two keys.

With the smaller presets the game still believes it draws at full size. [FsrScale.h](src/server/fsr/FsrScale.h) gives every screen-sized target a smaller twin until the scene is finished, and scales viewports, clears, copies and the screen-size shader constants to match. FSR then fills the real target, so the HUD and menus are drawn at full resolution. [FsrSubpixel.h](src/server/fsr/FsrSubpixel.h) shifts the picture by less than a pixel per frame, which FSR needs to rebuild detail.

## Ray tracing, DLSS, sky and sea in 1.6

`src/server/rays` is our own Direct3D 12 renderer inside the same process. It shares textures and a fence with DXVK, so nothing goes through the processor.

| Part | Source |
|---|---|
| Light of every lamp, neon sign and car light, bounced light, wet mirrors, path tracing | [Light.hlsl](src/server/rays/Light.hlsl), [Scene.h](src/server/rays/Scene.h), [Rays.h](src/server/rays/Rays.h) |
| Car paint, chrome and rims: flakes, clear coat, mirror pictures | [Lacquer.h](src/server/rays/Lacquer.h), [CarPaint.hlsl](src/server/rays/CarPaint.hlsl) |
| The sea | `water` in [Light.hlsl](src/server/rays/Light.hlsl), waves from [Living Water](../living-water/) |
| Clouds, air, sun, moon and stars | [sky](src/server/rays/sky/) |
| Seasons of trees and lawns, falling leaves | [Seasons.h](src/server/rays/Seasons.h), [Drift.h](src/server/rays/Drift.h) |
| NVIDIA DLSS Super Resolution and frame generation | [Sr.hpp](src/server/rays/Sr.hpp), [Dlss.h](src/server/rays/Dlss.h) |

`RayTracing` in `VIWinter.ini` is 0 off, 1 shadows of every lamp, 2 and bounced light, 3 path tracing. `CarPaint`, `Sky`, `Season`, `SeasonDays` and `Drift` are beside it. Graphics cards without ray tracing keep the game's own light.

`src/server/rays/build.cmd` and `src/server/rays/sky/build.cmd` compile the shaders with the Windows SDK's `dxc.exe`. `tools/moon.py FOLDER` turns NASA's colour and height pictures ([CGI Moon Kit](https://svs.gsfc.nasa.gov/4720)) into `moon.bin`, which belongs beside the program.

To build the server, add these include folders: `Kits/FidelityFX` from [AMD FSR SDK 2.4.0](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/releases/tag/v2.4.0), the Vulkan headers and `include` from [NVIDIA DLSS 310.9](https://github.com/NVIDIA/DLSS). Link `nvsdk_ngx_s.lib` from the same download. NVIDIA's files are not in this repository. `FsrProbe.cpp` is a standalone test. It draws test scenes with every preset in a small hidden window and needs the path of a DXVK `d3d9.dll` and of the folder with the three `amd_fidelityfx_*_vk.dll` files.

```text
a06a41b888e1e1e49f8e7e70110fb3957a29b7f65fb1cfe69f5e9de01f9300ad  IV6Render64/IV6Render64.exe (1.6)
```
