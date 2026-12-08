#pragma once
#include "CoreMinimal.h"
#include "Em160.h"
#include "GameFramework/CharacterMovementComponent.h"

// 比较脚下高度，避免把两个角色不同的胶囊高度当作地形高差。
namespace MonsterTargeting
{
    inline bool IsHeightReachable(const AEm160& Monster, const AActor& Target)
    {
        const auto* Character = Cast<ACharacter>(&Target);
        const double TargetZ = Character ? Character->GetCharacterMovement()->GetActorFeetLocation().Z : Target.GetActorLocation().Z;
        return FMath::Abs(TargetZ - Monster.GetCombatGroundHeight()) <= Monster.MaxCombatHeightDifference;
    }

    inline bool IsWithinRange(const AEm160& Monster, const AActor* Target, float Range)
    {
        return IsValid(Target) && Target != &Monster
            && IsHeightReachable(Monster, *Target)
            && FMath::IsFinite(Range) && Range > 0.f
            && FVector::DistSquared2D(Monster.GetActorLocation(), Target->GetActorLocation())
                <= FMath::Square(Range);
    }
}
