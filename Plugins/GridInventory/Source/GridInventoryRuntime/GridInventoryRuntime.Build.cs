using UnrealBuildTool;

public class GridInventoryRuntime : ModuleRules
{
    public GridInventoryRuntime(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "NetCore" });
        SetupIrisSupport(Target);
    }
}
