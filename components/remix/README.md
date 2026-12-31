# Project IV6 1.5 · RTX Remix source

Project IV6 changed the GTA IV fork of Remix Plus by xoxor4d. These two patches cover the RTX option in version 1.5. The Standard renderer has a separate [Render64 implementation](../render64/).

| Patch | Scope |
| --- | --- |
| [01-runtime.patch](01-runtime.patch) | 33 files in the 64-bit renderer and shader compiler. Includes snow and wet surfaces, room windows, atmosphere, acceleration structures and memory management. |
| [02-bridge.patch](02-bridge.patch) | 40 bridge files. Includes the 32-bit client, 64-bit server, shared buffers, frame pacing and retained mesh updates for both 0.1000.7 and 0.1000.10 callers. |

## Build from the pinned upstream revision

Start in this directory in PowerShell. Use a fresh working copy with Git, Visual Studio C++ tools for x86 and x64, Python, Meson and Ninja. Follow the [upstream build requirements](https://github.com/xoxor4d/dxvk-remix/tree/c10e5b5e47a44d44d030006443cf82edf1cfde6e) for dependencies. Obtain any required SDKs under their own terms. No SDK or game content is bundled here.

```powershell
$patches = (Get-Location).Path
git clone -c core.autocrlf=false --no-checkout https://github.com/xoxor4d/dxvk-remix.git remix-build
Set-Location remix-build
git checkout --detach c10e5b5e47a44d44d030006443cf82edf1cfde6e
if ($LASTEXITCODE) { throw 'The pinned upstream revision is required.' }
git submodule update --init --recursive
if ($LASTEXITCODE) { throw 'Check upstream dependency access.' }
git apply --check "$patches/01-runtime.patch" "$patches/02-bridge.patch"
if ($LASTEXITCODE) { throw 'Check the revision and line endings.' }
git apply --whitespace=nowarn "$patches/01-runtime.patch" "$patches/02-bridge.patch"
if ($LASTEXITCODE) { throw 'Could not apply the source patches.' }
$env:SHADER_JOBS = '4'
.\scripts\build.ps1 -Flavor release
.\bridge\scripts\build.ps1 -Flavor release -Arch both
```

The release used the Ninja backend with Tracy disabled. The bridge was built with MSVC for both architectures using release mode, debug symbols, `-Dwerror=false` and `-Db_ndebug=true`. Keep the client, server and runtime together. Both DLLs are called `d3d9.dll` and belong in different directories.

## Release verification

The following SHA-256 values matched the retained build outputs and the files in the official 1.5 ZIP. They identify the shipped binaries. Compiler, dependency and build metadata differences can affect a fresh build.

| ZIP member | SHA-256 |
| --- | --- |
| `rtx/d3d9.dll` | `fa9f0828be6f0014b21ea2bb536929435156e79e6ef54fe8846f477851fca6c7` |
| `rtx/.trex/NvRemixBridge.exe` | `6088963d3f9882c925eaf31c436c264b1fc5ea6d336d98876df25e795acb64bc` |
| `rtx/.trex/d3d9.dll` | `c6e86a695b4bd6682a918ea7406a6d81beec6a2aa0e1da2622368da6b02bd335` |

The source modifications are marked by the IV6 patches. Preserve the [DXVK zlib notice](LICENSE-DXVK), [NVIDIA runtime MIT notice](LICENSE-MIT) and [NVIDIA bridge MIT notice](LICENSE-Bridge-MIT). See the upstream third-party notices and the release ZIP's `rtx/IV6 Licences/RTX Remix - licences.txt` for bundled dependencies.
