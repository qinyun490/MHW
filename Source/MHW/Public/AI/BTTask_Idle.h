#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTask_Idle.generated.h"

class AEm160;
class UAnimInstance;
class UAnimMontage;

USTRUCT(BlueprintType)
struct MHW_API FMonsterIdleMontage
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category = "Idle")
    TObjectPtr<UAnimMontage> Montage;
    UPROPERTY(EditAnywhere, Category = "Liberation", meta = (DisplayName = "LiberatedMontage"))
    TObjectPtr<UAnimMontage> EnragedMontage;
    UPROPERTY(EditAnywhere, Category = "Idle", meta = (ClampMin = "0"))
    float Weight = 1.f;
};

// Each execution rests and follows one leg of the placed monster's route.
// Find Idle Target can interrupt either phase.
UCLASS()
class MHW_API UBTTask_Idle : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UBTTask_Idle();
protected:
    UPROPERTY(EditAnywhere, Category="巡逻", meta=(DisplayName="待机移动"))
    TObjectPtr<UAnimMontage> PatrolWalk;
    UPROPERTY(EditAnywhere, Category="巡逻", meta=(DisplayName="待机转向"))
    TObjectPtr<UAnimMontage> PatrolTurn;
    UPROPERTY(EditAnywhere, Category="巡逻", meta=(DisplayName="巡逻移动速度", ClampMin="1"))
    float PatrolSpeed = 142.f;
    UPROPERTY(EditAnywhere, Category="巡逻", meta=(DisplayName="到点距离", ClampMin="1", Units="cm"))
    float ArrivalRadius = 90.f;
    UPROPERTY(EditAnywhere, Category = "Idle")
    TArray<FMonsterIdleMontage> Montages;
    UPROPERTY(EditAnywhere, Category = "Idle", meta = (ClampMin = "0.1"))
    float WaitMin = 1.f;
    UPROPERTY(EditAnywhere, Category = "Idle", meta = (ClampMin = "0.1"))
    float WaitMax = 3.f;
    UPROPERTY(EditAnywhere, Category = "Idle", meta = (ClampMin = "0.01"))
    float PlayRate = 1.f;
    UPROPERTY(EditAnywhere, Category = "Idle", meta = (ClampMin = "0.1"))
    float MaxMontageDuration = 15.f;

    EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
    EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result) override;
private:
    enum class EIdlePhase : uint8 { Rest, Turn, Walk };
    EIdlePhase Phase = EIdlePhase::Rest;
    int32 PointIndex = 0;
    float OriginalWalkSpeed = 0.f;
    float StartYaw = 0.f;
    float TurnAngle = 0.f;
    double ProgressTime = 0.;
    double ProgressDistance = 0.;
    bool PlayPatrolMontage(UAnimMontage* Montage, FName Section, bool bLoop);
    EBTNodeResult::Type UpdatePatrol(AEm160& Monster, float DeltaSeconds);
    void Cleanup();
    TWeakObjectPtr<AEm160> ActiveMonster;
    TWeakObjectPtr<UAnimInstance> ActiveAnim;
    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> ActiveMontage;
    double EndsAt = 0.;
};
