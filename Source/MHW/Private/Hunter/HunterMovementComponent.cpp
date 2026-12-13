#include "Hunter/HunterMovementComponent.h"
#include "Hunter/HunterCharacter.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Combat/Components/MonsterPartComponent.h"

void UHunterMovementComponent::BeginWoundApproach(UMonsterPartComponent& Parts, FName PartId, int32 MontageInstanceId, float StrikeTime)
{
    WoundAnchor.Reset();
    WoundTarget = &Parts;
    WoundPart = PartId;
    WoundMontageId = MontageInstanceId;
    WoundStrikeTime = StrikeTime;
}

void UHunterMovementComponent::BeginWoundApproach(AActor& Target, const FVector& Point, int32 MontageInstanceId, float StrikeTime)
{
    WoundTarget.Reset();
    WoundAnchor = &Target;
    LocalWoundPoint = Target.GetActorTransform().InverseTransformPosition(Point);
    WoundMontageId = MontageInstanceId;
    WoundStrikeTime = StrikeTime;
}

void UHunterMovementComponent::EndWoundApproach()
{
    if (bDrivingWoundApproach && IsMovingOnGround())
    {
        Velocity.X = 0.;
        Velocity.Y = 0.;
    }
    bDrivingWoundApproach = false;
    WoundTarget.Reset();
    WoundAnchor.Reset();
    WoundMontageId = INDEX_NONE;
}

bool UHunterMovementComponent::GetWoundApproachTarget(FVector& OutPoint) const
{
    if (const AActor* Anchor = WoundAnchor.Get())
    {
        OutPoint = Anchor->GetActorTransform().TransformPosition(LocalWoundPoint);
        return true;
    }
    const UMonsterPartComponent* Parts = WoundTarget.Get();
    return Parts && Parts->GetRecordedWoundLocation(WoundPart, OutPoint);
}

void UHunterMovementComponent::BeginHitRoll(FAnimMontageInstance& Instance, const FVector& Away, float Distance)
{
    EndHitRoll();
    const UAnimMontage* Montage = Instance.Montage.Get();
    const int32 Impact = Montage ? Montage->GetSectionIndex(TEXT("Impact")) : INDEX_NONE;
    if (Impact == INDEX_NONE) return;
    Instance.PushDisableRootMotion();
    RollDuration = Montage->GetSectionLength(Impact);
    if (RollDuration <= UE_SMALL_NUMBER || Distance <= 0.f) return;
    RollInstanceId = Instance.GetInstanceID();
    RollDirection = Away.GetSafeNormal2D();
    RollFacingYaw = RollDirection.Rotation().Yaw;
    RollDistance = Distance;
    RollElapsed = 0.f;
}

void UHunterMovementComponent::EndHitRoll()
{
    if (RollInstanceId == INDEX_NONE) return;
    RollInstanceId = INDEX_NONE;
    Velocity.X = Velocity.Y = 0.;
}

void UHunterMovementComponent::HandleImpact(const FHitResult& Hit, float TimeSlice, const FVector& MoveDelta)
{
    if (RollInstanceId != INDEX_NONE && !IsWalkable(Hit) && FVector::DotProduct(Hit.Normal, RollDirection) < -0.1)
        EndHitRoll();
    Super::HandleImpact(Hit, TimeSlice, MoveDelta);
}

