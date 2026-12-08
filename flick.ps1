# Flicker finder: over shots\<Prefix>_1..N.png, per pixel max-min brightness.
#   .\flick.ps1 -Prefix F0 -N 8   -> shots\<Prefix>_flick.png (white = changed a lot), prints counts
param([string]$Prefix = 'F0', [int]$N = 8, [int]$Thresh = 40)
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public class Flick {
  public static byte[] Lum(string path, out int w, out int h) {
    using (Bitmap b = new Bitmap(path)) {
      w = b.Width; h = b.Height;
      BitmapData d = b.LockBits(new Rectangle(0,0,w,h), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
      byte[] raw = new byte[d.Stride*h]; Marshal.Copy(d.Scan0, raw, 0, raw.Length); b.UnlockBits(d);
      byte[] l = new byte[w*h];
      for (int y=0;y<h;y++) for (int x=0;x<w;x++) { int o=y*d.Stride+x*4; l[y*w+x]=(byte)((raw[o]+raw[o+1]*2+raw[o+2])/4); }
      return l; } }
  public static string Run(string[] paths, string outp, int thresh) {
    int w,h; byte[] mn=null,mx=null; string per="";
    byte[] prev=null;
    foreach (string p in paths) { byte[] l=Lum(p,out w,out h);
      if (mn==null){mn=(byte[])l.Clone();mx=(byte[])l.Clone();}
      else { int c=0; for(int i=0;i<l.Length;i++){ if(l[i]<mn[i])mn[i]=l[i]; if(l[i]>mx[i])mx[i]=l[i]; if(Math.Abs(l[i]-prev[i])>thresh)c++; } per+=c+" "; }
      prev=l; }
    Lum(paths[0],out w,out h);
    using (Bitmap o=new Bitmap(w,h,PixelFormat.Format24bppRgb)) { int tot=0;
      for(int y=0;y<h;y++) for(int x=0;x<w;x++){ int v=mx[y*w+x]-mn[y*w+x]; if(v>thresh)tot++; int g=Math.Min(255,v*3); o.SetPixel(x,y,Color.FromArgb(g,g,g)); }
      o.Save(outp, ImageFormat.Png); return "changed pixels "+tot+" of "+(w*h)+"; per step: "+per; } }
}
'@
$paths = 1..$N | ForEach-Object { Join-Path $PSScriptRoot "shots\${Prefix}_$_.png" }
[Flick]::Run($paths, (Join-Path $PSScriptRoot "shots\${Prefix}_flick.png"), $Thresh)
