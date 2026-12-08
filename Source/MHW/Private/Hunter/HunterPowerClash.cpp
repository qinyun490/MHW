#include "Hunter/HunterCharacter.h"
#include "Em160.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/Skeleton.h"
#include "Camera/CameraTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Hunter/HunterWeaponDefinition.h"
#include "Hunter/Weapons/ChargeBladeWeaponComponent.h"

namespace
{
    const FName Entry(TEXT("Entry"));
    const FName Hold(TEXT("Hold"));
    const FName Push(TEXT("Push"));
    const FName Brace(TEXT("Brace"));
    const FName Drive(TEXT("Drive"));
    const FName Win(TEXT("Win"));
    const FName Lose(TEXT("Lose"));

    bool CanPlayClash(const ACharacter& Character, const UAnimMontage* Montage)
    {
        if (!Montage || !Character.GetMesh()->GetAnimInstance() || !Montage->GetSkeleton() ||
            !Montage->GetSkeleton()->IsCompatibleMesh(Character.GetMesh()->GetSkeletalMeshAsset())) return false;
        for (const FName Phase : {Entry, Hold, Push, Brace, Drive, Win, Lose})
        {
            const int32 Index = Montage->GetSectionIndex(Phase);
            if (Index == INDEX_NONE || Montage->GetSectionLength(Index) <= UE_KINDA_SMALL_NUMBER) return false;
        }
        return true;
    }
}

bool AHunterCharacter::FindClashPlacement(const AEm160& Monster, FTransform& Target, FTransform& MonsterTarget) const
{
    const FVector Feet = GetCharacterMovement()->GetActorFeetLocation();
    const FVector MonsterFeet = Monster.GetCharacterMovement()->GetActorFeetLocation();
    const float AttackYaw = Monster.GetActorRotation().Yaw;
    const float ContactYaw = (Feet - MonsterFeet).Rotation().Yaw - ClashHunterOffset.Rotation().Yaw;
    const FRotator Facing(0.f, FMath::FixedTurn(AttackYaw, ContactYaw, 25.f), 0.f);
    const FVector AuthoredOffset = Facing.RotateVector(ClashHunterOffset);
    FVector Correction = Feet - (MonsterFeet + AuthoredOffset);
    Correction.Z = 0.f;
    if (Correction.SizeSquared2D() > FMath::Square(600.f)) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PowerClashPlacement), false, this);
    Query.AddIgnoredActor(&Monster);
    auto Place = [&](const ACharacter& Actor, const FVector& Base, float Yaw, FTransform& Out)
    {
        FHitResult Floor;
        const FVector Up(0.f, 0.f, 150.f);
        if (!GetWorld()->LineTraceSingleByChannel(Floor, Base + Up, Base - Up, ECC_Pawn, Query)
            || !Actor.GetCharacterMovement()->IsWalkable(Floor)
            || FMath::Abs(Floor.ImpactPoint.Z - Actor.GetCharacterMovement()->GetActorFeetLocation().Z) > 100.f) return false;
        const UCapsuleComponent* Capsule = Actor.GetCapsuleComponent();
        const FVector Destination = Floor.ImpactPoint + FVector::UpVector * (Capsule->GetScaledCapsuleHalfHeight() + 2.f);
        if (GetWorld()->SweepTestByChannel(Actor.GetActorLocation(), Destination, FQuat::Identity, Capsule->GetCollisionObjectType(),
            FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius()-1.f, Capsule->GetScaledCapsuleHalfHeight()-1.f),
            Query, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()))) return false;
        Out = FTransform(FRotator(0.f, Yaw, 0.f), Destination);
        return true;
    };
    // Keep the recorded shield-to-chain offset while the monster closes most of the gap.
    const FVector PairOrigin = MonsterFeet + Correction * 0.65f;
    return Place(Monster, PairOrigin, Facing.Yaw, MonsterTarget)
        && Place(*this, PairOrigin + AuthoredOffset, Facing.Yaw + ClashHunterYaw, Target);
}

