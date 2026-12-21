using System;
using System.Collections.Generic;
using System.IO;
using System.Numerics;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.Json.Serialization.Metadata;
using HSDRaw;
using HSDRaw.Common;
using HSDRaw.Common.Animation;
using HSDRaw.GX;
using HSDRaw.Melee.Gr;
using HSDRaw.Tools;
using HsdGen.Images;
using HsdGen.Utils;

namespace HsdGen.Export
{
    // writes every mesh of an archive as world space triangles with decoded textures so any stage can be rendered offline
    internal sealed class SceneExport
    {
        private const int kCorners = 3;
        private const int kQuad = 4;
        private const float kByte = 255f;

        private readonly string m_folder;
        private readonly Dictionary<string, string> m_images = new Dictionary<string, string>();

        private SceneExport(string folder)
        {
            m_folder = folder;
        }

        public static void write(string archive, string folder)
        {
            Directory.CreateDirectory(folder);
            HSDRawFile file = new HSDRawFile(archive);
            HSDRootNode node = file["map_head"];
            if (node == null || !(node.Data is SBM_Map_Head head))
                throw new Build.BuildException($"{archive} has no map_head");

            SceneExport export = new SceneExport(folder);
            JsonArray gobjs = new JsonArray();
            SBM_Map_GOBJ[] groups = head.ModelGroups?.Array ?? new SBM_Map_GOBJ[0];
            for (int i = 0; i < groups.Length; i++)
                gobjs.Add(export.gobj(i, groups[i]));

            JsonObject result = new JsonObject
            {
                ["file"] = Path.GetFileName(archive),
                ["stage_scale"] = file["grGroundParam"]?.Data is SBM_GroundParam param ? param.StageScale : 1,
                ["gobjs"] = gobjs
            };
            JsonSerializerOptions options = new JsonSerializerOptions { TypeInfoResolver = new DefaultJsonTypeInfoResolver() };
            File.WriteAllText(Path.Combine(folder, "scene.json"), result.ToJsonString(options));
        }

        private JsonObject gobj(int index, SBM_Map_GOBJ gobj)
        {
            JsonArray joints = new JsonArray();
            JsonArray meshes = new JsonArray();
            HSD_JOBJ root = gobj.RootNode;
            if (root != null)
            {
                List<HSD_JOBJ> list = root.TreeList;
                Dictionary<HSD_JOBJ, int> indices = new Dictionary<HSD_JOBJ, int>();
                for (int i = 0; i < list.Count; i++)
                    indices[list[i]] = i;

                Dictionary<HSD_JOBJ, Matrix4x4> worlds = new Dictionary<HSD_JOBJ, Matrix4x4>();
                SceneExport.collect(root, Matrix4x4.Identity, worlds);
                int[] tracks = SceneExport.tracks(gobj, list.Count);
                int[] materialTracks = SceneExport.materialTracks(gobj, list.Count);
                walk(root, -1, false, indices, worlds, tracks, materialTracks, joints, meshes);
            }

            return new JsonObject
            {
                ["index"] = index,
                ["joint_anims"] = gobj.JointAnimations?.Length ?? 0,
                ["material_anims"] = gobj.MaterialAnimations?.Length ?? 0,
                ["joints"] = joints,
                ["meshes"] = meshes
            };
        }

        private static void collect(HSD_JOBJ joint, Matrix4x4 parent, Dictionary<HSD_JOBJ, Matrix4x4> worlds)
        {
            for (HSD_JOBJ node = joint; node != null; node = node.Next)
            {
                Matrix4x4 world = MatrixUtils.local(node) * parent;
                worlds[node] = world;
                if (node.Child != null)
                    SceneExport.collect(node.Child, world, worlds);
            }
        }

        // joint animation track count per joint over every animation set
        private static int[] tracks(SBM_Map_GOBJ gobj, int count)
        {
            int[] result = new int[count];
            if (gobj.JointAnimations == null)
                return result;

            foreach (HSD_AnimJoint anim in gobj.JointAnimations.Array)
            {
                if (anim == null)
                    continue;

                List<HSD_AnimJoint> nodes = anim.TreeList;
                for (int i = 0; i < nodes.Count && i < count; i++)
                    result[i] += nodes[i].AOBJ?.FObjDesc?.List.Count ?? 0;
            }
            return result;
        }

