# Tokyo Jungle Recomp -- full automatic build. TokyoJungle.exe (the launcher) downloads
# this repository at its own commit into .build\tokyojungle and runs this script from there.
#
# Needs only, in -Root:
#   * the extracted game folder (any name; it must contain USRDIR\EBOOT.BIN and PARAM.SFO),
#     North American NPUA80523 or European NPEA00275 PSN v1.00, or Asian
#     NPHA80203 (PSN data) / BCAS20233 (disc) v1.00 (PS3_GAME folder or ISO via -Iso)
#   * its license file (UP9000-NPUA80523_00-TOKYOJUNGLE00001.rap or
#     EP9000-NPEA00275_00-00000020120613AR.rap; the Asian disc SELF needs none)
# Produces, in -Root:
#   * TokyoJungle.exe        launcher (resolution / full screen screen)
#   * engine\                recompiled game, ffmpeg.exe, decrypted EBOOT.ELF, version.txt
#                            (bundled: engine input fingerprint; non-bundled: commit)
#   * launcher.ini           points the launcher at the game folder
# Work files go to -Root\.build (deleting it is safe but discards incremental build caches).
#
# Steps: tools (winget) -> ps3recomp + patches -> decrypt with RPCS3 ->
# generate PPU/SPU code -> compile -> launcher -> assemble.
#
# The launcher adds -Game <folder> (the game folder, anywhere; the .rap may also sit in it
# or next to it) and -Progress (prints "progress <0..1> <text>" lines for its setup screen
# and RecompLauncher's). From RecompLauncher it may add -Rap <file>, the license the player
# picked; it is used before any other. A bundled rebuild launched by a running launcher
# adds -KeepLauncher so the launcher's own exe is neither recompiled nor replaced.
param(
    [Parameter(Mandatory = $true)][string]$Root,
    [string]$Rpcs3 = '',        # existing rpcs3.exe; empty = auto-detect or download
    [switch]$Rebuild,           # regenerate and recompile even if the game is built
    [Alias('Game')][string]$GameFolder = '',  # the extracted game folder; empty = found in -Root
    [switch]$Progress,          # print progress lines for RecompLauncher
    [Alias('Rap')][string]$RapFile = '',  # the game's .rap license, anywhere; empty = looked for as below
    [string]$Iso = '',          # a PS3 disc .iso to extract PS3_GAME from (auto-extracted to <Root>\gamedata)
    [string]$Ps3Recomp = '',    # ps3recomp checkout path; empty = sibling of this project
    [string]$DataDir = '',      # mutable data root (RECOMPLAUNCHER_DATA); empty = -Root
    [string]$Dlc = '',          # DLC packages (.pkg), '|' between them: adds them to <DataRoot>\engine\dlc
                                # (tj_import_dlc.ps1) and builds nothing
    [switch]$AllowRpcs3Download,# consent flag from RecompLauncher prepare.options
    [switch]$Bundled,           # the release zip's tools\ (zig, Python, CMake, Ninja) and
                                # source\ (this project, patched ps3recomp): no winget, no Git,
                                # no Visual Studio
    [switch]$KeepLauncher       # keep an existing $Root\TokyoJungle.exe instead of rebuilding/replacing it
)
$ErrorActionPreference = 'Continue'
# Force UTF-8 for both Python and PowerShell progress/error output (required by RecompLauncher).
$env:PYTHONUTF8 = '1'
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[Console]::OutputEncoding = $utf8NoBom
$OutputEncoding = $utf8NoBom
$Root = (Resolve-Path -LiteralPath $Root).ProviderPath
$DataRootRaw = if ($DataDir) { $DataDir } elseif ($env:RECOMPLAUNCHER_DATA) { $env:RECOMPLAUNCHER_DATA } else { $Root }
if (-not (Test-Path -LiteralPath $DataRootRaw)) {
    New-Item -ItemType Directory -Force -Path $DataRootRaw | Out-Null
}
$DataRoot = (Resolve-Path -LiteralPath $DataRootRaw).ProviderPath
$IsDataMode = ($DataRoot.TrimEnd('\', '/') -ine $Root.TrimEnd('\', '/'))
$Repo = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).ProviderPath
$Work = Join-Path $DataRoot '.build'
$Tools = Join-Path $Root 'tools'
$GameDataDir = Join-Path $DataRoot 'gamedata'
$Engine = Join-Path $DataRoot 'engine'
# Persistent CMake/Ninja build folder outside source\ (self-update replaces source\ wholesale).
$BuildDir = Join-Path $Work 'engine-build'
$LogName = if ($Dlc) { 'dlc.log' } else { 'build.log' }
$Log = if ($IsDataMode) { Join-Path (Join-Path $DataRoot 'logs') $LogName } else { Join-Path $DataRoot $LogName }
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Log) | Out-Null
$PinnedRecomp = 'd7fff845aca42b5083791801a01d150f5f0ec18c'
# Per release: the title id in PARAM.SFO, the license, the SHA-256 of the decrypted v1.00 EBOOT.
$Releases = [ordered]@{
    US = @{ Id = 'NPUA80523'; Ids = @('NPUA80523'); Rap = 'UP9000-NPUA80523_00-TOKYOJUNGLE00001.rap'
            ElfSha = '6D253F6429485B43B816FD6884611377626EE95DB5DD9200EA58395C93A0812D'; Edat = $true }
    EU = @{ Id = 'NPEA00275'; Ids = @('NPEA00275'); Rap = 'EP9000-NPEA00275_00-00000020120613AR.rap'
            ElfSha = 'AFD07ED514F7812029E7A12C3C9D843F9F5DDFB008558D7C02BDC3741C4A83F0'; Edat = $true }
    AS = @{ Id = 'NPHA80203'; Ids = @('NPHA80203', 'BCAS20233'); Rap = ''
            ElfSha = '3BD39981EA90E504E29276855C3ABC8A0DBF697BA4D7D3CD49547C70B44236C3'; Edat = $false }
}
# Under RecompLauncher the build writes only in -Root: nothing in the player's game folder
# (the decrypted tj.edat goes to engine\), only its own RPCS3 in .build\rpcs3, no winget.
$Launcher = $env:RECOMPLAUNCHER -eq '1'
New-Item -ItemType Directory -Force -Path $Work | Out-Null

# Shared, auto-flushed logging: piping to `Add-Content` keeps build.log open with a lock that
# blocks readers for the ENTIRE pipeline (so Notepad fails with "in use by another process"
# throughout the whole compile). Open with FileShare.ReadWrite and flush every line instead,
# so players can open Build log in Notepad / VS Code at any time during a build.
function Write-LogLine([string]$text) {
    $fs = [IO.File]::Open($Log, [IO.FileMode]::Append, [IO.FileAccess]::Write, [IO.FileShare]::ReadWrite)
    try {
        $sw = New-Object IO.StreamWriter($fs, [Text.Encoding]::UTF8)
        try { $sw.WriteLine($text) } finally { $sw.Dispose() }
    } finally { $fs.Dispose() }
}
function Add-LogStream {
    [CmdletBinding()]
    param([Parameter(ValueFromPipeline = $true)]$InputObject)
    begin {
        $fs = [IO.File]::Open($Log, [IO.FileMode]::Append, [IO.FileAccess]::Write, [IO.FileShare]::ReadWrite)
        $sw = New-Object IO.StreamWriter($fs, [Text.Encoding]::UTF8)
        $sw.AutoFlush = $true
    }
    process { $sw.WriteLine("$InputObject") }
    end {
        if ($sw) { $sw.Dispose() }
        if ($fs) { $fs.Dispose() }
    }
}

