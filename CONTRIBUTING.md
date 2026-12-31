# Contributing to Project IV6

Start with an [existing issue](https://github.com/itsdeeezy/GTA-4-Project-IV6/issues) or [describe a problem](https://github.com/itsdeeezy/GTA-4-Project-IV6/issues/new/choose). A short set of steps that reproduces a bug is useful even without a code change.

## Choose an area

| Directory | What you can work on |
| --- | --- |
| [launcher](launcher/) | Rust desktop app, setup flow, game detection, installation rules and updates |
| [scripts](scripts/) | C# gameplay scripts, including the phone, gunplay, vehicles and winter |
| [native](native/) | Native plugin code for review and fixes. Some builds require binary resources omitted from this snapshot. |
| [docs](docs/) | Player instructions, controls, credits and known issues from the 1.5 release |

This stable source snapshot is based on revision `ba8ee569`. It omits game files, packaged assets and private build inputs. A local build is not guaranteed to reproduce the published binaries byte for byte.

## Build the Windows launcher

Install stable Rust with the x64 MSVC toolchain, Visual Studio C++ Build Tools, a Windows SDK and WebView2 Runtime. From the repository root in PowerShell, run

```powershell
Set-Location launcher
cargo test --locked
cargo build --release --locked
.\target\release\iv6-launcher.exe
```

You can build the launcher without GTA IV. For a real installation test, use your own compatible game copy and the original Nexus ZIP. Keep a separate backup of the game, saves and script data.

## Build the 33 managed modules

From the full 1.5 Nexus ZIP, copy `payload\ScriptHookDotNet.asi` to a local directory outside this repository. Name the **copy** `ScriptHookDotNet.dll` for the compiler. Keep the original file in place. On Windows with the .NET Framework 4.x compiler installed, run this from the repository root, replacing the example path with yours.

```powershell
.\scripts\build.ps1 -ScriptHookDotNet 'C:\IV6-deps\ScriptHookDotNet.dll'
```

Compiled modules go into `scripts\out`. The build leaves your game folder alone.

## Send a focused change

1. Fork the repository, create a branch and keep each pull request focused on one problem. For larger features, discuss the intended behavior in an issue first.
2. Preserve existing feature switches and defaults. Add game data alongside the original tables. Replacing shared files such as `default.dat`, `images.txt`, `handling.dat` or `vehicles.ide` can break other installations.
3. Test the area you changed. For launcher work, run `cargo fmt --check` and `cargo test --locked` in `launcher`. Exercise failure paths with temporary folders and synthetic inputs. Check Recommended and Custom selections if you change install rules.
4. In the pull request, explain the player-visible result, list your tests and state what remains untested. For gameplay changes, include the game build, episode, graphics mode and any other mods involved. A screenshot or short clip helps with visual changes.

Only submit work you have permission to share. Preserve existing licenses and credits, including the [HUD terms](docs/LICENSE_GTA-VI-Inspired-HUD.txt). Keep game files, third-party downloads, saves, binaries, private paths, credentials and raw personal logs out of commits. Check the staged diff before pushing.
