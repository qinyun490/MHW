#include "Hunter/Weapons/BowWeaponComponent.h"
#include "Hunter/HunterCharacter.h"
#include "Hunter/HunterWeaponDefinition.h"
#include "Hunter/HunterAnimInstance.h"
#include "Hunter/Weapons/BowProjectile.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"

DEFINE_LOG_CATEGORY_STATIC(LogHunterBow, Log, All);

namespace BowActionEvents
{
	const FName Fire(TEXT("弓.事件.放箭"));
	const FName HoldFocus(TEXT("弓.事件.集中持弓"));
	const FName FollowFocus(TEXT("弓.事件.集中追击"));
	const FName LoadCoating(TEXT("弓.事件.装填瓶"));
	const FName LoadTracer(TEXT("弓.事件.装填引导箭"));
	const FName CanLoadCoating(TEXT("弓.状态.可以装瓶"));
	const FName CanLoadTracer(TEXT("弓.状态.可以装引导箭"));
}

void UBowWeaponComponent::CycleCoating()
{
	SelectedCoating = SelectedCoating == EBowCoating::Pierce ? EBowCoating::CloseRange : EBowCoating::Pierce;
}

bool UBowWeaponComponent::TryLoadTracer()
{
	if (!HasWeaponState(BowActionEvents::CanLoadTracer)) return false;
	bTracerReady = true;
	TrickArrowGauge -= 1.f;
	return true;
}

bool UBowWeaponComponent::HandleChargingInteract()
{
	const AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
	const FHunterActionRow* Action = Hunter ? Hunter->GetCurrentActionData() : nullptr;
	if (!bChargeActive || !Action || Action->Playback != EHunterActionPlayback::HeldBowCharge) return false;
	// E 在有效拉弓期间属于引导箭。即使槽不足也不会误把手上的弓交给展示台。
	TryLoadTracer();
	return true;
}

bool UBowWeaponComponent::HasWeaponState(FName StateName) const
{
	if (StateName == BowActionEvents::CanLoadTracer) return TrickArrowGauge >= 1.f && !bTracerReady;
	if (StateName == BowActionEvents::CanLoadCoating)
		return TrickArrowGauge >= 1.f && (LoadedCoating != SelectedCoating || CoatingShotsRemaining < CoatingCapacity);
	return Super::HasWeaponState(StateName);
}

UBowWeaponComponent::UBowWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UBowWeaponComponent::BeginPlay()
{
	Super::BeginPlay();
	AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
	if (!Hunter) return;
	AddTickPrerequisiteComponent(Hunter->GetMesh());
	if (USkeletalMeshComponent* BowMesh = Hunter->GetBowMesh())
	{
		AddTickPrerequisiteComponent(BowMesh);
	}
}

void UBowWeaponComponent::ClearHeldArrow()
{
	if (HeldArrowVisual) HeldArrowVisual->DestroyComponent();
	HeldArrowVisual = nullptr;
}

void UBowWeaponComponent::BeginAction(const FHunterActionRow& Action)
{
	Super::BeginAction(Action);
	FlightAimYaw.Reset();
	if (Action.bFollowAirborneRootMotion && Action.DirectionalMotion && Action.BowShot.bEnabled)
		FlightAimYaw = GetOwner()->GetActorRotation().Yaw;
	if (Action.BowShot.FocusStage != EBowFocusStage::Dragon) ResetFocusAction();
	bLoadCommitted = false;
	PendingCoating = SelectedCoating;
	const int32 PreviousChainLevel = ChainChargeLevel;
    const bool bAdvance = bAdvanceNextDraw && PreviousChainLevel > 0 && Action.Playback == EHunterActionPlayback::HeldBowCharge;
    bAdvanceNextDraw = false;
    ChainChargeLevel = 0;
	const int32 PreparedChargeLevel = PendingChargeLevel;
    bShotUsesReleasedAim = PreparedChargeLevel > 0 && bPendingReleasedAim;
    bPendingReleasedAim = false;
    PendingChargeLevel = 0;
    ClearCommittedShot();
    bShotQueued = false;
    const bool bReleaseShot = Action.BowShot.bEnabled && !Action.ChargeSettings.bEnabled;
	ChargeStartLevel = 1;
    ChargeTimeOffset = Action.bPreserveBowCharge && Action.ChargeSettings.bEnabled && PreparedChargeLevel > 0
        ? PendingChargeRemainder : 0.;
    PendingChargeRemainder = 0.;
	if (Action.ChargeSettings.bEnabled)
	{
		const int32 InheritedLevel = PreparedChargeLevel > 0 ? PreparedChargeLevel : PreviousChainLevel;
		if (Action.bPreserveBowCharge)
		{
			ChargeStartLevel = FMath::Clamp(InheritedLevel + (bAdvance && PreparedChargeLevel == 0 ? 1 : 0), 1, FMath::Max(1, MaxChargeLevel));
		}
		// 等角色真正执行 BeginCharge，再开启有效蓄力状态。
		SetChargeState(ChargeStartLevel, false);
	}
	else if (bReleaseShot)
	{
		const int32 ShotLevel = ResolveShotChargeLevel(Action.BowShot,PreviousChainLevel, PreparedChargeLevel);
		SetChargeState(ShotLevel, false);
	}
	else if (Action.bPreserveBowCharge)
	{
		ChainChargeLevel = PreparedChargeLevel > 0 ? PreparedChargeLevel : PreviousChainLevel;
		SetChargeState(ChainChargeLevel, false);
	}
	else
	{
		SetChargeState(0, false);
	}
	// PlayAction在同一条输入调用链中刷新准星后进入这里，早于动作开始放箭入口。
	if (Action.BowShot.bEnabled && !Action.ChargeSettings.bEnabled)
	{
		AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
		FVector TargetPoint;
		if (Hunter && Hunter->GetCurrentAimTargetPoint(TargetPoint))
		{
			CommitShot(TargetPoint, FMath::Max(1, ChargeLevel));
		}
		else if (Hunter && !Hunter->IsAimRequested())
		{
			// 未集中射击不查询屏幕射线，沿身体正前方确定目标。
			CommitShot(Hunter->GetPawnViewLocation()
				+ Hunter->GetActorForwardVector() * Action.BowShot.MaxTravelDistance,
				FMath::Max(1, ChargeLevel));
		}
	}
	// 拉弓到释放只保留表现组件，不保留飞行Actor。
	if (!Action.BowShot.bPrepareArrow && !Action.BowShot.bEnabled)
	{
		ClearHeldArrow();
	}
}

