#include "Combat/HealthDamageEffect.h"
#include "Combat/HealthAttributeSet.h"

UE_DEFINE_GAMEPLAY_TAG(TAG_Data_HealthDelta, "Data.HealthDelta");

UHealthDamageEffect::UHealthDamageEffect(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FSetByCallerFloat HealthDelta;
	HealthDelta.DataTag = TAG_Data_HealthDelta;

	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UHealthAttributeSet::GetHealthAttribute();
	Modifier.ModifierOp = EGameplayModOp::AddBase;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(HealthDelta);
}