$script:At = 0.0
function Say-Progress([double]$at, $text) {
    if (-not $Progress) { return }
    if ($at -ge 0) { $script:At = $at }
    Write-Host ('progress {0} {1}' -f $script:At.ToString('0.###', [Globalization.CultureInfo]::InvariantCulture), $text)
}
function Say($text, [double]$at = -1) {
    Write-Host ''
    Write-Host "==> $text" -ForegroundColor Cyan
    Write-LogLine "==> $text"
    Say-Progress $at $text
}
function Fail($text) {
    Write-Host ''
    Write-Host "ERROR: $text" -ForegroundColor Red
    Write-Host "Details in: $Log"
    Write-LogLine "ERROR: $text"
    Say-Progress -1 "ERROR: $text"
    exit 1
}
# The player's copy is the problem, not the build: RecompLauncher shows its own message for it.
# $id is the recomplauncher.json input it is about: game, or rap (the license).
function Fail-Input($text, $id = 'game') {
    if ($Progress) { Write-Host "wrong-input $id $text" }
    Fail $text
}
# Run a native command, log everything, stop on failure.
function Run($what, [scriptblock]$cmd) {
    & $cmd *>&1 | ForEach-Object { "$_" } | Add-LogStream
    if ($LASTEXITCODE) { Fail "$what (exit code $LASTEXITCODE)" }
}
# Adds what installers put in Windows' PATH. It keeps the folders this build put in front (the zip's
# CMake, Ninja and zig): replacing PATH lost them, and the build then needed CMake installed.
function Refresh-Path {
    $have = $env:PATH -split ';'
    $new = ([Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' +
            [Environment]::GetEnvironmentVariable('Path', 'User')) -split ';' |
        Where-Object { $_ -and $have -notcontains $_ }
    $env:PATH = (@($have) + @($new)) -join ';'
}
function Winget-Install($id, $extra) {
    # Under RecompLauncher nothing is installed: the caller then says what is missing.
    if ($Launcher) { Write-LogLine "    not installing $id (RecompLauncher)"; return }
    Say "Installing $id (winget)"
    $wargs = @('install', '-e', '--id', $id, '--silent', '--accept-package-agreements',
              '--accept-source-agreements', '--disable-interactivity') + $extra
    & winget @wargs *>&1 | ForEach-Object { "$_" } | Add-LogStream
    Refresh-Path
}
function Find-7Zip {
    foreach ($c in @("$env:ProgramFiles\7-Zip\7z.exe", "${env:ProgramFiles(x86)}\7-Zip\7z.exe")) {
        if (Test-Path $c) { return $c }
    }
    $cmd = Get-Command 7z.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    return $null
}
function Find-WingetExe($pattern, $exe) {
    $pkgs = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages'
    Get-ChildItem -Path $pkgs -Directory -Filter $pattern -ErrorAction SilentlyContinue |
        ForEach-Object { Get-ChildItem -Path $_.FullName -Recurse -Filter $exe -ErrorAction SilentlyContinue } |
        Select-Object -First 1 -ExpandProperty FullName
}

# RPCS3 helpers shared by the game decrypt and the early -Dlc import path (no base game inputs needed).
# The latest portable RPCS3, into .build\rpcs3 under DataRoot over any older copy there.
function Get-Rpcs3 {
    if ($Launcher -and -not $AllowRpcs3Download) {
        Fail 'RPCS3 download was not approved. Enable the "Allow downloading portable RPCS3" option in Easy Setup and run Set Up again (or run a normal build first).'
    }
    Say 'Downloading the latest RPCS3 (github.com/RPCS3/rpcs3-binaries-win)' 0.16
    $rel = curl.exe -sL https://api.github.com/repos/RPCS3/rpcs3-binaries-win/releases/latest | ConvertFrom-Json
    $asset = $rel.assets | Where-Object { $_.name -like '*_win64_msvc.7z' } | Select-Object -First 1
    $hash = $rel.assets | Where-Object { $_.name -like '*_win64_msvc.7z.sha256' } | Select-Object -First 1
    if (-not $asset) { Fail 'could not find the RPCS3 download' }
    if (-not $hash) { Fail 'could not find the RPCS3 SHA-256 checksum file' }
    $dlDir = if ($env:TEMP -and (Test-Path -LiteralPath $env:TEMP)) { $env:TEMP } else { $Work }
    $archive = Join-Path $dlDir 'tj-rpcs3.7z'
    Say-Progress 0.17 "Downloading $($asset.name)"
    Run 'download RPCS3' { curl.exe -fSL --retry 3 --retry-all-errors -o $archive $asset.browser_download_url }
    $want = ((curl.exe -fSL $hash.browser_download_url) -split '\s+')[0].ToUpper()
    if (-not $want -or (Get-FileHash $archive -Algorithm SHA256).Hash -ne $want) {
        Remove-Item -Force -ErrorAction SilentlyContinue $archive
        Fail 'the RPCS3 download is corrupt (SHA-256 mismatch)'
    }
    Say-Progress 0.19 'Extracting portable RPCS3'
    $dir = Join-Path $Work 'rpcs3'
    if (Test-Path $dir) { Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $dir }
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    try {
        # Windows' own tar opens this .7z only on recent builds; older Windows 10
        # fails with "LZMA codec is unsupported". Then use 7-Zip (installed if missing).
        # Windows' own by its full path: a tar from MSYS2 or Git earlier in PATH reads "D:" as a host.
        & (Join-Path $env:SystemRoot 'System32\tar.exe') -xf $archive -C $dir *>&1 | ForEach-Object { "$_" } | Add-LogStream
        if ($LASTEXITCODE -or -not (Test-Path (Join-Path $dir 'rpcs3.exe'))) {
            $sevenZip = Find-7Zip
            if (-not $sevenZip) { Winget-Install '7zip.7zip' @(); $sevenZip = Find-7Zip }
            if (-not $sevenZip) { Fail 'could not extract RPCS3: install 7-Zip (https://7-zip.org) and build again' }
            Run 'extract RPCS3 (7-Zip)' { & $sevenZip x -y "-o$dir" $archive }
        }
    } finally {
        Remove-Item -Force -ErrorAction SilentlyContinue $archive
    }
    return Join-Path $dir 'rpcs3.exe'
}
# An RPCS3 already here, $null if none. Under RecompLauncher only our own in <DataRoot>\.build\rpcs3:
# the player's is never used or written to.
function Find-Rpcs3 {
    $cands = if ($Launcher) { @(Join-Path $Work 'rpcs3\rpcs3.exe') }
             else { @('C:\Emulator\PS3\rpcs3.exe', "$env:ProgramFiles\RPCS3\rpcs3.exe", (Join-Path $Work 'rpcs3\rpcs3.exe')) }
    return $cands | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
}
# The folder where this RPCS3 looks for licenses, ready for one.
function Get-Rpcs3Exdata($exe) {
    Write-LogLine "    RPCS3: $exe"
    $exdata = Join-Path (Split-Path $exe) 'dev_hdd0\home\00000001\exdata'
    # A new RPCS3 writes no log on its first run unless log\ is already there.
    New-Item -ItemType Directory -Force -Path $exdata, (Join-Path (Split-Path $exe) 'log') | Out-Null
    return $exdata
}
# Decrypts one file next to itself (EBOOT.BIN -> EBOOT.elf, x.edat -> x.edat.unedat). RPCS3's own
# lines about it go to the log, so a failure there says why.
function Invoke-Rpcs3Decrypt($exe, $file) {
    Start-Process -FilePath $exe -WorkingDirectory (Split-Path $exe) -Wait -WindowStyle Hidden `
        -ArgumentList @('--headless', '--decrypt', "`"$file`"") | Out-Null
    # Its log: in log\ in recent builds, next to rpcs3.exe in old ones. First line = its version.
    $rlog = @('log\RPCS3.log', 'RPCS3.log') | ForEach-Object { Join-Path (Split-Path $exe) $_ } |
        Where-Object { Test-Path -LiteralPath $_ } | ForEach-Object { Get-Item -LiteralPath $_ } |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($rlog) {
        $lines = @(Get-Content -LiteralPath $rlog.FullName -Encoding UTF8 -ErrorAction SilentlyContinue)
        if ($lines) {
            @($lines[0]) + @($lines | Where-Object { $_ -match 'DECRYPT:|EDAT:|SELF:|^\S[EF] ' }) |
                ForEach-Object { Write-LogLine ("    " + $_) }
        }
    }
}

$LogTitle = if ($Dlc) { 'Tokyo Jungle DLC import' } else { 'Tokyo Jungle build' }
"$LogTitle $(Get-Date -Format s)" | Set-Content -LiteralPath $Log

# DLC import only needs the helpers above and RPCS3: no base-game .rap, game folder, tools or ps3recomp.
# Its exit ends only the dot-sourced script; the explicit exit passes its code to the caller.
if ($Dlc) { . (Join-Path $PSScriptRoot 'tj_import_dlc.ps1'); exit $LASTEXITCODE }

# --- 0. Inputs ------------------------------------------------------------------
# Extract PS3_GAME from a PS3 disc ISO into <Root>\gamedata\<iso base name> (stdlib Python only).
function Expand-TjIso($isoPath) {
    $item = Get-Item -LiteralPath $isoPath -ErrorAction SilentlyContinue
    if (-not $item -or $item.PSIsContainer) { Fail-Input "ISO image $isoPath was not found" }
    $dest = Join-Path $GameDataDir $item.BaseName
    $hasBoth = (Test-Path -LiteralPath (Join-Path $dest 'PARAM.SFO')) -and
               (Test-Path -LiteralPath (Join-Path $dest 'USRDIR\EBOOT.BIN'))
    if (-not $hasBoth) {
        Say "Extracting PS3_GAME from $($item.Name)" 0.02
        $extractor = Join-Path $Repo 'scripts\extract_iso.py'
        $sysPy = $null
        if ($Bundled -and (Test-Path (Join-Path $Tools 'python\python.exe'))) { $sysPy = Join-Path $Tools 'python\python.exe' }
        else { $c = Get-Command python.exe -ErrorAction SilentlyContinue; if ($c) { $sysPy = $c.Source } }
        if (-not $sysPy) { Fail 'python.exe on PATH is needed to extract the ISO (or pass an already extracted game folder with -Game)' }
        & $sysPy -I $extractor $item.FullName $dest *>&1 | Add-LogStream
        if ($LASTEXITCODE -or -not (Test-Path -LiteralPath (Join-Path $dest 'USRDIR\EBOOT.BIN'))) {
            Fail-Input "could not extract PS3_GAME from $($item.FullName)"
        }
    }
    return $dest
}
function Resolve-GameFolder($dirPath) {
    $g = Get-Item -LiteralPath $dirPath -ErrorAction SilentlyContinue
    if (-not $g -or -not $g.PSIsContainer) { return $null }
    if ((Test-Path -LiteralPath (Join-Path $g.FullName 'USRDIR\EBOOT.BIN')) -and
        (Test-Path -LiteralPath (Join-Path $g.FullName 'PARAM.SFO'))) { return $g }
    $sub = Join-Path $g.FullName 'PS3_GAME'
    if ((Test-Path -LiteralPath (Join-Path $sub 'USRDIR\EBOOT.BIN')) -and
        (Test-Path -LiteralPath (Join-Path $sub 'PARAM.SFO'))) { return (Get-Item -LiteralPath $sub) }
    return $null
}

Say 'Looking for the game folder (or ISO) and the .rap license' 0.01
$game = $null
if ($Iso) {
    $game = Get-Item -LiteralPath (Expand-TjIso $Iso)
} elseif ($GameFolder) {
    $item = Get-Item -LiteralPath $GameFolder -ErrorAction SilentlyContinue
    if ($item -and -not $item.PSIsContainer -and $item.Extension -ieq '.iso') {
        $game = Get-Item -LiteralPath (Expand-TjIso $item.FullName)
    } else {
        $game = Resolve-GameFolder $GameFolder
        if (-not $game) { Fail-Input "the folder $GameFolder has no USRDIR\EBOOT.BIN and PARAM.SFO (nor PS3_GAME with them)" }
    }
} else {
    # No -Game (e.g. RecompLauncher keeps_copy rebuild after the player deleted the .iso):
    # prefer local-paths.ini (data mode) or launcher.ini [paths] game= (relative to $DataRoot or absolute).
    $pathCandidates = if ($IsDataMode) {
        @((Join-Path $DataRoot 'local-paths.ini'), (Join-Path $DataRoot 'launcher.ini'), (Join-Path $Root 'launcher.ini'))
    } else {
        @((Join-Path $Root 'launcher.ini'))
    }
    foreach ($iniPath in $pathCandidates) {
        if ($game) { break }
        if (-not (Test-Path -LiteralPath $iniPath)) { continue }
        $inPaths = $false
        foreach ($line in [IO.File]::ReadAllLines($iniPath)) {
            $t = $line.Trim()
            if ($t.StartsWith('[')) { $inPaths = ($t -ieq '[paths]'); continue }
            if ($inPaths -and $t -match '^game\s*=\s*(.+)$') {
                $p = $Matches[1].Trim().Trim('"')
                if ($p -and -not [IO.Path]::IsPathRooted($p)) {
                    $pData = Join-Path $DataRoot $p
                    $pRoot = Join-Path $Root $p
                    $p = if (Test-Path -LiteralPath $pData) { $pData } else { $pRoot }
                }
                $game = Resolve-GameFolder $p
                break
            }
        }
    }
    if (-not $game) {
        foreach ($d in (Get-ChildItem -LiteralPath $Root -Directory -ErrorAction SilentlyContinue)) {
            $game = Resolve-GameFolder $d.FullName
            if ($game) { break }
        }
    }
    if (-not $game) {
        # Disc images unpack PS3_GAME into <DataRoot>\gamedata\<name> (one level below gamedata).
        foreach ($gd in (@($GameDataDir, (Join-Path $Root 'gamedata')) | Select-Object -Unique)) {
            if ($game) { break }
            foreach ($d in (Get-ChildItem -LiteralPath $gd -Directory -ErrorAction SilentlyContinue)) {
                $game = Resolve-GameFolder $d.FullName
                if ($game) { break }
            }
        }
    }
    if (-not $game) {
        $isoFile = Get-ChildItem -LiteralPath $Root -Filter '*.iso' -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Length -gt 0 } | Select-Object -First 1
        if ($isoFile) { $game = Get-Item -LiteralPath (Expand-TjIso $isoFile.FullName) }
    }
    if (-not $game) { Fail-Input "no folder with USRDIR\EBOOT.BIN and PARAM.SFO (or .iso) in $DataRoot or $Root" }
}
$gameFolderFull = $game.FullName
$sfoBytes = [IO.File]::ReadAllBytes((Join-Path $gameFolderFull 'PARAM.SFO'))
$sfo = [Text.Encoding]::ASCII.GetString($sfoBytes)
$region = $null
foreach ($key in $Releases.Keys) {
    foreach ($tid in $Releases[$key].Ids) {
        if ($sfo.Contains($tid)) { $region = $key; break }
    }
    if ($region) { break }
}
if (-not $region) {
    Fail-Input "the folder $($game.Name) is not a supported Tokyo Jungle v1.00 (NPUA80523, NPEA00275, NPHA80203 or BCAS20233)"
}
$release = $Releases[$region]
$env:TJ_REGION = $region   # read by the Python steps (scripts/tj_region.py)
# The license (not needed for the Asian disc SELF EBOOT). Searched next to the launcher,
# in the game folder or next to it, then RPCS3's exdata; $RapFile overrides.
$rap = $null
if ($RapFile) {
    $rap = Get-Item -LiteralPath $RapFile -ErrorAction SilentlyContinue
    if (-not $rap -or $rap.PSIsContainer) { Fail-Input "the license $RapFile was not found" 'rap' }
}
if (-not $rap -and $release.Rap) {
    $rapDirs = @($Root, $DataRoot, $gameFolderFull, (Split-Path $gameFolderFull)) | Select-Object -Unique
    $rap = @($release.Rap, '*.rap') | ForEach-Object { $filter = $_
        $rapDirs | ForEach-Object { Get-ChildItem -LiteralPath $_ -Filter $filter -ErrorAction SilentlyContinue } } |
        Select-Object -First 1
    if (-not $rap -and -not $Launcher) {
        $rpcs3Dirs = @('C:\Emulator\PS3', (Join-Path $env:ProgramFiles 'RPCS3'),
                       (Join-Path $env:USERPROFILE 'scoop\apps\rpcs3\current'))
        $shell = New-Object -ComObject WScript.Shell
        foreach ($place in 'Desktop', 'CommonDesktopDirectory', 'Programs', 'CommonPrograms') {
            $top = [Environment]::GetFolderPath($place)
            if (-not $top) { continue }
            Get-ChildItem -LiteralPath $top -Recurse -Depth 2 -Filter '*rpcs3*.lnk' -ErrorAction SilentlyContinue |
                ForEach-Object { $target = $shell.CreateShortcut($_.FullName).TargetPath
                                 if ($target -like '*\rpcs3.exe') { $rpcs3Dirs += Split-Path $target } }
        }
        $rap = $rpcs3Dirs | Select-Object -Unique |
            Where-Object { Test-Path -LiteralPath (Join-Path $_ 'dev_hdd0\home') } |
            ForEach-Object { Get-ChildItem -LiteralPath (Join-Path $_ 'dev_hdd0\home') -Directory -ErrorAction SilentlyContinue } |
            ForEach-Object { Join-Path $_.FullName "exdata\$($release.Rap)" } |
            Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1 | ForEach-Object { Get-Item -LiteralPath $_ }
    }
    if (-not $rap) {
        $hint = if ($Launcher) {
            "the license is missing: pick $($release.Rap) in the license row (or place it next to your game folder or ISO)"
        } else {
            "the license is missing: put $($release.Rap) in $Root or in the game folder " +
            "(RPCS3 keeps it in its dev_hdd0\home\00000001\exdata folder)"
        }
        Fail-Input $hint 'rap'
    }
}
Write-Host "    game: $gameFolderFull ($($release.Id) / $region)   license: $(if ($rap) { $rap.FullName } else { 'not required' })"