bool AHunterCharacter::TryStartPowerClash(const FAttackHitRequest& Request, const FAttackHitResolution& Resolution)
{
    AEm160* Monster = Cast<AEm160>(Request.Attacker.Get());
    UChargeBladeWeaponComponent* Blade = Cast<UChargeBladeWeaponComponent>(CurrentWeaponLogic);
    if (!HasAuthority() || !Monster || Request.EffectCauser.Get() != Monster || Request.DamageStage != EAttackDamageStage::Base
        || !Blade || !GetCharacterMovement()->IsMovingOnGround()) return false;

    if (GuardedOpponent.Get() != Monster)
    {
        GuardedOpponent = Monster;
        ClashGuardPoints = 0;
    }
    const int32 Threshold = FMath::Max(1, ClashGuardThreshold);
    ClashGuardPoints = FMath::Min(Threshold, ClashGuardPoints + (Resolution.bPerfect ? 2 : 1));
    if (ClashGuardPoints < Threshold || !Monster->CanPowerClash(*this, Request)) return false;

    FTransform Placement, MonsterPlacement;
    if (!CanPlayClash(*this, HunterClashMontage) || !CanPlayClash(*Monster, ArkveldClashMontage)
        || !FindClashPlacement(*Monster, Placement, MonsterPlacement) || !Monster->BeginPowerClash(*this, *ArkveldClashMontage, 1.f)) return false;

    ClashOpponent = Monster;
    ClashEntryStart = GetActorTransform();
    ClashEntryTarget = Placement;
    ClashMonsterStart = Monster->GetActorTransform();
    ClashMonsterTarget = MonsterPlacement;
    ClashReturnPitch = FMath::Clamp(FRotator::NormalizeAxis(GetControlRotation().Pitch), -25.f, 10.f);
    PowerClashPhase = Entry;
    RefreshActionBlock();
    UAnimInstance* Anim = GetMesh()->GetAnimInstance();
    if (Anim->Montage_Play(HunterClashMontage) <= 0.f)
    {
        CancelPowerClash();
        return false;
    }
    ClashGuardPoints = 0;
    // 斧招的防御窗口也能进入角力。双人动画由持盾的手接触锁刃。
    if (Blade->GetWeaponForm() == EChargeBladeForm::Axe)
    {
        Blade->HandleActionEvent(TEXT("盾斧.事件.切换剑盾"));
        BlendChargeBladeAttachments(false);
        RefreshChargeBladePose();
    }
    bClashAddedIgnore = !GetCapsuleComponent()->GetMoveIgnoreActors().Contains(Monster);
    bClashAddedMonsterIgnore = !Monster->GetCapsuleComponent()->GetMoveIgnoreActors().Contains(this);
    GetCapsuleComponent()->IgnoreActorWhenMoving(Monster, true);
    Monster->GetCapsuleComponent()->IgnoreActorWhenMoving(this, true);
    FOnMontageBlendingOutStarted BlendOut;
    BlendOut.BindUObject(this, &AHunterCharacter::OnHunterClashBlendOut);
    Anim->Montage_SetBlendingOutDelegate(BlendOut, HunterClashMontage);
    FOnMontageEnded End;
    End.BindUObject(this, &AHunterCharacter::OnHunterClashEnded);
    Anim->Montage_SetEndDelegate(End, HunterClashMontage);
    return true;
}

void AHunterCharacter::CommitClashPush()
{
    UAnimInstance* HunterAnim = GetMesh()->GetAnimInstance();
    if (!HunterAnim || HunterAnim->Montage_GetCurrentSection(HunterClashMontage) != Hold || !ClashOpponent.IsValid()) return;
    UAnimInstance* MonsterAnim = ClashOpponent->GetMesh()->GetAnimInstance();
    if (!MonsterAnim || !MonsterAnim->Montage_IsPlaying(ArkveldClashMontage)) return;
    HunterAnim->Montage_JumpToSection(Push, HunterClashMontage);
    MonsterAnim->Montage_JumpToSection(Push, ArkveldClashMontage);
    PowerClashPhase = Push;
}

