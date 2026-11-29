# Windows setup: double-click Setup.cmd. From your own Windows 3.11 disks to a recompiled
# Windows 3.11, built only for the targets asked for:
#   pc   this computer (the native32 host, build\w311.exe)
#   3ds  a New 3DS (.3dsx + its files for the SD card), built in Docker (devkitpro/devkitarm)
#
#   Setup.cmd -Game DIR [-Targets pc,3ds] [-Yes] [-Force]
# RECOMP_LAUNCHER=1 (the recomp launcher) skips the "Press Enter" at the end.
param([switch]$Force, [switch]$Yes, [Alias('GameDir')][string]$Game = "", [string]$Targets = 'pc')

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$Pcr = if ($env:PCRECOMP) { $env:PCRECOMP } else { Join-Path (Split-Path -Parent $Root) 'pcrecomp-w311' }
$Log = Join-Path $Root 'setup.log'
Set-Location $Root
$T = @($Targets -split '[,\s]+' | Where-Object { $_ } | ForEach-Object { if ($_ -eq 'windows') { 'pc' } else { $_ } })
$WantPc = $T -contains 'pc'; $Want3ds = $T -contains '3ds'
$Steps = 3 + [int]$WantPc + [int]$Want3ds

function Log($t) { try { Add-Content -Path $Log -Value $t -Encoding UTF8 -ErrorAction Stop } catch {} }
function Say($t, $c = 'Gray') { Write-Host $t -ForegroundColor $c; Log $t }
function Pause-End { if (-not $env:RECOMP_LAUNCHER) { Read-Host "Press Enter to close" | Out-Null } }
function Step($n, $t) { Write-Host ""; Say "[$n/$Steps] $t" 'Cyan' }
function Fail($t) {
  Say ""; Say "Setup stopped: $t" 'Red'
  Say "The details are in $Log. Fix that and run Setup.cmd again; finished steps are skipped." 'Yellow'
  Pause-End; exit 1
}
function Ask($q) { if ($Yes) { Say "$q yes"; return $true }; $a = Read-Host "$q [Y/n]"; return -not ($a -match '^[nN]') }
function Refresh-Path { $env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User') }
function Exec([string[]]$cmd) {
  $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
  $rest = @($cmd | Select-Object -Skip 1)
  & $cmd[0] @rest 2>&1 | ForEach-Object { Log "$_"; if ("$_" -match '^Setup stopped|^  ') { Write-Host "$_" } }
  $code = $LASTEXITCODE
  $ErrorActionPreference = $old
  return $code
}
function Winget($id, $what) {
  if (-not (Get-Command winget -ErrorAction SilentlyContinue)) { Fail "$what is needed and winget is missing: install it yourself, then run Setup.cmd again." }
  if (-not (Ask "  Install $what now (winget)?")) { Fail "$what is required." }
  Exec @('winget', 'install', '-e', '--id', $id, '--accept-package-agreements', '--accept-source-agreements') | Out-Null
  Refresh-Path
}

Log "==== setup $(Get-Date -Format s) targets $($T -join ',')"
if (-not ($WantPc -or $Want3ds)) { Fail "no target: -Targets pc, 3ds or pc,3ds" }
Say "Windows 3.11 - static recompilation setup" 'White'
Say "Building for: $((@($(if ($WantPc) { 'this PC' }), $(if ($Want3ds) { 'the 3DS' }) | Where-Object { $_ })) -join ' and ')"

# ---------------------------------------------------------------- tools
Step 1 "Checking the tools"
function Find-Python {
  foreach ($c in @(@('py', '-3'), @('python'), @('python3'))) {
    if (-not (Get-Command $c[0] -ErrorAction SilentlyContinue)) { continue }
    $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    $rest = @($c | Select-Object -Skip 1)
    $v = (& $c[0] @rest --version 2>&1 | Out-String).Trim()
    $ErrorActionPreference = $old
    if ($v -match '^Python 3\.(\d+)' -and [int]$Matches[1] -ge 8) { return ,$c }
  }
  return $null
}
$py = Find-Python
if (-not $py) { Winget 'Python.Python.3.12' 'Python 3.12 (about 30 MB)'; $py = Find-Python; if (-not $py) { Fail "Python installed, but Windows has not picked it up yet: run Setup.cmd again." } }
Say "  Python: $($py -join ' ')"
if (-not (Test-Path (Join-Path $Pcr 'runtime\win16\identity\host.c'))) {
  if (-not (Get-Command git -ErrorAction SilentlyContinue)) { Winget 'Git.Git' 'Git' }
  Say "  Fetching pcrecomp (branch w311) into $Pcr"
  if ((Exec @('git', 'clone', '-q', '--depth', '1', '-b', 'w311', 'https://github.com/sp00nznet/pcrecomp', $Pcr)) -ne 0) { Fail "could not clone pcrecomp." }
}
Say "  pcrecomp: $Pcr"
if ($WantPc) {
  $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
  $findVs = { if (Test-Path $vswhere) { & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath } }
  if (-not (& $findVs)) {
    if (-not (Ask "  Install the Visual Studio 2022 Build Tools with the C++ workload now (winget, about 3 GB, asks for admin)?")) { Fail "Visual Studio 2022 with 'Desktop development with C++' is needed." }
    Exec @('winget', 'install', '-e', '--id', 'Microsoft.VisualStudio.2022.BuildTools', '--accept-package-agreements', '--accept-source-agreements',
           '--override', '--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended') | Out-Null
    if (-not (& $findVs)) { Fail "the Visual Studio Build Tools did not install." }
  }
  Say "  Visual Studio: $(& $findVs)"
  foreach ($tool in @(@('cmake', 'Kitware.CMake', 'CMake (about 30 MB)'), @('ninja', 'Ninja-build.Ninja', 'Ninja (1 MB)'))) {
    if (-not (Get-Command $tool[0] -ErrorAction SilentlyContinue)) { Winget $tool[1] $tool[2]; if (-not (Get-Command $tool[0] -ErrorAction SilentlyContinue)) { Fail "$($tool[0]) installed, but Windows has not picked it up yet: run Setup.cmd again." } }
  }
}
if ($Want3ds) {
  $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
  $null = & docker info 2>&1; $dockerOk = $LASTEXITCODE -eq 0
  $ErrorActionPreference = $old
  if (-not $dockerOk) { Fail "the 3DS build runs in Docker: install Docker Desktop and start it, then run Setup.cmd again." }
}

# ---------------------------------------------------------------- disks, lift
Step 2 "Reading your Windows 3.11 disks and lifting them to C (a few minutes)"
if ((Test-Path 'work\w16\mem_image.bin') -and (Test-Path 'work\root\WINDOWS') -and -not $Force) { Say "  Already done (skipping; -Force to redo)." }
else {
  if (-not $Game -and -not $Yes) { $Game = (Read-Host "The folder (or .zip/.7z) with your Windows 3.11 disk images").Trim('"') }
  if (-not $Game) { Fail "choose the folder with your Windows 3.11 disk images: Setup.cmd -Game DIR" }
  if ((Exec ($py + @('tools\setup.py', '--game', $Game, '--pcrecomp', $Pcr))) -ne 0) { Fail "reading or lifting the disks failed (see above)." }
}
$n = 3
if ($WantPc) {
  Step $n "Building build\w311.exe (10 to 20 minutes)"; $n++
  $env:PCRECOMP = $Pcr
  if ((Exec @('cmd.exe', '/c', (Join-Path $Root 'build.cmd'))) -ne 0) { Fail "the build failed." }
}
if ($Want3ds) {
  Step $n "Building the 3DS version in Docker (10 to 20 minutes; the image is about 2 GB, once)"; $n++
  if ((Exec @('docker', 'run', '--rm', '-e', 'W311_IN_DOCKER=1', '-v', "${Root}:/w/repo", '-v', "$((Resolve-Path $Pcr).Path):/w/pcrecomp", '-w', '/w/repo',
              'devkitpro/devkitarm', 'bash', 'tools/build3ds.sh', '/w/pcrecomp')) -ne 0) { Fail "the 3DS build failed." }
}

# ---------------------------------------------------------------- launchers
Step $n "Done"
if ($WantPc) {
  $lnk = Join-Path $Root 'Windows 3.11 (recomp).cmd'
  Set-Content -Path $lnk -Encoding ASCII -Value @('@echo off', 'cd /d "%~dp0"', 'set W16_WINDOW=1', 'start "" build\w311.exe')
  Say "  $lnk" 'Green'
}
if ($Want3ds) { Say "  3DS: copy what is in 3ds-sd\ to your SD card's root (3ds\w311.3dsx, 3ds\win311\), then start w311 from the Homebrew Launcher." 'Green' }
Pause-End
