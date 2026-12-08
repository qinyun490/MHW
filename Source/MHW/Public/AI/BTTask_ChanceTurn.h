#pragma once

#include "CoreMinimal.h"
#include "AI/BTTask_RepositionBase.h"
#include "BTTask_ChanceTurn.generated.h"

UCLASS()
class MHW_API UBTTask_ChanceTurn : public UBTTask_RepositionBase
{
    GENERATED_BODY()
public:
    UBTTask_ChanceTurn();
protected:
    
    UPROPERTY(EditAnywhere, Category = "Turn", meta = (ClampMin="0", Units="cm", DisplayName="必定转向的距离"))
    float GuaranteedTurnDistance = 2500.f;

    UPROPERTY(EditAnywhere, Category = "Turn|Chance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float LeftChance = 0.5f;
    UPROPERTY(EditAnywhere, Category = "Turn|Chance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float RightChance = 0.5f;
    UPROPERTY(EditAnywhere, Category = "Turn|Chance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float BackChance = 0.8f;
    UPROPERTY(EditAnywhere, Category = "Turn", meta = (ClampMin = "0.0", ClampMax = "180.0", Units = "deg"))
    float MinTurnAngle = 60.0f;
    UPROPERTY(EditAnywhere, Category = "Turn|Animation")
    TObjectPtr<UAnimMontage> LeftMontage;
    UPROPERTY(EditAnywhere, Category = "Liberation", meta = (DisplayName = "LiberatedLeftMontage"))
    TObjectPtr<UAnimMontage> EnragedLeftMontage;
    
    UPROPERTY(EditAnywhere, Category = "Turn|Animation")
    TObjectPtr<UAnimMontage> RightMontage;
    UPROPERTY(EditAnywhere, Category = "Liberation", meta = (DisplayName = "LiberatedRightMontage"))
    TObjectPtr<UAnimMontage> EnragedRightMontage;
    UPROPERTY(EditAnywhere, Category = "Turn|Animation")
    TObjectPtr<UAnimMontage> BackMontage;
    UPROPERTY(EditAnywhere, Category = "Liberation", meta = (DisplayName = "LiberatedBackMontage"))
    TObjectPtr<UAnimMontage> EnragedBackMontage;
    UPROPERTY(EditAnywhere, Category = "Turn|Chance", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float RetreatChance = 0.5f;
    // Actor 中心的水平距离，不是模型表面距离。
    UPROPERTY(EditAnywhere, Category = "Turn|Retreat", meta = (ClampMin = "1.0", Units = "cm"))
    float RetreatTriggerDistance = 400.f;
    UPROPERTY(EditAnywhere, Category = "Turn|Retreat")
    TObjectPtr<UAnimMontage> RetreatMontage;
    UPROPERTY(EditAnywhere, Category = "Liberation", meta = (DisplayName = "LiberatedRetreatMontage"))
    TObjectPtr<UAnimMontage> EnragedRetreatMontage;
    UPROPERTY(EditAnywhere, Category = "Turn|Retreat", meta = (ClampMin = "0.1"))
    float RetreatPlayRate = 1.f;
    UPROPERTY(EditAnywhere, Category = "Turn|Animation", meta = (ClampMin = "0.1"))
    float PlayRate = 1.0f;
    UPROPERTY(EditAnywhere, Category = "Turn", meta = (ClampMin = "0.1", Units = "deg"))
    float AngleTolerance = 3.0f;
    UPROPERTY(EditAnywhere, Category = "Turn", meta = (ClampMin = "1.0", Units = "cm"))
    float MaxTargetDistance = 10000.0f;
    virtual bool IsTurnTask() const override { return true; }
    virtual bool IsConfigurationValid() const override;
    virtual float GetStartChance(const AEm160& Monster, const AActor& Target) const override;
    virtual EBTNodeResult::Type StartAdjustment() override;
    virtual EBTNodeResult::Type UpdateAdjustment(float DeltaSeconds) override;
    virtual void StopAdjustment() override;
private:
    EBTNodeResult::Type StartTurn();
    bool bRetreating = false;
    float LockedYaw = 0.0f;
};

