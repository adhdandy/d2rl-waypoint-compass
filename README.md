# d2rl-waypoint-compass

D2RLoader plugin for Diablo II: Resurrected that shows a compass pointing to the nearest waypoint in the current zone.

## What it does

- Scans the current level and its waypoint objects to find the nearest waypoint to the player.
- Points the compass icon toward that waypoint in screen space and updates as the player moves.
- Draws through D2R's native HUD panel widgets instead of presenting a separate overlay window.
- Dims the icon when the zone has no waypoint and hides it outside active gameplay, loading screens, or cutscenes.
- Checks native byte guards before activating. If the running D2R build does not match, the plugin stays inert and logs a warning.

## Requirements

- Windows x64.
- D2RLoader 1.4.0 or newer (plugin ABI 5).
- A D2R build that passes the plugin's native byte guards.

## Install

Copy `Waypoint Compass.dll` into the global plugin folder:

```text
<game>/d2rloader/plugins/Waypoint Compass.dll
```

Or into a mod scope:

```text
<game>/mods/<mod>/d2rloader/plugins/Waypoint Compass.dll
```

Restart D2RLoader after installing or replacing the DLL.

## Configuration

D2RLoader creates the config file on first load:

- Global scope: `<game>/d2rloader/config/compass-hud.toml`
- Mod scope: `<game>/mods/<mod>/d2rloader/config/compass-hud.toml`

An old `waypoint-compass.toml` is deleted on load.

Default contents:

```toml
[waypoint-compass]
enabled = true
anchor = "bottom_right"
offset_x = 9
offset_y = 9
scale = 1.0
```

- `enabled`: set to `false` to disable the plugin without uninstalling it.
- `anchor`: `top_left`, `top_right`, `bottom_left`, or `bottom_right`.
- `offset_x` and `offset_y`: pixels inward from the anchored edges, clamped to a minimum of 8 pixels.
- `scale`: compass size multiplier, clamped between 0.5 and 2.0.
- Restart D2R after editing the file.

## Build

Requirements: Visual Studio 2022 with Desktop development with C++ and CMake 3.29 or newer.

Run:

```bat
build.cmd
```

Output:

```text
build\Release\Waypoint Compass.dll
```

Or build manually:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The D2RLoader PluginSDK is vendored in `third_party/PluginSDK`, so no downloads are needed.
