# GTA 4 - Project IV6

**[Download the Windows launcher](https://github.com/itsdeeezy/GTA-4-Project-IV6/releases/download/v1.5.0/IV6-Launcher-1.0.0.exe)** · **[Get the full mod on Nexus](https://www.nexusmods.com/gta4/mods/1898?tab=files)** · [Release notes](docs/CHANGELOG.txt) · [Contribute](CONTRIBUTING.md)

Bring winter to Liberty City, switch between Niko, Johnny and Luis, or build a smaller setup with just the features you want. Project IV6 1.5 includes an in-hand phone, garages, street races, a new weapon wheel and a customizable interface.

The HUD is a modified version of [GTA VI-Inspired HUD by Geckomacabre](https://github.com/Geckomacabre/GTA-VI-Inspired-HUD), rewritten for GTA IV with a new minimap and pause map. VI Drive Cam, heat patrols and notice cards also draw on the original mod. [HUD license](docs/LICENSE_GTA-VI-Inspired-HUD.txt)

![Project IV6 Windows launcher](docs/launcher.png)

## Install Project IV6 1.5

You'll need **your own copy of GTA IV Complete Edition 1.2.0.59** from Steam or Rockstar, 64-bit Windows 10 or 11, WebView2 Runtime and about 8 GB free on the game drive in addition to the download. The launcher and mod download do not include GTA IV.

1. **Get both downloads above.** Save the launcher EXE and the full Project IV6 1.5 ZIP from Nexus. Leave the ZIP intact. The GitHub source archive is for developers.
2. **Prepare your game.** Close GTA IV. Back up your saves and the entire `scripts` folder, including bank and garage data. Remove or disable older IV6 installations and standalone versions of its modules. Leave save slots 10–12 free if you use Character Switch.
3. **Open the launcher.** Check the detected game folder or select the one containing `GTAIV.exe`. Choose your Nexus ZIP. The launcher checks the archive against the published package.
4. **Choose graphics and features.** Use **Standard** and **Recommended** for the full setup. Pick **Custom** to choose the map, phone, driving, activities and other features. The launcher follows the same configuration rules as the Nexus installer.
5. **Install and play.** Hold **V** on the keyboard or **Back** on a controller to open the in-game menu. Visit **Options → Winter and Christmas** to adjust snow and decorations.

| Graphics | What to prepare |
| --- | --- |
| Standard | A Vulkan 1.3 GPU and current drivers. IV6 includes its own FusionFix variant and script hooks. If you have a `d3d9.dll` beside `GTAIV.exe`, back it up and move it out of the game folder first. |
| RTX Remix | An NVIDIA RTX GPU, driver 616.92 or newer and [gta4-rtx 1.8.0](https://github.com/xoxor4d/gta4-rtx/releases/tag/v1.8.0) installed first. Keep its FusionFix. Back up `d3d9.dll` and `.trex` before installing IV6. See the [RTX instructions](docs/INSTALL.txt) for memory requirements and setup. |

<details>
<summary>Check the original Nexus ZIP manually</summary>

SHA-256 of the full 1.5 package

```text
1ae404ee417b48fd41c63bd4f1b02f371d559789cadd4f8ca3a8ad007afeaa95
```

Use `Get-FileHash -Algorithm SHA256 -LiteralPath '.\Project IV6 1.5.zip'` in PowerShell, adjusting the filename if Nexus added a suffix. If the value differs, check the version and download the original archive again.

</details>

## Updates and recovery

- **Updates** — The launcher checks GitHub for stable releases and skips previews. You choose when to download a verified launcher update. Close the current launcher before opening the new EXE from Downloads. Mod files come from Nexus.
- **Change features or remove IV6** — If winter is off, turn it back on, start the game once and close it. Use the launcher's restore option for installs it manages. Check `IV6-preserved` in the game folder for changed files, then reinstall with the new choices. For a mod manager installation, use that manager to remove it.
- **Wrong game version** — Back up other mods before verifying game files. Use the launcher to request Steam verification or open Rockstar Games Launcher and select **Settings → My installed games → GTA IV → Verify integrity**. Store repair can replace modified files. It restores the build offered by the store, which may differ from 1.2.0.59. Recheck the version before installing.
- **Crash or missing feature** — Read the [known issues](docs/KNOWN_FAULTS.txt) and [installation notes](docs/INSTALL.txt). If the problem persists, [report it](https://github.com/itsdeeezy/GTA-4-Project-IV6/issues/new/choose). Check reports for personal information before sharing.

[Controls](docs/Controls.txt) · [Winter guide](docs/Winter%20Guide.md) · [Winter switches](docs/SWITCHES.txt) · [All features](docs/README.txt)

## Help build IV6

The [contributor guide](CONTRIBUTING.md) covers the Rust launcher, 33 managed gameplay modules and native reference code. You can also help by checking a specific installation profile, documenting a reproducible bug or improving a confusing instruction.

## Credits and permissions

Project IV6 by [itsdeeezy](https://github.com/itsdeeezy) is a free, unofficial fan project. It is unaffiliated with Rockstar Games and Take-Two Interactive. Game content and trademarks belong to their respective owners.

The [package licenses](docs/LICENSES.txt) and [winter credits](docs/Winter%20-%20sources.txt) identify the IV6 work covered by CC BY-NC-SA 4.0. Geckomacabre's contributions retain their [own terms](docs/LICENSE_GTA-VI-Inspired-HUD.txt). Third-party components keep their respective licenses. The complete package includes additional credits for vehicles, audio and other resources. Keep credits and notices with the work they cover.
