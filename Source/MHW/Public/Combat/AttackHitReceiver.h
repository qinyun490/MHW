#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Combat/AttackResolutionTypes.h"
#include "AttackHitReceiver.generated.h"

class UPrimitiveComponent;

UINTERFACE(meta = (CannotImplementInterfaceInBlueprint))
class MHW_API UAttackHitReceiver : public UInterface
{
	GENERATED_BODY()
};

class MHW_API IAttackHitReceiver
{
	GENERATED_BODY()

public:

    // 仅在同一采样时刻打平时决定先尝试哪个接触。能否防御仍由 EvaluateAttackHit 判定。
    virtual bool IsGuardSurface(const UPrimitiveComponent* Component) const { return false; }

	// 只生成处理计划，不扣血、不消耗资源、不触发受击。
	virtual FAttackHitResolution EvaluateAttackHit(const FAttackHitRequest& Request) const = 0;

	// 执行处理计划。
	// true 表示目标接受并提交了本次处理。
	virtual bool CommitAttackHit(const FAttackHitRequest& Request, const FAttackHitResolution& Resolution) = 0;

	
};
