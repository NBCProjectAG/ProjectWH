using UnrealBuildTool;
public class GridInventoryEditor : ModuleRules
{
    public GridInventoryEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UnrealEd", "UMG", "UMGEditor",
            "Slate", "SlateCore", "InputCore", "Kismet", "KismetCompiler", "BlueprintGraph", "AssetRegistry", "GridInventoryRuntime", "GridInventoryUI", "GridInventoryGAS", "GameplayAbilities", "GameplayTags", "GameplayTasks" });
    }
}
