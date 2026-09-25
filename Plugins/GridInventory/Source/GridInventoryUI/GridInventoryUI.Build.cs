using UnrealBuildTool;
public class GridInventoryUI : ModuleRules
{
    public GridInventoryUI(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UMG", "SlateCore", "InputCore", "GridInventoryRuntime", "EnhancedInput" });
        PrivateDependencyModuleNames.Add("Slate");
    }
}
