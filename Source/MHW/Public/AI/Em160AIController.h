#pragma once
#include "CoreMinimal.h"
#include "AIController.h"
#include "Combat/MonsterStateTypes.h"
#include "Em160AIController.generated.h"

class UBehaviorTree;

UCLASS()
class MHW_API AEm160AIController : public AAIController
{
    GENERATED_BODY()
public:
    bool SetTargetActor(AActor* NewTarget);
protected:
    UPROPERTY(EditDefaultsOnly, Category = "AI")
    TObjectPtr<UBehaviorTree> BehaviorTreeAsset;
    void OnPossess(APawn* InPawn) override;
    void OnUnPossess() override;
private:
    void HandleMonsterStateChanged(EMonsterState PreviousState, EMonsterState NewState);
    void SyncMonsterStateToBlackboard();
};
