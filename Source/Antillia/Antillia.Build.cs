using UnrealBuildTool;

public class Antillia : ModuleRules
{
	public Antillia(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent", "Water", "RenderCore", "RHI", "ImageWrapper"
		});
	}
}
