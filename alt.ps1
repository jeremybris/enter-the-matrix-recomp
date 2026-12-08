# Frame-to-frame alternation: mean brightness of a region per frame over
# shots\<Prefix>_1..N.png, and how strongly it zig-zags.
#   .\alt.ps1 -Prefix FD -N 127 [-X0 860 -X1 960 -Y0 0 -Y1 300]
param([string]$Prefix, [int]$N, [int]$X0 = 860, [int]$X1 = 960, [int]$Y0 = 0, [int]$Y1 = 300)
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public class AltM {
  public static double Mean(string path, int x0, int x1, int y0, int y1) {
    using (Bitmap b = new Bitmap(path)) {
      int w=b.Width,h=b.Height; if(x1>w)x1=w; if(y1>h)y1=h;
      BitmapData d=b.LockBits(new Rectangle(0,0,w,h),ImageLockMode.ReadOnly,PixelFormat.Format32bppArgb);
      byte[] raw=new byte[d.Stride*h]; Marshal.Copy(d.Scan0,raw,0,raw.Length); b.UnlockBits(d);
      long s=0; for(int y=y0;y<y1;y++) for(int x=x0;x<x1;x++){int o=y*d.Stride+x*4; s+=raw[o]+raw[o+1]*2+raw[o+2];}
      return s/4.0/((x1-x0)*(y1-y0)); } }
}
'@
$m = 1..$N | ForEach-Object { [AltM]::Mean((Join-Path $PSScriptRoot "shots\${Prefix}_$_.png"), $X0, $X1, $Y0, $Y1) }
$zig = 0; $big = 0
for ($i = 2; $i -lt $m.Count; $i++) {
    $a = $m[$i - 1] - $m[$i - 2]; $b = $m[$i] - $m[$i - 1]
    if ($a * $b -lt 0 -and [math]::Abs($a) -gt 1.5 -and [math]::Abs($b) -gt 1.5) { $zig++ }
    if ([math]::Abs($b) -gt 4) { $big++ }
}
"zigzags $zig, big jumps $big of $($m.Count)"
($m | ForEach-Object { [math]::Round($_) }) -join ' '
