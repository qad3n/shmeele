using System.Collections.Generic;
using System.Text.Json;
using HSDRaw;
using HSDRaw.Common;
using HSDRaw.Common.Animation;
using HSDRaw.Melee.Gr;
using HSDRaw.Tools;

namespace HsdGen.Build
{
    // rebuilds map gobjs from kit nodes: vanilla meshes re-encoded with their own materials and vanilla joints grafted with their animations
    internal static class KitWriter
    {
        private const int kLoopFlags = 0x28;
        private const int kLoopBytes = 4;
        private const int kRootShift = 10;
        private const JOBJ_FLAG kPasses = JOBJ_FLAG.OPA | JOBJ_FLAG.XLU | JOBJ_FLAG.TEXEDGE;
        private const JOBJ_FLAG kRootPasses = JOBJ_FLAG.ROOT_OPA | JOBJ_FLAG.ROOT_XLU | JOBJ_FLAG.ROOT_TEXEDGE;
        private const JOBJ_FLAG kShading = JOBJ_FLAG.LIGHTING | JOBJ_FLAG.SPECULAR | JOBJ_FLAG.TEXGEN;
        private static readonly Dictionary<string, JointTrackType> kTracks = new Dictionary<string, JointTrackType>
        {
            { "rotate_x", JointTrackType.HSD_A_J_ROTX },
            { "rotate_y", JointTrackType.HSD_A_J_ROTY },
            { "rotate_z", JointTrackType.HSD_A_J_ROTZ },
            { "translate_x", JointTrackType.HSD_A_J_TRAX },
            { "translate_y", JointTrackType.HSD_A_J_TRAY },
            { "translate_z", JointTrackType.HSD_A_J_TRAZ }
        };

        public static void write(SBM_Map_Head head, JsonElement kit)
        {
            SourceLibrary sources = new SourceLibrary(kit.GetProperty("sources"));
            MeshWriter meshes = new MeshWriter(sources);
            SBM_Map_GOBJ[] gobjs = head.ModelGroups.Array;
            List<HSD_MOBJ> shadowed = new List<HSD_MOBJ>();
            foreach (JsonElement item in kit.GetProperty("gobjs").EnumerateArray())
            {
                int index = item.GetProperty("index").GetInt32();
                if (index < 0 || index >= gobjs.Length)
                    throw new BuildException($"kit fills gobj {index} of {gobjs.Length}");

                KitWriter.fill(gobjs[index], item.GetProperty("nodes"), sources, meshes, shadowed);
                head.ModelGroups.Set(index, gobjs[index]);
            }
            meshes.save();

            if (kit.TryGetProperty("strip", out JsonElement stripped))
            {
                foreach (JsonElement item in stripped.EnumerateArray())
                    KitWriter.strip(gobjs, item.GetInt32(), head);
            }

            // the game marks these materials to receive fighter shadows and the old list would keep the replaced model alive
            head.MOBJs = new HSDFixedLengthPointerArrayAccessor<HSD_MOBJ> { Array = shadowed.ToArray() };
        }

        private static void fill(SBM_Map_GOBJ gobj, JsonElement nodes, SourceLibrary sources, MeshWriter meshes, List<HSD_MOBJ> shadowed)
        {
            HSD_JOBJ root = gobj.RootNode;
            HSD_AnimJoint anims = new HSD_AnimJoint();
            HSD_MatAnimJoint materials = new HSD_MatAnimJoint();
            root.Child = null;
            root.Flags &= ~KitWriter.kRootPasses;
            bool animated = false;
            foreach (JsonElement node in nodes.EnumerateArray())
            {
                HSD_JOBJ joint = KitWriter.joint(node);
                HSD_AnimJoint anim = new HSD_AnimJoint();
                HSD_MatAnimJoint material = new HSD_MatAnimJoint();
                if (node.TryGetProperty("meshes", out JsonElement list))
                    KitWriter.addMeshes(joint, list, sources, meshes);

                if (node.TryGetProperty("shadow", out JsonElement shadow) && shadow.GetBoolean())
                    KitWriter.addMaterials(joint, shadowed);

                if (node.TryGetProperty("anim", out JsonElement motion))
                {
                    anim.AOBJ = KitWriter.motion(motion);
                    animated = true;
                }

                if (node.TryGetProperty("graft", out JsonElement graft))
                    animated |= KitWriter.graft(joint, anim, material, graft, sources);

                root.Flags |= KitWriter.rootPasses(joint);
                root.AddChild(joint);
                anims.AddChild(anim);
                materials.AddChild(material);
            }

            gobj.ShapeAnimations = null;
            if (!animated)
            {
                gobj.JointAnimations = null;
                gobj.MaterialAnimations = null;
                return;
            }

            gobj.JointAnimations = new HSDNullPointerArrayAccessor<HSD_AnimJoint> { Array = new[] { anims } };
            gobj.MaterialAnimations = new HSDNullPointerArrayAccessor<HSD_MatAnimJoint> { Array = new[] { materials } };

            // one byte per animation set, non zero loops the set
            byte[] loops = new byte[KitWriter.kLoopBytes];
            loops[0] = 1;
            gobj._s.SetReferenceStruct(KitWriter.kLoopFlags, new HSDStruct(loops));
        }

