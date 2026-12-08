#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTask_SearchTarget.generated.h"

class UAnimInstance;
class UAnimMontage;

UCLASS()
class MHW_API UBTTask_SearchTarget : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UBTTask_SearchTarget();
protected:
    UPROPERTY(EditAnywhere, Category = "Search", meta = (ClampMin = "0.1", Units = "s"))
    float SearchDuration = 5.f;
    UPROPERTY(EditAnywhere, Category = "Search", meta = (ClampMin = "1", Units = "cm"))
    float ReacquireDistance = 3000.f;
    UPROPERTY(EditAnywhere, Category = "Search")
    TObjectPtr<UAnimMontage> SearchMontage;
    UPROPERTY(EditAnywhere, Category = "Liberation", meta = (DisplayName = "LiberatedSearchMontage"))
    TObjectPtr<UAnimMontage> EnragedSearchMontage;
    UPROPERTY(EditAnywhere, Category = "Search", meta = (ClampMin = "0.01"))
    float PlayRate = 1.f;

    EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
    EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result) override;
private:
    EBTNodeResult::Type UpdateSearch(UBehaviorTreeComponent& OwnerComp);
    void Cleanup();
    TWeakObjectPtr<UAnimInstance> ActiveAnim;
    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> ActiveMontage;
};
