using System;
using System.IO;
using HsdGen.Build;
using HsdGen.Dump;
using HsdGen.Export;

namespace HsdGen
{
	internal static class Program
	{
		private const string kUsage = "usage: hsdgen dump <archive> <out.json> [--textures <dir>] | hsdgen export <archive> <dir> | hsdgen build <base.dat> <scene.json> <out.dat>";

		private static int Main(string[] args)
		{
			try
			{
				return run(args);
			}
			catch (BuildException ex)
			{
				Console.Error.WriteLine($"hsdgen: {ex.Message}");
				return 1;
			}
			catch (Exception ex)
			{
				Console.Error.WriteLine($"hsdgen: {ex}");
				return 1;
			}
		}

		private static int run(string[] args)
		{
			if (args.Length < 1)
				return usage();

			switch (args[0])
			{
				case "dump":
					return dump(args);

				case "export":
					if (args.Length != 3)
						return usage();

					SceneExport.write(args[1], args[2]);
					return 0;

				case "build":
					if (args.Length != 4)
						return usage();

					StageBuilder.build(args[1], args[2], args[3]);
					return 0;

				default:
					return usage();
			}
		}

		private static int dump(string[] args)
		{
			if (args.Length != 3 && args.Length != 5)
				return usage();

			string textures = null;
			if (args.Length == 5)
			{
				if (args[3] != "--textures")
					return usage();

				textures = args[4];
				Directory.CreateDirectory(textures);
			}
			ArchiveDump.write(args[1], args[2], textures);
			return 0;
		}

		private static int usage()
		{
			Console.Error.WriteLine(Program.kUsage);
			return 2;
		}
	}
}
