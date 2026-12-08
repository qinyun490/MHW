#include "Combat/Components/MonsterStateComponent.h"
#include "Templates/UnrealTemplate.h"
#include "Engine/World.h"
#include "Em160.h"

UMonsterStateComponent::UMonsterStateComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = 0.2f;
}
void UMonsterStateComponent::BeginPlay()
{
    Super::BeginPlay();
    StateEnteredAt = GetWorld()->GetTimeSeconds();
}
void UMonsterStateComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorld()->GetTimerManager().ClearTimer(CombatModeTimer);
    Super::EndPlay(Reason);
}
bool UMonsterStateComponent::ChangeState(EMonsterState NewState,
    EMonsterControlType NewControlType, EMonsterSpecialAction NewSpecialAction)
{
    if (bChangingState || CurrentState == NewState || CurrentState == EMonsterState::Dead) return false;
    if ((NewState == EMonsterState::Controlled) != (NewControlType != EMonsterControlType::None)) return false;
    if ((NewState == EMonsterState::Special) != (NewSpecialAction != EMonsterSpecialAction::None)) return false;

    TGuardValue<bool> Guard(bChangingState, true);
    const EMonsterState Previous = CurrentState;
    if (CurrentState == EMonsterState::Special && CurrentSpecialAction == EMonsterSpecialAction::EnrageRoar)
        EnrageRetryAt = GetWorld()->GetTimeSeconds() + FMath::Max(EnrageRetryDelay, 0.1f);
    if (CurrentState == EMonsterState::Special && CurrentSpecialAction == EMonsterSpecialAction::EnterEnergy)
        LiberationRetryAt = GetWorld()->GetTimeSeconds() + FMath::Max(EnrageRetryDelay, 0.1f);
    CurrentState = NewState;
    CurrentControlType = NewControlType;
    CurrentSpecialAction = NewSpecialAction;
    OutOfRangeSince = -1.;
    StateEnteredAt = GetWorld()->GetTimeSeconds();
    bControlReleaseRequested = false;
    if (NewState == EMonsterState::Idle)
    {
        EnrageCharge = 0.f;
        LiberationCharge = 0.f;
        StaggerDamage = 0.f;
    }
    if (NewState == EMonsterState::Dead) GetWorld()->GetTimerManager().ClearTimer(CombatModeTimer);
    UE_LOG(LogTemp, Log, TEXT("MonsterState %s: %d -> %d"), *GetNameSafe(GetOwner()),
        static_cast<int32>(Previous), static_cast<int32>(CurrentState));
    OnStateChanged.Broadcast(Previous, CurrentState);
    return true;
}
double UMonsterStateComponent::GetStateElapsedSeconds() const
{
    return GetWorld()->GetTimeSeconds() - StateEnteredAt;
}
bool UMonsterStateComponent::HandleTargetAcquired()
{
    if (CurrentState == EMonsterState::Combat) return true;
    return CurrentState == EMonsterState::Searching && ChangeState(EMonsterState::Combat);
}
bool UMonsterStateComponent::HandleAlertRequested()
{
    return HandleSpecialRequested(EMonsterSpecialAction::AlertRoar);
}
bool UMonsterStateComponent::HandleSpecialRequested(EMonsterSpecialAction Action)
{
    if (Action == EMonsterSpecialAction::AlertRoar)
    {
        if (CurrentState != EMonsterState::Idle) return false;
    }
    else if (Action == EMonsterSpecialAction::EnrageRoar)
    {
        if (CurrentState != EMonsterState::Combat
            || IsEnraged() || !FMath::IsFinite(EnrageThreshold) || EnrageThreshold <= 0.f
            || EnrageCharge < EnrageThreshold || GetWorld()->GetTimeSeconds() < EnrageRetryAt) return false;
    }
    else if (Action == EMonsterSpecialAction::EnterEnergy)
    {
        if (CurrentState != EMonsterState::Combat || IsLiberated()
            || !FMath::IsFinite(LiberationThreshold) || LiberationCharge < LiberationThreshold || LiberationThreshold <= 0.f
            || GetWorld()->GetTimeSeconds() < LiberationRetryAt) return false;
    }
    else return false;
    // 普通攻击结束后再切入吼叫，避免达到阈值直接打断技能。
    if (const AEm160* Monster = Cast<AEm160>(GetOwner()))
        if (Monster->IsActionInProgress()) return false;
    return ChangeState(EMonsterState::Special, EMonsterControlType::None, Action);
}
bool UMonsterStateComponent::HandleSpecialFinished(EMonsterSpecialAction Action, bool bSucceeded, bool bHasTarget)
{
    if (bChangingState || CurrentState != EMonsterState::Special || CurrentSpecialAction != Action) return false;

    // Commit mode changes before publishing the next state.
    if (bSucceeded)
    {
        if (Action == EMonsterSpecialAction::EnrageRoar)
        {
            EnrageCharge = 0.f;
            ApplyCombatMode(EMonsterCombatMode::Enraged, EnragedDuration);
        }
        else if (Action == EMonsterSpecialAction::EnterEnergy)
        {
            LeftBladeDamage = RightBladeDamage = 0.f;
            BladeForm = EArkveldBladeForm::Both;
            LiberationCharge = 0.f;
        }
    }
    const EMonsterState Next = Action == EMonsterSpecialAction::AlertRoar
        ? (bSucceeded && bHasTarget ? EMonsterState::Combat : EMonsterState::Idle)
        : (bHasTarget ? EMonsterState::Combat : EMonsterState::Searching);
    return ChangeState(Next);
}
bool UMonsterStateComponent::HandleTargetLost()
{
    return CurrentState == EMonsterState::Combat && ChangeState(EMonsterState::Searching);
}
bool UMonsterStateComponent::HandleSearchExpired()
{
    return CurrentState == EMonsterState::Searching && ChangeState(EMonsterState::Idle);
}
void UMonsterStateComponent::UpdateCombatTargetStatus(bool bHasTarget, bool bWithinRange, float LoseTargetDelay)
{
    if (CurrentState != EMonsterState::Combat) return;
    if (!bHasTarget) { HandleTargetLost(); return; }
    if (bWithinRange) { OutOfRangeSince = -1.; return; }
    const double Now = GetWorld()->GetTimeSeconds();
    if (OutOfRangeSince < 0.) OutOfRangeSince = Now;
    if (Now - OutOfRangeSince >= LoseTargetDelay) HandleTargetLost();
}
void UMonsterStateComponent::AccumulateStagger(float Damage, float HitAngle)
{
    if (bChangingState || CurrentState == EMonsterState::Dead || CurrentState == EMonsterState::Controlled
        || !FMath::IsFinite(Damage) || Damage <= 0.f || !FMath::IsFinite(StaggerThreshold) || StaggerThreshold <= 0.f) return;
    StaggerDamage += Damage;
    if (StaggerDamage >= StaggerThreshold) HandleControlRequested(EMonsterControlType::Flinch, HitAngle);
}

