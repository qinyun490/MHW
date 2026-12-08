#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "Combat/MonsterStateTypes.h"
#include "BTTask_RequestSpecialAction.generated.h"

// Use a cooldown/condition decorator when placing this in Combat.
UCLASS()
class MHW_API UBTTask_RequestSpecialAction : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UBTTask_RequestSpecialAction();
protected:
    UPROPERTY(EditAnywhere, Category = "Special")
    EMonsterSpecialAction Action = EMonsterSpecialAction::EnrageRoar;
    EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
};
