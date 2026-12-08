# Re-runs the analysis half of the pipeline (disassembly, function classification, ABI recovery).
# Needed only when seeds.json changes; follow with .\regen.ps1.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$xbe = Join-Path $root 'game_files\Default.xbe'
Push-Location (Join-Path $root 'xboxrecomp')
try {
    python -m tools.disasm $xbe --force --seed-functions (Join-Path $PSScriptRoot 'seeds.json') | Select-String 'Total functions|functions detected|Elapsed|seed'
    python -m tools.func_id $xbe | Select-Object -Last 2
    python -m tools.abi_analysis $xbe | Select-Object -Last 1
} finally { Pop-Location }
