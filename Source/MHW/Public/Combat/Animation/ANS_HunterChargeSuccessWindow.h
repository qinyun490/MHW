#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_HunterChargeSuccessWindow.generated.h"

UCLASS(meta = (DisplayName = "Hunter Charge Success Window"))
class MHW_API UANS_HunterChargeSuccessWindow : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UANS_HunterChargeSuccessWindow();

	virtual void BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload) override;

	virtual void BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload) override;
};