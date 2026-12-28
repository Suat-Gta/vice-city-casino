# Draws the surfaces of the casino hall. surfaces.ps1 <out folder> [one of the names in All]
# 2048 x 2048 is the most the game's picture store takes. Everything is drawn in units of half a pixel (K).
param([string]$Out, [string]$Only = "")
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing; using System.Drawing.Drawing2D; using System.Drawing.Imaging; using System.Drawing.Text; using System.Runtime.InteropServices;
public static class S {
  const int N = 1024, K = 2;
  static Random rnd = new Random(7);
  static Color C(int r,int g,int b,int a=255){return Color.FromArgb(a,r,g,b);}
  static readonly Color Gold=C(206,160,74), GoldL=C(246,214,138), GoldD=C(120,82,30);
  static Bitmap B(int w=N,int h=N){return new Bitmap(w*K,h*K,PixelFormat.Format32bppArgb);}
  static Graphics G(Bitmap b){var g=Graphics.FromImage(b);g.SmoothingMode=SmoothingMode.AntiAlias;g.InterpolationMode=InterpolationMode.HighQualityBicubic;g.PixelOffsetMode=PixelOffsetMode.HighQuality;g.TextRenderingHint=TextRenderingHint.AntiAlias;g.ScaleTransform(K,K);return g;}
  // Tileable smooth noise, 0..1
  static float[,] Noise(int w,int h,int cells,int oct){ w*=K; h*=K; var o=new float[w,h]; float amp=1,sum=0; for(int k=0;k<oct;k++){int c=cells<<k; var t=new float[c,c]; for(int i=0;i<c;i++)for(int j=0;j<c;j++)t[i,j]=(float)rnd.NextDouble();
      for(int x=0;x<w;x++){float fx=x*(float)c/w;int x0=(int)fx;float tx=fx-x0;tx=tx*tx*(3-2*tx);for(int y=0;y<h;y++){float fy=y*(float)c/h;int y0=(int)fy;float ty=fy-y0;ty=ty*ty*(3-2*ty);
        float a=t[x0%c,y0%c]+(t[(x0+1)%c,y0%c]-t[x0%c,y0%c])*tx, b=t[x0%c,(y0+1)%c]+(t[(x0+1)%c,(y0+1)%c]-t[x0%c,(y0+1)%c])*tx; o[x,y]+=amp*(a+(b-a)*ty);}} sum+=amp;amp*=.5f;}
    for(int x=0;x<w;x++)for(int y=0;y<h;y++)o[x,y]/=sum; return o; }
  delegate void Px(int x,int y,ref float r,ref float g,ref float b);
  static void Each(Bitmap b,Px f){var d=b.LockBits(new Rectangle(0,0,b.Width,b.Height),ImageLockMode.ReadWrite,PixelFormat.Format32bppArgb);var p=new byte[d.Stride*b.Height];Marshal.Copy(d.Scan0,p,0,p.Length);
    for(int y=0;y<b.Height;y++)for(int x=0;x<b.Width;x++){int i=y*d.Stride+x*4;float B0=p[i],G0=p[i+1],R0=p[i+2];f(x,y,ref R0,ref G0,ref B0);p[i]=(byte)Math.Max(0,Math.Min(255,B0));p[i+1]=(byte)Math.Max(0,Math.Min(255,G0));p[i+2]=(byte)Math.Max(0,Math.Min(255,R0));p[i+3]=255;}
    Marshal.Copy(p,0,d.Scan0,p.Length);b.UnlockBits(d);}
  static void Save(Bitmap b,string dir,string n){b.Save(System.IO.Path.Combine(dir,n+".png"),ImageFormat.Png);b.Dispose();}
  static void Marble(Bitmap b,Color lo,Color hi,Color vein,int cells,float veins){int w=b.Width/K,h=b.Height/K;var n=Noise(w,h,cells,6);var m=Noise(w,h,cells,7);
    Each(b,delegate(int x,int y,ref float r,ref float g,ref float bl){float t=n[x,y];float v=(float)Math.Pow(1-Math.Min(1,Math.Abs(m[x,y]-.5f)*veins),6);r=lo.R+(hi.R-lo.R)*t;g=lo.G+(hi.G-lo.G)*t;bl=lo.B+(hi.B-lo.B)*t;r+=(vein.R-r)*v*.75f;g+=(vein.G-g)*v*.75f;bl+=(vein.B-bl)*v*.75f;});}
  static Brush GoldBrush(RectangleF r,float a=90){var l=new LinearGradientBrush(r,GoldL,GoldD,a);var cb=new ColorBlend(5);cb.Colors=new[]{GoldD,Gold,GoldL,Gold,GoldD};cb.Positions=new[]{0f,.25f,.5f,.75f,1f};l.InterpolationColors=cb;return l;}

