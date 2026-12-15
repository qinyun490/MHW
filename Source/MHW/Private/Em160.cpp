#include "Em160.h"
#include "Combat/RoarStunEffect.h"
#include "Kismet/GameplayStatics.h"
// Fill out your copyright notice in the Description page of Project Settings.

#include "Combat/CombatDamageFeed.h"
#include "MotionWarpingComponent.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "Combat/Components/AttackTraceComponent.h"
#include "Combat/MonsterActionRow.h"
#include "Combat/Animation/AN_MonsterBlast.h"
#include "Combat/Animation/ANS_AttackWindow.h"
#include "Combat/MonsterBlastArea.h"
#include "Combat/Em160AttributeSet.h"
#include "Engine/World.h"
#include "Engine/HitResult.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "AI/Em160AIController.h"
#include "AI/MonsterTargeting.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Hunter/HunterCharacter.h"
#include "Combat/Components/MonsterPartComponent.h"
#include "Combat/MonsterHealthDamageEffect.h"
#include "GameplayEffectTypes.h"

AEm160::AEm160()
{
	PrimaryActorTick.bCanEverTick = true;
	MotionWarping = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("MotionWarping"));
	AIControllerClass = AEm160AIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
		
	ASC = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("ASC"));
	AttributeSet = CreateDefaultSubobject<UEm160AttributeSet>(TEXT("AttributeSet"));
	AttackTrace = CreateDefaultSubobject<UAttackTraceComponent>(TEXT("AttackTrace"));
	MonsterState = CreateDefaultSubobject<UMonsterStateComponent>(TEXT("MonsterState"));
	MonsterParts = CreateDefaultSubobject<UMonsterPartComponent>(TEXT("Parts"));
}

UAbilitySystemComponent* AEm160::GetAbilitySystemComponent() const
{
	return ASC.Get();
}

void AEm160::BeginPlay()
{
	Super::BeginPlay();
	
	ASC->InitAbilityActorInfo(this, this);
	MonsterState->OnStateChanged.AddUObject(this, &AEm160::HandleMonsterStateChanged);
	
	ASC->GetGameplayAttributeValueChangeDelegate(UEm160AttributeSet::GetHealthAttribute()) 
		.AddUObject(this, &AEm160::HandleHealthAttributeChanged);

	ASC->GetGameplayAttributeValueChangeDelegate(UEm160AttributeSet::GetMaxHealthAttribute())
		.AddUObject(this, &AEm160::HandleHealthAttributeChanged);

	MonsterParts->BuildPartMapping(GetMesh());
	MonsterParts->ResetPartStates();
	AttackTrace->AttackBodyHitHandler.BindUObject(this, &AEm160::HandleAttackBodyHit);
	AttackTrace->CanSamplePart.BindUObject(this, &AEm160::CanSampleBladePart);
	GetMesh()->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore);
    for (UPrimitiveComponent* Part : {static_cast<UPrimitiveComponent*>(GetMesh()), static_cast<UPrimitiveComponent*>(GetCapsuleComponent())})
    {
        Part->CanCharacterStepUpOn = ECB_No;
        Part->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.f));
    }
    PhysicsCreatedHandle = GetMesh()->RegisterOnPhysicsCreatedDelegate(
        FOnSkelMeshPhysicsCreated::CreateUObject(this, &AEm160::ConfigurePawnCollision));
    ConfigurePawnCollision();
	RefreshStateFromHealth();
}

bool AEm160::CanSampleBladePart(FName PartName) const
{
    static const FName LeftLower(TEXT("左下锁刃"));
    static const FName RightLower(TEXT("右下锁刃"));
    const EArkveldBladeForm Form = MonsterState->GetBladeForm();
    if (PartName == LeftLower) return Form == EArkveldBladeForm::Left || Form == EArkveldBladeForm::Both;
    if (PartName == RightLower) return Form == EArkveldBladeForm::Right || Form == EArkveldBladeForm::Both;
    return true;
}

void AEm160::ConfigurePawnCollision()
{
    // Pawn 通道用于角色移动扫掠。攻击仍按对象类型查询同一张物理资产。
    for (FBodyInstance* Body : GetMesh()->Bodies)
    {
        const UBodySetup* Setup = Body ? Body->GetBodySetup() : nullptr;
        if (!Setup || PawnBlockingBones.Contains(Setup->BoneName)) continue;
        for (int32 Index = 0; Index < Setup->AggGeom.GetElementCount(); ++Index)
        {
            FCollisionResponseContainer Response = Body->GetShapeResponseToChannels(Index, FCollisionResponseContainer(ECR_Block));
            Response.SetResponse(ECC_Pawn, ECR_Ignore);
            Body->SetShapeResponseToChannels(Index, Response);
        }
    }
}

