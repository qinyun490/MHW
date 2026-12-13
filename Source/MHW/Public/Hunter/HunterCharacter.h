#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Hunter/HunterCombatTypes.h"
#include "TimerManager.h"
#include "Hunter/HunterActionRow.h"
#include "AbilitySystemInterface.h"
#include "Combat/AttackHitReceiver.h"
#include "Hunter/HunterMovementTypes.h"
#include "UObject/ObjectKey.h"
#include "HunterCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UDataTable;
class UAnimMontage;
class UAnimInstance;
class UAttackTraceComponent;
class USkeletalMeshComponent;
class UHunterWeaponDefinition;
class UAnimSequenceBase;
class UHunterWeaponComponent;
class UChargeBladeWeaponComponent;
class UMotionWarpingComponent;
struct FAnimMontageInstance;
class UAbilitySystemComponent;
struct FGameplayTag;
class UHealthAttributeSet;
class UANS_ShieldGuardWindow;
class UANS_HunterEvadeWindow;
class UHunterAttributeSet;
class AEm160;
struct FChargeBladeFormVisuals;


struct FHitResult;
struct FOnAttributeChangeData;

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnHunterGuardCommitted, const FAttackHitRequest&, const FAttackHitResolution&);

UCLASS()
class MHW_API AHunterCharacter : public ACharacter, public IAbilitySystemInterface, public IAttackHitReceiver
{
	GENERATED_BODY()

public:
	
	AHunterCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
    FSimpleMulticastDelegate OnDefeated;
	virtual void Tick(float DeltaSeconds) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

	// X：左右，Y：前后。
	void Move(const FVector2D& Input);
	// X：水平转动视角，Y：垂直转动视角。
	void Look(const FVector2D& Input);
	
	void SetSprintRequested(bool bRequested);
	
	FVector2D GetMoveInput() const { return MoveInput; }
	// 查询当前角色状态与招式是否允许输入驱动移动。
	bool CanUseMovementInput() const;
	
	FVector GetDesiredMoveDirection() const;
	
	float GetStartMoveAngle() const { return StartMoveAngle; }
	bool IsRunPivotActive() const { return bRunPivotActive; }
	bool IsTurningBeforeMove() const { return bTurningBeforeMove; }
	
	bool TryAttack(const FHunterInputRequest& Request);
	void StopAction();
	// 相对招式配置速率的倍率，卡肉倍率另外叠加。
	UFUNCTION(BlueprintCallable, Category = "Hunter|Action")
	void SetActionSpeedScale(float Scale);
	bool ToggleWeaponCarry();
	// 受控／死亡系统接入时设置；阻止新动作并中断当前动作。
	void SetActionBlocked(bool bBlocked);

	UFUNCTION(BlueprintPure, Category = "Hunter|Weapon")
	EHunterWeaponCarryState GetWeaponCarryState() const { return CurrentWeapon ? WeaponCarryState : EHunterWeaponCarryState::Sheathed; }
    UFUNCTION(BlueprintPure, Category = "Hunter|Weapon")
    EHunterWeaponPose GetWeaponPose() const;
    FHunterLocomotionSet GetLocomotionSet(EHunterWeaponPose Pose, bool bFocus) const;
    UAnimSequence* GetStationaryFocusTransition(bool bEnteringFocus) const;
    UAnimSequence* GetStationaryFocusTurn(bool bTurningRight, float& OutCycleDegrees) const;
    UBlendSpace* GetSheathedTurnBlendSpace() const { return SheathedTurnBlendSpace.Get(); }
	bool IsActionPlaying() const { return bActionPlaying; }
	bool IsAttacking() const { return bActionPlaying && ActiveAction.Playback == EHunterActionPlayback::Montage && ActiveAction.EvadeStyle == EHunterEvadeStyle::None && !IsCarryAction(ActiveActionName); }
	
	UFUNCTION(BlueprintCallable, Category = "Hunter|Input")
	void CombatInputPressed(EHunterCombatInput Input);
	UFUNCTION(BlueprintCallable, Category = "Hunter|Input")
	void CombatInputReleased(EHunterCombatInput Input);
	void CombatInputCanceled(EHunterCombatInput Input);
	
