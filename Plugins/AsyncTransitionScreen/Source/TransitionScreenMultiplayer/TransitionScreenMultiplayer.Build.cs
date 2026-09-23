using UnrealBuildTool;

public class TransitionScreenMultiplayer : ModuleRules
{
	public TransitionScreenMultiplayer(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"TransitionScreenCore"
		});
	}
}
