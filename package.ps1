# Packs a release: dist\EnterTheMatrixRecomp-<Version>-Windows-x64.zip
#   .\package.ps1 -Version v0.1.0
# The zip holds the program, recomplauncher.json (so launchers can set the game
# up), the README and the licences of the code it is built from. No game files.
# Build first with regen.ps1.
param([Parameter(Mandatory)][string]$Version)
$ErrorActionPreference = 'Stop'
$etm = $PSScriptRoot
$root = Split-Path -Parent $etm
$exe = Join-Path $etm 'build\etm.exe'
if (-not (Test-Path $exe)) { throw 'build\etm.exe is missing: run regen.ps1 first' }
# The program for the first USA release goes beside it: etm.exe starts it for that disc.
$exe0 = Join-Path $etm 'build_rev0\etm_rev0.exe'
if (-not (Test-Path $exe0)) { throw 'build_rev0\etm_rev0.exe is missing: run regen.ps1 -Rev0 first' }
if ($Version -notmatch '^v\d+\.\d+\.\d+') { throw 'Version looks like v1.2.3' }

# The manifest must parse: a broken one is skipped whole by the launcher.
Get-Content (Join-Path $etm 'recomplauncher.json') -Raw | ConvertFrom-Json | Out-Null

$name = "EnterTheMatrixRecomp-$Version-Windows-x64"
$stage = Join-Path $etm "dist\$name"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force (Join-Path $stage 'licenses') | Out-Null
Copy-Item $exe, $exe0, (Join-Path $etm 'recomplauncher.json'), (Join-Path $etm 'README.md') $stage
Copy-Item (Join-Path $root 'xboxrecomp\LICENSE') (Join-Path $stage 'licenses\xboxrecomp-MIT.txt')
Copy-Item (Join-Path $root 'xboxrecomp\LICENSES\*') (Join-Path $stage 'licenses')

# The C runtime beside the program, so nothing has to be installed first.
$vs = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Redist\MSVC'
$crt = Get-ChildItem $vs -Recurse -Filter vcruntime140.dll -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -match '\\x64\\Microsoft\.VC\d+\.CRT\\' } | Sort-Object FullName | Select-Object -Last 1
if ($crt) { Copy-Item $crt.FullName $stage } else { Write-Warning 'vcruntime140.dll not found: players will need the Visual C++ runtime installed' }

$zip = Join-Path $etm "dist\$name.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip
Remove-Item -Recurse -Force $stage
"$zip ($([math]::Round((Get-Item $zip).Length / 1MB, 1)) MB)"
