#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BTService_FindIdleTarget.generated.h"

UCLASS()
class MHW_API UBTService_FindIdleTarget : public UBTService
{
    GENERATED_BODY()
public:
    UBTService_FindIdleTarget();
protected:
    UPROPERTY(EditAnywhere, Category = "Target", meta = (ClampMin = "1", Units = "cm"))
    float AcquireDistance = 3000.f;
    UPROPERTY(EditAnywhere, Category = "Target", meta = (ClampMin = "0.1", Units = "s"))
    float IdleDetectionDelay = 0.5f;
    void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};
