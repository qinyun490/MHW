#pragma once
#include "Combat/AttackResolutionTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "CombatDamageFeed.generated.h"

UCLASS()
class MHW_API UCombatDamageFeed : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    FOnAttackDamageSegmentCommitted OnDamageCommitted;
};