	bool IsCurrentActionInstance(int32 MontageInstanceId) const;
	bool TryWeaponFollowUp(const UHunterWeaponComponent* Source, int32 MontageInstanceId, FName NextAction);
	void SetWeaponAimHold(int32 MontageInstanceId, bool bHold);
	bool CanSampleAttackInstance(int32 MontageInstanceId) const;
	void BeginComboInputWindow(int32 MontageInstanceId, int32 WindowIndex);
	void EndComboInputWindow(int32 MontageInstanceId, int32 WindowIndex, bool bReachedEnd);

	bool IsCombatInputHeld(EHunterCombatInput Input) const;
	bool IsActionInputStillHeld() const { return HeldActionInput.IsSet(); }
	double GetCombatInputHeldTime(EHunterCombatInput Input) const;
	
	FVector GetActionTravelDirection() const { return bActionPlaying && ActiveAction.DirectionalMotion ? ActionTravelDirection : FVector::ZeroVector; }
    float GetActionTravelAngle() const { return ActionTravelAngle; }
    int32 GetActionMontageInstanceId() const { return ActiveMontageInstanceId; }
    FName GetActiveActionName() const {return ActiveActionName;}
    UFUNCTION(BlueprintPure, Category = "战斗|角力")
    FName GetPowerClashPhase() const { return PowerClashPhase; }
    void CancelPowerClash();
    FText GetPowerClashPrompt() const;
	FVector GetFocusRollDirection() const { return bActionPlaying ? FocusRollDirection : FVector::ZeroVector; }
	const FHunterActionRow* GetCurrentActionData() const
	{
		return bActionPlaying ? &ActiveAction : nullptr;
	}
	USkeletalMeshComponent* GetBowMesh() const { return BowMesh.Get(); }
	
	bool BeginCharge(int32 MontageInstanceId);
	
	bool HandleWeaponActionEvent(FName EventName,int32 MontageInstanceId);
	
	void BeginChargeSuccessWindow(int32 MontageInstanceId);
	void EndChargeSuccessWindow(int32 MontageInstanceId, bool bReachedEnd);
	
	bool IsAimRequested() const { return CurrentWeapon != nullptr && !bActionBlocked && WeaponCarryState == EHunterWeaponCarryState::Drawn && IsCombatInputHeld(EHunterCombatInput::Aim); }
	bool CanUseWaistAim() const;
	bool TryGetAimTargetPoint(float MaxDistance, FVector& OutTargetPoint) const;
	bool GetCenterAimRay(FVector& OutOrigin, FVector& OutDirection) const;
	bool GetCurrentAimTargetPoint(FVector& OutTargetPoint) const;
    // 按住时跟踪实时准星；松开时武器可提供尚未出手的目标。
	bool GetAimFacingTarget(FVector& OutTargetPoint) const;
    void ApplyInPlaceActionWarp(const FAnimMontageInstance& Instance, float DeltaSeconds);
	
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UFUNCTION(BlueprintPure, Category = "Hunter|Attributes")
	float GetHealth() const;

    UHunterWeaponComponent* GetEquippedWeaponLogic() const { return CurrentWeaponLogic; }
    UHunterWeaponDefinition* GetWeaponDefinition() const { return CurrentWeapon; }
    bool EquipWeapon(UHunterWeaponDefinition* Weapon);

	UFUNCTION(BlueprintPure, Category = "Hunter|Attributes")
	float GetMaxHealth() const;
	
	virtual FAttackHitResolution EvaluateAttackHit(const FAttackHitRequest& Request) const override;

	virtual bool CommitAttackHit(const FAttackHitRequest& Request, const FAttackHitResolution& Resolution) override;

	FOnAttackDamageSegmentCommitted OnDamageSegmentCommitted;
    FOnHunterGuardCommitted OnGuardCommitted;
    virtual bool IsGuardSurface(const UPrimitiveComponent* Component) const override;

	bool IsDead() const { return bDead; }
	
