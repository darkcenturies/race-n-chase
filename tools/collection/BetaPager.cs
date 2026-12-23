// Author the III pager shell in its on-screen 160 by 80 coordinate system.
// The message, font, scroll and sounds remain under CHud and CPager control.
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;

class BetaPager
{
    static Graphics g;
    static Color Ink(int rgb) { return Color.FromArgb(unchecked((int)0xff000000) | rgb); }

    // At 128x64 the case runs from row 3 to 57. The top shoulder
    // has a longer stair-step than the lower edge.
    static int Inset(int row)
    {
        if (row < 3 || row > 57) return 64;
        if (row < 5) return 9;
        if (row < 7) return 6;
        if (row == 7) return 4;
        if (row < 12) return 3;
        if (row < 51) return 1;
        if (row < 53) return 3;
        if (row < 55) return 4;
        return 7;
    }

    static void Bevel(float x, float y, float w, float h, float radius, params int[] shades)
    {
        float d = radius * 2;
        using (var shape = new GraphicsPath())
        using (var fill = new LinearGradientBrush(new RectangleF(x, y, w, h), Ink(shades[0]), Ink(shades[1]), 90f))
        {
            shape.AddArc(x, y, d, d, 180, 90);
            shape.AddArc(x+w-d, y, d, d, 270, 90);
            shape.AddArc(x+w-d, y+h-d, d, d, 0, 90);
            shape.AddArc(x, y+h-d, d, d, 90, 90);
            shape.CloseFigure();
            var blend = new ColorBlend(shades.Length);
            for (int i=0; i<shades.Length; i++)
            {
                blend.Colors[i] = Ink(shades[i]);
                blend.Positions[i] = (float)i / (shades.Length-1);
            }
            fill.InterpolationColors = blend;
            g.FillPath(fill, shape);
        }
    }

    static void Lens()
    {
        // A circular socket cut through the seam. Shade the upper inside
        // wall and catch a little light along the lower lip.
        using (var rim = new LinearGradientBrush(new RectangleF(29,51,15,15),
                   Ink(0x292124), Ink(0xc5c2be), 90f))
        {
            rim.InterpolationColors = new ColorBlend {
                Positions = new[] {0f, .34f, .48f, .61f, 1f},
                Colors = new[] {Ink(0x494142), Ink(0x5b262b), Ink(0x240f13),
                                Ink(0x8d7273), Ink(0xc5c2be)}
            };
            g.FillEllipse(rim,28.5f,51.5f,16,14);
        }
        Bevel(32,53.5f,9,10,2,0x39080d,0x270410);
        Bevel(33,54,7,8,2,0x620511,0x9e1120,0x981627,0x45030d);
        using (var reflection = new SolidBrush(Ink(0xe98290)))
            g.FillEllipse(reflection,34,56,4.5f,4);
        using (var center = new SolidBrush(Ink(0xffc0c6)))
            g.FillEllipse(center,34.6f,56.5f,2.5f,1.8f);
    }

    static void Main(string[] args)
    {
        using (var art = new Bitmap(640, 320, PixelFormat.Format32bppArgb))
        using (g = Graphics.FromImage(art))
        {
            g.ScaleTransform(4,4);
            // Raise the shell by one HUD unit relative to the native text.
            // This preserves the font's transparent gutters during scrolling.
            g.TranslateTransform(0,-1);
            g.SmoothingMode = SmoothingMode.AntiAlias;
            Bevel(1,5,158,68,10,0x19191b,0x07080b);
            Bevel(2,5,156,66,9,0x524f4e,0x171719,0x363537,0x101013);
            Bevel(4,6,152,64,8,0x918e85,0x5d5c60,0x434347,0x555458,0x252326);
            Bevel(6,8,148,60,6,0xb6b6ab,0x787777,0x757478,0x808082,0x949491,0x484749);
            Bevel(7,11,4,50,2,0xc0bfb4,0x868685,0x999998);
            Bevel(149,11,4,50,2,0x979693,0x777576,0x7c7a79);
            Bevel(11,9,138,4,2,0xe1e0d7,0xb8b8b2,0x656461);
            Bevel(10,9,12,2,1,0xefeedd,0xd7d8c6);
            Bevel(142,9,7,3,1,0xdad7d0,0x6a6865);
            Bevel(12,14,136,46,2,0x29292b,0x4d4a50,0x343338,0x28272a);
            Bevel(14,16,132,41,1,0x514f53,0x313035,0x5a595b,0x898889);
            Bevel(16,19,128,28,1,0x060609,0x0d0e0e,0x1b1b1c,0x242628,0x414044);
            Bevel(15,47,130,10,1,0x5d5c60,0x716f71,0x868486);
            Bevel(12,59,136,9,1,0x979594,0xc8c7c5,0x8c8a8b,0x434347,0x29292c);
            Bevel(93,50,28,18,2,0x101012,0x201f21);
            Bevel(95,52,24,14,1,0xc1bebc,0x777577,0x555559,0x49484a,0x242326);
            Bevel(97,53,14,2,1,0xd4d3d0,0x9c9b99);
            Bevel(96,54,4,9,1,0xd6d5d4,0x646366);
            g.TranslateTransform(.5f,.5f);
            Lens();
            // Square texels at the HUD's 2:1 aspect. A small box filter on
            // the authored artwork keeps the details soft at 720p and above.
            var rng = new Random(2001);
            using (var stream = File.Create(args[0]))
            {
                for (int y=0;y<64;y++) for (int x=0;x<128;x++)
                {
                    int r=0, b=0, green=0;
                    for (int j=0;j<5;j++) for (int i=0;i<5;i++)
                    {
                        Color c=art.GetPixel(x*5+i,y*5+j);
                        r+=c.R; green+=c.G; b+=c.B;
                    }
                    int grain = rng.Next(-4,5);
                    int fromEdge = Math.Min(x,127-x) - Inset(y);
                    // Retain a single, hard contour along the outer treads.
                    bool edge = fromEdge == 0 || Math.Min(x,127-x) < Inset(y-1)
                        || Math.Min(x,127-x) < Inset(y+1);
                    foreach (int component in new[]{b,green,r})
                    {
                        int value = component/25;
                        if (edge) value = y <= 4 ? 79 : y > 50 ? 12 : 29;
                        else if (fromEdge == 1 && y >= 12 && y < 51) value = x < 64 ? 49 : 31;
                        stream.WriteByte((byte)Math.Max(0, Math.Min(255,value+grain)));
                    }
                    stream.WriteByte((byte)(fromEdge >= 0 ? 255 : 0));
                }
            }
        }
    }
}