  static void Carpet(string dir){ // 4 x 4 m
    var b=B();using(var g=G(b)){g.Clear(C(58,12,38));
      using(var p1=new Pen(C(196,146,66),5))using(var p2=new Pen(C(112,28,66),12))using(var p3=new Pen(C(222,178,96),2.5f)) {
        int s=256;for(int row=-1;row<=8;row++)for(int col=-1;col<=5;col++){float cx=col*s+(row%2!=0?s/2:0),cy=row*128;   // overlapping fans
          using(var bg=new SolidBrush((row&1)==0?C(66,14,44):C(44,10,40)))g.FillEllipse(bg,cx-128,cy-128,256,256);
          g.DrawEllipse(p1,cx-124,cy-124,248,248);g.DrawEllipse(p2,cx-98,cy-98,196,196);g.DrawEllipse(p3,cx-84,cy-84,168,168);
          for(int k=0;k<9;k++){double a=Math.PI*(1+(k+.5)/9);g.DrawLine(p3,cx+(float)Math.Cos(a)*26,cy+(float)Math.Sin(a)*26,cx+(float)Math.Cos(a)*80,cy+(float)Math.Sin(a)*80);}
          using(var d=new SolidBrush(C(214,166,82)))g.FillEllipse(d,cx-17,cy-17,34,34);using(var d=new SolidBrush(C(88,20,56)))g.FillEllipse(d,cx-9,cy-9,18,18);}}}
    var n=Noise(N,N,128,3);Each(b,delegate(int x,int y,ref float r,ref float g,ref float bl){float k=.80f+.36f*n[x,y]+(((x^y)&1)==0?.03f:-.03f);r*=k;g*=k;bl*=k;});Save(b,dir,"carpet");}

  static void Floor(string dir){ // 2 x 2 m: polished cream tiles with dark corners
    var b=B();Marble(b,C(196,180,156),C(238,226,206),C(150,122,90),4,9);using(var g=G(b)){using(var dark=new SolidBrush(C(34,26,30)))foreach(var o in new[]{new PointF(0,0),new PointF(N,0),new PointF(0,N),new PointF(N,N),new PointF(N/2,N/2)})g.FillPolygon(dark,new[]{new PointF(o.X-90,o.Y),new PointF(o.X,o.Y-90),new PointF(o.X+90,o.Y),new PointF(o.X,o.Y+90)});
      using(var p=new Pen(C(176,134,64),5)){foreach(var o in new[]{new PointF(0,0),new PointF(N,0),new PointF(0,N),new PointF(N,N),new PointF(N/2,N/2)})g.DrawPolygon(p,new[]{new PointF(o.X-96,o.Y),new PointF(o.X,o.Y-96),new PointF(o.X+96,o.Y),new PointF(o.X,o.Y+96)});g.DrawLine(p,0,N/2,N/2-96,N/2);g.DrawLine(p,N/2+96,N/2,N,N/2);g.DrawLine(p,N/2,0,N/2,N/2-96);g.DrawLine(p,N/2,N/2+96,N/2,N);g.DrawLine(p,96,0,N-96,0);g.DrawLine(p,0,96,0,N-96);}}
    Save(b,dir,"floor");}