void UHunterMovementComponent::ApplyRootMotionToVelocity(float DeltaSeconds)
{
    if (RollInstanceId != INDEX_NONE)
    {
        UAnimInstance* Anim = CharacterOwner->GetMesh()->GetAnimInstance();
        const FAnimMontageInstance* Playing = Anim ? Anim->GetMontageInstanceForID(RollInstanceId) : nullptr;
        if (!Playing || Playing->IsStopped() || RollElapsed >= RollDuration)
        {
            EndHitRoll();
            return;
        }
        if (DeltaSeconds <= UE_SMALL_NUMBER) return;
        // 按第一个片段的时长积分减速曲线。每个物理子步只走本段增量，不补偿被墙挡掉的距离。
        const float Before = RollElapsed / RollDuration;
        RollElapsed = FMath::Min(RollDuration, RollElapsed + DeltaSeconds *
            FMath::Max(0.f, Playing->GetPlayRate() * Playing->Montage->RateScale));
        const float After = RollElapsed / RollDuration;
        const float Step = RollDistance * (After - Before) * (2.f - Before - After);
        Velocity.X = RollDirection.X * Step / DeltaSeconds;
        Velocity.Y = RollDirection.Y * Step / DeltaSeconds;
        FRotator Facing = UpdatedComponent->GetComponentRotation();
        Facing.Yaw = FMath::FixedTurn(Facing.Yaw, RollFacingYaw, 600.f * DeltaSeconds);
        MoveUpdatedComponent(FVector::ZeroVector, Facing, true);
        return;
    }
    if (WoundMontageId == INDEX_NONE)
    {
        Super::ApplyRootMotionToVelocity(DeltaSeconds);
        return;
    }
    AHunterCharacter* Hunter = CastChecked<AHunterCharacter>(CharacterOwner);
    UAnimInstance* Anim = Hunter->GetMesh()->GetAnimInstance();
    const FAnimMontageInstance* Playing = Anim ? Anim->GetMontageInstanceForID(WoundMontageId) : nullptr;
    const FHunterActionRow* Row = Hunter->GetCurrentActionData();
    FVector Wound;
    if (!Row || !Playing || !Playing->IsPlaying() || Playing->IsStopped() || Hunter->GetActionMontageInstanceId() != WoundMontageId ||
        !IsMovingOnGround() || !GetWoundApproachTarget(Wound))
    {
        EndWoundApproach();
        Super::ApplyRootMotionToVelocity(DeltaSeconds);
        return;
    }
    Super::ApplyRootMotionToVelocity(DeltaSeconds);
    if (DeltaSeconds <= UE_SMALL_NUMBER) return;

    const FVector ToWound = Wound - UpdatedComponent->GetComponentLocation();
    const double Distance = ToWound.Size2D();
    if (ToWound.SizeSquared() > FMath::Square(Row->WoundApproachRange))
    {
        EndWoundApproach();
        return;
    }
    const FVector Direction = ToWound.GetSafeNormal2D();
    if (!Direction.IsNearlyZero())
    {
        FRotator Facing = UpdatedComponent->GetComponentRotation();
        Facing.Yaw = FMath::FixedTurn(Facing.Yaw, Direction.Rotation().Yaw, 720.f * DeltaSeconds);
        MoveUpdatedComponent(FVector::ZeroVector, Facing, true);
    }

    // 蒙太奇本身有前冲，只补足原始根位移碰不到伤口的那部分。近距离压缩步幅，避免冲过目标。
    const float Position = Playing->GetPosition();
    const float PlayRate = Playing->GetPlayRate() * Playing->Montage->RateScale;
    const double Gap = FMath::Max(0., Distance - Row->WoundStrikeDistance);
    double Speed = 0.;
    if (Position < WoundStrikeTime && Gap > 0. && PlayRate > UE_SMALL_NUMBER)
    {
        const float TimeLeft = FMath::Max((WoundStrikeTime - Position) / PlayRate, DeltaSeconds);
        double NaturalStep = 0.;
        double NaturalTravel = 0.;
        if (HasAnimRootMotion())
        {
            NaturalStep = Velocity.Size2D() * DeltaSeconds;
            const FTransform Remaining = Playing->Montage->ExtractRootMotionFromTrackRange(Position, WoundStrikeTime, FAnimExtractContext());
            NaturalTravel = Hunter->GetMesh()->ConvertLocalRootMotionToWorld(Remaining).GetTranslation().Size2D() + NaturalStep;
        }
        const double StepScale = NaturalTravel > UE_SMALL_NUMBER ? FMath::Min(1., Gap / NaturalTravel) : 1.;
        const double ExtraSpeed = FMath::Max(0., Gap - NaturalTravel) / TimeLeft;
        Speed = FMath::Min3(Gap / DeltaSeconds, NaturalStep * StepScale / DeltaSeconds + ExtraSpeed, 1350.);
    }
    Velocity.X = Direction.X * Speed;
    Velocity.Y = Direction.Y * Speed;
    bDrivingWoundApproach = true;
    // PhysWalking 随后以该速度执行带碰撞的地面步进，保留台阶、地面和阻挡判定。
}

void UHunterMovementComponent::BeginAnimationFlight(UBlendSpace& Space, float Angle, int32 MontageInstanceId)
{
    EndAnimationFlight();
    TArray<FBlendSampleData> Samples;
    int32 Triangle = INDEX_NONE;
    Space.GetSamplesFromBlendInput(FVector(Angle, 0, 0), Samples, Triangle, true);
    for (const FBlendSampleData& Sample : Samples)
    {
        UAnimSequence* Clip = Space.GetBlendSample(Sample.SampleDataIndex).Animation;
        if (!Clip || Sample.GetClampedWeight() <= ZERO_ANIMWEIGHT_THRESH) continue;
        const FVector Start = Clip->ExtractRootTrackTransform(FAnimExtractContext(0.), nullptr).GetLocation();
        const FVector End = Clip->ExtractRootTrackTransform(FAnimExtractContext(double(Clip->GetPlayLength())), nullptr).GetLocation();
        FlightSamples.Add({Clip, Start, (End - Start).GetSafeNormal2D(), Sample.GetClampedWeight()});
    }
    if (FlightSamples.IsEmpty()) return;
    FlightMontageId = MontageInstanceId;
    SetMovementMode(MOVE_Falling);
}

void UHunterMovementComponent::EndAnimationFlight()
{
    FlightSamples.Reset();
    PreviousFlightOffset = FVector2D::ZeroVector;
    FlightMontageId = INDEX_NONE;
}

void UHunterMovementComponent::InterruptAnimationFlight()
{
    if (FlightMontageId == INDEX_NONE) return;
    // 蒙太奇中断时撤掉它带来的上冲和平移，已有的下落速度交给重力继续。
    Velocity = FVector(0., 0., FMath::Min(0., Velocity.Z));
    if (UAnimInstance* Anim = CharacterOwner->GetMesh()->GetAnimInstance())
    {
        if (FAnimMontageInstance* Instance = Anim->GetMontageInstanceForID(FlightMontageId))
        {
            Instance->PushDisableRootMotion();
        }
    }
    EndAnimationFlight();
}

void UHunterMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
    if (PreviousMovementMode == MOVE_Falling && !IsFalling()) EndAnimationFlight();
    Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
}

void UHunterMovementComponent::PhysFalling(float DeltaTime, int32 Iterations)
{
    if (FlightMontageId == INDEX_NONE)
    {
        Super::PhysFalling(DeltaTime, Iterations);
        return;
    }
    const AHunterCharacter* Hunter = CastChecked<AHunterCharacter>(CharacterOwner);
    UAnimInstance* Anim = Hunter->GetMesh()->GetAnimInstance();
    const FAnimMontageInstance* Playing = Anim ? Anim->GetMontageInstanceForID(FlightMontageId) : nullptr;
    const auto* Montage = Playing ? Playing->Montage.Get() : nullptr;
    const auto* Segment = Montage && !Montage->SlotAnimTracks.IsEmpty()
        ? Montage->SlotAnimTracks[0].AnimTrack.GetSegmentAtTime(Playing->GetPosition()) : nullptr;
    const UAnimSequenceBase* Reference = Segment ? Segment->GetAnimReference().Get() : nullptr;
    if (!Reference || Hunter->GetActionMontageInstanceId() != FlightMontageId || Reference->GetPlayLength() <= 0.f)
    {
        EndAnimationFlight();
        Super::PhysFalling(DeltaTime, Iterations);
        return;
    }
    if (DeltaTime < MIN_TICK_TIME) return;

    // 与姿势混合同相位。投影到每段自身的位移轴，再按摇杆朝向移动，斜飞也能保留步幅。
    const float Phase = Segment->ConvertTrackPosToAnimPos(Playing->GetPosition()) / Reference->GetPlayLength();
    FVector2D Offset = FVector2D::ZeroVector;
    for (const FFlightSample& Sample : FlightSamples)
    {
        const UAnimSequence* Clip = Sample.Clip.Get();
        if (!Clip) continue;
        const FAnimExtractContext Time(double(Phase) * Clip->GetPlayLength());
        const FVector Root = Clip->ExtractRootTrackTransform(Time, nullptr).GetLocation() - Sample.Origin;
        Offset += FVector2D(FVector::DotProduct(Root, Sample.HorizontalAxis), Root.Z) * Sample.Weight;
    }
    const FVector2D Step = Offset - PreviousFlightOffset;
    PreviousFlightOffset = Offset;
    const FVector Delta = Hunter->GetActionTravelDirection() * Step.X * Hunter->GetCurrentActionData()->TravelScale
        + FVector::UpVector * Step.Y;

    // 只扫本帧位移。撞墙后不追赶已被墙挡住的那段路程。
    const FVector Start = UpdatedComponent->GetComponentLocation();
    FHitResult Hit;
    SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), true, Hit);
    if (Hit.IsValidBlockingHit())
    {
        if (Step.Y < 0. && IsValidLandingSpot(UpdatedComponent->GetComponentLocation(), Hit))
        {
            Velocity = Delta / DeltaTime;
            ProcessLanded(Hit, DeltaTime * (1.f - Hit.Time), Iterations + 1);
            return;
        }
        HandleImpact(Hit, DeltaTime, Delta);
        if (!HasValidData() || !IsFalling()) return;
        SlideAlongSurface(Delta, 1.f - Hit.Time, Hit.Normal, Hit, true);
    }
    Velocity = (UpdatedComponent->GetComponentLocation() - Start) / DeltaTime;
}

FVector UHunterMovementComponent::ConstrainAnimRootMotionVelocity(const FVector& RootMotionVelocity, const FVector& CurrentVelocity) const
{
    FVector VelocityResult = Super::ConstrainAnimRootMotionVelocity(RootMotionVelocity, CurrentVelocity);
    const AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
    if (Hunter)
    {
        FVector Direction = Hunter->GetActionTravelDirection();
        float DistanceScale = 1.f;
        if (!Direction.IsNearlyZero()) DistanceScale = Hunter->GetCurrentActionData()->TravelScale;
        else if (IsMovingOnGround()) Direction = Hunter->GetFocusRollDirection();
        if (!Direction.IsNearlyZero())
        {
            const float Speed = VelocityResult.Size2D() * DistanceScale;
            VelocityResult.X = Direction.X * Speed;
            VelocityResult.Y = Direction.Y * Speed;
        }
    }
    return VelocityResult;
}

FRotator UHunterMovementComponent::GetDeltaRotation(float DeltaTime) const
{
    FRotator Delta = Super::GetDeltaRotation(DeltaTime);
    if (bOrientRotationToMovement && IsMovingOnGround() && Velocity.SizeSquared2D() > FMath::Square(100.f))
    {
        Delta.Yaw = FMath::Min(Delta.Yaw, GroundTurnRate * DeltaTime);
    }
    return Delta;
}

