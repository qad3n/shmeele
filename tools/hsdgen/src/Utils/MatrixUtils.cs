using System.Numerics;
using HSDRaw.Common;

namespace HsdGen.Utils
{
	internal static class MatrixUtils
	{
		// hsd joints scale then rotate x y z then translate in row vector order
		public static Matrix4x4 local(HSD_JOBJ joint)
		{
			Matrix4x4 scale = Matrix4x4.CreateScale(joint.SX, joint.SY, joint.SZ);
			Matrix4x4 rotation = Matrix4x4.CreateRotationX(joint.RX) * Matrix4x4.CreateRotationY(joint.RY) * Matrix4x4.CreateRotationZ(joint.RZ);
			return scale * rotation * Matrix4x4.CreateTranslation(joint.TX, joint.TY, joint.TZ);
		}
	}
}
