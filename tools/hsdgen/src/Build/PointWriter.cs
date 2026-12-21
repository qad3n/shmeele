using System.Collections.Generic;
using System.Text.Json;
using HSDRaw.Common;
using HSDRaw.Melee.Gr;

namespace HsdGen.Build
{
    // replaces the general points of the base archive with the points of the layout, one joint each
    internal static class PointWriter
    {
        private const int kPair = 2;

        public static void write(SBM_Map_Head head, JsonElement points)
        {
            SBM_GeneralPoints[] groups = head.GeneralPoints.Array;
            if (groups.Length != 1)
                throw new BuildException($"base archive has {groups.Length} general point groups, the writer handles one");

            SBM_GeneralPoints group = groups[0];
            HSD_JOBJ root = group.JOBJReference;
            root.Child = null;

            List<SBM_GeneralPointInfo> infos = new List<SBM_GeneralPointInfo>();
            foreach (JsonElement item in points.EnumerateArray())
            {
                float[] position = Scene.floats(item, "position", PointWriter.kPair);
                root.AddChild(new HSD_JOBJ
                {
                    TX = position[0],
                    TY = position[1],
                    SX = 1,
                    SY = 1,
                    SZ = 1
                });
                infos.Add(new SBM_GeneralPointInfo
                {
                    JOBJIndex = (short)(infos.Count + 1),
                    Type = (PointType)item.GetProperty("type").GetInt16()
                });
            }
            group.Points = infos.ToArray();
            head.GeneralPoints.Set(0, group);
        }
    }
}
