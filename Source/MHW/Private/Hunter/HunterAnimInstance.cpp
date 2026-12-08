#include "Hunter/HunterAnimInstance.h"
#include "Hunter/HunterCharacter.h"
#include "Hunter/Weapons/BowWeaponComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "Animation/BlendSpace.h"
#include "Animation/Skeleton.h"
#include "Animation/AnimNode_StateMachine.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"

void UHunterAnimInstance::Montage_Advance(float DeltaSeconds)
{
    Super::Montage_Advance(DeltaSeconds);
    AHunterCharacter* Hunter = Cast<AHunterCharacter>(TryGetPawnOwner());
    if (!Hunter || GetSkelMeshComponent() != Hunter->GetMesh() || GetRootMotionMontageInstance()) return;
    const FAnimMontageInstance* Action = GetMontageInstanceForID(Hunter->GetActionMontageInstanceId());
    if (Action && Action->Montage && !Action->Montage->HasRootMotion() && Action->IsPlaying() && !Action->IsStopped()
        && Action->GetPosition() != Action->GetPreviousPosition())
    {
        Hunter->ApplyInPlaceActionWarp(*Action, DeltaSeconds);
    }
}

void UHunterAnimInstance::NativeInitializeAnimation()
{
    Super::NativeInitializeAnimation();
    bHasSampleHeading = false;
    PreviousTurnYaw.Reset();
    LocomotionBlendX = 0.f;
    bFocusInputHeldLastUpdate = false;
    PreviousFocusYaw.Reset();
    FocusTurnYawRate = 0.f;
    bPlayingFocusTurn = false;
    bPlayFocusTransition = false;
    FocusTransitionAnimation = nullptr;
    FocusTransitionTime = 0.f;
}

void UHunterAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	AHunterCharacter* Hunter = Cast<AHunterCharacter>(TryGetPawnOwner());
    bEnterWeaponStart = bEnterWeaponLoopDirectly = bFinishWeaponStart = bEnterWeaponStop = bReturnFromWeaponLoop = false;
    bRunPivotActive = Hunter && Hunter->IsRunPivotActive();
    bExitPivotToRun = false;
    bExitPivotToIdle = !bRunPivotActive;
	if (!Hunter)
	{
		bUseFocusLocomotion = false;
        bFocusInputHeldLastUpdate = false;
        PreviousFocusYaw.Reset();
        FocusTurnYawRate = 0.f;
        bPlayingFocusTurn = false;
        bPlayFocusTransition = false;
        FocusTransitionAnimation = nullptr;
        FocusTransitionTime = 0.f;
        WeaponPose = EHunterWeaponPose::Normal;
        LocomotionAnimations = {};
        WeaponStartAnimation = nullptr;
        WeaponStopAnimation = nullptr;
        bMoving = false;
		WaistAimPitch = 0.f;
		FlightUpperBodyYaw = 0.f;
		FlightShotDirection = FVector::ZeroVector;
		WaistAimRotation = FRotator::ZeroRotator;
		WeaponCarryState = EHunterWeaponCarryState::Drawn;
		GroundSpeed = 0.f;
		MovementDirection = 0.f;
        LocomotionBlendX = 0.f;
        PreviousTurnYaw.Reset();
        VelocityMoveAngle = 0.f;
        bHasSampleHeading = false;
		bIsFalling = false;
		bHasAcceleration = false;
		bHasMoveInput = false;
		DesiredMoveAngle = 0.f;
		StartMoveAngle = 0.f;
		StartDirection = EHunterStartDirection::Forward;
		HeadLookRotation = FRotator::ZeroRotator;
		return;
	}
	
	FRotator TargetHeadRotation = FRotator::ZeroRotator;
	if (Hunter->GetController())
	{
		const FRotator View = Hunter->GetControlRotation();
		const float BodyYaw = Hunter->GetActorRotation().Yaw;
		const float YawDelta = FMath::FindDeltaAngleDegrees(BodyYaw, View.Yaw);
		
		const float FollowWeight = FMath::GetMappedRangeValueClamped(FVector2D(120.f, 165.f), FVector2D(1.f, 0.f), FMath::Abs(YawDelta));
		const float HeadYaw = FMath::Clamp(YawDelta, -45.f, 45.f) * FollowWeight;
		const float HeadPitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch), -20.f, 25.f) * FollowWeight;

		const FQuat BodyFrame = FRotator(0.f, BodyYaw, 0.f).Quaternion();
		const FQuat LocalOffset = FRotator(HeadPitch, HeadYaw, 0.f).Quaternion();
		TargetHeadRotation = (BodyFrame * LocalOffset * BodyFrame.Inverse()).Rotator();
	}

	HeadLookRotation = FMath::RInterpTo(HeadLookRotation, TargetHeadRotation, DeltaSeconds, 8.f);
	
    const bool bPreviouslyFocused = bUseFocusLocomotion;
    const auto PreviousIdle = LocomotionAnimations.Idle;
    const auto PreviousMovement = LocomotionAnimations.Movement;
	WeaponCarryState = Hunter->GetWeaponCarryState();
	bUseFocusLocomotion = Hunter->IsAimRequested();
    WeaponPose = Hunter->GetWeaponPose();
    LocomotionAnimations = Hunter->GetLocomotionSet(WeaponPose, bUseFocusLocomotion);
	float TargetPitch = 0.f;
	FVector AimTarget;
	USkeletalMeshComponent* Body = Hunter->GetMesh();
	FRotator FlightFacing = FRotator::ZeroRotator;
	FRotator FlightAim = FRotator::ZeroRotator;
	const auto* Bow = Cast<UBowWeaponComponent>(Hunter->GetEquippedWeaponLogic());
	const bool bFlightAim = Bow && Bow->GetFlightAim(FlightFacing, FlightAim)
		&& Body->GetBoneIndex(WaistAimBone) != INDEX_NONE;
	if (bFlightAim)
	{
		TargetPitch = FlightAim.Pitch;
	}
	else if (Hunter->CanUseWaistAim() && Body->GetBoneIndex(WaistAimBone) != INDEX_NONE
		&& Hunter->GetAimFacingTarget(AimTarget))
	{
		// 与身体使用同一个世界目标点；不再直接复制摄像机俯仰。
		const FVector Direction = AimTarget - Body->GetSocketLocation(WaistAimBone);
		TargetPitch = FMath::Clamp(Direction.Rotation().Pitch, -MaxWaistAimDown, MaxWaistAimUp);
	}
	WaistAimPitch = FMath::FInterpTo(WaistAimPitch, TargetPitch, DeltaSeconds, WaistAimInterpSpeed);
	FlightUpperBodyYaw = FMath::FInterpTo(FlightUpperBodyYaw, bFlightAim ? FlightAim.Yaw : 0.f,
		DeltaSeconds, WaistAimInterpSpeed);
	const FRotator Facing(0.f, bFlightAim ? FlightFacing.Yaw : Hunter->GetActorRotation().Yaw, 0.f);
	const FQuat Basis = Facing.Quaternion();
	const float Pitch = bFlightAim ? FMath::Clamp(WaistAimPitch, -35.f, 25.f) : WaistAimPitch;
	const FQuat Offset = FRotator(Pitch, FlightUpperBodyYaw, 0.f).Quaternion();
	const FQuat MeshSpaceBasis = Body->GetComponentQuat().Inverse() * Basis;
	WaistAimRotation = (MeshSpaceBasis * Offset * MeshSpaceBasis.Inverse()).Rotator();
	FlightShotDirection = bFlightAim ? Basis.RotateVector(Offset.GetForwardVector()) : FVector::ZeroVector;
	const FVector DesiredDirection = Hunter->GetDesiredMoveDirection();
    bHasMoveInput = Hunter->CanUseMovementInput() && !DesiredDirection.IsNearlyZero();
    bExitPivotToRun = !bRunPivotActive && bHasMoveInput;
    bExitPivotToIdle = !bRunPivotActive && !bHasMoveInput;
    const float FacingYaw = Hunter->GetActorRotation().Yaw;
    const float InputYaw = bHasMoveInput ? DesiredDirection.Rotation().Yaw : FacingYaw;
    DesiredMoveAngle = FMath::FindDeltaAngleDegrees(FacingYaw, InputYaw);
	StartMoveAngle = Hunter->GetStartMoveAngle();
	StartDirection = SelectStartDirection(StartMoveAngle);
    WeaponStartAnimation = LocomotionAnimations.ForwardStart;
    switch (StartDirection)
    {
    case EHunterStartDirection::Left:
        if (LocomotionAnimations.LeftStart) WeaponStartAnimation = LocomotionAnimations.LeftStart;
        break;
    case EHunterStartDirection::Right:
        if (LocomotionAnimations.RightStart) WeaponStartAnimation = LocomotionAnimations.RightStart;
        break;
    case EHunterStartDirection::Backward:
        if (LocomotionAnimations.BackwardStart) WeaponStartAnimation = LocomotionAnimations.BackwardStart;
        break;
    default:
        break;
    }
    if (!WeaponStartAnimation) WeaponStartAnimation = LocomotionAnimations.Idle;
    WeaponStopAnimation = LocomotionAnimations.Stop ? LocomotionAnimations.Stop : LocomotionAnimations.Idle;

	const UCharacterMovementComponent* Movement = Hunter->GetCharacterMovement();
	const FVector Velocity = Hunter->GetVelocity();
	const FVector HorizontalVelocity(Velocity.X, Velocity.Y, 0.f);

	GroundSpeed = HorizontalVelocity.Size();
    bMoving = GroundSpeed > 1.f;
	bIsFalling = Movement->IsFalling();

	bHasAcceleration = Movement->GetCurrentAcceleration().SizeSquared2D() > 1.f;

    const bool bFreeGroundMovement = Movement->IsMovingOnGround() &&
        !Hunter->IsPlayingRootMotion() && !Movement->HasRootMotionSources();
    UpdateMovementDirection(FacingYaw, InputYaw, HorizontalVelocity, bHasMoveInput && bFreeGroundMovement, DeltaSeconds);
    UpdateLocomotionBlendX(*Hunter, FacingYaw, bFreeGroundMovement, DeltaSeconds);

    const bool bFreeDrawnPose = bFreeGroundMovement && WeaponCarryState == EHunterWeaponCarryState::Drawn &&
        Hunter->GetController() && !Hunter->IsDead() && Hunter->CanUseMovementInput() &&
        !Hunter->IsActionPlaying() && !IsAnyMontagePlaying();
    const bool bFreeStandingPose = bFreeDrawnPose && WeaponPose == EHunterWeaponPose::Normal && !bHasMoveInput && !bMoving;
    UpdateStationaryFocusTransition(*Hunter, bFreeStandingPose, DeltaSeconds);
    UpdateStationaryFocusTurn(*Hunter, FacingYaw, bFreeStandingPose && !Movement->bJustTeleported, DeltaSeconds);

    if (bPreviouslyFocused != bUseFocusLocomotion && FocusPoseBlendTime > 0.f && CurrentSkeleton &&
        bFreeDrawnPose)
    {
        const bool bAssetChanged = bMoving
            ? PreviousMovement && LocomotionAnimations.Movement && PreviousMovement != LocomotionAnimations.Movement
            : PreviousIdle && LocomotionAnimations.Idle && PreviousIdle != LocomotionAnimations.Idle;
        if (bAssetChanged)
        {
            const FName SlotGroup = CurrentSkeleton->GetSlotGroupName(FAnimSlotGroup::DefaultSlotName);
            RequestSlotGroupInertialization(SlotGroup, FocusPoseBlendTime);
        }
    }

    if (WeaponCarryState == EHunterWeaponCarryState::Drawn && bFreeGroundMovement)
    {
        const bool bFreeStride = !bUseFocusLocomotion && WeaponPose == EHunterWeaponPose::Normal && !Hunter->IsActionPlaying();
        const bool bHasStart = WeaponStartAnimation && WeaponStartAnimation != LocomotionAnimations.Idle;
        bEnterWeaponStart = bHasMoveInput && bFreeStride && bHasStart;
        bEnterWeaponLoopDirectly = bHasMoveInput && !bEnterWeaponStart;
        bEnterWeaponStop = !bHasMoveInput && bFreeStride && LocomotionAnimations.Stop;
        bReturnFromWeaponLoop = !bHasMoveInput && !bMoving && !bEnterWeaponStop;
        const int32 MachineIndex = GetStateMachineIndex(TEXT("地面移动"));
        if (bHasMoveInput && MachineIndex != INDEX_NONE && GetCurrentStateName(MachineIndex) == TEXT("起步"))
        {
            const FAnimNode_StateMachine* Machine = GetStateMachineInstance(MachineIndex);
            bFinishWeaponStart = !bFreeStride || (Machine &&
                GetRelevantAnimTimeRemaining(MachineIndex, Machine->GetCurrentState()) <= 0.12f);
        }
    }
}

