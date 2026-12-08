# Dumps consecutive frames from the running live copy for -Ms milliseconds,
# converts them to shots\<Prefix>_N.png and runs flick.ps1 on them.
param([string]$Prefix = 'B', [int]$Ms = 1500, [string]$Press = '', [int]$Lead = 0)
$shots = Join-Path $PSScriptRoot 'shots'
if ($Press) { & "$PSScriptRoot\live.ps1" press $Press | Out-Null }
if ($Lead) { Start-Sleep -Milliseconds $Lead }
$t0 = Get-Date
[IO.File]::WriteAllText("$shots\live.trigger", 'x'); Start-Sleep -Milliseconds $Ms
[IO.File]::Delete("$shots\live.trigger"); Start-Sleep 1
Add-Type -AssemblyName System.Drawing
$i = 0
Get-ChildItem "$shots\live_*.bmp" | Where-Object { $_.LastWriteTime -gt $t0 } | Sort-Object Name | ForEach-Object {
    $i++; $b = [System.Drawing.Image]::FromFile($_.FullName)
    $b.Save("$shots\${Prefix}_$i.png", [System.Drawing.Imaging.ImageFormat]::Png); $b.Dispose() }
"frames $i"
& "$PSScriptRoot\flick.ps1" -Prefix $Prefix -N $i
