#pragma once

#include "Combat/HealthDamageEffect.h"
#include "HunterGuardCostEffect.generated.h"

UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Data_StaminaDelta);

UCLASS()
class MHW_API UHunterGuardCostEffect : public UHealthDamageEffect
{
	GENERATED_BODY()

public:
	UHunterGuardCostEffect(const FObjectInitializer& ObjectInitializer);
};