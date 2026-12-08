#pragma once

#include "CoreMinimal.h"
#include "HunterMovementTypes.generated.h"

class UAnimSequence;
class UBlendSpace;

USTRUCT(BlueprintType)
struct MHW_API FHunterLocomotionSet
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TObjectPtr<UAnimSequence> Idle = nullptr;

    // X = 身体到移动目标的采样角（度），Y = 水平速度（cm/s）。
    // 自由移动可配左右转步，集中移动配前后侧移；后退样本覆盖 -180/+180 的接缝。
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TObjectPtr<UBlendSpace> Movement = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "移动", meta = (DisplayName = "普通移动转弯混合空间"))
    TObjectPtr<UBlendSpace> TurnMovement = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "移动", meta = (DisplayName = "前起步"))
    TObjectPtr<UAnimSequence> ForwardStart = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "移动", meta = (DisplayName = "左起步"))
    TObjectPtr<UAnimSequence> LeftStart = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "移动", meta = (DisplayName = "右起步"))
    TObjectPtr<UAnimSequence> RightStart = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "移动", meta = (DisplayName = "后起步"))
    TObjectPtr<UAnimSequence> BackwardStart = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "移动", meta = (DisplayName = "停步"))
    TObjectPtr<UAnimSequence> Stop = nullptr;
};

UENUM(BlueprintType)
enum class EHunterStartDirection : uint8
{
	Forward UMETA(DisplayName = "前起步"),
	Right   UMETA(DisplayName = "右起步"),
	Backward UMETA(DisplayName = "后起步"),
	Left    UMETA(DisplayName = "左起步")
};
