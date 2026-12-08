#include "Combat/RoarStunEffect.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"

UE_DEFINE_GAMEPLAY_TAG(TAG_RoarStun, "State.CrowdControl.RoarStun");

URoarStunEffect::URoarStunEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Infinite;
    FInheritedTagContainer Tags;
    Tags.AddTag(TAG_RoarStun);
    auto* TargetTags = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("RoarTargetTags"));
    GEComponents.Add(TargetTags);
    TargetTags->SetAndApplyTargetTagChanges(Tags);
}
