# Android Device Lab

Windows toolkit for inspecting and controlling BlueStacks 5 and its ADB.
The core is a C++20 library without GUI dependencies; the Qt GUI is not built yet.

## What works (covered by unit tests, checked on BlueStacks 5.22.285.1013)
- Safe process runner (no shell, timeouts, exit codes, output limits) and detached launcher
- ADB locator and client (BlueStacks `HD-Adb.exe`, Android SDK, PATH); `getprop`-based device info
- BlueStacks detection (registry), instances and VM settings via `BstkVMMgr`, ADB port from VM port forwarding
- Instance start/stop (`HD-Player.exe --instance <name>`, `controlvm`)
- Diagnostics report: every value is labelled with its source; unavailable values are shown as unavailable
- Settings: read current values, validate requested changes, verified backups of BlueStacks config files
  (it never edits BlueStacks files)
- Game launcher: app list from the BlueStacks app cache, Free Fire lookup (`com.dts.freefireth`,
  `com.dts.freefiremax`), launch through `HD-Player.exe --instance <name> --cmd launchAppWithBsx --package <pkg>`
- Performance monitor: host/emulator CPU and RAM, emulator GPU (Windows counters)

## Known limitations
- The bundled ADB (1.0.36) answers `getprop` but closes the connection for `wm`, `cat`, `pm`, `ls`.
  Values that need them are reported as unavailable. App state/stop is not implemented for that reason.
- ACPI power-button stop did not stop the VM in tests; the tool reports this and does not escalate unless asked.
- FPS and hardware temperature are not available (no supported source).
- Not implemented yet: Qt GUI, writing settings to BlueStacks.
- Games may treat an emulator differently; this project does not modify games or bypass any protection.

## Command-line tools (build/…/Debug or the portable package `bin\`)
`adl_probe` (ADB), `adl_emulator_probe` (instances; `start`/`stop` need `--yes`), `adl_diag` (diagnostics),
`adl_settings` (`show`, `plan [--backup]`), `adl_apps` (`list`, `freefire`, `launch <pkg> --yes`), `adl_perf`.

## Build
Requires CMake 3.20+, a recent Visual Studio (MSVC) and Git (dependencies are fetched).

    cmake --preset vs2022-x64 -DADL_BUILD_GUI=OFF
    cmake --build --preset debug
    ctest --preset debug --output-on-failure

The GUI needs Qt 6 (MSVC 2022 64-bit): set `ADL_QT_PREFIX` to the Qt directory and omit `-DADL_BUILD_GUI=OFF`.

## Portable package (command-line tools, static runtime)

    powershell -ExecutionPolicy Bypass -File scripts\make-portable.ps1