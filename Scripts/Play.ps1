# Starts a server on this PC, some bots to fight, and the game in a window. Close the game to stop them all.
# Run Build.ps1 first.
#   -Bots 5     how many bots
#   -Hard       the bots aim perfectly
param(
    [int]$Bots = 3,
    [switch]$Hard,
    [int]$Port = 7777,
    [int]$TimeoutSeconds = 300,
    [string]$EnginePath
)
. (Join-Path $PSScriptRoot 'Common.ps1')

$engine = Find-Engine $EnginePath
$binaries = Join-Path $engine 'Engine/Binaries/Win64'
$logs = Join-Path $ProjectRoot 'Saved/Play'
if (Test-Path $logs) { Remove-Item $logs -Recurse -Force }
New-Item -ItemType Directory $logs | Out-Null
$serverLog = Join-Path $logs 'Server.log'

function Start-Hidden([string]$LogName, [string]$Arguments) {
    $log = Join-Path $logs $LogName
    $all = "`"$ProjectFile`" $Arguments -unattended -nosplash -nosound -nullrhi -abslog=`"$log`""
    return Start-Process (Join-Path $binaries 'UnrealEditor-Cmd.exe') -ArgumentList $all -PassThru -WindowStyle Hidden
}

$started = @()
try {
    Write-Host 'Starting the server. The first run can take a few minutes.'
    $server = Start-Hidden 'Server.log' "-server -port=$Port"
    $started += $server
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while (-not ((Test-Path $serverLog) -and (Select-String -Path $serverLog -Pattern 'Engine is initialized' -Quiet))) {
        if ($server.HasExited) { throw "The server closed before it was ready. Its log is $serverLog" }
        if ((Get-Date) -gt $deadline) { throw "The server was not ready after $TimeoutSeconds seconds. Its log is $serverLog" }
        Start-Sleep -Seconds 1
    }

    Write-Host "Starting the game and $Bots bots. Close the game window to stop."
    $game = Start-Process (Join-Path $binaries 'UnrealEditor.exe') -PassThru `
        -ArgumentList "`"$ProjectFile`" 127.0.0.1:$Port -game -windowed -ResX=1600 -ResY=900 -abslog=`"$(Join-Path $logs 'Game.log')`""
    $started += $game
    $botOptions = '-PWBot -PWBotFight -PWBotSeconds=0'
    if (-not $Hard) { $botOptions += ' -PWBotEasy' }
    for ($i = 1; $i -le $Bots; $i++) {
        $started += Start-Hidden "Bot$i.log" "127.0.0.1:$Port -game $botOptions -ExecCmds=`"t.MaxFPS 60`""
    }
    $game.WaitForExit()
}
catch {
    Write-Host $_ -ForegroundColor Red
    exit 1
}
finally {
    # Only the programs this script started.
    foreach ($process in $started) {
        if ($process -and -not $process.HasExited) { Stop-Process -Id $process.Id -Force }
    }
}