# --- 1. Tools ---------------------------------------------------------------------
if ($Bundled) {
Say 'Checking the tools that came with the game (zig, Python, CMake, Ninja)' 0.03
$py = Join-Path $Tools 'python\python.exe'      # its Lib\site-packages has requirements.txt
$cmake = Join-Path $Tools 'cmake\bin\cmake.exe'
$ninja = Join-Path $Tools 'ninja.exe'
$zig = Join-Path $Tools 'zig\zig.exe'
foreach ($t in @($py, $cmake, $ninja, $zig)) {
    if (-not (Test-Path -LiteralPath $t)) { Fail "$t is missing: unzip the release again" }
}
$env:PYTHONNOUSERSITE = '1'   # the bundled packages, not the player's own
# CMake wants one program per tool: small wrappers that find zig from where they are, so
# any characters in the folder's path are fine.
$ZigBin = Join-Path $Work 'zig-bin'
New-Item -ItemType Directory -Force -Path $ZigBin | Out-Null
foreach ($w in @(@('zig-cc', 'cc -target x86_64-windows-gnu'), @('zig-c++', 'c++ -target x86_64-windows-gnu'),
                 @('zig-ar', 'ar'), @('zig-ranlib', 'ranlib'))) {
    "@`"$zig`" $($w[1]) %*" | Set-Content -LiteralPath (Join-Path $ZigBin "$($w[0]).cmd") -Encoding ASCII
}
$env:ZIG_GLOBAL_CACHE_DIR = Join-Path $Work 'zig-cache'
$env:ZIG_LOCAL_CACHE_DIR = $env:ZIG_GLOBAL_CACHE_DIR
$env:PATH = "$(Split-Path $ninja);$(Split-Path $cmake);$ZigBin;$env:PATH"
# FFmpeg plays the movies: the zip's when it has one, else the one installed, else winget.
$ffmpeg = Join-Path $Tools 'ffmpeg.exe'
if (-not (Test-Path -LiteralPath $ffmpeg)) {
    Refresh-Path
    $ffmpeg = (Get-Command ffmpeg.exe -ErrorAction SilentlyContinue | Select-Object -First 1).Source
    if (-not $ffmpeg) { $ffmpeg = Find-WingetExe 'Gyan.FFmpeg*' 'ffmpeg.exe' }
    if (-not $ffmpeg) { Winget-Install 'Gyan.FFmpeg' @(); $ffmpeg = Find-WingetExe 'Gyan.FFmpeg*' 'ffmpeg.exe' }
    if (-not $ffmpeg) { Fail 'missing tool: FFmpeg' }
}
} else {
Say 'Checking tools (Python, CMake, Ninja, LLVM, Visual Studio Build Tools, FFmpeg)' 0.03
Refresh-Path
# The first of $paths that exists, else the first $exe on PATH.
function Find-Tool($exe, $paths) {
    foreach ($p in @($paths)) { if ($p -and (Test-Path -LiteralPath $p)) { return $p } }
    $cmd = Get-Command $exe -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cmd) { return $cmd.Source }
    return $null
}
# Any Python 3.10 or newer: the py launcher's default, the usual install folders, then PATH.
# The Microsoft Store's python.exe alias fails the version check and is skipped.
function Find-Python {
    $cands = @()
    $launcher = Get-Command py.exe -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($launcher) { $cands += & $launcher.Source -3 -c 'import sys; print(sys.executable)' 2>$null }
    $cands += Get-ChildItem "$env:LOCALAPPDATA\Programs\Python\Python3*\python.exe",
                            "$env:ProgramFiles\Python3*\python.exe" -ErrorAction SilentlyContinue |
              Sort-Object FullName -Descending | ForEach-Object FullName
    $cands += Get-Command python.exe -All -ErrorAction SilentlyContinue | ForEach-Object Source
    foreach ($c in $cands) {
        if ($c -and (Test-Path -LiteralPath $c) -and
            "$(& $c -c 'import sys; print(sys.version_info >= (3, 10))' 2>$null)" -eq 'True') { return $c }
    }
    return $null
}
$basePy = Find-Python
if (-not $basePy) {
    Winget-Install 'Python.Python.3.12' @()
    $basePy = Find-Python
    if (-not $basePy) { Fail 'Python 3.10 or newer is missing and could not be installed' }
}
Write-Host "    python: $basePy"
# The build's own Python environment: pip needs no admin rights and leaves the system Python alone.
$venv = Join-Path $Work 'venv'
$py = Join-Path $venv 'Scripts\python.exe'
if (-not (Test-Path $py) -or "$(& $py -c 'print(1)' 2>$null)" -ne '1') {
    if (Test-Path $venv) { Remove-Item -Recurse -Force $venv }
    Run 'python -m venv' { & $basePy -m venv $venv }
}
$cmake = Find-Tool cmake.exe "$env:ProgramFiles\CMake\bin\cmake.exe"
if (-not $cmake) { Winget-Install 'Kitware.CMake' @(); $cmake = Find-Tool cmake.exe "$env:ProgramFiles\CMake\bin\cmake.exe" }
$clang = Find-Tool clang-cl.exe "$env:ProgramFiles\LLVM\bin\clang-cl.exe"
if (-not $clang) { Winget-Install 'LLVM.LLVM' @(); $clang = Find-Tool clang-cl.exe "$env:ProgramFiles\LLVM\bin\clang-cl.exe" }
$ninja = Find-Tool ninja.exe (Find-WingetExe 'Ninja-build.Ninja*' 'ninja.exe')
if (-not $ninja) { Winget-Install 'Ninja-build.Ninja' @(); $ninja = Find-Tool ninja.exe (Find-WingetExe 'Ninja-build.Ninja*' 'ninja.exe') }
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = $null
if (Test-Path $vswhere) {
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
if (-not $vs) {
    Write-Host '    Visual Studio Build Tools: the installer may ask for administrator permission.'
    Winget-Install 'Microsoft.VisualStudio.2022.BuildTools' @('--override',
        '--quiet --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended')
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { Fail 'Visual Studio Build Tools (C++) could not be installed' }
}
$ffmpeg = Find-Tool ffmpeg.exe (Find-WingetExe 'Gyan.FFmpeg*' 'ffmpeg.exe')
if (-not $ffmpeg) { Winget-Install 'Gyan.FFmpeg' @(); $ffmpeg = Find-Tool ffmpeg.exe (Find-WingetExe 'Gyan.FFmpeg*' 'ffmpeg.exe') }
foreach ($t in @(@('CMake', $cmake), @('LLVM (clang-cl)', $clang), @('Ninja', $ninja), @('FFmpeg', $ffmpeg))) {
    if (-not $t[1]) { Fail "missing tool: $($t[0])" }
}
$env:PATH = "$(Split-Path $ninja);$(Split-Path $cmake);$(Split-Path $clang);" +
            "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;$env:PATH"
# MSVC headers/libs for clang-cl
cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
    if ($_ -match '^(.*?)=(.*)$') { Set-Item "env:$($matches[1])" $matches[2] }
}
# Fallback when vcvars64 couldn't query the Windows SDK (e.g. a sandboxed shell where its
# registry query is blocked): read the newest installed Windows SDK folders directly.
$sdkRoot = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10'
$libHasShell32 = @($env:LIB -split ';' | Where-Object { $_ -and (Test-Path -LiteralPath (Join-Path $_ 'shell32.lib') -ErrorAction SilentlyContinue) }).Count -gt 0
$libHasUcrt = @($env:LIB -split ';' | Where-Object { $_ -and (Test-Path -LiteralPath (Join-Path $_ 'ucrt.lib') -ErrorAction SilentlyContinue) }).Count -gt 0
if (-not $libHasShell32 -or -not $libHasUcrt) {
    $sdkVer = Get-ChildItem -LiteralPath (Join-Path $sdkRoot 'Lib') -Directory -ErrorAction SilentlyContinue |
        Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'um\x64\shell32.lib') -ErrorAction SilentlyContinue } |
        Sort-Object { [version]($_.Name) } -Descending | Select-Object -First 1 -ExpandProperty Name
    if ($sdkVer) {
        $incDirs = @('ucrt', 'um', 'shared', 'winrt') | ForEach-Object { Join-Path $sdkRoot "Include\$sdkVer\$_" }
        $libDirs = @('ucrt\x64', 'um\x64') | ForEach-Object { Join-Path $sdkRoot "Lib\$sdkVer\$_" }
        $env:INCLUDE = (@($incDirs) + @($env:INCLUDE -split ';' | Where-Object { $_ })) -join ';'
        $env:LIB = (@($libDirs) + @($env:LIB -split ';' | Where-Object { $_ })) -join ';'
        Write-LogLine "    Windows SDK paths added from $sdkRoot ($sdkVer)"
    }
}
Run 'pip install' { & $py -m pip install -q --disable-pip-version-check -r (Join-Path $Repo 'requirements.txt') }
}

# --- 2. ps3recomp + patches --------------------------------------------------------
# Stamps record what a build came from, so building again after
# a new version re-patches and recompiles instead of keeping the old game.
# Builds made before the stamps existed have none and are redone once.
function Read-Stamp($path) {
    if (-not (Test-Path -LiteralPath $path)) { return '' }
    $text = Get-Content -LiteralPath $path -Raw
    if (-not $text) { return '' }     # old builds left an empty .tj-patched
    return $text.Trim()
}
$Patches = @('ps3recomp-tokyojungle-2026-10-17.patch', 'tj-build-fixes.patch', 'tj-region.patch',
             'tj-render-4k.patch', 'tj-fps-osd.patch', 'tj-savedata-atomic.patch', 'tj-zig.patch',
             'tj-options.patch', 'tj-smaa.patch', 'tj-quit.patch', 'tj-edat-file.patch',
             'tj-pad-sony.patch', 'tj-xbox-prompts.patch', 'tj-skip-intro.patch', 'tj-asia.patch',
             'tj-ce-imports.patch', 'tj-fsr1.patch', 'tj-overlay-zh.patch', 'tj-output-resample.patch',
             'tj-ultrawide-output.patch', 'tj-horplus.patch', 'tj-hq-enhancements.patch',
             'tj-flipgov-region.patch', 'tj-cheat-menu.patch')
$PatchStamp = ($Patches | ForEach-Object {
    (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $Repo "patches\ps3recomp\$_")).Hash
}) -join ' '
$Recomp = if ($Ps3Recomp) { [IO.Path]::GetFullPath($Ps3Recomp) } else { Join-Path (Split-Path $Repo) 'ps3recomp' }
$env:PS3RECOMP_DIR = $Recomp
$env:PS3RECOMP_TOOLS = Join-Path $Recomp 'tools'
$PatchedMark = Join-Path $Recomp '.tj-patched'
$recompJustPatched = $false
if ((Read-Stamp $PatchedMark) -ne $PatchStamp) {
    $recompJustPatched = $true
    # The release zip ships ps3recomp already patched (scripts\make_release.ps1).
    if ($Bundled) { Fail "$Recomp does not match the patches: unzip the release again" }
    if (Test-Path (Join-Path $Recomp '.git')) {
        Say 'Updating ps3recomp with the new patches' 0.1
        Run 'git checkout' { git -C $Recomp checkout -q -f $PinnedRecomp }
        Run 'git clean' { git -C $Recomp clean -q -fdx }
    } else {
        Say 'Downloading ps3recomp and applying the patches' 0.1
        if (Test-Path $Recomp) { Remove-Item -Recurse -Force $Recomp }
        Run 'git clone ps3recomp' { git clone -q https://github.com/sp00nznet/ps3recomp.git $Recomp }
        Run 'git checkout' { git -C $Recomp checkout -q $PinnedRecomp }
    }
    foreach ($p in $Patches) {
        Run "git apply $p" { git -C $Recomp apply --whitespace=nowarn (Join-Path $Repo "patches\ps3recomp\$p") }
    }
    Set-Content -LiteralPath $PatchedMark -Value $PatchStamp -Encoding ASCII
}

# --- 3. Decrypt (RPCS3) -------------------------------------------------------------
$InDir = Join-Path $Repo 'input'
$Dec = Join-Path $Work 'decrypt'
New-Item -ItemType Directory -Force -Path $InDir, $Dec | Out-Null
$edat = Join-Path $gameFolderFull 'USRDIR\data\tj.edat'
$edatBackup = "$edat.original"
$inElf = Join-Path $InDir 'EBOOT.ELF'
# Decrypt again when input\ holds the other release's EBOOT (or none).
$needElf = -not (Test-Path $inElf) -or (Get-FileHash $inElf -Algorithm SHA256).Hash -ne $release.ElfSha
# Under RecompLauncher the decrypted tj.edat is <DataRoot>\engine\tj.edat; the player's own is left as it is.
$engineEdat = Join-Path $Engine 'tj.edat'
$needEdat = if (-not $release.Edat) { $false }
            elseif ($Launcher) { $needElf -or -not (Test-Path -LiteralPath $engineEdat) }
            else { -not (Test-Path -LiteralPath $edat) -or (Get-Item -LiteralPath $edat).Length -ne 22 }
# Decrypts EBOOT.BIN and tj.edat into $Dec with $exe; true when both came out.
function Invoke-Decrypt($exe) {
    $exdata = Get-Rpcs3Exdata $exe
    # Not when the license came from this same RPCS3's exdata (a file cannot be copied over itself).
    # A license picked with -Rap goes in under the name RPCS3 looks for, whatever its own name.
    $rapName = if ($RapFile) { $release.Rap } else { $rap.Name }
    if ($rap) {
        if ($rap.FullName -ne (Join-Path $exdata $rapName)) { Copy-Item -LiteralPath $rap.FullName -Destination (Join-Path $exdata $rapName) -Force }
    }
    Remove-Item -Force -ErrorAction SilentlyContinue (Join-Path $Dec '*')
    Copy-Item -LiteralPath (Join-Path $gameFolderFull 'USRDIR\EBOOT.BIN') -Destination $Dec
    if ($release.Edat) {
        if (Test-Path -LiteralPath $edatBackup) { Copy-Item -LiteralPath $edatBackup (Join-Path $Dec 'tj.edat') } else { Copy-Item -LiteralPath $edat $Dec }
    }
    # One file per call: RPCS3 decrypts only the first path it is given.
    $decFiles = if ($release.Edat) { @('EBOOT.BIN', 'tj.edat') } else { @('EBOOT.BIN') }
    foreach ($f in $decFiles) { Invoke-Rpcs3Decrypt $exe (Join-Path $Dec $f) }
    return (Test-Path (Join-Path $Dec 'EBOOT.elf')) -and (-not $release.Edat -or (Test-Path (Join-Path $Dec 'tj.edat.unedat')))
}
if ($needElf -or $needEdat) {
    Say 'Decrypting the game with your license (RPCS3)' 0.15
    $fresh = $false
    if ($Rpcs3 -and (Test-Path -LiteralPath $Rpcs3 -PathType Container)) { $Rpcs3 = Join-Path $Rpcs3 'rpcs3.exe' }
    if (-not $Rpcs3) { $Rpcs3 = Find-Rpcs3 }
    if (-not $Rpcs3) { $Rpcs3 = Get-Rpcs3; $fresh = $true }
    # An RPCS3 already on the PC (the player's, or one an older build downloaded) may be too old.
    if (-not (Invoke-Decrypt $Rpcs3) -and -not $fresh) {
        Say 'RPCS3 could not decrypt the game: trying again with the latest RPCS3'
        $Rpcs3 = Get-Rpcs3
        Invoke-Decrypt $Rpcs3 | Out-Null
    }
    $elf = Join-Path $Dec 'EBOOT.elf'
    if (-not (Test-Path $elf)) {
        Fail-Input 'RPCS3 did not decrypt the EBOOT (is the .rap this game''s license?)' $(if ($RapFile) { 'rap' } else { 'game' })
    }
    if ((Get-FileHash $elf -Algorithm SHA256).Hash -ne $release.ElfSha) {
        Fail-Input "the decrypted EBOOT is not the supported one: only $($release.Id) v1.00 without updates works"
    }
    Copy-Item $elf (Join-Path $InDir 'EBOOT.ELF') -Force
    if ($release.Edat) {
        $plain = Join-Path $Dec 'tj.edat.unedat'
        if (-not (Test-Path $plain)) { Fail-Input 'RPCS3 did not decrypt tj.edat' }
        if ($Launcher) {
            New-Item -ItemType Directory -Force -Path (Split-Path $engineEdat) | Out-Null
            Copy-Item $plain -Destination $engineEdat -Force   # read through TJ_EDAT_FILE (tj-edat-file.patch)
        } else {
            if (-not (Test-Path -LiteralPath $edatBackup)) { Copy-Item -LiteralPath $edat $edatBackup }
            Copy-Item $plain -Destination $edat -Force   # the runtime reads a plain tj.edat directly
        }
    }
}
if (-not $release.Edat) {
    # Asian release has no tj.edat: remove any stale one from a previous US/EU build in this root.
    Remove-Item -Force -ErrorAction SilentlyContinue $engineEdat
}
Copy-Item -LiteralPath (Join-Path $gameFolderFull 'PARAM.SFO') (Join-Path $InDir 'PARAM.SFO') -Force

# --- 4. Generate code and compile --------------------------------------------------------
# Keep lifted sources and CMake's Ninja tree under .build\ (outside source\), because
# self-update replaces source\ wholesale. $Repo\generated is a junction to $Work\generated
# so CMakeLists' ${CMAKE_SOURCE_DIR}/generated keeps working unchanged.
$genStore = Join-Path $Work 'generated'
$genLink = Join-Path $Repo 'generated'
New-Item -ItemType Directory -Force -Path $genStore | Out-Null
$genItem = Get-Item -LiteralPath $genLink -Force -ErrorAction SilentlyContinue
if ($genItem -and ($genItem.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    $target = @($genItem.Target)[0]
    if (-not $target -or ([IO.Path]::GetFullPath($target).TrimEnd('\') -ine $genStore.TrimEnd('\'))) {
        [IO.Directory]::Delete($genLink, $false)   # removes only the link, never its target
        $genItem = $null
    }
}
if ($genItem -and -not ($genItem.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    # Migrate a real generated\ folder from an older build into the persistent store.
    $storeHasCode = [bool](Get-ChildItem -LiteralPath $genStore -Filter 'ppu_recomp_*.cpp' -File -ErrorAction SilentlyContinue | Select-Object -First 1)
    if ($storeHasCode) {
        Remove-Item -LiteralPath $genLink -Recurse -Force
    } else {
        robocopy $genLink $genStore /E /MOVE /R:1 /W:1 /NFL /NDL /NJH /NJS | Out-Null
        if ($LASTEXITCODE -ge 8) { Fail 'could not migrate generated sources to .build\generated' }
        $global:LASTEXITCODE = 0
        if (Test-Path -LiteralPath $genLink) { Remove-Item -LiteralPath $genLink -Recurse -Force }
    }
    $genItem = $null
}
if (-not $genItem) {
    New-Item -ItemType Junction -Path $genLink -Target $genStore | Out-Null
}

$Exe = Join-Path $BuildDir 'tokyojungle.exe'
$BuiltMark = Join-Path $BuildDir '.tj-built'
$LiftMark = Join-Path $BuildDir '.tj-lift'
# The commit this code is: Git's, or the COMMIT file the release zip's source\ carries.
$Head = if (Test-Path (Join-Path $Repo '.git')) { [string](git -C $Repo rev-parse HEAD 2>$null) }
        else { [string](Get-Content -LiteralPath (Join-Path $Repo 'COMMIT') -ErrorAction SilentlyContinue) }
# Content fingerprints of the engine inputs (not the git commit): launcher/docs-only
# commits produce the same stamp and skip compilation entirely.
$fpScript = Join-Path $Repo 'scripts\tj_engine_fingerprint.ps1'
$BuildStamp = ((& $fpScript -Repo $Repo -EngineDir $Engine -Region $region -ElfPath $inElf -Kind Build -Bundled:$Bundled) -join '').Trim()
$LiftStamp = ((& $fpScript -Repo $Repo -EngineDir $Engine -Region $region -ElfPath $inElf -Kind Lift -Bundled:$Bundled) -join '').Trim()
if ($BuildStamp -notmatch '^[0-9a-f]{64}$' -or $LiftStamp -notmatch '^[0-9a-f]{64}$') {
    Fail 'could not compute engine input fingerprints'
}
$hasPpu = [bool](Get-ChildItem -LiteralPath $genStore -Filter 'ppu_recomp_*.cpp' -File -ErrorAction SilentlyContinue | Select-Object -First 1)
$hasSpu = Test-Path -LiteralPath (Join-Path $genStore 'spu_lifted')
$liftStale = $Rebuild -or $recompJustPatched -or ((Read-Stamp $LiftMark) -ne $LiftStamp) -or -not $hasPpu -or -not $hasSpu
$buildStale = $Rebuild -or ((Read-Stamp $BuiltMark) -ne $BuildStamp) -or -not (Test-Path $Exe)
Push-Location $Repo
if ($buildStale) {
    # A failed build must not leave the old exe to be copied as if it were new.
    if (Test-Path $BuiltMark) { Remove-Item -Force $BuiltMark }
    if (Test-Path $Exe) { Remove-Item -Force $Exe }
    if ($liftStale) {
        Say 'Converting the PS3 code (PPU) -- a few minutes' 0.25
        # Clear $genStore's contents (a real directory), never the junction itself.
        foreach ($child in Get-ChildItem -LiteralPath $genStore -Force) {
            Remove-Item -LiteralPath $child.FullName -Recurse -Force
        }
        Run 'analyze.py' { & $py scripts\analyze.py }
        Run 'fix_import_slots.py' { & $py scripts\fix_import_slots.py }
        Run 'tj_split_fixups.py' { & $py scripts\tj_split_fixups.py }
        Say 'Converting the 18 SPU programs' 0.35
        Run 'tj_extract_spu_images.py' { & $py scripts\tj_extract_spu_images.py }
        Run 'tj_lift_spu.py' { & $py scripts\tj_lift_spu.py }
        Run 'fuse_spu_loops.py' { & $py -I scripts\fuse_spu_loops.py --apply --runtime (Join-Path $Recomp 'runtime\spu') }
        Set-Content -LiteralPath $LiftMark -Value $LiftStamp -Encoding ASCII
    } else {
        Say 'Lifted code unchanged: recompiling changed C/C++ sources only' 0.4
    }
    Say 'Compiling the game (incremental when the Ninja cache exists)' 0.4
    # CMake refuses a build folder made at another source/binary path (e.g. folder moved).
    $cache = Join-Path $BuildDir 'CMakeCache.txt'
    $madeHere = "^CMAKE_HOME_DIRECTORY:INTERNAL=$([regex]::Escape($Repo.Replace('\', '/')))$"
    $builtHere = "^CMAKE_CACHEFILE_DIR:INTERNAL=$([regex]::Escape(([IO.Path]::GetFullPath($BuildDir)).Replace('\', '/')))$"
    if ((Test-Path -LiteralPath $cache) -and
        (-not (Select-String -LiteralPath $cache -Pattern $madeHere -Encoding UTF8 -Quiet) -or
         -not (Select-String -LiteralPath $cache -Pattern $builtHere -Encoding UTF8 -Quiet))) {
        Remove-Item -LiteralPath $BuildDir -Recurse -Force
        New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
        Set-Content -LiteralPath $LiftMark -Value $LiftStamp -Encoding ASCII
    }
    $jobs = @()
    if ($Bundled) {
        Run 'cmake configure' { cmake -S $Repo -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Release `
            "-DCMAKE_C_COMPILER=$ZigBin/zig-cc.cmd" "-DCMAKE_CXX_COMPILER=$ZigBin/zig-c++.cmd" `
            "-DCMAKE_AR=$ZigBin/zig-ar.cmd" "-DCMAKE_RANLIB=$ZigBin/zig-ranlib.cmd" `
            '-DCMAKE_C_FLAGS_RELEASE=-O2 -DNDEBUG' '-DCMAKE_CXX_FLAGS_RELEASE=-O2 -DNDEBUG' `
            "-DTJ_REGION=$region" "-DPS3RECOMP_DIR=$Recomp" }
    } else {
        Run 'cmake configure' { cmake -S $Repo -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl "-DTJ_REGION=$region" "-DPS3RECOMP_DIR=$Recomp" }
    }
    # The big generated files take several GB each at -O2: about 3 GB of RAM per job.
    $ramGB = [int]((Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory / 1GB)
    $jobs = @('--parallel', [string][Math]::Max(2, [Math]::Min([Environment]::ProcessorCount, [int]($ramGB / 3))))
    if ($Progress) {
        # Ninja's "[n/total]" lines become progress from 0.4 to 0.95.
        & cmake --build $BuildDir @jobs *>&1 | ForEach-Object {
            $line = "$_"
            if ($line -match '^\[(\d+)/(\d+)\]') {
                $p = [Math]::Round(0.4 + 0.55 * [int]$matches[1] / [int]$matches[2], 2)
                if ($p -gt $script:At) { Say-Progress $p "Compiling the game ($($matches[1])/$($matches[2]))" }
            }
            $line
        } | Add-LogStream
        if ($LASTEXITCODE) { Fail "cmake build (exit code $LASTEXITCODE)" }
    } else {
        Run 'cmake build' { cmake --build $BuildDir @jobs }
    }
    Set-Content -LiteralPath $BuiltMark -Value $BuildStamp -Encoding ASCII
} else {
    Say 'Engine inputs unchanged: keeping the built game' 0.95
}
if (-not (Test-Path $Exe)) { Fail 'the compile did not produce tokyojungle.exe' }

# Under RecompLauncher, TokyoJungle.exe is the release's own launcher, built from this same
# commit; with -KeepLauncher a running launcher rebuilds the bundled engine for its own
# commit. Either way the existing launcher is kept, never replacing the running program.
$launcherDest = Join-Path $Root 'TokyoJungle.exe'
$keepLauncher = ($KeepLauncher -or $env:RECOMPLAUNCHER -eq '1') -and (Test-Path -LiteralPath $launcherDest)
if (-not $keepLauncher) {
Say 'Compiling the launcher' 0.96
$launcherSrc = Join-Path $Repo 'tools\launcher\launcher.c'
$launcherExe = Join-Path $Work 'TokyoJungle.exe'
# Release bundles carry version.txt with the tag: keep it embedded across game rebuilds.
$verArgs = @()
$verFile = Join-Path $Root 'version.txt'
if (Test-Path -LiteralPath $verFile) {
    $rv = (Get-Content -Raw -LiteralPath $verFile).Trim()
    if ($rv -match '^v[0-9]+\.[0-9]+\.[0-9]+([-+][0-9A-Za-z.-]+)?$') { $verArgs = @("-DTJ_VERSION=$rv") }
}
if ($Bundled) {
    # zig compiles the .rc (the icon) itself; -municode for wWinMain, no console window.
    Run 'launcher' { & $zig cc -target x86_64-windows-gnu -O2 -municode '-Wl,--subsystem,windows' `
        "-DTJ_COMMIT=$($Head.Trim())" @verArgs $launcherSrc (Join-Path $Repo 'tools\launcher\launcher.rc') `
        -luser32 -lgdi32 -lcomctl32 -ldwmapi -lshell32 -lole32 -lwindowscodecs -luuid -lwinhttp -lbcrypt -o $launcherExe }
} else {
    Run 'launcher icon' { llvm-rc /no-preprocess "/FO$Work\launcher.res" (Join-Path $Repo 'tools\launcher\launcher.rc') }
    Run 'launcher' { clang-cl /O2 /nologo /MT /utf-8 -D_CRT_SECURE_NO_WARNINGS "-DTJ_COMMIT=$($Head.Trim())" @verArgs $launcherSrc "/Fe:$launcherExe" "/Fo:$Work\launcher.obj" /link "$Work\launcher.res" /SUBSYSTEM:WINDOWS user32.lib gdi32.lib comctl32.lib dwmapi.lib shell32.lib ole32.lib windowscodecs.lib uuid.lib winhttp.lib bcrypt.lib }
}
}
Pop-Location

# --- 5. Assemble ---------------------------------------------------------------------------
Say 'Assembling the game folder' 0.98
New-Item -ItemType Directory -Force -Path (Join-Path $Engine 'input') | Out-Null
Copy-Item $Exe $Engine -Force
Copy-Item $ffmpeg $Engine -Force
Copy-Item (Join-Path $InDir 'EBOOT.ELF'), (Join-Path $InDir 'PARAM.SFO') (Join-Path $Engine 'input') -Force
$controlsDest = if ($IsDataMode) { Join-Path $DataRoot 'controls.ini' } else { Join-Path $Engine 'controls.ini' }
if (-not (Test-Path -LiteralPath $controlsDest)) { Copy-Item (Join-Path $Repo 'controls.ini') $controlsDest }
# Bundled launchers verify engine\version.txt against the engine input fingerprint;
# non-bundled source checkouts keep the legacy commit check (setup.ps1 checks out $Head).
$engineStampText = if ($Bundled) { $BuildStamp } else { $Head.Trim() }
Set-Content -LiteralPath (Join-Path $Engine 'version.txt') -Value $engineStampText -Encoding ASCII
if (-not $keepLauncher) {
    try { Copy-Item $launcherExe $launcherDest -Force -ErrorAction Stop }
    catch {
        # TokyoJungle.exe --prepare is running this build: a running exe can be renamed, not replaced.
        Move-Item -LiteralPath $launcherDest "$launcherDest.old" -Force
        Copy-Item $launcherExe $launcherDest -Force
    }
}
$ini = if ($IsDataMode) { Join-Path $DataRoot 'local-paths.ini' } else { Join-Path $DataRoot 'launcher.ini' }
# Always point local-paths.ini (data mode, excluded from cloud saves) or launcher.ini at the
# folder this build resolved and validated so cloud-synced settings never leak absolute local paths.
$dataPrefix = $DataRoot.TrimEnd('\', '/') + '\'
$iniGame = if ($gameFolderFull.StartsWith($dataPrefix, [StringComparison]::OrdinalIgnoreCase)) {
    $gameFolderFull.Substring($dataPrefix.Length)
} else {
    $gameFolderFull
}
if (-not (Test-Path -LiteralPath $ini)) {
    "[paths]`r`ngame=$iniGame`r`n" | Set-Content -LiteralPath $ini -Encoding Default
} else {
    $text = Get-Content -LiteralPath $ini -Raw
    if ($text -match '(?m)^game=[^\r\n]*') {
        $text = [regex]::Replace($text, '(?m)^game=[^\r\n]*', [System.Text.RegularExpressions.MatchEvaluator]{ param($m) 'game=' + $iniGame })
    } elseif ($text -match '(?m)^\[paths\][^\r\n]*') {
        $text = [regex]::Replace($text, '(?m)^(\[paths\][^\r\n]*)', [System.Text.RegularExpressions.MatchEvaluator]{ param($m) $m.Groups[1].Value + "`r`ngame=" + $iniGame }, 1)
    } else {
        $text = $text.TrimEnd() + "`r`n[paths]`r`ngame=$iniGame`r`n"
    }
    Set-Content -LiteralPath $ini -Value $text -NoNewline -Encoding Default
}

Write-Host ''
Write-Host 'DONE! Open TokyoJungle.exe to play.' -ForegroundColor Green
Write-Host "The folder $Work can be deleted (it takes space and is only needed to rebuild)."
Say-Progress 1 'Done'
exit 0