void AEm160::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority()) return;

    const UAnimInstance* Anim = GetMesh()->GetAnimInstance();
    const UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
    const bool bLiberation = MonsterState->GetState() == EMonsterState::Special
        && MonsterState->GetSpecialAction() == EMonsterSpecialAction::EnterEnergy;
    const bool bRoaring = Montage && (bLiberation || Montage->GetName().Contains(TEXT("吼叫")))
        && MonsterState->GetState() != EMonsterState::Dead;
    if (!bRoaring)
    {
        ClearRoarEffect();
        return;
    }

    AHunterCharacter* Hunter = Cast<AHunterCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    if (RoarEffect.IsValid() || !Hunter || Hunter->IsDead()
        || FVector::DistSquared(GetActorLocation(), Hunter->GetActorLocation()) > FMath::Square(1500.f))
    {
        return;
    }

    if (UAbilitySystemComponent* Target = Hunter->GetAbilitySystemComponent())
    {
        RoarTarget = Target;
        FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
        Context.AddSourceObject(this);
        RoarEffect = ASC->ApplyGameplayEffectToTarget(URoarStunEffect::StaticClass()->GetDefaultObject<UGameplayEffect>(),
            Target, 1.f, Context);
    }
}

void AEm160::ClearRoarEffect()
{
    if (UAbilitySystemComponent* Target = RoarTarget.Get())
    {
        Target->RemoveActiveGameplayEffect(RoarEffect);
    }
    RoarEffect.Invalidate();
    RoarTarget.Reset();
}

void AEm160::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	ClearRoarEffect();
	CancelActivePowerClash();
    GetMesh()->UnregisterOnPhysicsCreatedDelegate(PhysicsCreatedHandle);
	
	ASC->GetGameplayAttributeValueChangeDelegate(UEm160AttributeSet::GetHealthAttribute())
	.RemoveAll(this);

	ASC->GetGameplayAttributeValueChangeDelegate(UEm160AttributeSet::GetMaxHealthAttribute())
		.RemoveAll(this);
	
	const bool bHadAction = bActionInProgress;
	AttackTrace->ClearAttack();
	
	bActionInProgress = false;
	ActionInstanceId = INDEX_NONE;
	CurrentActionData = FMonsterActionRow();
	CurrentActionMontage = nullptr;
	MonsterState->OnStateChanged.RemoveAll(this);
	MonsterParts->OnPartBroken.RemoveAll(this);
	AttackTrace->AttackBodyHitHandler.Unbind();
	AttackTrace->CanSamplePart.Unbind();
	
	if (bHadAction)
	{
		OnActionFinished.Broadcast(true);
	}
	OnActionFinished.Clear();
	
	Super::EndPlay(EndPlayReason);
}

bool AEm160::FindActionNameForMontage(const UAnimMontage* Montage, FName& OutActionName) const
{
	OutActionName = NAME_None;
	if (!IsValid(Montage) || !ActionTable || ActionTable->GetRowStruct() != FMonsterActionRow::StaticStruct())
	{
		return false;
	}

	for (const FName RowName : ActionTable->GetRowNames())
	{
		const FMonsterActionRow* Row = ActionTable->FindRow<FMonsterActionRow>(RowName, TEXT("Resolve montage action"), false);
		if (Row && Row->Montage.Get() == Montage)
		{
			if (!OutActionName.IsNone())
			{
				OutActionName = NAME_None;
				return false;
			}
			OutActionName = RowName;
		}
	}
	if (OutActionName.IsNone())
	{
		return false;
	}
	return true;
}

bool AEm160::CanReposition() const
{
	if (bEndingPlay || bActionInProgress || !MonsterState
		|| !GetCharacterMovement() || !GetCharacterMovement()->IsMovingOnGround())
	{
		return false;
	}
	const EMonsterState State = MonsterState->GetState();
	return State == EMonsterState::Idle || State == EMonsterState::Combat;
}

bool AEm160::BeginReposition(UObject* Requester)
{
	if (!IsValid(Requester) || !CanReposition() || RepositionOwner.IsValid())
	{
		return false;
	}
	RepositionOwner = Requester;
	return true;
}

void AEm160::EndReposition(const UObject* Requester)
{
	if (RepositionOwner.Get() == Requester)
	{
		RepositionOwner.Reset();
	}
}

bool AEm160::IsRepositionOwner(const UObject* Requester) const
{
	return RepositionOwner.Get() == Requester;
}

