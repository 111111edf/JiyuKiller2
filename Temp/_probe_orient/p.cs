using System;
using System.Drawing;
using System.Runtime.InteropServices;
public class Probe {
  [StructLayout(LayoutKind.Sequential)]
  public struct BITMAP { public int bmType; public int bmWidth; public int bmHeight; public int bmWidthBytes; public ushort bmPlanes; public ushort bmBitsPixel; public IntPtr bmBits; }
  [DllImport("gdi32.dll")] public static extern int GetObject(IntPtr h, int sz, ref BITMAP bm);
  [DllImport("gdi32.dll")] public static extern bool DeleteObject(IntPtr h);
  public static void Main() {
    using (Bitmap bmp = new Bitmap(4,4,System.Drawing.Imaging.PixelFormat.Format32bppArgb)) {
      using (Graphics g = Graphics.FromImage(bmp)) {
        g.Clear(Color.Red);
        g.FillRectangle(Brushes.Blue, 0, 0, 4, 1);
      }
      IntPtr hb = bmp.GetHbitmap(Color.FromArgb(0,0,0,0));
      BITMAP bm = new BITMAP();
      GetObject(hb, Marshal.SizeOf(typeof(BITMAP)), ref bm);
      byte[] px = new byte[16];
      Marshal.Copy(bm.bmBits, px, 0, 16);
      Console.WriteLine(string.Format("w={0} h={1} bpp={2} firstrow B{3} G{4} R{5} A{6} lastrow B{7} G{8} R{9} A{10}",
        bm.bmWidth, bm.bmHeight, bm.bmBitsPixel, px[0],px[1],px[2],px[3], px[12],px[13],px[14],px[15]));
      DeleteObject(hb);
    }
  }
}
