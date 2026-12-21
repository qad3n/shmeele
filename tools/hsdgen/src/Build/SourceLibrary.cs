using System.Collections.Generic;
using System.Text.Json;
using HSDRaw;
using HSDRaw.Common;
using HSDRaw.Common.Animation;
using HSDRaw.Melee.Gr;

namespace HsdGen.Build
{
    // the vanilla archives a kit takes joints, materials and animations from
    internal sealed class SourceLibrary
    {
        private readonly Dictionary<string, SBM_Map_GOBJ[]> m_gobjs = new Dictionary<string, SBM_Map_GOBJ[]>();
        private readonly Dictionary<(string source, int gobj), List<HSD_JOBJ>> m_joints = new Dictionary<(string source, int gobj), List<HSD_JOBJ>>();

        public SourceLibrary(JsonElement table)
        {
            foreach (JsonProperty entry in table.EnumerateObject())
            {
                HSDRawFile file = new HSDRawFile(entry.Value.GetString());
                HSDRootNode node = file["map_head"];
                if (node == null || !(node.Data is SBM_Map_Head head))
                    throw new BuildException($"{entry.Value.GetString()} has no map_head");

                m_gobjs[entry.Name] = head.ModelGroups.Array;
            }
        }

        public HSD_MOBJ material(JsonElement reference)
        {
            HSD_JOBJ joint = this.joint(reference);
            int order = reference.GetProperty("order").GetInt32();
            List<HSD_DOBJ> dobjs = joint.Dobj?.List ?? new List<HSD_DOBJ>();
            if (order < 0 || order >= dobjs.Count)
                throw new BuildException($"material {reference} uses dobj {order} of {dobjs.Count}");

            return dobjs[order].Mobj;
        }

        public HSD_JOBJ joint(JsonElement reference)
        {
            List<HSD_JOBJ> joints = this.joints(reference);
            int index = reference.GetProperty("joint").GetInt32();
            if (index < 0 || index >= joints.Count)
                throw new BuildException($"{reference} uses joint {index} of {joints.Count}");

            return joints[index];
        }

        // the node of animation set zero that runs beside the joint, null when the source has none
        public HSD_AnimJoint jointAnim(JsonElement reference)
        {
            HSD_AnimJoint root = SourceLibrary.first(gobj(reference).JointAnimations);
            return root == null ? null : SourceLibrary.at(root.TreeList, reference.GetProperty("joint").GetInt32());
        }

        public HSD_MatAnimJoint materialAnim(JsonElement reference)
        {
            HSD_MatAnimJoint root = SourceLibrary.first(gobj(reference).MaterialAnimations);
            return root == null ? null : SourceLibrary.at(root.TreeList, reference.GetProperty("joint").GetInt32());
        }

        private List<HSD_JOBJ> joints(JsonElement reference)
        {
            string source = reference.GetProperty("source").GetString();
            int index = reference.GetProperty("gobj").GetInt32();
            if (m_joints.TryGetValue((source, index), out List<HSD_JOBJ> known))
                return known;

            List<HSD_JOBJ> list = gobj(reference).RootNode.TreeList;
            m_joints[(source, index)] = list;
            return list;
        }

        private SBM_Map_GOBJ gobj(JsonElement reference)
        {
            string source = reference.GetProperty("source").GetString();
            if (!m_gobjs.TryGetValue(source, out SBM_Map_GOBJ[] gobjs))
                throw new BuildException($"kit has no source named {source}");

            int index = reference.GetProperty("gobj").GetInt32();
            if (index < 0 || index >= gobjs.Length)
                throw new BuildException($"{reference} uses gobj {index} of {gobjs.Length}");

            return gobjs[index];
        }

        private static T first<T>(HSDNullPointerArrayAccessor<T> sets) where T : HSDAccessor
        {
            T[] array = sets?.Array;
            return array == null || array.Length == 0 ? null : array[0];
        }

        private static T at<T>(List<T> list, int index) where T : class => index < list.Count ? list[index] : null;
    }
}
