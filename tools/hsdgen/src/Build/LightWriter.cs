using System.Text.Json;
using HSDRaw;
using HSDRaw.Common;
using HSDRaw.Melee.Gr;

namespace HsdGen.Build
{
    // takes the fighter lights and light flag table of a donor stage plus the scene lights of one of its gobjs
    internal static class LightWriter
    {
        private const string kFighterLights = "map_plit";
        private const int kFlagTable = 0x18;
        private const int kFlagCount = 0x1C;

        public static void copy(HSDRawFile file, SBM_Map_Head head, JsonElement lights)
        {
            HSDRawFile donor = new HSDRawFile(lights.GetProperty("source").GetString());
            SBM_Map_Head donorHead = LightWriter.root(donor, StageBuilder.kMapHead).Data as SBM_Map_Head;
            if (donorHead == null)
                throw new BuildException("light donor has no map_head");

            LightWriter.root(file, LightWriter.kFighterLights).Data = LightWriter.root(donor, LightWriter.kFighterLights).Data;

            // the table marks lights by the address of their description so it travels with the lists that hold them
            head._s.SetReferenceStruct(LightWriter.kFlagTable, donorHead._s.GetReference<HSDAccessor>(LightWriter.kFlagTable)?._s);
            head._s.SetInt32(LightWriter.kFlagCount, donorHead._s.GetInt32(LightWriter.kFlagCount));

            SBM_Map_GOBJ[] gobjs = head.ModelGroups.Array;
            SBM_Map_GOBJ[] donors = donorHead.ModelGroups.Array;
            int target = lights.GetProperty("gobj").GetInt32();
            int from = lights.GetProperty("donor_gobj").GetInt32();
            if (target < 0 || target >= gobjs.Length || from < 0 || from >= donors.Length)
                throw new BuildException($"lights go from donor gobj {from} of {donors.Length} to gobj {target} of {gobjs.Length}");

            gobjs[target].Lights = donors[from].Lights;
            head.ModelGroups.Set(target, gobjs[target]);
        }

        private static HSDRootNode root(HSDRawFile file, string name)
        {
            HSDRootNode node = file[name];
            if (node == null)
                throw new BuildException($"{name} is missing from a stage archive");

            return node;
        }
    }
}
