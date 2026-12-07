using UnrealBuildTool;

public class ProjectWH : ModuleRules
{
	public ProjectWH(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"GameplayMessageRuntime",
			"Niagara",
            "GeometryCollectionEngine",
            "Chaos",
			"AIModule",
			"NavigationSystem",
			"TransitionScreenCore",
			"TransitionScreenMultiplayer",
			"OnlineSubsystem",
			"OnlineSubsystemUtils",
			"OnlineSubsystemSteam",
			"UMG",
			"ModelViewViewModel",
			"FieldNotification",
			"LevelSequence",
			"MovieScene",
            "GridInventoryRuntime",
            "GridInventoryUI",
			"PCGDungeon",
            "Slate",
            "SlateCore",
            "DeveloperSettings",
            "EngineSettings",
            "MediaAssets"
		});
        PrivateDependencyModuleNames.Add("ProceduralMeshComponent");
        PrivateDependencyModuleNames.Add("ApplicationCore");
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new string[] { "FractureEngine", "DataflowCore", "AssetRegistry" });
        }
	}
}
