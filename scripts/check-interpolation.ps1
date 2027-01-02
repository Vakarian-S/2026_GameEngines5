<#
.SYNOPSIS
Checks E6's interpolation with a real server and one real client, on a clean network and on two
fake ones, and prints each pass's [Replicas] numbers.

.DESCRIPTION
Runs three passes. Each one starts a server and one client in scene 4, waits -WarmSeconds for the
clock to settle, reads -Seconds of [Replicas] lines with snapshot interpolation on, presses Ctrl+I in
the client, and reads -Seconds more with it off. Then it closes the client and lets the server stop on
its own after its ticks run out.

  pass      network                     pass rule
  clean     loopback                    0 held and 0 resets with interpolation on;
                                        raw shows frozen or skipped frames
  home      --fake-network 30,5,30,0    held at most -HomeHeldPercent, 0 resets
  bad wifi  --fake-network 60,15,80,2   no rule: prints the numbers, since starving is expected

Every pass also needs the client to print "Snapshot Interpolation: Off" after Ctrl+I, both
processes to exit 0 and show 0 leaked blocks, and no [WARNING]. The first [Replicas] line after
the switch mixes both modes, so the script skips it.

GNS draws its fake network's random numbers on real time, so the home and bad wifi numbers change
from run to run. The script sends Ctrl+I only while the client's window has focus, so leave the PC
alone for about 2 minutes.

.EXAMPLE
.\scripts\check-interpolation.ps1
.\scripts\check-interpolation.ps1 -Passes clean -Seconds 5
#>
param(
    [ValidateSet("Debug", "Release")] [string]$Config = "Debug",
    [string]$OutDir = "$env:TEMP\vkn-check-interpolation",
    [ValidateSet("clean", "home", "badwifi")] [string[]]$Passes = @("clean", "home", "badwifi"),
    [int]$WarmSeconds = 4,
    [int]$Seconds = 10,
    [double]$HomeHeldPercent = 1.0
)
$ErrorActionPreference = "Stop"
$exe = Join-Path (Split-Path $PSScriptRoot) "bin\x64\$Config\VKN.exe"
if (-not (Test-Path $exe)) { throw "No exe at $exe. Build first: cmake --build --preset x64-$Config" }
New-Item -ItemType Directory -Force $OutDir | Out-Null
$env:VKN_NO_DIALOGS = "1"
$clock = [System.Diagnostics.Stopwatch]::StartNew()
$failures = [System.Collections.Generic.List[string]]::new()

# Only what this script needs from run-game.ps1: focus a window and send scancodes
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class InterpolationCheckWindows {
    [StructLayout(LayoutKind.Sequential)] struct KEYBDINPUT { public ushort wVk; public ushort wScan; public uint dwFlags; public uint time; public IntPtr extra; }
    [StructLayout(LayoutKind.Explicit, Size = 40)] struct INPUT { [FieldOffset(0)] public uint type; [FieldOffset(8)] public KEYBDINPUT ki; }
    [DllImport("user32.dll")] static extern uint SendInput(uint n, INPUT[] inputs, int size);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    /* Scancodes, because SDL reads keys by scancode */
    public static void Key(ushort scan, bool down) {
        INPUT i = new INPUT { type = 1, ki = new KEYBDINPUT { wScan = scan, dwFlags = 0x0008u | (down ? 0u : 0x0002u) } };
        SendInput(1, new[] { i }, Marshal.SizeOf(typeof(INPUT)));
    }
}
"@
$ScanCodeCtrl = [uint16]0x1D
$ScanCodeI = [uint16]0x17

$networks = @{
    clean   = @()
    home    = @("--fake-network", "30,5,30,0")
    badwifi = @("--fake-network", "60,15,80,2")
}

function Write-Step([string]$Text)
{
    Write-Host ("{0,6:N1}s  {1}" -f $clock.Elapsed.TotalSeconds, $Text)
}

