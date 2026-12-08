#pragma once

#include "CoreMinimal.h"
#include "Hunter/Weapons/HunterWeaponComponent.h"
#include "Hunter/HunterActionRow.h"
#include "Hunter/Weapons/BowFocusArrow.h"
#include "BowWeaponComponent.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;
class ABowProjectile;
class AHunterCharacter;

UENUM(BlueprintType)
enum class EBowCoating : uint8
{
	None UMETA(DisplayName = "未装瓶"),
	CloseRange UMETA(DisplayName = "接击瓶"),
	Pierce UMETA(DisplayName = "贯穿瓶")
};

// 已到放箭时刻，等待骨骼更新后生成飞行箭。配置资产由反射引用保活。
USTRUCT()
struct FPendingBowShot
{
	FVector FlightShotDirection = FVector::ZeroVector;
	GENERATED_BODY()

	UPROPERTY()
	FBowShotSettings Settings;

	UPROPERTY()
	TWeakObjectPtr<USkeletalMeshComponent> SourceMesh;

	UPROPERTY()
	FVector TargetPoint = FVector::ZeroVector;

	UPROPERTY()
	float Damage = 0.f;

	UPROPERTY()
	int32 ChargeLevel = 1;
	TArray<FBowFocusTarget> FocusLocks;
	TArray<TWeakObjectPtr<ABowFocusArrow>> FocusPins;
	int32 FocusVolleyId = INDEX_NONE;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FBowChargeStateChanged, int32, OldLevel, int32, NewLevel, bool, bCharging);

UCLASS(meta = (BlueprintSpawnableComponent))
class MHW_API UBowWeaponComponent : public UHunterWeaponComponent
{
	GENERATED_BODY()

public:
	
	UBowWeaponComponent();
	virtual bool SupportsPerfectEvade() const override { return true; }
    virtual bool SupportsActionPlayback(EHunterActionPlayback Playback) const override
    {
        return Super::SupportsActionPlayback(Playback) || Playback == EHunterActionPlayback::HeldBowCharge;
    }
    virtual EHunterWeaponPose GetWeaponPose() const override
    {
        return bChargeActive ? EHunterWeaponPose::BowCharge : EHunterWeaponPose::Normal;
    }
	virtual void BeginAction(const FHunterActionRow& Action) override;
	virtual void EndAction() override;
	virtual bool GetActionAimTarget(FVector& OutTargetPoint) const override;
	virtual void OnActionStarted(const FHunterActionRow& Action) override;
	virtual bool HandleActionEvent(FName EventName) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void PrepareChargeResult(const FHunterActionRow& ChargeAction, double ChargeDuration) override;
	virtual void UpdateChargeProgress(const FHunterActionRow& ChargeAction, double ChargeDuration) override;
	virtual void OnChargeEnded() override;

	UPROPERTY(BlueprintAssignable, Category = "Bow|Charge")
	FBowChargeStateChanged OnChargeStateChanged;

	UFUNCTION(BlueprintPure, Category = "Bow|Charge")
	bool IsChargeActive() const { return bChargeActive; }
	UFUNCTION(BlueprintPure, Category = "Bow|Charge")
	int32 GetChargeLevel() const { return ChargeLevel; }
    bool IsFullChargeAt(const FHunterActionRow& Row, double Duration) const { return CalculateChargeLevel(Row, Duration) >= MaxChargeLevel; }

