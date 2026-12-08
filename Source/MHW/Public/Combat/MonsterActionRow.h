#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Combat/AttackHitTypes.h"
#include "Combat/AttackResolutionTypes.h"
#include "MonsterActionRow.generated.h"

class UAnimMontage;

USTRUCT(BlueprintType)
struct MHW_API FMonsterBlastSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(DisplayName="首个爆点半径", ClampMin="0", Units="cm"))
	float Radius = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(DisplayName="预警至起爆", ClampMin="0", Units="s"))
	float DelaySeconds = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(DisplayName="每个爆点伤害", ClampMin="0"))
	float Damage = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(DisplayName="允许格挡"))
	bool bCanBeGuarded = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(DisplayName="爆炸受击反应"))
	EBodyHitReaction BodyHitReaction = EBodyHitReaction::Knockdown;
};

USTRUCT(BlueprintType)
struct MHW_API FMonsterActionRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Action")
	TObjectPtr<UAnimMontage> Montage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Action", meta = (ClampMin = "0.0"))
	float Damage = 10.0f;

    // 接近用的飞行招式保留根运动高度，并根据原动画的落点筛选。
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Action", meta = (DisplayName = "飞行接近目标"))
    bool bAerialApproach = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Action|Guard")
    bool bCanBeGuarded = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Action|Guard",
        meta = (EditCondition = "bCanBeGuarded", DisplayName = "实体攻击可触发角力"))
    bool bCanTriggerPowerClash = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Action|Guard",
        meta = (ClampMin = "0", ClampMax = "1", EditCondition = "bCanBeGuarded", DisplayName = "普通格挡后的伤害比例"))
    float GuardDamageFraction = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Action", meta = (ClampMin = "0.01"))
	float PlayRate = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Action")
	FAttackHitSettings HitSettings;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Action|Hit", meta = (DisplayName = "身体受击反应"))
	EBodyHitReaction BodyHitReaction = EBodyHitReaction::Knockdown;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Action", meta=(DisplayName="延时爆点"))
	FMonsterBlastSettings BlastSettings;
};