  static void Medallion(string dir){ // 10 x 10 m, once, under the dome
    var b=B(2048,2048);Marble(b,C(24,18,26),C(52,40,50),C(150,112,64),4,10);using(var g=G(b)){g.TranslateTransform(1024,1024);
      Action<float,Color> ring=(r,c)=>{using(var s=new SolidBrush(c))g.FillEllipse(s,-r,-r,2*r,2*r);};
      using(var gb=GoldBrush(new RectangleF(-1000,-1000,2000,2000),45)){g.FillEllipse(gb,-1000,-1000,2000,2000);}
      ring(985,C(92,22,52));ring(900,C(198,152,72));ring(886,C(232,220,198));
      for(int k=0;k<32;k++){GraphicsState st=g.Save();g.RotateTransform(k*11.25f);using(var s=new SolidBrush(k%2==0?C(44,28,40):C(176,132,60)))g.FillPolygon(s,new[]{new PointF(0,-884),new PointF(62,-560),new PointF(0,-520),new PointF(-62,-560)});g.Restore(st);}
      for(int k=0;k<8;k++){GraphicsState st=g.Save();g.RotateTransform(k*45f);using(var s=GoldBrush(new RectangleF(-150,-560,300,560),0))g.FillPolygon(s,new[]{new PointF(0,-540),new PointF(150,-150),new PointF(0,0),new PointF(-150,-150)});using(var s=new SolidBrush(C(70,16,44)))g.FillPolygon(s,new[]{new PointF(0,-500),new PointF(0,-20),new PointF(-126,-150)});g.Restore(st);}
      ring(120,C(206,160,74));ring(100,C(34,20,30));}
    // The four quarters mirror each other: one of them, 5 x 5 m, gets the whole picture
    var q=new Bitmap(2048,2048,PixelFormat.Format32bppArgb);using(var g=Graphics.FromImage(q))g.DrawImage(b,new Rectangle(0,0,2048,2048),0,0,2048,2048,GraphicsUnit.Pixel);b.Dispose();Save(q,dir,"medallion");}

  static void Wall(string dir){ // 4 m wide, 6.5 m high: walnut below, silk above, gold between, light falling on it
    int W=1024,H=1664;var b=B(W,H);var grain=Noise(W,H,4,6);var fine=Noise(W,H,96,2);
    using(var g=G(b)){g.Clear(C(96,24,54));
      using(var br=new LinearGradientBrush(new Rectangle(0,0,W,900),C(120,34,66),C(82,18,46),90f))g.FillRectangle(br,0,0,W,900);
      using(var p=new Pen(C(168,94,84,150),4))for(int row=0;row<8;row++)for(int col=-1;col<9;col++){float cx=col*128+(row%2)*64,cy=70+row*112;g.DrawBezier(p,cx,cy-56,cx+64,cy-20,cx+64,cy+20,cx,cy+56);g.DrawBezier(p,cx,cy-56,cx-64,cy-20,cx-64,cy+20,cx,cy+56);g.DrawEllipse(p,cx-9,cy-9,18,18);}
      using(var br=new SolidBrush(C(62,32,20)))g.FillRectangle(br,0,900,W,H-900);
      Action<RectangleF,float> goldFrame=(r,t)=>{using(var gb=GoldBrush(new RectangleF(r.X,r.Y-1,r.Width,r.Height+2),60))using(var p=new Pen(gb,t))g.DrawRectangle(p,r.X,r.Y,r.Width,r.Height);};
      for(int k=0;k<2;k++){float x=44+k*512;using(var br=new LinearGradientBrush(new RectangleF(x,970,424,560),C(92,50,30),C(50,25,16),90f))g.FillRectangle(br,x,970,424,560);goldFrame(new RectangleF(x,970,424,560),9);goldFrame(new RectangleF(x+26,996,372,508),3);
        goldFrame(new RectangleF(x,60,424,780),7);}
      using(var gb=GoldBrush(new RectangleF(0,884,W,44)))g.FillRectangle(gb,0,884,W,44);using(var gb=GoldBrush(new RectangleF(0,0,W,30)))g.FillRectangle(gb,0,0,W,30);
      using(var br=new SolidBrush(C(26,16,16)))g.FillRectangle(br,0,H-84,W,84);using(var gb=GoldBrush(new RectangleF(0,H-96,W,16)))g.FillRectangle(gb,0,H-96,W,16);}
    Each(b,delegate(int x,int y,ref float r,ref float g,ref float bl){float X=x/(float)K,Y=y/(float)K;float k=Y>928&&Y<H-96?.78f+.5f*(float)Math.Abs(Math.Sin((grain[x,y]*9+X*.012f)*3.1)):.93f+.14f*fine[x,y];
      float dx=(((X+512)%1024)-512)/250f,dy=(Y-560)/420f;float pool=(float)Math.Exp(-(dx*dx+dy*dy));k*=.72f+.95f*pool;r=r*k+34*pool;g=g*k+20*pool;bl=bl*k+8*pool;});var sq=B();using(var g2=G(sq))g2.DrawImage(b,new Rectangle(0,0,N,N),0,0,W*K,H*K,GraphicsUnit.Pixel);b.Dispose();Save(sq,dir,"wall");}  // square: the store takes no 1024 x 1664

