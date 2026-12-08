#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "NativeGameplayTags.h"
#include "HealthDamageEffect.generated.h"

UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Data_HealthDelta);

UCLASS()
class MHW_API UHealthDamageEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:

	UHealthDamageEffect(const FObjectInitializer& ObjectInitializer);
};