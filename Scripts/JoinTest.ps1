# Starts a server and some bots on this PC, and checks that every bot joins and moves.
# It runs the server through the editor program, so it works with a Launcher install of Unreal.
# Run Build.ps1 first.
#   -Fight      the bots shoot at each other, and the test also needs a kill and a respawn
#   -Brood      like -Fight, but with Brood Warriors and spines instead of rifles
#   -Capture    the bots play the battle map, and the test also needs a base to be taken
#   -Vehicles   like -Capture, but the bots drive and fly, and the test needs a vehicle to be entered and one to be hit
#   -Supply     like -Capture, but the bots drive supply trucks, and the test needs one to bring energy to a base
#   -Energy 200 what each base starts with, out of 1000, to test what happens when it runs out
#   -HackSeconds 30  how long a main base hack takes, instead of 15 minutes
#   -Rebuild    the bots raze the hives that the Compact takes, which otherwise only people do
#   -RebuildSeconds 20  how long that takes, instead of 5 minutes for a hive and 90 seconds for a spire
#   -CompactHolds 6  a base, by its number on the map, that the Compact has from the start. 6 is East Gate, a hive
#   -Lag 100    delays everything the bots send by 100 ms, to test the server's lag correction
param(
    [int]$Bots = 2,
    [int]$Seconds = 0,
    [switch]$Fight,
    [switch]$Brood,
    [switch]$Capture,
    [switch]$Vehicles,
    [switch]$Supply,
    [int]$Energy = -1,
    [int]$HackSeconds = 0,
    [switch]$Rebuild,
    [int]$RebuildSeconds = 0,
    [int]$CompactHolds = -1,
    [int]$Lag = 0,
    [int]$Port = 7777,
    [int]$TimeoutSeconds = 300,
    [string]$EnginePath
)
. (Join-Path $PSScriptRoot 'Common.ps1')

