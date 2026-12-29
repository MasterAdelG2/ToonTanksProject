// Draws the logo and puts the pictures of Tools/Unreal/render_brand.py together. Used by Tools/build_brand.ps1.

using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;
using System.IO;
using System.Runtime.InteropServices;

public static class Brand
{
	static readonly Color Ink = Color.FromArgb(22, 26, 46);

	public static Graphics Fine(Bitmap image)
	{
		Graphics g = Graphics.FromImage(image);
		g.SmoothingMode = SmoothingMode.AntiAlias;
		g.InterpolationMode = InterpolationMode.HighQualityBicubic;
		g.PixelOffsetMode = PixelOffsetMode.HighQuality;
		g.CompositingQuality = CompositingQuality.HighQuality;
		return g;
	}

	// ---- Logo ----

	class Letter
	{
		public GraphicsPath Path;
		public bool Wheel;
		public PointF Bowl; // the hole in a D, where a small wheel goes
		public Color Top, Bottom;
	}

	/// <summary>How much closer two letters stand than their widths say, as a share of the size. T and Y leave a hole next to an A.</summary>
	static float Kern(char left, char right)
	{
		if (right != 'A') { return 0; }
		return left == 'T' ? 0.22f : left == 'Y' ? 0.28f : 0;
	}

	/// <summary>One line of letters on an arc: every letter leans and hops a little.</summary>
	static void AddLine(List<Letter> letters, FontFamily font, string text, float middle, float baseline, float size, float gap, float arc, Color top, Color bottom)
	{
		var paths = new List<GraphicsPath>();
		var widths = new List<float>();
		float total = 0;
		for (int i = 0; i < text.Length; ++i)
		{
			char c = text[i];
			var path = new GraphicsPath();
			if (c == 'O')
			{
				path.AddEllipse(0, -size * 0.735f, size * 0.76f, size * 0.76f);
			}
			else
			{
				path.AddString(c.ToString(), font, (int)FontStyle.Regular, size, PointF.Empty, StringFormat.GenericTypographic);
				RectangleF box = path.GetBounds();
				using (var move = new Matrix()) { move.Translate(-box.Left, -box.Bottom); path.Transform(move); }
				using (var wide = new Matrix()) { wide.Scale(1.1f, 1f); path.Transform(wide); }
			}
			paths.Add(path);
			widths.Add(path.GetBounds().Width);
			total += widths[widths.Count - 1] + (i > 0 ? gap - Kern(text[i - 1], c) * size : 0);
		}
		float x = middle - total / 2;
		for (int i = 0; i < paths.Count; ++i)
		{
			PointF bowl = PointF.Empty;
			float across = (x + widths[i] / 2 - middle) / Math.Max(total / 2, 1); // -1 to 1
			float lean = across * 7f + (i % 2 == 0 ? -2.2f : 2.2f);
			float hop = arc * across * across + (i % 2 == 0 ? -size * 0.018f : size * 0.018f);
			using (var place = new Matrix())
			{
				place.Translate(x + widths[i] / 2, baseline + hop);
				place.Rotate(lean);
				float grow = 1f + 0.1f * across * across; // the outer letters are a little bigger
				place.Scale(grow, grow);
				place.Translate(-widths[i] / 2, 0);
				paths[i].Transform(place);
				if (text[i] == 'D')
				{
					var hole = new[] { new PointF(widths[i] * 0.53f, -size * 0.355f) };
					place.TransformPoints(hole);
					bowl = hole[0];
				}
			}
			letters.Add(new Letter { Path = paths[i], Wheel = text[i] == 'O', Bowl = bowl, Top = top, Bottom = bottom });
			x += widths[i] + gap - (i + 1 < text.Length ? Kern(text[i], text[i + 1]) * size : 0);
		}
	}

