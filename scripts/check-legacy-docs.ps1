<#
Checks that no commit changes a finished dev-note, as WORKFLOW.md's "Archive" rules say. A dev-note
is written once, when its feature is done. Only the index, docs/dev-notes/README.md, changes later.

  .\scripts\check-legacy-docs.ps1
  .\scripts\check-legacy-docs.ps1 -Root C:\some\copy     checks another git repository

Reads the staged files, so it sees what the commit would hold, not what is on disk. Prints a line for:
  - a dev-note in the last commit that is now changed, deleted, renamed or moved;
  - a new dev-note with no "> **Legacy doc.**" line right under its title.
Exits 1 if there is any, and 0 when the dev-notes follow the rules.
#>
param([string]$Root = "")

$ErrorActionPreference = "Stop"
$root = if ($Root) { (Resolve-Path $Root).Path.TrimEnd('\') } else { Split-Path -Parent $PSScriptRoot }

$notesFolder = "docs/dev-notes"
$index = "$notesFolder/README.md"

<# --no-renames lists a rename as a delete and an add, so the delete catches it. quotepath off keeps names readable. #>
$staged = @(git -C $root -c core.quotepath=off diff --cached --no-renames --name-status -- $notesFolder)
if ($LASTEXITCODE -ne 0) {
    Write-Host "check-legacy-docs: git could not list the staged files"
    exit 1
}

$problems = New-Object System.Collections.Generic.List[string]
$checked = 0
foreach ($line in $staged) {
    $status, $path = $line -split "`t", 2
    if ($path -eq $index) { continue }
    $checked++

    if ($status -eq "D") {
        $problems.Add("$path  is a finished dev-note, so it cannot be deleted, renamed or moved")
    }
    elseif ($status -ne "A") {
        $problems.Add("$path  is a finished dev-note, so it cannot change. Write the change in docs/living instead")
    }
    elseif ($path -like "*.md") {
        <# The title, an empty line, then the legacy line #>
        $top = @(git -C $root show ":$path") | Select-Object -First 3
        if (-not ($top -match '^> \*\*Legacy doc\.\*\*')) {
            $problems.Add("${path}  is a new dev-note with no '> **Legacy doc.**' line under its title")
        }
    }
}

if ($problems.Count -eq 0) {
    Write-Host "check-legacy-docs: $checked staged dev-note(s), every one follows the rules"
    exit 0
}

foreach ($problem in $problems) { Write-Host $problem }
Write-Host "check-legacy-docs: $($problems.Count) dev-note(s) break the rules"
exit 1
