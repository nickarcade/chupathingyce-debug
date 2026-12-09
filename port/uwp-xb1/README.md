# Xbox One (2013 Jaguar APU) UWP Game Mode Direct3D 12 Target

This directory holds the UWP Game Mode packaging and Direct3D 12 (`D3D_FEATURE_LEVEL_11_0`) configuration for original Xbox One consoles (`ninja uwp64`).

## Key Constraints
- **Target Architecture:** `x64` (`Windows.Universal` / `Windows.Xbox` Dev Mode, Game Mode required)
- **Graphics Backend:** `bgfx` Direct3D 12 (`display.renderer = "d3d12"`, `BGFX_CONFIG_VIDEO=0`), avoiding runtime OpenGL translation overhead on the 1.75 GHz Jaguar CPU.
- **Feature Level:** `D3D_FEATURE_LEVEL_11_0` (`tools/bgfx-patches/0018-winrt-d3d12-uwp.patch`) with Shader Model `5.1` (`vs_5_1` / `ps_5_1`) compiled via bundled `d3dcompiler_47.dll` and native DXIL SM 6.0 embedded bgfx shaders.
- **Game Mode:** Enabled via `expandedResources` in `Package.appxmanifest` and verified in Xbox Dev Home (**View details -> App type -> Game**).

- **Build Status:** POSIX `getcwd`/`chdir`/`mkdir`/`rmdir` mapped to UCRT `_getcwd`/`_chdir`/`_mkdir`/`_rmdir` for UWP compilation.
- **CPU Target:** `-march=btver2` (2013 AMD Jaguar APU), frame-paced `GetWriteWatch`, and dirty-tracked uniforms.