void UHunterAnimInstance::UpdateStationaryFocusTransition(const AHunterCharacter& Hunter, bool bCanPlay, float DeltaSeconds)
{
    // 每帧记录实际按键，避免起身、拔刀或结束格挡时把早已按住的集中键再算作一次按下。
    const bool bHeld = Hunter.IsCombatInputHeld(EHunterCombatInput::Aim);
    const bool bInputChanged = bHeld != bFocusInputHeldLastUpdate;
    bFocusInputHeldLastUpdate = bHeld;
    // 这一帧由转步分支重新决定能否继续采样。同一个播放器也可立即接退出集中。
    if (bPlayingFocusTurn) bPlayFocusTransition = false;
    if (!bCanPlay || bHeld != bUseFocusLocomotion)
    {
        // 保留当前样本，供蓝图在切回移动姿态时混出。
        bPlayFocusTransition = false;
        return;
    }
    if (!bInputChanged && !bPlayFocusTransition) return;

    UAnimSequence* Clip = Hunter.GetStationaryFocusTransition(bHeld);
    if (!Clip || Clip->GetPlayLength() <= 0.f || Clip->RateScale <= 0.f)
    {
        bPlayFocusTransition = false;
        return;
    }
    if (bInputChanged)
    {
        float StartTime = 0.f;
        if (bPlayFocusTransition && FocusTransitionAnimation == Hunter.GetStationaryFocusTransition(!bHeld))
        {
            // 一半时反向，就从相反动作的一半接回；仅轻点时几乎立即回到普通待机。
            const float Progress = FMath::Clamp(FocusTransitionTime / FocusTransitionAnimation->GetPlayLength(), 0.f, 1.f);
            StartTime = (1.f - Progress) * Clip->GetPlayLength();
        }
        FocusTransitionAnimation = Clip;
        FocusTransitionTime = StartTime;
    }
    else if (FocusTransitionAnimation == Clip)
    {
        FocusTransitionTime = FMath::Min(Clip->GetPlayLength(), FocusTransitionTime + FMath::Max(DeltaSeconds, 0.f) * Clip->RateScale);
    }
    else
    {
        // 形态或武器已换，旧片段不能盖住新姿态。
        bPlayFocusTransition = false;
        return;
    }
    bPlayFocusTransition = FocusTransitionTime < Clip->GetPlayLength();
}

