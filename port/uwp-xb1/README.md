# Xbox One (2013 Jaguar APU) UWP Direct3D 11 Target

This directory holds the UWP Game Mode packaging and Direct3D 11 (`D3D_FEATURE_LEVEL_10_1`) configuration for original Xbox One consoles.

## Key Constraints
- **Target Architecture:** `x64` (`Windows.Xbox`)
- **Graphics Backend:** `bgfx` Direct3D 11 (`display.renderer = "d3d11"`), avoiding runtime OpenGL-to-D3D12 translation overhead on the 1.75 GHz Jaguar CPU.
- **Feature Level:** `D3D_FEATURE_LEVEL_10_1` with offline-compiled `vs_4_0` / `ps_4_0` shaders.
- **Game Mode:** Enabled via `expandedResources` in `Package.appxmanifest` and verified in Xbox Dev Home (**View details -> App type -> Game**).
