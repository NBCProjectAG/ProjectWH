using UnrealBuildTool;

public class PCGDungeon : ModuleRules
{
	public PCGDungeon(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Feature-folder layout (Components/Rooms/Connectors/Generation) instead of Public/Private,
		// so both this module and future consumers include via e.g. "Rooms/DungeonRoomBase.h".
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"NavigationSystem",
		});
	}
}