        private static int[] materialTracks(SBM_Map_GOBJ gobj, int count)
        {
            int[] result = new int[count];
            if (gobj.MaterialAnimations == null)
                return result;

            foreach (HSD_MatAnimJoint anim in gobj.MaterialAnimations.Array)
            {
                if (anim == null)
                    continue;

                List<HSD_MatAnimJoint> nodes = anim.TreeList;
                for (int i = 0; i < nodes.Count && i < count; i++)
                {
                    if (nodes[i].MaterialAnimation != null)
                        result[i] += nodes[i].MaterialAnimation.List.Count;
                }
            }
            return result;
        }

        private void walk(HSD_JOBJ joint, int parent, bool hidden, Dictionary<HSD_JOBJ, int> indices, Dictionary<HSD_JOBJ, Matrix4x4> worlds, int[] tracks, int[] materialTracks, JsonArray joints, JsonArray meshes)
        {
            for (HSD_JOBJ node = joint; node != null; node = node.Next)
            {
                int index = indices[node];
                Matrix4x4 world = worlds[node];
                bool concealed = hidden || node.Flags.HasFlag(JOBJ_FLAG.HIDDEN);
                joints.Add(new JsonObject
                {
                    ["index"] = index,
                    ["parent"] = parent,
                    ["flags"] = node.Flags.ToString(),
                    ["hidden"] = concealed,
                    ["translate"] = Dump.ModelDump.vector(node.TX, node.TY, node.TZ),
                    ["rotate"] = Dump.ModelDump.vector(node.RX, node.RY, node.RZ),
                    ["scale"] = Dump.ModelDump.vector(node.SX, node.SY, node.SZ),
                    ["world"] = Dump.ModelDump.vector(world.M41, world.M42, world.M43),
                    ["tracks"] = tracks[index],
                    ["material_tracks"] = materialTracks[index]
                });

                // a joint with a spline or particle keeps something other than a dobj at this offset
                bool plain = !node.Flags.HasFlag(JOBJ_FLAG.SPLINE) && !node.Flags.HasFlag(JOBJ_FLAG.PTCL);
                if (plain && node.Dobj != null)
                {
                    int order = 0;
                    foreach (HSD_DOBJ dobj in node.Dobj.List)
                        mesh(dobj, index, order++, concealed, world, worlds, meshes);
                }

                if (node.Child != null)
                    walk(node.Child, index, concealed, indices, worlds, tracks, materialTracks, joints, meshes);
            }
        }

