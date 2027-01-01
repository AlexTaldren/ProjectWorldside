# Makes a dedicated server that runs without Unreal installed, in Packaged\Server.
# Needs Unreal built from source.
param(
    [ValidateSet('Development', 'Shipping')] [string]$Configuration = 'Development',
    [string]$EnginePath
)
. (Join-Path $PSScriptRoot 'Common.ps1')

$engine = Find-Engine $EnginePath
if (Test-LauncherEngine $engine) {
    throw "The Unreal at $engine came from the Epic Games Launcher, which cannot compile a dedicated server. See README.md."
}

$output = Join-Path $ProjectRoot 'Packaged/Server'
& (Join-Path $engine 'Engine/Build/BatchFiles/RunUAT.bat') BuildCookRun "-project=$ProjectFile" `
    -server -noclient -serverplatform=Win64 "-serverconfig=$Configuration" `
    -build -cook -stage -pak -archive "-archivedirectory=$output" -unattended -nop4
if ($LASTEXITCODE -ne 0) {
    Write-Host "PACKAGING FAILED (code $LASTEXITCODE)" -ForegroundColor Red
    exit 1
}
Write-Host "Server is in $output" -ForegroundColor Green
