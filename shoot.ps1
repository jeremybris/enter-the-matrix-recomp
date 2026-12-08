# Runs the game and captures complete presented frames at chosen times.
#   .\shoot.ps1 -Name r15 -At 70,95 -Seconds 100
# Frames land in shots\<Name>_NNNNN.bmp and are converted to PNG.
param([string]$Name = 'shot', [int[]]$At = @(60), [int]$Seconds = 70, [int]$HoldMs = 400)
$etm = $PSScriptRoot
$shots = Join-Path $etm 'shots'
New-Item -ItemType Directory -Force $shots | Out-Null
$trigger = Join-Path $shots "$Name.trigger"
if (Test-Path $trigger) { [IO.File]::Delete($trigger) }
$env:RECOMP_FB_DUMP = Join-Path $shots "${Name}_"
$env:RECOMP_FB_DUMP_FLIPS = $trigger
$env:RECOMP_PB_REPORT_MS = '600000'
$p = Start-Process -FilePath (Join-Path $etm 'build\etm.exe') -WorkingDirectory $etm `
    -RedirectStandardOutput (Join-Path $etm "${Name}_out.txt") `
    -RedirectStandardError (Join-Path $etm "${Name}_err.txt") -PassThru -WindowStyle Hidden
$sw = [Diagnostics.Stopwatch]::StartNew()
foreach ($t in ($At | Sort-Object)) {
    while ($sw.Elapsed.TotalSeconds -lt $t -and -not $p.HasExited) { Start-Sleep -Milliseconds 200 }
    [IO.File]::WriteAllText($trigger, 'x')
    Start-Sleep -Milliseconds $HoldMs
    [IO.File]::Delete($trigger)
}
while ($sw.Elapsed.TotalSeconds -lt $Seconds -and -not $p.HasExited) { Start-Sleep -Milliseconds 200 }
if (-not $p.HasExited) { $p.Kill(); "killed after ${Seconds}s" } else { "exited with code $($p.ExitCode)" }
Add-Type -AssemblyName System.Drawing
Get-ChildItem (Join-Path $shots "${Name}_*.bmp") | Sort-Object LastWriteTime | ForEach-Object {
    $b = [System.Drawing.Image]::FromFile($_.FullName)
    $b.Save(($_.FullName -replace 'bmp$', 'png'), [System.Drawing.Imaging.ImageFormat]::Png)
    "$($_.Name) $($b.Width)x$($b.Height) $($_.LastWriteTime.ToString('HH:mm:ss'))"
    $b.Dispose()
}
