#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "AI/BTTask_Idle.h"
#include "BTTask_WaitAction.generated.h"

// Optional recovery animation after PlayAction; does not start another attack.
UCLASS()
class MHW_API UBTTask_WaitAction : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UBTTask_WaitAction();
protected:
    UPROPERTY(EditAnywhere, Category = "WaitAction", meta = (ClampMin = "0", ClampMax = "1"))
    float PlayChance = 0.5f;
    UPROPERTY(EditAnywhere, Category = "WaitAction", meta = (ClampMin = "0", ClampMax = "1"))
    float ExhaustedPlayChance = 0.85f;
    UPROPERTY(EditAnywhere, Category = "WaitAction", meta = (ClampMin = "0.01"))
    float PlayRate = 1.f;
    // Each entry contains a normal montage, an optional liberated variant and a weight.
    UPROPERTY(EditAnywhere, Category = "WaitAction")
    TArray<FMonsterIdleMontage> Montages;
    UPROPERTY(EditAnywhere, Category = "WaitAction", meta = (ClampMin = "0.1", Units = "s"))
    float MaxDuration = 15.f;

    EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
    EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result) override;
private:
    void MontageEnded(UAnimMontage* Montage, bool bWasInterrupted);
    void Cleanup();
    TWeakObjectPtr<AEm160> ActiveMonster;
    TWeakObjectPtr<UAnimInstance> ActiveAnim;
    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> ActiveMontage;
    float Elapsed = 0.f;
    bool bEnded = false;
    bool bInterrupted = false;
};