double AEm160::GetRepositionReadyTime(bool bTurn) const
{
	return bTurn ? TurnReadyTime : ChaseReadyTime;
}

void AEm160::SetRepositionReadyTime(bool bTurn, double ReadyTime)
{
	(bTurn ? TurnReadyTime : ChaseReadyTime) = ReadyTime;
}

bool AEm160::CanStartAction(FName ActionName) const
{
	if (bEndingPlay || bActionInProgress || RepositionOwner.IsValid() || !MonsterState || !ActionTable || ActionName.IsNone())
	{
		return false;
	}
	const EMonsterState State = MonsterState->GetState();
	if (State != EMonsterState::Idle && State != EMonsterState::Combat)
	{
		return false;
	}
	const FMonsterActionRow* Action = ActionTable->FindRow<FMonsterActionRow>(ActionName, TEXT("检查基础招式配置"), false);
	return Action && Action->Montage && FMath::IsFinite(Action->PlayRate) && Action->PlayRate > 0.0f;
}

double AEm160::GetCombatGroundHeight() const
{
    return bOwnsFlightMode ? TakeoffGroundHeight : GetCharacterMovement()->GetActorFeetLocation().Z;
}

void AEm160::Landed(const FHitResult& Hit)
{
    Super::Landed(Hit);
    if (MonsterState && MonsterState->GetState() == EMonsterState::Dead)
        GetCharacterMovement()->DisableMovement();
}

bool AEm160::CanUseActionAgainst(FName ActionName, const AActor& Target) const
{
    if (!CanStartAction(ActionName) || !MonsterTargeting::IsHeightReachable(*this, Target)) return false;
    const FMonsterActionRow* Row = ActionTable->FindRow<FMonsterActionRow>(ActionName, TEXT("选招落点"));
    if (!Row->bAerialApproach) return true;
    if (!GetCharacterMovement()->IsMovingOnGround()) return false;
    const FTransform Root = Row->Montage->ExtractRootMotionFromTrackRange(0.f, Row->Montage->GetPlayLength(), FAnimExtractContext());
    const FVector Current = GetActorLocation();
    const FVector Landing = Current + GetMesh()->ConvertLocalRootMotionToWorld(Root).GetTranslation();
    return FVector::Dist2D(Landing, Target.GetActorLocation()) + 75.f < FVector::Dist2D(Current, Target.GetActorLocation());
}

void AEm160::ReleaseFlightMode()
{
    if (!bOwnsFlightMode) return;
    bOwnsFlightMode = false;
    UCharacterMovementComponent* Move = GetCharacterMovement();
    if (Move->MovementMode == MOVE_Flying)
    {
        // 上一帧根运动的速度只属于被结束的动画。带入 Falling 会把起飞变成抛射。
        Move->StopMovementImmediately();
        Move->SetMovementMode(MOVE_Falling);
    }
}

const FMonsterActionRow* AEm160::GetCurrentActionData() const
{
	return bActionInProgress ? &CurrentActionData : nullptr;
}

bool AEm160::CanPowerClash(const AHunterCharacter& Hunter, const FAttackHitRequest& Request) const
{
	if (!HasAuthority() || bEndingPlay || bInPowerClash || !bActionInProgress
		|| !CurrentActionData.bCanTriggerPowerClash || !CurrentActionData.bCanBeGuarded
		|| !AttackTrace->IsWindowOpen() || !GetCharacterMovement()->IsMovingOnGround()
		|| !Hunter.GetCharacterMovement()->IsMovingOnGround() || Hunter.IsDead())
	{
		return false;
	}
	const EMonsterState State = MonsterState->GetState();
	return (State == EMonsterState::Combat || State == EMonsterState::Idle)
		&& Request.Attacker.Get() == this && Request.EffectCauser.Get() == this
		&& Request.Hit.GetActor() == &Hunter && Hunter.IsGuardSurface(Request.Hit.GetComponent())
		&& Request.bCanBeGuarded && Request.DamageStage == EAttackDamageStage::Base;
}