void UBowWeaponComponent::EndAction()
{
	FlightAimYaw.Reset();
	ResetFocusAction();
	ClearHeldArrow();
	ClearCommittedShot();
	PendingChargeLevel = 0;
	ChainChargeLevel = 0;
	SetChargeState(0, false);
	// 已经过放箭入口的队列继续执行；尚未到放箭时刻的记录已经取消。
	Super::EndAction();
}

void UBowWeaponComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetFocusAction();
	RestoreBowWaistAim();
	ClearHeldArrow();
	ClearCommittedShot();
	PendingShots.Reset();
	SetChargeState(0, false);
	Super::EndPlay(EndPlayReason);
}

bool UBowWeaponComponent::PrepareHeldArrow(const FBowShotSettings& Settings)
{
	AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
	USkeletalMeshComponent* Parent = Hunter
		? (Settings.bAttachToHunterMesh ? Hunter->GetMesh() : Hunter->GetBowMesh()) : nullptr;
	if (!Hunter || !GetWorld() || !Parent || !Settings.ArrowMesh
		|| Settings.LaunchSocket.IsNone() || !Parent->DoesSocketExist(Settings.LaunchSocket)
		|| Settings.ArrowCount <= 0 || Settings.ArrowVisualTransform.ContainsNaN()
		|| Settings.HeldRelativeTransform.ContainsNaN())
	{
		UE_LOG(LogTemp, Warning, TEXT("Bow: held arrow requires a mesh, valid socket, count and finite held/visual transforms."));
		ClearHeldArrow();
		return false;
	}
	if (!HeldArrowVisual)
	{
		HeldArrowVisual = NewObject<UStaticMeshComponent>(Hunter);
		HeldArrowVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		HeldArrowVisual->SetGenerateOverlapEvents(false);
		HeldArrowVisual->RegisterComponent();
	}
	HeldArrowVisual->SetStaticMesh(Settings.ArrowMesh.Get());
	if (!HeldArrowVisual->AttachToComponent(Parent,
		FAttachmentTransformRules::SnapToTargetNotIncludingScale, Settings.LaunchSocket))
	{
		ClearHeldArrow();
		return false;
	}
	// 模型局部修正先应用，再应用相对挂点偏移；多箭数量仅影响真正发射。
	HeldArrowVisual->SetRelativeTransform(Settings.ArrowVisualTransform * Settings.HeldRelativeTransform);
	return true;
}

void UBowWeaponComponent::OnActionStarted(const FHunterActionRow& Action)
{
	Super::OnActionStarted(Action);
    if (Action.Playback == EHunterActionPlayback::HeldBowCharge)
    {
        auto* Hunter = CastChecked<AHunterCharacter>(GetOwner());
        UAnimInstance* Anim = Hunter->GetMesh()->GetAnimInstance();
        UAnimSequence* Clip = ChargeStartLevel > 1 ? Action.BowShot.ChainDrawAnimation.Get() : Action.BowShot.FirstDrawAnimation.Get();
        if (Anim && Clip && Hunter->GetDesiredMoveDirection().IsNearlyZero())
            DrawIntro = Anim->PlaySlotAnimationAsDynamicMontage(Clip, TEXT("DefaultSlot"), .05f, .10f, Action.PlayRate);
    }
	if (Action.BowShot.FocusStage == EBowFocusStage::Gather)
	{
		const AHunterCharacter* Hunter = CastChecked<AHunterCharacter>(GetOwner());
		FocusVolleyId = Hunter->GetActionMontageInstanceId();
		RefreshFocusLocks(*Hunter, Action.BowShot);
	}
	if (Action.EvadeStyle == EHunterEvadeStyle::PerfectEvade)
		TrickArrowGauge = FMath::Min(3.f, TrickArrowGauge + 1.f);
	if (!Action.BowShot.bPrepareArrow && !Action.BowShot.bEnabled) return;
	if (!PrepareHeldArrow(Action.BowShot)) return;
	// 拉弓仅创建并持有；释放招式才有资格提交飞行。
	if (!Action.ChargeSettings.bEnabled && Action.BowShot.bEnabled
		&& Action.BowShot.ShotTiming == EBowShotTiming::ActionStarted)
	{
		QueueShot(Action);
	}
}

