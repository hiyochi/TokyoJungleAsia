# Deterministic SHA-256 fingerprint of the inputs that produce engine\tokyojungle.exe.
# Shared by scripts\tj_build_all.ps1 and TokyoJungle.exe (launcher.c) so release commits
# that only touch the launcher UI, docs, tests or release notes do NOT rebuild the engine.
#
# -Kind Lift : inputs to the PPU/SPU Python code generation (so hand-written src/ changes
#              can recompile incrementally without re-running Python lifting).
# -Kind Build: full engine input fingerprint written to engine\version.txt on bundled builds.
#
# Pure read-only. Prints exactly one lowercase 64-hex line via Write-Output.

[CmdletBinding()]
param(
    [string]$Repo = '',
    [string]$EngineDir = '',
    [string]$Region = '',
    [string]$ElfPath = '',
    [ValidateSet('Build', 'Lift')][string]$Kind = 'Build',
    [switch]$Bundled
)
$ErrorActionPreference = 'Stop'
if (-not $Repo) { $Repo = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).ProviderPath }
$Repo = [IO.Path]::GetFullPath($Repo).TrimEnd('\')

$elf = $ElfPath
if (-not $elf -and $EngineDir) { $elf = Join-Path $EngineDir 'input\EBOOT.ELF' }
if (-not $elf -or -not (Test-Path -LiteralPath $elf -PathType Leaf)) {
    $fallbackElf = Join-Path $Repo 'input\EBOOT.ELF'
    if (Test-Path -LiteralPath $fallbackElf -PathType Leaf) { $elf = $fallbackElf }
}
if (-not (Test-Path -LiteralPath $elf -PathType Leaf)) { throw 'EBOOT.ELF not found for engine fingerprint' }
$elfSha = (Get-FileHash -Algorithm SHA256 -LiteralPath $elf).Hash.ToLowerInvariant()

$reg = $Region
if (-not $reg) {
    foreach ($sfo in @((Join-Path $EngineDir 'input\PARAM.SFO'), (Join-Path $Repo 'input\PARAM.SFO'))) {
        if ($sfo -and (Test-Path -LiteralPath $sfo -PathType Leaf)) {
            $txt = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($sfo))
            if ($txt.Contains('NPHA80203') -or $txt.Contains('BCAS20233')) { $reg = 'AS' }
            elseif ($txt.Contains('NPUA80523')) { $reg = 'US' }
            elseif ($txt.Contains('NPEA00275')) { $reg = 'EU' }
            if ($reg) { break }
        }
    }
}
if (-not $reg) { $reg = 'unknown' }
$reg = $reg.ToUpperInvariant()

$map = @{}
function Add-PathFile([string]$relPath) {
    $full = Join-Path $Repo $relPath
    if (Test-Path -LiteralPath $full -PathType Leaf) {
        $key = $relPath.Replace('\', '/').ToLowerInvariant()
        $script:map[$key] = $full
    }
}

function Add-TreeFiles([string]$relDir, [bool]$pyOnly, [bool]$skipSrcGen) {
    $dir = Join-Path $Repo $relDir
    if (-not (Test-Path -LiteralPath $dir -PathType Container)) { return }
    foreach ($f in Get-ChildItem -LiteralPath $dir -Recurse -File -Force) {
        $rel = $f.FullName.Substring($Repo.Length).TrimStart('\')
        $norm = $rel.Replace('\', '/').ToLowerInvariant()
        if ($pyOnly -and -not $norm.EndsWith('.py')) { continue }
        if ($skipSrcGen -and $norm.StartsWith('src/gen/')) { continue }
        $script:map[$norm] = $f.FullName
    }
}

# Lift inputs: code generation scripts + their Python modules + analysis tables + patches
# (fuse_spu_loops checks ps3recomp runtime contracts) + game ELF.
Add-TreeFiles 'scripts' $true $false
Add-TreeFiles 'tools' $true $false
Add-TreeFiles 'analysis' $false $false
Add-TreeFiles 'patches\ps3recomp' $false $false
Add-PathFile 'requirements.txt'

$buildTxt = Get-Content -Raw -LiteralPath (Join-Path $Repo 'scripts\tj_build_all.ps1')
$m = [regex]::Match($buildTxt, "\`$PinnedRecomp\s*=\s*'([0-9a-f]{40})'")
$pinned = if ($m.Success) { $m.Groups[1].Value } else { 'unknown' }

$header = "schema=tj-engine-stamp-v1 kind=$Kind region=$reg elf=$elfSha pinned=$pinned"
if ($Kind -eq 'Build') {
    Add-TreeFiles 'patches\ps3recomp' $false $false
    Add-TreeFiles 'src' $false $true
    Add-TreeFiles 'third_party' $false $false
    Add-PathFile 'CMakeLists.txt'
    Add-PathFile 'scripts\tj_build_all.ps1'
    $header += " bundled=$([int][bool]$Bundled)"
}

$lines = New-Object System.Collections.Generic.List[string]
$lines.Add($header)
foreach ($k in $map.Keys) {
    $fh = (Get-FileHash -Algorithm SHA256 -LiteralPath $map[$k]).Hash.ToLowerInvariant()
    $lines.Add("$k=$fh")
}
$arr = $lines.ToArray()
[Array]::Sort($arr, [StringComparer]::Ordinal)
$bytes = [Text.Encoding]::UTF8.GetBytes(($arr -join "`n"))
$sha = [Security.Cryptography.SHA256]::Create()
try {
    $digest = [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-', '').ToLowerInvariant()
} finally {
    $sha.Dispose()
}
Write-Output $digest
