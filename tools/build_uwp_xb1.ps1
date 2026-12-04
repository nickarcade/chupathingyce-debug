param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",
    [string]$BuildDirectory = "build\uwp-xb1",
    [string]$Sdl3Root = ""
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot
$buildDir = if ([System.IO.Path]::IsPathRooted($BuildDirectory)) { $BuildDirectory } else { Join-Path $repoRoot $BuildDirectory }

. (Join-Path $PSScriptRoot "with_uwp_msvc.ps1")

$cmakeArgs = @(
    "-S", (Join-Path $repoRoot "port\uwp-xb1"),
    "-B", $buildDir,
    "-G", "Ninja",
    "-DCMAKE_SYSTEM_NAME=WindowsStore",
    "-DCMAKE_SYSTEM_VERSION=10.0",
    "-DCMAKE_BUILD_TYPE=$Configuration",
    "-DHALO_UWP_XB1=ON",
    "-DHALO_D3D11_FL10_1=ON",
    "-DUWP_XB1_STANDALONE_SMOKE=ON"
)

if ($Sdl3Root -and (Test-Path $Sdl3Root)) {
    $cmakeArgs += "-DUWP_XB1_SDL3_ROOT=$Sdl3Root"
}

Write-Host "Configuring Xbox One UWP (WindowsStore / D3D11 FL 10_1) in $buildDir..."
& cmake @cmakeArgs
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }

Write-Host "Building chupathingyce_xb1 ($Configuration)..."
& cmake --build $buildDir --parallel
if ($LASTEXITCODE -ne 0) { throw "CMake build failed." }

Write-Host "Build completed: $buildDir"
