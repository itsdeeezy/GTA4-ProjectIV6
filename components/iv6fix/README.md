# IV6 Fix for Standard graphics

This is the code of the modified FusionFix plug-in in IV6 1.6, published under [GPLv3](license). The snapshot covers the plug-in source, tools, settings and build instructions. It is based on [GTAIV.EFLC.FusionFix](https://github.com/ThirteenAG/GTAIV.EFLC.FusionFix) at b142d82.

Version 1.6 adds **FSR** and **Frame generation** to the game's Graphics page. They are built from the files in this folder: [fsr.h](source/iv6/fsr.h), [settings.ixx](source/settings.ixx), [temporal.ixx](source/temporal.ixx) and the texts in [settings](settings/). Copy `source` and `settings` from here over the full build tree to rebuild it.

For the complete build tree, including external dependencies, shaders and assets, open the ZIP saved by the Project IV6 launcher. Extract the **source/IV6 Fix** folder and follow [the supplied build instructions](READ%20ME%20-%20source.txt). The [build scripts](BUILD%20SCRIPTS.txt) are stored as text. Keep the original notices with each dependency.
