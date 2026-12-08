<#
Checks the tags in doc comments, as WORKFLOW.md's "Doc sections" rules say. A tag is one
comma-separated word after @remarks, or the title after @par.

  .\scripts\check-doc-tags.ps1
  .\scripts\check-doc-tags.ps1 -Root C:\some\copy     checks another tree with the same layout

Prints a warning as file:line for:
  - a tag used only once, which is either new or a typo, with the existing tags it looks like;
  - an @c tag that names no class, struct, enum or namespace in the code.
Then prints every tag with its count. Always exits 0: these are warnings, never failures.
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

$typeNames = New-Object 'System.Collections.Generic.HashSet[string]'
$uses = New-Object System.Collections.Generic.List[object]

foreach ($file in $files) {
    $relative = $file.FullName.Substring($root.Length + 1) -replace '\\', '/'
    $lineNumber = 0
    foreach ($line in [System.IO.File]::ReadLines($file.FullName)) {
        $lineNumber++

        if ($line -match '^\s*(?:template\s*<.*>\s*)?(?:class|struct|namespace|enum(?:\s+class)?)\s+([A-Za-z_]\w*)') {
            [void]$typeNames.Add($Matches[1])
        }

        <# Matches both "* @remarks X" inside a block and a one-line "/** @remarks X */". #>
        if ($line -match '^\s*(?:/\*\*|\*)?\s*@remarks?\b(.*?)\s*(?:\*/)?\s*$') {
            foreach ($part in ($Matches[1] -split ',')) {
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
$groups = $uses | Group-Object Kind, Tag -CaseSensitive

foreach ($group in $groups) {
    $first = $group.Group[0]

    if ($group.Count -eq 1) {
        $warnings++
        Write-Host "$($first.Where)  new $($first.Kind) tag '$($first.Tag)', used only here"
        foreach ($other in $groups) {
            $otherFirst = $other.Group[0]
            if ($other -eq $group -or $otherFirst.Kind -ne $first.Kind) { continue }
            $reason = Get-LookAlikeReason $first.Tag $otherFirst.Tag
            if ($reason) { Write-Host "    did you mean '$($otherFirst.Tag)'? ($reason, used $($other.Count)x)" }
        }
    }

    foreach ($use in $group.Group) {
        if (-not $use.IsCode) { continue }
        $lastName = ($use.Tag -split '::')[-1]
        if (-not $typeNames.Contains($lastName)) {
            $warnings++
            Write-Host "$($use.Where)  @c tag '$($use.Tag)' names no class, struct, enum or namespace"
        }
    }
}

Write-Host ""
Write-Host "Tags in use:"
foreach ($group in ($groups | Sort-Object { $_.Group[0].Kind }, { $_.Group[0].Tag })) {
    $first = $group.Group[0]
    $shown = if ($first.IsCode) { "@c $($first.Tag)" } else { $first.Tag }
    Write-Host ("  {0,-9} {1,-30} {2}x" -f $first.Kind, $shown, $group.Count)
}

Write-Host "check-doc-tags: $($uses.Count) tag use(s), $warnings warning(s)"
exit 0
