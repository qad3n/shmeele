using System;
using System.Text.Json;
using HSDRaw;
using HSDRaw.Melee.Gr;

namespace HsdGen.Build
{
    internal static class StageBuilder
    {
        internal const string kMapHead = "map_head";
        private static readonly string[] kImageRoots = new[] { "_image", "_tlut", "_tlut_desc" };

        public static void build(string archive, string scenePath, string output)
        {
            HSDRawFile file = new HSDRawFile(archive);
            JsonElement scene = Scene.load(scenePath);
            SBM_Map_Head head = StageBuilder.root<SBM_Map_Head>(file, StageBuilder.kMapHead);

            if (scene.TryGetProperty("collision", out JsonElement collision))
                CollisionWriter.write(StageBuilder.root<SBM_Coll_Data>(file, "coll_data"), collision);

            if (scene.TryGetProperty("points", out JsonElement points))
                PointWriter.write(head, points);

            if (scene.TryGetProperty("camera", out JsonElement camera))
                ParamWriter.copyCamera(StageBuilder.root<SBM_GroundParam>(file, "grGroundParam"), camera.GetString());

            if (scene.TryGetProperty("kit", out JsonElement kit))
            {
                KitWriter.write(head, kit);
                StageBuilder.dropImages(file);
            }

            if (scene.TryGetProperty("lights", out JsonElement lights))
                LightWriter.copy(file, head, lights);

            file.Save(output);
            Console.WriteLine($"hsdgen: wrote {output}");
        }

        // the base names every texture as a root which would keep the textures of the replaced model in the archive
        private static void dropImages(HSDRawFile file)
        {
            file.Roots.RemoveAll((HSDRootNode node) => Array.Exists(StageBuilder.kImageRoots, (string suffix) => node.Name.EndsWith(suffix, StringComparison.Ordinal)));
        }

        private static T root<T>(HSDRawFile file, string name) where T : HSDAccessor
        {
            HSDRootNode node = file[name];
            if (node == null || !(node.Data is T data))
                throw new BuildException($"base archive has no {name}");

            return data;
        }
    }
}
