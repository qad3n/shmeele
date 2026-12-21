using System;
using System.Collections.Generic;
using System.IO;
using System.Numerics;
using System.Security.Cryptography;
using System.Text.Json.Nodes;
using HSDRaw.Common;
using HSDRaw.GX;
using HSDRaw.Tools;
using HsdGen.Images;
using HsdGen.Utils;

namespace HsdGen.Dump
{
	internal sealed class ModelDump
	{
		private readonly string m_textures;
		private readonly Dictionary<string, string> m_written = new Dictionary<string, string>();

		public ModelDump(string textures)
		{
			m_textures = textures;
		}

		public JsonArray joints(HSD_JOBJ root)
		{
			JsonArray result = new JsonArray();
			if (root == null)
				return result;

			List<HSD_JOBJ> list = root.TreeList;
			Dictionary<HSD_JOBJ, int> indices = new Dictionary<HSD_JOBJ, int>();
			for (int i = 0; i < list.Count; i++)
				indices[list[i]] = i;

			walk(root, -1, Matrix4x4.Identity, indices, result);
			return result;
		}

		private void walk(HSD_JOBJ joint, int parent, Matrix4x4 parentWorld, Dictionary<HSD_JOBJ, int> indices, JsonArray result)
		{
			for (HSD_JOBJ node = joint; node != null; node = node.Next)
			{
				Matrix4x4 world = MatrixUtils.local(node) * parentWorld;
				int index = indices[node];
				JsonObject entry = new JsonObject
				{
					["index"] = index,
					["parent"] = parent,
					["flags"] = $"0x{(int)node.Flags:X8}",
					["flag_names"] = node.Flags.ToString(),
					["translate"] = ModelDump.vector(node.TX, node.TY, node.TZ),
					["rotate"] = ModelDump.vector(node.RX, node.RY, node.RZ),
					["scale"] = ModelDump.vector(node.SX, node.SY, node.SZ),
					["world"] = ModelDump.vector(world.M41, world.M42, world.M43)
				};
				JsonArray dobjs = new JsonArray();
				if (node.Dobj != null)
				{
					foreach (HSD_DOBJ dobj in node.Dobj.List)
						dobjs.Add(this.dobj(dobj));
				}
				entry["dobjs"] = dobjs;
				result.Add(entry);

				if (node.Child != null)
					walk(node.Child, index, world, indices, result);
			}
		}

		private JsonObject dobj(HSD_DOBJ dobj)
		{
			JsonObject result = new JsonObject();
			HSD_MOBJ mobj = dobj.Mobj;
			if (mobj != null)
				result["mobj"] = material(mobj);

			JsonArray pobjs = new JsonArray();
			if (dobj.Pobj != null)
			{
				foreach (HSD_POBJ pobj in dobj.Pobj.List)
					pobjs.Add(polygon(pobj));
			}
			result["pobjs"] = pobjs;
			return result;
		}

		private JsonObject material(HSD_MOBJ mobj)
		{
			JsonObject result = new JsonObject
			{
				["render_flags"] = $"0x{(uint)mobj.RenderFlags:X8}",
				["render_names"] = mobj.RenderFlags.ToString()
			};
			HSD_Material colors = mobj.Material;
			if (colors != null)
			{
				result["ambient"] = ModelDump.color(colors.AMB_R, colors.AMB_G, colors.AMB_B, colors.AMB_A);
				result["diffuse"] = ModelDump.color(colors.DIF_R, colors.DIF_G, colors.DIF_B, colors.DIF_A);
				result["specular"] = ModelDump.color(colors.SPC_R, colors.SPC_G, colors.SPC_B, colors.SPC_A);
				result["alpha"] = colors.Alpha;
				result["shininess"] = colors.Shininess;
			}

			HSD_PEDesc pixel = mobj.PEDesc;
			if (pixel != null)
			{
				result["pe"] = new JsonObject
				{
					["flags"] = pixel.Flags.ToString(),
					["alpha_ref0"] = pixel.AlphaRef0,
					["alpha_ref1"] = pixel.AlphaRef1,
					["blend"] = pixel.BlendMode.ToString(),
					["src"] = pixel.SrcFactor.ToString(),
					["dst"] = pixel.DstFactor.ToString(),
					["depth"] = pixel.DepthFunction.ToString(),
					["alpha_comp0"] = pixel.AlphaComp0.ToString(),
					["alpha_op"] = pixel.AlphaOp.ToString(),
					["alpha_comp1"] = pixel.AlphaComp1.ToString()
				};
			}

			JsonArray textures = new JsonArray();
			if (mobj.Textures != null)
			{
				foreach (HSD_TOBJ tobj in mobj.Textures.List)
					textures.Add(texture(tobj));
			}
			result["textures"] = textures;
			return result;
		}