bool AEm160::BeginPowerClash(AHunterCharacter& Hunter, UAnimMontage& Montage, float PlayRate)
{
	UAnimInstance* Anim = GetMesh()->GetAnimInstance();
	if (!HasAuthority() || bEndingPlay || bInPowerClash || !bActionInProgress || !CurrentActionData.bCanTriggerPowerClash
		|| !Anim || !CurrentActionMontage || CurrentActionMontage.Get() == &Montage || !FMath::IsFinite(PlayRate) || PlayRate <= 0.f)
	{
		return false;
	}
	UAnimMontage* AttackMontage = CurrentActionMontage;
	FAnimMontageInstance* AttackInstance = Anim->GetActiveInstanceForMontage(AttackMontage);
	if (!AttackInstance) return false;

	// 仍然占有行为树当前的攻击任务。旧攻击淡出时的回调不能提前结束这次双人动作。
	PowerClashHunter = &Hunter;
	bInPowerClash = true;
	bPowerClashMontageEnded = false;
	CurrentActionMontage = &Montage;
	AttackInstance->PushDisableRootMotion();
	if (Anim->Montage_Play(&Montage, PlayRate) <= 0.f)
	{
		if (FAnimMontageInstance* Previous = Anim->GetActiveInstanceForMontage(AttackMontage))
		{
			Previous->PopDisableRootMotion();
		}
		CurrentActionMontage = AttackMontage;
		bInPowerClash = false;
		PowerClashHunter.Reset();
		return false;
	}

	// 格挡的提交发生在采样回调内。关闭窗口会改变序号，当前采样随后停止分发其余接触。
	AttackTrace->ClearAttack();
	CurrentActionData = FMonsterActionRow();
	CurrentActionData.Montage = &Montage;
	CurrentActionData.PlayRate = PlayRate;
	CurrentActionData.Damage = 0.f;
	GetCharacterMovement()->StopMovementImmediately();
	MotionWarping->RemoveWarpTarget(TEXT("AttackFacing"));
	FOnMontageBlendingOutStarted BlendOut;
	BlendOut.BindUObject(this, &AEm160::OnPowerClashBlendingOut);
	Anim->Montage_SetBlendingOutDelegate(BlendOut, &Montage);
	FOnMontageEnded End;
	End.BindUObject(this, &AEm160::OnPowerClashMontageEnded);
	Anim->Montage_SetEndDelegate(End, &Montage);
	return true;
}

void AEm160::OnPowerClashBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (bInterrupted && bInPowerClash && CurrentActionMontage.Get() == Montage) CancelActivePowerClash();
}

void AEm160::OnPowerClashMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!bInPowerClash || CurrentActionMontage.Get() != Montage) return;
	bPowerClashMontageEnded = true;
	if (bInterrupted) CancelActivePowerClash();
	else if (!PowerClashHunter.IsValid()) FinishPowerClash(false);
}

void AEm160::CancelActivePowerClash()
{
	if (!bInPowerClash) return;
	if (AHunterCharacter* Hunter = PowerClashHunter.Get()) Hunter->CancelPowerClash();
	// 猎人可能正被销毁，也可能尚未完成配对。仍需释放怪物的行为树任务。
	if (bInPowerClash) FinishPowerClash(true);
}

void AEm160::EndPowerClash(AHunterCharacter& Hunter, bool bInterrupted)
{
	if (!bInPowerClash || !PowerClashHunter.HasSameIndexAndSerialNumber(TWeakObjectPtr<AHunterCharacter>(&Hunter))) return;
	// 猎人的胜利动作较短，可先恢复操作。怪物继续播放后退硬直，自己的蒙太奇播完才归还行为树。
	PowerClashHunter.Reset();
	if (bInterrupted || bPowerClashMontageEnded) FinishPowerClash(bInterrupted);
}

void AEm160::FinishPowerClash(bool bInterrupted)
{
	bInPowerClash = false;
	PowerClashHunter.Reset();
	UAnimMontage* Montage = CurrentActionMontage;
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance(); Anim && Montage && Anim->Montage_IsActive(Montage))
	{
		Anim->Montage_Stop(0.12f, Montage);
	}
	FinishAction(bInterrupted);
}

double AEm160::GetActionSelectionWeight(FName ActionName, double BaseWeight) const
{
	if (ActionName != LastStartedActionName)
	{
		return BaseWeight;
	}
	return BaseWeight / (1.0 + ConsecutiveActionCount);
}

float AEm160::PlayTransitionMontage(UAnimInstance& Anim, UAnimMontage& Montage, float Rate, bool bStopAllMontages)
{
	// 行为树选招可能用掉几帧。新动作混入太慢时，Slot 会把缺失的权重补给底层待机。
	FAlphaBlendArgs BlendIn(Montage.BlendIn);
	for (int32 Index = Anim.MontageInstances.Num() - 1; Index >= 0; --Index)
	{
		const FAnimMontageInstance* Previous = Anim.MontageInstances[Index];
		if (!Previous || !Previous->IsValid() || Previous->Montage->GetGroupName() != Montage.GetGroupName()) continue;
		if (Previous->IsStopped() && Previous->GetWeight() > ZERO_ANIMWEIGHT_THRESH)
		{
			// 仅缩短本次混入，保留最少 80ms 的过渡，避免尾帧切入时硬切。
			const float Remaining = Previous->GetBlend().GetBlendTimeRemaining();
			BlendIn.BlendTime = FMath::Min(BlendIn.BlendTime, FMath::Max(0.08f, Remaining));
		}
		break;
	}
	return Anim.Montage_PlayWithBlendIn(&Montage, BlendIn, Rate, EMontagePlayReturnType::MontageLength, 0.f, bStopAllMontages);
}

