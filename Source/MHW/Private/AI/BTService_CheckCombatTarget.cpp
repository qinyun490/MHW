#include "AI/BTService_CheckCombatTarget.h"
#include "AI/MonsterTargeting.h"
#include "AIController.h"
#include "Em160.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/Components/MonsterStateComponent.h"

UBTService_CheckCombatTarget::UBTService_CheckCombatTarget()
{
    NodeName = TEXT("Check Combat Target");
    bNotifyTick = true;
    Interval = 0.2f;
    RandomDeviation = 0.f;
    // Root-attached service keeps ticking across short attack/failure branches.
}
void UBTService_CheckCombatTarget::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);
    AAIController* Controller = OwnerComp.GetAIOwner();
    AEm160* Monster = Controller ? Cast<AEm160>(Controller->GetPawn()) : nullptr;
    const UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
    if (!IsValid(Monster) || !BB) return;
    UMonsterStateComponent* State = Monster->MonsterState.Get();
    if (State->GetState() != EMonsterState::Combat) return;
    if (!FMath::IsFinite(LoseTargetDistance) || LoseTargetDistance <= 0.f
        || !FMath::IsFinite(LoseTargetDelay) || LoseTargetDelay < 0.f) return;
    const AActor* Target = Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor")));
    State->UpdateCombatTargetStatus(IsValid(Target) && Target != Monster,
        MonsterTargeting::IsWithinRange(*Monster, Target, LoseTargetDistance), LoseTargetDelay);
}
