using UnrealBuildTool;

public class ProjectWorldsideEditorTarget : TargetRules
{
	public ProjectWorldsideEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("ProjectWorldside");
	}
}
