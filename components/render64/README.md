# IV6 Render64 · Standard edition 1.5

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