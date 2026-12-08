#include "Hunter/HunterGuardCostEffect.h"
#include "Hunter/HunterAttributeSet.h"

UE_DEFINE_GAMEPLAY_TAG(TAG_Data_StaminaDelta, "Data.StaminaDelta");

UHunterGuardCostEffect::UHunterGuardCostEffect(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	FSetByCallerFloat StaminaDelta;
	StaminaDelta.DataTag = TAG_Data_StaminaDelta;

	FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UHunterAttributeSet::GetStaminaAttribute();
	Modifier.ModifierOp = EGameplayModOp::AddBase;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(StaminaDelta);
}