	UFUNCTION(BlueprintPure, Category="弓箭")
	float GetTrickArrowGauge() const { return TrickArrowGauge; }
	UFUNCTION(BlueprintPure, Category="弓箭")
	EBowCoating GetSelectedCoating() const { return SelectedCoating; }
	UFUNCTION(BlueprintPure, Category="弓箭")
	EBowCoating GetLoadedCoating() const { return LoadedCoating; }
	UFUNCTION(BlueprintPure, Category="弓箭")
	int32 GetCoatingShotsRemaining() const { return CoatingShotsRemaining; }
	UFUNCTION(BlueprintPure, Category="弓箭")
	bool IsTracerReady() const { return bTracerReady; }
	void CycleCoating();
	bool HandleChargingInteract();
	static constexpr float FocusScanRadiusFraction = .26f;
	bool IsScanningFocus() const { return FocusVolleyId != INDEX_NONE && !bFocusReleased; }
	UFUNCTION(BlueprintPure, Category="弓箭", meta=(DisplayName="获取集中锁定位置"))
	void GetFocusLockLocations(TArray<FVector>& OutLocations) const;
	bool GetFlightAim(FRotator& OutFacing, FRotator& OutAim) const;
	bool AcceptsFocusImpact(int32 VolleyId) const;
	void RegisterFocusPin(ABowFocusArrow* Arrow, int32 VolleyId);

protected:
	virtual void BeginPlay() override;
	virtual bool HasWeaponState(FName StateName) const override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UpdateFocusAction(float DeltaTime);
	void RefreshFocusLocks(const AHunterCharacter& Hunter, const FBowShotSettings& Settings);
	void ResetFocusAction();
	bool LaunchFocusShot(const FPendingBowShot& Shot, const FVector& Origin, const FTransform& Visual);
	TArray<FBowFocusTarget> FocusLocks;
	TArray<TWeakObjectPtr<ABowFocusArrow>> FocusPins;
	int32 FocusVolleyId = INDEX_NONE;
	bool bFocusReleased = false;
	TArray<TWeakObjectPtr<ABowFocusArrow>> PendingFocusImpacts;
	double FocusImpactDeadline = 0.;
	bool bWaitingForFocusImpact = false;
	bool bFocusFollowUpReady = false;
	float FocusScanDelay = 0.f;
	TArray<TPair<FBowFocusTarget, double>> FocusAcquisition;
	UPROPERTY(EditDefaultsOnly, Category="弓箭", meta=(DisplayName="每次装瓶发数",ClampMin="1"))
	int32 CoatingCapacity = 8;
	UPROPERTY(EditDefaultsOnly, Category="弓箭", meta=(DisplayName="自然恢复一格箭槽的秒数",ClampMin=".1"))
	float GaugeRechargeSeconds = 15.f;
	float TrickArrowGauge = 3.f;
	EBowCoating SelectedCoating = EBowCoating::CloseRange;
	EBowCoating LoadedCoating = EBowCoating::None;
	EBowCoating PendingCoating = EBowCoating::None;
	int32 CoatingShotsRemaining = 0;
	bool bTracerReady = false;
	bool bLoadCommitted = false;
	TWeakObjectPtr<ABowProjectile> ActiveTracer;
	bool TryLoadTracer();
	struct FCommittedBowShot
	{
		FVector TargetPoint = FVector::ZeroVector;
		int32 ChargeLevel = 1;
	};

	bool QueueShot(const FHunterActionRow& Action);
	void LaunchShot(const FPendingBowShot& Shot);
	bool PrepareHeldArrow(const FBowShotSettings& Settings);
	void ClearHeldArrow();
	void UpdateBowWaistAim();
	void UpdateDrawAlignment(float DeltaSeconds);
	void RestoreBowWaistAim();
	void CommitShot(const FVector& InTargetPoint, int32 InChargeLevel);
	void ClearCommittedShot();
	
	TWeakObjectPtr<USkeletalMeshComponent> WaistAdjustedBow;
	FTransform BowBaseRelativeTransform = FTransform::Identity;
	float DrawAlignmentAlpha = 0.f;
	// 射前只是无碰撞的表现组件；飞行Actor只在放箭时创建。
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> HeldArrowVisual;

	UPROPERTY(Transient)
	TArray<FPendingBowShot> PendingShots;
	TOptional<float> FlightAimYaw;

	// 暂定 0 表示没有积累的蓄力等级。
	UPROPERTY(Transient)
	int32 ChargeLevel = 0;
	FCommittedBowShot CommittedShot;
	bool bHasCommittedShot = false;
	bool bShotQueued = false;
	
	// 已计算、尚未交给释放动作的等级；0 表示没有待接收的结果。
	int32 PendingChargeLevel = 0;
    bool bPendingReleasedAim = false;
    bool bShotUsesReleasedAim = false;
	
	// 当前弓允许达到的最高等级；3 是初始配置值。
	UPROPERTY(EditDefaultsOnly, Category = "Bow|Charge", meta = (ClampMin = "1"))
	int32 MaxChargeLevel = 3;
	int32 ResolveShotChargeLevel(const FBowShotSettings& Settings, int32 PreviousShotLevel, int32 ReleasedChargeLevel) const;
	// 可供下一招继承的连携等级；0 表示没有。
	// 有效射击提交后更新，允许保级的动作可以继续传递。
	int32 ChainChargeLevel = 0;
	bool bAdvanceNextDraw = false;
    void StopDrawIntro();
    TWeakObjectPtr<UAnimMontage> DrawIntro;
	int32 CalculateChargeLevel(const FHunterActionRow& ChargeAction, double ChargeDuration) const;
	void SetChargeState(int32 NewLevel, bool bNewCharging);
	// 武器侧的蓄力表现状态；实际计时仍由角色负责。
	UPROPERTY(Transient)
	bool bChargeActive = false;
	// 本次有效蓄力从几级开始；在这次蓄力期间保持不变。
	int32 ChargeStartLevel = 1;
    double ChargeTimeOffset = 0.;
    double PendingChargeRemainder = 0.;
};
