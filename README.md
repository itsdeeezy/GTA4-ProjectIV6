# GTA4 - ProjectIV6

[![Join Deezy’s World on Discord](docs/discord.svg)](https://discord.gg/k7EHzCDRvQ)

**[Download the Windows launcher](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/download/v1.5.0/IV6-Launcher-1.0.3.exe)** · [Launcher release](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/tag/v1.5.0) · [Mod package](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/tag/data-1.5.0) · [Release notes](docs/CHANGELOG.txt) · [Contribute](CONTRIBUTING.md)

Bring winter to Liberty City, switch between Niko, Johnny and Luis, or build a smaller setup with just the features you want. Project IV6 1.5 includes an in-hand phone, garages, street races, a new weapon wheel and a customizable interface.

The HUD is a modified version of [GTA VI-Inspired HUD by Geckomacabre](https://github.com/Geckomacabre/GTA-VI-Inspired-HUD), rewritten for GTA IV with a new minimap and pause map. VI Drive Cam, heat patrols and notice cards also draw on the original mod. [HUD license](docs/LICENSE_GTA-VI-Inspired-HUD.txt)

![Project IV6 Windows launcher](docs/launcher.png)

## Install Project IV6 1.5

You'll need **your own copy of GTA IV Complete Edition 1.2.0.59** from Steam or Rockstar, 64-bit Windows 10 or 11, WebView2 Runtime and about 8 GB free on the game drive in addition to the 5.75 GB download. The launcher and mod download do not include GTA IV.

1. **Download just the launcher EXE above.** It fetches the full mod from GitHub for you. The source archives are for developers.
2. **Prepare your game.** Close GTA IV. Back up your saves and the entire `scripts` folder, including bank and garage data. Also back up the [virtual settings folder](#mod-settings) if present. Remove or disable older IV6 installations and standalone versions of its modules. Leave save slots 10–12 free if you use Character Switch.
3. **Open the launcher.** Check the detected game folder or select the one containing `GTAIV.exe`. Choose your features, then select **Review setup → Save beside launcher**. Use **Save as…** for another drive. You can also download IV6 from Game setup. The launcher joins the three parts and verifies the complete ZIP. To pause and resume, leave the partial download in place and choose the same ZIP name in the same folder when you restart the download. If you already have the original full 1.5 ZIP, select it to skip the download.
4. **Choose graphics and features.** Use **Standard** and **Recommended** for the full setup. Choose **Snow Only** to keep the original GTA IV interface and phone with snow, weather and footprints. Pick **Custom** to compare pause menus, radar, phone models and camera views. Use the magnifier to enlarge a screenshot. The launcher uses the feature rules from the 1.5 FOMOD installer.
5. **Install and play.** Hold **V** on the keyboard or **Back** on a controller to open the in-game menu. Visit **Options → Winter and Christmas** to adjust snow and decorations.

**Snow Only** skips optional cars, phone apps and gameplay modules. It turns off holiday decorations, ice hazards and cold effects. All presets use the same download. Shared IV6 components, the options menu and manual snowball throws (Shift+G) remain available. To switch an existing launcher installation to Snow Only, restore it in **Help & repair**, then choose **Features → Snow Only**.

<details>
<summary>Compare menus and phones in the launcher</summary>

![Pause menus and interface colours](docs/interface.png)
![Handset styles](docs/phone.png)

</details>

Need help? Use **Help & repair → [Get help on Discord](https://discord.gg/k7EHzCDRvQ)** or [open a GitHub issue](https://github.com/itsdeeezy/GTA4-ProjectIV6/issues).

| Graphics | What to prepare |
| --- | --- |
| Standard | A Vulkan 1.3 GPU and current drivers. IV6 includes its own FusionFix variant and script hooks. If you have a `d3d9.dll` beside `GTAIV.exe`, back it up and move it out of the game folder first. |
| RTX Remix | An NVIDIA RTX GPU, driver 616.92 or newer and [gta4-rtx 1.8.0](https://github.com/xoxor4d/gta4-rtx/releases/tag/v1.8.0) installed first. Keep its FusionFix. Back up `d3d9.dll` and `.trex` before installing IV6. See the [RTX instructions](docs/INSTALL.txt) for memory requirements and setup. |

<details>
<summary>Manual download and verification</summary>

If you prefer to assemble the ZIP yourself, download all three parts from the [1.5 package files](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/tag/data-1.5.0) into one folder. Keep their original names. Open Command Prompt (`cmd.exe`) in that folder and run this once with enough space for a second copy.

```bat
copy /b IV6-1.5.zip.001+IV6-1.5.zip.002+IV6-1.5.zip.003 IV6-1.5.zip
```

The first two parts are each 2,000,000,000 bytes. The last is 1,749,538,941 bytes. The assembled ZIP is 5,749,538,941 bytes. Verify its SHA-256 in PowerShell.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\IV6-1.5.zip'
```

Expected SHA-256

```text
1ae404ee417b48fd41c63bd4f1b02f371d559789cadd4f8ca3a8ad007afeaa95
```

If the hash matches, choose `IV6-1.5.zip` in the launcher. If it differs, check the filenames and download the parts again before installing.

</details>

## Mod settings

After installing with the launcher, close GTA IV and open **Mod settings**. Search for a setting such as **Footprints** or **Weighted driving camera**, or filter by group to see related switches. Change a switch and start the game again to try it.

The launcher lists the settings available for your installed features and graphics mode. Across both profiles it supports 207 distinct switches, with up to **197 on Standard** or **204 on RTX Remix**. Before each edit it saves a copy of the affected settings file in `IV6-settings-backups` inside the game folder.

> **Protect your progress.** If Windows blocks writes to the game folder, IV6 can keep the active copies of your settings, bank, garage, trunk and phone photos in `%LOCALAPPDATA%\ProjectIV6\VirtualStore`. Paste that path into File Explorer and back up the entire folder if it exists. **Never delete it**, even when reinstalling IV6 or changing profiles.

## Updates and recovery

- **Updates** — The launcher checks GitHub for stable releases and skips previews. You choose when to download a verified launcher update. Close the current launcher before opening the new EXE from Downloads. If you still use 1.0.0, use the launcher link at the top of this page once to switch to the renamed repository. Both launcher and mod downloads come from GitHub.
- **Change features or remove IV6** — If winter is off, turn it back on, start the game once and close it. Use the launcher's restore option for installs it manages. Check `IV6-preserved-<timestamp>` in the game folder for changed files, then reinstall with the new choices. For a mod manager installation, use that manager to remove it.
- **Wrong game version** — Back up other mods before verifying game files. Use the launcher to request Steam verification or open Rockstar Games Launcher and select **Settings → My installed games → GTA IV → Verify integrity**. Store repair can replace modified files. It restores the build offered by the store, which may differ from 1.2.0.59. Recheck the version before installing.
- **Crash or missing feature** — Read the [known issues](docs/KNOWN_FAULTS.txt) and [installation notes](docs/INSTALL.txt). If the problem persists, [report it](https://github.com/itsdeeezy/GTA4-ProjectIV6/issues/new/choose). Check reports for personal information before sharing.

The text guides in [docs](docs/) are the original files shipped with 1.5. Follow the steps above for the GitHub launcher.

[Controls](docs/Controls.txt) · [Winter guide](docs/Winter%20Guide.md) · [Winter switches](docs/SWITCHES.txt) · [All features](docs/README.txt)

## Help build IV6

Start with the [contributor guide](CONTRIBUTING.md) and [open issues](https://github.com/itsdeeezy/GTA4-ProjectIV6/issues). To try a launcher change, run `cargo test --locked` in `launcher`. For a gameplay change, choose a module below and include the game build, graphics mode and steps you tested in your pull request.

| Component | What it covers | Build or reference |
| --- | --- | --- |
| [Launcher](launcher/) | Rust interface, downloads, installation and settings | [Windows build](CONTRIBUTING.md#build-the-windows-launcher) |
| [Gameplay scripts](scripts/) | 33 C# modules for gameplay, vehicles, the phone and winter | [Managed build](CONTRIBUTING.md#build-the-33-managed-modules) |
| [Native plugins](native/) | Five x86 plugins, including the minimap and character switching | [Native build](native/README.md) |
| [IV6 Fix](components/iv6fix/) | Modified FusionFix for Standard graphics | [Build instructions](components/iv6fix/README.md) |
| [Render64](components/render64/) | Standard graphics bridge and 64-bit renderer | [Source overlay and build](components/render64/README.md) |
| [RTX Remix](components/remix/) | Runtime and bridge patches for RTX graphics | [Patch and build guide](components/remix/README.md) |
| [Hooks and storage](components/hooks/) | Script hooks and redirected settings writes | [IV6Store source](components/hooks/store/IV6Store.cpp) |

If you need the full ZIP for a build, the launcher downloads the [1.5 data package](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/tag/data-1.5.0). The [v1.5.0 release](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/tag/v1.5.0) carries the Windows launcher.

## Source and licensing

The Rust launcher and original code owned exclusively by itsdeeezy are available under the [MIT License](LICENSE). You may use that code commercially with the copyright and license notices intact. See [licensing by component](LICENSING.md) for the limits on adaptations, third-party code, art and recordings. The source tree and reusable mod package are separate so players only need to download the launcher manually.

## Credits and permissions

Project IV6 by [itsdeeezy](https://github.com/itsdeeezy) is a free, unofficial fan project. It is unaffiliated with Rockstar Games and Take-Two Interactive. Game content and trademarks belong to their respective owners.

The [package licenses](docs/LICENSES.txt) and [winter credits](docs/Winter%20-%20sources.txt) identify the IV6 work covered by CC BY-NC-SA 4.0. Geckomacabre's contributions retain their [own terms](docs/LICENSE_GTA-VI-Inspired-HUD.txt). Third-party components keep their respective licenses. The complete package includes additional credits for vehicles, audio and other resources. Keep credits and notices with the work they cover.