	public static Bitmap Logo(string fontFile, int width)
	{
		var fonts = new PrivateFontCollection();
		fonts.AddFontFile(fontFile);
		FontFamily font = fonts.Families[0];

		int height = width * 52 / 100;
		var image = new Bitmap(width, height, PixelFormat.Format32bppArgb);
		float u = width / 1000f;
		var letters = new List<Letter>();
		AddLine(letters, font, "TANK", 500 * u, 222 * u, 216 * u, 17 * u, 14 * u, Color.White, Color.FromArgb(150, 208, 255));
		AddLine(letters, font, "YARD", 500 * u, 446 * u, 266 * u, 24 * u, 20 * u, Color.FromArgb(255, 226, 72), Color.FromArgb(255, 146, 30));

		using (Graphics g = Fine(image))
		using (var edge = new Pen(Ink, 40 * u) { LineJoin = LineJoin.Round })
		using (var ink = new SolidBrush(Ink))
		{
			// A thick dark base that is lower than the letters, so they stand out like blocks
			foreach (float drop in new[] { 17f, 11f, 5f, 0f })
			{
				g.TranslateTransform(0, drop * u);
				foreach (Letter letter in letters)
				{
					g.DrawPath(edge, letter.Path);
					g.FillPath(ink, letter.Path);
				}
				g.ResetTransform();
			}
			foreach (Letter letter in letters)
			{
				if (letter.Wheel)
				{
					PaintWheel(g, letter.Path, u);
				}
				else
				{
					PaintLetter(g, letter);
					if (!letter.Bowl.IsEmpty)
					{
						float r = 58 * u, rim = 8 * u;
						g.FillEllipse(ink, letter.Bowl.X - r - rim, letter.Bowl.Y - r - rim, (r + rim) * 2, (r + rim) * 2);
						using (var wheel = new GraphicsPath())
						{
							wheel.AddEllipse(letter.Bowl.X - r, letter.Bowl.Y - r, r * 2, r * 2);
							PaintWheel(g, wheel, u);
						}
					}
				}
			}
		}
		return image;
	}

	static void PaintLetter(Graphics g, Letter letter)
	{
		RectangleF box = letter.Path.GetBounds();
		using (var fill = new LinearGradientBrush(new RectangleF(box.X, box.Y - 1, box.Width, box.Height + 2), letter.Top, letter.Bottom, 90f))
		{
			g.FillPath(fill, letter.Path);
		}
		// Light falls on the upper part
		GraphicsState before = g.Save();
		g.SetClip(letter.Path, CombineMode.Intersect);
		using (var shine = new SolidBrush(Color.FromArgb(92, 255, 255, 255)))
		{
			g.FillEllipse(shine, box.X - box.Width * 0.45f, box.Y - box.Height * 0.72f, box.Width * 1.9f, box.Height * 1.18f);
		}
		g.Restore(before);
	}

	/// <summary>One of them alone, for the loading screen where it rolls.</summary>
	public static Bitmap Wheel(int size)
	{
		var image = new Bitmap(size, size, PixelFormat.Format32bppArgb);
		using (Graphics g = Fine(image))
		using (var path = new GraphicsPath())
		using (var ink = new SolidBrush(Ink))
		{
			g.FillEllipse(ink, 1, 1, size - 2, size - 2);
			float rim = size * 0.075f;
			path.AddEllipse(rim, rim, size - rim * 2, size - rim * 2);
			PaintWheel(g, path, size / 1000f);
		}
		return image;
	}

	/// <summary>The road wheel of a tank, in the hole of the D and in place of any O.</summary>
	static void PaintWheel(Graphics g, GraphicsPath path, float u)
	{
		RectangleF box = path.GetBounds();
		float x = box.X + box.Width / 2, y = box.Y + box.Height / 2, r = Math.Min(box.Width, box.Height) / 2;
		Action<float, Color> disc = (share, color) =>
		{
			using (var brush = new SolidBrush(color)) { g.FillEllipse(brush, x - r * share, y - r * share, r * share * 2, r * share * 2); }
		};
		using (var rubber = new LinearGradientBrush(new RectangleF(x - r, y - r - 1, r * 2, r * 2 + 2), Color.White, Color.FromArgb(150, 208, 255), 90f))
		{
			g.FillEllipse(rubber, x - r, y - r, r * 2, r * 2);
		}
		disc(0.7f, Ink);
		disc(0.6f, Color.FromArgb(255, 184, 44));
		for (int i = 0; i < 6; ++i)
		{
			double a = Math.PI / 3 * i + 0.3;
			float bx = x + (float)Math.Cos(a) * r * 0.4f, by = y + (float)Math.Sin(a) * r * 0.4f, b = r * 0.085f;
			using (var brush = new SolidBrush(Ink)) { g.FillEllipse(brush, bx - b, by - b, b * 2, b * 2); }
		}
		disc(0.22f, Ink);
		disc(0.13f, Color.White);
	}