bool AEm160::PlayAction(FName ActionName)
{
	if (!CanStartAction(ActionName))
	{
		UE_LOG(LogTemp, Log, TEXT("PlayAction rejected: state, ownership or row configuration is invalid (%s)."), *ActionName.ToString());
		return false;
	}

	const FMonsterActionRow* Action = ActionTable->FindRow<FMonsterActionRow>(ActionName, TEXT("AEm160::PlayAction"));

	UAnimMontage* MontageToPlay = Action->Montage.Get();
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!AnimInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("招式播放失败：角色没有动画实例。"));
		return false;
	}
	AttackTrace->PrepareAttack(Action->HitSettings);
	const float MontageLength = PlayTransitionMontage(*AnimInstance, *MontageToPlay, Action->PlayRate);
	const FAnimMontageInstance* Instance = MontageLength > 0.f ? AnimInstance->GetActiveInstanceForMontage(MontageToPlay) : nullptr;
	if (!Instance)
	{
		AttackTrace->ClearAttack();
		UE_LOG(LogTemp, Warning, TEXT("招式播放失败：%s"), *GetNameSafe(MontageToPlay));
		return false;
	}
	
	// 同一招可以连续播放。上一次的 End 回调不能结束刚刚启动的同名蒙太奇。
	ActionInstanceId = Instance->GetInstanceID();
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &AEm160::OnActionMontageEnded, ActionInstanceId);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, MontageToPlay);
	
	FOnMontageBlendingOutStarted BlendOutDelegate;
	BlendOutDelegate.BindUObject(this, &AEm160::OnActionMontageBlendingOut, ActionInstanceId);
	AnimInstance->Montage_SetBlendingOutDelegate(BlendOutDelegate, MontageToPlay);

	CurrentActionData = *Action;
	CurrentActionMontage = MontageToPlay;
	if (Action->BlastSettings.Radius > 0.f)
	{
		PreviousBlastMeshTickOption = GetMesh()->VisibilityBasedAnimTickOption;
		GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
    if (Action->bAerialApproach && GetCharacterMovement()->IsMovingOnGround())
    {
        TakeoffGroundHeight = GetCharacterMovement()->GetActorFeetLocation().Z;
        bOwnsFlightMode = true;
        GetCharacterMovement()->SetMovementMode(MOVE_Flying);
    }
	bActionInProgress = true;

	if (LastStartedActionName != ActionName)
	{
		LastStartedActionName = ActionName;
		ConsecutiveActionCount = 1;
	}
	else if (ConsecutiveActionCount < MAX_int32)
	{
		++ConsecutiveActionCount;
	}
	return true;
}

