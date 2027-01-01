# Shared by the other scripts in this folder.
$ErrorActionPreference = 'Stop'

$ProjectRoot = Split-Path -Parent $PSScriptRoot
$ProjectFile = Join-Path $ProjectRoot 'ProjectWorldside.uproject'

# Finds the Unreal folder: -EnginePath first, then the PW_ENGINE environment variable,
# then the install that the Epic Games Launcher registered for the version in the .uproject file.
function Find-Engine([string]$EnginePath) {
    if (-not $EnginePath) { $EnginePath = $env:PW_ENGINE }
    if (-not $EnginePath) {
        $version = (Get-Content $ProjectFile -Raw | ConvertFrom-Json).EngineAssociation
        $key = "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$version"
        if (Test-Path $key) { $EnginePath = (Get-ItemProperty $key).InstalledDirectory }
    }
    if (-not $EnginePath -or -not (Test-Path (Join-Path $EnginePath 'Engine'))) {
        throw 'Could not find Unreal. Pass -EnginePath with the folder that contains "Engine", for example -EnginePath "D:\Epic Games\UE_5.9".'
    }
    return $EnginePath
}

# A Launcher install has this file and cannot compile the dedicated server.
function Test-LauncherEngine([string]$Engine) {
    return Test-Path (Join-Path $Engine 'Engine/Build/InstalledBuild.txt')
}
