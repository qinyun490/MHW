#include "AI/BTTask_WaitAction.h"
#include "AIController.h"
#include "Em160.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "Components/SkeletalMeshComponent.h"

UBTTask_WaitAction::UBTTask_WaitAction()
{
    NodeName = TEXT("Wait Action (Montage)");
    bCreateNodeInstance = bNotifyTick = bNotifyTaskFinished = true;
}
EBTNodeResult::Type UBTTask_WaitAction::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    Cleanup();
    AAIController* AI = OwnerComp.GetAIOwner();
    AEm160* Monster = AI ? Cast<AEm160>(AI->GetPawn()) : nullptr;
    if (!IsValid(Monster) || Monster->MonsterState->GetState() != EMonsterState::Combat)
        return EBTNodeResult::Failed;
    if (Monster->MonsterState->IsEnraged()) return EBTNodeResult::Succeeded;
    if (!FMath::IsFinite(PlayChance) || !FMath::IsFinite(ExhaustedPlayChance) || !FMath::IsFinite(PlayRate) || PlayRate <= 0.f
        || !FMath::IsFinite(MaxDuration) || MaxDuration <= 0.f) return EBTNodeResult::Failed;
    // An optional action declining to run must not fail its parent Sequence.
    if (FMath::FRand() >= Monster->MonsterState->GetWaitActionChance(PlayChance, ExhaustedPlayChance)) return EBTNodeResult::Succeeded;

    double Total = 0.;
    for (const FMonsterIdleMontage& Entry : Montages)
        if (Monster->MonsterState->SelectModeMontage(Entry.Montage.Get(), Entry.EnragedMontage.Get())
            && FMath::IsFinite(Entry.Weight) && Entry.Weight > 0.f) Total += Entry.Weight;
    if (Total <= 0.) return EBTNodeResult::Succeeded;
    double Roll = FMath::FRand() * Total;
    UAnimMontage* Selected = nullptr;
    for (const FMonsterIdleMontage& Entry : Montages)
    {
        UAnimMontage* Candidate = Monster->MonsterState->SelectModeMontage(Entry.Montage.Get(), Entry.EnragedMontage.Get());
        if (!Candidate || !FMath::IsFinite(Entry.Weight) || Entry.Weight <= 0.f) continue;
        Selected = Candidate;
        if (Roll < Entry.Weight) break;
        Roll -= Entry.Weight;
    }
    UAnimInstance* Anim = Monster->GetMesh()->GetAnimInstance();
    if (!Anim || !Selected || !Selected->bEnableAutoBlendOut || Monster->IsActionInProgress()
        || Anim->IsAnyMontagePlaying()) return EBTNodeResult::Failed;
    if (Anim->Montage_Play(Selected, PlayRate, EMontagePlayReturnType::MontageLength, 0.f, false) <= 0.f)
        return EBTNodeResult::Failed;
    ActiveMonster = Monster;
    ActiveAnim = Anim;
    ActiveMontage = Selected;
    Elapsed = 0.f;
    bEnded = bInterrupted = false;
    FOnMontageEnded End;
    End.BindUObject(this, &UBTTask_WaitAction::MontageEnded);
    Anim->Montage_SetEndDelegate(End, Selected);
    return EBTNodeResult::InProgress;
}
void UBTTask_WaitAction::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    AEm160* Monster = ActiveMonster.Get();
    Elapsed += DeltaSeconds;
    if (!Monster || Monster->MonsterState->GetState() != EMonsterState::Combat || Elapsed >= MaxDuration)
    {
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        return;
    }
    if (bEnded)
        FinishLatentTask(OwnerComp, bInterrupted ? EBTNodeResult::Failed : EBTNodeResult::Succeeded);
    else if (!ActiveAnim.IsValid() || !ActiveAnim->Montage_IsActive(ActiveMontage.Get()))
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
}
void UBTTask_WaitAction::MontageEnded(UAnimMontage* Montage, bool bWasInterrupted)
{
    bEnded = true;
    bInterrupted = bWasInterrupted;
}
void UBTTask_WaitAction::Cleanup()
{
    if (UAnimInstance* Anim = ActiveAnim.Get(); Anim && ActiveMontage)
    {
        if (FOnMontageEnded* End = Anim->Montage_GetEndedDelegate(ActiveMontage.Get())) End->Unbind();
        if (Anim->Montage_IsActive(ActiveMontage.Get())) Anim->Montage_Stop(0.1f, ActiveMontage.Get());
    }
    ActiveMonster.Reset();
    ActiveAnim.Reset();
    ActiveMontage = nullptr;
}
EBTNodeResult::Type UBTTask_WaitAction::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    Cleanup();
    return EBTNodeResult::Aborted;
}
void UBTTask_WaitAction::OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result)
{
    Cleanup();
    Super::OnTaskFinished(OwnerComp, NodeMemory, Result);
}
