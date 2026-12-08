#include "AI/BTTask_StateReaction.h"
#include "AI/MonsterTargeting.h"
#include "AIController.h"
#include "Em160.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

UBTTask_StateReaction::UBTTask_StateReaction()
{
    NodeName = TEXT("Play State Reaction");
    bCreateNodeInstance = bNotifyTick = bNotifyTaskFinished = true;
}
bool UBTTask_StateReaction::PlayReaction(UAnimMontage* Montage, float StartTime)
{
    AEm160* Monster = ActiveMonster.Get();
    UAnimInstance* Anim = Monster ? Monster->GetMesh()->GetAnimInstance() : nullptr;
    if (!Anim || !Montage || !FMath::IsFinite(PlayRate) || PlayRate <= 0.f
        || Anim->Montage_Play(Montage, PlayRate, EMontagePlayReturnType::MontageLength, StartTime) <= 0.f)
    {
        UE_LOG(LogTemp, Warning, TEXT("StateReaction: missing or unplayable Montage."));
        return false;
    }
    ActiveAnim = Anim;
    ActiveMontage = Montage;
    const FAnimMontageInstance* Playing = Anim->GetActiveInstanceForMontage(Montage);
    if (!Playing) return false;
    ActiveInstanceId = Playing->GetInstanceID();
    // 倒地只有一条原片可选时也保留来袭方向。各侧的解放解除使用各自录制的位移。
    if (ExpectedState == EMonsterState::Controlled && !bRecovering &&
        (ActiveReaction == EArkveldHitReaction::Topple || ActiveReaction == EArkveldHitReaction::EnhancedTopple))
    {
        const FVector LocalTravel = Montage->ExtractRootMotionFromTrackRange(0.f, Montage->GetPlayLength(), FAnimExtractContext()).GetTranslation();
        const FVector WorldTravel = Monster->GetMesh()->GetComponentTransform().TransformVectorNoScale(LocalTravel).GetSafeNormal2D();
        auto& Redirect = Monster->GetCharacterMovement()->ProcessRootMotionPostConvertToWorld;
        if (!WorldTravel.IsNearlyZero() && !Redirect.IsBound())
        {
            const float AwayYaw = Monster->GetActorRotation().Yaw + Monster->MonsterState->GetControlHitAngle() + 180.f;
            RootMotionYawOffset = FMath::FindDeltaAngleDegrees(WorldTravel.Rotation().Yaw, AwayYaw);
            Redirect.BindUObject(this, &UBTTask_StateReaction::RedirectToppleMotion);
        }
    }
    return true;
}
FTransform UBTTask_StateReaction::RedirectToppleMotion(const FTransform& WorldDelta, UCharacterMovementComponent*, float)
{
    FTransform Result = WorldDelta;
    Result.SetTranslation(WorldDelta.GetTranslation().RotateAngleAxis(RootMotionYawOffset, FVector::UpVector));
    return Result;
}
EBTNodeResult::Type UBTTask_StateReaction::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    Cleanup();
    AAIController* AI = OwnerComp.GetAIOwner();
    AEm160* Monster = AI ? Cast<AEm160>(AI->GetPawn()) : nullptr;
    if (!IsValid(Monster) || (ExpectedState != EMonsterState::Controlled && ExpectedState != EMonsterState::Dead))
        return EBTNodeResult::Failed;
    UMonsterStateComponent* State = Monster->MonsterState.Get();
    if (State->GetState() != ExpectedState) return EBTNodeResult::Failed;
    ActiveMonster = Monster;
    ActiveReaction = State->GetHitReaction();
    ActiveClip = INDEX_NONE;
    bRecovering = false;
    AI->StopMovement();
    AI->ClearFocus(EAIFocusPriority::Gameplay);
    Monster->GetCharacterMovement()->StopMovementImmediately();
    Monster->StopAction();

    if (ExpectedState == EMonsterState::Dead)
    {
        // 空中死亡仍由重力落地，Landed 再锁住移动。
        if (!Monster->GetCharacterMovement()->IsFalling())
            Monster->GetCharacterMovement()->DisableMovement();
        if (!State->TryStartDeathPresentation()) return EBTNodeResult::InProgress;
        UAnimMontage* Death = State->SelectModeMontage(DeathMontage.Get(), EnragedDeathMontage.Get());
        if (Death)
        {
            // A transient copy holds the final pose without modifying the shared asset.
            UAnimMontage* Copy = DuplicateObject<UAnimMontage>(Death, this);
            Copy->SetFlags(RF_Transient);
            Copy->bEnableAutoBlendOut = false;
            // Play every section once in chronological order; remove authored cycles.
            Copy->CompositeSections.Sort([](const FCompositeSection& A, const FCompositeSection& B)
            {
                return A.GetTime() < B.GetTime();
            });
            for (int32 I = 0; I < Copy->CompositeSections.Num(); ++I)
                Copy->CompositeSections[I].NextSectionName = I + 1 < Copy->CompositeSections.Num()
                    ? Copy->CompositeSections[I + 1].SectionName : NAME_None;
            PlayReaction(Copy);
        }
        else UE_LOG(LogTemp, Warning, TEXT("Death state is active but DeathMontage is missing."));
        return EBTNodeResult::InProgress;
    }

    float BestDistance = TNumericLimits<float>::Max();
    for (int32 Index = 0; Index < ReactionClips.Num(); ++Index)
    {
        const auto& Clip = ReactionClips[Index];
        if (Clip.Reaction != ActiveReaction || !Clip.Montage) continue;
        const float Distance = FMath::Abs(FMath::FindDeltaAngleDegrees(State->GetControlHitAngle(), Clip.HitAngle));
        if (Distance < BestDistance)
        {
            BestDistance = Distance;
            ActiveClip = Index;
        }
    }
    if (ReactionClips.IsValidIndex(ActiveClip)) PlayReaction(ReactionClips[ActiveClip].Montage);
    else UE_LOG(LogTemp, Warning, TEXT("StateReaction: no montage configured for reaction %d."), static_cast<int32>(ActiveReaction));
    return EBTNodeResult::InProgress;
}
void UBTTask_StateReaction::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    AEm160* Monster = ActiveMonster.Get();
    if (!IsValid(Monster))
    {
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        return;
    }
    UMonsterStateComponent* State = Monster->MonsterState.Get();
    if (State->GetState() != ExpectedState
        || (ExpectedState == EMonsterState::Controlled && State->GetHitReaction() != ActiveReaction))
    {
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        return;
    }
    if (ExpectedState == EMonsterState::Dead) return;

    const FAnimMontageInstance* Playing = ActiveAnim.IsValid() ? ActiveAnim->GetMontageInstanceForID(ActiveInstanceId) : nullptr;
    if (Playing && Playing->IsActive() && (bRecovering || !State->IsControlReleaseRequested())) return;
    if (!bRecovering && ReactionClips.IsValidIndex(ActiveClip))
    {
        const auto& Clip = ReactionClips[ActiveClip];
        if (Clip.Recovery)
        {
            StopPlayback();
            bRecovering = true;
            if (PlayReaction(Clip.Recovery, Clip.RecoveryStartTime)) return;
        }
    }
    FinishControl(OwnerComp);
}
void UBTTask_StateReaction::FinishControl(UBehaviorTreeComponent& OwnerComp)
{
    AEm160* Monster = ActiveMonster.Get();
    UMonsterStateComponent* State = Monster->MonsterState.Get();
    const UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
    const AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    const bool bHasTarget = MonsterTargeting::IsWithinRange(*Monster, Target, ResumeCombatDistance);
    Cleanup();
    const bool bChanged = State->HandleControlFinished(bHasTarget);
    if (OwnerComp.GetTaskStatus(this) == EBTTaskStatus::Active)
        FinishLatentTask(OwnerComp, bChanged ? EBTNodeResult::Succeeded : EBTNodeResult::Failed);
}
void UBTTask_StateReaction::StopPlayback()
{
    if (AEm160* Monster = ActiveMonster.Get())
    {
        auto& Redirect = Monster->GetCharacterMovement()->ProcessRootMotionPostConvertToWorld;
        if (Redirect.IsBoundToObject(this)) Redirect.Unbind();
    }
    if (UAnimInstance* Anim = ActiveAnim.Get(); Anim && ActiveMontage)
    {
        const FAnimMontageInstance* Playing = Anim->GetActiveInstanceForMontage(ActiveMontage.Get());
        if (Playing && Playing->GetInstanceID() == ActiveInstanceId) Anim->Montage_Stop(0.1f, ActiveMontage.Get());
    }
    ActiveAnim.Reset();
    ActiveInstanceId = INDEX_NONE;
    ActiveMontage = nullptr;
}
void UBTTask_StateReaction::Cleanup()
{
    // A dead actor keeps its death pose even if the tree is stopped/restarted.
    if (ExpectedState == EMonsterState::Dead)
    {
        ActiveInstanceId = INDEX_NONE;
        ActiveAnim.Reset();
        ActiveMontage = nullptr;
    }
    else StopPlayback();
    ActiveMonster.Reset();
}
EBTNodeResult::Type UBTTask_StateReaction::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    Cleanup();
    return EBTNodeResult::Aborted;
}
void UBTTask_StateReaction::OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result)
{
    Cleanup();
    Super::OnTaskFinished(OwnerComp, NodeMemory, Result);
}
