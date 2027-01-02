<#
.SYNOPSIS
E8's lag test: a server and one client on three networks, reading the [Net], [Input] and [Replicas]
lines, then NetBench's 8-client run.

.DESCRIPTION
Each pass starts a server and one client in scene 4, sends no keys, and lets them run -WarmSeconds plus
-Seconds. Then it closes the client and lets the server stop on its own. It reads the last -Seconds
lines of each kind, which skips the warm-up: GNS reads loss as unknown until its first 5 s window ends,
so the [Net] lines start about 5 s after connecting, and -WarmSeconds must stay above 5.
  pass           server flag  client flag  pass rule
  clean          none         none         ping at most 5 ms, loss in 0.0% on both sides, held 0,
                                           resets 0, longest run under 4
  loss           0,0,0,5      0,0,0,5      loss in 2 to 8% on both sides, held at most -HeldPercent,
                                           resets 0, longest run under 4, missed per second above clean's
  home and loss  0,0,0,5      30,5,30,5    ping 25 to 45 ms above clean's, held at most -HeldPercent,
                                           resets 0, longest run under 4
Every pass also needs [Net] lines on both sides, both processes to exit 0 and show 0 leaked blocks, and
no [WARNING]. "missed above clean's" needs the clean pass in the same run.
Then it runs NetBench, which passes on its own rules (E8.6) and prints its numbers.
GNS draws its fake loss on real time, so the loss numbers change from run to run. The client opens a
window, which may take focus; the script sends no keys, so focus does not matter. About 90 s.

.EXAMPLE
.\scripts\check-lag.ps1
.\scripts\check-lag.ps1 -Passes clean, loss -Seconds 10
#>
param(
    [ValidateSet("Debug", "Release")] [string]$Config = "Debug",
    [string]$OutDir = "$env:TEMP\vkn-check-lag",
    [ValidateSet("clean", "loss", "homeloss")] [string[]]$Passes = @("clean", "loss", "homeloss"),
    [int]$WarmSeconds = 6,
    [int]$Seconds = 15,
    [double]$HeldPercent = 1.0,
    [switch]$SkipBench
)
$ErrorActionPreference = "Stop"
$bin = Join-Path (Split-Path $PSScriptRoot) "bin\x64\$Config"
$exe = Join-Path $bin "VKN.exe"
$bench = Join-Path $bin "NetBench.exe"
if (-not (Test-Path $exe)) { throw "No exe at $exe. Build first: cmake --build --preset x64-$Config" }
if (-not $SkipBench -and -not (Test-Path $bench)) { throw "No NetBench at $bench. Build it: cmake --build --preset x64-$Config --target NetBench" }
New-Item -ItemType Directory -Force $OutDir | Out-Null
$env:VKN_NO_DIALOGS = "1"
$clock = [System.Diagnostics.Stopwatch]::StartNew()
$failures = [System.Collections.Generic.List[string]]::new()

$networks = @{
    clean    = @{ Server = @(); Client = @() }
    loss     = @{ Server = @("--fake-network", "0,0,0,5"); Client = @("--fake-network", "0,0,0,5") }
    homeloss = @{ Server = @("--fake-network", "0,0,0,5"); Client = @("--fake-network", "30,5,30,5") }
}

function Write-Step([string]$Text)
{
    Write-Host ("{0,6:N1}s  {1}" -f $clock.Elapsed.TotalSeconds, $Text)
}

