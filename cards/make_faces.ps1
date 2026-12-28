# Draws the 52 card faces and the back on one picture, from the card sheet in your own copy of the game.
#   make_faces.ps1 <sheet.png> <out.png>
param([string]$Sheet, [string]$Out)
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing; using System.Drawing.Drawing2D; using System.Drawing.Imaging;
public static class Faces {
  const int CW = 256, CH = 292, W = 208, H = 291;  // a cell, and the card in it (63.5 x 88.9 mm)
  static readonly int[] rankX = {15,48,77,108,143,176,209,240,276,318,357,396,435};
  // spade, heart, diamond, club
  static readonly Rectangle[] suit = {new Rectangle(233,120,32,38), new Rectangle(232,215,33,36), new Rectangle(235,76,28,36), new Rectangle(233,170,32,39)};
  static Bitmap sheet;
  static void Put(Graphics g, Rectangle from, float cx, float cy, float h, bool flip) {
    float w = h * from.Width / from.Height;
    GraphicsState s = g.Save();
    g.TranslateTransform(cx, cy);
    if (flip) g.RotateTransform(180);
    g.DrawImage(sheet, new RectangleF(-w/2, -h/2, w, h), from, GraphicsUnit.Pixel);
    g.Restore(s);
  }
  static float[][] Pips(int n) {
    float l=0.29f,c=0.5f,r=0.71f; float t=0.17f,b=0.83f,m=0.5f,u=0.39f,d=0.61f;
    switch(n){
      case 2: return new[]{new[]{c,t},new[]{c,b}};
      case 3: return new[]{new[]{c,t},new[]{c,m},new[]{c,b}};
      case 4: return new[]{new[]{l,t},new[]{r,t},new[]{l,b},new[]{r,b}};
      case 5: return new[]{new[]{l,t},new[]{r,t},new[]{c,m},new[]{l,b},new[]{r,b}};
      case 6: return new[]{new[]{l,t},new[]{r,t},new[]{l,m},new[]{r,m},new[]{l,b},new[]{r,b}};
      case 7: return new[]{new[]{l,t},new[]{r,t},new[]{c,0.335f},new[]{l,m},new[]{r,m},new[]{l,b},new[]{r,b}};
      case 8: return new[]{new[]{l,t},new[]{r,t},new[]{c,0.335f},new[]{l,m},new[]{r,m},new[]{c,0.665f},new[]{l,b},new[]{r,b}};
      case 9: return new[]{new[]{l,t},new[]{r,t},new[]{l,u},new[]{r,u},new[]{c,m},new[]{l,d},new[]{r,d},new[]{l,b},new[]{r,b}};
      default: return new[]{new[]{l,t},new[]{r,t},new[]{c,0.28f},new[]{l,u},new[]{r,u},new[]{l,d},new[]{r,d},new[]{c,0.72f},new[]{l,b},new[]{r,b}};
    }
  }
  static void Card(Graphics g, int s, int rank) {
    bool red = s == 1 || s == 2;
    var index = new Rectangle(rankX[rank-1]-15, red ? 0 : 36, 30, 35);
    for (int k = 0; k < 2; k++) {
      GraphicsState st = g.Save();
      if (k == 1) { g.TranslateTransform(W, H); g.RotateTransform(180); }
      Put(g, index, 22, 27, 36, false);
      Put(g, suit[s], 22, 60, 25, false);
      g.Restore(st);
    }
    if (rank == 1) { if (s == 0) Put(g, new Rectangle(2,163,65,92), W/2f, H/2f, 170, false); else Put(g, suit[s], W/2f, H/2f, 84, false); }
    else if (rank <= 10) foreach (var p in Pips(rank)) Put(g, suit[s], p[0]*W, p[1]*H, 44, p[1] > 0.5f);
    else {
      var art = rank == 13 ? new Rectangle(5,76,107,85) : rank == 11 ? new Rectangle(120,76,106,85) : new Rectangle(100,166,109,88);
      float w = 122, h = 100; float x = (W-w)/2;
      for (int k = 0; k < 2; k++) {
        GraphicsState st = g.Save();
        if (k == 1) { g.TranslateTransform(W, H); g.RotateTransform(180); }
        g.DrawImage(sheet, new RectangleF(x, H/2f-h, w, h), art, GraphicsUnit.Pixel);
        Put(g, suit[s], x+15, 58, 22, false);
        g.Restore(st);
      }
      using (var pen = new Pen(Color.FromArgb(58,72,130), 1.6f)) { g.DrawRectangle(pen, x-3, H/2f-h-4, w+6, 2*h+8); g.DrawLine(pen, x-3, H/2f, x+w+3, H/2f); }
    }
  }
  public static void Make(string sheetPath, string outPath) {
    sheet = new Bitmap(sheetPath);
    for (int y = 176; y < 218; y++) for (int x = 54; x < 90; x++) if (x > 66 || y < 200) sheet.SetPixel(x, y, Color.Transparent);  // an ornament that touches the ace
    using (var b = new Bitmap(2048, 2048, PixelFormat.Format32bppArgb)) {
      using (var g = Graphics.FromImage(b)) {
        g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.PixelOffsetMode = PixelOffsetMode.HighQuality; g.SmoothingMode = SmoothingMode.AntiAlias;
        g.Clear(Color.FromArgb(255, 244, 242, 236));
        for (int i = 0; i <= 52; i++) {
          GraphicsState st = g.Save();
          g.SetClip(new Rectangle((i%8)*CW, (i/8)*CH, CW, CH));
          g.TranslateTransform((i%8)*CW, (i/8)*CH);
          if (i < 52) Card(g, i/13, i%13+1);
          else g.DrawImage(sheet, new RectangleF(0,0,W,H), new RectangleF(267.5f,75.5f,130,179), GraphicsUnit.Pixel);
          g.Restore(st);
        }
      }
      // The picture must be solid: no see-through pixel anywhere.
      var all = new Rectangle(0,0,2048,2048); var d = b.LockBits(all, ImageLockMode.ReadWrite, PixelFormat.Format32bppArgb);
      var px = new byte[d.Stride*2048]; System.Runtime.InteropServices.Marshal.Copy(d.Scan0, px, 0, px.Length);
      for (int i = 3; i < px.Length; i += 4) px[i] = 255;
      System.Runtime.InteropServices.Marshal.Copy(px, 0, d.Scan0, px.Length); b.UnlockBits(d);
      b.Save(outPath, ImageFormat.Png);
    }
  }
}
'@
[Faces]::Make($Sheet, $Out)
