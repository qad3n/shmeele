using System;
using System.Collections.Generic;
using System.Text.Json;
using HSDRaw.Common;
using HSDRaw.GX;
using HSDRaw.Tools;

namespace HsdGen.Build
{
    // one mesh of the kit becomes one dobj that reuses a vanilla material
    internal sealed class MeshWriter
    {
        private const int kVector = 3;
        private const int kRgba = 4;
        private const int kUv = 2;
        private static readonly Dictionary<string, GenCullMode> kCullModes = new Dictionary<string, GenCullMode>
        {
            { "front", GenCullMode.Front },
            { "back", GenCullMode.Back },
            { "none", GenCullMode.None }
        };

        private readonly Dictionary<GenCullMode, POBJ_Generator> m_generators = new Dictionary<GenCullMode, POBJ_Generator>();
        private readonly SourceLibrary m_sources;

        public MeshWriter(SourceLibrary sources)
        {
            m_sources = sources;
        }

        public HSD_DOBJ build(JsonElement mesh)
        {
            float[] positions = Scene.packed(mesh, "positions");
            float[] normals = Scene.packed(mesh, "normals");
            float[] colors = Scene.packed(mesh, "colors");
            float[] first = Scene.packed(mesh, "uv0");
            float[] second = Scene.packed(mesh, "uv1");
            int count = positions.Length / MeshWriter.kVector;
            MeshWriter.check(normals, count, MeshWriter.kVector, "normals");
            MeshWriter.check(colors, count, MeshWriter.kRgba, "colors");
            MeshWriter.check(first, count, MeshWriter.kUv, "uv0");
            MeshWriter.check(second, count, MeshWriter.kUv, "uv1");

            List<GXAttribName> attributes = new List<GXAttribName> { GXAttribName.GX_VA_POS };
            if (normals != null)
                attributes.Add(GXAttribName.GX_VA_NRM);

            if (colors != null)
                attributes.Add(GXAttribName.GX_VA_CLR0);

            if (first != null)
                attributes.Add(GXAttribName.GX_VA_TEX0);

            if (second != null)
                attributes.Add(GXAttribName.GX_VA_TEX1);

            List<GX_Vertex> triangles = new List<GX_Vertex>(count);
            for (int i = 0; i < count; i++)
            {
                GX_Vertex vertex = new GX_Vertex { POS = MeshWriter.vector(positions, i) };
                if (normals != null)
                    vertex.NRM = MeshWriter.vector(normals, i);

                if (colors != null)
                    vertex.CLR0 = new GXColor4(colors[i * MeshWriter.kRgba], colors[i * MeshWriter.kRgba + 1], colors[i * MeshWriter.kRgba + 2], colors[i * MeshWriter.kRgba + 3]);

                if (first != null)
                    vertex.TEX0 = new GXVector2(first[i * MeshWriter.kUv], first[i * MeshWriter.kUv + 1]);

                if (second != null)
                    vertex.TEX1 = new GXVector2(second[i * MeshWriter.kUv], second[i * MeshWriter.kUv + 1]);

                triangles.Add(vertex);
            }

            string cull = mesh.GetProperty("cull").GetString();
            if (!MeshWriter.kCullModes.TryGetValue(cull, out GenCullMode mode))
                throw new BuildException($"unknown cull mode {cull}, use {string.Join(", ", MeshWriter.kCullModes.Keys)}");

            return new HSD_DOBJ
            {
                Mobj = m_sources.material(mesh.GetProperty("material")),
                Pobj = generator(mode).CreatePOBJsFromTriangleList(triangles, attributes.ToArray(), null)
            };
        }

        public void save()
        {
            foreach (POBJ_Generator generator in m_generators.Values)
                generator.SaveChanges();
        }

        private POBJ_Generator generator(GenCullMode mode)
        {
            if (m_generators.TryGetValue(mode, out POBJ_Generator known))
                return known;

            POBJ_Generator created = new POBJ_Generator { VertexColorFormat = (GXCompType)GXCompTypeClr.RGBA8, CullMode = mode };
            m_generators[mode] = created;
            return created;
        }

        private static GXVector3 vector(float[] values, int index) => new GXVector3(values[index * MeshWriter.kVector], values[index * MeshWriter.kVector + 1], values[index * MeshWriter.kVector + 2]);

        private static void check(float[] values, int count, int width, string name)
        {
            if (values != null && values.Length != count * width)
                throw new BuildException($"mesh has {count} positions but {values.Length / width} {name}");
        }
    }
}
