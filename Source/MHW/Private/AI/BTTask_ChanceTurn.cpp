#include "AI/BTTask_ChanceTurn.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "AI/MonsterDecisionTypes.h"
#include "Em160.h"
#include "Animation/AnimMontage.h"
#include "MotionWarpingComponent.h"

UBTTask_ChanceTurn::UBTTask_ChanceTurn()
{
    NodeName = TEXT("Chance Turn To Target (Montage)");
    MaxDuration = 5.f;
}

bool UBTTask_ChanceTurn::IsConfigurationValid() const
{
    for (float Chance : {LeftChance, RightChance, BackChance, RetreatChance})
        if (!FMath::IsFinite(Chance) || Chance < 0.f || Chance > 1.f) return false;
    if (RetreatChance > 0.f && (!FMath::IsFinite(RetreatTriggerDistance)
        || RetreatTriggerDistance <= 0.f || !FMath::IsFinite(RetreatPlayRate) || RetreatPlayRate <= 0.f)) return false;
    return FMath::IsFinite(MinTurnAngle) && MinTurnAngle >= 0.f && MinTurnAngle <= 180.f
        && FMath::IsFinite(PlayRate) && PlayRate > 0.f
        && FMath::IsFinite(AngleTolerance) && AngleTolerance > 0.f && AngleTolerance < 45.f
        && FMath::IsFinite(MaxTargetDistance) && MaxTargetDistance > 0.f;
}

float UBTTask_ChanceTurn::GetStartChance(const AEm160& Monster, const AActor& Target) const
{
    const FVector Delta = Target.GetActorLocation() - Monster.GetActorLocation();
    if (Delta.SizeSquared2D() <= KINDA_SMALL_NUMBER || Delta.Size2D() > MaxTargetDistance) return 0.f;
    const float Angle = FMath::FindDeltaAngleDegrees(Monster.GetActorRotation().Yaw, Delta.Rotation().Yaw);
    const EMonsterTargetDirection Direction = MonsterDirection::FromAngle(Angle);
    if (Direction == EMonsterTargetDirection::Front)
        return Delta.Size2D() < RetreatTriggerDistance ? RetreatChance : 0.f;
    if (FMath::Abs(Angle) < FMath::Max(MinTurnAngle, AngleTolerance)) return 0.f;
    if (GuaranteedTurnDistance > 0.f && Delta.Size2D() > GuaranteedTurnDistance) return 1.f;
    if (Direction == EMonsterTargetDirection::Right) return RightChance;
    if (Direction == EMonsterTargetDirection::Left) return LeftChance;
    return BackChance;
}

EBTNodeResult::Type UBTTask_ChanceTurn::StartAdjustment()
{
    bRetreating = false;
    const FVector Delta = ActiveTarget->GetActorLocation() - ActiveMonster->GetActorLocation();
    const float Distance = Delta.Size2D();
    const float Angle = FMath::FindDeltaAngleDegrees(ActiveMonster->GetActorRotation().Yaw, Delta.Rotation().Yaw);
    if (MonsterDirection::FromAngle(Angle) == EMonsterTargetDirection::Front)
    {
        UAnimMontage* Retreat = ActiveMonster->MonsterState->SelectModeMontage(RetreatMontage.Get(), EnragedRetreatMontage.Get());
        if (!Retreat)
        {
            UE_LOG(LogTemp, Warning, TEXT("Turn: front retreat selected but RetreatMontage is missing."));
            return EBTNodeResult::Failed;
        }
        bRetreating = true;
        UE_LOG(LogTemp, Log, TEXT("Turn: front retreat, distance=%.1f, Montage=%s."),
            Distance, *GetNameSafe(Retreat));
        return PlayMovementMontage(Retreat, RetreatPlayRate)
            ? EBTNodeResult::InProgress : EBTNodeResult::Failed;
    }
    return StartTurn();
}

EBTNodeResult::Type UBTTask_ChanceTurn::StartTurn()
{
    AEm160* Monster = ActiveMonster.Get();
    const FVector Delta = ActiveTarget->GetActorLocation() - Monster->GetActorLocation();
    // 本次转向开始时锁定目标朝向。
    LockedYaw = Delta.Rotation().Yaw;
    const float Angle = FMath::FindDeltaAngleDegrees(Monster->GetActorRotation().Yaw, LockedYaw);
    const EMonsterTargetDirection Direction = MonsterDirection::FromAngle(Angle);
    UAnimMontage* Montage = Direction == EMonsterTargetDirection::Back ? BackMontage.Get()
        : (Direction == EMonsterTargetDirection::Right ? RightMontage.Get() : LeftMontage.Get());
    UAnimMontage* Enhanced = Direction == EMonsterTargetDirection::Back ? EnragedBackMontage.Get()
        : (Direction == EMonsterTargetDirection::Right ? EnragedRightMontage.Get() : EnragedLeftMontage.Get());
    Montage = Monster->MonsterState->SelectModeMontage(Montage, Enhanced);
    if (!Monster->MotionWarping || !HasWarpWindow(Montage, TEXT("TurnTarget"), false))
    {
        UE_LOG(LogTemp, Warning, TEXT("Turn: assign a Montage with a rotation-only TurnTarget warping window."));
        return EBTNodeResult::Failed;
    }
    UE_LOG(LogTemp, Log, TEXT("Turn: selected Montage=%s, requested angle=%.1f, target yaw=%.1f."),
        *GetNameSafe(Montage), Angle, LockedYaw);
    // Lock the target before playing; do not follow the hunter throughout the turn.
    Monster->MotionWarping->AddOrUpdateWarpTargetFromLocationAndRotation(TEXT("TurnTarget"),
        Monster->GetActorLocation(), FRotator(0.f, LockedYaw, 0.f));
    return PlayMovementMontage(Montage, PlayRate) ? EBTNodeResult::InProgress : EBTNodeResult::Failed;
}

EBTNodeResult::Type UBTTask_ChanceTurn::UpdateAdjustment(float DeltaSeconds)
{
    if (!bMontageEnded) return EBTNodeResult::InProgress;
    if (bRetreating)
    {
        return bMontageInterrupted ? EBTNodeResult::Failed : EBTNodeResult::Succeeded;
    }
    const float Error = FMath::Abs(FMath::FindDeltaAngleDegrees(ActiveMonster->GetActorRotation().Yaw, LockedYaw));
    UE_LOG(LogTemp, Log, TEXT("Turn: finished, interrupted=%d, yaw error=%.1f (tolerance=%.1f)."),
        bMontageInterrupted, Error, AngleTolerance);
    return !bMontageInterrupted && Error <= AngleTolerance ? EBTNodeResult::Succeeded : EBTNodeResult::Failed;
}

void UBTTask_ChanceTurn::StopAdjustment()
{
    bRetreating = false;
    if (ActiveMonster.IsValid() && ActiveMonster->MotionWarping)
        ActiveMonster->MotionWarping->RemoveWarpTarget(TEXT("TurnTarget"));
}
