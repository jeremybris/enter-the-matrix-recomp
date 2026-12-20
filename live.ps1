# Interactive driving of the game from a script or an agent.
#   .\live.ps1 start              launch (hidden window), logs live_out/err.txt
#   .\live.ps1 press start:400    append a pad press (button[+button][:hold ms])
#   .\live.ps1 snap  name         capture the next complete frame -> shots\name.png
#   .\live.ps1 stop
param([string]$Cmd = 'start', [string]$Arg = '')
$etm = $PSScriptRoot
$shots = Join-Path $etm 'shots'
$padfile = Join-Path $etm 'live_pad.txt'
$trigger = Join-Path $shots 'live.trigger'
$pidfile = Join-Path $etm 'live.pid'
switch ($Cmd) {
  'start' {
    . (Join-Path $etm 'env.ps1')
    Remove-Item Env:RECOMP_WATCHDOG_SECS -ErrorAction SilentlyContinue
    Remove-Item Env:RECOMP_PAD_SCRIPT -ErrorAction SilentlyContinue
    if (-not $env:RECOMP_MUTE) { $env:RECOMP_MUTE = '1' }
    [IO.File]::WriteAllText($padfile, '')
    if (Test-Path $trigger) { [IO.File]::Delete($trigger) }
    $env:RECOMP_PAD_LIVE = $padfile
    $env:RECOMP_USB_STATS = '1'
    $env:RECOMP_FB_DUMP = Join-Path $shots 'live_'
    $env:RECOMP_FB_DUMP_FLIPS = $trigger
    $env:RECOMP_PB_REPORT_MS = '600000'
    # LIVE_EXE / LIVE_GAME: another program and game folder, e.g. the first release:
    #   $env:LIVE_EXE='build_rev0\etm_rev0.exe'; $env:LIVE_GAME='..\game_files_rev0'
    $exe = Join-Path $etm $(if ($env:LIVE_EXE) { $env:LIVE_EXE } else { 'build\etm.exe' })
    $more = @{}
    if ($env:LIVE_GAME) { $more.ArgumentList = '--game=' + (Resolve-Path (Join-Path $etm $env:LIVE_GAME)).Path }
    $p = Start-Process -FilePath $exe -WorkingDirectory $etm @more `
        -RedirectStandardOutput (Join-Path $etm 'live_out.txt') `
        -RedirectStandardError (Join-Path $etm 'live_err.txt') -PassThru -WindowStyle Hidden
    [IO.File]::WriteAllText($pidfile, "$($p.Id)")
    "started pid $($p.Id)"
  }
  'press' {
    [IO.File]::AppendAllText($padfile, "$Arg`n")
    "pressed $Arg"
  }
  'snap' {
    $t0 = Get-Date
    [IO.File]::WriteAllText($trigger, 'x')
    $new = $null
    for ($i = 0; $i -lt 100 -and -not $new; $i++) {
      Start-Sleep -Milliseconds 100
      $new = Get-ChildItem (Join-Path $shots 'live_*.bmp') -ErrorAction SilentlyContinue |
             Where-Object { $_.LastWriteTime -gt $t0 } | Sort-Object LastWriteTime | Select-Object -First 1
    }
    [IO.File]::Delete($trigger)
    if (-not $new) { 'no frame captured'; return }
    Start-Sleep -Milliseconds 400
    Add-Type -AssemblyName System.Drawing
    $b = [System.Drawing.Image]::FromFile($new.FullName)
    $out = Join-Path $shots "$Arg.png"
    $b.Save($out, [System.Drawing.Imaging.ImageFormat]::Png); $b.Dispose()
    "saved $out"
  }
  'fps' {
    # frames presented over 5 s, counted by dumping them (so a little pessimistic)
    $t0 = Get-Date
    [IO.File]::WriteAllText($trigger, 'x'); Start-Sleep -Seconds 5; [IO.File]::Delete($trigger); Start-Sleep -Milliseconds 400
    $n = @(Get-ChildItem (Join-Path $shots 'live_*.bmp') -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt $t0 }).Count
    "$([math]::Round($n / 5.0, 1)) fps"
  }
  'stop' {
    $id = [int](Get-Content $pidfile)
    Stop-Process -Id $id -Force -ErrorAction SilentlyContinue
    "stopped $id"
  }
}
