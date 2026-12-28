using UnrealBuildTool;
using System.Collections.Generic;

public class CubeGameTarget : TargetRules
{
	public CubeGameTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("CubeGame");
	}
}
