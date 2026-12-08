#include "AI/BTTask_SearchTarget.h"
#include "AI/Em160AIController.h"
#include "AI/MonsterTargeting.h"
#include "Em160.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

UBTTask_SearchTarget::UBTTask_SearchTarget()
{
    NodeName = TEXT("Search Target (Distance)");
    bCreateNodeInstance = bNotifyTick = bNotifyTaskFinished = true;
}
EBTNodeResult::Type UBTTask_SearchTarget::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    Cleanup();
    AEm160AIController* AI = Cast<AEm160AIController>(OwnerComp.GetAIOwner());
    AEm160* Monster = AI ? Cast<AEm160>(AI->GetPawn()) : nullptr;
    if (!IsValid(Monster) || Monster->MonsterState->GetState() != EMonsterState::Searching)
        return EBTNodeResult::Failed;
    AI->StopMovement();
    Monster->GetCharacterMovement()->StopMovementImmediately();
    // Resolve an already nearby target/expired search before starting an optional animation.
    const EBTNodeResult::Type Result = UpdateSearch(OwnerComp);
    if (Result != EBTNodeResult::InProgress) return Result;
    UAnimInstance* Anim = Monster->GetMesh()->GetAnimInstance();
    ActiveMontage = Monster->MonsterState->SelectModeMontage(SearchMontage.Get(), EnragedSearchMontage.Get());
    if (ActiveMontage && Anim && FMath::IsFinite(PlayRate) && PlayRate > 0.f
        && Anim->Montage_Play(ActiveMontage.Get(), PlayRate) > 0.f)
        ActiveAnim = Anim;
    return EBTNodeResult::InProgress;
}
EBTNodeResult::Type UBTTask_SearchTarget::UpdateSearch(UBehaviorTreeComponent& OwnerComp)
{
    AEm160AIController* AI = Cast<AEm160AIController>(OwnerComp.GetAIOwner());
    AEm160* Monster = AI ? Cast<AEm160>(AI->GetPawn()) : nullptr;
    UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
    if (!IsValid(Monster) || !BB) return EBTNodeResult::Failed;
    UMonsterStateComponent* State = Monster->MonsterState.Get();
    if (State->GetState() != EMonsterState::Searching) return EBTNodeResult::Failed;
    if (!FMath::IsFinite(SearchDuration) || SearchDuration <= 0.f
        || !FMath::IsFinite(ReacquireDistance) || ReacquireDistance <= 0.f)
    {
        Cleanup();
        State->HandleSearchExpired();
        return EBTNodeResult::Failed;
    }
    AActor* Candidate = Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor")));
    if (!MonsterTargeting::IsWithinRange(*Monster, Candidate, ReacquireDistance))
        Candidate = UGameplayStatics::GetPlayerPawn(&OwnerComp, 0);
    if (MonsterTargeting::IsWithinRange(*Monster, Candidate, ReacquireDistance) && AI->SetTargetActor(Candidate))
    {
        Cleanup();
        return State->HandleTargetAcquired() ? EBTNodeResult::Succeeded : EBTNodeResult::Failed;
    }
    if (State->GetStateElapsedSeconds() >= SearchDuration)
    {
        Cleanup();
        BB->ClearValue(TEXT("TargetActor"));
        return State->HandleSearchExpired() ? EBTNodeResult::Succeeded : EBTNodeResult::Failed;
    }
    return EBTNodeResult::InProgress;
}
void UBTTask_SearchTarget::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    const EBTNodeResult::Type Result = UpdateSearch(OwnerComp);
    if (Result != EBTNodeResult::InProgress && OwnerComp.GetTaskStatus(this) == EBTTaskStatus::Active)
        FinishLatentTask(OwnerComp, Result);
}
void UBTTask_SearchTarget::Cleanup()
{
    if (UAnimInstance* Anim = ActiveAnim.Get(); Anim && ActiveMontage && Anim->Montage_IsActive(ActiveMontage.Get()))
        Anim->Montage_Stop(0.1f, ActiveMontage.Get());
    ActiveAnim.Reset();
    ActiveMontage = nullptr;
}
EBTNodeResult::Type UBTTask_SearchTarget::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    Cleanup();
    return EBTNodeResult::Aborted;
}
void UBTTask_SearchTarget::OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result)
{
    Cleanup();
    Super::OnTaskFinished(OwnerComp, NodeMemory, Result);
}
