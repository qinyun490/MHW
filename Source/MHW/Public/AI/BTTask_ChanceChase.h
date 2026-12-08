#pragma once

#include "CoreMinimal.h"
#include "AI/BTTask_RepositionBase.h"
#include "BTTask_ChanceChase.generated.h"


UCLASS()
class MHW_API UBTTask_ChanceChase : public UBTTask_RepositionBase
{
    GENERATED_BODY()
public:
    UBTTask_ChanceChase();
protected:
    UPROPERTY(EditAnywhere, Category = "Chase|Animation")
    TObjectPtr<UAnimMontage> ChaseMontage;
    UPROPERTY(EditAnywhere, Category = "Liberation", meta = (DisplayName = "LiberatedChaseMontage"))
    TObjectPtr<UAnimMontage> EnragedChaseMontage;
    UPROPERTY(EditAnywhere, Category = "Chase|Animation", meta = (DisplayName = "普通追击循环"))
    TObjectPtr<class UAnimSequence> ChaseCycle;
    UPROPERTY(EditAnywhere, Category = "Chase|Animation", meta = (DisplayName = "强化追击循环"))
    TObjectPtr<UAnimSequence> LiberatedChaseCycle;
    // 蒙太奇自身通知轨道上的区间名称，必须唯一。
    UPROPERTY(EditAnywhere, Category = "Chase|Animation")
    FName LoopNotifyName = TEXT("GameplayCue");
    UPROPERTY(EditAnywhere, Category = "Chase|Animation", meta = (ClampMin = "0.1"))
    float PlayRate = 1.f;
    // A forward run cannot safely correct a target behind the monster.
    UPROPERTY(EditAnywhere, Category = "Chase|Limits", meta = (ClampMin = "1", ClampMax = "90"))
    float MaxHeadingAngle = 45.f;
    // 开始追击仍使用 MaxHeadingAngle；追击中允许更大的侧向偏差。
    UPROPERTY(EditAnywhere, Category = "Chase|Steering", meta = (ClampMin = "1", ClampMax = "180", Units = "deg"))
    float MaxFollowAngle = 120.f;
    UPROPERTY(EditAnywhere, Category = "Chase|Steering", meta = (ClampMin = "1", Units = "deg/s"))
    float ChaseTurnRate = 90.f;
    UPROPERTY(EditAnywhere, Category = "Chase|Limits", meta = (ClampMin = "0.1", Units = "s"))
    float StuckTimeout = 1.5f;

    UPROPERTY(EditAnywhere, Category = "Chase|Distance", meta = (ClampMin = "0.0", Units = "cm"))
    float NearMaxDistance = 500.0f;
    UPROPERTY(EditAnywhere, Category = "Chase|Distance", meta = (ClampMin = "0.0", Units = "cm"))
    float MediumMaxDistance = 1200.0f;
    UPROPERTY(EditAnywhere, Category = "Chase|Distance", meta = (ClampMin = "0.0", Units = "cm"))
    float FarMaxDistance = 2500.0f;
    UPROPERTY(EditAnywhere, Category = "Chase|Chance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float MediumChance = 0.35f;
    UPROPERTY(EditAnywhere, Category = "Chase|Chance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float FarChance = 0.7f;
    UPROPERTY(EditAnywhere, Category = "Chase|Chance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float VeryFarChance = 1.0f;
    UPROPERTY(EditAnywhere, Category = "Chase|Distance", meta = (ClampMin = "1.0", Units = "cm"))
    float NearStopDistance = 400.0f;
    UPROPERTY(EditAnywhere, Category = "Chase|Distance", meta = (ClampMin = "1.0", Units = "cm"))
    float MediumStopDistance = 850.0f;
    UPROPERTY(EditAnywhere, Category = "Chase|Distance", meta = (ClampMin = "1.0", Units = "cm"))
    float FarStopDistance = 1800.0f;

    UPROPERTY(EditAnywhere, Category = "Chase|Destination Weights", meta = (ClampMin = "0.0"))
    float NearDestinationWeight = 1.0f;
    UPROPERTY(EditAnywhere, Category = "Chase|Destination Weights", meta = (ClampMin = "0.0"))
    float MediumDestinationWeight = 1.0f;
    UPROPERTY(EditAnywhere, Category = "Chase|Destination Weights", meta = (ClampMin = "0.0"))
    float FarDestinationWeight = 1.0f;
    UPROPERTY(EditAnywhere, Category = "Chase|Distance", meta = (ClampMin = "0.0", Units = "cm"))
    float StartDistanceMargin = 150.0f;
    UPROPERTY(EditAnywhere, Category = "Chase|Limits", meta = (ClampMin = "1.0", Units = "cm"))
    float MaxTargetDistance = 10000.0f;
    UPROPERTY(EditAnywhere, Category = "Chase|Limits", meta = (ClampMin = "1.0", Units = "cm"))
    float MaxTravelDistance = 4000.0f;

    virtual bool IsConfigurationValid() const override;
    virtual float GetStartChance(const AEm160& Monster, const AActor& Target) const override;
    virtual EBTNodeResult::Type StartAdjustment() override;
    virtual EBTNodeResult::Type UpdateAdjustment(float DeltaSeconds) override;
    virtual void StopAdjustment() override;
private:
    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> LoopMontage;
    bool PrepareLoopMontage(FName& OutStartSection);
    void GetDestinationOptions(float CurrentDistance, TArray<TPair<float, float>>& OutOptions) const;
    float ChosenStoppingDistance = 0.0f;
    FVector LastLocation = FVector::ZeroVector;
    float TravelDistance = 0.0f;
    FVector ProgressLocation = FVector::ZeroVector;
    float StuckSeconds = 0.f;
};

