#pragma once

#include "CoreMinimal.h"
#include "AttackHitTypes.generated.h"

UENUM(BlueprintType)
enum class EAttackHitPolicy : uint8
{
	OncePerWindow UMETA(DisplayName = "每个目标每窗口一次"),
	RepeatByInterval UMETA(DisplayName = "按间隔重复命中")
};

USTRUCT(BlueprintType)
struct MHW_API FAttackHitSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "攻击", meta = (DisplayName = "重复命中规则"))
	EAttackHitPolicy Policy = EAttackHitPolicy::OncePerWindow;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "攻击", meta = (DisplayName = "重复命中间隔", ClampMin = "0.01"))
	float RepeatInterval = 0.2f;
};

