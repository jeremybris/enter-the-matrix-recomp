# Regenerates src/recomp/gen from the XBE, then builds.
# Run from a short path (e.g. a subst drive): MSVC cannot write PDBs under very long paths.
#   .\regen.ps1            regenerate + build
#   .\regen.ps1 -BuildOnly build without regenerating
#   .\regen.ps1 -Rev0      the same for the first USA release: its Default.xbe
#                          is ..\game_files_rev0\Default.xbe, its analysis
#                          ..\analysis_rev0 (.\analyze.ps1 -Rev0), its code
#                          src\recomp\gen_rev0 and its program build_rev0\etm_rev0.exe
param([switch]$BuildOnly, [switch]$Rev0)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$etm = $PSScriptRoot
$build = if ($Rev0) { 'build_rev0' } else { 'build' }
$genName = if ($Rev0) { 'gen_rev0' } else { 'gen' }
$files = if ($Rev0) { 'game_files_rev0' } else { 'game_files' }

if (-not $BuildOnly) {
    # Generate into a staging folder and copy over only the files whose content
    # changed, so the build recompiles a handful of chunks instead of all of them.
    $stage = Join-Path $etm "$build\gen_stage"
    $gen = Join-Path $etm "src\recomp\$genName"
    New-Item -ItemType Directory -Force $gen | Out-Null
    New-Item -ItemType Directory -Force $stage | Out-Null
    Copy-Item (Join-Path $gen 'recomp_types.h') $stage -Force -ErrorAction SilentlyContinue
    # The hooks are written for Rev 1; the first release gets a copy with every
    # address moved to where that release has it (src\rev0_map.txt).
    $manual = Join-Path $etm 'src\etm_overrides.c'
    $extra = @()
    if ($Rev0) {
        $manual = Join-Path $stage 'etm_overrides_rev0.c'
        python (Join-Path $etm 'tools\rev0_overrides.py') (Join-Path $etm 'src\etm_overrides.c') `
            (Join-Path $etm 'src\rev0_map.txt') $manual
        if ($LASTEXITCODE) { throw "rev0_overrides failed ($LASTEXITCODE)" }
        $an = Join-Path $root 'analysis_rev0'
        $extra = @('--disasm-dir', (Join-Path $an 'disasm'), '--func-id-dir', (Join-Path $an 'func_id'),
                   '--abi-dir', (Join-Path $an 'abi'))
    }
    Push-Location (Join-Path $root 'xboxrecomp')
    try {
        python -m tools.recomp (Join-Path $root "$files\Default.xbe") --all --split 250 `
            --game-name 'Enter the Matrix' `
            --exclude-manual $manual @extra `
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
$rev0Flag = if ($Rev0) { 'ON' } else { 'OFF' }
cmd /c "`"$vc`" >nul 2>&1 && cd /d `"$etm`" && cmake -S . -B $build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_C_COMPILER=cl -DETM_REV0=$rev0Flag -DXBOXRECOMP_DIR=$xr > ${build}_configure.log 2>&1 && cmake --build $build > $build.log 2>&1"
$code = $LASTEXITCODE
Select-String -Path (Join-Path $etm "$build.log") -Pattern ' error |FAILED|fatal|unresolved' | Select-Object -First 30 | ForEach-Object Line
Get-Content (Join-Path $etm "$build.log") -Tail 2
# The two programs belong in one folder: each starts the other when the game it is
# given is the other release. Keep a copy of etm_rev0.exe beside build\etm.exe.
if ($Rev0 -and -not $code -and (Test-Path (Join-Path $etm 'build'))) {
    Copy-Item (Join-Path $etm 'build_rev0\etm_rev0.exe') (Join-Path $etm 'build') -Force
}
"build exit $code"
