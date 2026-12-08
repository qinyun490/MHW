using UnrealBuildTool;
public class HunterNativeCloth : ModuleRules
{
    public HunterNativeCloth(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","AnimGraphRuntime"});
    }
}
