#pragma once

#include "GameFramework/CharacterMovementComponent.h"
#include "HunterMovementComponent.generated.h"

struct FAnimMontageInstance;
class UAnimSequence;
class UBlendSpace;
class UMonsterPartComponent;

UCLASS()
class MHW_API UHunterMovementComponent : public UCharacterMovementComponent
{
    GENERATED_BODY()

public:
    void BeginHitRoll(FAnimMontageInstance& Instance, const FVector& Away, float Distance);
    void EndHitRoll();
    void BeginAnimationFlight(UBlendSpace& Space, float Angle, int32 MontageInstanceId);
    void InterruptAnimationFlight();
    void BeginWoundApproach(UMonsterPartComponent& Parts, FName PartId, int32 MontageInstanceId, float StrikeTime);
    void BeginWoundApproach(AActor& Target, const FVector& Point, int32 MontageInstanceId, float StrikeTime);
    void EndWoundApproach();
    bool GetWoundApproachTarget(FVector& OutPoint) const;

protected:
    // 移动中由移动组件逐帧转身；起步和集中瞄准仍使用各自原有的朝向规则。
    UPROPERTY(EditDefaultsOnly, Category = "移动", meta = (DisplayName = "行进转向速度（度每秒）", ClampMin = "1"))
    float GroundTurnRate = 270.f;

    virtual FRotator GetDeltaRotation(float DeltaTime) const override;
    virtual FVector ConstrainAnimRootMotionVelocity(const FVector& RootMotionVelocity, const FVector& CurrentVelocity) const override;
    virtual void ApplyRootMotionToVelocity(float DeltaSeconds) override;
    virtual void PhysFalling(float DeltaTime, int32 Iterations) override;
    virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;

private:
    void EndAnimationFlight();
    int32 RollInstanceId = INDEX_NONE;
    FVector RollDirection = FVector::ZeroVector;
    float RollDistance = 0.f;
    float RollElapsed = 0.f;
    float RollDuration = 0.f;
    float RollFacingYaw = 0.f;

    virtual void HandleImpact(const FHitResult& Hit, float TimeSlice, const FVector& MoveDelta) override;

    TWeakObjectPtr<UMonsterPartComponent> WoundTarget;
    FName WoundPart;
    int32 WoundMontageId = INDEX_NONE;
    float WoundStrikeTime = 0.f;
    TWeakObjectPtr<AActor> WoundAnchor;
    FVector LocalWoundPoint = FVector::ZeroVector;
    bool bDrivingWoundApproach = false;

    struct FFlightSample
    {
        TWeakObjectPtr<UAnimSequence> Clip;
        FVector Origin;
        FVector HorizontalAxis;
        float Weight;
    };

    TArray<FFlightSample> FlightSamples;
    FVector2D PreviousFlightOffset = FVector2D::ZeroVector;
    int32 FlightMontageId = INDEX_NONE;
};
