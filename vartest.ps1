# Runs level one once per -Vars entry "NAME=VALUE" (an environment variable for
# that run; "none" for a plain run) and prints the column region's brightness
# per frame. Steady 11 = right scene and no flicker.
param([string[]]$Vars = @("none"), [int]$Settle = 8, [int]$Ms = 3000)
$etm = $PSScriptRoot
$k = 0
foreach ($v in $Vars) {
    $k++
    $name = $null
    if ($v -ne 'none') { $name, $val = $v -split '=', 2; Set-Item "env:$name" $val }
    & "$etm\ingame.ps1" -Name "vt$k" | Select-Object -Last 1
    Start-Sleep $Settle
    $f = @(& "$etm\burst.ps1" -Prefix "VT$k" -Ms $Ms)[0]
    $n = [int]($f -replace '\D', '')
    "== $v : $f"
    & "$etm\alt.ps1" -Prefix "VT$k" -N $n -X0 620 -X1 685 -Y0 130 -Y1 245
    & "$etm\live.ps1" stop | Out-Null
    if ($name) { Remove-Item "env:$name" }
}
