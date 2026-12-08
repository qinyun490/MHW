#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AN_HunterChargeBegin.generated.h"

UCLASS(meta = (DisplayName = "Hunter Charge Begin"))
class MHW_API UAN_HunterChargeBegin : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAN_HunterChargeBegin();

	virtual void BranchingPointNotify(FBranchingPointNotifyPayload& Payload) override;
};