# Build the five native GTA IV plugins

Install Visual Studio C++ Build Tools with x86 MSVC and a Windows SDK, plus Python 3.9 or newer. The build uses Python's standard library only. Open the **x86 Native Tools Command Prompt** in the repository root. Use an absolute path to the full Project IV6 1.5 ZIP. Its three parts stay available in the [data-1.5.0 release](https://github.com/itsdeeezy/GTA4-ProjectIV6/releases/tag/data-1.5.0). The build takes unchanged car data from it, newer packages do not work here.

~~~bat
native\build.cmd "C:\IV6\Project IV6 1.5.zip"
~~~

If the ZIP is unavailable, pass the path to an unchanged copy of the 1.5 release's VIMinimap.asi instead. To select a different Python interpreter, set IV6PY to its absolute executable path before running the build.

The build writes to **native\out**. It compiles CharacterSwitch.asi, GunplayMirror.asi, iFruitRT.asi, 0_IV6CrashLog.asi and VIMinimap.asi. Use these files only after a successful build. The build never installs or starts anything. Scripts, the launcher and supporting runtimes have separate build steps.

## How VIMinimap resources work

The mod shop uses 22 generated vehicle geometry tables. The list is in VIMinimap/WheelOpening.rc and the loader is in VIMinimap/Packed.h. VIMinimap/packdata.py reads just these data tables from the release plugin after checking its SHA-256 and table IDs. It appends them to a newly linked plugin at 64 KiB boundaries and writes an IV6D directory. No released executable code is used in the new plugin. Existing vehicle credits and license terms still apply.

This builds a development copy using the released data. It does not regenerate the tables from their source models. Changes to the table format, game hooks or winter shaders require separate validation and matching assets. Test changes in an isolated copy of GTA IV Complete Edition 1.2.0.59. Never commit the build directory, downloaded release files or game data.
