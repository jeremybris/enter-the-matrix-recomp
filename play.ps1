# Play the game: visible window, sound on, no diagnostics timers.
#   .\play.ps1            run until the window is closed
#   .\play.ps1 -Seconds N stop after N seconds (for testing)
# Controller input comes from the toolkit's host pad; logs go to play_out/err.txt.
param([int]$Seconds = 0)
$etm = $PSScriptRoot
. (Join-Path $etm 'env.ps1')
Remove-Item Env:RECOMP_WATCHDOG_SECS, Env:RECOMP_MUTE, Env:RECOMP_PAD_SCRIPT, Env:RECOMP_PAD_LIVE, `
            Env:RECOMP_FB_DUMP, Env:RECOMP_FB_DUMP_FLIPS, Env:RECOMP_AUDIO_WAV -ErrorAction SilentlyContinue
$p = Start-Process -FilePath (Join-Path $etm 'build\etm.exe') -WorkingDirectory $etm `
    -RedirectStandardOutput (Join-Path $etm 'play_out.txt') `
    -RedirectStandardError (Join-Path $etm 'play_err.txt') -PassThru
if ($Seconds -gt 0) {
    Start-Sleep -Seconds $Seconds
    if (-not $p.HasExited) { $p.Kill() }
    "stopped after ${Seconds}s"
} else {
    "started pid $($p.Id)"
}
