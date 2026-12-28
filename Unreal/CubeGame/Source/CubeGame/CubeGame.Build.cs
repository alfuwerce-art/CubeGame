using UnrealBuildTool;

public class CubeGame : ModuleRules
{
	public CubeGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"ProceduralMeshComponent",
			"RHI",
			"RenderCore",
			"ApplicationCore"
		});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("ControlRig");
		}

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore"
		});
	}
}
