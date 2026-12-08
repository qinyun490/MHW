#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/AttackResolutionTypes.h"
#include "Hunter/HunterCombatTypes.h"
#include "HunterWeaponComponent.generated.h"

struct FHunterActionRow;
struct FHitResult;


UCLASS(Abstract)
class MHW_API UHunterWeaponComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    
    UHunterWeaponComponent();
    // 返回 true 表示这个武器识别并处理了该事件。
    virtual bool HandleActionEvent(FName EventName);
    
    // 根据本次招式与武器状态准备追加段，不执行伤害或发放收益。
    virtual void BuildAdditionalHitDamage(const FHunterActionRow& Action, const FHitResult& Hit, TArray<FAttackDamageEntry>& OutDamage) const;
    virtual void HandleBaseHitCommitted(const FHunterActionRow& Action, const FHitResult& Hit);
    
    virtual void BeginAction(const FHunterActionRow& Action);
    // 人物和所需部件动画均启动成功后调用，包含蓄力准备动作。
    virtual void OnActionStarted(const FHunterActionRow& Action);
    virtual void EndAction();
    // 武器可以在释放动作期间锁定身体瞄准点；默认不覆盖实时瞄准。
    virtual bool GetActionAimTarget(FVector& OutTargetPoint) const;
    bool HasPaidActionEffect() const { return bEffectPaymentSucceeded; }
    // 检查这招要求的武器状态。
    bool CanExecuteAction(const FHunterActionRow& Action) const;
    
    // 切换释放动作之前调用，只准备武器数据，不播放动作。
    virtual void PrepareChargeResult(const FHunterActionRow& ChargeAction, double ChargeDuration);
    
    // 有效蓄力期间，根据累计时长更新武器。
    virtual void UpdateChargeProgress(const FHunterActionRow& ChargeAction, double ChargeDuration);
    // 有效蓄力结束，但不代表整次连携结束。
    virtual void OnChargeEnded();
    
    // 这次持续接触能否产生一跳？成功时填出伤害和反馈类型。
    virtual bool TryBuildContactDamage(const FHunterActionRow& Action, const FHitResult& Hit, uint32 WindowSerial, double FirstBodyHitTime, FAttackDamageEntry& OutEntry);
    // 目标已经接受这一跳，现在才登记成功次数。
    virtual void OnContactDamageCommitted(AActor* Target, uint32 WindowSerial);
    
    virtual bool CanUseNormalGuard() const { return false; }
    
    virtual FGuardMultipliers GetGuardMultipliers(bool bPerfect) const { return FGuardMultipliers(); }
    virtual EGuardRecoilLevel GetGuardRecoilLevel(float Impact) const { return EGuardRecoilLevel::None; }
    virtual float GetGuardStaminaCost(EGuardRecoilLevel Level) const { return 0.f; }
    // 武器是否支持招式中的盾防御点。具体生效时段由招式动画给出。
    virtual bool SupportsGuardPoint() const { return false; }
    virtual bool SupportsPerfectEvade() const { return false; }
    virtual EHunterWeaponPose GetWeaponPose() const { return EHunterWeaponPose::Normal; }
    virtual void EnterHeldGuardPose() {}
    virtual bool SupportsActionPlayback(EHunterActionPlayback Playback) const
    {
        return Playback == EHunterActionPlayback::Montage;
    }
    
protected:
    virtual bool CanSpendResource(int32 Amount) const;
    virtual bool TrySpendResource(int32 Amount);

    // 具体武器负责解释状态名称。
    virtual bool HasWeaponState(FName StateName) const;

private:
    int32 ActiveEffectCost = 0;
    bool bEffectPaymentAttempted = false;
    bool bEffectPaymentSucceeded = false;
    bool bHasActiveAction = false;
};
