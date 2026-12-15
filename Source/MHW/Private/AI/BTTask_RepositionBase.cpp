#include "AI/BTTask_RepositionBase.h"
#include "Em160.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Engine/World.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

#include "AnimNotifyState_MotionWarping.h"
#include "RootMotionModifier.h"
#include "RootMotionModifier_SkewWarp.h"

DEFINE_LOG_CATEGORY_STATIC(LogMonsterReposition, Log, All);

UBTTask_RepositionBase::UBTTask_RepositionBase()
{
    bCreateNodeInstance = true;
    bNotifyTick = true;
    bNotifyTaskFinished = true;
}

EBTNodeResult::Type UBTTask_RepositionBase::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    Cleanup();
    AAIController* Controller = OwnerComp.GetAIOwner();
    AEm160* Monster = Controller ? Cast<AEm160>(Controller->GetPawn()) : nullptr;
    const UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
    AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    if (!IsValid(Monster) || !IsValid(Target) || Target == Monster || !Monster->CanReposition())
    {
        UE_LOG(LogMonsterReposition, Verbose, TEXT("%s unavailable: target=%s can reposition=%d"), *GetNodeName(), *GetNameSafe(Target), IsValid(Monster) && Monster->CanReposition());
        return EBTNodeResult::Failed;
    }
    if (!FMath::IsFinite(CooldownSeconds) || CooldownSeconds < 0.0f
        || !FMath::IsFinite(RetryDelay) || RetryDelay < 0.1f
        || !FMath::IsFinite(MaxDuration) || MaxDuration <= 0.0f || !IsConfigurationValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: invalid reposition settings."), *GetNodeName());
        return EBTNodeResult::Failed;
    }

    const double Now = Monster->GetWorld()->GetTimeSeconds();
    if (Now < Monster->GetRepositionReadyTime(IsTurnTask()))
    {
        return EBTNodeResult::Succeeded; // 可选动作：冷却中直接继续选招。
    }
    const float Chance = GetStartChance(*Monster, *Target);
    UE_LOG(LogMonsterReposition, Verbose, TEXT("%s: distance=%.1f chance=%.2f"), *GetNodeName(), FVector::Dist2D(Monster->GetActorLocation(), Target->GetActorLocation()), Chance);
    if (!FMath::IsFinite(Chance))
    {
        return EBTNodeResult::Failed;
    }
    Monster->SetRepositionReadyTime(IsTurnTask(), Now + RetryDelay);
    if (Chance <= 0.0f || (Chance < 1.0f && FMath::FRand() >= Chance))
    {
        return EBTNodeResult::Succeeded;
    }
    if (!Monster->BeginReposition(this))
    {
        return EBTNodeResult::Failed;
    }
    ActiveMonster = Monster;
    ActiveController = Controller;
    ActiveTarget = Target;
    bOwnsAdjustment = true;
    StartedAt = Now;
    const EBTNodeResult::Type Result = StartAdjustment();
    if (Result != EBTNodeResult::InProgress)
    {
        Cleanup();
    }
    return Result;
}

void UBTTask_RepositionBase::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    AEm160* Monster = ActiveMonster.Get();
    AAIController* Controller = ActiveController.Get();
    const UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
    EBTNodeResult::Type Result = EBTNodeResult::Failed;
    if (Monster && Controller && Controller == OwnerComp.GetAIOwner() && Controller->GetPawn() == Monster
        && ActiveTarget.IsValid() && BB && BB->GetValueAsObject(TEXT("TargetActor")) == ActiveTarget.Get()
        && Monster->CanReposition() && Monster->IsRepositionOwner(this)
        && Monster->GetWorld()->GetTimeSeconds() - StartedAt < MaxDuration)
    {
        Result = UpdateAdjustment(DeltaSeconds);
    }
    if (Result != EBTNodeResult::InProgress)
    {
        Cleanup();
        FinishLatentTask(OwnerComp, Result);
    }
}

EBTNodeResult::Type UBTTask_RepositionBase::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    Cleanup();
    return EBTNodeResult::Aborted;
}

void UBTTask_RepositionBase::OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result)
{
    Cleanup();
    Super::OnTaskFinished(OwnerComp, NodeMemory, Result);
}

void UBTTask_RepositionBase::Cleanup()
{
    if (bOwnsAdjustment)
    {
        StopAdjustment();
        StopMovementMontage();
        if (AEm160* Monster = ActiveMonster.Get())
        {
            Monster->SetRepositionReadyTime(IsTurnTask(), Monster->GetWorld()->GetTimeSeconds()
                + FMath::Max(CooldownSeconds, RetryDelay));
            Monster->EndReposition(this);
        }
    }
    bOwnsAdjustment = false;
    ActiveMonster.Reset();
    ActiveController.Reset();
    ActiveTarget.Reset();
}