	void SetShieldGuardWindow(int32 MontageInstanceId, const UANS_ShieldGuardWindow& Window, bool bOpen);
    void SetEvadeWindow(int32 MontageInstanceId, const UANS_HunterEvadeWindow& Window, bool bOpen);
	
protected:
	
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void UnPossessed() override;

private:
    UPROPERTY(EditDefaultsOnly, Category = "战斗|角力", meta = (DisplayName = "猎人角力蒙太奇"))
    TSoftObjectPtr<UAnimMontage> HunterClashAnimation{FSoftObjectPath(TEXT("/Game/BP/Hunter/角力/AM_盾斧角力.AM_盾斧角力"))};
    UPROPERTY(EditDefaultsOnly, Category = "战斗|角力", meta = (DisplayName = "锁刃龙角力蒙太奇"))
    TSoftObjectPtr<UAnimMontage> ArkveldClashAnimation{FSoftObjectPath(TEXT("/Game/BP/em_160/动画/招式/蒙太奇/AM_锁刃龙角力.AM_锁刃龙角力"))};
    UPROPERTY(EditDefaultsOnly, Category = "战斗|角力", meta = (DisplayName = "触发所需格挡点数", ClampMin = "1"))
    int32 ClashGuardThreshold = 3;
    UPROPERTY(EditDefaultsOnly, Category = "战斗|角力", meta = (DisplayName = "猎人站位（相对怪物脚底，厘米）"))
    FVector ClashHunterOffset = FVector(594.f, -25.f, 0.f);
    UPROPERTY(EditDefaultsOnly, Category = "战斗|角力", meta = (DisplayName = "猎人相对怪物朝向", Units = "deg"))
    float ClashHunterYaw = 180.f;
    UPROPERTY(EditDefaultsOnly, Category = "战斗|角力", meta = (DisplayName = "角力取胜后的主攻击派生"))
    FName ClashVictoryCounter = TEXT("属性回填斧强化斩");
    UPROPERTY(EditDefaultsOnly, Category = "战斗|角力", meta = (DisplayName = "角力使用侧后方镜头"))
    bool bUsePowerClashCamera = true;

    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> HunterClashMontage;
    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> ArkveldClashMontage;
    TWeakObjectPtr<AEm160> ClashOpponent;
    TWeakObjectPtr<AEm160> GuardedOpponent;
    FName PowerClashPhase;
    int32 ClashGuardPoints = 0;
    double ClashCounterDeadline = -1.;
    FTransform ClashEntryStart;
    FTransform ClashEntryTarget;
    FTransform ClashMonsterStart;
    FTransform ClashMonsterTarget;
    float ClashReturnPitch = 0.f;
    float ClashCameraWeight = 0.f;
    FVector ClashCameraPivot = FVector::ZeroVector;
    FVector ClashCameraLocation = FVector::ZeroVector;
    bool bClashAddedIgnore = false;
    bool bClashAddedMonsterIgnore = false;
    bool TryStartPowerClash(const FAttackHitRequest& Request, const FAttackHitResolution& Resolution);
    bool FindClashPlacement(const AEm160& Monster, FTransform& Target, FTransform& MonsterTarget) const;
    void CommitClashPush();
    void UpdatePowerClash();
    void UpdatePowerClashCamera(float DeltaTime, FMinimalViewInfo& View);
    void FinishPowerClash(bool bInterrupted);
    void OnHunterClashBlendOut(UAnimMontage* Montage, bool bInterrupted);
    void OnHunterClashEnded(UAnimMontage* Montage, bool bInterrupted);
	