  static void Ceiling(string dir){ // one coffer of 5 x 5.5 m
    var b=B();using(var g=G(b)){g.Clear(C(214,196,168));using(var br=new SolidBrush(C(232,218,194)))g.FillRectangle(br,40,40,N-80,N-80);using(var gb=GoldBrush(new RectangleF(0,0,N,N),45)){using(var p=new Pen(gb,26))g.DrawRectangle(p,112,112,N-224,N-224);using(var p=new Pen(gb,8)){g.DrawRectangle(p,30,30,N-60,N-60);g.DrawRectangle(p,176,176,N-352,N-352);}}
      using(var path=new GraphicsPath()){path.AddRectangle(new Rectangle(190,190,N-380,N-380));using(var pb=new PathGradientBrush(path)){pb.CenterColor=C(255,238,200);pb.SurroundColors=new[]{C(196,160,112)};g.FillPath(pb,path);}}
      using(var p=new Pen(C(186,140,66),7))for(int k=0;k<16;k++){double a=k*Math.PI/8;g.DrawLine(p,512+(float)Math.Cos(a)*150,512+(float)Math.Sin(a)*150,512+(float)Math.Cos(a)*300,512+(float)Math.Sin(a)*300);}
      using(var p=new Pen(C(186,140,66),12)){g.DrawEllipse(p,362,362,300,300);g.DrawEllipse(p,212,212,600,600);}}
    var n=Noise(N,N,64,3);Each(b,delegate(int x,int y,ref float r,ref float g,ref float bl){float k=.95f+.1f*n[x,y];r*=k;g*=k;bl*=k;});Save(b,dir,"ceiling");}

  static void Metal(string dir){var b=B(512,512);using(var g=G(b))using(var gb=GoldBrush(new RectangleF(0,0,512,512),90))g.FillRectangle(gb,0,0,512,512);var n=Noise(512,512,64,3);Each(b,delegate(int x,int y,ref float r,ref float g,ref float bl){float k=.9f+.2f*n[y%1024,3];r*=k;g*=k;bl*=k;});Save(b,dir,"gold");}
  static void Dark(string dir){var b=B();Marble(b,C(22,16,24),C(58,42,52),C(196,150,82),3,11);Save(b,dir,"column");}

