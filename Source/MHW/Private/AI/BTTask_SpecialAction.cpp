#include "AI/BTTask_SpecialAction.h"
#include "AI/MonsterTargeting.h"
#include "AIController.h"
#include "Em160.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

UBTTask_SpecialAction::UBTTask_SpecialAction()
{
    NodeName = TEXT("Play Special Action");
    bCreateNodeInstance = bNotifyTick = bNotifyTaskFinished = true;
}
EBTNodeResult::Type UBTTask_SpecialAction::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    Cleanup();
    AAIController* AI = OwnerComp.GetAIOwner();
    AEm160* Monster = AI ? Cast<AEm160>(AI->GetPawn()) : nullptr;
    if (!IsValid(Monster) || Monster->MonsterState->GetState() != EMonsterState::Special)
        return EBTNodeResult::Failed;
    ActiveMonster = Monster;
    Action = Monster->MonsterState->GetSpecialAction();
    bEnded = bInterrupted = false;
    const TObjectPtr<UAnimMontage>* Entry = Montages.Find(Action);
    
    const TObjectPtr<UAnimMontage>* Enhanced = EnragedMontages.Find(Action);
    UAnimMontage* Montage = Monster->MonsterState->SelectModeMontage(Entry ? Entry->Get() : nullptr, Enhanced ? Enhanced->Get() : nullptr);
    UAnimInstance* Anim = Monster->GetMesh()->GetAnimInstance();
    if (!Anim || !Montage || !Montage->bEnableAutoBlendOut
        || !FMath::IsFinite(PlayRate) || PlayRate <= 0.f
        || !FMath::IsFinite(MaxDuration) || MaxDuration <= 0.f
        || !FMath::IsFinite(CombatEntryDistance) || CombatEntryDistance <= 0.f)
    {
        UE_LOG(LogTemp, Warning, TEXT("SpecialAction: missing one-shot Montage or invalid settings for %d."), static_cast<int32>(Action));
        bEnded = bInterrupted = true;
        return EBTNodeResult::InProgress; // Defer state changes until after ExecuteTask.
    }
    AI->StopMovement();
    Monster->GetCharacterMovement()->StopMovementImmediately();
    Monster->StopAction();
    ActiveAnim = Anim;
    ActiveMontage = Montage;
    if (AEm160::PlayTransitionMontage(*Anim, *Montage, PlayRate) <= 0.f)
    {
        ActiveAnim.Reset();
        ActiveMontage = nullptr;
        bEnded = bInterrupted = true;
        return EBTNodeResult::InProgress;
    }
    FOnMontageBlendingOutStarted BlendOut;
    BlendOut.BindUObject(this, &UBTTask_SpecialAction::OnBlendOut);
    Anim->Montage_SetBlendingOutDelegate(BlendOut, Montage);
    return EBTNodeResult::InProgress;
}
void UBTTask_SpecialAction::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    AEm160* Monster = ActiveMonster.Get();
    if (!IsValid(Monster))
    {
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        return;
    }
    UMonsterStateComponent* State = Monster->MonsterState.Get();
    if (State->GetState() != EMonsterState::Special || State->GetSpecialAction() != Action)
    {
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        return;
    }
    const bool bTimeout = State->GetStateElapsedSeconds() >= MaxDuration;
    // 与吼叫效果的结束时机一致。交由下一次行为树 Tick 切换状态，避免在动画回调内重入。
    if (!bEnded && ActiveAnim.IsValid() && ActiveMontage && !bTimeout) return;
    const bool bSuccess = bEnded && !bInterrupted && !bTimeout;
    const UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
    const AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    const bool bHasTarget = MonsterTargeting::IsWithinRange(*Monster, Target, CombatEntryDistance);
    const EMonsterSpecialAction FinishedAction = Action;
    Cleanup();
    const bool bChanged = State->HandleSpecialFinished(FinishedAction, bSuccess, bHasTarget);
    if (OwnerComp.GetTaskStatus(this) == EBTTaskStatus::Active)
        FinishLatentTask(OwnerComp, bSuccess && bChanged ? EBTNodeResult::Succeeded : EBTNodeResult::Failed);
}
void UBTTask_SpecialAction::OnBlendOut(UAnimMontage* Montage, bool bWasInterrupted)
{
    if (Montage != ActiveMontage.Get()) return;
    bEnded = true;
    bInterrupted = bWasInterrupted;
}
void UBTTask_SpecialAction::Cleanup()
{
    if (UAnimInstance* Anim = ActiveAnim.Get(); Anim && ActiveMontage)
    {
        if (auto* BlendOut = Anim->Montage_GetBlendingOutDelegate(ActiveMontage.Get())) BlendOut->Unbind();
        if (Anim->Montage_IsActive(ActiveMontage.Get())) Anim->Montage_Stop(0.1f, ActiveMontage.Get());
    }
    ActiveMonster.Reset();
    ActiveAnim.Reset();
    ActiveMontage = nullptr;
}
EBTNodeResult::Type UBTTask_SpecialAction::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    Cleanup();
    return EBTNodeResult::Aborted;
}
void UBTTask_SpecialAction::OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result)
{
    Cleanup();
    Super::OnTaskFinished(OwnerComp, NodeMemory, Result);
}
