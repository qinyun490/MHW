#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_HunterComboWindow.generated.h"

UCLASS(meta = (DisplayName = "Hunter Combo Input Window"))
class MHW_API UANS_HunterComboWindow : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	
	UANS_HunterComboWindow();

	virtual void BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload) override;

	virtual void BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload) override;
	
	// 这个通知开启哪一组派生规则。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "派生", meta = (DisplayName = "派生窗口编号", ClampMin = "0"))
	int32 WindowIndex = 0;
};