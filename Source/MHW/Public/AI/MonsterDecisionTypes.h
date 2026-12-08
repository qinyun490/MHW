#pragma once

#include "CoreMinimal.h"
#include "MonsterDecisionTypes.generated.h"

UENUM(BlueprintType)
enum class EMonsterTargetRange : uint8
{
	None     UMETA(DisplayName = "无效"),
	Near     UMETA(DisplayName = "近距离"),
	Medium   UMETA(DisplayName = "中距离"),
	Far      UMETA(DisplayName = "远距离"),
	VeryFar  UMETA(DisplayName = "极远距离")
};

UENUM(BlueprintType)
enum class EMonsterTargetDirection : uint8
{
	None   UMETA(DisplayName = "无效"),
	Front  UMETA(DisplayName = "前"),
	Back   UMETA(DisplayName = "后"),
	Left   UMETA(DisplayName = "左"),
	Right  UMETA(DisplayName = "右")
};

// 攻击选招与转向共用方向边界，避免两套判断互相矛盾。
namespace MonsterDirection
{
    constexpr float FrontHalfAngle = 60.f;
    constexpr float SideLimitAngle = 120.f;

    inline EMonsterTargetDirection FromAngle(float Angle)
    {
        if (!FMath::IsFinite(Angle)) return EMonsterTargetDirection::None;
        Angle = FMath::UnwindDegrees(Angle);
        if (FMath::Abs(Angle) <= FrontHalfAngle) return EMonsterTargetDirection::Front;
        if (Angle > 0.f && Angle <= SideLimitAngle) return EMonsterTargetDirection::Right;
        if (Angle < 0.f && Angle >= -SideLimitAngle) return EMonsterTargetDirection::Left;
        return EMonsterTargetDirection::Back;
    }
}