	UPROPERTY(VisibleAnywhere, Category = "Hunter|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

    UPROPERTY(EditDefaultsOnly, Category = "Hunter|Locomotion")
    FHunterLocomotionSet SheathedLocomotion;

    // 可选的收刀移动混合空间。X = 左右转弯强度 [-1, 1]，Y = 水平速度 (cm/s)。
    UPROPERTY(EditDefaultsOnly, Category = "Hunter|Locomotion")
    TObjectPtr<UBlendSpace> SheathedTurnBlendSpace;

	UPROPERTY(VisibleAnywhere, Category = "Hunter|Camera")
	TObjectPtr<UCameraComponent> FollowCamera;
	
	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Movement", meta = (ClampMin = "0.0", Units = "cm/s"))
	float NormalMoveSpeed = 550.f;

    UPROPERTY(EditDefaultsOnly, Category = "Hunter|Movement", meta = (ClampMin = "1", DisplayName = "持武移动速度"))
    float DrawnMoveSpeed = 450.f;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Movement", meta = (ClampMin = "0.0", Units = "cm/s"))
	float SprintMoveSpeed = 800.f;

	bool bSprintRequested = false;

	void RefreshMovementSpeed();
    void RefreshFocusInput();
	
	FVector2D MoveInput = FVector2D::ZeroVector;
	
	float StartMoveAngle = 0.f;
	bool bTurningBeforeMove = false;
	float StartTurnTargetYaw = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Movement", meta = (ClampMin = "0.0", ClampMax = "45.0"))
	float StartTurnTolerance = 5.f;

	bool CanTurnBeforeMove() const;
	void UpdateStartTurn(float DeltaSeconds);

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Movement", meta = (ClampMin = "0.0", Units = "cm/s"))
	float StartMoveSpeedThreshold = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Movement|Pivot", meta = (ClampMin = "1", Units = "cm/s"))
	float MinRunPivotSpeed = 300.f;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Movement|Pivot", meta = (ClampMin = "90", ClampMax = "180", Units = "deg"))
	float MinRunPivotAngle = 145.f;

	bool bRunPivotActive = false;
	float PivotStartYaw = 0.f;
	float PivotYawDelta = 0.f;
	FVector PivotDirection = FVector::ZeroVector;

	void TryBeginRunPivot(const FVector& Direction);
	void UpdateRunPivot();

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveActionMontage;
	
	UPROPERTY(VisibleAnywhere, Category = "Hunter|Combat")
	TObjectPtr<UAttackTraceComponent> AttackTrace;
	
	UPROPERTY(VisibleAnywhere, Category = "Hunter|Weapon")
	TObjectPtr<USkeletalMeshComponent> WeaponMesh;

    UPROPERTY(VisibleAnywhere, Category = "Hunter|Weapon")
    TObjectPtr<USkeletalMeshComponent> ShieldMesh;

    UPROPERTY(VisibleAnywhere, Category = "Hunter|Weapon")
    TObjectPtr<USkeletalMeshComponent> BowMesh;

    UPROPERTY(VisibleAnywhere, Category="Hunter|Weapon")
    TObjectPtr<USkeletalMeshComponent> QuiverMesh;

    void RefreshWeaponVisuals();
    void RefreshBowAttachments();
    void RefreshBowPose();
    float BowHandoffAlpha = 1.f;
    FTransform BowHandoffStart;
    FTransform BowHandoffTarget;

    struct FActivePartMontage
    {
        TWeakObjectPtr<UAnimInstance> AnimInstance;
        int32 InstanceId = INDEX_NONE;
    };
    TArray<FActivePartMontage> ActivePartMontages;
    USkeletalMeshComponent* GetWeaponPartMesh(EHunterWeaponPart Part) const;
    void RefreshChargeBladeAttachments();
    void BlendChargeBladeAttachments(bool bMoveSword);
    void RefreshChargeBladePose();
    void UpdateChargeBladeMechanism(float DeltaSeconds);
    void ApplyChargeBladePartPoses(bool bTransition);
    const FChargeBladeFormVisuals* GetChargeBladeFormVisuals() const;
    float AxeOpeningAlpha = 0.f;
    bool bMechanismMoving = false;
    FTransform ShieldHandoffStart;
    FTransform ShieldHandoffTarget;
    FTransform SwordHandoffStart;
    FTransform SwordHandoffTarget;
    float HandoffDuration = 0.12f;
    float ShieldHandoffAlpha = 1.f;
    bool ValidatePartMontages(const FHunterActionRow& Action) const;
    bool PlayPartMontages();
    void StopPartMontages(float BlendOutTime);
    void RefreshActionPlayRates();
    float ActionSpeedScale = 1.f;
    float HitSlowScale = 1.f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Weapon")
	TObjectPtr<UHunterWeaponDefinition> CurrentWeapon;
	
	UPROPERTY(Transient)
	FName ActiveActionName = NAME_None;
	FVector FocusRollDirection = FVector::ZeroVector;
    FVector ActionTravelDirection = FVector::ZeroVector;
    float ActionTravelAngle = 0.f;

	UPROPERTY(Transient)
	FHunterActionRow ActiveAction;
	
	UPROPERTY(Transient)
	TObjectPtr<UHunterWeaponComponent> CurrentWeaponLogic;
	
	bool bActionPlaying = false; 
	// 沿用当前动作执行标志管理收拔刀过程；状态只在通知点切换。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hunter|Weapon", meta = (AllowPrivateAccess = "true"))
	EHunterWeaponCarryState WeaponCarryState = EHunterWeaponCarryState::Drawn;
	bool bActionBlocked = false;
	bool IsCarryAction(FName ActionName) const;
    bool TryDefaultRoll();
    bool IsEvadeWindowActive() const;
	bool MeetsCarryRequirement(FName ActionName, const FHunterActionRow& Action) const;
	bool bHasPendingCombatPress = false;
	FHunterInputRequest PendingCombatRequest;

	FTimerHandle CombatChordTimer;

	TSet<EHunterCombatInput> ChordConsumedInputs;
	
	TOptional<EHunterCombatInput> HeldActionInput;
	void ReleaseActionInput(EHunterCombatInput Input);
	
	TMap<EHunterCombatInput, FHunterInputState> CombatInputStates;
	
	FName FindMatchingAction(const TArray<FHunterActionRule>& Rules, const FHunterInputRequest& Request) const;
	bool MatchesActionConditions(const FHunterActionRule& Rule, const FHunterInputRequest& Request) const;
	bool MatchesActionInput(const FHunterActionRule& Rule, const FHunterInputRequest& Request) const;
	FHunterInputRequest MakeInputRequest(EHunterCombatInput Input, EHunterInputPhase Phase, double HeldDuration = 0.0) const;

	bool bComboInputOpen = false;
	int32 ActiveComboWindowIndex = 0;
	const TArray<FHunterActionRule>& GetActiveComboRules() const;
	// 当前动画已经进入结束阶段，避免再次打开输入窗口。
	bool bActionEnding = false;
	// 当前正在等待保持时长的派生规则，不是已经选好的下一招。
	int32 PendingHeldRuleIndex = INDEX_NONE;
	double ComboHoldStartTime = 0.0;
	FTimerHandle ComboHoldTimer;

	// UE 为本次蒙太奇播放分配的实例 ID；未播放时为 INDEX_NONE。
	int32 ActiveMontageInstanceId = INDEX_NONE;
	int32 LastRewardedEvadeInstanceId = INDEX_NONE;
	// 当前是否已经进入有效蓄力阶段。
	bool bCharging = false;

	// 有效蓄力开始时的游戏时间。
	double ChargeStartTime = 0.0;

	// 用于后续的超时自动释放。
	FTimerHandle ChargeAutoReleaseTimer;

	double GetChargeDuration(double EvaluationTime) const;
	FName FindChargeReleaseAction(double ChargeDuration) const;
	void ClearCharge();
	
	void CloseComboInputWindow();
	void ClearComboInput();
	
	void HandleActionMontageEnded(UAnimMontage* Montage, bool bInterrupted, int32 MontageInstanceId);
	void FinishAction();
	void HandleAttackBodyHit(const FHitResult& Hit);
	bool bWoundFollowUpQueued = false;
	void HandleAttackBodyContact(const FHitResult& Hit, uint32 WindowSerial, double FirstBodyHitTime);
	void HandleActionMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted, int32 MontageInstanceId);
	void SubmitPendingCombatPress();
	bool TryGuardChord(EHunterCombatInput Input, double Now);
	bool TryWindowGuardChord(const FHunterInputRequest& Request, float GraceTime);
	void CancelPendingCombatPress();
	
