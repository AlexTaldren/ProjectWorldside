using UnrealBuildTool;

// Needs an engine built from source. A Launcher install of Unreal cannot compile this target.
public class ProjectWorldsideServerTarget : TargetRules
{
	public ProjectWorldsideServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("ProjectWorldside");
	}
}
