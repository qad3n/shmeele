using System;

namespace HsdGen.Build
{
	internal sealed class BuildException : Exception
	{
		public BuildException(string message) : base(message) { }
	}
}
