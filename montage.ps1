# Crops the same rectangle from several frames and lays them side by side, enlarged.
#   .\montage.ps1 -Prefix FB -Frames 30,31,32,33 -X 640 -Y 100 -W 180 -H 180 -Zoom 2 -Out m.png
param([string]$Prefix, [int[]]$Frames, [int]$X, [int]$Y, [int]$W, [int]$H, [int]$Zoom = 2, [string]$Out = 'montage.png', [int]$Cols = 4)
Add-Type -AssemblyName System.Drawing
$rows = [math]::Ceiling($Frames.Count / $Cols)
$o = New-Object System.Drawing.Bitmap (($W * $Zoom + 4) * $Cols), (($H * $Zoom + 4) * $rows)
$g = [System.Drawing.Graphics]::FromImage($o)
$g.InterpolationMode = 'NearestNeighbor'; $g.PixelOffsetMode = 'Half'
for ($i = 0; $i -lt $Frames.Count; $i++) {
    $b = [System.Drawing.Image]::FromFile((Join-Path $PSScriptRoot "shots\${Prefix}_$($Frames[$i]).png"))
    $dst = New-Object System.Drawing.Rectangle (($i % $Cols) * ($W * $Zoom + 4)), ([math]::Floor($i / $Cols) * ($H * $Zoom + 4)), ($W * $Zoom), ($H * $Zoom)
    $src = New-Object System.Drawing.Rectangle $X, $Y, $W, $H
    $g.DrawImage($b, $dst, $src, 'Pixel'); $b.Dispose()
}
$g.Dispose(); $o.Save((Join-Path $PSScriptRoot "shots\$Out"), [System.Drawing.Imaging.ImageFormat]::Png); $o.Dispose()
"saved shots\$Out"
