using System;
using System.IO;
using System.Text.Json;

namespace HsdGen.Build
{
	internal static class Scene
	{
		public static JsonElement load(string path)
		{
			using (JsonDocument document = JsonDocument.Parse(File.ReadAllText(path)))
				return document.RootElement.Clone();
		}

		public static float[] floats(JsonElement array) => Scene.values(array, (JsonElement item) => item.GetSingle());

		public static short[] shorts(JsonElement array) => Scene.values(array, (JsonElement item) => item.GetInt16());

		public static float[] floats(JsonElement parent, string name, int count) => Scene.sized(Scene.floats(parent.GetProperty(name)), name, count);

		public static short[] shorts(JsonElement parent, string name, int count) => Scene.sized(Scene.shorts(parent.GetProperty(name)), name, count);

		// little endian float32 values as base64, null when the mesh has none
		public static float[] packed(JsonElement parent, string name)
		{
			if (!parent.TryGetProperty(name, out JsonElement text) || text.ValueKind != JsonValueKind.String)
				return null;

			byte[] bytes = Convert.FromBase64String(text.GetString());
			float[] result = new float[bytes.Length / sizeof(float)];
			Buffer.BlockCopy(bytes, 0, result, 0, bytes.Length);
			return result;
		}

		private static T[] values<T>(JsonElement array, Func<JsonElement, T> read)
		{
			T[] result = new T[array.GetArrayLength()];
			int i = 0;
			foreach (JsonElement item in array.EnumerateArray())
				result[i++] = read(item);

			return result;
		}

		private static T[] sized<T>(T[] items, string name, int count)
		{
			if (items.Length != count)
				throw new BuildException($"{name} holds {items.Length} numbers, it needs {count}");

			return items;
		}
	}
}