void AHunterCharacter::UpdatePowerClash()
{
    UAnimInstance* Anim = GetMesh()->GetAnimInstance();
    AEm160* Monster = ClashOpponent.Get();
    if (!Monster || !Monster->IsPowerClashing() || !Anim || !Monster->GetMesh()->GetAnimInstance())
    {
        CancelPowerClash();
        return;
    }
    if (PowerClashPhase == Entry)
    {
        float StartTime, EndTime;
        HunterClashMontage->GetSectionStartAndEndTime(HunterClashMontage->GetSectionIndex(Entry), StartTime, EndTime);
        const float Alpha = FMath::Clamp((Anim->Montage_GetPosition(HunterClashMontage) - StartTime) /
            FMath::Min(0.65f, EndTime - StartTime), 0.f, 1.f);
        const float Blend = FMath::SmoothStep(0.f, 1.f, Alpha);
        auto Align = [Blend](ACharacter& Actor, const FTransform& From, const FTransform& To)
        {
            if (To.GetLocation().Equals(Actor.GetActorLocation(),.5f) && To.Rotator().Equals(Actor.GetActorRotation(),.1f)) return true;
            FHitResult Hit;
            Actor.SetActorLocationAndRotation(FMath::Lerp(From.GetLocation(), To.GetLocation(), Blend),
                FQuat::Slerp(From.GetRotation(), To.GetRotation(), Blend), true, &Hit);
            return !Hit.IsValidBlockingHit();
        };
        if (!Align(*Monster, ClashMonsterStart, ClashMonsterTarget) || !Align(*this, ClashEntryStart, ClashEntryTarget))
        {
            CancelPowerClash();
            return;
        }
    }
    const FName Section = Anim->Montage_GetCurrentSection(HunterClashMontage);
    if (!Section.IsNone()) PowerClashPhase = Section;
    if ((PowerClashPhase == Win || PowerClashPhase == Lose) && bUsePowerClashCamera && IsLocallyControlled() && Controller)
        Controller->SetControlRotation(FRotator(ClashReturnPitch, GetActorRotation().Yaw, 0.f));
}

void AHunterCharacter::OnHunterClashBlendOut(UAnimMontage* Montage, bool bInterrupted)
{
    if (Montage == HunterClashMontage && bInterrupted) CancelPowerClash();
}

void AHunterCharacter::OnHunterClashEnded(UAnimMontage* Montage, bool bInterrupted)
{
    if (Montage == HunterClashMontage)
        FinishPowerClash(bInterrupted);
}

void AHunterCharacter::CancelPowerClash()
{
    FinishPowerClash(true);
}

void AHunterCharacter::FinishPowerClash(bool bInterrupted)
{
    if (PowerClashPhase.IsNone()) return;
    const bool bWon = !bInterrupted && PowerClashPhase == Win;
    if (bUsePowerClashCamera && IsLocallyControlled() && Controller)
        Controller->SetControlRotation(FRotator(ClashReturnPitch, GetActorRotation().Yaw, 0.f));
    PowerClashPhase = NAME_None;
    AEm160* Monster = ClashOpponent.Get();
    ClashOpponent.Reset();
    if (Monster)
    {
        if (bClashAddedIgnore) GetCapsuleComponent()->IgnoreActorWhenMoving(Monster, false);
        if (bClashAddedMonsterIgnore) Monster->GetCapsuleComponent()->IgnoreActorWhenMoving(this, false);
        Monster->EndPowerClash(*this, bInterrupted);
    }
    if (bInterrupted)
    {
        if (UAnimInstance* Anim = GetMesh()->GetAnimInstance()) Anim->Montage_Stop(0.15f, HunterClashMontage);
    }
    if (!bEndingPlay) RefreshActionBlock();
    if (!bInterrupted && !bEndingPlay)
    {
        ResumeHeldGuardAfterRecoil();
        if (bWon) ClashCounterDeadline = GetWorld()->GetTimeSeconds() + 1.2;
    }
}

