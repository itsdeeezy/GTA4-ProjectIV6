# Project IV6 licensing

Copyright (c) 2026 itsdeeezy

The launcher, its interface code and all other code solely owned by itsdeeezy are free software under the [GNU General Public License](LICENSE), version 3 or (at your option) any later version. You may use, change, share and even sell that code. If you share it or something built from it, pass on the source under the same license and keep the copyright notices. It comes without any warranty.

Versions up to 1.6.0 were published under the MIT License. Copies of those versions keep that license.

## Additional permission

Under section 7 of the GNU GPL version 3, itsdeeezy gives you permission to link or combine this code with the following, and to share the result, even where their terms differ from the GPL:

- Grand Theft Auto IV and the components listed below under their own terms
- NVIDIA DLSS (NGX), AMD FSR and the system libraries of Windows, Direct3D and Vulkan
- Script Hook and Script Hook .NET

The GPL still covers the code itself. This permission applies only to code solely owned by itsdeeezy. Anyone may remove it from their own modified version. GPL code by other people comes without it unless they grant it themselves.

## Components

The package combines separately licensed work. A file or component that incorporates someone else's work remains subject to the applicable terms, including where it sits alongside this code.

| Component | Applicable terms |
| --- | --- |
| Original launcher code | GPL version 3 or later. The gameplay screenshot and bundled installer metadata retain the rights of their respective creators. Rust dependencies retain their own licenses. |
| IV6 gameplay, winter and minimap | The [distribution notices](docs/Winter%20-%20sources.txt) and [HUD notices](docs/LICENSES.txt) accompany the package. The GPL grant covers only code exclusively owned by itsdeeezy. |
| Modified GTA VI-Inspired HUD | [Geckomacabre's terms](docs/LICENSE_GTA-VI-Inspired-HUD.txt) apply to their work. Preserve attribution, licensing, free distribution and modification notices. |
| IV6 Fix | [GPL version 3](components/iv6fix/license) for the FusionFix adaptation. The GitHub package includes the corresponding source. |
| AMD FSR SDK 2.4 | Unmodified, signed AMD binaries in the 1.6 package, not in this repository. AMD's binary redistribution license travels with them as `FSR-SDK-License.md` and is installed beside the files. Not covered by the GPL grant. |
| NVIDIA DLSS 310.9 | Unmodified, signed NVIDIA libraries in the 1.6 package, not in this repository. NVIDIA's license is installed in `IV6 Licences`. © NVIDIA Corporation. Not covered by the GPL grant. |
| 64-bit renderer | GPL version 3 or later for the code by itsdeeezy, including the ray tracing and the work around the upscalers. It is built on b-bridge (NVIDIA, MIT) and DXVK (zlib), which keep [their licenses](components/render64/LICENSES.txt). |
| Plug-in header of IV6 Fix | [`iv6fix_api.h`](components/iv6fix/source/iv6/iv6fix_api.h) stays under the MIT License, so a plug-in under any license can use it. |
| Living Water | GPL version 3 or later, with [notices for the libraries it uses](components/living-water/LICENSE). |
| Sky data | The Moon: NASA's Scientific Visualization Studio, [CGI Moon Kit](https://svs.gsfc.nasa.gov/4720), public domain. Stars: Yale Bright Star Catalogue, 5th edition (Hoffleit and Warren 1991, CDS V/50). |
| Other dependencies | Follow each component's own notices. These include [MinHook](third_party/minhook/LICENSE.txt), the NVIDIA headers and the script and rendering dependencies. |
| Vehicle models, game assets, sounds, fonts and other media | Excluded from the GPL grant. See the package credits, source inventories and individual licenses. GTA IV and its trademarks belong to their respective owners. |

The complete mod is a free fan project with mixed licensing. No permission to sell or relicense the entire mod, redistribute GTA IV, or use third-party assets commercially follows from the GPL on original code.