bool UBowWeaponComponent::HandleActionEvent(FName EventName)
{
	if (EventName == BowActionEvents::LoadCoating || EventName == BowActionEvents::LoadTracer)
	{
		if (bLoadCommitted || TrickArrowGauge < 1.f) return false;
		const AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
		const FHunterActionRow* Action = Hunter ? Hunter->GetCurrentActionData() : nullptr;
		const bool bTracer = EventName == BowActionEvents::LoadTracer;
		if (!Action || !Action->RequiredWeaponStates.Contains(bTracer ? BowActionEvents::CanLoadTracer : BowActionEvents::CanLoadCoating)) return false;
		if (bTracer)
		{
			if (!TryLoadTracer()) return false;
		}
		else
		{
			LoadedCoating = PendingCoating;
			CoatingShotsRemaining = CoatingCapacity;
			TrickArrowGauge -= 1.f;
		}
		bLoadCommitted = true;
		return true;
	}
	AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
	const FHunterActionRow* Action = Hunter ? Hunter->GetCurrentActionData() : nullptr;
	if (Action && Action->BowShot.FocusStage == EBowFocusStage::Gather)
	{
		if (EventName == BowActionEvents::FollowFocus) { bFocusFollowUpReady = true; return true; }
		if (EventName == BowActionEvents::HoldFocus || EventName == BowActionEvents::Fire)
		{
			const bool bStillHeld = !bFocusReleased && Hunter->IsAimRequested() &&
				Hunter->IsCombatInputHeld(EHunterCombatInput::FocusStrike);
			if (bStillHeld)
			{
				Hunter->SetWeaponAimHold(FocusVolleyId, true);
				return true;
			}
			return true;
		}
	}
	if (EventName != BowActionEvents::Fire) return Super::HandleActionEvent(EventName);
	if (!Action || Action->ChargeSettings.bEnabled || !Action->BowShot.bEnabled
		|| Action->BowShot.ShotTiming != EBowShotTiming::AnimationNotify) return false;
	return QueueShot(*Action);
}