	enum class EActionStartReason : uint8
	{
		Entry,          // 从空闲起手
		FollowUp,       // 从当前动作派生
		GuardImpact,    // 成功格挡后，被迫播放后退
		ResumeGuard,    // 后退结束，直接恢复持续持盾
		PerfectGuardImpact,  // 精防成功，开始播放后退
		GuardCounter,        // 已在后退窗口内选中下一招，开始反击
		PerfectEvadeSuccess
	};

	bool PlayAction(FName ActionName, EActionStartReason Reason, TOptional<EHunterCombatInput> TriggerInput = {}, double ReleaseDuration = -1.0);
    bool CanStartActionRow(FName ActionName, const FHunterActionRow& Row) const;
    UAnimMontage* ResolveRollMontage(const FHunterActionRow& Row, FVector& OutFacingDirection, FVector& OutFocusDirection) const;
    bool StartChargeTiming();
    bool TryReleaseShieldGuard(EHunterCombatInput Input);
	bool UpdateComboInput(const FHunterInputRequest* Request = nullptr);
	void ClearComboHold();
	void HandleComboHoldElapsed(int32 MontageInstanceId);
	
	void ReleaseCharge(double EventTime);
	void HandleChargeAutoRelease();
	void CommitChargeAction(FName ActionName, double ChargeDuration);
	
