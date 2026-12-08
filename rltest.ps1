# Runs etm.exe the way a launcher does, from a copy in <root>\rltest, and prints
# what it printed and its exit code.
#   .\rltest.ps1 -ArgList '--prepare','--game=C:\path\game.iso'
#   .\rltest.ps1 -ArgList '--game=C:\path\game.iso' -Seconds 30      (plays, then is stopped)
param([string[]]$ArgList = @(), [int]$Seconds = 0, [switch]$Fresh)
$etm = $PSScriptRoot
$inst = Join-Path (Split-Path -Parent $etm) 'rltest'
$data = Join-Path $inst 'recompdata'
if ($Fresh -and (Test-Path $inst)) { Remove-Item -Recurse -Force $inst }
New-Item -ItemType Directory -Force $data | Out-Null
Copy-Item (Join-Path $etm 'build\etm.exe') $inst -Force
Copy-Item (Join-Path $etm 'recomplauncher.json') $inst -Force -ErrorAction SilentlyContinue
Get-ChildItem Env:RECOMP_* | ForEach-Object { Remove-Item "Env:$($_.Name)" }
$env:RECOMPLAUNCHER = '1'; $env:RECOMPLAUNCHER_DATA = $data; $env:RECOMP_MUTE = '1'
$out = Join-Path $inst 'out.txt'; $err = Join-Path $inst 'err.txt'
$sw = [Diagnostics.Stopwatch]::StartNew()
$quoted = $ArgList | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }
$sp = @{ FilePath = (Join-Path $inst 'etm.exe'); WorkingDirectory = $inst; PassThru = $true
         RedirectStandardOutput = $out; RedirectStandardError = $err; WindowStyle = 'Hidden' }
if ($quoted) { $sp.ArgumentList = $quoted }
$p = Start-Process @sp
$null = $p.Handle   # so ExitCode is kept
if ($Seconds -gt 0) {
    if (-not $p.WaitForExit($Seconds * 1000)) { $p.Kill(); "still running after ${Seconds}s: stopped" } else { "exit code $($p.ExitCode)" }
} else { $p.WaitForExit(); "exit code $($p.ExitCode) after $([int]$sw.Elapsed.TotalSeconds)s" }
$lines = @(Get-Content $out -ErrorAction SilentlyContinue)
if ($lines.Count -gt 12) { $lines[0..3]; "... $($lines.Count - 8) more lines ..."; $lines[-4..-1] } else { $lines }
Remove-Item Env:RECOMPLAUNCHER, Env:RECOMPLAUNCHER_DATA, Env:RECOMP_MUTE