function Start-Role([string]$Name, [string[]]$ArgList)
{
    Write-Step "start $Name ($($ArgList -join ' '))"
    $process = Start-Process $exe -ArgumentList $ArgList -PassThru -WorkingDirectory (Split-Path $exe) `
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

function Focus-Window($Process)
{
    # Returns true when the window holds focus afterwards
    $Process.Refresh()
    $window = $Process.MainWindowHandle
    if ($window -eq [IntPtr]::Zero) { return $false }
    [void][InterpolationCheckWindows]::SetForegroundWindow($window)
    Start-Sleep -Milliseconds 300
    return [InterpolationCheckWindows]::GetForegroundWindow() -eq $window
}

function Read-ReplicaLines($Log)
{
    # One object per [Replicas] line, in the order the client printed them
    $pattern = "\[Replicas\] Snapshot Interpolation: (on|off) \| Interpolation delay ([\d.]+) \| rate ([\d.]+)\.\.([\d.]+) \| " +
        "interpolated (\d+) extrapolated (\d+) held (\d+) \| resets (\d+) \| raw frozen (\d+) skipped (\d+)"
    foreach ($match in @($Log | Select-String $pattern))
    {
        $g = $match.Matches[0].Groups
        [pscustomobject]@{
            InterpolationOn = $g[1].Value -eq "on"; Delay = [double]$g[2].Value
            RateMin = [double]$g[3].Value; RateMax = [double]$g[4].Value
            Interpolated = [int]$g[5].Value; Extrapolated = [int]$g[6].Value; Held = [int]$g[7].Value
            Resets = [int]$g[8].Value; Frozen = [int]$g[9].Value; Skipped = [int]$g[10].Value
        }
    }
}

function Get-Sums($Lines)
{
    # Adds up a mode's lines. Held % is of every replica frame snapshot interpolation drew
    $lines = @($Lines)
    $sum = { param($Field) [int](($lines | Measure-Object -Property $Field -Sum).Sum) }
    $interpolated = & $sum "Interpolated"; $extrapolated = & $sum "Extrapolated"; $held = & $sum "Held"
    $drawn = $interpolated + $extrapolated + $held
    [pscustomobject]@{
        Lines = $lines.Count
        Delay = if ($lines.Count) { ($lines | Measure-Object -Property Delay -Average).Average } else { 0 }
        RateMin = if ($lines.Count) { ($lines | Measure-Object -Property RateMin -Minimum).Minimum } else { 0 }
        RateMax = if ($lines.Count) { ($lines | Measure-Object -Property RateMax -Maximum).Maximum } else { 0 }
        Interpolated = $interpolated; Extrapolated = $extrapolated; Held = $held
        HeldPercent = if ($drawn) { 100.0 * $held / $drawn } else { 0 }
        Resets = & $sum "Resets"; Frozen = & $sum "Frozen"; Skipped = & $sum "Skipped"
    }
}

function Write-Sums([string]$Mode, $Sums)
{
    Write-Host ("    interpolation {0,-3}  {1,2} lines | delay {2:N1} | rate {3:N2}..{4:N2} | interpolated {5} extrapolated {6} held {7} ({8:N2}%) | resets {9} | raw frozen {10} skipped {11}" -f
        $Mode, $Sums.Lines, $Sums.Delay, $Sums.RateMin, $Sums.RateMax, $Sums.Interpolated, $Sums.Extrapolated, $Sums.Held,
        $Sums.HeldPercent, $Sums.Resets, $Sums.Frozen, $Sums.Skipped)
}

# Server ticks: the client's start, the warm-up, both modes, and time to close
$ticks = 60 * (2 + $WarmSeconds + 2 * $Seconds + 8)

foreach ($pass in $Passes)
{
    Write-Host "`n=== pass: $pass ==="
    $serverName = "$pass-server"
    $clientName = "$pass-client"
    $server = Start-Role $serverName @("--server", "--scene", "4", "--ticks", "$ticks")
    Start-Sleep -Seconds 2
    $client = Start-Role $clientName (@("--connect", "127.0.0.1", "--scene", "4") + $networks[$pass])

    Write-Step "warm up for $WarmSeconds s, then $Seconds s with snapshot interpolation on"
    Start-Sleep -Seconds ($WarmSeconds + $Seconds)
    $switched = Focus-Window $client
    if ($switched)
    {
        Write-Step "press Ctrl+I in the client"
        [InterpolationCheckWindows]::Key($ScanCodeCtrl, $true)
        [InterpolationCheckWindows]::Key($ScanCodeI, $true)
        Start-Sleep -Milliseconds 80
        [InterpolationCheckWindows]::Key($ScanCodeI, $false)
        [InterpolationCheckWindows]::Key($ScanCodeCtrl, $false)
    }
    else { Write-Step "the client did not get focus, so no keys were sent" }
    Write-Step "$Seconds s with snapshot interpolation off"
    Start-Sleep -Seconds $Seconds

    Write-Step "close the client"
    $client.CloseMainWindow() | Out-Null
    if (-not $client.WaitForExit(15000)) { $client.Kill(); $failures.Add("$pass client did not close within 15 s") }
    Write-Step "waiting for the server's $ticks ticks to run out"
    if (-not $server.WaitForExit(($ticks / 60 + 30) * 1000)) { $server.Kill(); $failures.Add("$pass server did not stop on its own") }

    $clientLog = Read-Log $clientName
    $lines = @(Read-ReplicaLines $clientLog)
    # Skip the warm-up seconds, and the first line after the switch, which mixes both modes
    $onLines = @($lines | Where-Object InterpolationOn | Select-Object -Skip $WarmSeconds)
    $offLines = @($lines | Where-Object { -not $_.InterpolationOn } | Select-Object -Skip 1)
    $on = Get-Sums $onLines
    $off = Get-Sums $offLines

    Write-Host "  numbers"
    Write-Sums "on" $on
    Write-Sums "off" $off

    Write-Host "  checks"
    Test-Check "$pass`: Ctrl+I reached the client" ($switched -and [bool]($clientLog -match "Snapshot Interpolation: Off"))
    Test-Check "$pass`: at least $($Seconds - 2) lines with interpolation on (got $($on.Lines))" ($on.Lines -ge $Seconds - 2)
    Test-Check "$pass`: at least $($Seconds - 2) lines with interpolation off (got $($off.Lines))" ($off.Lines -ge $Seconds - 2)
    switch ($pass)
    {
        "clean"
        {
            Test-Check "clean: 0 held with interpolation on (got $($on.Held))" ($on.Held -eq 0)
            Test-Check "clean: 0 resets with interpolation on (got $($on.Resets))" ($on.Resets -eq 0)
            Test-Check "clean: raw shows frozen or skipped frames (got $($off.Frozen + $off.Skipped))" (($off.Frozen + $off.Skipped) -gt 0)
        }
        "home"
        {
            Test-Check ("home: held at most {0}% with interpolation on (got {1:N2}%)" -f $HomeHeldPercent, $on.HeldPercent) ($on.HeldPercent -le $HomeHeldPercent)
            Test-Check "home: 0 resets with interpolation on (got $($on.Resets))" ($on.Resets -eq 0)
        }
        "badwifi" { Write-Host "  (bad wifi has no rule: starving is expected)" }
    }
    Test-Check "$pass`: the server and the client exit 0" ($server.ExitCode -eq 0 -and $client.ExitCode -eq 0)
    foreach ($name in $serverName, $clientName)
    {
        $log = Read-Log $name
        Test-Check "$name shows 0 leaked blocks" ([bool]($log -match "Leaked blocks\s*:\s*0\b"))
        Test-Check "$name prints no [WARNING]" (-not ($log -match "\[WARNING\]"))
    }
}

Write-Host "`nLogs in $OutDir"
if ($failures.Count -eq 0) { Write-Host "CHECK PASSED"; exit 0 }
Write-Host "CHECK FAILED: $($failures.Count) item(s)"
exit 1
