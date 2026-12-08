#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/MonsterStateTypes.h"
#include "TimerManager.h"
#include "MonsterStateComponent.generated.h"

class UAnimMontage;

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnMonsterStateChanged, EMonsterState, EMonsterState);
DECLARE_MULTICAST_DELEGATE(FOnMonsterCombatSettingsChanged);

UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class MHW_API UMonsterStateComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UMonsterStateComponent();
    EMonsterState GetState() const { return CurrentState; }
    EMonsterControlType GetControlType() const { return CurrentControlType; }
    EMonsterSpecialAction GetSpecialAction() const { return CurrentSpecialAction; }
    EMonsterCombatMode GetCombatMode() const { return CombatMode; }
    EMonsterEnergyMode GetEnergyMode() const { return IsLiberated() ? EMonsterEnergyMode::DragonEnhanced : EMonsterEnergyMode::Normal; }
    bool IsLiberated() const { return BladeForm != EArkveldBladeForm::Closed; }
    UFUNCTION(BlueprintPure, Category = "Monster|Liberation")
    EArkveldBladeForm GetBladeForm() const { return BladeForm; }
    UFUNCTION(BlueprintCallable, Category = "Monster|Liberation")
    void SetBladeForm(EArkveldBladeForm NewForm);
    bool IsEnraged() const { return CombatMode == EMonsterCombatMode::Enraged; }
    UAnimMontage* SelectModeMontage(UAnimMontage* Normal, UAnimMontage* Liberated) const { return BladeForm == EArkveldBladeForm::Both && Liberated ? Liberated : Normal; }
    float GetWaitActionChance(float NormalChance, float ExhaustedChance) const;
    bool IsControlReleaseRequested() const { return bControlReleaseRequested; }
    double GetStateElapsedSeconds() const;

    FOnMonsterStateChanged OnStateChanged;
    FOnMonsterCombatSettingsChanged OnCombatSettingsChanged;

    bool HandleTargetAcquired();
    bool HandleAlertRequested();
    bool HandleTargetLost();
    bool HandleSearchExpired();
    void UpdateCombatTargetStatus(bool bHasTarget, bool bWithinRange, float LoseTargetDelay);

    UFUNCTION(BlueprintCallable, Category = "Monster|State")
    bool HandleSpecialRequested(EMonsterSpecialAction Action);
    bool HandleSpecialFinished(EMonsterSpecialAction Action, bool bSucceeded, bool bHasTarget);
    UFUNCTION(BlueprintCallable, Category = "Monster|State")
    bool HandleControlRequested(EMonsterControlType Reason, float HitAngle = 0.f);
    float GetControlHitAngle() const { return ControlHitAngle; }
    EArkveldHitReaction GetHitReaction() const { return HitReaction; }
    void AccumulateStagger(float Damage, float HitAngle);
    UFUNCTION(BlueprintCallable, Category = "Monster|State")
    bool RequestControlRelease();
    bool HandleControlFinished(bool bHasTarget);
    UFUNCTION(BlueprintCallable, Category = "Monster|State")
    bool HandleDeathRequested();

    // Legacy node entry. Duration is retained for asset compatibility; EnragedDuration controls expiry.
    UFUNCTION(BlueprintCallable, Category = "Monster|Combat")
    bool SetCombatMode(EMonsterCombatMode NewMode, float Duration = 0.f);
    // 解放入口仍需满足积累值并完成吼叫；Normal 用于结束整体解放。
    UFUNCTION(BlueprintCallable, Category = "Monster|Combat")
    bool SetEnergyMode(EMonsterEnergyMode NewMode);
    void ApplyBladeHit(FName RootBone, float Damage, float HitAngle = 0.f);
    UFUNCTION(BlueprintCallable, Category = "Monster|Combat")
    void EndLiberation();
    float GetLiberationCharge() const { return LiberationCharge; }
    UFUNCTION(BlueprintCallable, Category = "Monster|Combat")
    void UpdateHealthRatio(float Ratio);
    float GetEnrageCharge() const { return EnrageCharge; }
    float GetHealthRatio() const { return HealthRatio; }
    // PlayAction 的 Tick 报告实际攻击时间；等待、追击、受控不调用。
    void AdvanceEnrageCharge(float DeltaSeconds);
    void TryStartPendingRoar();
    bool TryStartDeathPresentation();