void AEm160::PlaceActionBlasts(const UAN_MonsterBlast& Placement, int32 MontageInstanceId)
{
	const FMonsterActionRow* Action = GetCurrentActionData();
	if (!HasAuthority() || !Action || Action->BlastSettings.Radius <= 0.f || Action->BlastSettings.Damage <= 0.f) return;

	const UAnimInstance* Anim = GetMesh()->GetAnimInstance();
	const FAnimMontageInstance* Instance = Anim ? Anim->GetActiveInstanceForMontage(CurrentActionMontage) : nullptr;
	if (!Instance || Instance->GetInstanceID() != MontageInstanceId) return;
	if (!Placement.OriginSocket.IsNone() && !GetMesh()->DoesSocketExist(Placement.OriginSocket))
	{
		UE_LOG(LogTemp, Warning, TEXT("%s 找不到爆点起点 %s"), *GetNameSafe(CurrentActionMontage), *Placement.OriginSocket.ToString());
		return;
	}

	FVector Anchor = Placement.OriginSocket.IsNone() ? GetActorLocation() : GetMesh()->GetSocketLocation(Placement.OriginSocket);
	if (!Placement.SecondOriginSocket.IsNone())
	{
		if (!GetMesh()->DoesSocketExist(Placement.SecondOriginSocket))
		{
			UE_LOG(LogTemp, Warning, TEXT("%s 找不到第二爆点起点 %s"), *GetNameSafe(CurrentActionMontage), *Placement.SecondOriginSocket.ToString());
			return;
		}
		Anchor = (Anchor + GetMesh()->GetSocketLocation(Placement.SecondOriginSocket)) * 0.5;
	}
	const FRotator Heading(0., GetActorRotation().Yaw, 0.);
	const FVector First = Anchor + Heading.RotateVector(Placement.LocalOffset);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(PlaceMonsterBlast), false, this);
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.Instigator = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const int32 Count = FMath::Clamp(Placement.Count, 1, 16);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FVector Location = First + Heading.Vector() * (Placement.Spacing * Index);
		FRotator Rotation = Heading;
		if (Placement.bGrounded)
		{
			FHitResult Floor;
			const FVector Start = Location + FVector::UpVector * 180.f;
			const FVector End = Location - FVector::UpVector * 1200.f;
			if (!GetWorld()->LineTraceSingleByObjectType(Floor, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic), Query)
				|| Floor.bStartPenetrating || Floor.ImpactNormal.Z < GetCharacterMovement()->GetWalkableFloorZ()) continue;
			Location = Floor.ImpactPoint;
			Rotation = FRotationMatrix::MakeFromZX(Floor.ImpactNormal, Heading.Vector()).Rotator();
		}
		FMonsterBlastSettings Blast = Action->BlastSettings;
		Blast.Radius += Index * Placement.RadiusStep;
		if (Blast.Radius <= 0.f) continue;
		if (AMonsterBlastArea* Area = GetWorld()->SpawnActor<AMonsterBlastArea>(Location, Rotation, SpawnParams))
		{
			Area->Arm(Blast, Blast.DelaySeconds + Index * Placement.WaveInterval, Placement.bGrounded);
		}
	}
}

void AEm160::OnActionMontageEnded(UAnimMontage* Montage, bool bInterrupted, int32 InstanceId)
{
	if (IsCurrentActionInstance(InstanceId) && Montage == CurrentActionMontage.Get())
	{
		FinishAction(bInterrupted);
	}
}

void AEm160::FinishAction(bool bInterrupted)
{
	if (!bActionInProgress) return;
	bActionInProgress = false;
	ActionInstanceId = INDEX_NONE;
	AttackTrace->ClearAttack();
	if (PreviousBlastMeshTickOption.IsSet())
	{
		GetMesh()->VisibilityBasedAnimTickOption = PreviousBlastMeshTickOption.GetValue();
		PreviousBlastMeshTickOption.Reset();
	}
	CurrentActionData = FMonsterActionRow();
	
	CurrentActionMontage = nullptr;
    ReleaseFlightMode();
	OnActionFinished.Broadcast(bInterrupted);
}

void AEm160::OnActionMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted, int32 InstanceId)
{
	if (!IsCurrentActionInstance(InstanceId) || Montage != CurrentActionMontage.Get()) return;
	if (bInterrupted)
	{
		ReleaseFlightMode();
		AttackTrace->ClearAttack();
		return;
	}

	// 飞行和仍有判定的招式交给 End 收尾，避免截断位移或漏掉最后一段伤害。
	if (bOwnsFlightMode || AttackTrace->IsWindowOpen()) return;
	UAnimInstance* Anim = GetMesh()->GetAnimInstance();
	const FAnimMontageInstance* Instance = Anim ? Anim->GetMontageInstanceForID(InstanceId) : nullptr;
	if (!Instance) return;
	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		if ((Event.NotifyStateClass.IsA<UANS_AttackWindow>() && Event.GetEndTriggerTime() > Instance->GetPosition())
			|| (Event.Notify.IsA<UAN_MonsterBlast>() && Event.GetTriggerTime() > Instance->GetPosition()))
		{
			return;
		}
	}

	// 这里只交还行为树，不 Stop 动画。下一动作可以在旧姿势仍有权重时混入。
	FinishAction(false);
}

void AEm160::StopAction()
{
	if (bInPowerClash)
	{
		CancelActivePowerClash();
		return;
	}
	if (!bActionInProgress) return;
	AttackTrace->ClearAttack();
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (AnimInstance && CurrentActionMontage && AnimInstance->Montage_IsActive(CurrentActionMontage.Get()))
	{
		AnimInstance->Montage_Stop(0.15f, CurrentActionMontage.Get());
	}
	else
	{
		FinishAction(true);
	}
}

void AEm160::HandleMonsterStateChanged(EMonsterState PreviousState, EMonsterState NewState)
{
	if (NewState == EMonsterState::Dead)
	{
		MonsterParts->ClearOpenWounds();
	}
	if (NewState != EMonsterState::Idle && NewState != EMonsterState::Combat)
	{
		AttackTrace->ClearAttack();
		StopAction();
	}
}

