#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_HunterEvadeWindow.generated.h"

UCLASS(meta = (DisplayName = "猎人回避窗口"))
class MHW_API UANS_HunterEvadeWindow : public UAnimNotifyState
{
    GENERATED_BODY()

public:
    UANS_HunterEvadeWindow();
    virtual void BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload) override;
    virtual void BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload) override;

private:
    void SetWindow(FBranchingPointNotifyPayload& Payload, bool bOpen) const;
};