protected:
    UPROPERTY(EditAnywhere, Category = "Monster|受击", meta = (ClampMin="1", DisplayName="小硬直所需累计伤害"))
    float StaggerThreshold = 80.f;
    void BeginPlay() override;
    void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    
    UPROPERTY(EditAnywhere, Category = "Monster|Combat", meta = (ClampMin = "0.1", Units = "s"))
    float EnragedDuration = 30.f;
    
    UPROPERTY(EditAnywhere, Category = "Monster|Enrage", meta = (ClampMin = "0.01"))
    float EnrageThreshold = 100.f;
    
    UPROPERTY(EditAnywhere, Category = "Monster|Liberation", meta = (ClampMin = "0.01", DisplayName="战斗中每秒积累解放值"))
    float LiberationChargePerSecond = 4.f;
    UPROPERTY(EditAnywhere, Category = "Monster|Liberation", meta = (ClampMin="1", DisplayName="单侧解放压制阈值"))
    float BladeSuppressionThreshold = 120.f;
  
    
    UPROPERTY(EditAnywhere, Category = "Monster|Liberation", meta = (ClampMin = "0.01", DisplayName="锁刃解放所需积累值"))
    float LiberationThreshold = 100.f;
    
    UPROPERTY(EditAnywhere, Category = "Monster|Enrage", meta = (ClampMin = "0"))
    float TimeChargePerSecond = 2.f;
    
    UPROPERTY(EditAnywhere, Category = "Monster|Enrage", meta = (ClampMin = "0.1"))
    float EnrageRetryDelay = 3.f;
    
    UPROPERTY(EditAnywhere, Category = "Monster|Combat", meta = (ClampMin = "0", ClampMax = "1"))
    float ExhaustedHealthRatio = 0.3f;

private:
    UPROPERTY(VisibleInstanceOnly, Category="Monster|受击", meta=(DisplayName="当前累计硬直值"))
    float StaggerDamage = 0.f;
    UPROPERTY(VisibleInstanceOnly, Category="Monster|受击", meta=(DisplayName="触发受击时的来袭角度"))
    float ControlHitAngle = 0.f;
    EArkveldHitReaction HitReaction = EArkveldHitReaction::Flinch;
    bool RequestHitReaction(EMonsterControlType Reason, float HitAngle, EArkveldHitReaction Reaction);
    double OutOfRangeSince = -1.;
    double StateEnteredAt = 0.;
    EMonsterState StateBeforeControl = EMonsterState::Idle;
    bool bControlReleaseRequested = false;
    bool bDeathPresentationStarted = false;

    UPROPERTY(VisibleInstanceOnly, Category = "Monster|State")
    EMonsterState CurrentState = EMonsterState::Idle;
    UPROPERTY(VisibleInstanceOnly, Category = "Monster|State")
    EMonsterControlType CurrentControlType = EMonsterControlType::None;
    UPROPERTY(VisibleInstanceOnly, Category = "Monster|State")
    EMonsterSpecialAction CurrentSpecialAction = EMonsterSpecialAction::None;
    UPROPERTY(VisibleInstanceOnly, Category = "Monster|Combat")
    EMonsterCombatMode CombatMode = EMonsterCombatMode::Normal;
    UPROPERTY(VisibleInstanceOnly, Category = "Monster|Combat")
    float EnrageCharge = 0.f;
    UPROPERTY(VisibleInstanceOnly, Category = "Monster|Liberation")
    EArkveldBladeForm BladeForm = EArkveldBladeForm::Closed;
    float LeftBladeDamage = 0.f;
    float RightBladeDamage = 0.f;
    UPROPERTY(VisibleInstanceOnly, Category = "Monster|Liberation")
    float LiberationCharge = 0.f;
    UPROPERTY(VisibleInstanceOnly, Category = "Monster|Combat")
    float HealthRatio = 1.f;
    double EnrageRetryAt = 0.;
    double LiberationRetryAt = 0.;
    EMonsterCombatMode GetHealthCombatMode() const;

    FTimerHandle CombatModeTimer;
    void ApplyCombatMode(EMonsterCombatMode NewMode, float Duration);
    void ExpireCombatMode();
    bool bChangingState = false;
    bool ChangeState(EMonsterState NewState,
        EMonsterControlType NewControlType = EMonsterControlType::None,
        EMonsterSpecialAction NewSpecialAction = EMonsterSpecialAction::None);
};
