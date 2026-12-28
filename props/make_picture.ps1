# One picture for all casino furniture: wood, felts, slot glass, reel symbols, roulette numbers and plain colours.
#   make_picture.ps1 <folder with the models' own pictures> <colours.txt> <out.png>
# <kind>: furniture (everything that moves, and the machines), tables (roulette) or cards (blackjack)
param([string]$In, [string]$Colours, [string]$Out, [string]$Kind = "furniture")
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Collections.Generic; using System.Drawing; using System.Drawing.Drawing2D; using System.Drawing.Text; using System.Drawing.Imaging; using System.IO;
public static class Furniture {
  static readonly int[] red = {1,3,5,7,9,12,14,16,18,19,21,23,25,27,30,32,34,36};
  static readonly int[] wheel = {0,32,15,19,4,21,2,25,17,34,6,27,13,36,11,30,8,23,10,5,24,16,33,1,20,14,31,9,22,18,29,7,28,12,35,3,26};
  static readonly Color R = Color.FromArgb(176,24,34), K = Color.FromArgb(24,24,28), G = Color.FromArgb(18,104,60), Felt = Color.FromArgb(14,84,52), Line = Color.FromArgb(236,230,212);
  static bool IsRed(int n) { return Array.IndexOf(red, n) >= 0; }
  static void Text(Graphics g, string s, RectangleF r, float size, Color c, float turn = 0) {
    GraphicsState st = g.Save(); g.TranslateTransform(r.X+r.Width/2, r.Y+r.Height/2); g.RotateTransform(turn);
    using (var f = new Font("Cambria", size, FontStyle.Bold, GraphicsUnit.Pixel)) using (var b = new SolidBrush(c)) using (var a = new StringFormat{Alignment=StringAlignment.Center, LineAlignment=StringAlignment.Center}) g.DrawString(s, f, b, 0, size*0.06f, a);
    g.Restore(st);
  }
  static void Box(Graphics g, RectangleF r, Color c, string s, float size, float turn = 0) {
    using (var b = new SolidBrush(c)) g.FillRectangle(b, r); using (var p = new Pen(Line, 3)) g.DrawRectangle(p, r.X, r.Y, r.Width, r.Height); Text(g, s, r, size, Line, turn);
  }
  // 1024 x 672: the layout as the player sees it. The same board as in games.h: zero at the left, 3 on top.
  static void Board(Graphics g) {
    using (var b = new SolidBrush(Felt)) g.FillRectangle(b, 0, 0, 1024, 672);
    float x0 = 100, y0 = 96, w = 72, h = 96;
    Box(g, new RectangleF(x0-72, y0, 72, h*3), G, "0", 54, -90);
    for (int n = 1; n <= 36; n++) Box(g, new RectangleF(x0+w*((n-1)/3), y0+h*(2-(n-1)%3), w, h), IsRed(n)?R:K, n.ToString(), 44);
    string[] d = {"1st 12","2nd 12","3rd 12"}; for (int i=0;i<3;i++) Box(g, new RectangleF(x0+w*4*i, y0+h*3, w*4, h), Felt, d[i], 40);
    string[] o = {"1-18","EVEN","RED","BLACK","ODD","19-36"}; Color[] c = {Felt,Felt,R,K,Felt,Felt};
    for (int i=0;i<6;i++) Box(g, new RectangleF(x0+w*2*i, y0+h*4, w*2, h), c[i], o[i], 34);
  }
  // The numbers of the wheel in its own order, 13 in a row, upright. shapes.py lays them round the wheel.
  static void Ring(Graphics g) {
    for (int i=0;i<39;i++) { float w = 1536f/13, h = 512f/3, x = i%13*w, y = i/13*h; int n = i<37 ? wheel[i] : 0;
      using (var b = new SolidBrush(n==0?G:IsRed(n)?R:K)) g.FillRectangle(b, x, y, w+1, h+1);
      using (var b = new SolidBrush(Color.FromArgb(206,164,84))) { g.FillRectangle(b, x, y, 4, h); g.FillRectangle(b, x+w-4, y, 4, h); g.FillRectangle(b, x, y, w, 7); g.FillRectangle(b, x, y+h-7, w, 7); }
      Text(g, n.ToString(), new RectangleF(x, y, w, h), 78, Color.White); }
  }
  // The blackjack felt in 1024 x 1024 units, as large as the picture allows
  static void Felt21(Graphics g) {
    g.Clear(Color.FromArgb(12,58,112)); Color W = Color.FromArgb(240,234,216), Y = Color.FromArgb(232,188,92);
    using (var p = new Pen(W, 6)) { g.DrawRectangle(p, 450, 200, 125, 84); g.DrawArc(p, 512-500, -480, 1000, 1110, 30, 120); }
    using (var p = new Pen(Y, 5)) g.DrawArc(p, 512-330, -160, 660, 660, 28, 124);
    float[,] at = {{140,466},{227,600},{357,689},{513,721},{669,689},{799,598},{885,464}};
    for (int i=0;i<7;i++) using (var p = new Pen(W, 5)) using (var q = new Pen(Y, 4)) { g.DrawEllipse(p, at[i,0]-46, at[i,1]-46, 92, 92); g.DrawEllipse(q, at[i,0]-36, at[i,1]-36, 72, 72); }
    Action<string,float,float,Color> round = (t, r, size, c) => { using (var f = new Font("Cambria", size, FontStyle.Bold, GraphicsUnit.Pixel)) using (var b = new SolidBrush(c)) using (var a = new StringFormat(StringFormat.GenericTypographic){Alignment=StringAlignment.Center, LineAlignment=StringAlignment.Center}) {
      float step = size*0.68f/r, from = -step*(t.Length-1)/2; for (int i=0;i<t.Length;i++) { double w = from+step*i; GraphicsState st = g.Save(); g.TranslateTransform(512+r*(float)Math.Sin(w), 170+r*(float)Math.Cos(w)); g.RotateTransform((float)(-w*180/Math.PI)); g.DrawString(t[i].ToString(), f, b, 0, 0, a); g.Restore(st); } } };
    round("BLACKJACK PAYS 3 TO 2", 288, 38, Y); round("DEALER STANDS ON 17", 232, 24, W);
  }
  public static void MakeTable(string dir, string colours, string outPath, string kind) {
    using (var b = new Bitmap(2048, 2048, PixelFormat.Format32bppArgb)) {
      using (var g = Graphics.FromImage(b)) {
        g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.PixelOffsetMode = PixelOffsetMode.HighQuality; g.SmoothingMode = SmoothingMode.AntiAlias; g.TextRenderingHint = TextRenderingHint.AntiAlias;
        g.Clear(Color.FromArgb(40,40,44)); GraphicsState st = g.Save(); g.SetClip(new Rectangle(0,0,2048,1344));
        if (kind == "tables") { g.ScaleTransform(2, 2); Board(g); } else { g.ScaleTransform(2, 1.3125f); Felt21(g); }
        g.Restore(st);
        using (var m = Image.FromFile(Path.Combine(dir, "wood.jpg"))) using (var ia = new ImageAttributes()) { ia.SetWrapMode(WrapMode.TileFlipXY); g.DrawImage(m, new Rectangle(0,1408,640,640), 0,0,m.Width,m.Height, GraphicsUnit.Pixel, ia); }
        Plain(g, colours);
      }
      Finish(b, outPath, 1344);
    }
  }
  static void Plain(Graphics g, string colours) { // squares of 64
    g.SmoothingMode = SmoothingMode.None; int k = 0;
    foreach (var line in File.ReadAllLines(colours)) { var c = line.Split(' '); if (c.Length < 3) continue; using (var s = new SolidBrush(Color.FromArgb(int.Parse(c[0]),int.Parse(c[1]),int.Parse(c[2])))) g.FillRectangle(s, 1024+(k%16)*64, 1408+(k/16)*64, 64, 64); k++; }
    if (k > 32) throw new Exception("too many colours for their place in the picture");
  }
  static void Finish(Bitmap b, string outPath, int cloth) { // the first CLOTH lines get the grain of felt
    var all = new Rectangle(0,0,2048,2048); var d = b.LockBits(all, ImageLockMode.ReadWrite, PixelFormat.Format32bppArgb); var rnd = new Random(5);
    var px = new byte[d.Stride*2048]; System.Runtime.InteropServices.Marshal.Copy(d.Scan0, px, 0, px.Length);
    for (int i=0;i<px.Length;i+=4) { px[i+3]=255; if (i < cloth*d.Stride) { int n = rnd.Next(-5,6); for (int k=0;k<3;k++) px[i+k]=(byte)Math.Max(0,Math.Min(255,px[i+k]+n)); } }
    System.Runtime.InteropServices.Marshal.Copy(px, 0, d.Scan0, px.Length); b.UnlockBits(d); b.Save(outPath, ImageFormat.Png);
  }
  static void Symbol(Graphics g, int s, float cx, float cy, float r) {
    Func<int,int,int,SolidBrush> B = (a,b,c) => new SolidBrush(Color.FromArgb(a,b,c));
    switch (s) {
      case 0: Text(g, "7", new RectangleF(cx-r,cy-r,2*r,2*r), r*2.2f, Color.FromArgb(205,22,36)); break;
      case 1: g.FillRectangle(B(26,26,32), cx-r*1.15f, cy-r*.48f, r*2.3f, r*.96f); Text(g, "BAR", new RectangleF(cx-r,cy-r*.5f,2*r,r), r*.8f, Color.FromArgb(244,196,80)); break;
      case 2: g.FillEllipse(B(150,100,14), cx-r*.2f, cy+r*.42f, r*.4f, r*.4f);
        g.FillPolygon(B(230,168,30), new[]{new PointF(cx-r*.9f,cy+r*.55f),new PointF(cx-r*.62f,cy+r*.2f),new PointF(cx-r*.5f,cy-r*.45f),new PointF(cx-r*.2f,cy-r*.85f),new PointF(cx+r*.2f,cy-r*.85f),new PointF(cx+r*.5f,cy-r*.45f),new PointF(cx+r*.62f,cy+r*.2f),new PointF(cx+r*.9f,cy+r*.55f)}); break;
      case 3: g.FillEllipse(B(108,42,146), cx-r*.7f, cy-r*.72f, r*1.4f, r*1.6f); g.FillEllipse(B(160,104,192), cx-r*.42f, cy-r*.45f, r*.3f, r*.5f); g.DrawLine(new Pen(Color.FromArgb(62,108,44), r*.14f), cx, cy-r*.65f, cx+r*.25f, cy-r); break;
      case 4: g.FillEllipse(B(240,138,28), cx-r*.85f, cy-r*.8f, r*1.7f, r*1.7f); g.FillEllipse(B(250,186,110), cx-r*.5f, cy-r*.5f, r*.35f, r*.35f); g.FillEllipse(B(62,140,44), cx, cy-r, r*.6f, r*.28f); break;
      default: var p = new Pen(Color.FromArgb(62,108,44), r*.11f); g.DrawLine(p, cx-r*.45f, cy+r*.3f, cx+r*.18f, cy-r*.9f); g.DrawLine(p, cx+r*.48f, cy+r*.4f, cx+r*.18f, cy-r*.9f);
        g.FillEllipse(B(196,22,42), cx-r*.9f, cy, r*.88f, r*.88f); g.FillEllipse(B(222,36,56), cx+r*.04f, cy+r*.1f, r*.88f, r*.88f); break;
    }
  }
  public static void Make(string dir, string colours, string outPath) {
    using (var b = new Bitmap(2048, 2048, PixelFormat.Format32bppArgb)) {
      using (var g = Graphics.FromImage(b)) {
        g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.PixelOffsetMode = PixelOffsetMode.HighQuality; g.SmoothingMode = SmoothingMode.AntiAlias; g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
        g.Clear(Color.FromArgb(40,40,44));
        // Places: the same numbers stand in build_props.py
        string[] name = {"wood","bj","topper","belly"}; Rectangle[] at = {new Rectangle(0,0,512,512), new Rectangle(512,0,1024,512), new Rectangle(0,1536,512,128), new Rectangle(0,1664,512,256)};
        for (int i=0;i<4;i++) using (var m = Image.FromFile(Path.Combine(dir, name[i]+".jpg"))) using (var ia = new ImageAttributes()) { ia.SetWrapMode(WrapMode.TileFlipXY); g.DrawImage(m, at[i], 0,0,m.Width,m.Height, GraphicsUnit.Pixel, ia); }
        GraphicsState st = g.Save(); g.TranslateTransform(0,512); g.SetClip(new Rectangle(0,0,1024,672)); Board(g); g.Restore(st);
        st = g.Save(); g.TranslateTransform(512,1536); g.SetClip(new Rectangle(0,0,1536,512)); Ring(g); g.Restore(st);
        // The strip of a reel: ten symbols of 128 pixels, from top to bottom
        int[] strip = {0,5,4,1,3,2,5,4,3,5};
        st = g.Save(); g.TranslateTransform(1536,0); g.SetClip(new Rectangle(0,0,256,1280));
        using (var w = new SolidBrush(Color.FromArgb(248,244,232))) g.FillRectangle(w, 0,0,256,1280);
        for (int i=0;i<10;i++) { Symbol(g, strip[i], 128, i*128+64, 46); using (var p = new Pen(Color.FromArgb(214,206,188), 2)) g.DrawLine(p, 0, i*128, 256, i*128); }
        g.Restore(st);
        Plain(g, colours);
      }
      Finish(b, outPath, 0);
    }
  }
}
'@
if ($Kind -eq "furniture") { [Furniture]::Make($In, $Colours, $Out) } else { [Furniture]::MakeTable($In, $Colours, $Out, $Kind) }
