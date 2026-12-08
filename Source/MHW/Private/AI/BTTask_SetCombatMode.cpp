#include "AI/BTTask_SetCombatMode.h"
#include "AIController.h"
#include "Em160.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Combat/Components/MonsterStateComponent.h"

UBTTask_SetCombatMode::UBTTask_SetCombatMode()
{
    NodeName = TEXT("Set Combat Mode");
}
EBTNodeResult::Type UBTTask_SetCombatMode::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    const AAIController* AI = OwnerComp.GetAIOwner();
    AEm160* Monster = AI ? Cast<AEm160>(AI->GetPawn()) : nullptr;
    return IsValid(Monster) && Monster->MonsterState->SetCombatMode(Mode, Duration)
        ? EBTNodeResult::Succeeded : EBTNodeResult::Failed;
}
