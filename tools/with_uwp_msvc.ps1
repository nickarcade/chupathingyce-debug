param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$Command
)

$ErrorActionPreference = "Stop"

function Enter-UwpMsvcEnvironment {
    if ($env:VSCMD_ARG_TGT_ARCH -eq "x64" -and $env:VSCMD_ARG_app_platform -eq "UWP" -and $env:WindowsSdkDir) {
        return
    }

    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) {
        throw "vswhere.exe not found at $vswhere"
    }

    $installPath = & $vswhere -latest -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -property installationPath | Select-Object -First 1

    if (-not $installPath) {
        throw "No Visual Studio installation with x64 C++ tools found via vswhere."
    }

    $vcvars = Join-Path $installPath "VC\Auxiliary\Build\vcvarsall.bat"
    if (-not (Test-Path $vcvars)) {
        throw "vcvarsall.bat not found at $vcvars"
    }

    Write-Host "Loading MSVC x64 UWP environment from $installPath..."
    $envLines = cmd.exe /d /s /c "`"$vcvars`" x64 uwp && set"
    if ($LASTEXITCODE -ne 0) {
        throw "vcvarsall.bat x64 uwp failed with exit code $LASTEXITCODE"
    }

    foreach ($line in $envLines) {
        $eq = $line.IndexOf('=')
        if ($eq -gt 0) {
            $name = $line.Substring(0, $eq)
            $value = $line.Substring($eq + 1)
            [System.Environment]::SetEnvironmentVariable($name, $value, "Process")
        }
    }
}

Enter-UwpMsvcEnvironment

if ($Command -and $Command.Count -gt 0) {
    $exe = $Command[0]
    $argsList = if ($Command.Count -gt 1) { $Command[1..($Command.Count - 1)] } else { @() }
    & $exe @argsList
    exit $LASTEXITCODE
}
