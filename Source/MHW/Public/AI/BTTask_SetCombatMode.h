#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "Combat/MonsterStateTypes.h"
#include "BTTask_SetCombatMode.generated.h"

UCLASS()
class MHW_API UBTTask_SetCombatMode : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UBTTask_SetCombatMode();
protected:
    UPROPERTY(EditAnywhere, Category = "Mode")
    EMonsterCombatMode Mode = EMonsterCombatMode::Normal;
    UPROPERTY(EditAnywhere, Category = "Mode", meta = (ClampMin = "0", Units = "s"))
    float Duration = 0.f;
    EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
};