bool UBowWeaponComponent::QueueShot(const FHunterActionRow& Action)
{
	AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
	if (!Hunter || !bHasCommittedShot || bShotQueued)
	{
		UE_LOG(LogHunterBow, Verbose, TEXT("Release ignored: committed=%d queued=%d"), bHasCommittedShot, bShotQueued);
		return false;
	}

	// 复制本招配置，在副本上解析本次射击参数。
	FBowShotSettings Settings = Action.BowShot;
	float Damage = Action.Damage;

	if (!Settings.ChargeLevels.IsEmpty())
	{
		const int32 LevelIndex = FMath::Clamp(CommittedShot.ChargeLevel - 1,0,Settings.ChargeLevels.Num() - 1);
		const FBowShotLevelSettings& Level = Settings.ChargeLevels[LevelIndex];
		Settings.ArrowCount = Level.ArrowCount;
		Settings.SpreadAngle = Level.SpreadAngle;
		Damage *= Level.DamageMultiplier;
	}

	if (!Settings.bEnabled || Settings.ArrowCount <= 0 || !FMath::IsFinite(Settings.InitialSpeed)
		|| Settings.InitialSpeed <= 0.f || !FMath::IsFinite(Settings.MaxTravelDistance)
		|| Settings.MaxTravelDistance <= 0.f || !FMath::IsFinite(Settings.SpreadAngle)
		|| Settings.SpreadAngle < 0.f || Settings.SpreadAngle > 180.f
		|| !FMath::IsFinite(Action.Damage) || Action.Damage < 0.f
		|| !FMath::IsFinite(Damage) || Damage < 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("Bow: invalid shot parameters."));
		return false;
	}

	USkeletalMeshComponent* SourceMesh = Settings.bAttachToHunterMesh ? Hunter->GetMesh() : Hunter->GetBowMesh();
	if (!SourceMesh || !Settings.ArrowMesh || Settings.LaunchSocket.IsNone()
		|| !SourceMesh->DoesSocketExist(Settings.LaunchSocket)
		|| Settings.HeldRelativeTransform.ContainsNaN() || Settings.ArrowVisualTransform.ContainsNaN()) return false;
	FPendingBowShot Shot;
	Shot.Settings = Settings;
	Shot.Damage = Damage;
	// 释放时 PlayAction 已采样瞄点。播放放箭前摇期间转镜头，曲射等招式仍落向原先选中的位置。
	Shot.TargetPoint = CommittedShot.TargetPoint;
    // 通知出箭的直接攻击允许在前摇修瞄。松手平射、曲射和集中锁定沿用已提交的目标。
    const bool bDragon = Settings.FocusStage == EBowFocusStage::Dragon || Settings.ArrowKind == EBowArrowKind::DragonPiercer;
    if (bDragon)
    {
        Shot.TargetPoint = SourceMesh->GetSocketLocation(Settings.LaunchSocket)
            + Hunter->GetActorForwardVector() * Settings.MaxTravelDistance;
        const auto* Definition = Hunter->GetWeaponDefinition();
        FVector AimPoint;
        if (Hunter->IsAimRequested() && Definition && Hunter->TryGetAimTargetPoint(Definition->AimTraceDistance, AimPoint))
            Shot.TargetPoint = AimPoint;
    }
    else if (Settings.ShotTiming == EBowShotTiming::AnimationNotify && Hunter->IsAimRequested()
        && !bShotUsesReleasedAim && Settings.ArrowKind != EBowArrowKind::ArcRain
        && Settings.FocusStage == EBowFocusStage::None)
    {
        FVector NotifyAim;
        const auto* Definition = Hunter->GetWeaponDefinition();
        if (Definition && Hunter->TryGetAimTargetPoint(Definition->AimTraceDistance, NotifyAim))
            Shot.TargetPoint = NotifyAim;
    }
	Shot.ChargeLevel = CommittedShot.ChargeLevel;
	Shot.SourceMesh = SourceMesh;
	if (FlightAimYaw.IsSet())
	{
		const auto* Anim = Cast<UHunterAnimInstance>(Hunter->GetMesh()->GetAnimInstance());
		if (Anim) Shot.FlightShotDirection = Anim->GetFlightShotDirection();
		if (Shot.FlightShotDirection.IsNearlyZero())
			Shot.FlightShotDirection = FRotator(0.f, FlightAimYaw.GetValue(), 0.f).Vector();
	}
	if (Settings.FocusStage == EBowFocusStage::Gather)
	{
		Shot.FocusLocks = FocusLocks;
		Shot.FocusVolleyId = FocusVolleyId;
	}
	else if (Settings.FocusStage == EBowFocusStage::Dragon)
	{
		Shot.FocusPins = FocusPins;
		Shot.FocusLocks = FocusLocks;
	}
	// 先标记消耗，同一动作的重复通知不能再创建一批箭。
	bShotQueued = true;
	PendingShots.Add(MoveTemp(Shot));
	ChainChargeLevel = CommittedShot.ChargeLevel;
    bAdvanceNextDraw = Action.BowShot.bAdvanceNextDraw;
	ClearHeldArrow();
	return true;
}

void UBowWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (DrawIntro.IsValid())
    {
        auto* Hunter = CastChecked<AHunterCharacter>(GetOwner());
        if (!Hunter->GetDesiredMoveDirection().IsNearlyZero())
        {
            StopDrawIntro();
        }
    }
    UpdateFocusAction(DeltaTime);
	TrickArrowGauge = FMath::Min(3.f, TrickArrowGauge + DeltaTime / FMath::Max(.1f, GaugeRechargeSeconds));
	// 人物和弓的骨骼已更新；先同步弓，再读取箭的最终发射位置。
	UpdateBowWaistAim();
	UpdateDrawAlignment(DeltaTime);
	TArray<FPendingBowShot> ShotsToLaunch;
	Swap(ShotsToLaunch, PendingShots);
	for (const FPendingBowShot& Shot : ShotsToLaunch) LaunchShot(Shot);
}

