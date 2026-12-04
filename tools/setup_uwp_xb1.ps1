param(
    [string]$DepsRoot = "build\uwp-xb1-deps",
    [switch]$WithSDL3
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot
$depsDir = if ([System.IO.Path]::IsPathRooted($DepsRoot)) { $DepsRoot } else { Join-Path $repoRoot $DepsRoot }
New-Item -ItemType Directory -Force -Path $depsDir | Out-Null

# Stage-1 smoke bring-up works without external repos; pass -WithSDL3 for Stage-2 SDL3-uwp integration.
if ($WithSDL3) {
    $sdlRepo = Join-Path $depsDir "SDL3-uwp"
    if (-not (Test-Path (Join-Path $sdlRepo "CMakeLists.txt"))) {
        Write-Host "Cloning XboxEmulationHub/SDL3-uwp..."
        & git clone --depth 1 https://github.com/XboxEmulationHub/SDL3-uwp.git $sdlRepo
        if ($LASTEXITCODE -ne 0) { throw "Failed to clone SDL3-uwp" }
    }
    Write-Host "SDL3-uwp ready at $sdlRepo"
} else {
    Write-Host "Stage-1 zero-dependency UWP-XB1 setup complete (pass -WithSDL3 to fetch XboxEmulationHub/SDL3-uwp)."
}
