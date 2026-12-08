using UnrealBuildTool;
public class HunterClothTools : ModuleRules
{
    public HunterClothTools(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "HunterNativeCloth", "AnimGraph" });
        PrivateDependencyModuleNames.AddRange(new[] {
            "UnrealEd", "Json", "JsonUtilities", "AssetRegistry", "PhysicsCore",
            "ClothingSystemRuntimeInterface", "ClothingSystemRuntimeCommon", "ChaosCloth",
            "RenderCore", "RHI", "Projects", "BlueprintGraph", "KismetCompiler"
        });
    }
}
