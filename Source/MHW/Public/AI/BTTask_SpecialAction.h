#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "Combat/MonsterStateTypes.h"
#include "BTTask_SpecialAction.generated.h"

class AEm160;
class UAnimInstance;
class UAnimMontage;

UCLASS()
class MHW_API UBTTask_SpecialAction : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UBTTask_SpecialAction();
protected:
    UPROPERTY(EditAnywhere, Category = "Special")
    TMap<EMonsterSpecialAction, TObjectPtr<UAnimMontage>> Montages;
    UPROPERTY(EditAnywhere, Category = "Liberation", meta = (DisplayName = "LiberatedMontages"))
    TMap<EMonsterSpecialAction, TObjectPtr<UAnimMontage>> EnragedMontages;
    UPROPERTY(EditAnywhere, Category = "Special", meta = (ClampMin = "0.01"))
    float PlayRate = 1.f;
    UPROPERTY(EditAnywhere, Category = "Special", meta = (ClampMin = "0.1", Units = "s"))
    float MaxDuration = 30.f;
    UPROPERTY(EditAnywhere, Category = "Special", meta = (ClampMin = "1", Units = "cm"))
    float CombatEntryDistance = 4000.f;
    EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
    EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result) override;
private:
    void Cleanup();
    void MontageEnded(UAnimMontage* Montage, bool bInterrupted);
    TWeakObjectPtr<AEm160> ActiveMonster;
    TWeakObjectPtr<UAnimInstance> ActiveAnim;
    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> ActiveMontage;
    EMonsterSpecialAction Action = EMonsterSpecialAction::None;
    bool bEnded = false;
    bool bInterrupted = false;
};
