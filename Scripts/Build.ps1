# Compiles the C++ code.
#   Build.ps1                  the editor version, which you need before opening the project
#   Build.ps1 -Target Game     the standalone game
#   Build.ps1 -Target Server   the dedicated server (needs Unreal built from source)
param(
    [ValidateSet('Editor', 'Game', 'Server')] [string]$Target = 'Editor',
    [ValidateSet('Development', 'DebugGame', 'Shipping')] [string]$Configuration = 'Development',
    [string]$EnginePath
)
. (Join-Path $PSScriptRoot 'Common.ps1')

$engine = Find-Engine $EnginePath
if ($Target -eq 'Server' -and (Test-LauncherEngine $engine)) {
    throw "The Unreal at $engine came from the Epic Games Launcher, which cannot compile a dedicated server. See README.md."
}

$targetName = 'ProjectWorldside'
if ($Target -ne 'Game') { $targetName += $Target }

Write-Host "Building $targetName ($Configuration) with $engine"
& (Join-Path $engine 'Engine/Build/BatchFiles/Build.bat') $targetName Win64 $Configuration "-Project=$ProjectFile" -WaitMutex
if ($LASTEXITCODE -ne 0) {
    Write-Host "BUILD FAILED (code $LASTEXITCODE). Copy the first error above." -ForegroundColor Red
    exit 1
}
Write-Host 'BUILD OK' -ForegroundColor Green
