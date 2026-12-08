#include "AI/BTTask_Idle.h"
#include "AIController.h"
#include "Em160.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

UBTTask_Idle::UBTTask_Idle()
{
    NodeName = TEXT("Idle Activity");
    bCreateNodeInstance = bNotifyTick = bNotifyTaskFinished = true;
}
EBTNodeResult::Type UBTTask_Idle::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    Cleanup();
    AAIController* AI = OwnerComp.GetAIOwner();
    AEm160* Monster = AI ? Cast<AEm160>(AI->GetPawn()) : nullptr;
    if (!IsValid(Monster) || Monster->MonsterState->GetState() != EMonsterState::Idle)
        return EBTNodeResult::Failed;
    if (!FMath::IsFinite(WaitMin) || !FMath::IsFinite(WaitMax) || WaitMin <= 0.f || WaitMax < WaitMin
        || !FMath::IsFinite(PlayRate) || PlayRate <= 0.f
        || !FMath::IsFinite(MaxMontageDuration) || MaxMontageDuration <= 0.f)
        return EBTNodeResult::Failed;

    AI->StopMovement();
    Monster->GetCharacterMovement()->StopMovementImmediately();
    ActiveMonster = Monster;
    EndsAt = Monster->GetWorld()->GetTimeSeconds() + FMath::FRandRange(WaitMin, WaitMax);
    double Total = 0.;
    for (const FMonsterIdleMontage& Entry : Montages)
        if (Monster->MonsterState->SelectModeMontage(Entry.Montage.Get(), Entry.EnragedMontage.Get()) && FMath::IsFinite(Entry.Weight) && Entry.Weight > 0.f) Total += Entry.Weight;
    double Roll = FMath::FRand() * Total;
    UAnimMontage* Selected = nullptr;
    for (const FMonsterIdleMontage& Entry : Montages)
    {
        if (!Monster->MonsterState->SelectModeMontage(Entry.Montage.Get(), Entry.EnragedMontage.Get()) || !FMath::IsFinite(Entry.Weight) || Entry.Weight <= 0.f) continue;
        Selected = Monster->MonsterState->SelectModeMontage(Entry.Montage.Get(), Entry.EnragedMontage.Get());
        if (Roll < Entry.Weight) break;
        Roll -= Entry.Weight;
    }

    // Empty pool is intentional: use the AnimGraph idle pose while waiting.
    UAnimInstance* Anim = Monster->GetMesh()->GetAnimInstance();
    if (Selected && Anim && !Anim->IsAnyMontagePlaying()
        && Anim->Montage_Play(Selected, PlayRate, EMontagePlayReturnType::MontageLength, 0.f, false) > 0.f)
    {
        ActiveAnim = Anim;
        ActiveMontage = Selected;
        EndsAt = Monster->GetWorld()->GetTimeSeconds() + MaxMontageDuration;
    }
    return EBTNodeResult::InProgress;
}
void UBTTask_Idle::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    AEm160* Monster = ActiveMonster.Get();
    if (!IsValid(Monster) || Monster->MonsterState->GetState() != EMonsterState::Idle)
    {
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        return;
    }
    if (Phase == EIdlePhase::Rest)
    {
        const bool bAnimationFinished = ActiveMontage
            && (!ActiveAnim.IsValid() || !ActiveAnim->Montage_IsActive(ActiveMontage.Get()));
        if (!bAnimationFinished && Monster->GetWorld()->GetTimeSeconds() < EndsAt) return;
        if (Monster->PatrolPoints.IsEmpty() || !PatrolWalk || !PatrolTurn)
        {
            FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
            return;
        }
    }
    const EBTNodeResult::Type Result = UpdatePatrol(*Monster, DeltaSeconds);
    if (Result != EBTNodeResult::InProgress) FinishLatentTask(OwnerComp, Result);
}

bool UBTTask_Idle::PlayPatrolMontage(UAnimMontage* Montage, FName Section, bool bLoop)
{
    UAnimInstance* Anim = ActiveMonster->GetMesh()->GetAnimInstance();
    if (!Anim || !Montage || !Montage->IsValidSectionName(Section)) return false;
    if (UAnimMontage* Current = Anim->GetCurrentActiveMontage(); Current && Current != ActiveMontage)
        return false;
    // The original slow-walk cycle travels 1,316 cm in 9.3 seconds.
    constexpr float WalkClipSpeed = 142.f;
    const float Rate = bLoop ? PatrolSpeed / WalkClipSpeed : 1.f;
    if (Anim->Montage_Play(Montage, Rate, EMontagePlayReturnType::MontageLength, 0.f, false) <= 0.f)
        return false;
    Anim->Montage_JumpToSection(Section, Montage);
    Anim->Montage_SetNextSection(Section, bLoop ? Section : NAME_None, Montage);
    ActiveAnim = Anim;
    ActiveMontage = Montage;
    return true;
}

