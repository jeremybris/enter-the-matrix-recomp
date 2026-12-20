# Re-runs the analysis half of the pipeline (disassembly, function classification, ABI recovery).
# Needed only when seeds.json changes; follow with .\regen.ps1.
#   .\analyze.ps1 -Rev0   the first USA release: ..\game_files_rev0\Default.xbe,
#                          written to ..\analysis_rev0 (the disassembler finds
#                          the seeded function of Rev 1 by itself in this one)
param([switch]$Rev0)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location (Join-Path $root 'xboxrecomp')
try {
    if ($Rev0) {
        $xbe = Join-Path $root 'game_files_rev0\Default.xbe'
        $an = Join-Path $root 'analysis_rev0'
        $d = Join-Path $an 'disasm'; $f = Join-Path $an 'func_id'
        # The disassembler reads the layout from <name>_analysis.json beside the XBE.
        python -m tools.xbe_parser $xbe --json (Join-Path $root 'game_files_rev0\etm_analysis.json') | Select-Object -Last 1
        python -m tools.disasm $xbe --force -o $d | Select-String 'Total functions|functions detected|Elapsed'
        python -m tools.func_id $xbe --functions (Join-Path $d 'functions.json') --strings (Join-Path $d 'strings.json') `
            --xrefs (Join-Path $d 'xrefs.json') -o $f | Select-Object -Last 2
        python -m tools.abi_analysis $xbe --disasm-dir $d --func-id-dir $f --output-dir (Join-Path $an 'abi') | Select-Object -Last 1
    } else {
        $xbe = Join-Path $root 'game_files\Default.xbe'
        python -m tools.disasm $xbe --force --seed-functions (Join-Path $PSScriptRoot 'seeds.json') | Select-String 'Total functions|functions detected|Elapsed|seed'
        python -m tools.func_id $xbe | Select-Object -Last 2
        python -m tools.abi_analysis $xbe | Select-Object -Last 1
    }
} finally { Pop-Location }
