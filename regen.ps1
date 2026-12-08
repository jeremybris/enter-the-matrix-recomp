# Regenerates src/recomp/gen from the XBE, then builds.
# Run from a short path (e.g. a subst drive): MSVC cannot write PDBs under very long paths.
#   .\regen.ps1            regenerate + build
#   .\regen.ps1 -BuildOnly build without regenerating
param([switch]$BuildOnly)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$etm = $PSScriptRoot

if (-not $BuildOnly) {
    # Generate into a staging folder and copy over only the files whose content
    # changed, so the build recompiles a handful of chunks instead of all of them.
    $stage = Join-Path $etm 'build\gen_stage'
    $gen = Join-Path $etm 'src\recomp\gen'
    New-Item -ItemType Directory -Force $stage | Out-Null
    Copy-Item (Join-Path $gen 'recomp_types.h') $stage -Force -ErrorAction SilentlyContinue
    Push-Location (Join-Path $root 'xboxrecomp')
    try {
        python -m tools.recomp (Join-Path $root 'game_files\Default.xbe') --all --split 250 `
            --game-name 'Enter the Matrix' `
            --exclude-manual (Join-Path $etm 'src\etm_overrides.c') `
            --gen-dir $stage | Where-Object { $_ -match 'Excluding|functions \(|unresolved|failed' }
        if ($LASTEXITCODE) { throw "recomp failed ($LASTEXITCODE)" }
    } finally { Pop-Location }
    $changed = 0
    foreach ($f in Get-ChildItem $stage -File) {
        $dst = Join-Path $gen $f.Name
        if (-not (Test-Path $dst) -or (Get-FileHash $f.FullName).Hash -ne (Get-FileHash $dst).Hash) {
            Copy-Item $f.FullName $dst -Force; $changed++
        }
    }
    "generated files changed: $changed"
}

$vc = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
$xr = (Join-Path $root 'xboxrecomp') -replace '\\', '/'
cmd /c "`"$vc`" >nul 2>&1 && cd /d `"$etm`" && cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_C_COMPILER=cl -DXBOXRECOMP_DIR=$xr > build_configure.log 2>&1 && cmake --build build > build.log 2>&1"
$code = $LASTEXITCODE
Select-String -Path (Join-Path $etm 'build.log') -Pattern ' error |FAILED|fatal|unresolved' | Select-Object -First 30 | ForEach-Object Line
Get-Content (Join-Path $etm 'build.log') -Tail 2
"build exit $code"
