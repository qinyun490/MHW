#pragma once

#include "CoreMinimal.h"
#include "Combat/HealthDamageEffect.h"
#include "MonsterHealthDamageEffect.generated.h"

UCLASS()
class MHW_API UMonsterHealthDamageEffect : public UHealthDamageEffect
{
	GENERATED_BODY()

public:

	UMonsterHealthDamageEffect(const FObjectInitializer& ObjectInitializer);
};