EBTNodeResult::Type UBTTask_Idle::UpdatePatrol(AEm160& Monster, float DeltaSeconds)
{
    const int32 Count = Monster.PatrolPoints.Num();
    if (!Count) return EBTNodeResult::Succeeded;
    PointIndex %= Count;
    ATargetPoint* Point = Monster.PatrolPoints[PointIndex];
    if (!IsValid(Point))
    {
        PointIndex = (PointIndex + 1) % Count;
        return EBTNodeResult::Succeeded;
    }
    const FVector Offset = Point->GetActorLocation() - Monster.GetActorLocation();
    const double Distance = Offset.Size2D();
    if (Distance <= ArrivalRadius)
    {
        PointIndex = (PointIndex + 1) % Count;
        return EBTNodeResult::Succeeded;
    }

    const double Now = Monster.GetWorld()->GetTimeSeconds();
    const FVector Direction = Offset.GetSafeNormal2D();
    const float Heading = Direction.Rotation().Yaw;
    auto FaceHeading = [&Monster](float Yaw)
    {
        const FRotator Facing(0.f, Yaw, 0.f);
        Monster.SetActorRotation(Facing);
        if (AController* Controller = Monster.GetController()) Controller->SetControlRotation(Facing);
    };
    if (Phase == EIdlePhase::Turn)
    {
        const int32 Section = PatrolTurn->GetSectionIndex(TurnAngle > 0.f ? TEXT("Right") : TEXT("Left"));
        if (!ActiveAnim.IsValid() || Section == INDEX_NONE) return EBTNodeResult::Failed;
        if (UAnimMontage* Current = ActiveAnim->GetCurrentActiveMontage(); Current && Current != PatrolTurn)
            return EBTNodeResult::Failed;
        float Begin, End;
        PatrolTurn->GetSectionStartAndEndTime(Section, Begin, End);
        const bool bActive = ActiveAnim->Montage_IsPlaying(PatrolTurn);
        const float Time = bActive ? ActiveAnim->Montage_GetPosition(PatrolTurn) : End;
        // The feet pivot during the first half of the clip and settle during the second.
        const float Alpha = FMath::Clamp((Time - Begin) / FMath::Max(.01f, .5f * (End - Begin)), 0.f, 1.f);
        FaceHeading(StartYaw + TurnAngle * FMath::SmoothStep(0.f, 1.f, Alpha));
        if (bActive && Time < End - .12f) return EBTNodeResult::InProgress;
        Phase = EIdlePhase::Rest;
    }
    if (Phase == EIdlePhase::Rest)
    {
        StartYaw = Monster.GetActorRotation().Yaw;
        TurnAngle = FMath::Clamp(FMath::FindDeltaAngleDegrees(StartYaw, Heading), -90.f, 90.f);
        if (FMath::Abs(TurnAngle) > 12.f)
        {
            if (!PlayPatrolMontage(PatrolTurn, TurnAngle > 0.f ? TEXT("Right") : TEXT("Left"), false))
                return EBTNodeResult::Failed;
            Phase = EIdlePhase::Turn;
            return EBTNodeResult::InProgress;
        }
        if (!PlayPatrolMontage(PatrolWalk, TEXT("Default"), true)) return EBTNodeResult::Failed;
        OriginalWalkSpeed = Monster.GetCharacterMovement()->MaxWalkSpeed;
        Monster.GetCharacterMovement()->MaxWalkSpeed = PatrolSpeed;
        Phase = EIdlePhase::Walk;
        ProgressTime = Now;
        ProgressDistance = Distance;
    }
    if (!ActiveAnim.IsValid() || !ActiveAnim->Montage_IsPlaying(PatrolWalk)) return EBTNodeResult::Failed;
    if (ProgressDistance - Distance >= 10.)
    {
        ProgressDistance = Distance;
        ProgressTime = Now;
    }
    else if (Now - ProgressTime > 3.)
    {
        PointIndex = (PointIndex + 1) % Count;
        return EBTNodeResult::Succeeded;
    }
    FaceHeading(FMath::FixedTurn(Monster.GetActorRotation().Yaw, Heading, 120.f * DeltaSeconds));
    Monster.AddMovementInput(Direction);
    return EBTNodeResult::InProgress;
}
void UBTTask_Idle::Cleanup()
{
    if (Phase == EIdlePhase::Walk && ActiveMonster.IsValid())
    {
        UCharacterMovementComponent* Movement = ActiveMonster->GetCharacterMovement();
        Movement->MaxWalkSpeed = OriginalWalkSpeed;
        ActiveMonster->ConsumeMovementInputVector();
        Movement->StopMovementImmediately();
    }
    Phase = EIdlePhase::Rest;
    if (UAnimInstance* Anim = ActiveAnim.Get(); Anim && ActiveMontage && Anim->Montage_IsActive(ActiveMontage.Get()))
        Anim->Montage_Stop(0.1f, ActiveMontage.Get());
    ActiveAnim.Reset();
    ActiveMonster.Reset();
    ActiveMontage = nullptr;
}
EBTNodeResult::Type UBTTask_Idle::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    Cleanup();
    return EBTNodeResult::Aborted;
}
void UBTTask_Idle::OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result)
{
    Cleanup();
    Super::OnTaskFinished(OwnerComp, NodeMemory, Result);
}