void UBowWeaponComponent::UpdateDrawAlignment(float DeltaSeconds)
{
	AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
	USkeletalMeshComponent* Bow = Hunter ? Hunter->GetBowMesh() : nullptr;
	USkeletalMeshComponent* Body = Hunter ? Hunter->GetMesh() : nullptr;
	const UHunterWeaponDefinition* Definition = Hunter ? Hunter->GetWeaponDefinition() : nullptr;
	const FHunterActionRow* Action = Hunter ? Hunter->GetCurrentActionData() : nullptr;
	if (!Body || !Bow || !Definition || Bow->GetAttachParent() != Body || Bow->GetAttachSocketName() != TEXT("l_wep"))
	{
		DrawAlignmentAlpha = 0.f;
		return;
	}
	const bool bAlign = bChargeActive && HeldArrowVisual && Action && Action->BowShot.bAttachToHunterMesh;
    if (HeldArrowVisual && HeldArrowVisual->GetAttachParent() && Action && !Action->BowShot.ArrowRestSocket.IsNone())
    {
        const FBowShotSettings& Settings = Action->BowShot;
        const USceneComponent* Parent = HeldArrowVisual->GetAttachParent();
        const FVector Nock = (Settings.HeldRelativeTransform * Parent->GetSocketTransform(Settings.LaunchSocket)).GetLocation();
        const FVector Rest = Body->GetSocketLocation(Settings.ArrowRestSocket);
        const FVector Shaft = (Rest - Nock).GetSafeNormal();
        if (!Shaft.IsNearlyZero())
            HeldArrowVisual->SetWorldTransform(Settings.ArrowVisualTransform * FTransform(Shaft.Rotation(), Nock));
    }
    if (!bAlign && DrawAlignmentAlpha == 0.f) return;
	DrawAlignmentAlpha = FMath::FInterpConstantTo(DrawAlignmentAlpha, bAlign ? 1.f : 0.f, DeltaSeconds, 8.f);
	const FQuat HandRotation = Body->GetSocketQuaternion(Bow->GetAttachSocketName()) * Definition->BowHandTransform.GetRotation();
	const FName NockSocket = bAlign ? Action->BowShot.LaunchSocket : FName(TEXT("r_wep"));
	const FTransform Nock = Body->GetSocketTransform(NockSocket);
	const FVector Direction = (Bow->GetComponentLocation() - Nock.GetLocation()).GetSafeNormal();
	if (Direction.IsNearlyZero()) return;
	// 弓的局部 Y 朝向出箭方向，Z 沿弓臂。以两只手实际的位置确定弓面。
	const FVector Up = FMath::Abs(Direction.Z) < .99f ? FVector::UpVector : Hunter->GetActorForwardVector();
	const FQuat DrawRotation = FRotationMatrix::MakeFromYZ(Direction, Up).ToQuat();
	Bow->SetWorldRotation(FQuat::Slerp(HandRotation, DrawRotation, DrawAlignmentAlpha));
	if (bAlign && Action->BowShot.ArrowRestSocket.IsNone())
	{
		const FBowShotSettings& Shot = Action->BowShot;
		const FTransform ReleaseFrame = Shot.HeldRelativeTransform * Nock;
		const FTransform DrawFrame(Direction.Rotation(), ReleaseFrame.GetLocation(), ReleaseFrame.GetScale3D());
		FTransform ArrowPose;
		ArrowPose.Blend(Shot.ArrowVisualTransform * ReleaseFrame, Shot.ArrowVisualTransform * DrawFrame, DrawAlignmentAlpha);
		HeldArrowVisual->SetWorldTransform(ArrowPose);
	}
}

void UBowWeaponComponent::RestoreBowWaistAim()
{
	if (USkeletalMeshComponent* Bow = WaistAdjustedBow.Get())
	{
		// 若已改成手部挂接，旧的共同原点偏移不适用于新插槽。
		AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
		if (Hunter && Bow->GetAttachParent() == Hunter->GetMesh() && Bow->GetAttachSocketName().IsNone())
		{
			Bow->SetRelativeTransform(BowBaseRelativeTransform);
		}
	}
	WaistAdjustedBow.Reset();
}

bool UBowWeaponComponent::GetFlightAim(FRotator& OutFacing, FRotator& OutAim) const
{
	if (!FlightAimYaw.IsSet()) return false;
	const auto* Hunter = CastChecked<AHunterCharacter>(GetOwner());
	OutFacing = FRotator(0.f, FlightAimYaw.GetValue(), 0.f);
	OutAim = FRotator::ZeroRotator;
	const auto* Action = Hunter->GetCurrentActionData();
	const auto* Definition = Hunter->GetWeaponDefinition();
	if (!Action || !Definition || !Hunter->IsAimRequested()) return true;
	FVector Point;
	if (!Hunter->TryGetAimTargetPoint(Definition->AimTraceDistance, Point)) return true;
	const auto& Settings = Action->BowShot;
	const auto* Source = Settings.bAttachToHunterMesh ? Hunter->GetMesh() : Hunter->GetBowMesh();
	if (!Source) return true;
	const FVector Origin = Hunter->GetMesh()->DoesSocketExist(Settings.ArrowRestSocket)
		? Hunter->GetMesh()->GetSocketLocation(Settings.ArrowRestSocket)
		: (Settings.HeldRelativeTransform * Source->GetSocketTransform(Settings.LaunchSocket)).GetLocation();
	const FVector Local = OutFacing.UnrotateVector(Point - Origin);
	if (Local.IsNearlyZero()) return true;
	const FRotator Aim = Local.Rotation();
	OutAim = FRotator(FMath::Clamp(Aim.Pitch, -35.f, 25.f), FMath::Clamp(Aim.Yaw, -40.f, 40.f), 0.f);
	return true;
}

