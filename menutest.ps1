# Launches etm.exe like a double-click (visible window, from build\), drives the
# pad through a list of steps and captures the WINDOW (so host overlays show).
#   .\menutest.ps1 -Name T -Steps 'wait:44','start:300','wait:5','snap:menu'
# Steps: wait:<s> | snap:<tag> | <pad press as live.ps1 takes it, e.g. down:200>
param([string]$Name = 'mt', [string[]]$Steps = @(), [string[]]$Set = @(), [switch]$Keep)
$etm = $PSScriptRoot
$padfile = Join-Path $etm 'live_pad.txt'
Get-ChildItem Env:RECOMP_* | ForEach-Object { Remove-Item "Env:$($_.Name)" }
$env:RECOMP_MUTE = '1'
$env:RECOMP_PAD_LIVE = $padfile
foreach ($kv in $Set) { $k, $v = $kv -split '=', 2; Set-Item -Path "Env:$k" -Value $v }
[IO.File]::WriteAllText($padfile, '')
$p = Start-Process -FilePath (Join-Path $etm 'build\etm.exe') -WorkingDirectory (Join-Path $etm 'build') `
    -RedirectStandardOutput (Join-Path $etm 'dc_out.txt') -RedirectStandardError (Join-Path $etm 'dc_err.txt') -PassThru
[IO.File]::WriteAllText((Join-Path $etm 'live.pid'), "$($p.Id)")
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public class WinCap2 { [StructLayout(LayoutKind.Sequential)] public struct R { public int l,t,r,b; }
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out R r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); }
'@
[WinCap2]::SetProcessDPIAware() | Out-Null
foreach ($s in $Steps) {
    if ($p.HasExited) { "exited early with code $($p.ExitCode)"; break }
    $k, $v = $s -split ':', 2
    if ($k -eq 'wait') { Start-Sleep -Milliseconds ([int]([double]$v * 1000)) }
    elseif ($k -eq 'snap') {
        $q = Get-Process -Id $p.Id; $h = $q.MainWindowHandle
        $r = New-Object WinCap2+R; [WinCap2]::GetClientRect($h, [ref]$r) | Out-Null
        $bmp = New-Object System.Drawing.Bitmap $r.r, $r.b
        $g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
        [WinCap2]::PrintWindow($h, $dc, 3) | Out-Null      # client only, full content
        $g.ReleaseHdc($dc); $g.Dispose()
        $out = Join-Path $etm "shots\${Name}_$v.png"
        $bmp.Save($out, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
        "snap $v '$($q.MainWindowTitle)' $($r.r)x$($r.b)"
    } elseif ($k -eq 'burst') {                    # burst:<n> -> <Name>_1..n.png, back to back
        $q = Get-Process -Id $p.Id; $h = $q.MainWindowHandle
        $r = New-Object WinCap2+R; [WinCap2]::GetClientRect($h, [ref]$r) | Out-Null
        $bm = @(); $sw = [Diagnostics.Stopwatch]::StartNew()
        for ($i = 1; $i -le [int]$v; $i++) {
            $bmp = New-Object System.Drawing.Bitmap $r.r, $r.b
            $g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
            [WinCap2]::PrintWindow($h, $dc, 3) | Out-Null
            $g.ReleaseHdc($dc); $g.Dispose(); $bm += $bmp
        }
        "burst $v in $($sw.ElapsedMilliseconds) ms '$($q.MainWindowTitle)'"
        for ($i = 0; $i -lt $bm.Count; $i++) {
            $bm[$i].Save((Join-Path $etm "shots\${Name}_$($i + 1).png"), [System.Drawing.Imaging.ImageFormat]::Png); $bm[$i].Dispose()
        }
    } elseif ($k -eq 'f1') { [WinCap2]::PostMessage((Get-Process -Id $p.Id).MainWindowHandle, 0x100, [IntPtr]0x70, [IntPtr]1) | Out-Null; Start-Sleep -Milliseconds 700   # f1:0 -> the F1 key
    } elseif ($k -eq 'pad') { [IO.File]::AppendAllText($padfile, "$v`n") }   # pad:<press>, no wait
    else { [IO.File]::AppendAllText($padfile, "$s`n"); Start-Sleep -Milliseconds 700 }
}
if (-not $Keep -and -not $p.HasExited) { $p.Kill() }
