# Contributing to Project IV6

Start with an [existing issue](https://github.com/itsdeeezy/GTA4-ProjectIV6/issues) or [describe a problem](https://github.com/itsdeeezy/GTA4-ProjectIV6/issues/new/choose). A short set of steps that reproduces a bug is useful even without a code change.

Before sharing a bug report, screenshot or patch, check for real names, user folders, account IDs and unrelated desktop windows. Share only the log lines needed to reproduce the issue. Keep your saves, launcher backups, crash dumps and local settings private.

## Choose an area

| Directory | What you can work on |
| --- | --- |
| [launcher](launcher/) | Rust desktop app, setup flow, game detection, installation rules and updates |
| [scripts](scripts/) | C# gameplay scripts, including the phone, gunplay, vehicles and winter |
| [native](native/) | Five x86 plug-ins. See the [native build guide](native/README.md) for rebuilding with the data of the 1.5 ZIP. |
| [docs](docs/) | Original player guides, controls, credits and known issues shipped with 1.6 |

This stable source snapshot is based on revision `ba8ee569`. The launcher retrieves the mod package separately. It contains the resource tables used by the native build. A local build is not guaranteed to reproduce the published binaries byte for byte.

## Build the Windows launcher

Install stable Rust with the x64 MSVC toolchain, Visual Studio C++ Build Tools, a Windows SDK and WebView2 Runtime. From the repository root in PowerShell, run

```powershell
Set-Location launcher
cargo test --locked --target x86_64-pc-windows-msvc
cargo build --release --locked --target x86_64-pc-windows-msvc
.\target\x86_64-pc-windows-msvc\release\iv6-launcher.exe
```

You can build the launcher without GTA IV. For a real installation test, use your own compatible game copy and the full IV6 ZIP from the [GitHub release](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/tag/data-1.6.0). Keep a separate backup of the game, saves and script data.

## How the package is put together

The launcher installs the files of the verified 1.6 archive as they are. It contains no game files or plugins of its own. A pull request with a source change is enough. The maintainer builds the plugins and scripts, tests them in the game and publishes a new package.

To try your own build, install IV6 with the launcher, close the game and replace the file you changed. Use `native/out/VIMinimap.asi` with its 22 resource tables, not the code-only file in `obj`. Restore keeps a copy of changed files.

## Build the 33 managed modules

Use the launcher to download the full 1.6 ZIP from GitHub or follow the [manual download instructions](README.md#install-project-iv6-16). From that ZIP, copy `payload\ScriptHookDotNet.asi` to a local directory outside this repository. Name the **copy** `ScriptHookDotNet.dll` for the compiler. Keep the original file in place. On Windows with the .NET Framework 4.x compiler installed, run this from the repository root, replacing the example path with yours.

```powershell
.\scripts\build.ps1 -ScriptHookDotNet 'C:\IV6-deps\ScriptHookDotNet.dll'
```

Compiled modules go into `scripts\out`. The build leaves your game folder alone.

## Native code and dependencies

Run the [native build](native/README.md) from a Visual Studio x86 tools prompt. See [components](components/) for the platform components. The full GitHub mod download includes the FusionFix source and the dependencies under `source/IV6 Fix`. For each component, check its local notices and [licensing guide](LICENSING.md) before submitting work.

## Send a focused change

1. Fork the repository, create a branch and keep each pull request focused on one problem. For larger features, discuss the intended behavior in an issue first.
2. Preserve existing feature switches and defaults. Add game data alongside the original tables. Replacing shared files such as `default.dat`, `images.txt`, `handling.dat` or `vehicles.ide` can break other installations.
3. Test the area you changed. For launcher work, run `cargo fmt --check` and `cargo test --locked --target x86_64-pc-windows-msvc` in `launcher`. Exercise failure paths with temporary folders and synthetic inputs. Check Recommended and Custom selections if you change install rules.
4. In the pull request, explain the player-visible result, list your tests and state what remains untested. For gameplay changes, include the game build, episode, graphics mode and any other mods involved. A screenshot or short clip helps with visual changes.

Only the project owner can merge into `main`, create release tags and publish releases. Every pull request is reviewed first, and your changes stay in your fork until then.

Only submit work you have permission to share. Your code goes into the project under the [GPL version 3 or later](LICENSE), with the [additional permission](LICENSING.md#additional-permission) for DLSS, FSR and Script Hook. Preserve existing licenses and credits, including the [HUD terms](docs/LICENSE_GTA-VI-Inspired-HUD.txt). Keep game files, third-party downloads, saves, binaries, private paths, credentials and raw personal logs out of commits. Check the staged diff before pushing.
