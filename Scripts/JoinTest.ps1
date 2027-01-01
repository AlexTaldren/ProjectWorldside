# Starts a server and some bots on this PC, and checks that every bot joins and moves.
# It runs the server through the editor program, so it works with a Launcher install of Unreal.
# Run Build.ps1 first.
param(
    [int]$Bots = 2,
    [int]$Seconds = 20,
    [int]$Port = 7777,
    [int]$TimeoutSeconds = 300,
    [string]$EnginePath
)
. (Join-Path $PSScriptRoot 'Common.ps1')

$engine = Find-Engine $EnginePath
$editor = Join-Path $engine 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$logs = Join-Path $ProjectRoot 'Saved/JoinTest'
if (Test-Path $logs) { Remove-Item $logs -Recurse -Force }
New-Item -ItemType Directory $logs | Out-Null

function Start-Unreal([string]$LogName, [string]$Arguments) {
    $log = Join-Path $logs $LogName
    $all = "`"$ProjectFile`" $Arguments -unattended -nosplash -nosound -nullrhi -abslog=`"$log`""
    return Start-Process $editor -ArgumentList $all -PassThru -WindowStyle Hidden
}

function Test-Log([string]$LogName, [string]$Pattern) {
    $log = Join-Path $logs $LogName
    return (Test-Path $log) -and [bool](Select-String -Path $log -Pattern $Pattern -Quiet)
}

$server = $null
$botProcesses = @()
$passed = 0
try {
    Write-Host 'Starting the server. The first run can take a few minutes.'
    $server = Start-Unreal 'Server.log' "-server -port=$Port"
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while (-not (Test-Log 'Server.log' 'Engine is initialized')) {
        if ($server.HasExited) { throw 'The server closed before it was ready.' }
        if ((Get-Date) -gt $deadline) { throw "The server was not ready after $TimeoutSeconds seconds." }
        Start-Sleep -Seconds 1
    }

    Write-Host "Server is up. Sending in $Bots bots for $Seconds seconds."
    foreach ($i in 1..$Bots) {
        $botProcesses += Start-Unreal "Bot$i.log" "127.0.0.1:$Port -game -PWBot -PWBotSeconds=$Seconds -PWBotTimeout=$TimeoutSeconds"
    }

    $deadline = (Get-Date).AddSeconds($TimeoutSeconds + $Seconds + 60)
    while (($botProcesses | Where-Object { -not $_.HasExited }) -and (Get-Date) -lt $deadline) {
        Start-Sleep -Seconds 1
    }

    foreach ($i in 1..$Bots) {
        $log = Join-Path $logs "Bot$i.log"
        $line = $null
        if (Test-Path $log) { $line = Select-String -Path $log -Pattern 'BOT RESULT: .*' | Select-Object -First 1 }
        if ($line) { Write-Host "Bot ${i}: $($line.Matches[0].Value)" } else { Write-Host "Bot ${i}: no result" }
        if (Test-Log "Bot$i.log" 'BOT RESULT: PASS') { $passed++ }
    }
    $joined = 0
    if (Test-Path (Join-Path $logs 'Server.log')) {
        $joined = @(Select-String -Path (Join-Path $logs 'Server.log') -Pattern 'PLAYER JOINED').Count
    }
    Write-Host "The server saw $joined joins."
}
catch {
    Write-Host $_ -ForegroundColor Red
}
finally {
    # Only the programs this script started.
    foreach ($process in @($server) + $botProcesses) {
        if ($process -and -not $process.HasExited) { Stop-Process -Id $process.Id -Force }
    }
}

if ($passed -eq $Bots) {
    Write-Host "JOIN TEST PASSED ($passed of $Bots bots)" -ForegroundColor Green
    exit 0
}
Write-Host "JOIN TEST FAILED ($passed of $Bots bots). Logs are in $logs" -ForegroundColor Red
exit 1