void UBowWeaponComponent::UpdateBowWaistAim()
{
	AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
	USkeletalMeshComponent* Body = Hunter ? Hunter->GetMesh() : nullptr;
	USkeletalMeshComponent* Bow = Hunter ? Hunter->GetBowMesh() : nullptr;
	UHunterAnimInstance* Anim = Body ? Cast<UHunterAnimInstance>(Body->GetAnimInstance()) : nullptr;
	// 手部Socket挂接会自行跟随脊柱，不再叠加共同原点补偿。
	if (!Body || !Bow || !Anim || Bow->GetAttachParent() != Body
		|| !Bow->GetAttachSocketName().IsNone()
		|| Body->GetBoneIndex(Anim->GetWaistAimBone()) == INDEX_NONE)
	{
		RestoreBowWaistAim();
		return;
	}
	const FQuat Rotation = Anim->GetWaistAimRotation().Quaternion();
	if (Rotation.IsIdentity())
	{
		RestoreBowWaistAim();
		return;
	}
	if (WaistAdjustedBow.Get() != Bow)
	{
		RestoreBowWaistAim();
		WaistAdjustedBow = Bow;
		BowBaseRelativeTransform = Bow->GetRelativeTransform();
	}
	// 单根骨骼只改变旋转时，其自身位置不变，可直接作为旋转中心。
	const FVector Pivot = Body->GetSocketTransform(Anim->GetWaistAimBone(), RTS_Component).GetLocation();
	FTransform Adjusted = BowBaseRelativeTransform;
	Adjusted.SetLocation(Pivot + Rotation.RotateVector(BowBaseRelativeTransform.GetLocation() - Pivot));
	Adjusted.SetRotation(Rotation * BowBaseRelativeTransform.GetRotation());
	Bow->SetRelativeTransform(Adjusted);
}