if ($Brood) { $Fight = $true }
if ($Vehicles -and $Supply) { throw 'Choose either -Vehicles or -Supply.' }
if ($Vehicles -or $Supply) { $Capture = $true }
if ($Supply -and $Energy -lt 0) { $Energy = 200 }
if ($Fight -and $Capture) { throw 'Choose either a fight or -Capture.' }
$testName = if ($Vehicles) { 'VEHICLE TEST' } elseif ($Supply) { 'SUPPLY TEST' } elseif ($Capture) { 'CAPTURE TEST' } elseif ($Fight) { 'SHOOT TEST' } else { 'JOIN TEST' }
if ($Seconds -le 0) { $Seconds = if ($Vehicles) { 360 } elseif ($Supply) { 360 } elseif ($Capture) { 180 } elseif ($Fight) { 60 } else { 20 } }
if ($Fight -and $Bots -lt 2) { throw 'A fight needs at least 2 bots.' }
$botOptions = "-PWBot -PWBotSeconds=$Seconds -PWBotTimeout=$TimeoutSeconds"
if ($Fight) { $botOptions += ' -PWBotFight' }
if ($Vehicles) { $botOptions += ' -PWBotVehicles -LogCmds="LogWorldside Verbose"' }
elseif ($Supply) { $botOptions += ' -PWBotSupply -LogCmds="LogWorldside Verbose"' }
elseif ($Capture) { $botOptions += ' -PWBotCapture' }
if ($Rebuild) { $botOptions += ' -PWBotsRebuild' }
if ($Lag -gt 0) { $botOptions += " -PktLag=$Lag" }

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
$fightWorked = -not ($Fight -or $Capture)
try {
    Write-Host 'Starting the server. The first run can take a few minutes.'
    $serverOptions = "-server -port=$Port"
    if (-not $Capture) { $serverOptions += ' -PWArena' }
    # The bases are more than a kilometre apart. Each test starts where its work is.
    elseif ($Supply) { $serverOptions += ' -PWStart=home' }
    elseif (-not $Vehicles) { $serverOptions += ' -PWStart=front' }
    if ($Brood) { $serverOptions += ' -PWArenaBrood' }
    if ($HackSeconds -gt 0) { $serverOptions += " -PWHackSeconds=$HackSeconds" }
    if ($RebuildSeconds -gt 0) { $serverOptions += " -PWRebuildSeconds=$RebuildSeconds" }
    if ($Rebuild) { $serverOptions += ' -PWBotsRebuild' }
    if ($CompactHolds -ge 0) { $serverOptions += " -PWCompactHolds=$CompactHolds" }
    if ($Energy -ge 0) { $serverOptions += " -PWEnergy=$Energy" }
    if ($Fight) { $serverOptions += ' -LogCmds="LogWorldside Verbose"' }
    $server = Start-Unreal 'Server.log' $serverOptions
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while (-not (Test-Log 'Server.log' 'Engine is initialized')) {
        if ($server.HasExited) { throw 'The server closed before it was ready.' }
        if ((Get-Date) -gt $deadline) { throw "The server was not ready after $TimeoutSeconds seconds." }
        Start-Sleep -Seconds 1
    }

    Write-Host "Server is up. Sending in $Bots bots for $Seconds seconds."
    foreach ($i in 1..$Bots) {
        $botProcesses += Start-Unreal "Bot$i.log" "127.0.0.1:$Port -game $botOptions -ExecCmds=`"t.MaxFPS 60`""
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
    if ($Fight) {
        $counts = @{}
        foreach ($tag in 'HIT', 'KILL', 'RESPAWNED') {
            $counts[$tag] = @(Select-String -Path (Join-Path $logs 'Server.log') -Pattern "LogWorldside: (Display: )?${tag}: " -CaseSensitive).Count
        }
        Write-Host "The server saw $($counts['HIT']) hits, $($counts['KILL']) kills and $($counts['RESPAWNED']) respawns."
        $shots = @(Select-String -Path (Join-Path $logs 'Server.log') -Pattern 'SHOT: .* (hit|missed), off centre (-?\d+) cm, lag (-?\d+) ms')
        if ($shots.Count -gt 0) {
            $offCentre = @($shots | ForEach-Object { [int]$_.Matches[0].Groups[2].Value } | Sort-Object)
            $lags = @($shots | ForEach-Object { [int]$_.Matches[0].Groups[3].Value } | Sort-Object)
            $middle = [int][Math]::Floor($shots.Count / 2)
            Write-Host "Out of $($shots.Count) shots, the middle one was $($offCentre[$middle]) cm off centre, with a lag of $($lags[$middle]) ms."
        }
        $fightWorked = $counts['KILL'] -gt 0 -and $counts['RESPAWNED'] -gt 0
    }
    if ($Capture) {
        $events = @(Select-String -Path (Join-Path $logs 'Server.log') -Pattern 'LogWorldside: (Display: )?((CAPTURE|POINT|WAR|POWER|BASE)[A-Z ]*: .*)$' -CaseSensitive)
        foreach ($event in $events) { Write-Host "  $($event.Matches[0].Groups[2].Value)" }
        $fightWorked = @($events | Where-Object { $_.Line -cmatch 'POINT TAKEN: ' }).Count -gt 0
    }
    if ($Supply) {
        $fightWorked = @($events | Where-Object { $_.Line -cmatch 'BASE SUPPLIED: .* brought [1-9]' }).Count -gt 0
    }
    if ($Vehicles) {
        $counts = @{}
        foreach ($tag in 'ENTERED', 'LEFT', 'HIT', 'DESTROYED') {
            $counts[$tag] = @(Select-String -Path (Join-Path $logs 'Server.log') -Pattern "VEHICLE ${tag}: " -CaseSensitive).Count
        }
        Write-Host "Vehicles were entered $($counts['ENTERED']) times, left $($counts['LEFT']) times, hit $($counts['HIT']) times and destroyed $($counts['DESTROYED']) times."
        foreach ($i in 1..$Bots) {
            $log = Join-Path $logs "Bot$i.log"
            if (-not (Test-Path $log)) { continue }
            $jumps = @(Select-String -Path $log -Pattern 'VEHICLE CORRECTED by (\d+) cm' | ForEach-Object { [int]$_.Matches[0].Groups[1].Value })
            if ($jumps.Count -gt 0) { Write-Host "Bot ${i}: the server corrected its driving $($jumps.Count) times, by up to $(($jumps | Measure-Object -Maximum).Maximum) cm." }
        }
        $refused = @(Select-String -Path (Join-Path $logs 'Server.log') -Pattern 'TimeStamp expired').Count
        Write-Host "The server refused $refused steps on foot for being too old. There should be hardly any."
        $fightWorked = $counts['ENTERED'] -gt 0 -and $counts['HIT'] -gt 0 -and $refused -lt 50
    }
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

if ($passed -eq $Bots -and $fightWorked) {
    Write-Host "$testName PASSED ($passed of $Bots bots)" -ForegroundColor Green
    exit 0
}
Write-Host "$testName FAILED ($passed of $Bots bots). Logs are in $logs" -ForegroundColor Red
exit 1
