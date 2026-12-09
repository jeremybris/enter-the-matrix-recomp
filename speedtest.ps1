# Checks that the game keeps real time at a frame-rate cap: boots a hidden test
# copy into the first level with RECOMP_SPEED_PROBE=1 and prints, per second,
# frames drawn and world steps run. Steps should stay at 60 whatever the frames.
#   .\speedtest.ps1 -Cap 120 [-Scale 1]      Cap: 0 original, -1 unlimited
param([int]$Cap = 120, [int]$Scale = 1)
$etm = $PSScriptRoot
$ini = Join-Path $etm 'build\recomp.ini'
$keep = Get-Content $ini -Raw
try {
    ($keep -replace 'fps_cap\s*=\s*-?\d+', "fps_cap = $Cap" -replace 'resolution_scale\s*=\s*\d+', "resolution_scale = $Scale") |
        ForEach-Object { [IO.File]::WriteAllText($ini, $_) }
    $env:RECOMP_SPEED_PROBE = '1'
    & "$etm\live.ps1" start | Out-Null
    Start-Sleep 35
    foreach ($w in 5, 6, 5, 8, 12) { & "$etm\live.ps1" press ($(if ($w -eq 5 -and -not $first) { $first = 1; 'start:300' } else { 'a:300' })) | Out-Null; Start-Sleep $w }
    & "$etm\live.ps1" press a:300 | Out-Null
    Start-Sleep 40
    Select-String -Path (Join-Path $etm 'live_err.txt') -Pattern '\[speed\]' | ForEach-Object Line | Select-Object -Last 12
} finally {
    & "$etm\live.ps1" stop | Out-Null
    $env:RECOMP_SPEED_PROBE = $null
    [IO.File]::WriteAllText($ini, $keep)
}
