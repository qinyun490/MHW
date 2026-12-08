#include "AI/BTTask_RequestSpecialAction.h"
#include "AIController.h"
#include "Em160.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Combat/Components/MonsterStateComponent.h"

UBTTask_RequestSpecialAction::UBTTask_RequestSpecialAction()
{
    NodeName = TEXT("Request Special Action");
}
EBTNodeResult::Type UBTTask_RequestSpecialAction::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    const AAIController* AI = OwnerComp.GetAIOwner();
    AEm160* Monster = AI ? Cast<AEm160>(AI->GetPawn()) : nullptr;
    return IsValid(Monster) && Monster->MonsterState->HandleSpecialRequested(Action)
        ? EBTNodeResult::Succeeded : EBTNodeResult::Failed;
}
