# Launches etm.exe the way a double-click does (from build\, no settings) and
# captures what its WINDOW shows at the given times -> shots\<Name>_<t>.png
param([string]$Name = 'win', [int[]]$At = @(22, 50), [switch]$Mute, [string[]]$Set = @())
$etm = $PSScriptRoot
Get-ChildItem Env:RECOMP_* | ForEach-Object { Remove-Item "Env:$($_.Name)" }
if ($Mute) { $env:RECOMP_MUTE = '1' }
foreach ($kv in $Set) { $k, $v = $kv -split '=', 2; Set-Item -Path "Env:$k" -Value $v }
$p = Start-Process -FilePath (Join-Path $etm 'build\etm.exe') -WorkingDirectory (Join-Path $etm 'build') `
    -RedirectStandardOutput (Join-Path $etm 'dc_out.txt') -RedirectStandardError (Join-Path $etm 'dc_err.txt') -PassThru
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public class WinCap { [StructLayout(LayoutKind.Sequential)] public struct R { public int l,t,r,b; }
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); }
'@
[WinCap]::SetProcessDPIAware() | Out-Null
foreach ($t in ($At | Sort-Object)) {
    while (((Get-Date) - $p.StartTime).TotalSeconds -lt $t -and -not $p.HasExited) { Start-Sleep -Milliseconds 300 }
    if ($p.HasExited) { "exited early with code $($p.ExitCode)"; break }
    $q = Get-Process -Id $p.Id; $h = $q.MainWindowHandle
    $r = New-Object WinCap+R; [WinCap]::GetWindowRect($h, [ref]$r) | Out-Null
    $w = $r.r - $r.l; $hh = $r.b - $r.t
    $bmp = New-Object System.Drawing.Bitmap $w, $hh
    $g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
    [WinCap]::PrintWindow($h, $dc, 2) | Out-Null
    $g.ReleaseHdc($dc); $g.Dispose()
    $out = Join-Path $etm "shots\${Name}_$t.png"
    $bmp.Save($out, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
    "t=$t '$($q.MainWindowTitle)' ${w}x${hh} -> $out"
}
if (-not $p.HasExited) { $p.Kill() }