        private void mesh(HSD_DOBJ dobj, int joint, int order, bool hidden, Matrix4x4 world, Dictionary<HSD_JOBJ, Matrix4x4> worlds, JsonArray meshes)
        {
            HSD_MOBJ mobj = dobj.Mobj;
            if (mobj == null || dobj.Pobj == null)
                return;

            List<HSD_TOBJ> textures = new List<HSD_TOBJ>();
            if (mobj.Textures != null)
                textures.AddRange(mobj.Textures.List);

            List<float> positions = new List<float>();
            List<float> normals = new List<float>();
            List<float> colors = new List<float>();
            List<float> first = new List<float>();
            List<float> second = new List<float>();
            List<float> rawFirst = new List<float>();
            List<float> rawSecond = new List<float>();
            bool colored = false;
            bool shaded = false;
            JsonArray attributes = new JsonArray();
            foreach (GX_Attribute attribute in dobj.Pobj.ToGXAttributes())
            {
                if (attribute.AttributeName != GXAttribName.GX_VA_NULL)
                    attributes.Add(attribute.AttributeName.ToString());
            }
            bool cullFront = false;
            bool cullBack = false;
            foreach (HSD_POBJ pobj in dobj.Pobj.List)
            {
                colored |= pobj.HasAttribute(GXAttribName.GX_VA_CLR0);
                shaded |= pobj.HasAttribute(GXAttribName.GX_VA_NRM);
                cullFront |= pobj.Flags.HasFlag(POBJ_FLAG.CULLFRONT);
                cullBack |= pobj.Flags.HasFlag(POBJ_FLAG.CULLBACK);
                Matrix4x4 bound = world;
                HSD_JOBJ single = pobj.SingleBoundJOBJ;
                if (single != null && worlds.TryGetValue(single, out Matrix4x4 singleWorld))
                    bound = singleWorld;

                GX_DisplayList list = pobj.ToDisplayList();
                foreach (GX_PrimitiveGroup group in list.Primitives)
                {
                    GX_DisplayList one = new GX_DisplayList();
                    one.Attributes.AddRange(list.Attributes);
                    one.Primitives.Add(group);
                    GX_Vertex[] vertices = GX_VertexAccessor.GetDecodedVertices(one, pobj);
                    foreach (int i in SceneExport.triangles(group.PrimitiveType, vertices.Length))
                    {
                        GX_Vertex vertex = vertices[i];
                        Vector3 position = Vector3.Transform(new Vector3(vertex.POS.X, vertex.POS.Y, vertex.POS.Z), bound);
                        Vector3 normal = Vector3.TransformNormal(new Vector3(vertex.NRM.X, vertex.NRM.Y, vertex.NRM.Z), bound);
                        positions.Add(position.X);
                        positions.Add(position.Y);
                        positions.Add(position.Z);
                        normals.Add(normal.X);
                        normals.Add(normal.Y);
                        normals.Add(normal.Z);
                        colors.Add(vertex.CLR0.R);
                        colors.Add(vertex.CLR0.G);
                        colors.Add(vertex.CLR0.B);
                        colors.Add(vertex.CLR0.A);
                        SceneExport.coordinate(first, vertex.TEX0, textures.Count > 0 ? textures[0] : null);
                        SceneExport.coordinate(second, vertex.TEX1, textures.Count > 1 ? textures[1] : null);
                        rawFirst.Add(vertex.TEX0.X);
                        rawFirst.Add(vertex.TEX0.Y);
                        rawSecond.Add(vertex.TEX1.X);
                        rawSecond.Add(vertex.TEX1.Y);
                    }
                }
            }

            JsonArray maps = new JsonArray();
            foreach (HSD_TOBJ tobj in textures)
                maps.Add(texture(tobj));

            HSD_Material material = mobj.Material;
            JsonObject entry = new JsonObject
            {
                ["joint"] = joint,
                ["order"] = order,
                ["hidden"] = hidden,
                ["render"] = mobj.RenderFlags.ToString(),
                ["colored"] = colored,
                ["shaded"] = shaded,
                ["attributes"] = attributes,
                ["cull_front"] = cullFront,
                ["cull_back"] = cullBack,
                ["diffuse"] = Dump.ModelDump.color(material.DIF_R, material.DIF_G, material.DIF_B, material.DIF_A),
                ["ambient"] = Dump.ModelDump.color(material.AMB_R, material.AMB_G, material.AMB_B, material.AMB_A),
                ["alpha"] = material.Alpha,
                ["textures"] = maps,
                ["count"] = positions.Count / SceneExport.kCorners,
                ["positions"] = SceneExport.pack(positions),
                ["normals"] = SceneExport.pack(normals),
                ["colors"] = SceneExport.pack(colors),
                ["uv0"] = SceneExport.pack(first),
                ["uv1"] = SceneExport.pack(second),
                ["raw_uv0"] = SceneExport.pack(rawFirst),
                ["raw_uv1"] = SceneExport.pack(rawSecond)
            };
            HSD_PEDesc pixel = mobj.PEDesc;
            if (pixel != null)
            {
                entry["pe"] = new JsonObject
                {
                    ["src"] = pixel.SrcFactor.ToString(),
                    ["dst"] = pixel.DstFactor.ToString(),
                    ["alpha_comp"] = pixel.AlphaComp0.ToString(),
                    ["alpha_ref"] = pixel.AlphaRef0
                };
            }
            meshes.Add(entry);
        }

