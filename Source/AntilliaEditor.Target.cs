using UnrealBuildTool;

public class AntilliaEditorTarget : TargetRules
{
	public AntilliaEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Antillia");
	}
}
