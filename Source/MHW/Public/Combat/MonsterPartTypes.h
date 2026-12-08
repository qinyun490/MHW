#pragma once

#include "CoreMinimal.h"
#include "Combat/MonsterStateTypes.h"
#include "MonsterPartTypes.generated.h"

USTRUCT(BlueprintType)
struct MHW_API FMonsterPartDefinition
{
	GENERATED_BODY()
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Part")
	FName PartId = NAME_None;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Part")
	FName RootBoneName = NAME_None;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Part", meta = (ClampMin = "0"))
	float BreakThreshold = 100.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Part")
	EMonsterControlType BreakReaction = EMonsterControlType::None;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Part", meta = (DisplayName = "锁刃部位"))
    bool bIsChainBlade = false;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Part", meta = (ClampMin = "0.0"))
	float DamageMultiplier = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "怪物|伤口", meta = (ClampMin = "0", DisplayName = "开伤阈值（部位伤害，0 禁用）"))
	float WoundThreshold = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "怪物|伤口", meta = (ClampMin = "0", Units = "cm", DisplayName = "伤口瞄准半径", ToolTip = "准星射线穿过这个半径就算瞄中该伤口。集中攻击还可配置角度容差。", EditCondition = "WoundThreshold > 0"))
	float WoundHitRadius = 35.f;
};

enum class EMonsterWoundState : uint8
{
	Closed,
	Open,
	Destroyed
};

USTRUCT()
struct MHW_API FMonsterPartRuntimeState
{
	GENERATED_BODY()

	UPROPERTY()
	float AccumulatedBreakDamage = 0.f;

	UPROPERTY()
	bool bBroken = false;

	float AccumulatedWoundDamage = 0.f;
	EMonsterWoundState WoundState = EMonsterWoundState::Closed;
	FName WoundBone = NAME_None;
	FVector WoundBoneLocalPosition = FVector::ZeroVector;
};