void UBowWeaponComponent::LaunchShot(const FPendingBowShot& Shot)
{
	AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
	USkeletalMeshComponent* SourceMesh = Shot.SourceMesh.Get();
	if (!Hunter || !SourceMesh || !GetWorld() || !Shot.Settings.ArrowMesh
		|| !SourceMesh->DoesSocketExist(Shot.Settings.LaunchSocket)) return;
	const FTransform LaunchTransform = Shot.Settings.HeldRelativeTransform
		* SourceMesh->GetSocketTransform(Shot.Settings.LaunchSocket);
	const bool bUseRest = !Shot.Settings.ArrowRestSocket.IsNone() && Hunter->GetMesh()->DoesSocketExist(Shot.Settings.ArrowRestSocket);
    const FVector LaunchLocation = bUseRest ? Hunter->GetMesh()->GetSocketLocation(Shot.Settings.ArrowRestSocket) : LaunchTransform.GetLocation();
	const EBowArrowKind Kind = Shot.Settings.ArrowKind;
	const bool bRegular = Kind == EBowArrowKind::Normal && Shot.Settings.FocusStage == EBowFocusStage::None;
	const bool bTracer = bRegular && bTracerReady;
	const EBowCoating Coating = bRegular && !bTracer && CoatingShotsRemaining > 0 ? LoadedCoating : EBowCoating::None;
	const float Range = Shot.Settings.MaxTravelDistance * (Coating == EBowCoating::CloseRange ? .60f : Coating == EBowCoating::Pierce ? 1.15f : 1.f);
	const bool bDragon = Shot.Settings.FocusStage == EBowFocusStage::Dragon || Kind == EBowArrowKind::DragonPiercer;
	const FVector Offset = bDragon && !Hunter->IsAimRequested()
		? Hunter->GetActorForwardVector() * Range
		: (Shot.TargetPoint - LaunchLocation).GetClampedToMaxSize(Range);
    FVector Forward = Shot.FlightShotDirection.IsNearlyZero() ? Offset.GetSafeNormal() : Shot.FlightShotDirection;
    float Speed = Shot.Settings.InitialSpeed;
    float FlightLimit = Range;
    const float Gravity = -GetWorld()->GetGravityZ();
    const bool bArc = Shot.Settings.ArcHeight > 0.f && Gravity > UE_SMALL_NUMBER;
    if (bArc)
    {
        const float Rise = FMath::Max(0., Offset.Z) + Shot.Settings.ArcHeight;
        const float UpSpeed = FMath::Sqrt(2.f * Gravity * Rise);
        const float FlightTime = UpSpeed / Gravity + FMath::Sqrt(2.f * (Rise - Offset.Z) / Gravity);
        const FVector Velocity(Offset.X / FlightTime, Offset.Y / FlightTime, UpSpeed);
        Forward = Velocity.GetSafeNormal();
        Speed = Velocity.Size();
        FlightLimit = Offset.Size2D() + Rise + (Rise - Offset.Z) + 50.f;
    }
    FTransform FlyingVisual = Shot.Settings.ArrowVisualTransform;
    if (bUseRest)
    {
        const float DrawLength = FVector::Distance(LaunchTransform.GetLocation(), LaunchLocation);
        FlyingVisual.AddToTranslation(FVector(-DrawLength, 0.f, 0.f));
    }
	if (LaunchFocusShot(Shot, LaunchLocation, FlyingVisual)) return;
	if (Forward.IsNearlyZero()) return;
	// 散布轴与中心方向正交，避免上下瞄准时扇形歪斜。
	const FVector SpreadAxis = Forward.Rotation().Quaternion().GetUpVector();
    const FVector Side = FVector::CrossProduct(SpreadAxis, Forward);
	FActorSpawnParameters Params;
	Params.Owner = Hunter;
	Params.Instigator = Hunter;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const int32 Count = bTracer ? 1 : Shot.Settings.ArrowCount;
	bool bLaunched = false;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Lane = Count > 1 ? float(Index) / (Count - 1) - .5f : 0.f;
		const float Angle = Lane * Shot.Settings.SpreadAngle;
		const FVector Origin = LaunchLocation + Side * (Lane * Shot.Settings.VolleyWidth);
		FVector Direction = Forward.RotateAngleAxis(Angle, SpreadAxis);
        // 两箭平射原本分落准心两侧。两箭从各自的箭台偏移处汇向同一瞄点。
        if (Shot.FlightShotDirection.IsNearlyZero() && bRegular && Shot.Settings.bAdvanceNextDraw && Count == 2 && !bArc)
            Direction = (Shot.TargetPoint - Origin).GetSafeNormal();
		float ArrowSpeed = Speed;
		float ArrowRange = FlightLimit;
		if (bArc && Kind == EBowArrowKind::ArcRain && Index > 0)
		{
			const float Azimuth = 2.f * UE_PI * (Index - 1) / FMath::Max(1, Count - 1);
			const FVector FootprintOffset(FMath::Cos(Azimuth), FMath::Sin(Azimuth), 0.f);
			const FVector Destination = (LaunchLocation + Offset + FootprintOffset * (55.f + 28.f * Shot.ChargeLevel)) - Origin;
			const float Rise = FMath::Max(0., Destination.Z) + Shot.Settings.ArcHeight;
			const float Up = FMath::Sqrt(2.f * Gravity * Rise);
			const float Time = Up / Gravity + FMath::Sqrt(2.f * (Rise - Destination.Z) / Gravity);
			const FVector Velocity(Destination.X / Time, Destination.Y / Time, Up);
			Direction = Velocity.GetSafeNormal();
			ArrowSpeed = Velocity.Size();
			ArrowRange = Destination.Size2D() + 2.f * Rise - Destination.Z + 100.f;
		}
		ABowProjectile* Arrow = GetWorld()->SpawnActor<ABowProjectile>(
			ABowProjectile::StaticClass(), Origin, Direction.Rotation(), Params);
		if (!Arrow) continue;
		Arrow->SetArrowVisual(Shot.Settings.ArrowMesh.Get(), FlyingVisual);
		if (bTracer || Kind == EBowArrowKind::ArcRain) Arrow->SetEmbedding(bTracer);
		if (Kind == EBowArrowKind::DragonPiercer)
			Arrow->EnablePiercing(6);
		else if (Coating == EBowCoating::Pierce)
			Arrow->EnablePiercing(4, 35.f);
		if (Kind == EBowArrowKind::DragonPiercer || Kind == EBowArrowKind::ThousandDragons) Arrow->EnableEmbeddedDetonation();
		if (bRegular && !bTracer && ActiveTracer.IsValid() && ActiveTracer->CanFocusDetonate())
		{
			const FVector ToMark = ActiveTracer->GetActorLocation() - Origin;
			if (ToMark.SizeSquared() <= FMath::Square(ArrowRange) &&
				FVector::DotProduct(Direction, ToMark.GetSafeNormal()) >= FMath::Cos(FMath::DegreesToRadians(32.f)))
				Arrow->GuideTowards(ActiveTracer.Get());
		}
		Arrow->OnFirstDirectHit.BindWeakLambda(this, [this]() { TrickArrowGauge = FMath::Min(3.f, TrickArrowGauge + .04f); });
		const float Damage = Shot.Damage * (Coating == EBowCoating::CloseRange ? 1.3f : 1.f);
		Arrow->InitializeShot(Direction, ArrowSpeed, Damage, ArrowRange, bArc);
		if (!Arrow->IsActorBeingDestroyed())
		{
			bLaunched = true;
			if (bTracer)
			{
				if (ActiveTracer.IsValid()) ActiveTracer->Destroy();
				ActiveTracer = Arrow;
			}
		}
		UE_LOG(LogHunterBow, Verbose, TEXT("%s release %s, origin=%s direction=%s speed=%.0f blocked=%d"),
			*Hunter->GetActiveActionName().ToString(), *Shot.Settings.ArrowRestSocket.ToString(),
			*Origin.ToCompactString(), *Direction.ToCompactString(), Speed, Arrow->IsActorBeingDestroyed());
	}
	if (bLaunched && bTracer) bTracerReady = false;
	else if (bLaunched && Coating != EBowCoating::None && --CoatingShotsRemaining == 0) LoadedCoating = EBowCoating::None;
}

void UBowWeaponComponent::CommitShot(const FVector& InTargetPoint, int32 InChargeLevel)
{
	CommittedShot.ChargeLevel = InChargeLevel;
	CommittedShot.TargetPoint = InTargetPoint;
	bHasCommittedShot = true;
}

void UBowWeaponComponent::ClearCommittedShot()
{
	bHasCommittedShot = false;
	CommittedShot = FCommittedBowShot{};
}

