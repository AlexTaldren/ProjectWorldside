# Shared by the other scripts in this folder.
$ErrorActionPreference = 'Stop'

$ProjectRoot = Split-Path -Parent $PSScriptRoot
$ProjectFile = Join-Path $ProjectRoot 'ProjectWorldside.uproject'

# Finds the Unreal folder: -EnginePath first, then the PW_ENGINE environment variable,
# then the install that is registered in Windows for the version in the .uproject file.
function Find-Engine([string]$EnginePath) {
    if (-not $EnginePath) { $EnginePath = $env:PW_ENGINE }
    if (-not $EnginePath) {
        $version = (Get-Content $ProjectFile -Raw | ConvertFrom-Json).EngineAssociation
        $key = "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$version"
        if (Test-Path $key) { $EnginePath = (Get-ItemProperty $key).InstalledDirectory }
        # Some installs are listed here instead, as one value for each version.
        $builds = 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds'
        if (-not $EnginePath -and (Test-Path $builds)) { $EnginePath = (Get-Item $builds).GetValue($version) }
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