void UHunterAnimInstance::UpdateStationaryFocusTurn(const AHunterCharacter& Hunter, float FacingYaw, bool bCanPlay, float DeltaSeconds)
{
    const bool bWasTurning = bPlayingFocusTurn;
    bPlayingFocusTurn = false;
    if (!bCanPlay || !bUseFocusLocomotion || bPlayFocusTransition || DeltaSeconds <= UE_SMALL_NUMBER)
    {
        PreviousFocusYaw.Reset();
        FocusTurnYawRate = 0.f;
        return;
    }

    const float DeltaYaw = FMath::FindDeltaAngleDegrees(PreviousFocusYaw.Get(FacingYaw), FacingYaw);
    PreviousFocusYaw = FacingYaw;
    // 用身体实际转过的角来带动脚步。迟滞与短时平滑可避免摇杆轻微抖动反复触发。
    const float Alpha = 1.f - FMath::Exp(-DeltaSeconds / 0.055f);
    FocusTurnYawRate = FMath::Lerp(FocusTurnYawRate, DeltaYaw / DeltaSeconds, Alpha);
    const float YawSpeed = FMath::Abs(FocusTurnYawRate);
    if (YawSpeed < (bWasTurning ? 10.f : 24.f)) return;

    float CycleDegrees = 0.f;
    UAnimSequence* Turn = Hunter.GetStationaryFocusTurn(FocusTurnYawRate > 0.f, CycleDegrees);
    if (!Turn || Turn->GetPlayLength() <= UE_SMALL_NUMBER || CycleDegrees < 1.f) return;

    const bool bChangedDirection = bWasTurning && FocusTransitionAnimation != Turn;
    if (!bWasTurning || bChangedDirection) FocusTransitionTime = 0.f;
    if (bChangedDirection && CurrentSkeleton && FocusPoseBlendTime > 0.f)
    {
        RequestSlotGroupInertialization(CurrentSkeleton->GetSlotGroupName(FAnimSlotGroup::DefaultSlotName), FocusPoseBlendTime);
    }
    // 例如转过 45°，剑盾可完成一次调整；斧的一轮包含整圈的多次换脚。
    const float PlaybackRate = FMath::Clamp(YawSpeed * Turn->GetPlayLength() / CycleDegrees, 0.55f, 2.6f);
    FocusTransitionTime = FMath::Fmod(FocusTransitionTime + DeltaSeconds * PlaybackRate, Turn->GetPlayLength());
    FocusTransitionAnimation = Turn;
    bPlayingFocusTurn = true;
    bPlayFocusTransition = true;
}