bool UBowWeaponComponent::GetActionAimTarget(FVector& OutTargetPoint) const
{
	if (!bHasCommittedShot || bShotQueued) return false;
	OutTargetPoint = CommittedShot.TargetPoint;
	return true;
}

void UBowWeaponComponent::PrepareChargeResult(const FHunterActionRow& ChargeAction, double ChargeDuration)
{
	// 按事件发生时的时间补更新，避免读取上一帧的旧等级。
	UpdateChargeProgress(ChargeAction, ChargeDuration);
	PendingChargeLevel = ChargeLevel;
    const auto* Hunter = Cast<AHunterCharacter>(GetOwner());
    bPendingReleasedAim = Hunter && !Hunter->IsCombatInputHeld(ChargeAction.ChargeSettings.HoldInput);
    // 同一次拉弓从拔弓动画转入持续姿态时，还要带上当前等级已经蓄的时间。
    const auto& Times = ChargeAction.BowShot.ChargeLevelTimes;
    const double StartThreshold = Times.IsValidIndex(ChargeStartLevel - 2) ? Times[ChargeStartLevel - 2] : 0.;
    const double ReachedThreshold = Times.IsValidIndex(ChargeLevel - 2) ? Times[ChargeLevel - 2] : 0.;
    PendingChargeRemainder = FMath::Max(0., ChargeTimeOffset + ChargeDuration + StartThreshold - ReachedThreshold);
}

int32 UBowWeaponComponent::ResolveShotChargeLevel(const FBowShotSettings& Settings, int32 PreviousShotLevel, int32 ReleasedChargeLevel) const
{
	const int32 MaxLevel = FMath::Max(1, MaxChargeLevel);
	// 主动蓄力释放时，优先使用这次蓄力的结果。
	if (ReleasedChargeLevel > 0)
	{
		return FMath::Clamp(ReleasedChargeLevel, 1, MaxLevel);
	}
	// 没有上一箭可继承时，任何衔接规则都从一级开始。
	if (PreviousShotLevel <= 0)
	{
		return 1;
	}
	const int32 PreviousLevel = FMath::Clamp(PreviousShotLevel, 1, MaxLevel);
	switch (Settings.ChargeRule)
	{
	case EBowShotChargeRule::Inherit:
		return PreviousLevel;

	case EBowShotChargeRule::Increase:
		return PreviousLevel < MaxLevel ? PreviousLevel + 1 : MaxLevel;

	case EBowShotChargeRule::IncreaseOrReset:
		return PreviousLevel < MaxLevel ? PreviousLevel + 1 : 1;

	case EBowShotChargeRule::Reset:
	default:
		return 1;
	}
}

int32 UBowWeaponComponent::CalculateChargeLevel(const FHunterActionRow& ChargeAction, double ChargeDuration) const
{
	const int32 MaxLevel = FMath::Max(1, MaxChargeLevel);
	int32 Level = FMath::Clamp(ChargeStartLevel,1,MaxLevel);
	const TArray<float>& Times = ChargeAction.BowShot.ChargeLevelTimes;
	double RemainingDuration = ChargeTimeOffset + FMath::Max(0.0, ChargeDuration);
	for (int32 Index = Level - 1; Index < Times.Num() && Level < MaxLevel; ++Index)
	{
		const double PreviousThreshold = Index > 0 ? Times[Index - 1] : 0.0;
		const double RequiredDuration = Times[Index] - PreviousThreshold;
		if (RemainingDuration < RequiredDuration)
		{
			break;
		}
		RemainingDuration -= RequiredDuration;
		++Level;
	}
	return Level;
}

void UBowWeaponComponent::SetChargeState(int32 NewLevel, bool bNewCharging)
{
	NewLevel = FMath::Clamp(NewLevel,0, FMath::Max(1, MaxChargeLevel));
	if (ChargeLevel == NewLevel && bChargeActive == bNewCharging)
	{
		return;
	}
	const int32 OldLevel = ChargeLevel;
	ChargeLevel = NewLevel;
	bChargeActive = bNewCharging;
	OnChargeStateChanged.Broadcast(OldLevel,ChargeLevel,bChargeActive);
}

void UBowWeaponComponent::UpdateChargeProgress(const FHunterActionRow& ChargeAction, double ChargeDuration)
{
	const int32 NewLevel = CalculateChargeLevel(ChargeAction, ChargeDuration);
	SetChargeState(NewLevel, true);
}

void UBowWeaponComponent::StopDrawIntro()
{
	if (UAnimMontage* Intro = DrawIntro.Get())
    {
        if (auto* Hunter = Cast<AHunterCharacter>(GetOwner()))
            if (auto* Anim = Hunter->GetMesh()->GetAnimInstance()) Anim->Montage_Stop(.06f, Intro);
        DrawIntro.Reset();
    }
}

void UBowWeaponComponent::OnChargeEnded()
{
    StopDrawIntro();
    SetChargeState(ChargeLevel, false);
}


