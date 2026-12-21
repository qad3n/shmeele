using System.Collections.Generic;
using System.Text.Json;
using HSDRaw.Melee.Gr;

namespace HsdGen.Build
{
	internal static class CollisionWriter
	{
		private const short kNoLine = -1;
		private const int kPair = 2;

		public static void write(SBM_Coll_Data data, JsonElement scene)
		{
			List<SBM_CollVertex> vertices = new List<SBM_CollVertex>();
			foreach (JsonElement item in scene.GetProperty("vertices").EnumerateArray())
			{
				float[] point = Scene.floats(item);
				if (point.Length != CollisionWriter.kPair)
					throw new BuildException($"collision vertex holds {point.Length} numbers, it needs {CollisionWriter.kPair}");

				vertices.Add(new SBM_CollVertex { X = point[0], Y = point[1] });
			}

			List<SBM_CollLine> lines = new List<SBM_CollLine>();
			foreach (JsonElement item in scene.GetProperty("links").EnumerateArray())
				lines.Add(CollisionWriter.line(item, vertices.Count));

			List<SBM_CollLineGroup> groups = new List<SBM_CollLineGroup>();
			foreach (JsonElement item in scene.GetProperty("groups").EnumerateArray())
				groups.Add(CollisionWriter.group(item));

			data.Vertices = vertices.ToArray();
			data.Links = lines.ToArray();
			data.LineGroups = groups.ToArray();

			JsonElement ranges = scene.GetProperty("ranges");
			short[] top = Scene.shorts(ranges, "top", CollisionWriter.kPair);
			short[] bottom = Scene.shorts(ranges, "bottom", CollisionWriter.kPair);
			short[] right = Scene.shorts(ranges, "right", CollisionWriter.kPair);
			short[] left = Scene.shorts(ranges, "left", CollisionWriter.kPair);
			short[] dynamic = Scene.shorts(ranges, "dynamic", CollisionWriter.kPair);
			data.TopLinksOffset = top[0];
			data.TopLinksCount = top[1];
			data.BottomLinksOffset = bottom[0];
			data.BottomLinksCount = bottom[1];
			data.RightLinksOffset = right[0];
			data.RightLinksCount = right[1];
			data.LeftLinksOffset = left[0];
			data.LeftLinksCount = left[1];
			data.DynamicLinksOffset = dynamic[0];
			data.DynamicLinksCount = dynamic[1];
		}

		private static SBM_CollLine line(JsonElement item, int vertexCount)
		{
			short[] ends = Scene.shorts(item, "vertices", CollisionWriter.kPair);
			foreach (short end in ends)
			{
				if (end < 0 || end >= vertexCount)
					throw new BuildException($"collision line uses vertex {end} of {vertexCount}");
			}

			// the file names +4 next and +6 previous but the game reads +4 as the line before this one
			return new SBM_CollLine
			{
				VertexIndex1 = ends[0],
				VertexIndex2 = ends[1],
				NextLine = item.GetProperty("previous").GetInt16(),
				PreviousLine = item.GetProperty("next").GetInt16(),
				NextLineAltGroup = CollisionWriter.kNoLine,
				PreviousLineAltGroup = CollisionWriter.kNoLine,
				CollisionFlag = (CollPhysics)item.GetProperty("physics").GetInt32(),
				Flag = (CollProperty)item.GetProperty("property").GetInt32(),
				Material = (CollMaterial)item.GetProperty("material").GetInt32()
			};
		}

		private static SBM_CollLineGroup group(JsonElement item)
		{
			short[] top = Scene.shorts(item, "top", CollisionWriter.kPair);
			short[] bottom = Scene.shorts(item, "bottom", CollisionWriter.kPair);
			short[] right = Scene.shorts(item, "right", CollisionWriter.kPair);
			short[] left = Scene.shorts(item, "left", CollisionWriter.kPair);
			short[] dynamic = Scene.shorts(item, "dynamic", CollisionWriter.kPair);
			float[] min = Scene.floats(item, "min", CollisionWriter.kPair);
			float[] max = Scene.floats(item, "max", CollisionWriter.kPair);
			short[] span = Scene.shorts(item, "vertex_range", CollisionWriter.kPair);
			return new SBM_CollLineGroup
			{
				TopLineIndex = top[0],
				TopLineCount = top[1],
				BottomLineIndex = bottom[0],
				BottomLineCount = bottom[1],
				RightLineIndex = right[0],
				RightLineCount = right[1],
				LeftLineIndex = left[0],
				LeftLineCount = left[1],
				DynamicLineIndex = dynamic[0],
				DynamicLineCount = dynamic[1],
				XMin = min[0],
				YMin = min[1],
				XMax = max[0],
				YMax = max[1],
				VertexStart = span[0],
				VertexCount = span[1]
			};
		}
	}
}