bool UMonsterStateComponent::HandleControlRequested(EMonsterControlType Reason, float HitAngle)
{
    const bool bEnhanced = GetBladeForm() == EArkveldBladeForm::Both;
    EArkveldHitReaction Reaction = bEnhanced ? EArkveldHitReaction::EnhancedFlinch : EArkveldHitReaction::Flinch;
    if (Reason == EMonsterControlType::Topple)
        Reaction = bEnhanced ? EArkveldHitReaction::EnhancedTopple : EArkveldHitReaction::Topple;
    return RequestHitReaction(Reason, HitAngle, Reaction);
}

bool UMonsterStateComponent::RequestHitReaction(EMonsterControlType Reason, float HitAngle, EArkveldHitReaction Reaction)
{
    if (bChangingState || CurrentState == EMonsterState::Dead
        || (Reason != EMonsterControlType::Flinch && Reason != EMonsterControlType::Topple)) return false;
    if (CurrentState == EMonsterState::Controlled)
    {
        // 同一击可能既压制锁刃又破坏部位。倒地可以覆盖硬直，反过来不能覆盖。
        const bool bFirstBlade = Reaction == EArkveldHitReaction::LeftBladeSuppressed || Reaction == EArkveldHitReaction::RightBladeSuppressed;
        if (CurrentControlType != EMonsterControlType::Flinch || (Reason != EMonsterControlType::Topple && !bFirstBlade)) return false;
        ControlHitAngle = FRotator::NormalizeAxis(HitAngle);
        HitReaction = Reaction;
        CurrentControlType = Reason;
        StateEnteredAt = GetWorld()->GetTimeSeconds();
        bControlReleaseRequested = false;
        OnCombatSettingsChanged.Broadcast();
        return true;
    }
    // An interrupted combat special should recover as combat/search, not repeat its entrance.
    StateBeforeControl = CurrentState == EMonsterState::Special
        && CurrentSpecialAction != EMonsterSpecialAction::AlertRoar ? EMonsterState::Combat : CurrentState;
    StaggerDamage = 0.f;
    ControlHitAngle = FRotator::NormalizeAxis(HitAngle);
    HitReaction = Reaction;
    return ChangeState(EMonsterState::Controlled, Reason);
}
bool UMonsterStateComponent::RequestControlRelease()
{
    if (CurrentState != EMonsterState::Controlled) return false;
    bControlReleaseRequested = true;
    return true;
}
bool UMonsterStateComponent::HandleControlFinished(bool bHasTarget)
{
    if (CurrentState != EMonsterState::Controlled) return false;
    const bool bWasEngaged = StateBeforeControl == EMonsterState::Combat || StateBeforeControl == EMonsterState::Searching;
    return ChangeState(bWasEngaged
        ? (bHasTarget ? EMonsterState::Combat : EMonsterState::Searching) : EMonsterState::Idle);
}
bool UMonsterStateComponent::HandleDeathRequested()
{
    return ChangeState(EMonsterState::Dead);
}
bool UMonsterStateComponent::TryStartDeathPresentation()
{
    if (CurrentState != EMonsterState::Dead || bDeathPresentationStarted) return false;
    bDeathPresentationStarted = true;
    return true;
}
void UMonsterStateComponent::ApplyCombatMode(EMonsterCombatMode NewMode, float Duration)
{
    CombatMode = NewMode;
    GetWorld()->GetTimerManager().ClearTimer(CombatModeTimer);
    if (NewMode != EMonsterCombatMode::Normal && Duration > 0.f)
        GetWorld()->GetTimerManager().SetTimer(CombatModeTimer, this, &UMonsterStateComponent::ExpireCombatMode, Duration, false);
}
bool UMonsterStateComponent::SetCombatMode(EMonsterCombatMode NewMode, float Duration)
{
    // Compatibility entry: cannot bypass the charge gate or the entrance roar.
    if (bChangingState || CurrentState == EMonsterState::Dead) return false;
    if (NewMode == EMonsterCombatMode::Enraged)
        return HandleSpecialRequested(EMonsterSpecialAction::EnrageRoar);
    if (IsEnraged() || NewMode != GetHealthCombatMode()) return false;
    ApplyCombatMode(NewMode, 0.f);
    OnCombatSettingsChanged.Broadcast();
    return true;
}
bool UMonsterStateComponent::SetEnergyMode(EMonsterEnergyMode NewMode)
{
    if (CurrentState == EMonsterState::Dead || bChangingState) return false;
    if (NewMode == EMonsterEnergyMode::DragonEnhanced)
        return HandleSpecialRequested(EMonsterSpecialAction::EnterEnergy);
    EndLiberation();
    return true;
}
void UMonsterStateComponent::EndLiberation()
{
    if (CurrentState == EMonsterState::Dead || bChangingState || !IsLiberated()) return;
    SetBladeForm(EArkveldBladeForm::Closed);
}
void UMonsterStateComponent::SetBladeForm(EArkveldBladeForm NewForm)
{
    if (CurrentState == EMonsterState::Dead || bChangingState || BladeForm == NewForm) return;
    // 只有切换前后一直展开的那一侧继承已经受到的压制伤害。
    if (NewForm == EArkveldBladeForm::Right || NewForm == EArkveldBladeForm::Closed ||
        BladeForm == EArkveldBladeForm::Right || BladeForm == EArkveldBladeForm::Closed) LeftBladeDamage = 0.f;
    if (NewForm == EArkveldBladeForm::Left || NewForm == EArkveldBladeForm::Closed ||
        BladeForm == EArkveldBladeForm::Left || BladeForm == EArkveldBladeForm::Closed) RightBladeDamage = 0.f;
    BladeForm = NewForm;
    if (!IsLiberated()) LiberationCharge = 0.f; // 部位破坏结束形态后，重新开始下一轮积累。
    OnCombatSettingsChanged.Broadcast();
}
float UMonsterStateComponent::GetWaitActionChance(float NormalChance, float ExhaustedChance) const
{
    if (IsEnraged()) return 0.f;
    return FMath::Clamp(CombatMode == EMonsterCombatMode::Exhausted
        ? FMath::Max(NormalChance, ExhaustedChance) : NormalChance, 0.f, 1.f);
}
void UMonsterStateComponent::ExpireCombatMode()
{
    if (CurrentState == EMonsterState::Dead) return;
    ApplyCombatMode(GetHealthCombatMode(), 0.f);
    OnCombatSettingsChanged.Broadcast();
}
EMonsterCombatMode UMonsterStateComponent::GetHealthCombatMode() const
{
    return HealthRatio < ExhaustedHealthRatio ? EMonsterCombatMode::Exhausted : EMonsterCombatMode::Normal;
}
void UMonsterStateComponent::ApplyBladeHit(FName RootBone, float Damage, float HitAngle)
{
    if (!FMath::IsFinite(Damage) || Damage <= 0.f || CurrentState == EMonsterState::Dead || bChangingState) return;
    if (!IsLiberated()) return;
    const bool bLeft = RootBone == TEXT("L_Blade");
    if (!bLeft && RootBone != TEXT("R_Blade")) return;
    const EArkveldBladeForm Side = bLeft ? EArkveldBladeForm::Left : EArkveldBladeForm::Right;
    if (BladeForm != EArkveldBladeForm::Both && BladeForm != Side) return;
    float& Accumulated = bLeft ? LeftBladeDamage : RightBladeDamage;
    Accumulated += Damage;
    if (Accumulated < BladeSuppressionThreshold) return;
    Accumulated = 0.f;
    if (BladeForm == EArkveldBladeForm::Both)
    {
        SetBladeForm(bLeft ? EArkveldBladeForm::Right : EArkveldBladeForm::Left);
        RequestHitReaction(EMonsterControlType::Flinch, HitAngle, bLeft ? EArkveldHitReaction::LeftBladeSuppressed : EArkveldHitReaction::RightBladeSuppressed);
    }
    else
    {
        EndLiberation();
        RequestHitReaction(EMonsterControlType::Topple, HitAngle, EArkveldHitReaction::LiberationEnded);
    }
}

