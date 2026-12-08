#pragma once

#include "GameplayEffect.h"
#include "NativeGameplayTags.h"
#include "RoarStunEffect.generated.h"

UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_RoarStun);

UCLASS()
class MHW_API URoarStunEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    URoarStunEffect();
};