FAttackHitResolution AEm160::EvaluateAttackHit(const FAttackHitRequest& Request) const
{
	FAttackHitResolution Resolution;
	if (bEndingPlay || MonsterState->GetState() == EMonsterState::Dead)
	{
		return Resolution;
	}
	if (Request.Hit.GetActor() != this)
	{
		return Resolution;
	}
	if (!FMath::IsFinite(Request.IncomingDamage) || Request.IncomingDamage <= 0.f)
	{
		return Resolution;
	}
	const FName PartId = MonsterParts->FindPartFromHit(Request.Hit);
	if (PartId.IsNone())
	{
		return Resolution;
	}
	const float Damage = MonsterParts->CalculatePartHitDamage(PartId, Request.IncomingDamage);
	if (Damage <= 0.f)
	{
		return Resolution;
	}
	Resolution.Outcome = EAttackHitOutcome::BodyHit;
	Resolution.HitDirection = Request.ResolveHitDirection(GetActorRotation().Yaw);
	Resolution.HitPartId = PartId;
	Resolution.DamageToApply = Damage;
	Resolution.bConsumeHit = true;

	// 当前怪物不因每次普通命中都产生受击动作。
	// 部位破坏反应仍由部位破坏事件决定。
	Resolution.bApplyHitReaction = false;
	return Resolution;
}

bool AEm160::CommitAttackHit(const FAttackHitRequest& Request, const FAttackHitResolution& Resolution)
{
    if (bEndingPlay || MonsterState->GetState() == EMonsterState::Dead)
    {
        return false;
    }
    if (Request.Hit.GetActor() != this || Resolution.Outcome != EAttackHitOutcome::BodyHit)
    {
        return false;
    }
    if (Resolution.HitPartId.IsNone() || !FMath::IsFinite(Resolution.DamageToApply) || Resolution.DamageToApply <= 0.f)
    {
        return false;
    }
    const FName CurrentPartId = MonsterParts->FindPartFromHit(Request.Hit);
    if (CurrentPartId != Resolution.HitPartId)
    {
        return false;
    }
    // 保存整个请求，后续回调不再需要读取攻击者当前招式。
    const FAttackHitRequest HitSnapshot = Request;
    const FName PartId = Resolution.HitPartId;
    const float BaseDamage = Resolution.DamageToApply;
	if (!CommitDamageSegment(HitSnapshot, HitSnapshot.DamageStage, PartId, BaseDamage, HitSnapshot.FeedbackId))
	{
		return false;
	}
    for (const FAttackDamageEntry& Entry : HitSnapshot.AdditionalDamage)
    {
        if (bEndingPlay || MonsterState->GetState() == EMonsterState::Dead)
        {
            break;
        }
        if (MonsterParts->FindPartFromHit(HitSnapshot.Hit) != PartId)
        {
            break;
        }
        const float ExtraDamage = MonsterParts->CalculatePartHitDamage(PartId, Entry.IncomingDamage);
        if (ExtraDamage <= 0.f)
        {
            continue;
        }
    	CommitDamageSegment(HitSnapshot, EAttackDamageStage::Additional, PartId, ExtraDamage, Entry.FeedbackId);
    }
    // 基础段已经成功提交，追加被跳过也不撤销基础段。
    return true;
}

