<#
.SYNOPSIS
Checks that each client's keys move only its own player on the server, with a real server and two
real clients.

.DESCRIPTION
Starts the server, idle client B at 2 s, client A at 6 s, then focuses A's window and holds D for
1.5 s. It closes A, then B, and lets the server stop on its own after -Ticks. It passes when:
  - A and B join as different players, each named by its server entity, index:version, read from
    the server's "joined as player" lines in start order. B starts 4 s before A, so B's join comes first
  - the server logs A's player moving right, "moves (1, 0)", then stopping, "moves (0, 0)"
  - the server logs no move for B's player
  - the server drops no message, so every input reached its inbox, and no client drops a message
  - every process exits 0, shows 0 leaked blocks, and prints no [WARNING]
It sends keys only while A's window has focus. If another window holds focus, it sends nothing,
and the move checks fail. Build first. The script runs whatever exe is there. It opens two game
windows and takes focus, so leave the PC alone for about 30 s.

.EXAMPLE
.\scripts\check-input.ps1
#>
param(
    [ValidateSet("Debug", "Release")] [string]$Config = "Debug",
    [string]$OutDir = "$env:TEMP\ge5-check-input",
    [int]$Ticks = 1500,
    [int]$HoldMs = 1500
)
$ErrorActionPreference = "Stop"
$exe = Join-Path (Split-Path $PSScriptRoot) "bin\x64\$Config\GameEngines5.exe"
if (-not (Test-Path $exe)) { throw "No exe at $exe. Build first: cmake --build --preset x64-$Config" }
New-Item -ItemType Directory -Force $OutDir | Out-Null
$env:GE5_NO_DIALOGS = "1"
$clock = [System.Diagnostics.Stopwatch]::StartNew()
$failures = [System.Collections.Generic.List[string]]::new()

# Only what this script needs from run-game.ps1's key sender: focus a window and send one scancode
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class InputCheckKeys {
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
$ScanCodeD = [uint16]0x20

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

function Stop-Role([string]$Name, $Process)
{
    Write-Step "close $Name"
    $Process.CloseMainWindow() | Out-Null
    if (-not $Process.WaitForExit(15000)) { $Process.Kill(); $failures.Add("$Name did not close within 15 s") }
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

function Get-JoinedPlayer($ServerLog, [int]$Nth)
{
    # The index:version of the server's Nth join, counting from 0, or empty when it has fewer joins
    $lines = @($ServerLog | Select-String "joined as player (\d+:\d+)")
    if ($lines.Count -gt $Nth) { return $lines[$Nth].Matches[0].Groups[1].Value }
    return ""
}

function Hold-KeyInWindow($Process, [uint16]$ScanCode, [int]$Milliseconds)
{
    # Returns true when the keys went to the window. Sends nothing when another window keeps focus
    $Process.Refresh()
    $window = $Process.MainWindowHandle
    if ($window -eq [IntPtr]::Zero) { Write-Step "client A has no window"; return $false }
    [void][InputCheckKeys]::SetForegroundWindow($window)
    Start-Sleep -Milliseconds 300
    if ([InputCheckKeys]::GetForegroundWindow() -ne $window) { Write-Step "client A did not get focus, so no keys were sent"; return $false }
    Write-Step "hold D in client A for $Milliseconds ms"
    [InputCheckKeys]::Key($ScanCode, $true)
    Start-Sleep -Milliseconds $Milliseconds
    [InputCheckKeys]::Key($ScanCode, $false)
    return $true
}

$server = Start-Role "server" @("--server", "--scene", "4", "--ticks", "$Ticks")
Start-Sleep -Seconds 2
$b = Start-Role "clientB" @("--connect", "127.0.0.1", "--scene", "4")
Start-Sleep -Seconds 4
$a = Start-Role "clientA" @("--connect", "127.0.0.1", "--scene", "4")
Start-Sleep -Seconds 6
$keysSent = Hold-KeyInWindow $a $ScanCodeD $HoldMs
Start-Sleep -Seconds 2
Stop-Role "clientA" $a
Start-Sleep -Seconds 1
Stop-Role "clientB" $b
Write-Step "waiting for the server's $Ticks ticks to run out"
if (-not $server.WaitForExit(($Ticks / 60 + 30) * 1000)) { $server.Kill(); $failures.Add("server did not stop on its own") }

Write-Host "`nChecks"
$serverLog = Read-Log "server"
$nameB = Get-JoinedPlayer $serverLog 0
$nameA = Get-JoinedPlayer $serverLog 1
Test-Check "A and B join as different players (got '$nameA' and '$nameB')" ($nameA -and $nameB -and $nameA -ne $nameB)
Test-Check "the keys went to client A's window" $keysSent
Test-Check "the server logs A's player moving right" ([bool]$nameA -and [bool]($serverLog -match "player $nameA moves \(1, 0\)"))
Test-Check "the server logs A's player stopping after D is released" ([bool]$nameA -and [bool]($serverLog -match "player $nameA moves \(0, 0\)"))
Test-Check "the server logs no move for B's player" ([bool]$nameB -and -not ($serverLog -match "player $nameB moves"))
$drops = @($serverLog | Select-String "dropped a message").Count
Test-Check "the server drops no message (got $drops)" ($drops -eq 0)
$clientDrops = @("clientA", "clientB" | ForEach-Object { Read-Log $_ } | Select-String "dropped a message").Count
Test-Check "no client drops a message (got $clientDrops)" ($clientDrops -eq 0)
Test-Check "the server, A and B exit 0" ($server.ExitCode -eq 0 -and $a.ExitCode -eq 0 -and $b.ExitCode -eq 0)
foreach ($name in "server", "clientA", "clientB")
{
    $log = Read-Log $name
    Test-Check "$name shows 0 leaked blocks" ([bool]($log -match "Leaked blocks\s*:\s*0\b"))
    Test-Check "$name prints no [WARNING]" (-not ($log -match "\[WARNING\]"))
}

Write-Host "`nLogs in $OutDir"
if ($failures.Count -eq 0) { Write-Host "CHECK PASSED"; exit 0 }
Write-Host "CHECK FAILED: $($failures.Count) item(s)"
exit 1
