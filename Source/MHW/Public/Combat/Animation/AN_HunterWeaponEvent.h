#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AN_HunterWeaponEvent.generated.h"

UCLASS(meta = (DisplayName = "Hunter Weapon Event"))
class MHW_API UAN_HunterWeaponEvent : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAN_HunterWeaponEvent();

	virtual void BranchingPointNotify(FBranchingPointNotifyPayload& Payload) override;

private:
	UPROPERTY(EditAnywhere, Category = "Weapon")
	FName EventName = NAME_None;
};