void AEm160::HandleAttackBodyHit(const FHitResult& Hit)
{
	const FMonsterActionRow* Action = GetCurrentActionData();
	if (!Action)
	{
		return;
	}
	const float Damage = Action->Damage;
	if (!FMath::IsFinite(Damage) || Damage <= 0.f)
	{
		return;
	}
	FAttackHitRequest Request;
	Request.Attacker = this;
	Request.EffectCauser = this;
	Request.Hit = Hit;
	Request.IncomingDamage = Damage;
	Request.BodyHitReaction = Action->BodyHitReaction;
	Request.bCanBeGuarded = Action->bCanBeGuarded;
	Request.GuardDamageFraction = Action->GuardDamageFraction;
	Request.AttackOrigin = Hit.TraceStart;
	if (const AActor* Target = Hit.GetActor())
	{
		Request.DirectionToHitSource = (GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
	}
	FAttackHitResolution Resolution;
	AttackTrace->SubmitAttackHit(Request, Resolution);
}

void AEm160::NotifyDamageSegmentCommitted(const FAttackHitRequest& Request, EAttackDamageStage Stage, FName PartId, float Damage, FName FeedbackId)
{
	FAttackDamageResult Result;
	Result.Stage = Stage;
	Result.HitPartId = PartId;
	Result.FeedbackId = FeedbackId;
	Result.ResolvedDamage = Damage;
	OnDamageSegmentCommitted.Broadcast(Request, Result);
	if (UCombatDamageFeed* Feed = GetWorld()->GetSubsystem<UCombatDamageFeed>())
		Feed->OnDamageCommitted.Broadcast(Request, Result);
}

bool AEm160::CommitDamageSegment(const FAttackHitRequest& Request, EAttackDamageStage Stage, FName PartId, float Damage, FName FeedbackId)
{
	if (bEndingPlay || MonsterState->GetState() == EMonsterState::Dead ||
		AttributeSet->GetHealth() <= 0.f || !FMath::IsFinite(Damage) || Damage <= 0.f)
	{
		return false;
	}

	FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
	Context.AddInstigator(Request.Attacker.Get(), Request.EffectCauser.Get());
	Context.AddHitResult(Request.Hit);

	FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(UMonsterHealthDamageEffect::StaticClass(), 1.f, Context);

	if (!Spec.IsValid())
	{
		return false;
	}

	Spec.Data->SetSetByCallerMagnitude(TAG_Data_HealthDelta, -Damage);

	const FActiveGameplayEffectHandle Applied = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());

	if (!Applied.WasSuccessfullyApplied())
	{
		return false;
	}

    if (Stage == EAttackDamageStage::Base && Request.bBuildsWoundDamage && !bEndingPlay &&
        AttributeSet->GetHealth() > 0.f && MonsterState->GetState() != EMonsterState::Dead)
    {
        MonsterParts->AccumulateWoundDamage(Request.Hit, Damage);
    }
    const bool bBroken = MonsterParts->ApplyPartDamage(PartId, Damage);
    if (!bEndingPlay && AttributeSet->GetHealth() > 0.f && MonsterState->GetState() != EMonsterState::Dead)
    {
        const float Angle = ResolveControlHitAngle(Request.Hit, Request.Attacker.Get(), Request.DirectionToHitSource);
        if (MonsterParts->IsChainBlade(PartId)) MonsterState->ApplyBladeHit(MonsterParts->GetPartRootBone(PartId), Damage, Angle);
        const EMonsterControlType BreakReaction = bBroken ? MonsterParts->GetBreakReaction(PartId) : EMonsterControlType::None;
        if (BreakReaction != EMonsterControlType::None) MonsterState->HandleControlRequested(BreakReaction, Angle);
        MonsterState->AccumulateStagger(Damage, Angle);
    }
	NotifyDamageSegmentCommitted(Request, Stage, PartId, Damage, FeedbackId);
	return true;
}

float AEm160::ResolveControlHitAngle(const FHitResult& Hit, const AActor* Attacker, FVector DirectionToSource) const
{
	FVector ToSource = DirectionToSource.GetSafeNormal2D();
	if (ToSource.IsNearlyZero() && Attacker)
		ToSource = (Attacker->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (ToSource.IsNearlyZero())
		ToSource = (Hit.TraceStart - Hit.TraceEnd).GetSafeNormal2D();
	return ToSource.IsNearlyZero() ? 0.f : FRotator::NormalizeAxis(ToSource.Rotation().Yaw - GetActorRotation().Yaw);
}

bool AEm160::TryBreakFocusedWound(FName PartId, const AActor& Attacker)
{
	if (bEndingPlay || MonsterState->GetState() == EMonsterState::Dead || AttributeSet->GetHealth() <= 0.f
		|| !MonsterParts->TryConsumeOpenWound(PartId)) return false;

	const FVector ToHunter = (Attacker.GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const float HitAngle = ToHunter.IsNearlyZero() ? 0.f : FRotator::NormalizeAxis(ToHunter.Rotation().Yaw - GetActorRotation().Yaw);
	MonsterState->HandleControlRequested(EMonsterControlType::Flinch, HitAngle);
	return true;
}

void AEm160::HandleHealthAttributeChanged(const FOnAttributeChangeData& Data)
{
	RefreshStateFromHealth();
}

void AEm160::RefreshStateFromHealth()
{
	if (bEndingPlay || MonsterState->GetState() == EMonsterState::Dead)
	{
		return;
	}
	const float Health = AttributeSet->GetHealth();
	if (Health <= 0.f)
	{
		if (!MonsterState->HandleDeathRequested())
		{
			GetWorldTimerManager().SetTimerForNextTick(this, &AEm160::RefreshStateFromHealth);
		}
		return;
	}
	MonsterState->UpdateHealthRatio(Health / AttributeSet->GetMaxHealth());
}
