param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",
    [string]$BuildDirectory = "build\uwp-xb1",
    [string]$OutputDirectory = "dist\uwp-xb1",
    [string]$Sdl3Root = ""
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot
$buildDir = if ([System.IO.Path]::IsPathRooted($BuildDirectory)) { $BuildDirectory } else { Join-Path $repoRoot $BuildDirectory }
$outDir = if ([System.IO.Path]::IsPathRooted($OutputDirectory)) { $OutputDirectory } else { Join-Path $repoRoot $OutputDirectory }
$stageDir = Join-Path $buildDir "msix-stage"

. (Join-Path $PSScriptRoot "with_uwp_msvc.ps1")

if (-not $env:WindowsSdkDir -or -not $env:WindowsSDKVersion) {
    throw "Windows SDK environment variables not set after vcvarsall.bat x64 uwp."
}

$sdkBin = Join-Path $env:WindowsSdkDir ("bin\" + $env:WindowsSDKVersion + "x64")
$makeAppx = Join-Path $sdkBin "MakeAppx.exe"
$signTool = Join-Path $sdkBin "SignTool.exe"
foreach ($tool in @($makeAppx, $signTool)) {
    if (-not (Test-Path $tool)) { throw "Missing Windows SDK tool: $tool" }
}

New-Item -ItemType Directory -Force -Path $outDir | Out-Null
if (Test-Path $stageDir) { Remove-Item -Recurse -Force $stageDir }
New-Item -ItemType Directory -Force -Path (Join-Path $stageDir "Assets") | Out-Null

$assetScript = Join-Path $repoRoot "tools\generate_uwp_xb1_assets.py"
if (Get-Command "python" -ErrorAction SilentlyContinue) {
    & python $assetScript (Join-Path $stageDir "Assets")
} elseif (Get-Command "py" -ErrorAction SilentlyContinue) {
    & py -3 $assetScript (Join-Path $stageDir "Assets")
} else {
    throw "Neither python nor py was found in PATH."
}
if ($LASTEXITCODE -ne 0) { throw "Asset generation failed." }

Copy-Item (Join-Path $repoRoot "port\uwp-xb1\Package.appxmanifest") (Join-Path $stageDir "AppxManifest.xml")

$exePath = Join-Path $buildDir "chupathingyce_xb1.exe"
if (-not (Test-Path $exePath)) {
    $exePath = Join-Path $buildDir "$Configuration\chupathingyce_xb1.exe"
}
if (-not (Test-Path $exePath)) {
    throw "Built executable not found in $buildDir"
}
Copy-Item $exePath $stageDir

Get-ChildItem -Path (Split-Path -Parent $exePath) -Filter "*.dll" -ErrorAction SilentlyContinue | ForEach-Object {
    Copy-Item $_.FullName $stageDir
}

if ($Sdl3Root -and (Test-Path (Join-Path $Sdl3Root "bin\SDL3.dll"))) {
    Copy-Item (Join-Path $Sdl3Root "bin\SDL3.dll") $stageDir
}

$suffix = if ($Configuration -eq "Debug") { "-Debug" } else { "" }
$msixPath = Join-Path $outDir "ChupathingyCE-XB1-D3D11$suffix.msix"
$pfxPath = Join-Path $buildDir "xb1-dev.pfx"
$cerPath = Join-Path $outDir "ChupathingyCE-XB1-D3D11$suffix.cer"

Write-Host "Packing MSIX: $msixPath"
& $makeAppx pack /o /d $stageDir /p $msixPath
if ($LASTEXITCODE -ne 0) { throw "MakeAppx failed." }

Write-Host "Generating self-signed SHA-256 test certificate..."
$cert = New-SelfSignedCertificate `
    -Type Custom `
    -Subject "CN=nickarcade" `
    -KeyUsage DigitalSignature `
    -FriendlyName "ChupathingyCE XB1 Dev" `
    -CertStoreLocation "Cert:\CurrentUser\My" `
    -TextExtension @("2.5.29.37={text}1.3.6.1.5.5.7.3.3", "2.5.29.19={text}")

$pwd = ConvertTo-SecureString -String "chupathingy-dev" -Force -AsPlainText
Export-PfxCertificate -Cert $cert -FilePath $pfxPath -Password $pwd | Out-Null
Export-Certificate -Cert $cert -FilePath $cerPath | Out-Null

Write-Host "Signing MSIX with SHA-256..."
& $signTool sign /fd SHA256 /f $pfxPath /p "chupathingy-dev" $msixPath
if ($LASTEXITCODE -ne 0) { throw "SignTool failed." }

Write-Host "Packaged and signed: $msixPath"