		private JsonObject texture(HSD_TOBJ tobj)
		{
			JsonObject result = new JsonObject
			{
				["map"] = tobj.TexMapID.ToString(),
				["gen_src"] = tobj.GXTexGenSrc.ToString(),
				["flags"] = $"0x{(int)tobj.Flags:X8}",
				["coord"] = tobj.CoordType.ToString(),
				["color_op"] = tobj.ColorOperation.ToString(),
				["alpha_op"] = tobj.AlphaOperation.ToString(),
				["lightmap"] = lightmaps(tobj),
				["blending"] = tobj.Blending,
				["wrap"] = $"{tobj.WrapS} {tobj.WrapT}",
				["repeat"] = $"{tobj.RepeatS} {tobj.RepeatT}",
				["mag"] = tobj.MagFilter.ToString(),
				["scale"] = ModelDump.vector(tobj.SX, tobj.SY, tobj.SZ),
				["translate"] = ModelDump.vector(tobj.TX, tobj.TY, tobj.TZ),
				["has_lod"] = tobj.LOD != null,
				["has_tev"] = tobj.TEV != null
			};
			HSD_Image image = tobj.ImageData;
			if (image != null)
			{
				result["format"] = image.Format.ToString();
				result["size"] = $"{image.Width}x{image.Height}";
				result["mipmaps"] = image.MaxLOD;
				result["file"] = export(tobj);
			}
			if (tobj.TlutData != null)
				result["tlut"] = $"{tobj.TlutData.Format} {tobj.TlutData.ColorCount}";

			return result;
		}

		private static string lightmaps(HSD_TOBJ tobj)
		{
			List<string> names = new List<string>();
			if (tobj.DiffuseLightmap)
				names.Add("diffuse");

			if (tobj.SpecularLightmap)
				names.Add("specular");

			if (tobj.AmbientLightmap)
				names.Add("ambient");

			if (tobj.ExtLightmap)
				names.Add("ext");

			if (tobj.ShadowLightmap)
				names.Add("shadow");

			return string.Join(" ", names);
		}

		private string export(HSD_TOBJ tobj)
		{
			HSD_Image image = tobj.ImageData;
			string hash = $"{image.Width} {image.Height} {(int)image.Format} {Convert.ToHexString(SHA1.HashData(image.ImageData))}";
			if (m_written.TryGetValue(hash, out string known))
				return known;

			string name = $"tex{m_written.Count:D3}_{image.Format}_{image.Width}x{image.Height}.png";
			m_written[hash] = name;
			if (m_textures == null)
				return name;

			byte[] bgra = tobj.GetDecodedImageData();
			Png.write(Path.Combine(m_textures, name), bgra, image.Width, image.Height);
			return name;
		}

		private static JsonObject polygon(HSD_POBJ pobj)
		{
			GX_DisplayList list = pobj.ToDisplayList();
			int triangles = 0;
			int vertices = 0;
			foreach (GX_PrimitiveGroup group in list.Primitives)
			{
				vertices += group.Count;
				triangles += ModelDump.triangleCount(group.PrimitiveType, group.Count);
			}

			Vector3 min = new Vector3(float.MaxValue);
			Vector3 max = new Vector3(float.MinValue);
			foreach (GX_Vertex vertex in GX_VertexAccessor.GetDecodedVertices(list, pobj))
			{
				Vector3 position = new Vector3(vertex.POS.X, vertex.POS.Y, vertex.POS.Z);
				min = Vector3.Min(min, position);
				max = Vector3.Max(max, position);
			}

			JsonArray attributes = new JsonArray();
			foreach (GX_Attribute attribute in pobj.ToGXAttributes())
			{
				if (attribute.AttributeName == GXAttribName.GX_VA_NULL)
					continue;

				attributes.Add($"{attribute.AttributeName} {attribute.AttributeType} {attribute.CompCount} {ModelDump.compType(attribute)} scale {attribute.Scale}");
			}

			JsonObject result = new JsonObject
			{
				["flags"] = pobj.Flags.ToString(),
				["attributes"] = attributes,
				["primitives"] = list.Primitives.Count,
				["vertices"] = vertices,
				["triangles"] = triangles,
				["min"] = ModelDump.vector(min.X, min.Y, min.Z),
				["max"] = ModelDump.vector(max.X, max.Y, max.Z),
				["envelopes"] = pobj.EnvelopeWeights?.Length ?? 0,
				["single_bound"] = pobj.SingleBoundJOBJ != null
			};
			return result;
		}

		private static string compType(GX_Attribute attribute)
		{
			bool color = attribute.AttributeName == GXAttribName.GX_VA_CLR0 || attribute.AttributeName == GXAttribName.GX_VA_CLR1;
			return color ? ((GXCompTypeClr)attribute.CompType).ToString() : attribute.CompType.ToString();
		}

		private static int triangleCount(GXPrimitiveType type, int count)
		{
			switch (type)
			{
				case GXPrimitiveType.Triangles:
					return count / 3;

				case GXPrimitiveType.TriangleStrip:
				case GXPrimitiveType.TriangleFan:
					return Math.Max(count - 2, 0);

				case GXPrimitiveType.Quads:
					return count / 4 * 2;

				default:
					return 0;
			}
		}

		public static JsonArray vector(float x, float y, float z) => new JsonArray(ModelDump.round(x), ModelDump.round(y), ModelDump.round(z));

		public static JsonArray color(byte red, byte green, byte blue, byte alpha) => new JsonArray(red, green, blue, alpha);

		public static float round(float value)
		{
			const int kDigits = 4;
			return (float)Math.Round(value, kDigits);
		}
	}
}