	void InitializeWeaponLogic();
	
	bool bChargeSuccessWindowOpen = false;
	
	void RefreshFacingMode();
	void UpdateAimCamera(float DeltaSeconds);
	void UpdateAimTarget();
	void CommitAimedWound(const FAnimMontageInstance& Instance);
    void UpdateAimFacing(float DeltaSeconds);
	FVector CurrentAimTargetPoint = FVector::ZeroVector;
	bool bHasAimTarget = false;
	float DefaultCameraArmLength = 350.f;
	float DefaultCameraFieldOfView = 90.f;
	FVector DefaultCameraSocketOffset = FVector::ZeroVector;

	// 淡化输出为0正常、1完全淡出；材质需读取对应Custom Primitive Data索引。
	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Camera|Fade")
	bool bEnableCameraFade = true;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Camera|Fade", meta = (ClampMin = "0"))
	int32 CameraFadeDataIndex = 0;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Camera|Fade", meta = (ClampMin = "0", Units = "cm"))
	float CameraFadeNearDistance = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Camera|Fade", meta = (ClampMin = "1", Units = "cm"))
	float CameraFadeFarDistance = 80.f;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Camera|Fade", meta = (ClampMin = "0.1"))
	float CameraFadeInterpSpeed = 12.f;

	float CameraFadeAmount = 0.f;
	void UpdateCameraFade(float DeltaSeconds, const FVector& CameraLocation);
	void ApplyCameraFade(float Amount);
	bool CanAcceptActionInput() const;
	
	UPROPERTY(VisibleAnywhere, Category = "Hunter|Combat")
	TObjectPtr<UMotionWarpingComponent> MotionWarping;

	void RefreshAttackAimTarget();

	UFUNCTION()
	void HandleMotionWarpingPreUpdate(UMotionWarpingComponent* MotionWarpingComp);
	
	bool IsActionAvailable(FName ActionName) const;
	
	FTimerHandle AttackHitSlowTimer;
	// 记录被减速的是哪一次蒙太奇播放。
	int32 HitSlowMontageInstanceId = INDEX_NONE;

	void ApplyAttackHitSlow(float Scale, float Duration);
	void PlayAxeSawContact(UChargeBladeWeaponComponent& Blade, const FHitResult& Hit, const FHunterActionRow& Action, bool bLastTooth = false);
	void ClearAttackHitSlow();
	
	UPROPERTY(VisibleAnywhere, Category = "Hunter|GAS")
	TObjectPtr<UAbilitySystemComponent> ASC;

	UPROPERTY(VisibleAnywhere, Category = "Hunter|GAS")
	TObjectPtr<UHunterAttributeSet> AttributeSet;
	
	bool CommitDamageSegment(const FAttackHitRequest& Request, EAttackDamageStage Stage, float Damage, FName FeedbackId);

	void HandleHealthAttributeChanged(const FOnAttributeChangeData& Data);
	void RefreshStateFromHealth();

