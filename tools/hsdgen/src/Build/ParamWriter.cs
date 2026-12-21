using HSDRaw;
using HSDRaw.Melee.Gr;

namespace HsdGen.Build
{
    // gives the stage the camera feel of another archive and leaves its scale, shadows, items and music rows alone
    internal static class ParamWriter
    {
        private const int kCameraStart = 0x08;
        private const int kCameraEnd = 0x68;

        public static void copyCamera(SBM_GroundParam param, string donor)
        {
            HSDRawFile file = new HSDRawFile(donor);
            HSDRootNode node = file["grGroundParam"];
            if (node == null || !(node.Data is SBM_GroundParam source))
                throw new BuildException($"{donor} has no grGroundParam");

            int length = ParamWriter.kCameraEnd - ParamWriter.kCameraStart;
            param._s.SetSubData(source._s.GetSubData(ParamWriter.kCameraStart, length), ParamWriter.kCameraStart, length, 0);
        }
    }
}