function Start-Role([string]$Name, [string[]]$ArgList)
{
    Write-Step "start $Name ($($ArgList -join ' '))"
    $process = Start-Process $exe -ArgumentList $ArgList -PassThru -WorkingDirectory $bin `
        -RedirectStandardOutput "$OutDir\$Name.out" -RedirectStandardError "$OutDir\$Name.err"
    # Read the handle now, or ExitCode stays empty after the process ends
    $null = $process.Handle
    return $process
}

function Read-Log([string]$Name)
{
    # The leak report colours its numbers. Strip the colour codes so the text can be matched
    (Get-Content "$OutDir\$Name.out", "$OutDir\$Name.err" -ErrorAction SilentlyContinue) -replace "\x1b\[[0-9;]*m", ""
}

function Test-Check([string]$What, [bool]$Held)
{
    Write-Host ("  {0}  {1}" -f $(if ($Held) { "pass" } else { "FAIL" }), $What)
    if (-not $Held) { $failures.Add($What) }
}

function Get-Matches($Log, [string]$Pattern, [int]$Last)
{
    # The groups of each line that matches, the last $Last of them
    @($Log | Select-String $Pattern | Select-Object -Last $Last | ForEach-Object { , $_.Matches[0].Groups })
}

function Get-Mean($Values)
{
    $values = @($Values)
    if ($values.Count -eq 0) { return [double]::NaN }
    ($values | Measure-Object -Average).Average
}

# Server ticks: the client's start, the warm-up, the read, and time to close
$ticks = 60 * (2 + $WarmSeconds + $Seconds + 6)
$results = @{}

foreach ($pass in $Passes)
{
    Write-Host "`n=== pass: $pass ==="
    $serverName = "$pass-server"
    $clientName = "$pass-client"
    $server = Start-Role $serverName (@("--server", "--scene", "4", "--ticks", "$ticks") + $networks[$pass].Server)
    Start-Sleep -Seconds 2
    $client = Start-Role $clientName (@("--connect", "127.0.0.1", "--scene", "4") + $networks[$pass].Client)
    Write-Step "warm up for $WarmSeconds s, then read $Seconds s"
    Start-Sleep -Seconds ($WarmSeconds + $Seconds)

    Write-Step "close the client"
    $client.CloseMainWindow() | Out-Null
    if (-not $client.WaitForExit(15000)) { $client.Kill(); $failures.Add("$pass client did not close within 15 s") }
    Write-Step "waiting for the server's $ticks ticks to run out"
    if (-not $server.WaitForExit(($ticks / 60 + 30) * 1000)) { $server.Kill(); $failures.Add("$pass server did not stop on its own") }

    $clientLog = Read-Log $clientName
    $serverLog = Read-Log $serverName
    $clientNet = Get-Matches $clientLog "\[Net\] ping (-?\d+) ms \| loss in ([\d.]+)%" $Seconds
    $serverNet = Get-Matches $serverLog "\[Net\] connection \S+ \| ping (-?\d+) ms \| loss in ([\d.]+)%" $Seconds
    $inputs = Get-Matches $serverLog "\[Input\] player \S+ \| missed (\d+) \| longest run (\d+)" $Seconds
    $replicas = Get-Matches $clientLog "interpolated (\d+) extrapolated (\d+) held (\d+) \| resets (\d+)" $Seconds

    $drawn = 0; $held = 0; $resets = 0
    foreach ($g in $replicas) { $drawn += [int]$g[1].Value + [int]$g[2].Value + [int]$g[3].Value; $held += [int]$g[3].Value; $resets += [int]$g[4].Value }
    $r = [pscustomobject]@{
        ClientNetLines = $clientNet.Count
        ServerNetLines = $serverNet.Count
        Ping = Get-Mean ($clientNet | ForEach-Object { [double]$_[1].Value })
        ClientLoss = Get-Mean ($clientNet | ForEach-Object { [double]$_[2].Value })
        ServerLoss = Get-Mean ($serverNet | ForEach-Object { [double]$_[2].Value })
        Missed = Get-Mean ($inputs | ForEach-Object { [double]$_[1].Value })
        LongestRun = [int](($inputs | ForEach-Object { [int]$_[2].Value } | Measure-Object -Maximum).Maximum)
        HeldPercent = if ($drawn) { 100.0 * $held / $drawn } else { [double]::NaN }
        Held = $held
        Resets = $resets
        ReplicaLines = $replicas.Count
    }
    $results[$pass] = $r

    Write-Host "  numbers"
    Write-Host ("    ping {0:N1} ms | loss in: client {1:N1}%, server {2:N1}% | missed {3:N1}/s, longest run {4} | held {5} ({6:N2}%), resets {7} | lines: client [Net] {8}, server [Net] {9}, [Replicas] {10}" -f
        $r.Ping, $r.ClientLoss, $r.ServerLoss, $r.Missed, $r.LongestRun, $r.Held, $r.HeldPercent, $r.Resets,
        $r.ClientNetLines, $r.ServerNetLines, $r.ReplicaLines)

    Write-Host "  checks"
    Test-Check "$pass`: [Net] lines on both sides (client $($r.ClientNetLines), server $($r.ServerNetLines))" ($r.ClientNetLines -gt 0 -and $r.ServerNetLines -gt 0)
    Test-Check "$pass`: 0 resets (got $($r.Resets))" ($r.ReplicaLines -gt 0 -and $r.Resets -eq 0)
    Test-Check "$pass`: longest input miss run under 4 (got $($r.LongestRun))" ($inputs.Count -gt 0 -and $r.LongestRun -lt 4)
    switch ($pass)
    {
        "clean"
        {
            Test-Check "clean: ping at most 5 ms (got $([math]::Round($r.Ping, 1)))" ($r.Ping -le 5)
            Test-Check "clean: loss in 0.0% on both sides (client $($r.ClientLoss), server $($r.ServerLoss))" ($r.ClientLoss -eq 0 -and $r.ServerLoss -eq 0)
            Test-Check "clean: held 0 (got $($r.Held))" ($r.Held -eq 0)
        }
        "loss"
        {
            Test-Check ("loss: client loss in 2 to 8% (got {0:N1})" -f $r.ClientLoss) ($r.ClientLoss -ge 2 -and $r.ClientLoss -le 8)
            Test-Check ("loss: server loss in 2 to 8% (got {0:N1})" -f $r.ServerLoss) ($r.ServerLoss -ge 2 -and $r.ServerLoss -le 8)
            Test-Check ("loss: held at most {0}% (got {1:N2})" -f $HeldPercent, $r.HeldPercent) ($r.HeldPercent -le $HeldPercent)
            if ($results.ContainsKey("clean"))
            {
                Test-Check ("loss: missed per second above clean's ({0:N1} against {1:N1})" -f $r.Missed, $results["clean"].Missed) ($r.Missed -gt $results["clean"].Missed)
            }
        }
        "homeloss"
        {
            Test-Check ("homeloss: held at most {0}% (got {1:N2})" -f $HeldPercent, $r.HeldPercent) ($r.HeldPercent -le $HeldPercent)
            if ($results.ContainsKey("clean"))
            {
                $rise = $r.Ping - $results["clean"].Ping
                Test-Check ("homeloss: ping 25 to 45 ms above clean's (rose {0:N1})" -f $rise) ($rise -ge 25 -and $rise -le 45)
            }
        }
    }
    Test-Check "$pass`: the server and the client exit 0" ($server.ExitCode -eq 0 -and $client.ExitCode -eq 0)
    foreach ($name in $serverName, $clientName)
    {
        $log = Read-Log $name
        Test-Check "$name shows 0 leaked blocks" ([bool]($log -match "Leaked blocks\s*:\s*0\b"))
        Test-Check "$name prints no [WARNING]" (-not ($log -match "\[WARNING\]"))
    }
}

if (-not $SkipBench)
{
    Write-Host "`n=== NetBench ==="
    Write-Step "run NetBench, about 15 s"
    & $bench *> "$OutDir\netbench.out"
    $benchExit = $LASTEXITCODE
    $benchLog = (Get-Content "$OutDir\netbench.out") -replace "\x1b\[[0-9;]*m", ""
    $benchLog | Where-Object { $_ -match "^(joined|largest|server out|peak|client 1|  pass|  FAIL|  info)" } | ForEach-Object { Write-Host "    $_" }
    Test-Check "NetBench passes its own rules (exit $benchExit)" ($benchExit -eq 0)
    Test-Check "NetBench shows 0 leaked blocks" ([bool]($benchLog -match "Leaked blocks\s*:\s*0\b"))
}

Write-Host "`nLogs in $OutDir"
if ($failures.Count -eq 0) { Write-Host "CHECK PASSED"; exit 0 }
Write-Host "CHECK FAILED: $($failures.Count) item(s)"
exit 1
