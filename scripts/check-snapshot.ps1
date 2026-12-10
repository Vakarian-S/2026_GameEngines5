<#
.SYNOPSIS
Checks that both clients draw the server's fight, with a real server and two real clients, and
takes a screenshot of each client window.

.DESCRIPTION
Starts the server, idle client B at 2 s, client A at 6 s, then screenshots A, holds D in A for
-HoldMs, and screenshots A. Then it holds Up in A for -FireMs, so A's player fires, screenshots A
while Up is still held, and screenshots B. A goes first because Windows lets a script move focus once and
then keeps it on the window it picked. It closes A, then B, and lets the server stop on its own
after -Ticks. It passes when:
  - the server logs A's player moving right, so the keys reached the server
  - the server never prints "spans several packets", so 2 players and their projectiles fit in one
  - every [Replicas] line of A and B reads "held 0" and "resets 0", so projectile churn never starved
    the blend
  - each side's [BossFight] peak line is under its cap, 256
  - no client drops a message
  - every process exits 0, shows 0 leaked blocks, and prints no [WARNING]
The script cannot see what a window draws. Open the screenshots: each client should show one boss on
its figure-eight and two Marios, and A's Mario stands further right in "clientA-after" than in
"clientA-before", and in the same place in "clientB-after". "clientA-firing" and "clientB-after" show
projectiles in flight, leaving A's Mario upward.
It sends keys only while A's window has focus, so leave the PC alone for about 30 s.

.EXAMPLE
.\scripts\check-snapshot.ps1
#>
param(
    [ValidateSet("Debug", "Release")] [string]$Config = "Debug",
    [string]$OutDir = "$env:TEMP\ge5-check-snapshot",
    [int]$Ticks = 1500,
    [int]$HoldMs = 1500,
    [int]$FireMs = 1700
)
$ErrorActionPreference = "Stop"
$exe = Join-Path (Split-Path $PSScriptRoot) "bin\x64\$Config\GameEngines5.exe"
if (-not (Test-Path $exe)) { throw "No exe at $exe. Build first: cmake --build --preset x64-$Config" }
New-Item -ItemType Directory -Force $OutDir | Out-Null
$env:GE5_NO_DIALOGS = "1"
$clock = [System.Diagnostics.Stopwatch]::StartNew()
$failures = [System.Collections.Generic.List[string]]::new()

Add-Type -AssemblyName System.Drawing
# Only what this script needs from run-game.ps1: focus a window, send one scancode, read a window's rectangle
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class SnapshotCheckWindows {
    [StructLayout(LayoutKind.Sequential)] struct KEYBDINPUT { public ushort wVk; public ushort wScan; public uint dwFlags; public uint time; public IntPtr extra; }
    [StructLayout(LayoutKind.Explicit, Size = 40)] struct INPUT { [FieldOffset(0)] public uint type; [FieldOffset(8)] public KEYBDINPUT ki; }
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] static extern uint SendInput(uint n, INPUT[] inputs, int size);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    /* Scancodes, because SDL reads keys by scancode. A code above 0xFF is an extended key, such as an arrow, which sends 0xE0 first */
    public static void Key(ushort scan, bool down) {
        uint extended = scan > 0xFF ? 0x0001u : 0u;
        INPUT i = new INPUT { type = 1, ki = new KEYBDINPUT { wScan = (ushort)(scan & 0xFF), dwFlags = 0x0008u | extended | (down ? 0u : 0x0002u) } };
        SendInput(1, new[] { i }, Marshal.SizeOf(typeof(INPUT)));
    }
}
"@
[void][SnapshotCheckWindows]::SetProcessDPIAware()
$ScanCodeD = [uint16]0x20
$ScanCodeUp = [uint16]0xE048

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

function Focus-Window($Process)
{
    # Returns true when the window holds focus afterwards
    $Process.Refresh()
    $window = $Process.MainWindowHandle
    if ($window -eq [IntPtr]::Zero) { return $false }
    [void][SnapshotCheckWindows]::SetForegroundWindow($window)
    Start-Sleep -Milliseconds 300
    return [SnapshotCheckWindows]::GetForegroundWindow() -eq $window
}

function Save-Shot([string]$Name, $Process)
{
    # Brings the window to the front, so the copy from the screen holds the game and nothing on top of it
    if ($Process.HasExited -or -not (Focus-Window $Process)) { Write-Step "shot $Name skipped: no window or no focus"; return $false }
    Start-Sleep -Milliseconds 300
    $rect = New-Object SnapshotCheckWindows+RECT
    [void][SnapshotCheckWindows]::GetWindowRect($Process.MainWindowHandle, [ref]$rect)
    $bitmap = New-Object System.Drawing.Bitmap ($rect.Right - $rect.Left), ($rect.Bottom - $rect.Top)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.CopyFromScreen($rect.Left, $rect.Top, 0, 0, $bitmap.Size)
    $file = Join-Path $OutDir "$Name.png"
    $bitmap.Save($file)
    $graphics.Dispose()
    $bitmap.Dispose()
    Write-Step "shot $file"
    return $true
}

