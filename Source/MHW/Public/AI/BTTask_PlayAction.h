#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "Combat/MonsterStateTypes.h"
#include "BTTask_PlayAction.generated.h"

class AEm160;
class UBehaviorTreeComponent;
class UAnimMontage;
class AActor;

USTRUCT(BlueprintType)
struct MHW_API FMonsterActionCandidate
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Action")
    TObjectPtr<UAnimMontage> Montage = nullptr;
    UPROPERTY(EditAnywhere, Category = "Liberation", meta = (DisplayName = "LiberatedMontage"))
    TObjectPtr<UAnimMontage> EnragedMontage;

    UPROPERTY(EditAnywhere, Category = "Action", meta = (ClampMin = "0.0"))
    float Weight = 1.0f;

    UPROPERTY(EditAnywhere, Category = "Liberation", meta = (DisplayName="需要展开的锁刃",ToolTip="双侧闭合表示不限制"))
    EArkveldBladeForm RequiredBlades = EArkveldBladeForm::Closed;
};

UCLASS()
class MHW_API UBTTask_PlayAction : public UBTTaskNode
{
	GENERATED_BODY()

public:
	
	UBTTask_PlayAction();

protected:

	UPROPERTY(EditAnywhere, Category = "Action")
	TArray<FMonsterActionCandidate> Candidates;

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;

	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;

	virtual void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type TaskResult) override;

	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
private:
	
	bool SelectAction(const AEm160& Monster, const AActor& Target, FName& OutActionName) const;
	
	void HandleActionFinished(bool bInterrupted);
	void ClearBinding();

	TWeakObjectPtr<AEm160> ActiveMonster;
	TWeakObjectPtr<UBehaviorTreeComponent> ActiveTree;

	FDelegateHandle ActionFinishedHandle;
	
	TWeakObjectPtr<AActor> ActionTarget;

	void UpdateAttackFacing();
};
