#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BTService_CheckCombatTarget.generated.h"

UCLASS()
class MHW_API UBTService_CheckCombatTarget : public UBTService
{
    GENERATED_BODY()
public:
    UBTService_CheckCombatTarget();
protected:
    UPROPERTY(EditAnywhere, Category = "Target", meta = (ClampMin = "1.0", Units = "cm"))
    float LoseTargetDistance = 4000.f;
    UPROPERTY(EditAnywhere, Category = "Target", meta = (ClampMin = "0.0", Units = "s"))
    float LoseTargetDelay = 2.f;
    void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};
