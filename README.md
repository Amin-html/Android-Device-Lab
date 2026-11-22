# Android Device Lab

Windows desktop toolkit for inspecting and controlling BlueStacks 5 and ADB.
The core is a C++20 library with no GUI dependency; the Qt GUI is not built yet.

## Implemented (core library, covered by unit tests)
- Safe process runner (no shell, timeouts, exit codes, output limits) and detached launcher
- ADB locator (config, BlueStacks `HD-Adb.exe` via registry, Android SDK, PATH)
- ADB client: devices, connect, getprop-based device info, packages, app launch
- BlueStacks detection (registry), instance listing and VM settings through `BstkVMMgr`
- Instance start (`HD-Player.exe --instance <name>`) and stop (ACPI power button, optional force)

## Known limitations
- With BlueStacks 5.22 and its bundled ADB 1.0.36, `adb shell` answers `getprop` but commands
  such as `wm`, `cat`, `pm` and `ls` fail with `error: closed`. Missing values are reported as
  unavailable; they are never invented.
- Start/stop were written against BlueStacks documentation found online and still need
  verification on each BlueStacks version.
- Not implemented yet: Qt GUI, settings editor, game launcher, performance monitor.

## Build
Requires CMake 3.20+, a recent Visual Studio (MSVC) and Git (dependencies are fetched).

    cmake --preset vs2022-x64 -DADL_BUILD_GUI=OFF
    cmake --build --preset debug
    ctest --preset debug --output-on-failure

Command-line probes: `build\vs2022\Debug\adl_probe.exe` (ADB) and
`adl_emulator_probe.exe` (instances; `start`/`stop` need `--yes`).