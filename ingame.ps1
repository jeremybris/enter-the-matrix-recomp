# Starts a hidden test copy and drives it from boot through Load -> saved game
# -> level select into the first level, then reports the frame rate.
#   .\ingame.ps1 [-Name tag]      leaves the copy running; stop with .\live.ps1 stop
param([string]$Name = 'ingame')
$etm = $PSScriptRoot
& "$etm\live.ps1" start
Start-Sleep -Seconds 27
& "$etm\live.ps1" press start:300; Start-Sleep 5      # title -> main menu
& "$etm\live.ps1" press a:300;     Start-Sleep 6      # Load -> memory device
& "$etm\live.ps1" press a:300;     Start-Sleep 5      # device -> saved game
& "$etm\live.ps1" press a:300;     Start-Sleep 8      # saved game -> level select
& "$etm\live.ps1" press a:300                         # level -> load
$sw = [Diagnostics.Stopwatch]::StartNew()
Start-Sleep 20
& "$etm\live.ps1" snap "${Name}_a" | Out-Null
Start-Sleep 15
& "$etm\live.ps1" snap "${Name}_b"
& "$etm\live.ps1" fps
& "$etm\live.ps1" fps
