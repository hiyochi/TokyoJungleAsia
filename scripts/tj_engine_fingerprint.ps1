# Deterministic SHA-256 fingerprint of the inputs that produce engine\tokyojungle.exe.
# Shared by scripts\tj_build_all.ps1 and TokyoJungle.exe (launcher.c) so release commits
# that only touch the launcher UI, docs, tests or release notes do NOT rebuild the engine.
#
# -Kind Lift : inputs to the PPU/SPU Python code generation (so hand-written src/ changes
#              can recompile incrementally without re-running Python lifting).
# -Kind Build: full engine input fingerprint written to engine\version.txt on bundled builds.
#
# Pure read-only, pure .NET BCL calls (no Get-FileHash / Join-Path / Write-Output cmdlets):
# runs identically under Windows PowerShell 5.1 and pwsh even when a caller from pwsh passes
# a PowerShell 7 PSModulePath to a powershell.exe child (where module cmdlets fail to load).
# Prints one lowercase 64-hex string to the pipeline (captured by both '&' and 'powershell -File').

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
if (-not $Repo) { $Repo = [IO.Path]::GetFullPath([IO.Path]::Combine($PSScriptRoot, '..')) }
$Repo = [IO.Path]::GetFullPath($Repo).TrimEnd('\')

$shaFile = [System.Security.Cryptography.SHA256]::Create()
function Get-Sha256HexOfFile([string]$path) {
    $fs = [System.IO.File]::Open($path, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
    try {
        $h = $script:shaFile.ComputeHash($fs)
        return [System.BitConverter]::ToString($h).Replace('-', '').ToLowerInvariant()
    } finally {
        $fs.Dispose()
    }
}

$elf = $ElfPath
if (-not $elf -and $EngineDir) { $elf = [IO.Path]::Combine($EngineDir, 'input\EBOOT.ELF') }
if (-not $elf -or -not [IO.File]::Exists($elf)) {
    $fallbackElf = [IO.Path]::Combine($Repo, 'input\EBOOT.ELF')
    if ([IO.File]::Exists($fallbackElf)) { $elf = $fallbackElf }
}
if (-not [IO.File]::Exists($elf)) { throw 'EBOOT.ELF not found for engine fingerprint' }
$elfSha = Get-Sha256HexOfFile $elf

$reg = $Region
if (-not $reg) {
    foreach ($sfo in @(( [IO.Path]::Combine($EngineDir, 'input\PARAM.SFO') ), ( [IO.Path]::Combine($Repo, 'input\PARAM.SFO') ))) {
        if ($sfo -and [IO.File]::Exists($sfo)) {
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
    $full = [IO.Path]::Combine($Repo, $relPath)
    if ([IO.File]::Exists($full)) {
        $key = $relPath.Replace('\', '/').ToLowerInvariant()
        $script:map[$key] = $full
    }
}

function Add-TreeFiles([string]$relDir, [bool]$pyOnly, [bool]$skipSrcGen) {
    $dir = [IO.Path]::Combine($Repo, $relDir)
    if (-not [IO.Directory]::Exists($dir)) { return }
    foreach ($full in [IO.Directory]::EnumerateFiles($dir, '*', [IO.SearchOption]::AllDirectories)) {
        $rel = $full.Substring($Repo.Length).TrimStart('\')
        $norm = $rel.Replace('\', '/').ToLowerInvariant()
        if ($pyOnly -and -not $norm.EndsWith('.py')) { continue }
        if ($skipSrcGen -and $norm.StartsWith('src/gen/')) { continue }
        $script:map[$norm] = $full
    }
}

# Lift inputs: code generation scripts + their Python modules + patches
# (fuse_spu_loops checks ps3recomp runtime contracts) + game ELF.
# (gitignored scratch dir analysis/ is intentionally excluded.)
Add-TreeFiles 'scripts' $true $false
Add-TreeFiles 'tools' $true $false
Add-TreeFiles 'patches\ps3recomp' $false $false
Add-PathFile 'requirements.txt'

$buildTxt = [IO.File]::ReadAllText([IO.Path]::Combine($Repo, 'scripts\tj_build_all.ps1'))
$m = [regex]::Match($buildTxt, "\`$PinnedRecomp\s*=\s*'([0-9a-f]{40})'")
$pinned = if ($m.Success) { $m.Groups[1].Value } else { 'unknown' }

$header = "schema=tj-engine-stamp-v1 kind=$Kind region=$reg elf=$elfSha pinned=$pinned"
if ($Kind -eq 'Build') {
    Add-TreeFiles 'src' $false $true
    Add-TreeFiles 'third_party' $false $false
    Add-PathFile 'CMakeLists.txt'
    Add-PathFile 'scripts\tj_build_all.ps1'
    $header += " bundled=$([int][bool]$Bundled)"
}

$lines = [System.Collections.Generic.List[string]]::new()
$lines.Add($header)
foreach ($k in $map.Keys) {
    $fh = Get-Sha256HexOfFile $map[$k]
    $lines.Add("$k=$fh")
}
$shaFile.Dispose()

$arr = $lines.ToArray()
[Array]::Sort($arr, [StringComparer]::Ordinal)
$bytes = [Text.Encoding]::UTF8.GetBytes(($arr -join "`n"))
$sha = [Security.Cryptography.SHA256]::Create()
try {
    $digest = [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-', '').ToLowerInvariant()
} finally {
    $sha.Dispose()
}
$digest
