using UnrealBuildTool;
public class GridInventoryGAS : ModuleRules
{
    public GridInventoryGAS(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "GridInventoryRuntime", "GameplayAbilities", "GameplayTags", "GameplayTasks" });
    }
}
