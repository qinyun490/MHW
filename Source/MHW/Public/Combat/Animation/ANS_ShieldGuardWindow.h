#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_ShieldGuardWindow.generated.h"

UCLASS(meta = (DisplayName = "盾斧蒙太奇防御窗口"))
class MHW_API UANS_ShieldGuardWindow : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	
	UANS_ShieldGuardWindow();

	virtual void BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload) override;

	virtual void BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload) override;
	
	UPROPERTY(EditAnywhere, Category = "Guard", meta = (DisplayName = "此窗口允许精准防御"))
	bool bAllowsPerfectGuard = false;
};
