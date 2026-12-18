// Build the application icon from the same geometric mark used in the toolbar.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;

internal class IconGenerator
{
    private static void Main(string[] args)
    {
        var sizes = new[] { 16, 20, 24, 32, 40, 48, 64, 128, 256 };
        var frames = new List<byte[]>();
        foreach (int size in sizes)
        {
            using (var bmp = new Bitmap(size, size, PixelFormat.Format32bppArgb))
            using (var g = Graphics.FromImage(bmp))
            using (var outline = new GraphicsPath())
            using (var pen = new Pen(Color.FromArgb(11, 42, 40), 2.8f))
            using (var gradient = new LinearGradientBrush(new Point(3, 3), new Point(27, 28), Color.FromArgb(128, 247, 194), Color.FromArgb(56, 204, 197)))
            using (var buffer = new MemoryStream())
            {
                g.SmoothingMode = SmoothingMode.AntiAlias;
                g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                g.ScaleTransform(size / 32f, size / 32f);
                outline.AddArc(1, 1, 15, 15, 180, 90);
                outline.AddArc(16, 1, 15, 15, 270, 90);
                outline.AddArc(16, 16, 15, 15, 0, 90);
                outline.AddArc(1, 16, 15, 15, 90, 90);
                outline.CloseFigure();
                g.FillPath(gradient, outline);
                pen.StartCap = pen.EndCap = LineCap.Round;
                g.DrawLine(pen, 7, 14, 7, 18);
                g.DrawLine(pen, 11.5f, 10, 11.5f, 21);
                g.DrawLine(pen, 16, 7, 16, 25);
                g.DrawLine(pen, 20.5f, 11, 20.5f, 20);
                g.DrawLine(pen, 25, 14, 25, 18);
                bmp.Save(buffer, ImageFormat.Png);
                frames.Add(buffer.ToArray());
            }
        }
        using (var w = new BinaryWriter(File.Create(args[0])))
        {
            w.Write((ushort)0);
            w.Write((ushort)1);
            w.Write((ushort)sizes.Length);
            int offset = 6 + sizes.Length * 16;
            for (int i = 0; i < sizes.Length; i++)
            {
                w.Write((byte)sizes[i]);
                w.Write((byte)sizes[i]);
                w.Write((byte)0);
                w.Write((byte)0);
                w.Write((ushort)1);
                w.Write((ushort)32);
                w.Write(frames[i].Length);
                w.Write(offset);
                offset += frames[i].Length;
            }
            foreach (var frame in frames) w.Write(frame);
        }
    }
}
