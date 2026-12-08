#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HunterClothLibrary.generated.h"

UCLASS()
class HUNTERCLOTHTOOLS_API UHunterClothLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** Creates source-data assets and binds only a test mesh, without saving packages. */
    UFUNCTION(BlueprintCallable, Category="Hunter Cloth")
    static bool ConfigureNativeChains(const FString& TestMeshPath, const FString& JsonPath, const FString& DataPath, const FString& BlueprintPath);
    /** Runs native post-process chain simulation and writes poses/diagnostics, never assets. */
    UFUNCTION(BlueprintCallable, Category="Hunter Cloth")
    static bool InspectNativeChains(const FString& MeshPath, const FString& AnimationPath, const FString& OutputPath, float TimeStep=0.016666667f, float TravelSpeed=0.f, float TurnSpeed=0.f);
    /** Rebuild transient skeleton-to-mesh index caches after an in-process FBX reimport. Saves nothing. */
    UFUNCTION(BlueprintCallable, Category="Hunter Cloth")
    static bool RefreshBoneMapping(const FString& MeshPath);
    /** Refreshes derived animation compression for the current skeleton. Saves no assets. */
    UFUNCTION(BlueprintCallable, Category="Hunter Cloth")
    static bool RefreshAnimationCache(const FString& AnimationPath);
    UFUNCTION(BlueprintCallable, Category="Hunter Cloth")
    static FString SampleAnimationComponent(const FString& MeshPath, const FString& AnimationPath, float Time);
    UFUNCTION(BlueprintCallable, Category="Hunter Cloth")
    static bool RebindTestAnimation(const FString& AnimationPath, const FString& SkeletonPath);
    /** Bakes source mesh playback into a test-only animation copy; saves nothing. */
    UFUNCTION(BlueprintCallable, Category="Hunter Cloth")
    static bool BakeTestAnimation(const FString& SourceMeshPath, const FString& SourceAnimationPath, const FString& TargetMeshPath, const FString& CopyAnimationPath);
    /** Copies already validated test pose data into the corresponding asset in memory. Saves nothing. */
    UFUNCTION(BlueprintCallable, Category="Hunter Cloth")
    static bool ApplyVerifiedAnimation(const FString& StagedPath, const FString& DestinationPath, const FString& MeshPath);
    UFUNCTION(BlueprintCallable, Category="Hunter Cloth")
    static bool ConfigureLosslessTestCompression(const FString& SettingsPath);
    /** Saves only the specified skeletal mesh and a dedicated cloth physics asset. Returns JSON. */
    UFUNCTION(BlueprintCallable, Category="Hunter Cloth")
    static FString Configure(const FString& MeshPath, const FString& PhysicsJsonPath, const FString& ClothJsonPath);

    /** Simulates a complete animation with fixed steps. Writes inspection JSON only. */
    UFUNCTION(BlueprintCallable, Category="Hunter Cloth")
    static FString Simulate(const FString& MeshPath, const FString& AnimationPath, const FString& OutputPath, float TimeStep=0.016666667f);
};
