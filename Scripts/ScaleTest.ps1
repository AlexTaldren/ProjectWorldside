# Measures how large a battle this PC can hold. Run Build.ps1 first, and close other heavy programs.
#
# By default it starts one server, fills it with bots in stages, and gives every bot a pretend connection that the server
# has to keep up to date. That covers what the server does for its players, except reading what they send.
#   -StageList '64,128'    how many soldiers to try, both sides together
#   -Viewers 0        how many pretend connections: -1 is one for each soldier
#   -Clients 8        also joins with this many real games without windows, which shows the cost of reading what players send
#   -Trace            records where the time goes, for Unreal Insights. It slows everything down, so don't compare its times
#   -Draw             measures how fast the game draws instead, without showing a window
#   -Photos           with -Draw: also takes screenshots, which spoils the times
#   -ServerOptions    extra options for the server, such as '-UseIrisReplication=1'
param(
    [string]$StageList = '32,64,128,200,300,400,500',
    [int]$Viewers = -1,
    [int]$Clients = 0,
    [int]$Settle = 40,
    [int]$Seconds = 30,
    [switch]$Trace,
    [switch]$Draw,
    [switch]$Photos,
    [int]$Width = 1920,
    [int]$Height = 1080,
    [string]$ServerOptions = '',
    [string]$Name = 'Run',
    [int]$Port = 7787,
    [int]$TimeoutSeconds = 300,
    [string]$EnginePath
)
. (Join-Path $PSScriptRoot 'Common.ps1')

$Stages = @($StageList -split '[ ,]+' | ForEach-Object { [int]$_ })
$engine = Find-Engine $EnginePath
$binaries = Join-Path $engine 'Engine/Binaries/Win64'
$logs = Join-Path $ProjectRoot "Saved/ScaleTest/$Name"
if (Test-Path $logs) { Remove-Item $logs -Recurse -Force }
New-Item -ItemType Directory $logs | Out-Null

$started = @()
function Start-Unreal([string]$Program, [string]$LogName, [string]$Arguments) {
    $log = Join-Path $logs $LogName
    $all = "`"$ProjectFile`" $Arguments -unattended -nosplash -nosound -abslog=`"$log`""
    $process = Start-Process (Join-Path $binaries $Program) -ArgumentList $all -PassThru -WindowStyle Hidden
    $script:started += $process
    return $process
}

function Find-InLog([string]$LogName, [string]$Pattern) {
    $log = Join-Path $logs $LogName
    if (Test-Path $log) { return @(Select-String -Path $log -Pattern $Pattern -CaseSensitive) }
    return @()
}

function Wait-ForServer($Server, [string]$LogName) {
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while ((Find-InLog $LogName 'Engine is initialized').Count -eq 0) {
        if ($Server.HasExited) { throw "The server closed before it was ready. Its log is in $logs" }
        if ((Get-Date) -gt $deadline) { throw "The server was not ready after $TimeoutSeconds seconds." }
        Start-Sleep -Seconds 1
    }
}

# Turns "SCALE: a=1 b=2" into an object.
function Read-Numbers([string]$Line) {
    $numbers = [ordered]@{}
    foreach ($match in [regex]::Matches($Line, '(\w+)=(-?[\d.]+)')) {
        $numbers[$match.Groups[1].Value] = [double]::Parse($match.Groups[2].Value, [cultureinfo]::InvariantCulture)
    }
    return [pscustomobject]$numbers
}

$results = @()
try {
    if ($Draw) {
        foreach ($count in $Stages) {
            $each = [int][Math]::Ceiling($count / 2)
            $server = Start-Unreal 'UnrealEditor-Cmd.exe' "Server$count.log" "-server -port=$Port -PWBots=$each -nullrhi $ServerOptions"
            Wait-ForServer $server "Server$count.log"
            Start-Sleep -Seconds $Settle
            $options = "127.0.0.1:$Port -game -RenderOffscreen -windowed -ResX=$Width -ResY=$Height -PWBot -PWBotCapture -PWBotFrameTimes -PWBotSeconds=$($Seconds + 25) -ExecCmds=`"t.MaxFPS 0, r.VSync 0`""
            if ($Photos) { $options += ' -PWBotPhotos' }
            $game = Start-Unreal 'UnrealEditor.exe' "Game$count.log" $options
            if (-not $game.WaitForExit(1000 * ($TimeoutSeconds + $Seconds))) { Stop-Process -Id $game.Id -Force }
            Stop-Process -Id $server.Id -Force
            $server.WaitForExit()
            $line = Find-InLog "Game$count.log" 'DRAW: .*' | Select-Object -First 1
            if ($line) {
                $result = Read-Numbers $line.Matches[0].Value
                $result | Add-Member -NotePropertyName soldiers -NotePropertyValue $count
                $results += $result
                Write-Host "$count soldiers: $($line.Matches[0].Value)"
            }
            else { Write-Host "${count} soldiers: no result" -ForegroundColor Red }
        }
    }
    else {
        $options = "-server -port=$Port -nullrhi -PWScale -PWScaleStages=$($Stages -join ',') -PWScaleViewers=$Viewers -PWScaleSettle=$Settle -PWScaleSeconds=$Seconds $ServerOptions"
        if ($Trace) { $options += " -trace=cpu,frame,bookmark -statnamedevents -tracefile=`"$(Join-Path $logs 'Server.utrace')`"" }
        $server = Start-Unreal 'UnrealEditor-Cmd.exe' 'Server.log' $options
        Wait-ForServer $server 'Server.log'
        Write-Host "Server is up. This takes about $([Math]::Ceiling($Stages.Count * ($Settle + $Seconds) / 60)) minutes."
        for ($i = 1; $i -le $Clients; $i++) {
            $null = Start-Unreal 'UnrealEditor-Cmd.exe' "Client$i.log" "127.0.0.1:$Port -game -nullrhi -PWBot -PWBotCapture -PWBotSeconds=0 -ExecCmds=`"t.MaxFPS 60`""
        }
        $deadline = (Get-Date).AddSeconds(($Stages.Count * ($Settle + $Seconds)) * 2 + $TimeoutSeconds)
        $shown = 0
        while ($true) {
            $ended = $server.HasExited
            $lines = @(Find-InLog 'Server.log' 'SCALE: .*')
            for (; $shown -lt $lines.Count; $shown++) {
                $results += Read-Numbers $lines[$shown].Matches[0].Value
                Write-Host $lines[$shown].Matches[0].Value
            }
            if ($ended) { break }
            if ((Get-Date) -gt $deadline) { throw 'The server took too long.' }
            Start-Sleep -Seconds 2
        }
        if ($Clients -gt 0) { Write-Host "$((Find-InLog 'Server.log' 'PLAYER JOINED').Count) real games joined." }
    }
}
catch {
    Write-Host $_ -ForegroundColor Red
}
finally {
    # Only the programs this script started.
    foreach ($process in $started) {
        if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force }
    }
}

$results | Export-Csv (Join-Path $logs 'Results.csv') -NoTypeInformation
if ($results.Count -eq $Stages.Count) {
    Write-Host "SCALE TEST DONE. The numbers are in $(Join-Path $logs 'Results.csv')" -ForegroundColor Green
    exit 0
}
Write-Host "SCALE TEST FAILED: $($results.Count) of $($Stages.Count) stages gave a result. Logs are in $logs" -ForegroundColor Red
exit 1
