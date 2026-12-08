#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Engine/EngineTypes.h"
#include "Em160AnimInstance.generated.h"

class UAnimSequence;

USTRUCT(BlueprintType)
struct MHW_API FArkveldBladeClipPair
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere)
    TObjectPtr<UAnimSequence> Closed;
    UPROPERTY(EditAnywhere)
    TObjectPtr<UAnimSequence> Open;
    // 某些旧图使用第三段基础动画；按它的相位采样同一对形态。
    UPROPERTY(EditAnywhere)
    TObjectPtr<UAnimSequence> AlternateBase;
    UPROPERTY(EditAnywhere, meta = (DisplayName = "按原片保留该侧甩刃轨迹"))
    bool bMatchWingTrajectory = false;
};

USTRUCT(BlueprintType)
struct MHW_API FMonsterFootProbe
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Foot")
    FName FootBone = NAME_None;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Foot")
    FName PlantCurve = NAME_None;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Foot", meta = (ClampMin = "0"))
    float SoleHeight = 10.f;
};

USTRUCT(BlueprintType)
struct MHW_API FMonsterFootPlacement
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Foot")
    FVector TargetWorld = FVector::ZeroVector;

    UPROPERTY(BlueprintReadOnly, Category = "Foot")
    FVector GroundNormalWorld = FVector::UpVector;

    UPROPERTY(BlueprintReadOnly, Category = "Foot")
    FRotator GroundTiltComponent = FRotator::ZeroRotator;

    UPROPERTY(BlueprintReadOnly, Category = "Foot")
    float Alpha = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Foot")
    bool bGroundFound = false;
};

UCLASS(Transient, Blueprintable)
class MHW_API UEm160AnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, Category = "锁刃", meta = (DisplayName = "同一动作的闭合与展开序列"))
    TArray<FArkveldBladeClipPair> BladeClipPairs;

    UPROPERTY(EditDefaultsOnly, Category = "锁刃", meta = (DisplayName = "共用动作的闭合与展开参考姿势"))
    FArkveldBladeClipPair SharedPoseReference;

    // Per-side extension already authored into a clip that has no matching variant.
    UPROPERTY(EditDefaultsOnly, Category = "锁刃", meta = (DisplayName = "共用序列的原有展开量（X左 Y右）"))
    TMap<TObjectPtr<UAnimSequence>, FVector2D> SharedBladeClips;

    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
    virtual void NativeInitializeAnimation() override;
    virtual void NativeUpdateAnimation(float DeltaSeconds) override;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Head")
    bool bEnableHeadLook = true;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Head")
    FName HeadBone = NAME_None;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Head")
    FName TargetSocket = NAME_None;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Head")
    FVector TargetOffsetWorld = FVector(0.f, 0.f, 60.f);
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Head")
    FName DisableHeadLookCurve = TEXT("DisableHeadLook");

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Head")
    bool bHeadLookDuringActions = false;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Head", meta = (ClampMin = "1", ClampMax = "120"))
    float MaxLookYaw = 75.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Head", meta = (ClampMin = "1", ClampMax = "80"))
    float MaxLookPitch = 35.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Head", meta = (ClampMin = "1"))
    float MaxLookDistance = 5000.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Ground")
    bool bEnableFootIK = true;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Ground")
    TArray<FMonsterFootProbe> FootProbes;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Ground")
    FName DisableFootIKCurve = TEXT("DisableFootIK");
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Ground")
    bool bFootIKDuringActions = false;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Ground")
    TEnumAsByte<ECollisionChannel> GroundChannel = ECC_Visibility;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Ground", meta = (ClampMin = "1"))
    float TraceUp = 100.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Ground", meta = (ClampMin = "1"))
    float TraceDown = 150.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Ground", meta = (ClampMin = "1"))
    float MaxFootAdjustment = 80.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Ground", meta = (ClampMin = "0"))
    float MaxPelvisDrop = 40.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural|Ground", meta = (ClampMin = "0"))
    float StationarySpeed = 10.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural")
    bool bDrawGroundDebug = false;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Procedural", meta = (ClampMin = "0.1"))
    float InterpSpeed = 10.f;

    UPROPERTY(BlueprintReadOnly, Transient, Category = "Procedural|Output")
    FVector HeadLookTargetWorld = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Transient, Category = "Procedural|Output")
    float HeadLookAlpha = 0.f;
    UPROPERTY(BlueprintReadOnly, Transient, Category = "Procedural|Output")
    TArray<FMonsterFootPlacement> FootPlacements;
    
    UPROPERTY(BlueprintReadOnly, Transient, Category = "Procedural|Output")
    FVector PelvisOffsetComponent = FVector::ZeroVector;

private:
    float LookYaw = 0.f;
    float LookPitch = 0.f;
    float PelvisDrop = 0.f;
};