$server = Start-Role "server" @("--server", "--scene", "4", "--ticks", "$Ticks")
Start-Sleep -Seconds 2
$b = Start-Role "clientB" @("--connect", "127.0.0.1", "--scene", "4")
Start-Sleep -Seconds 4
$a = Start-Role "clientA" @("--connect", "127.0.0.1", "--scene", "4")
Start-Sleep -Seconds 5

# A first, while it is still the newest window: Windows lets a script move focus once, then holds it there
$shots = @((Save-Shot "clientA-before" $a))
$keysSent = Focus-Window $a
if ($keysSent)
{
    Write-Step "hold D in client A for $HoldMs ms"
    [SnapshotCheckWindows]::Key($ScanCodeD, $true)
    Start-Sleep -Milliseconds $HoldMs
    [SnapshotCheckWindows]::Key($ScanCodeD, $false)
}
else { Write-Step "client A did not get focus, so no keys were sent" }
Start-Sleep -Milliseconds 500
$shots += (Save-Shot "clientA-after" $a)
if ($keysSent)
{
    # The shot comes while Up is held, and B's right after, so projectiles are still in flight in both
    Write-Step "hold Up in client A for $FireMs ms"
    [SnapshotCheckWindows]::Key($ScanCodeUp, $true)
    Start-Sleep -Milliseconds $FireMs
    $shots += (Save-Shot "clientA-firing" $a)
    [SnapshotCheckWindows]::Key($ScanCodeUp, $false)
}
else { $shots += $false }
$shots += (Save-Shot "clientB-after" $b)

Stop-Role "clientA" $a
Start-Sleep -Seconds 1
Stop-Role "clientB" $b
Write-Step "waiting for the server's $Ticks ticks to run out"
if (-not $server.WaitForExit(($Ticks / 60 + 30) * 1000)) { $server.Kill(); $failures.Add("server did not stop on its own") }

Write-Host "`nChecks"
$serverLog = Read-Log "server"
$nameA = Get-JoinedPlayer $serverLog 1
Test-Check "the keys went to client A's window" $keysSent
Test-Check "the server logs A's player moving right" ([bool]$nameA -and [bool]($serverLog -match "player $nameA moves \(1, 0\)"))
Test-Check "the server never prints a split warning" (-not ($serverLog -match "spans several packets"))
$clientDrops = @("clientA", "clientB" | ForEach-Object { Read-Log $_ } | Select-String "dropped a message").Count
Test-Check "no client drops a message (got $clientDrops)" ($clientDrops -eq 0)
Test-Check "all four screenshots were taken" (@($shots | Where-Object { $_ }).Count -eq 4)
Test-Check "the server, A and B exit 0" ($server.ExitCode -eq 0 -and $a.ExitCode -eq 0 -and $b.ExitCode -eq 0)
foreach ($name in "clientA", "clientB")
{
    $replicas = @(Read-Log $name | Select-String "\[Replicas\]")
    $starved = @($replicas | Where-Object { $_.Line -notmatch "held 0 \|" -or $_.Line -notmatch "resets 0 \|" })
    Test-Check "$name's $($replicas.Count) [Replicas] lines all read held 0 and resets 0" ($replicas.Count -gt 0 -and $starved.Count -eq 0)
}
foreach ($name in "server", "clientA", "clientB")
{
    $log = Read-Log $name
    # The first number is the peak slot count, the second the cap
    $peak = @($log | Select-String "\[BossFight\]\D*(\d+)\D+(\d+)")
    $peakText = if ($peak.Count -gt 0) { "$($peak[-1].Matches[0].Groups[1].Value) of $($peak[-1].Matches[0].Groups[2].Value)" } else { "missing" }
    Test-Check "$name's peak entity slots are under 256 (got $peakText)" ($peak.Count -gt 0 -and [int]$peak[-1].Matches[0].Groups[1].Value -lt 256)
    Test-Check "$name shows 0 leaked blocks" ([bool]($log -match "Leaked blocks\s*:\s*0\b"))
    Test-Check "$name prints no [WARNING]" (-not ($log -match "\[WARNING\]"))
}

Write-Host "`nScreenshots and logs in $OutDir"
if ($failures.Count -eq 0) { Write-Host "CHECK PASSED"; exit 0 }
Write-Host "CHECK FAILED: $($failures.Count) item(s)"
exit 1
