using UnrealBuildTool;

public class AntilliaTarget : TargetRules
{
	public AntilliaTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Antillia");
	}
}
