using System.Text.Json.Nodes;
using HSDRaw.Melee.Gr;

namespace HsdGen.Dump
{
	internal static class CollisionDump
	{
		private const int kVertexCount = 0x04;

		public static JsonObject build(SBM_Coll_Data data)
		{
			// the array accessor sizes itself by the buffer which can include alignment padding
			int count = data._s.GetInt32(CollisionDump.kVertexCount);
			SBM_CollVertex[] stored = data.Vertices ?? new SBM_CollVertex[0];
			JsonArray vertices = new JsonArray();
			for (int i = 0; i < count && i < stored.Length; i++)
				vertices.Add(new JsonArray(ModelDump.round(stored[i].X), ModelDump.round(stored[i].Y)));

			JsonArray links = new JsonArray();
			SBM_CollLine[] lines = data.Links ?? new SBM_CollLine[0];
			for (int i = 0; i < lines.Length; i++)
			{
				SBM_CollLine line = lines[i];
				links.Add(new JsonObject
				{
					["index"] = i,
					["vertices"] = new JsonArray(line.VertexIndex1, line.VertexIndex2),
					// HSDRaw names +4 next but the game reads it as the line before this one
					["previous"] = line.NextLine,
					["next"] = line.PreviousLine,
					["previous_alt"] = line.NextLineAltGroup,
					["next_alt"] = line.PreviousLineAltGroup,
					["physics"] = (int)line.CollisionFlag,
					["property"] = (int)line.Flag,
					["material"] = (int)line.Material
				});
			}

			JsonArray groups = new JsonArray();
			foreach (SBM_CollLineGroup group in data.LineGroups ?? new SBM_CollLineGroup[0])
			{
				groups.Add(new JsonObject
				{
					["top"] = new JsonArray(group.TopLineIndex, group.TopLineCount),
					["bottom"] = new JsonArray(group.BottomLineIndex, group.BottomLineCount),
					["right"] = new JsonArray(group.RightLineIndex, group.RightLineCount),
					["left"] = new JsonArray(group.LeftLineIndex, group.LeftLineCount),
					["dynamic"] = new JsonArray(group.DynamicLineIndex, group.DynamicLineCount),
					["min"] = new JsonArray(ModelDump.round(group.XMin), ModelDump.round(group.YMin)),
					["max"] = new JsonArray(ModelDump.round(group.XMax), ModelDump.round(group.YMax)),
					["vertex_range"] = new JsonArray(group.VertexStart, group.VertexCount)
				});
			}

			return new JsonObject
			{
				["struct_size"] = data._s.Length,
				["ranges"] = new JsonObject
				{
					["top"] = new JsonArray(data.TopLinksOffset, data.TopLinksCount),
					["bottom"] = new JsonArray(data.BottomLinksOffset, data.BottomLinksCount),
					["right"] = new JsonArray(data.RightLinksOffset, data.RightLinksCount),
					["left"] = new JsonArray(data.LeftLinksOffset, data.LeftLinksCount),
					["dynamic"] = new JsonArray(data.DynamicLinksOffset, data.DynamicLinksCount)
				},
				["vertices"] = vertices,
				["links"] = links,
				["groups"] = groups
			};
		}
	}
}