bool UBTTask_RepositionBase::HasWarpWindow(const UAnimMontage* Montage, FName Target, bool bTranslation,
    float MinTime, float MaxTime)
{
    if (!Montage) return false;
    if (MaxTime < 0.f) MaxTime = Montage->GetPlayLength();
    for (const FAnimNotifyEvent& Event : Montage->Notifies)
    {
        const auto* Notify = Cast<UAnimNotifyState_MotionWarping>(Event.NotifyStateClass);
        const auto* Warp = Notify ? Cast<URootMotionModifier_SkewWarp>(Notify->RootMotionModifier) : nullptr;
        if (Warp && Warp->WarpTargetName == Target && Warp->bWarpRotation
            && Warp->bWarpTranslation == bTranslation
            && Warp->RotationType == EMotionWarpRotationType::Default
            && Warp->WarpPointAnimProvider == EWarpPointAnimProvider::None
            && (!bTranslation || (Warp->bIgnoreZAxis && Warp->bWarpToFeetLocation))
            && Event.GetTriggerTime() >= MinTime - 0.001f
            && Event.GetEndTriggerTime() <= MaxTime + 0.001f
            && Event.GetEndTriggerTime() > Event.GetTriggerTime()) return true;
    }
    return false;
}

bool UBTTask_RepositionBase::PlayMovementMontage(UAnimMontage* Montage, float Rate, FName Section)
{
    AEm160* Monster = ActiveMonster.Get();
    UAnimInstance* Anim = Monster->GetMesh()->GetAnimInstance();
    if (!Montage || !Montage->HasRootMotion() || !Montage->bEnableAutoBlendOut || !Anim || !Monster->MotionWarping
        || !FMath::IsFinite(Rate) || Rate <= 0.f || Anim->GetCurrentActiveMontage()
        || (Anim->RootMotionMode != ERootMotionMode::RootMotionFromMontagesOnly
            && Anim->RootMotionMode != ERootMotionMode::RootMotionFromEverything))
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: requires a root-motion Montage, idle AnimInstance and enabled root motion."), *GetNodeName());
        return false;
    }
    auto* Move = Monster->GetCharacterMovement();
    ActiveController->StopMovement();
    Move->StopMovementImmediately();
    bOldYaw = Monster->bUseControllerRotationYaw;
    bOldOrient = Move->bOrientRotationToMovement;
    bOldDesired = Move->bUseControllerDesiredRotation;
    bSavedRotation = true;
    Monster->bUseControllerRotationYaw = false;
    Move->bOrientRotationToMovement = false;
    Move->bUseControllerDesiredRotation = false;
    MovementAnim = Anim;
    MovementMontage = Montage;
    bMontageEnded = bMontageInterrupted = false;
    if (AEm160::PlayTransitionMontage(*Anim, *Montage, Rate, false) <= 0.f) return false;
    if (!Section.IsNone()) Anim->Montage_JumpToSection(Section, Montage);
    FOnMontageBlendingOutStarted BlendOut;
    BlendOut.BindUObject(this, &UBTTask_RepositionBase::OnMovementBlendOut);
    Anim->Montage_SetBlendingOutDelegate(BlendOut, Montage);
    return true;
}

void UBTTask_RepositionBase::OnMovementBlendOut(UAnimMontage* Montage, bool bInterrupted)
{
    if (Montage != MovementMontage) return;
    bMontageEnded = true;
    bMontageInterrupted = bInterrupted;
}

void UBTTask_RepositionBase::StopMovementMontage(float BlendOutSeconds)
{
    if (UAnimInstance* Anim = MovementAnim.Get(); Anim && MovementMontage)
    {
        if (auto* BlendOut = Anim->Montage_GetBlendingOutDelegate(MovementMontage)) BlendOut->Unbind();
        // Abort must not leave root motion running after the reservation is released.
        if (Anim->Montage_IsActive(MovementMontage))
        {
            if (BlendOutSeconds > 0.f)
            {
                if (FAnimMontageInstance* Instance = Anim->GetActiveInstanceForMontage(MovementMontage))
                {
                    Instance->PushDisableRootMotion();
                }
            }
            Anim->Montage_Stop(BlendOutSeconds, MovementMontage);
        }
    }
    if (AEm160* Monster = ActiveMonster.Get(); Monster && bSavedRotation)
    {
        Monster->GetCharacterMovement()->StopMovementImmediately();
        Monster->bUseControllerRotationYaw = bOldYaw;
        Monster->GetCharacterMovement()->bOrientRotationToMovement = bOldOrient;
        Monster->GetCharacterMovement()->bUseControllerDesiredRotation = bOldDesired;
        if (ActiveController.IsValid()) ActiveController->SetControlRotation(Monster->GetActorRotation());
    }
    bSavedRotation = false;
    MovementAnim.Reset();
    MovementMontage = nullptr;
}
