#include "Combat/Animation/Em160AnimInstance.h"
#include "Em160.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

void UEm160AnimInstance::NativeInitializeAnimation()
{
    Super::NativeInitializeAnimation();
    HeadLookAlpha = LookYaw = LookPitch = PelvisDrop = 0.f;
    HeadLookTargetWorld = PelvisOffsetComponent = FVector::ZeroVector;
    FootPlacements.Reset();
}

void UEm160AnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
    Super::NativeUpdateAnimation(DeltaSeconds);

    AEm160* Monster = Cast<AEm160>(TryGetPawnOwner());
    USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
    if (!IsValid(Monster) || !Mesh || !GetWorld())
    {
        HeadLookAlpha = 0.f;
        FootPlacements.Reset();
        PelvisOffsetComponent = FVector::ZeroVector;
        PelvisDrop = 0.f;
        return;
    }
    const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.1f);
    const float Speed = FMath::Max(InterpSpeed, 0.1f);
    const auto Blend = [Dt, Speed](float Current, float Desired)
    {
        return FMath::FInterpTo(Current, Desired, Dt, Speed);
    };
    const auto CurveWeight = [this](FName Name)
    {
        return Name.IsNone() ? 1.f : 1.f - FMath::Clamp(GetCurveValue(Name), 0.f, 1.f);
    };
    const EMonsterState State = Monster->MonsterState ? Monster->MonsterState->GetState() : EMonsterState::Dead;
    const bool bStateAllows = State == EMonsterState::Idle || State == EMonsterState::Combat || State == EMonsterState::Searching;
    const bool bAction = Monster->IsActionInProgress();
    const AAIController* AI = Cast<AAIController>(Monster->GetController());
    const UBlackboardComponent* BB = AI ? AI->GetBlackboardComponent() : nullptr;
    AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor"))) : nullptr;

    float DesiredHeadAlpha = 0.f;
    if (bEnableHeadLook && bStateAllows && (!bAction || bHeadLookDuringActions)
        && IsValid(Target) && Target != Monster && Mesh->GetBoneIndex(HeadBone) != INDEX_NONE)
    {
        FVector Aim = Target->GetActorLocation();
        if (const ACharacter* Character = Cast<ACharacter>(Target);
            Character && Character->GetMesh() && !TargetSocket.IsNone() && Character->GetMesh()->DoesSocketExist(TargetSocket))
            Aim = Character->GetMesh()->GetSocketLocation(TargetSocket);
        Aim += TargetOffsetWorld;
        const FVector Head = Mesh->GetSocketLocation(HeadBone);
        const FVector Direction = Aim - Head;
        if (Direction.SizeSquared() > 1.f && Direction.SizeSquared() <= FMath::Square(FMath::Max(MaxLookDistance, 1.f)))
        {
            const FRotator Relative = Monster->GetActorQuat().UnrotateVector(Direction).Rotation();
            LookYaw = Blend(LookYaw, FMath::Clamp(FRotator::NormalizeAxis(Relative.Yaw), -MaxLookYaw, MaxLookYaw));
            LookPitch = Blend(LookPitch, FMath::Clamp(FRotator::NormalizeAxis(Relative.Pitch), -MaxLookPitch, MaxLookPitch));
            HeadLookTargetWorld = Head + Monster->GetActorQuat().RotateVector(FRotator(LookPitch, LookYaw, 0.f).Vector()) * 1000.f;
            DesiredHeadAlpha = CurveWeight(DisableHeadLookCurve);
        }
    }
    HeadLookAlpha = Blend(HeadLookAlpha, DesiredHeadAlpha);

    UCharacterMovementComponent* Movement = Monster->GetCharacterMovement();
    const bool bGroundAllowed = bEnableFootIK && bStateAllows && (!bAction || bFootIKDuringActions)
        && Movement && Movement->IsMovingOnGround();
    const float GroundWeight = bGroundAllowed ? CurveWeight(DisableFootIKCurve) : 0.f;
    FootPlacements.SetNum(FootProbes.Num());
    const float FloorZ = Monster->GetActorLocation().Z - Monster->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    float DesiredPelvisDrop = 0.f;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(MonsterFootGround), false, Monster);
    if (IsValid(Target)) Params.AddIgnoredActor(Target);

    for (int32 Index = 0; Index < FootProbes.Num(); ++Index)
    {
        const FMonsterFootProbe& Probe = FootProbes[Index];
        FMonsterFootPlacement& Output = FootPlacements[Index];
        Output.bGroundFound = false;
        if (Mesh->GetBoneIndex(Probe.FootBone) == INDEX_NONE)
        {
            Output.Alpha = 0.f;
            continue;
        }
        const FVector Foot = Mesh->GetSocketLocation(Probe.FootBone);
        float Plant = 0.f;
        if (!Probe.PlantCurve.IsNone()) Plant = FMath::Clamp(GetCurveValue(Probe.PlantCurve), 0.f, 1.f);
        else if (Monster->GetVelocity().Size2D() <= StationarySpeed && !IsAnyMontagePlaying()) Plant = 1.f;
        float DesiredAlpha = 0.f;
        if (GroundWeight * Plant > KINDA_SMALL_NUMBER)
        {
            const FVector Start(Foot.X, Foot.Y, FloorZ + FMath::Max(TraceUp, 1.f));
            const FVector End(Foot.X, Foot.Y, FloorZ - FMath::Max(TraceDown, 1.f));
            FHitResult Hit;
            const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, GroundChannel, Params);
            if (bDrawGroundDebug) DrawDebugLine(GetWorld(), Start, End, bHit ? FColor::Green : FColor::Red, false, 0.f);
            const float HeightDelta = Hit.ImpactPoint.Z - FloorZ;
            if (bHit && !Hit.bStartPenetrating && Movement->IsWalkable(Hit) && FMath::Abs(HeightDelta) <= FMath::Max(MaxFootAdjustment, 1.f))
            {
                FVector Desired = Hit.ImpactPoint + FVector(0.f, 0.f, FMath::Max(Probe.SoleHeight, 0.f));
                Output.TargetWorld.X = Desired.X;
                Output.TargetWorld.Y = Desired.Y;
                Output.TargetWorld.Z = Output.Alpha <= KINDA_SMALL_NUMBER ? Desired.Z : Blend(Output.TargetWorld.Z, Desired.Z);
                Output.GroundNormalWorld = FMath::VInterpTo(Output.GroundNormalWorld, Hit.ImpactNormal, Dt, Speed).GetSafeNormal();
                const FQuat MeshRotation = Mesh->GetComponentQuat();
                const FQuat TiltWorld = FQuat::FindBetweenNormals(FVector::UpVector, Output.GroundNormalWorld);
                Output.GroundTiltComponent = (MeshRotation.Inverse() * TiltWorld * MeshRotation).Rotator();
                Output.bGroundFound = true;
                DesiredAlpha = GroundWeight * Plant;
                DesiredPelvisDrop = FMath::Min(DesiredPelvisDrop, HeightDelta * DesiredAlpha);
            }
        }
        Output.Alpha = Blend(Output.Alpha, DesiredAlpha);
    }
    PelvisDrop = Blend(PelvisDrop, FMath::Clamp(DesiredPelvisDrop, -FMath::Max(MaxPelvisDrop, 0.f), 0.f));
    PelvisOffsetComponent = Mesh->GetComponentTransform().InverseTransformVector(FVector(0.f, 0.f, PelvisDrop));
}
