// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/Character.h"
#include "Combat/MonsterStateTypes.h"
#include "Combat/MonsterActionRow.h"
#include "Combat/AttackHitReceiver.h"
#include "Em160.generated.h"

class AHunterCharacter;
class ATargetPoint;
class UAbilitySystemComponent;
class UAnimMontage;
class UAN_MonsterBlast;
class UAttackTraceComponent;
class UDataTable;
class UEm160AttributeSet;
class UMonsterStateComponent;
class UMotionWarpingComponent;
class UMonsterPartComponent;

struct FHitResult;
struct FOnAttributeChangeData;
enum class EVisibilityBasedAnimTickOption : uint8;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnMonsterActionFinished,bool);

UCLASS()
class MHW_API AEm160 : public ACharacter , public IAbilitySystemInterface , public IAttackHitReceiver
{
	GENERATED_BODY()

public:

	AEm160();
	
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

protected:

	virtual void BeginPlay() override;
    virtual void Landed(const FHitResult& Hit) override;
	virtual void Tick(float DeltaSeconds) override;
	void ClearRoarEffect();
	TWeakObjectPtr<UAbilitySystemComponent> RoarTarget;
	FActiveGameplayEffectHandle RoarEffect;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:	
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UMotionWarpingComponent> MotionWarping;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UAbilitySystemComponent> ASC;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UEm160AttributeSet> AttributeSet;
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	TObjectPtr<UDataTable> ActionTable;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UAttackTraceComponent> AttackTrace;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UMonsterStateComponent> MonsterState;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UMonsterPartComponent> MonsterParts;
	
	UFUNCTION(BlueprintCallable, Category = "Monster|Action")
	bool PlayAction(FName ActionName);
	static float PlayTransitionMontage(UAnimInstance& Anim, UAnimMontage& Montage, float Rate, bool bStopAllMontages = true);
	void PlaceActionBlasts(const UAN_MonsterBlast& Placement, int32 MontageInstanceId);

	bool CanStartAction(FName ActionName) const;
    double GetCombatGroundHeight() const;
    bool CanUseActionAgainst(FName ActionName, const AActor& Target) const;
	double GetActionSelectionWeight(FName ActionName, double BaseWeight) const;
    UPROPERTY(EditAnywhere, Category = "Monster|AI", meta = (ClampMin="0", Units="cm", DisplayName="可交战地面高差"))
    float MaxCombatHeightDifference = 250.f;

    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="怪物|巡逻", meta=(DisplayName="巡逻点（按行走顺序）"))
    TArray<TObjectPtr<ATargetPoint>> PatrolPoints;

	bool FindActionNameForMontage(const UAnimMontage* Montage, FName& OutActionName) const;

	void StopAction();

	bool IsActionInProgress() const { return bActionInProgress; }
	bool IsCurrentActionInstance(int32 Id) const
	{
		return bActionInProgress && !bInPowerClash && Id != INDEX_NONE && Id == ActionInstanceId;
	}

	UFUNCTION(BlueprintPure, Category = "怪物|角力", meta = (DisplayName = "正在角力"))
	bool IsPowerClashing() const { return bInPowerClash; }
	bool CanPowerClash(const AHunterCharacter& Hunter, const FAttackHitRequest& Request) const;
	bool BeginPowerClash(AHunterCharacter& Hunter, UAnimMontage& Montage, float PlayRate);
	void EndPowerClash(AHunterCharacter& Hunter, bool bInterrupted);

	const FMonsterActionRow* GetCurrentActionData() const;

	bool CanReposition() const;
	bool BeginReposition(UObject* Requester);
	void EndReposition(const UObject* Requester);
	bool IsRepositionOwner(const UObject* Requester) const;
	double GetRepositionReadyTime(bool bTurn) const;
	void SetRepositionReadyTime(bool bTurn, double ReadyTime);
	
	FOnMonsterActionFinished OnActionFinished;

	virtual FAttackHitResolution EvaluateAttackHit(const FAttackHitRequest& Request) const override;
	virtual bool CommitAttackHit(const FAttackHitRequest& Request, const FAttackHitResolution& Resolution) override;
	bool TryBreakFocusedWound(FName PartId, const AActor& Attacker);
	
	FOnAttackDamageSegmentCommitted OnDamageSegmentCommitted;
	
private:
    // 这些物理骨骼阻挡角色行走。其余骨骼仍参与武器的部位查询。
    UPROPERTY(EditDefaultsOnly, Category="碰撞", meta=(DisplayName="阻挡角色移动的骨骼"))
    TSet<FName> PawnBlockingBones = {
        TEXT("Hip"), TEXT("Spine0"), TEXT("Spine1"), TEXT("Chest"),
        TEXT("L_LegU0"), TEXT("L_LegU1"), TEXT("L_LegL0"), TEXT("L_Foot0"),
        TEXT("R_LegU0"), TEXT("R_LegU1"), TEXT("R_LegL0"), TEXT("R_Foot0") };
    void ConfigurePawnCollision();
    bool CanSampleBladePart(FName PartName) const;
    FDelegateHandle PhysicsCreatedHandle;
	
	void FinishAction(bool bInterrupted);
	void OnActionMontageEnded(UAnimMontage* Montage, bool bInterrupted, int32 InstanceId);
	void OnActionMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted, int32 InstanceId);
	void OnPowerClashBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	void OnPowerClashMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void CancelActivePowerClash();
	void FinishPowerClash(bool bInterrupted);
	TWeakObjectPtr<AHunterCharacter> PowerClashHunter;
	bool bInPowerClash = false;
	bool bPowerClashMontageEnded = false;
	
	void HandleMonsterStateChanged(EMonsterState PreviousState, EMonsterState NewState);

	
	void HandleAttackBodyHit(const FHitResult& Hit);
	
	void NotifyDamageSegmentCommitted(const FAttackHitRequest& Request, EAttackDamageStage Stage, FName PartId, float Damage, FName FeedbackId);
	float ResolveControlHitAngle(const FHitResult& Hit, const AActor* Attacker, FVector DirectionToSource) const;
	
	bool bActionInProgress = false;
	int32 ActionInstanceId = INDEX_NONE;
	TOptional<EVisibilityBasedAnimTickOption> PreviousBlastMeshTickOption;
	FName LastStartedActionName = NAME_None;
	int32 ConsecutiveActionCount = 0;
    bool bOwnsFlightMode = false;
    double TakeoffGroundHeight = 0.;
    void ReleaseFlightMode();
	bool bEndingPlay = false;
	TWeakObjectPtr<UObject> RepositionOwner;
	double ChaseReadyTime = 0.0;
	double TurnReadyTime = 0.0;

	UPROPERTY(Transient)
	FMonsterActionRow CurrentActionData;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> CurrentActionMontage;
	
	bool CommitDamageSegment(const FAttackHitRequest& Request, EAttackDamageStage Stage, FName PartId, float Damage, FName FeedbackId);

	void HandleHealthAttributeChanged(const FOnAttributeChangeData& Data);

	void RefreshStateFromHealth();
	
};