void AHunterCharacter::UpdatePowerClashCamera(float DeltaTime, FMinimalViewInfo& View)
{
    const AEm160* Monster = ClashOpponent.Get();
    const bool bFramePair = bUsePowerClashCamera && Monster && !PowerClashPhase.IsNone() && PowerClashPhase != Win && PowerClashPhase != Lose;
    ClashCameraWeight = FMath::FInterpConstantTo(ClashCameraWeight, bFramePair ? 1.f : 0.f, DeltaTime, bFramePair ? 1.6f : 1.25f);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PowerClashCamera), false, this);
    Query.AddIgnoredActor(GuardedOpponent.Get());
    auto SafeEye = [&](const FVector& Pivot, const FVector& Eye) -> FVector
    {
        FHitResult Wall;
        return GetWorld()->SweepSingleByChannel(Wall, Pivot, Eye, FQuat::Identity, ECC_Camera,
            FCollisionShape::MakeSphere(10.f), Query) && !Wall.bStartPenetrating ? Wall.Location : Eye;
    };
    if (bUsePowerClashCamera && Monster && (PowerClashPhase == Win || PowerClashPhase == Lose))
    {
        const UAnimInstance* Anim = GetMesh()->GetAnimInstance();
        float Start, End;
        HunterClashMontage->GetSectionStartAndEndTime(HunterClashMontage->GetSectionIndex(PowerClashPhase), Start, End);
        const float Remaining = End - Anim->Montage_GetPosition(HunterClashMontage);
        const float Wide = FMath::SmoothStep(0.f, 1.2f, Remaining);
        const FVector Hunter = GetActorLocation();
        const FVector Forward = GetActorForwardVector();
        const FVector Pivot = Hunter + Forward * 280.f + FVector::UpVector * 138.f;
        const FVector Eye = SafeEye(Hunter + FVector::UpVector * 48.f, Hunter - Forward * 1040.f + FVector::UpVector * 130.f);
        View.Location = FMath::Lerp(View.Location, Eye, Wide);
        View.Rotation = FQuat::Slerp(View.Rotation.Quaternion(), (Pivot-Eye).Rotation().Quaternion(), Wide).Rotator();
        View.FOV = FMath::Lerp(View.FOV, 72.f, Wide);
    }
    if (ClashCameraWeight <= 0.f) return;
    if (bFramePair)
    {
        const FVector Facing = ClashEntryTarget.GetRotation().GetForwardVector();
        const FVector Right = ClashEntryTarget.GetRotation().GetRightVector();
        const FVector Hunter = GetActorLocation();
        const FVector Shield = GetMesh()->GetSocketLocation(TEXT("CB_Shield_Hand"));
        const FVector Jaw = Monster->GetMesh()->GetSocketLocation(TEXT("Jaw"));
        ClashCameraPivot = FMath::Lerp(Shield, Jaw, .30f) + Facing * 48.f - FVector::UpVector * 12.f;
        ClashCameraLocation = Hunter - Facing * 275.f - Right * 440.f + FVector::UpVector * 64.f;
    }
    const float Alpha = FMath::SmoothStep(0.f, 1.f, ClashCameraWeight);
    const FVector Desired = FMath::Lerp(View.Location, ClashCameraLocation, Alpha);
    View.Location = SafeEye(ClashCameraPivot, Desired);
    const FQuat Rotation = (ClashCameraPivot - View.Location).Rotation().Quaternion();
    View.Rotation = FQuat::Slerp(View.Rotation.Quaternion(), Rotation, Alpha).Rotator();
    View.FOV = FMath::Lerp(View.FOV, 55.f, Alpha);
}

FText AHunterCharacter::GetPowerClashPrompt() const
{
    if (PowerClashPhase == Entry) return NSLOCTEXT("PowerClash", "Entry", "角力 · 架盾");
    if (PowerClashPhase == Hold) return NSLOCTEXT("PowerClash", "Press", "角力 · 按攻击键顶回");
    if (PowerClashPhase == Push || PowerClashPhase == Brace || PowerClashPhase == Drive) return NSLOCTEXT("PowerClash", "Push", "角力 · 顶回");
    if (PowerClashPhase == Win) return NSLOCTEXT("PowerClash", "Win", "角力成功 · 推开锁刃龙");
    if (PowerClashPhase == Lose) return NSLOCTEXT("PowerClash", "Lose", "角力失衡");
    if (GetWorld()->GetTimeSeconds() <= ClashCounterDeadline) return NSLOCTEXT("PowerClash", "Counter", "主攻击 · 属性回填斧强化斩");
    return FText::GetEmpty();
}
