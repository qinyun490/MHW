#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTask_UpdateTargetGeometry.generated.h"

UCLASS()
class MHW_API UBTTask_UpdateTargetGeometry : public UBTTaskNode
{
	GENERATED_BODY()

public:
	
	UBTTask_UpdateTargetGeometry();

protected:
	
	UPROPERTY(EditAnywhere, Category = "Decision|Range", meta = (ClampMin = "0.0", Units = "cm"))
	float NearMaxDistance = 500.0f;

	UPROPERTY(EditAnywhere, Category = "Decision|Range", meta = (ClampMin = "0.0", Units = "cm"))
	float MediumMaxDistance = 1200.0f;

	UPROPERTY(EditAnywhere, Category = "Decision|Range", meta = (ClampMin = "0.0", Units = "cm"))
	float FarMaxDistance = 2500.0f;
	
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
};