	// ---- Pictures ----

	/// <summary>Cuts a tank out exactly, from one picture in front of black and one in front of white.</summary>
	public static Bitmap CutOut(string blackFile, string whiteFile)
	{
		using (var black = new Bitmap(blackFile))
		using (var white = new Bitmap(whiteFile))
		{
			int w = black.Width, h = black.Height;
			byte[] b = Bytes(black), a = Bytes(white);
			for (int i = 0; i < b.Length; i += 4)
			{
				int seen = 0;
				for (int c = 0; c < 3; ++c) { seen += a[i + c] - b[i + c]; }
				float cover = 1f - Math.Max(0, Math.Min(255 * 3, seen)) / (255f * 3f);
				for (int c = 0; c < 3; ++c) { b[i + c] = cover > 0.004f ? (byte)Math.Min(255f, b[i + c] / cover) : (byte)0; }
				b[i + 3] = (byte)(cover * 255f + 0.5f);
			}
			var result = new Bitmap(w, h, PixelFormat.Format32bppArgb);
			BitmapData data = result.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
			Marshal.Copy(b, 0, data.Scan0, b.Length);
			result.UnlockBits(data);
			return result;
		}
	}

	static byte[] Bytes(Bitmap image)
	{
		BitmapData data = image.LockBits(new Rectangle(0, 0, image.Width, image.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
		var bytes = new byte[data.Stride * image.Height];
		Marshal.Copy(data.Scan0, bytes, 0, bytes.Length);
		image.UnlockBits(data);
		return bytes;
	}

	/// <summary>The part of an image that is not empty.</summary>
	public static Rectangle Bounds(Bitmap image)
	{
		byte[] p = Bytes(image);
		int l = image.Width, t = image.Height, r = 0, b = 0;
		for (int y = 0; y < image.Height; ++y)
		{
			for (int x = 0; x < image.Width; ++x)
			{
				if (p[(y * image.Width + x) * 4 + 3] > 16) { l = Math.Min(l, x); r = Math.Max(r, x); t = Math.Min(t, y); b = Math.Max(b, y); }
			}
		}
		return Rectangle.FromLTRB(l, t, r + 1, b + 1);
	}

	/// <summary>Scales a picture so it covers the target, and centres it.</summary>
	public static void Cover(Graphics g, Image picture, Rectangle target, float focusY)
	{
		float scale = Math.Max((float)target.Width / picture.Width, (float)target.Height / picture.Height);
		float w = picture.Width * scale, h = picture.Height * scale;
		GraphicsState before = g.Save();
		g.SetClip(target);
		g.DrawImage(picture, target.X + (target.Width - w) / 2, target.Y + (target.Height - h) * focusY, w, h);
		g.Restore(before);
	}

	/// <summary>Rays of sunlight behind the icon's tank.</summary>
	public static void Burst(Graphics g, Rectangle area, float x, float y, Color a, Color b, Color glow)
	{
		using (var brush = new SolidBrush(a)) { g.FillRectangle(brush, area); }
		float reach = area.Width + area.Height;
		using (var brush = new SolidBrush(b))
		{
			for (int i = 0; i < 12; ++i)
			{
				double from = Math.PI * 2 * i / 12, to = from + Math.PI / 12;
				g.FillPolygon(brush, new[] { new PointF(x, y), new PointF(x + (float)Math.Cos(from) * reach, y + (float)Math.Sin(from) * reach), new PointF(x + (float)Math.Cos(to) * reach, y + (float)Math.Sin(to) * reach) });
			}
		}
		using (var path = new GraphicsPath())
		{
			float r = area.Width * 0.62f;
			path.AddEllipse(x - r, y - r, r * 2, r * 2);
			using (var brush = new PathGradientBrush(path) { CenterPoint = new PointF(x, y), CenterColor = glow, SurroundColors = new[] { Color.FromArgb(0, glow) } }) { g.FillPath(brush, path); }
		}
	}

	public static GraphicsPath Rounded(RectangleF box, float radius)
	{
		var path = new GraphicsPath();
		float d = radius * 2;
		path.AddArc(box.X, box.Y, d, d, 180, 90);
		path.AddArc(box.Right - d, box.Y, d, d, 270, 90);
		path.AddArc(box.Right - d, box.Bottom - d, d, d, 0, 90);
		path.AddArc(box.X, box.Bottom - d, d, d, 90, 90);
		path.CloseFigure();
		return path;
	}

	public static Bitmap Resize(Image picture, int width, int height)
	{
		var result = new Bitmap(width, height, PixelFormat.Format32bppArgb);
		using (Graphics g = Fine(result))
		using (var edge = new ImageAttributes())
		{
			edge.SetWrapMode(WrapMode.TileFlipXY); // no dark seam at the border
			g.DrawImage(picture, new Rectangle(0, 0, width, height), 0, 0, picture.Width, picture.Height, GraphicsUnit.Pixel, edge);
		}
		return result;
	}

	public static void SaveJpeg(Image picture, string file, int quality)
	{
		ImageCodecInfo jpeg = Array.Find(ImageCodecInfo.GetImageEncoders(), codec => codec.FormatID == ImageFormat.Jpeg.Guid);
		using (var how = new EncoderParameters(1))
		{
			how.Param[0] = new EncoderParameter(Encoder.Quality, (long)quality);
			picture.Save(file, jpeg, how);
		}
	}

	/// <summary>A Windows icon with every size from the taskbar to the desktop.</summary>
	public static void SaveIco(Image picture, string file)
	{
		int[] sizes = { 16, 24, 32, 48, 64, 128, 256 };
		var parts = new List<byte[]>();
		foreach (int size in sizes)
		{
			using (Bitmap small = Resize(picture, size, size))
			using (var stream = new MemoryStream())
			{
				if (size == 256)
				{
					small.Save(stream, ImageFormat.Png);
				}
				else
				{
					// The old bitmap form: header, pixels from the bottom up, and an empty mask because the pixels have alpha
					var w = new BinaryWriter(stream);
					byte[] pixels = Bytes(small);
					int mask = (size + 31) / 32 * 4 * size;
					w.Write(40); w.Write(size); w.Write(size * 2); w.Write((short)1); w.Write((short)32); w.Write(0); w.Write(pixels.Length + mask); w.Write(0); w.Write(0); w.Write(0); w.Write(0);
					for (int y = size - 1; y >= 0; --y) { w.Write(pixels, y * size * 4, size * 4); }
					w.Write(new byte[mask]);
				}
				parts.Add(stream.ToArray());
			}
		}
		Directory.CreateDirectory(Path.GetDirectoryName(file));
		using (var w = new BinaryWriter(File.Create(file)))
		{
			w.Write((short)0); w.Write((short)1); w.Write((short)sizes.Length);
			int offset = 6 + 16 * sizes.Length;
			for (int i = 0; i < sizes.Length; ++i)
			{
				byte side = (byte)(sizes[i] == 256 ? 0 : sizes[i]);
				w.Write(side); w.Write(side); w.Write((byte)0); w.Write((byte)0); w.Write((short)1); w.Write((short)32); w.Write(parts[i].Length); w.Write(offset);
				offset += parts[i].Length;
			}
			foreach (byte[] part in parts) { w.Write(part); }
		}
	}
}
