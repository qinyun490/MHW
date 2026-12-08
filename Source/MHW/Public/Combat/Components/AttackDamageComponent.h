#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AttackDamageComponent.generated.h"

class UAttackTraceComponent;
struct FHitResult;

UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class MHW_API UAttackDamageComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	
	UAttackDamageComponent() = default;

	void BeginAttack(float WeaponDamage, float MotionMultiplier);

	void EndAttack();


private:
	
	void HandleBodyHit(const FHitResult& Hit);

	TWeakObjectPtr<UAttackTraceComponent> AttackTrace;

	float CurrentWeaponDamage = 0.f;
	float CurrentMotionMultiplier = 0.f;

	bool bAttackActive = false;
};