        // keeps the joints and their animation so stage code that waits on it runs as before but draws nothing
        private static void strip(SBM_Map_GOBJ[] gobjs, int index, SBM_Map_Head head)
        {
            if (index < 0 || index >= gobjs.Length)
                throw new BuildException($"kit strips gobj {index} of {gobjs.Length}");

            SBM_Map_GOBJ gobj = gobjs[index];
            foreach (HSD_JOBJ joint in gobj.RootNode.TreeList)
                joint.Dobj = null;

            gobj.MaterialAnimations = null;
            gobj.ShapeAnimations = null;
            head.ModelGroups.Set(index, gobj);
        }

        private static HSD_JOBJ joint(JsonElement node)
        {
            const int kAxes = 3;
            float[] translate = Scene.floats(node, "translate", kAxes);
            float[] rotate = Scene.floats(node, "rotate", kAxes);
            float[] scale = Scene.floats(node, "scale", kAxes);
            return new HSD_JOBJ
            {
                Flags = JOBJ_FLAG.CLASSICAL_SCALING,
                TX = translate[0],
                TY = translate[1],
                TZ = translate[2],
                RX = rotate[0],
                RY = rotate[1],
                RZ = rotate[2],
                SX = scale[0],
                SY = scale[1],
                SZ = scale[2]
            };
        }

        private static void addMeshes(HSD_JOBJ joint, JsonElement list, SourceLibrary sources, MeshWriter meshes)
        {
            HSD_DOBJ last = null;
            foreach (JsonElement item in list.EnumerateArray())
            {
                HSD_DOBJ dobj = meshes.build(item);
                if (last == null)
                    joint.Dobj = dobj;
                else
                    last.Next = dobj;

                last = dobj;

                // the vanilla joint a material comes from already carries the draw passes its materials need
                joint.Flags |= sources.joint(item.GetProperty("material")).Flags & (KitWriter.kPasses | KitWriter.kShading);
            }
        }

        private static void addMaterials(HSD_JOBJ joint, List<HSD_MOBJ> materials)
        {
            foreach (HSD_DOBJ dobj in joint.Dobj.List)
            {
                if (!materials.Contains(dobj.Mobj))
                    materials.Add(dobj.Mobj);
            }
        }

        // hangs a copy of a vanilla joint and its subtree under the node with the animation nodes that run beside it
        private static bool graft(HSD_JOBJ joint, HSD_AnimJoint anim, HSD_MatAnimJoint material, JsonElement reference, SourceLibrary sources)
        {
            HSD_JOBJ copy = KitWriter.detached(sources.joint(reference));
            joint.Child = copy;
            joint.Flags |= KitWriter.rootPasses(copy);

            HSD_AnimJoint sourceAnim = sources.jointAnim(reference);
            HSD_MatAnimJoint sourceMaterial = sources.materialAnim(reference);
            if (sourceAnim != null)
                anim.Child = KitWriter.detached(sourceAnim);

            if (sourceMaterial != null)
                material.Child = KitWriter.detached(sourceMaterial);

            return sourceAnim != null || sourceMaterial != null;
        }

        // a list node shares its struct with the source tree so the copy drops the siblings and keeps the children
        private static T detached<T>(T source) where T : HSDListAccessor<T>, new()
        {
            T copy = new T();
            copy._s = new HSDStruct((byte[])source._s.GetData().Clone());
            foreach (KeyValuePair<int, HSDStruct> reference in source._s.References)
                copy._s.SetReferenceStruct(reference.Key, reference.Value);

            copy.Next = null;
            return copy;
        }

        private static JOBJ_FLAG rootPasses(HSD_JOBJ joint)
        {
            JOBJ_FLAG passes = joint.Flags & KitWriter.kRootPasses;
            foreach (HSD_JOBJ node in joint.TreeList)
                passes |= (JOBJ_FLAG)((int)(node.Flags & KitWriter.kPasses) << KitWriter.kRootShift);

            return passes;
        }

        private static HSD_AOBJ motion(JsonElement motion)
        {
            HSD_AOBJ aobj = new HSD_AOBJ
            {
                Flags = AOBJ_Flags.ANIM_LOOP,
                EndFrame = motion.GetProperty("frames").GetSingle()
            };
            foreach (JsonElement track in motion.GetProperty("tracks").EnumerateArray())
            {
                string name = track.GetProperty("type").GetString();
                if (!KitWriter.kTracks.TryGetValue(name, out JointTrackType type))
                    throw new BuildException($"unknown animation track {name}, use {string.Join(", ", KitWriter.kTracks.Keys)}");

                List<FOBJKey> keys = new List<FOBJKey>();
                foreach (JsonElement key in track.GetProperty("keys").EnumerateArray())
                {
                    const int kSlope = 2;
                    float[] values = Scene.floats(key);
                    keys.Add(new FOBJKey
                    {
                        Frame = values[0],
                        Value = values[1],
                        Tan = values.Length > kSlope ? values[kSlope] : 0,
                        InterpolationType = GXInterpolationType.HSD_A_OP_SPL
                    });
                }
                aobj.AddTrack((byte)type, keys);
            }
            return aobj;
        }
    }
}
