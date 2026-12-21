using System.IO;
using System.IO.Compression;
using System.Text;

namespace HsdGen.Images
{
	internal static class Png
	{
		private static readonly byte[] kMagic = new byte[] { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
		private static readonly uint[] kCrcTable = Png.crcTable();

		// pixels are bgra as HSDRaw decodes them
		public static void write(string path, byte[] bgra, int width, int height)
		{
			const int kChannels = 4;
			const byte kDepth = 8;
			const byte kColorRgba = 6;
			byte[] rows = new byte[(width * kChannels + 1) * height];
			int offset = 0;
			for (int y = 0; y < height; y++)
			{
				rows[offset++] = 0;
				for (int x = 0; x < width; x++)
				{
					int source = (y * width + x) * kChannels;
					rows[offset++] = bgra[source + 2];
					rows[offset++] = bgra[source + 1];
					rows[offset++] = bgra[source];
					rows[offset++] = bgra[source + 3];
				}
			}

			using (MemoryStream header = new MemoryStream())
			{
				writeUInt(header, (uint)width);
				writeUInt(header, (uint)height);
				header.WriteByte(kDepth);
				header.WriteByte(kColorRgba);
				header.WriteByte(0);
				header.WriteByte(0);
				header.WriteByte(0);

				using (FileStream file = File.Create(path))
				{
					file.Write(Png.kMagic, 0, Png.kMagic.Length);
					writeChunk(file, "IHDR", header.ToArray());
					writeChunk(file, "IDAT", compress(rows));
					writeChunk(file, "IEND", new byte[0]);
				}
			}
		}

		private static byte[] compress(byte[] data)
		{
			using (MemoryStream output = new MemoryStream())
			{
				using (ZLibStream zlib = new ZLibStream(output, CompressionLevel.Optimal, true))
					zlib.Write(data, 0, data.Length);

				return output.ToArray();
			}
		}

		private static void writeChunk(Stream stream, string kind, byte[] body)
		{
			byte[] tag = Encoding.ASCII.GetBytes(kind);
			writeUInt(stream, (uint)body.Length);
			stream.Write(tag, 0, tag.Length);
			stream.Write(body, 0, body.Length);

			uint crc = Png.crc(0xFFFFFFFF, tag);
			crc = Png.crc(crc, body);
			writeUInt(stream, crc ^ 0xFFFFFFFF);
		}

		private static void writeUInt(Stream stream, uint value)
		{
			stream.WriteByte((byte)(value >> 24));
			stream.WriteByte((byte)(value >> 16));
			stream.WriteByte((byte)(value >> 8));
			stream.WriteByte((byte)value);
		}

		private static uint crc(uint crc, byte[] data)
		{
			foreach (byte value in data)
				crc = Png.kCrcTable[(crc ^ value) & 0xFF] ^ (crc >> 8);

			return crc;
		}

		private static uint[] crcTable()
		{
			const uint kPolynomial = 0xEDB88320;
			const int kBits = 8;
			const int kEntries = 256;
			uint[] table = new uint[kEntries];
			for (uint n = 0; n < kEntries; n++)
			{
				uint value = n;
				for (int k = 0; k < kBits; k++)
					value = (value & 1) != 0 ? kPolynomial ^ (value >> 1) : value >> 1;

				table[n] = value;
			}
			return table;
		}
	}
}