        // the texture matrix HSD_TObjSetupMtx builds, applied here so the reader needs no tobj math
        private static void coordinate(List<float> target, GXVector2 uv, HSD_TOBJ tobj)
        {
            if (tobj == null)
            {
                target.Add(uv.X);
                target.Add(uv.Y);
                return;
            }

            float scaleS = Math.Abs(tobj.SX) < float.Epsilon ? 0 : tobj.RepeatS / tobj.SX;
            float scaleT = Math.Abs(tobj.SY) < float.Epsilon ? 0 : tobj.RepeatT / tobj.SY;
            float mirror = tobj.WrapT == GXWrapMode.MIRROR && scaleT != 0 ? 1 / scaleT : 0;
            float s = uv.X - tobj.TX;
            float t = uv.Y - (tobj.TY + mirror);
            float cos = (float)Math.Cos(-tobj.RZ);
            float sin = (float)Math.Sin(-tobj.RZ);
            target.Add((s * cos - t * sin) * scaleS);
            target.Add((s * sin + t * cos) * scaleT);
        }

        private JsonObject texture(HSD_TOBJ tobj)
        {
            JsonObject result = new JsonObject
            {
                ["coord"] = tobj.CoordType.ToString(),
                ["color_op"] = tobj.ColorOperation.ToString(),
                ["alpha_op"] = tobj.AlphaOperation.ToString(),
                ["blending"] = tobj.Blending,
                ["wrap_s"] = tobj.WrapS.ToString(),
                ["wrap_t"] = tobj.WrapT.ToString(),
                ["tev"] = tobj.TEV != null
            };
            HSD_Image image = tobj.ImageData;
            if (image != null)
            {
                result["format"] = image.Format.ToString();
                result["width"] = image.Width;
                result["height"] = image.Height;
                result["file"] = picture(tobj);
            }
            return result;
        }

        private string picture(HSD_TOBJ tobj)
        {
            HSD_Image image = tobj.ImageData;
            string palette = tobj.TlutData == null ? string.Empty : Convert.ToHexString(SHA1.HashData(tobj.TlutData._s.GetData()));
            string hash = $"{image.Width} {image.Height} {(int)image.Format} {Convert.ToHexString(SHA1.HashData(image.ImageData))} {palette}";
            if (m_images.TryGetValue(hash, out string known))
                return known;

            string name = $"tex{m_images.Count:D3}_{image.Format}_{image.Width}x{image.Height}.png";
            m_images[hash] = name;
            Png.write(Path.Combine(m_folder, name), tobj.GetDecodedImageData(), image.Width, image.Height);
            return name;
        }

        private static IEnumerable<int> triangles(GXPrimitiveType type, int count)
        {
            switch (type)
            {
                case GXPrimitiveType.Triangles:
                    for (int i = 0; i < count - count % SceneExport.kCorners; i++)
                        yield return i;

                    break;

                case GXPrimitiveType.TriangleStrip:
                    for (int i = 0; i + SceneExport.kCorners <= count; i++)
                    {
                        bool odd = i % 2 == 1;
                        yield return i;
                        yield return odd ? i + 2 : i + 1;
                        yield return odd ? i + 1 : i + 2;
                    }
                    break;

                case GXPrimitiveType.TriangleFan:
                    for (int i = 1; i + 1 < count; i++)
                    {
                        yield return 0;
                        yield return i;
                        yield return i + 1;
                    }
                    break;

                case GXPrimitiveType.Quads:
                    for (int i = 0; i + SceneExport.kQuad <= count; i += SceneExport.kQuad)
                    {
                        yield return i;
                        yield return i + 1;
                        yield return i + 2;
                        yield return i;
                        yield return i + 2;
                        yield return i + 3;
                    }
                    break;
            }
        }

        private static string pack(List<float> values)
        {
            byte[] bytes = new byte[values.Count * sizeof(float)];
            Buffer.BlockCopy(values.ToArray(), 0, bytes, 0, bytes.Length);
            return Convert.ToBase64String(bytes);
        }
    }
}