void UMonsterStateComponent::UpdateHealthRatio(float Ratio)
{
    if (CurrentState == EMonsterState::Dead || bChangingState || !FMath::IsFinite(Ratio)) return;
    HealthRatio = FMath::Clamp(Ratio, 0.f, 1.f);
    if (!IsEnraged() && CombatMode != GetHealthCombatMode())
    {
        ApplyCombatMode(GetHealthCombatMode(), 0.f);
        OnCombatSettingsChanged.Broadcast();
    }
}
void UMonsterStateComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (CurrentState == EMonsterState::Combat && !IsLiberated()
        && FMath::IsFinite(DeltaTime) && DeltaTime > 0.f
        && FMath::IsFinite(LiberationChargePerSecond) && LiberationChargePerSecond > 0.f
        && FMath::IsFinite(LiberationThreshold) && LiberationThreshold > 0.f)
    {
        LiberationCharge = FMath::Min(LiberationThreshold, LiberationCharge + DeltaTime * LiberationChargePerSecond);
    }
    TryStartPendingRoar();
}
void UMonsterStateComponent::AdvanceEnrageCharge(float DeltaSeconds)
{
    if (bChangingState || CurrentState != EMonsterState::Combat || IsEnraged()
        || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds < 0.f
        || !FMath::IsFinite(TimeChargePerSecond) || TimeChargePerSecond < 0.f
        || !FMath::IsFinite(EnrageThreshold) || EnrageThreshold <= 0.f) return;
    EnrageCharge = static_cast<float>(FMath::Min(static_cast<double>(EnrageThreshold),
        static_cast<double>(EnrageCharge) + static_cast<double>(DeltaSeconds) * TimeChargePerSecond));
    TryStartPendingRoar();
}
void UMonsterStateComponent::TryStartPendingRoar()
{
    if (bChangingState || CurrentState != EMonsterState::Combat) return;
    // 同时满足时先解放，下次回到战斗后再处理入怒，两个请求不会互相覆盖。
    if (HandleSpecialRequested(EMonsterSpecialAction::EnterEnergy)) return;
    HandleSpecialRequested(EMonsterSpecialAction::EnrageRoar);
}