	bool bDead = false;
    void PlayDeathMontage(bool bGroundedPose);
    void OnRoarTagChanged(const FGameplayTag Tag, int32 Count);
    void OnRoarReactionEnded(UAnimMontage* Montage, bool bInterrupted);
    TWeakObjectPtr<UAnimMontage> RoarReaction;
    bool bRecoveringFromRoar = false;
	bool bEndingPlay = false;
	
	TMap<FObjectKey, bool> ActiveShieldGuardWindows;
    TSet<FObjectKey> ActiveEvadeWindows;

	void RefreshShieldGuardCollision();
	EDefenseMethod GetActiveShieldGuardMethod() const;
	void ClearDefenseWindows();
	
	bool CanContinueHeldShield() const;
    void EnterHeldGuardPose(float StartupBlendOutTime = 0.f);
	
	void HandleGuardCommitted(const FAttackHitRequest& Request,const FAttackHitResolution& Resolution);
	void ResumeHeldGuardAfterRecoil();
	
	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Stamina", meta = (ClampMin = "0"))
	float SprintStaminaPerSecond = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Stamina", meta = (ClampMin = "0"))
	float StaminaRecoveryPerSecond = 15.f;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Stamina", meta = (ClampMin = "0"))
	float StaminaRecoveryDelay = 1.f;

	double StaminaRecoveryStartTime = 0.0;

	void UpdateStamina(float DeltaSeconds);
	
    UPROPERTY(EditDefaultsOnly, Category="Hunter|Hit Reaction", meta=(DisplayName="背后受击 · 向前翻滚"))
    TObjectPtr<UAnimMontage> ForwardLaunchMontage;

    UPROPERTY(EditDefaultsOnly, Category="Hunter|Hit Reaction", meta=(DisplayName="正面受击 · 向后腾空"))
    TObjectPtr<UAnimMontage> LaunchHitMontage;

    UPROPERTY(EditDefaultsOnly, Category="Hunter|Hit Reaction", meta=(DisplayName="站立死亡"))
    TObjectPtr<UAnimMontage> StandingDeathMontage;

    UPROPERTY(EditDefaultsOnly, Category="Hunter|Hit Reaction", meta=(DisplayName="倒地死亡"))
    TObjectPtr<UAnimMontage> GroundedDeathMontage;

    UPROPERTY(EditDefaultsOnly, Category="Hunter|Hit Reaction", meta=(DisplayName="吼叫受控"))
    TObjectPtr<UAnimMontage> RoarStunMontage;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Hit Reaction", meta = (ClampMin = "0.0", Units = "s", DisplayName = "躺稳后最长等待时间"))
	float MaxDownWaitSeconds = 2.f;

	// 第一次进入 DownLoop 时登记；负数表示本次受击尚未开始等待。
	double AutoGetUpTime = -1.0;
	EBodyHitReaction ActiveBodyHitReaction = EBodyHitReaction::None;
	EHitDirection ActiveHitDirection = EHitDirection::Unknown;
	
	bool bExternalActionBlocked = false;
	UAnimMontage* GetActiveHitReactionMontage() const;
	
    void UpdateDownRecovery(float DeltaSeconds);
    float HitFacingYaw = 0.f;
    bool bGetUpBlendingOut = false;
    bool IsBlockedOutsideHitReaction() const;
	void StartHitReaction(EHitDirection Direction, bool bFatalLaunch = false);
    UPROPERTY(EditDefaultsOnly, Category="Hunter|Hit Reaction", meta=(ClampMin="0", Units="cm", DisplayName="向前翻滚距离"))
    float ForwardRollDistance = 1500.f;

    UPROPERTY(EditDefaultsOnly, Category="Hunter|Hit Reaction", meta=(ClampMin="0", Units="cm", DisplayName="向后击飞距离"))
    float BackLaunchDistance = 1750.f;

    UPROPERTY(EditDefaultsOnly, Category="Hunter|Hit Reaction", meta=(ClampMin="1", Units="cm", DisplayName="向后击飞高度"))
    float BackLaunchHeight = 240.f;

    FVector PendingLaunchAway = FVector::ZeroVector;
    TOptional<EHitDirection> PendingLaunchDirection;
    bool IsProtectedByDownReaction() const;
	void HandleHitReactionMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void RefreshActionBlock();
};
