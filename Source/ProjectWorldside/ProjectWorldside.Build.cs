using UnrealBuildTool;

public class ProjectWorldside : ModuleRules
{
	public ProjectWorldside(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput" });
		PrivateDependencyModuleNames.AddRange(new string[] { "RenderCore", "RHI" });
		// Unreal's newer way of sending updates. It stays off unless -UseIrisReplication=1 is given.
		SetupIrisSupport(Target);
	}
}
