<#
Checks the tags in doc comments, as WORKFLOW.md's "Doc sections" rules say. An @remarks tag is
"@c DOCS::Name", and the tag dictionary include/core/IDEDocs.h declares each Name as an empty
struct with its description. A tag ends at the next @c. An @par tag is the title after @par.

  .\scripts\check-doc-tags.ps1
  .\scripts\check-doc-tags.ps1 -Root C:\some\copy     checks another tree with the same layout

Prints a warning as file:line for:
  - an @remarks tag that is not in the dictionary, with the entries it looks like;
  - a dictionary entry that no comment uses;
  - an @par tag used only once, which is either new or a typo, with the existing tags it looks like.
Then prints the dictionary with each tag's count and description, and the @par tags with theirs.
Always exits 0: these are warnings, never failures.
#>
param([string]$Root = "")

$ErrorActionPreference = "Stop"
$root = if ($Root) { (Resolve-Path $Root).Path.TrimEnd('\') } else { Split-Path -Parent $PSScriptRoot }

<# The number of letter changes that turns one word into the other. #>
function Measure-EditDistance([string]$a, [string]$b) {
    $previous = 0..$b.Length
    for ($i = 1; $i -le $a.Length; $i++) {
        $current = @($i) + (1..$b.Length | ForEach-Object { 0 })
        for ($j = 1; $j -le $b.Length; $j++) {
            $cost = if ($a[$i - 1] -eq $b[$j - 1]) { 0 } else { 1 }
            $current[$j] = [Math]::Min([Math]::Min($previous[$j] + 1, $current[$j - 1] + 1), $previous[$j - 1] + $cost)
        }
        $previous = $current
    }
    return $previous[$b.Length]
}

<# Why $a looks like $b, or $null when it does not. Case is ignored throughout. #>
function Get-LookAlikeReason([string]$a, [string]$b) {
    $x = $a.ToLowerInvariant()
    $y = $b.ToLowerInvariant()
    if ($x -eq $y) { return "same word, other case" }
    if ($x.TrimEnd('s') -eq $y.TrimEnd('s')) { return "same word, plural" }
    if ($y -match "\b$([regex]::Escape($x))\b" -or $x -match "\b$([regex]::Escape($y))\b") { return "one holds the other" }
    $limit = if ([Math]::Min($x.Length, $y.Length) -ge 5) { 2 } else { 1 }
    if ((Measure-EditDistance $x $y) -le $limit) { return "close spelling" }
    return $null
}

$files = foreach ($top in "include", "src") {
    $topPath = Join-Path $root $top
    if (Test-Path $topPath) { Get-ChildItem $topPath -Recurse -File -Include *.h, *.hpp, *.cpp }
}

$dictionaryRelative = "include/core/IDEDocs.h"
$dictionaryPath = Join-Path $root $dictionaryRelative

<# The dictionary: each empty struct in IDEDocs.h, with the text of the doc comment above it minus its @par title. #>
$dictionary = [ordered]@{}
if (Test-Path $dictionaryPath) {
    $inComment = $false
    $text = New-Object System.Collections.Generic.List[string]
    foreach ($line in [System.IO.File]::ReadLines($dictionaryPath)) {
        if ($line -match '/\*\*') { $inComment = $true; $text.Clear() }
        if ($inComment) {
            $clean = ($line -replace '^\s*/\*\*', '' -replace '\*/.*$', '' -replace '^\s*\*', '').Trim()
            if ($clean -and $clean -notmatch '^@par\b') { $text.Add($clean) }
            if ($line -match '\*/') { $inComment = $false }
            continue
        }
        if ($line -match '^\s*struct\s+([A-Za-z_]\w*)') {
            $dictionary[$Matches[1]] = ($text -join ' ')
            $text.Clear()
        }
    }
}

$uses = New-Object System.Collections.Generic.List[object]

foreach ($file in $files) {
    $relative = $file.FullName.Substring($root.Length + 1) -replace '\\', '/'
    <# The dictionary's own @par lines are titles of its entries, not uses. #>
    if ($relative -eq $dictionaryRelative) { continue }
    $lineNumber = 0
    foreach ($line in [System.IO.File]::ReadLines($file.FullName)) {
        $lineNumber++

        <# Matches both "* @remarks X" inside a block and a one-line "/** @remarks X */". #>
        if ($line -match '^\s*(?:/\*\*|\*)?\s*@remarks?\b(.*?)\s*(?:\*/)?\s*$') {
            <# The next "@c" ends a tag: "@c Resources @c NET" is two tags. #>
            foreach ($part in ($Matches[1] -split '(?=@c\s)')) {
                $text = $part.Trim()
                if (-not $text) { continue }
                $isCode = $text -match '^@c\s+(.+)$'
                if ($isCode) { $text = $Matches[1].Trim() }
                $uses.Add([pscustomobject]@{ Kind = "@remarks"; Tag = $text; IsCode = $isCode; Where = "${relative}:$lineNumber" })
            }
        }
        elseif ($line -match '^\s*(?:/\*\*|\*)?\s*@par\b\s*(.*?)\s*(?:\*/)?\s*$') {
            $text = $Matches[1].Trim()
            if ($text) {
                $uses.Add([pscustomobject]@{ Kind = "@par"; Tag = $text; IsCode = $false; Where = "${relative}:$lineNumber" })
            }
        }
    }
}

$warnings = 0
if ($dictionary.Count -eq 0) {
    $warnings++
    Write-Host "$dictionaryRelative  holds no tags, so every @remarks tag is unknown"
}

<# @remarks: every tag must be "@c DOCS::Name" with Name in the dictionary. #>
$remarks = @($uses | Where-Object Kind -eq "@remarks")
$tagCounts = @{}
foreach ($use in $remarks) {
    $name = if ($use.IsCode -and $use.Tag -match '^DOCS::([A-Za-z_]\w*)$') { $Matches[1] } else { $null }
    if ($name -and $dictionary.Contains($name)) {
        $tagCounts[$name] = 1 + [int]$tagCounts[$name]
        continue
    }
    $warnings++
    $shown = if ($use.IsCode) { "@c $($use.Tag)" } else { $use.Tag }
    Write-Host "$($use.Where)  @remarks tag '$shown' is not in the tag dictionary ($dictionaryRelative)"
    $bare = ($use.Tag -split '::')[-1]
    foreach ($entry in $dictionary.Keys) {
        $reason = Get-LookAlikeReason $bare $entry
        if ($reason) { Write-Host "    did you mean '@c DOCS::$entry'? ($reason)" }
    }
}
foreach ($entry in $dictionary.Keys) {
    if (-not $tagCounts.ContainsKey($entry)) {
        $warnings++
        Write-Host "$dictionaryRelative  tag DOCS::$entry is in the dictionary, but no comment uses it"
    }
}

<# @par: a title used only once is either new or a typo. #>
$parGroups = @($uses | Where-Object Kind -eq "@par" | Group-Object Tag -CaseSensitive)
foreach ($group in $parGroups) {
    if ($group.Count -ne 1) { continue }
    $first = $group.Group[0]
    $warnings++
    Write-Host "$($first.Where)  new @par tag '$($first.Tag)', used only here"
    foreach ($other in $parGroups) {
        if ($other -eq $group) { continue }
        $reason = Get-LookAlikeReason $first.Tag $other.Name
        if ($reason) { Write-Host "    did you mean '$($other.Name)'? ($reason, used $($other.Count)x)" }
    }
}

Write-Host ""
Write-Host "Tag dictionary ($dictionaryRelative):"
foreach ($entry in $dictionary.Keys) {
    Write-Host ("  @c DOCS::{0,-24} {1,3}x  {2}" -f $entry, [int]$tagCounts[$entry], $dictionary[$entry])
}
Write-Host ""
Write-Host "@par tags:"
foreach ($group in ($parGroups | Sort-Object Name)) {
    Write-Host ("  {0,-34} {1,3}x" -f $group.Name, $group.Count)
}

Write-Host "check-doc-tags: $($uses.Count) tag use(s), $warnings warning(s)"
exit 0
