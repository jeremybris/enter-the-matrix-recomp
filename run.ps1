# Runs build\etm.exe for up to -Seconds, logging to <Name>_out.txt / <Name>_err.txt.
# RECOMP_* debug switches set in the calling shell are inherited.
param([int]$Seconds = 40, [string]$Name = 'run', [switch]$Show)
$etm = $PSScriptRoot
if (-not (Test-Path (Join-Path $etm 'game'))) {
    cmd /c "mklink /J `"$etm\game`" `"$(Split-Path -Parent $etm)\game_files`"" | Out-Null
}
$style = if ($Show) { 'Normal' } else { 'Hidden' }
$p = Start-Process -FilePath (Join-Path $etm 'build\etm.exe') -WorkingDirectory $etm `
    -RedirectStandardOutput (Join-Path $etm "${Name}_out.txt") `
    -RedirectStandardError (Join-Path $etm "${Name}_err.txt") -PassThru -WindowStyle $style
if (-not $p.WaitForExit($Seconds * 1000)) { $p.Kill(); "killed after ${Seconds}s" } else { "exited with code $($p.ExitCode)" }
