# Winter in Liberty City

Snow covers the roads, roofs, stairs, cars and even people's coats in Liberty City. It runs deep where nobody walks, packs down where cars drive and holds your tracks.

## Try this
- Walk through a park and look back at your footprints. Then drive over them.
- Outside missions, stand in the snow on foot with empty hands and press Shift + G to throw a snowball.
- Visit Columbus Center in Algonquin after dark to see the tree, the rink and the skaters.
- Sit in a car while it snows and watch the wipers clear the glass.
- Snow makes the roads slippery, except in missions. Pick winter tires under Cars > Tyres for more grip.

## Settings
Hold V and press E, or hold Back and press RB on a controller. In OPTIONS, open "Winter and Christmas". Most changes take effect right away. Restart the game for settings marked "after restart". See `SWITCHES.txt` for the full list.

| You want | Set |
|---|---|
| No winter | Select Everything off and press Enter or A. Deep snow disappears immediately. Restart the game to clear street snow, bare trees, the rink and holiday ads. To bring them back, select Turn winter on and restart. |
| Winter without Christmas | Under Christmas, turn off Decorations. Restart the game to remove holiday ads. |
| Less snow | Snow depth, Depth limit, Snowfall |
| No storms | Weather: Blizzards off |
| Normal driving | Cars: Winter grip off |
| Better performance | Under Performance, set Preset to Low or Medium. Start with Medium if your card has 8 GB of video memory or less. For an 8 GB or 12 GB RTX card, also set RTX graphics card to the matching size. I haven't tested RTX on 6 to 8 GB cards. |
| See more detail in the distance | With Standard graphics, set Performance > View distance to 2. This can lower your frame rate. Choose 1 for GTA IV's usual range. RTX always uses 2 for cars and people. |
| Building shadows on snow | With Standard graphics, turn on shadows in the game's graphics menu. RTX uses its own shadows. |

If winter scenery remains after you restart, close the game and set `Enabled=0` in `VIWinter\VIWinter.ini`. If that isn't enough, also move these folders out of the game folder: `update\iv6winter`, `update\0_iv6trees`, `update\0_iv6rink` and, with RTX, `rtx-remix\mods\0_IV6Winter`. To get winter back, put them back and set `Enabled=1`. If you use a mod manager, make these changes in IV6's folder and redeploy the mod. Before updating or uninstalling Project IV6, restore any folders you moved, turn winter on, start the game once, then close it.

## Good to know
- Snow is drawn on top of the ground. It does not change where you can walk.
- Winter sounds are off by default. Turn them on under Christmas > Winter sounds. The volume control is directly below.
- Summer leaves can stay on a few trees with another tree mod or an older gta4-rtx base mod.
- For RTX, install [gta4-rtx 1.8.0](https://github.com/xoxor4d/gta4-rtx/releases/tag/v1.8.0) first with its own installer. Keep its FusionFix. Back up d3d9.dll and the .trex folder. Then choose RTX Remix in IV6. It replaces d3d9.dll and files in .trex.
- If another mod replaces taxis, buses or vans, their Christmas ads may appear in the wrong place.
- RTX Remix uses more memory the longer you play. Restart the game after about an hour.

See `KNOWN_FAULTS.txt` for known issues and `IV6 Licences` for sources and licenses.