void UHunterAnimInstance::UpdateMovementDirection(float FacingYaw, float InputYaw, const FVector& HorizontalVelocity,
    bool bFollowMoveInput, float DeltaSeconds)
{
    if (!bMoving)
    {
        VelocityMoveAngle = 0.f;
        MovementDirection = 0.f;
        bHasSampleHeading = false;
        return;
    }

    const float VelocityYaw = HorizontalVelocity.Rotation().Yaw;
    VelocityMoveAngle = FMath::FindDeltaAngleDegrees(FacingYaw, VelocityYaw);
    if (!bFollowMoveInput)
    {
        // 松键后仍可能有速度；此时用真实滑行方向，绝不会凭空变成向前走。
        SampleWorldYaw = VelocityYaw;
    }
    else
    {
        // 在世界空间沿最短弧跟随输入；身体自己转过的角度不再被二次平滑。
        const float FromYaw = bHasSampleHeading ? SampleWorldYaw : VelocityYaw;
        const float Error = FMath::FindDeltaAngleDegrees(FromYaw, InputYaw);
        const float MaxStep = MoveDirectionDegreesPerSecond * FMath::Max(DeltaSeconds, 0.f);
        SampleWorldYaw = MoveDirectionDegreesPerSecond > 0.f
            ? FMath::UnwindDegrees(FromYaw + FMath::Clamp(Error, -MaxStep, MaxStep))
            : InputYaw;
    }
    bHasSampleHeading = true;
    MovementDirection = FMath::FindDeltaAngleDegrees(FacingYaw, SampleWorldYaw);
}

void UHunterAnimInstance::UpdateLocomotionBlendX(const AHunterCharacter& Hunter, float FacingYaw,
    bool bFreeGroundMovement, float DeltaSeconds)
{
    UBlendSpace* TurnSpace = WeaponCarryState == EHunterWeaponCarryState::Sheathed
        ? Hunter.GetSheathedTurnBlendSpace() : LocomotionAnimations.TurnMovement.Get();
    if (!TurnSpace || bUseFocusLocomotion ||
        !bFreeGroundMovement || Hunter.IsActionPlaying() || !Hunter.GetCharacterMovement()->bOrientRotationToMovement)
    {
        // 与 LocomotionAnimations.Movement 配对：原有移动资产的横轴始终使用角度。
        PreviousTurnYaw.Reset();
        LocomotionBlendX = MovementDirection;
        return;
    }

    LocomotionAnimations.Movement = TurnSpace;
    float TurnRate = 0.f;
    if (!PreviousTurnYaw.IsSet())
    {
        // 上一帧可能用的是以度为单位的移动资产，切换后的横轴从直行开始。
        LocomotionBlendX = 0.f;
    }
    else if (DeltaSeconds > UE_SMALL_NUMBER && !Hunter.GetCharacterMovement()->bJustTeleported)
    {
        TurnRate = FMath::FindDeltaAngleDegrees(PreviousTurnYaw.GetValue(), FacingYaw) / DeltaSeconds;
    }
    PreviousTurnYaw = FacingYaw;

    float Target = 0.f;
    if (bMoving && bHasMoveInput)
    {
        // 实际转速维持绕圈姿势；剩余权重用输入夹角预判即将发生的转弯。
        const float RateWeight = FMath::Clamp(TurnRate / FullTurnRateDegreesPerSecond, -1.f, 1.f);
        const float Intent = FMath::Clamp(DesiredMoveAngle / FullTurnAngle, -1.f, 1.f);
        const float SpeedWeight = FMath::Clamp(GroundSpeed / FullTurnSpeed, 0.f, 1.f);
        if (WeaponCarryState == EHunterWeaponCarryState::Drawn)
        {
            // 快转镜头只改变移动意图；持武转步跟随身体已经发生的转动。
            const float WalkingWeight = FMath::Clamp(GroundSpeed / FMath::Max(1.f, Hunter.GetCharacterMovement()->MaxWalkSpeed), 0.f, 1.f);
            Target = RateWeight * WalkingWeight;
        }
        else
        {
            Target = (RateWeight + (1.f - FMath::Abs(RateWeight)) * Intent) * SpeedWeight;
        }
    }
    if (bMoving)
    {
        FMath::ExponentialSmoothingApprox(LocomotionBlendX, Target, DeltaSeconds, TurnSmoothingTime);
    }
    else
    {
        LocomotionBlendX = 0.f;
    }
}

EHunterStartDirection UHunterAnimInstance::SelectStartDirection(float Angle)
{
	const float AbsAngle = FMath::Abs(Angle);

	if (AbsAngle <= 45.f)
	{
		return EHunterStartDirection::Forward;
	}

	if (AbsAngle >= 135.f)
	{
		return EHunterStartDirection::Backward;
	}

	return Angle > 0.f ? EHunterStartDirection::Right : EHunterStartDirection::Left;
}


