#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimNodeBase.h"
#include "HunterChainData.h"
#include "AnimNode_HunterNativeCloth.generated.h"

struct FHunterChainState
{
    TArray<int32> Bones;
    TArray<FVector> Positions,Previous;
};
USTRUCT(BlueprintInternalUseOnly)
struct HUNTERNATIVECLOTH_API FAnimNode_HunterNativeCloth : public FAnimNode_Base
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category=Links) FPoseLink InputPose;
    UPROPERTY(EditAnywhere,Category=Settings,meta=(NeverAsPin)) TObjectPtr<UHunterChainData> Data;
    virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
    virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
    virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
    virtual void Evaluate_AnyThread(FPoseContext& Output) override;
    virtual void GatherDebugData(FNodeDebugData& DebugData) override;
    // Inspection values are read only after the component's synchronous evaluation.
    double MaxPenetration=0,MaxLengthError=0,MaxDisplacement=0;
    int32 Evaluations=0,Resets=0,SimulatedNodes=0;
private:
    TArray<FHunterChainState> States;
    TArray<FIntPoint> CapsuleBones;
    TArray<int32> Parents;
    float Delta=0;
    double Remainder=0;
    bool Ready=false;
    FVector LastComponentLocation=FVector::ZeroVector;
};
