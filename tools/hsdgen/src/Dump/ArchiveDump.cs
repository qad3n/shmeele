using System;
using System.Collections.Generic;
using System.IO;
using System.Numerics;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.Json.Serialization.Metadata;
using HSDRaw;
using HSDRaw.Common;
using HSDRaw.Common.Animation;
using HSDRaw.Melee.Gr;
using HsdGen.Utils;

namespace HsdGen.Dump
{
    internal static class ArchiveDump
    {
        private const int kCameraAnim = 0x14;
        private const int kAnimLoops = 0x28;

        public static void write(string archive, string output, string textures)
        {
            HSDRawFile file = new HSDRawFile(archive);
            ModelDump models = new ModelDump(textures);
            JsonObject result = new JsonObject
            {
                ["file"] = Path.GetFileName(archive),
                ["size"] = new FileInfo(archive).Length
            };

            JsonArray roots = new JsonArray();
            foreach (HSDRootNode root in file.Roots)
            {
                roots.Add(new JsonObject
                {
                    ["name"] = root.Name,
                    ["type"] = root.Data.GetType().Name,
                    ["size"] = root.Data._s.Length
                });
            }
            result["roots"] = roots;

            foreach (HSDRootNode root in file.Roots)
            {
                switch (root.Data)
                {
                    case SBM_Map_Head head:
                        result["map_head"] = ArchiveDump.mapHead(head, models);
                        break;

                    case SBM_Coll_Data collision:
                        result["coll_data"] = CollisionDump.build(collision);
                        break;

                    case SBM_GroundParam param:
                        result["ground_param"] = ArchiveDump.groundParam(param);
                        break;

                    default:
                        if (root.Name.StartsWith("yakumono_param"))
                            result["yakumono_param"] = ArchiveDump.floats(root.Data._s.GetData());

                        break;
                }
            }

            JsonSerializerOptions options = new JsonSerializerOptions { WriteIndented = true, TypeInfoResolver = new DefaultJsonTypeInfoResolver() };
            File.WriteAllText(output, result.ToJsonString(options));
        }

        private static JsonObject mapHead(SBM_Map_Head head, ModelDump models)
        {
            JsonArray points = new JsonArray();
            foreach (SBM_GeneralPoints group in head.GeneralPoints?.Array ?? new SBM_GeneralPoints[0])
                points.Add(ArchiveDump.generalPoints(group));

            JsonArray gobjs = new JsonArray();
            SBM_Map_GOBJ[] groups = head.ModelGroups?.Array ?? new SBM_Map_GOBJ[0];
            for (int i = 0; i < groups.Length; i++)
                gobjs.Add(ArchiveDump.gobj(i, groups[i], models));

            return new JsonObject
            {
                ["general_points"] = points,
                ["gobjs"] = gobjs,
                ["splines"] = head.Splines?.Length ?? 0,
                ["lights"] = head.Lights?.Length ?? 0,
                ["spline_desc"] = head.SplineDesc?.Length ?? 0,
                ["mobjs"] = head.MOBJs?.Length ?? 0
            };
        }

        private static JsonObject generalPoints(SBM_GeneralPoints group)
        {
            List<HSD_JOBJ> joints = group.JOBJReference?.TreeList ?? new List<HSD_JOBJ>();
            Dictionary<HSD_JOBJ, Matrix4x4> worlds = new Dictionary<HSD_JOBJ, Matrix4x4>();
            if (group.JOBJReference != null)
                ArchiveDump.collectWorlds(group.JOBJReference, Matrix4x4.Identity, worlds);

            JsonArray points = new JsonArray();
            foreach (SBM_GeneralPointInfo info in group.Points ?? new SBM_GeneralPointInfo[0])
            {
                JsonObject point = new JsonObject
                {
                    ["joint"] = info.JOBJIndex,
                    ["type"] = (int)info.Type,
                    ["name"] = info.Type.ToString()
                };
                if (info.JOBJIndex >= 0 && info.JOBJIndex < joints.Count)
                {
                    Matrix4x4 world = worlds[joints[info.JOBJIndex]];
                    point["position"] = ModelDump.vector(world.M41, world.M42, world.M43);
                }
                points.Add(point);
            }

            return new JsonObject
            {
                ["joint_count"] = joints.Count,
                ["points"] = points
            };
        }

        private static void collectWorlds(HSD_JOBJ joint, Matrix4x4 parent, Dictionary<HSD_JOBJ, Matrix4x4> worlds)
        {
            for (HSD_JOBJ node = joint; node != null; node = node.Next)
            {
                Matrix4x4 world = MatrixUtils.local(node) * parent;
                worlds[node] = world;
                if (node.Child != null)
                    ArchiveDump.collectWorlds(node.Child, world, worlds);
            }
        }

