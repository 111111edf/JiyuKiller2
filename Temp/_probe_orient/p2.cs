using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
public class Probe {
  [StructLayout(LayoutKind.Sequential)]
  public struct BITMAP { public int bmType; public int bmWidth; public int bmHeight; public int bmWidthBytes; public ushort bmPlanes; public ushort bmBitsPixel; public IntPtr bmBits; }
  [DllImport("gdi32.dll")] public static extern int GetObject(IntPtr h, int sz, ref BITMAP bm);
  [DllImport("gdi32.dll")] public static extern bool DeleteObject(IntPtr h);
  public static void Main() {
    Bitmap bmp = new Bitmap(4,4,PixelFormat.Format32bppArgb);
    BitmapData d = bmp.LockBits(new Rectangle(0,0,4,4), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
    byte[] data = new byte[d.Stride*4];
    for (int x=0;x<4;x++) { data[x*4+0]=255; data[x*4+1]=0; data[x*4+2]=0; data[x*4+3]=255; }       // row0 = blue
    for (int x=0;x<4;x++) { int o=d.Stride*3+x*4; data[o+0]=0; data[o+1]=255; data[o+2]=0; data[o+3]=255; } // row3 = green
    Marshal.Copy(data,0,d.Scan0,data.Length);
    bmp.UnlockBits(d);
    IntPtr hb = bmp.GetHbitmap(Color.FromArgb(0,0,0,0));
    BITMAP bm = new BITMAP();
    GetObject(hb, Marshal.SizeOf(typeof(BITMAP)), ref bm);
    byte[] px = new byte[64];
    Marshal.Copy(bm.bmBits, px, 0, 64);
    Console.WriteLine("w="+bm.bmWidth+" h="+bm.bmHeight+" bpp="+bm.bmBitsPixel+" widthBytes="+bm.bmWidthBytes);
    for (int r=0;r<4;r++) Console.WriteLine("memrow"+r+": B"+px[r*bm.bmWidthBytes+0]+" G"+px[r*bm.bmWidthBytes+1]+" R"+px[r*bm.bmWidthBytes+2]+" A"+px[r*bm.bmWidthBytes+3]);
    DeleteObject(hb);
  }
}
