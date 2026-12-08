#pragma once

#include "CoreMinimal.h"
#include "Hunter/Weapons/HunterWeaponComponent.h"
#include "TimerManager.h"
#include "Hunter/HunterCombatTypes.h"
#include "ChargeBladeWeaponComponent.generated.h"

class UMaterialInterface;

UCLASS(meta = (BlueprintSpawnableComponent))
class MHW_API UChargeBladeWeaponComponent
	: public UHunterWeaponComponent
{
	GENERATED_BODY()

public:
	UChargeBladeWeaponComponent();
	virtual bool HandleActionEvent(FName EventName) override;
	
	virtual void BuildAdditionalHitDamage(const FHunterActionRow& Action, const FHitResult& Hit, TArray<FAttackDamageEntry>& OutDamage) const override;
	virtual void HandleBaseHitCommitted(const FHunterActionRow& Action, const FHitResult& Hit) override;

	float GetMaxPhialCount() const { return MaxPhialUnits * 0.5f; }
    float GetSwordEnergyRatio() const { return MaxSwordEnergy > 0.f ? FMath::Clamp(SwordEnergy / MaxSwordEnergy, 0.f, 1.f) : 0.f; }
    float GetSwordEnergy() const { return SwordEnergy; }
	float GetPhialCount() const { return PhialUnits * 0.5f; }

	bool IsSwordBoosted() const { return bSwordBoosted; }
	bool IsShieldBoosted() const { return bShieldBoosted; }
	bool IsAxeBoosted() const { return bAxeBoosted; }
	bool CanSawOnContact(const FHunterActionRow& Action) const;
	bool HasFinishedSawContact(AActor* Target, int32 MaxHits) const;
	void PlaySawContactFeedback(const FHitResult& Hit);

	EChargeBladeForm GetWeaponForm() const { return WeaponForm;}

	virtual bool TryBuildContactDamage(const FHunterActionRow& Action, const FHitResult& Hit, uint32 WindowSerial, double FirstBodyHitTime, FAttackDamageEntry& OutEntry) override;
	virtual void OnContactDamageCommitted(AActor* Target, uint32 WindowSerial) override;
	
	virtual bool CanUseNormalGuard() const override { return WeaponForm == EChargeBladeForm::SwordAndShield; }
	virtual FGuardMultipliers GetGuardMultipliers(bool bPerfect) const override;
	virtual EGuardRecoilLevel GetGuardRecoilLevel(float Impact) const override;
	virtual bool SupportsGuardPoint() const override { return true; }
    virtual bool SupportsActionPlayback(EHunterActionPlayback Playback) const override;
    virtual EHunterWeaponPose GetWeaponPose() const override;
	virtual void EnterHeldGuardPose() override;
    virtual void BeginAction(const FHunterActionRow& Action) override;
    virtual void EndAction() override;
	virtual float GetGuardStaminaCost(EGuardRecoilLevel Level) const override;
	
private:
	UPROPERTY(EditDefaultsOnly, Category = "盾斧|电锯", meta = (DisplayName = "锯击接触火屑"))
	TObjectPtr<UMaterialInterface> SawSparkMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "盾斧|电锯", meta = (DisplayName = "锯齿咬合声"))

    double GuardReadyTime = -1.0;
	void AddSwordEnergy(float Amount);
	// 尚未装入瓶中的剑能量。
	UPROPERTY(Transient)
	float SwordEnergy = 0.f;

	// 半瓶为一个单位：2 表示一瓶，10 表示五瓶。
	UPROPERTY(Transient)
	int32 PhialUnits = 0;

	// Demo 测试值；配置满足 0 < 黄色阈值 < 红色阈值 <= 最大能量。
	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|Energy", meta = (ClampMin = "0.01"))
	float MaxSwordEnergy = 100.f;

	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|Energy", meta = (ClampMin = "0.01"))
	float YellowEnergyThreshold = 30.f;

	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|Energy", meta = (ClampMin = "0.01"))
	float RedEnergyThreshold = 60.f;

	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|Phials", meta = (ClampMin = "1"))
	int32 MaxPhialUnits = 10;

	// 查询不修改资源，装瓶只在动画生效事件中执行。
	int32 GetLoadablePhialUnits() const;
	void LoadPhials();

	UPROPERTY(Transient)
	bool bShieldBoosted = false;

	// 普通整瓶提供的红盾时间，暂用参考参数，后续可调整。
	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|ShieldBoost", meta = (ClampMin = "0.01", Units = "s"))
	float ShieldBoostSecondsPerPhial = 25.f;

	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|ShieldBoost", meta = (ClampMin = "0.01", Units = "s"))
	float MaxShieldBoostDuration = 200.f;

	FTimerHandle ShieldBoostTimer;
	void ActivateShieldBoost();
	void ClearShieldBoost();

	// 当前猎人的剑强化状态，不是武器配置。
	UPROPERTY(Transient)
	bool bSwordBoosted = false;
	bool bShieldBoostedAtActionStart = false;

	// 当前是否拥有斧强化。
	UPROPERTY(Transient)
	bool bAxeBoosted = false;
	
	// 当前武器形态；暂定出生时处于剑盾形态。
	UPROPERTY(Transient)
	EChargeBladeForm WeaponForm = EChargeBladeForm::SwordAndShield;
	
	// Demo 暂用时长，之后再根据设计调整。
	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|SwordBoost", meta = (ClampMin = "0.01", Units = "s"))
	float SwordBoostDuration = 30.f;
	
	// 暂用参考时长，后续统一配置。
	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|AxeBoost", meta = (ClampMin = "0.01", Units = "s"))
	float AxeBoostDuration = 120.f;
	// 用来重新设置或清除红剑结束计时器。
	FTimerHandle SwordBoostTimer;
	FTimerHandle AxeBoostTimer;

	void ActivateSwordBoost();
	void ClearSwordBoost();
	void ActivateAxeBoost();
	void ClearAxeBoost();
	
	struct FAxeSawTargetState
	{
		int32 HitCount = 0;
		double LastHitTime = 0.0;
	};
	uint32 AxeSawWindowSerial = 0;
	TMap<TWeakObjectPtr<AActor>, FAxeSawTargetState> AxeSawTargets;
	
	EHunterWeaponPose ShieldPose = EHunterWeaponPose::Normal;
	
	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|Guard", meta = (DisplayName = "普通格挡倍率"))
	FGuardMultipliers NormalGuard = FGuardMultipliers(0.20f, 1.00f);

	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|Guard", meta = (DisplayName = "精准格挡倍率"))
	FGuardMultipliers PerfectGuard = FGuardMultipliers(0.10f, 0.60f);

	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|Guard", meta = (DisplayName = "红盾额外倍率"))
	FGuardMultipliers RedShieldGuard = FGuardMultipliers(0.50f, 0.55f);

	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|Guard", meta = (ClampMin = "0", DisplayName = "中退冲击阈值"))
	float MediumRecoilThreshold = 30.f;

	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|Guard", meta = (ClampMin = "0", DisplayName = "大退冲击阈值"))
	float LargeRecoilThreshold = 60.f;
	
	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|Guard", meta = (ClampMin = "0"))
	float SmallRecoilStaminaCost = 5.f;

	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|Guard", meta = (ClampMin = "0"))
	float MediumRecoilStaminaCost = 15.f;

	UPROPERTY(EditDefaultsOnly, Category = "ChargeBlade|Guard", meta = (ClampMin = "0"))
	float LargeRecoilStaminaCost = 25.f;
	
protected:
	virtual bool CanSpendResource(int32 Amount) const override;
	virtual bool TrySpendResource(int32 Amount) override;

	virtual bool HasWeaponState(FName StateName) const override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