        private static JsonObject gobj(int index, SBM_Map_GOBJ gobj, ModelDump models)
        {
            JsonObject result = new JsonObject
            {
                ["index"] = index,
                ["joint_anims"] = gobj.JointAnimations?.Length ?? 0,
                ["material_anims"] = gobj.MaterialAnimations?.Length ?? 0,
                ["shape_anims"] = gobj.ShapeAnimations?.Length ?? 0,
                ["camera"] = gobj.Camera != null,
                ["lights"] = gobj.Lights?.Length ?? 0,
                ["coll_links"] = ArchiveDump.links(gobj.CollisionLinks),
                ["coll_links2"] = ArchiveDump.links(gobj.CollisionLinks2),
                ["camera_anim"] = gobj._s.GetReference<HSDAccessor>(ArchiveDump.kCameraAnim) != null,
                ["anim_loops"] = ArchiveDump.bytes(gobj._s.GetReference<HSDAccessor>(ArchiveDump.kAnimLoops)),
                ["joints"] = models.joints(gobj.RootNode)
            };
            if (gobj.Fog != null)
            {
                HSD_FogDesc fog = gobj.Fog;
                result["fog"] = new JsonObject
                {
                    ["type"] = fog.Type.ToString(),
                    ["start"] = fog.Start,
                    ["end"] = fog.End,
                    ["color"] = ModelDump.color(fog.Color.R, fog.Color.G, fog.Color.B, fog.Color.A)
                };
            }
            if (gobj.JointAnimations != null)
            {
                JsonArray frames = new JsonArray();
                foreach (HSD_AnimJoint anim in gobj.JointAnimations.Array)
                    frames.Add(ArchiveDump.animSummary(anim));

                result["joint_anim_summary"] = frames;
            }
            return result;
        }

        private static JsonArray bytes(HSDAccessor data)
        {
            JsonArray result = new JsonArray();
            if (data == null)
                return result;

            foreach (byte value in data._s.GetData())
                result.Add(value);

            return result;
        }

        private static JsonArray links(HSDArrayAccessor<SBM_Map_GOBJ_CollisionLink> source)
        {
            JsonArray result = new JsonArray();
            foreach (SBM_Map_GOBJ_CollisionLink link in source?.Array ?? new SBM_Map_GOBJ_CollisionLink[0])
                result.Add(new JsonArray(link.CollisionIndex, link.UnknownIndex, link.JOBJIndex));

            return result;
        }

        private static string animSummary(HSD_AnimJoint anim)
        {
            if (anim == null)
                return "null";

            int tracks = 0;
            float frames = 0;
            foreach (HSD_AnimJoint node in anim.TreeList)
            {
                if (node.AOBJ == null)
                    continue;

                frames = Math.Max(frames, node.AOBJ.EndFrame);
                tracks += node.AOBJ.FObjDesc?.List.Count ?? 0;
            }
            return $"{anim.TreeList.Count} joints {tracks} tracks {frames} frames";
        }

        private static JsonObject groundParam(SBM_GroundParam param)
        {
            JsonArray rows = new JsonArray();
            foreach (SBM_GroundBGM row in param.BGMData ?? new SBM_GroundBGM[0])
            {
                rows.Add(new JsonObject
                {
                    ["stage_kind"] = row.GrKind,
                    ["main_music"] = row.MainMusic,
                    ["alt_music"] = row.AltMusic,
                    ["sd_main"] = row.SuddenDeathMainMusic,
                    ["sd_alt"] = row.SuddenDeathAltMusic,
                    ["behavior"] = row.SongBehaviorFlag,
                    ["alt_chance"] = row.ChanceToPlayAltSong
                });
            }

            return new JsonObject
            {
                ["stage_scale"] = param.StageScale,
                ["shadow_alpha"] = param.ShadowAlpha,
                ["fov"] = param.FieldOfView,
                ["camera_distance"] = new JsonArray(param.CameraDistanceMin, param.CameraDistanceMax),
                ["tilt_scale"] = param.TiltScale,
                ["rotation"] = new JsonArray(param.VerticalRotation, param.HorizontalRotation),
                ["fixedness"] = param.Fixedness,
                ["bubble"] = param.BubbleMultiplier,
                ["camera_speed"] = param.CameraSpeedSmoothness,
                ["pause_z"] = new JsonArray(param.PauseMinZ, param.PauseInitialZ, param.PauseMaxZ),
                ["rows"] = rows,
                ["raw"] = ArchiveDump.floats(param._s.GetData())
            };
        }

        private static JsonArray floats(byte[] data)
        {
            const int kWord = 4;
            JsonArray result = new JsonArray();
            for (int i = 0; i + kWord <= data.Length; i += kWord)
            {
                uint word = (uint)(data[i] << 24 | data[i + 1] << 16 | data[i + 2] << 8 | data[i + 3]);
                float value = BitConverter.Int32BitsToSingle((int)word);
                result.Add($"{i:X2}: {word:X8} {value:G6}");
            }
            return result;
        }
    }
}