  // Bar shelves (left half), the big sign (right half), glow and small colours in the bottom row
  static void Bar(string dir){var b=B(2048,1024);using(var g=G(b)){g.Clear(C(30,16,14));
      using(var br=new LinearGradientBrush(new Rectangle(0,0,1024,800),C(255,196,112),C(150,72,30),90f))g.FillRectangle(br,20,20,984,760);
      Color[] glass={C(92,40,14),C(30,74,36),C(176,120,40),C(226,220,206),C(120,18,28),C(34,52,96),C(206,160,70)};
      for(int row=0;row<4;row++){int y=40+row*186;for(int k=0;k<30;k++){int x=34+k*32+rnd.Next(-3,4),h=92+rnd.Next(0,46),w=20+rnd.Next(0,6);var c=glass[rnd.Next(glass.Length)];using(var br=new LinearGradientBrush(new Rectangle(x-1,0,w+2,10),ControlPaint(c,1.7f),ControlPaint(c,.6f),0f)){g.FillRectangle(br,x,y+150-h,w,h);g.FillRectangle(br,x+w/2-4,y+150-h-30,8,32);}using(var br=new SolidBrush(C(236,224,196)))g.FillRectangle(br,x+2,y+150-h/2,w-4,h/4);}
        using(var gb=GoldBrush(new RectangleF(0,y+149,1024,16)))g.FillRectangle(gb,10,y+150,1004,14);}
      for(int k=0;k<4;k++)using(var gb=GoldBrush(new RectangleF(k*334,0,18,800),0))g.FillRectangle(gb,k*334+(k==3?0:4),0,18,800);
      using(var br=new LinearGradientBrush(new Rectangle(1024,0,1024,800),C(60,10,36),C(28,6,22),90f))g.FillRectangle(br,1024,0,1024,800);
      g.SetClip(new Rectangle(1024,0,1024,800));for(int k=0;k<24;k++){double a=Math.PI+k*Math.PI/23;using(var p=new Pen(C(214,166,82,120),8))g.DrawLine(p,1536,800,1536+(float)Math.Cos(a)*900,800+(float)Math.Sin(a)*900);}
      g.ResetClip();using(var f=new Font("Georgia",150,FontStyle.Bold,GraphicsUnit.Pixel))using(var f2=new Font("Georgia",66,FontStyle.Italic,GraphicsUnit.Pixel))using(var a=new StringFormat{Alignment=StringAlignment.Center,LineAlignment=StringAlignment.Center}){using(var sh=new SolidBrush(C(20,4,14)))g.DrawString("CASINO",f,sh,new RectangleF(1032,218,1024,200),a);using(var gb=GoldBrush(new RectangleF(1024,230,1024,150)))g.DrawString("CASINO",f,gb,new RectangleF(1024,210,1024,200),a);using(var s=new SolidBrush(GoldL))g.DrawString("Vice City",f2,s,new RectangleF(1024,96,1024,100),a);}
      using(var gb=GoldBrush(new RectangleF(1024,0,1024,800),45))using(var p=new Pen(gb,22))g.DrawRectangle(p,1040,16,992,768);
      Color[] low={C(255,232,188),C(255,120,206),C(120,170,255),C(24,18,20),C(120,18,30),C(150,24,40),C(92,50,30),C(236,226,208)};
      for(int k=0;k<8;k++)using(var br=new SolidBrush(low[k]))g.FillRectangle(br,k*256,824,256,200);}
    // Shelves on top, the sign below them, the colours at the bottom, each as large as fits in 2048 x 2048
    var o=new Bitmap(2048,2048,PixelFormat.Format32bppArgb);using(var g=Graphics.FromImage(o)){g.InterpolationMode=InterpolationMode.HighQualityBicubic;g.Clear(C(24,18,20));
      g.DrawImage(b,new Rectangle(0,0,2048,1100),0,0,2048,1600,GraphicsUnit.Pixel);g.DrawImage(b,new Rectangle(0,1110,2048,720),2048,0,2048,1600,GraphicsUnit.Pixel);
      Color[] low={C(255,232,188),C(255,120,206),C(120,170,255),C(24,18,20),C(120,18,30),C(150,24,40),C(92,50,30),C(236,226,208)};for(int k=0;k<8;k++)using(var br=new SolidBrush(low[k]))g.FillRectangle(br,k*256,1850,256,198);}
    b.Dispose();Save(o,dir,"bar");}
  static Color ControlPaint(Color c,float k){return C((int)Math.Min(255,c.R*k),(int)Math.Min(255,c.G*k),(int)Math.Min(255,c.B*k));}
  public static void All(string d,string only){var all=new System.Collections.Generic.Dictionary<string,Action<string>>{{"carpet",Carpet},{"floor",Floor},{"medallion",Medallion},{"wall",Wall},{"ceiling",Ceiling},{"gold",Metal},{"column",Dark},{"bar",Bar}};
    foreach(var k in all)if(only==""||only==k.Key)k.Value(d);}
}
'@
[S]::All($Out, $Only)
