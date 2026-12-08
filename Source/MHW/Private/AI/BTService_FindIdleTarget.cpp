#include "AI/BTService_FindIdleTarget.h"
#include "AI/MonsterTargeting.h"
#include "AI/Em160AIController.h"
#include "Em160.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "Kismet/GameplayStatics.h"

UBTService_FindIdleTarget::UBTService_FindIdleTarget()
{
    NodeName = TEXT("Find Idle Target (Distance)");
    bNotifyTick = true;
    Interval = 0.2f;
    RandomDeviation = 0.f;
}
void UBTService_FindIdleTarget::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);
    AEm160AIController* AI = Cast<AEm160AIController>(OwnerComp.GetAIOwner());
    AEm160* Monster = AI ? Cast<AEm160>(AI->GetPawn()) : nullptr;
    if (!IsValid(Monster)) return;
    UMonsterStateComponent* State = Monster->MonsterState.Get();
    if (State->GetState() != EMonsterState::Idle || State->GetStateElapsedSeconds() < IdleDetectionDelay) return;
    AActor* Target = UGameplayStatics::GetPlayerPawn(&OwnerComp, 0);
    if (MonsterTargeting::IsWithinRange(*Monster, Target, AcquireDistance) && AI->SetTargetActor(Target))
        State->HandleAlertRequested();
}
