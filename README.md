# GTA4 - ProjectIV6

[![Join Deezy’s World on Discord](docs/discord.svg)](https://discord.gg/k7EHzCDRvQ)

**[Download the Windows launcher](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/download/v1.6.0/IV6-Launcher-1.0.exe)** · [Launcher release](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/tag/v1.6.0) · [Mod package](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/tag/data-1.6.0) · [Release notes](docs/CHANGELOG.txt) · [Contribute](CONTRIBUTING.md)

Bring winter to Liberty City, switch between Niko, Johnny and Luis, or build a smaller setup with just the features you want. Project IV6 1.6 includes an in-hand phone, garages, street races, a new weapon wheel and a customizable interface.

The HUD is a modified version of [GTA VI-Inspired HUD by Geckomacabre](https://github.com/Geckomacabre/GTA-VI-Inspired-HUD), rewritten for GTA IV with a new minimap and pause map. VI Drive Cam, heat patrols and notice cards also draw on the original mod. [HUD license](docs/LICENSE_GTA-VI-Inspired-HUD.txt)

![Project IV6 Windows launcher](docs/launcher.png)

## Install Project IV6 1.6

You'll need **your own copy of GTA IV Complete Edition 1.2.0.59** from Steam or Rockstar, 64-bit Windows 10 or 11, WebView2 Runtime and about 8 GB free on the game drive in addition to the 5.8 GB download. The launcher and mod download do not include GTA IV.

1. **Download just the launcher EXE above.** It fetches the full mod from GitHub for you. The source archives are for developers.
2. **Prepare your game.** Close GTA IV. The launcher can [back up](#backups) your saves, scripts and mod settings for you. Remove or disable older IV6 installations and standalone versions of its modules. Leave save slots 10–12 free if you use Character Switch.
3. **Open the launcher.** Check the detected game folder or select the one containing `GTAIV.exe`. Choose your features, then select **Review setup → Save beside launcher**. Use **Save as…** for another drive. You can also download IV6 from Game setup. The launcher joins the three parts and verifies the complete ZIP. To pause and resume, leave the partial download in place and choose the same ZIP name in the same folder when you restart the download. If you already have the original full 1.6 ZIP, select it to skip the download.
4. **Choose graphics and features.** Use **Standard** and **Recommended** for the full setup. Choose **No Snow** for everything except the snow, so Liberty City keeps its GTA IV look. Choose **Snow Only** to keep the original GTA IV interface and phone with snow, weather and footprints. Pick **Custom** to compare pause menus, radar, phone models and camera views. Use the magnifier to enlarge a screenshot. The launcher uses the feature rules from the 1.6 FOMOD installer.
5. **Install and play.** Leave **Back up my saves and mods first** on. Hold **V** on the keyboard or **Back** on a controller to open the in-game menu. Visit **Options → Winter and Christmas** to adjust snow and decorations.

**Snow Only** runs without the IV6 minimap script. In a Recommended or Custom installation, the minimap and winter have independent switches in **Mod settings**. The native graphics plugin still has its original filename, `VIMinimap.asi`, because other modules use it too. Keep it installed.

**Snow Only** skips optional cars, phone apps and gameplay modules. It turns off holiday decorations, ice hazards and cold effects. All presets use the same download, and No Snow installs the snow files too, so you can switch winter on later in **Mod settings**. Shared IV6 components, the options menu and manual snowball throws (Shift+G) remain available. To switch an existing launcher installation to Snow Only, restore it in **Help & repair**, then choose **Features → Snow Only**.

<details>
<summary>Compare menus and phones in the launcher</summary>

![Pause menus and interface colours](docs/interface.png)
![Handset styles](docs/phone.png)

</details>

Need help? Use **Help & repair → [Get help on Discord](https://discord.gg/k7EHzCDRvQ)** or [open a GitHub issue](https://github.com/itsdeeezy/GTA4-ProjectIV6/issues).

| Graphics | What to prepare |
| --- | --- |
| Standard | A DirectX 12 graphics card that also supports Vulkan 1.3 (about GeForce GTX 900, Radeon RX 5000, Intel Arc or newer) and current drivers. IV6 has its own renderer: Vulkan draws the city, DirectX 12 does the sky, ray tracing and DLSS. There is no DirectX 9 mode. IV6 includes its own FusionFix variant and script hooks. If you have a `d3d9.dll` beside `GTAIV.exe`, back it up and move it out of the game folder first. |
| RTX Remix | An NVIDIA RTX GPU and driver 616.92 or newer. The launcher can download and install [gta4-rtx 1.8.0 by xoxor4d](https://github.com/xoxor4d/gta4-rtx/releases/tag/v1.8.0) for you, straight from its official GitHub page (3.5 GB). You can also install it yourself first. Keep its FusionFix. See the [RTX instructions](docs/INSTALL.txt) for memory requirements. |

<details>
<summary>Manual download and verification</summary>

If you prefer to assemble the ZIP yourself, download all three parts from the [1.6 package files](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/tag/data-1.6.0) into one folder. Keep their original names. Open Command Prompt (`cmd.exe`) in that folder and run this once with enough space for a second copy.

```bat
copy /b IV6-1.6.zip.001+IV6-1.6.zip.002+IV6-1.6.zip.003 IV6-1.6.zip
```

The first two parts are each 2,000,000,000 bytes. The last is 1,835,031,107 bytes. The assembled ZIP is 5,835,031,107 bytes. Verify its SHA-256 in PowerShell.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\IV6-1.6.zip'
```

Expected SHA-256

```text
7e75d962a8f039c57b5f95ae1a29766bc6b005af783b46ceaffe823c6fe15cec
```

If the hash matches, choose `IV6-1.6.zip` in the launcher. If it differs, check the filenames and download the parts again before installing.

</details>

## Backups

Open **Backups** and select **Back up now**. The launcher copies your GTA IV saves and graphics settings, the scripts and plugins you added, and your mod settings into one ZIP in `Documents\Project IV6 Backups`. You can choose another folder. GTA IV itself is not copied. Your own recordings and music are left out.

**Restore** brings back either your saves or your mods and settings. It backs up your current files first and deletes nothing.

## Mod settings

After installing with the launcher, close GTA IV and open **Mod settings**. Search for a setting such as **Footprints** or **Weighted driving camera**, or filter by group to see related switches. Change a switch and start the game again to try it.

The launcher lists the settings available for your installed features and graphics mode. Across both profiles it supports 218 distinct switches, with up to **208 on Standard** or **204 on RTX Remix**. Before each edit it saves a copy of the affected settings file in `IV6-settings-backups` inside the game folder.

> **Protect your progress.** If Windows blocks writes to the game folder, IV6 can keep the active copies of your settings, bank, garage, trunk and phone photos in `%LOCALAPPDATA%\ProjectIV6\VirtualStore`. Paste that path into File Explorer and back up the entire folder if it exists. **Never delete it**, even when reinstalling IV6 or changing profiles.

### Graphics presets

Pick a preset in the launcher under **Mod settings**, or in the game under **Settings → Graphics → Project IV6 preset**. The launcher marks the one that fits your graphics card. You can still change every option on its own afterwards.

| Preset | What it sets |
| --- | --- |
| Performance | The most fps: upscaling at 67%, GTA IV's own sky and lighter snow. |
| Balanced | The start setting. Smooth edges at full size, real clouds and sky, 16x texture filtering. |
| High | Adds real shadows from every lamp. |
| Ultra | Adds light from neon signs and lit walls, and reflections on cars. |
| Path tracing | Light travels from wall to wall. For the fastest cards. |

**Texture filtering** keeps streets and walls sharp at a flat angle: Game default, 2x, 4x, 8x or 16x. **DLSS sharpness** goes from Off to Maximum. The RTX Remix edition has four presets of its own in the launcher.

### Ray tracing, sky, sea and seasons

These belong to the **Standard** edition. Each has its own switch in the launcher under **Mod settings**, and in the game under **hold V or Back → Options → Winter and Christmas**.

| Option | What it does |
| --- | --- |
| Ray tracing: Lamp shadows | Every lamp, headlight and tail light throws real shadows. |
| Ray tracing: Full | Neon signs and lit walls light the street as well. Wet roads, cars, glass and water mirror the city. |
| Ray tracing: Path tracing | Light travels on from wall to wall. The best picture and the slowest. |
| Real car paint | Clear lacquer, metal flakes that sparkle in the sun, and chrome and rims that mirror the real street. Works with Full and Path tracing. |
| Real sky and clouds | Volumetric clouds that follow the wind and the weather, the sun, the moon with its real face and phases, more than 9,000 real stars, planets and the Milky Way. |
| Clear view into the distance | Takes away GTA IV's flat white and blue haze, so far buildings keep their real colors. |
| New York weather | Storm cells over parts of the city, harbor fog, sea breeze, and streets that dry slowly after the rain. |
| Water | GTA IV's own water, with real reflections when ray tracing is on. Living Water is an option that starts off: waves follow the wind and boats leave a wake. |
| Season | Winter all year, the living year, or one season you pick. In the living year winter brings a lot of snow that keeps growing. |

Ray tracing starts off and needs a graphics card that supports it. The sky and the living year start on. The living year begins with winter on your first day, and each new season arrives with the next start of the game, so trees, streets and snow always match.

### DLSS, FSR and frame generation

The **Standard** edition includes NVIDIA DLSS for GeForce RTX cards and AMD FSR 2.4 for any Vulkan 1.3 graphics card. Smooth edges at full size (Native AA) are on from the start, the rest is off. Change it in the game under **Settings → Graphics**, and the picture follows as soon as you leave the menu, without a restart. You can also set it in the launcher under **Mod settings → Graphics** before you play.

| Option | What it does |
| --- | --- |
| Native AA | Smoother, steadier edges at your full resolution. It costs some fps. |
| Quality | Draws the world at 67% of your resolution in each direction and rebuilds the rest. |
| Balanced | The same at 59%. |
| Performance | The same at 50%. The most fps when your graphics card is the limit. |
| Upscaler | NVIDIA DLSS or AMD FSR. Without a GeForce RTX card, FSR does the work. |
| Frame generation: 2x | Shows one generated frame between two real ones. It makes motion look smoother but doesn't make the controls respond faster. The game's own fps counter may only show the real frames. |
| Frame generation: 3x, 4x | Two or three generated frames. They need DLSS and a GeForce RTX 50 card. |

The HUD, map and menus always stay at full resolution. If your processor is the limit, which is common in GTA IV, the smaller presets raise fps only a little. While upscaling is on, the game's own antialiasing is switched off.

They work with winter on or off and pause in menus and after camera cuts. RTX Remix keeps its own DLSS options. If something looks wrong, turn the option off and attach `IV6_Logs\iv6_fsr.log` and `IV6_Logs\iv6_rays.log` to your report.

## Updates and recovery

- **Updates** — The launcher checks GitHub for stable releases and skips previews. You choose when to download a verified launcher update. Close the current launcher before opening the new EXE from Downloads. Both launcher and mod downloads come from GitHub.
- **Change features or remove IV6** — Close GTA IV and use the launcher's restore option for installs it manages. Check `IV6-preserved-<timestamp>` in the game folder for changed files, then reinstall with the new choices. For a mod manager installation, use that manager to remove it.
- **Setup stopped halfway** — Open **Help & repair** and select **Restore**. The launcher clears the unfinished files or puts your originals back.
- **Wrong game version** — Back up other mods before verifying game files. Use the launcher to request Steam verification or open Rockstar Games Launcher and select **Settings → My installed games → GTA IV → Verify integrity**. Store repair can replace modified files. It restores the build offered by the store, which may differ from 1.2.0.59. Recheck the version before installing.
- **RTX Remix with winter switched off** — From December 30 to January 2, FusionFix shows its own New Year snow. Turn off **Timed events** in the game menu to hide it. Standard follows the winter switch by itself.
- **Discord activity** — While the launcher is open, your Discord status shows Project IV6. It sends only the mod name and whether you are in the launcher, installing or playing. Turn it off under **Help & repair → Show on Discord**.
- **Crash or missing feature** — Read the [known issues](docs/KNOWN_FAULTS.txt) and [installation notes](docs/INSTALL.txt). If the problem persists, [report it](https://github.com/itsdeeezy/GTA4-ProjectIV6/issues/new/choose). Check reports for personal information before sharing.

The text guides in [docs](docs/) are the original files shipped with 1.6. Follow the steps above for the GitHub launcher.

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
| [Living Water](components/living-water/) | Waves, wind, rain and the weather of New York | [Source and build](components/living-water/README.txt) |
| [Hooks and storage](components/hooks/) | Script hooks and redirected settings writes | [IV6Store source](components/hooks/store/IV6Store.cpp) |

If you need the full ZIP for a build, the launcher downloads the [1.6 data package](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/tag/data-1.6.0). The [v1.6.0 release](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/tag/v1.6.0) carries the Windows launcher.

## Source and licensing

The Rust launcher and original code owned exclusively by itsdeeezy are available under the [MIT License](LICENSE). You may use that code commercially with the copyright and license notices intact. See [licensing by component](LICENSING.md) for the limits on adaptations, third-party code, art and recordings. The source tree and reusable mod package are separate so players only need to download the launcher manually.

## Credits and permissions

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

RTX graphics use [gta4-rtx](https://github.com/xoxor4d/gta4-rtx) by xoxor4d. It is not part of this download. The launcher fetches the original files from its GitHub page.

Project IV6 by [itsdeeezy](https://github.com/itsdeeezy) is a free, unofficial fan project. It is unaffiliated with Rockstar Games and Take-Two Interactive. Game content and trademarks belong to their respective owners.

The [package licenses](docs/LICENSES.txt) and [winter credits](docs/Winter%20-%20sources.txt) identify the IV6 work covered by CC BY-NC-SA 4.0. Geckomacabre's contributions retain their [own terms](docs/LICENSE_GTA-VI-Inspired-HUD.txt). Third-party components keep their respective licenses. The complete package includes additional credits for vehicles, audio and other resources. Keep credits and notices with the work they cover.
