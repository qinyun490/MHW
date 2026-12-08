#pragma once

#include "Hunter/Weapons/BowProjectile.h"
#include "BowFocusArrow.generated.h"

class AEm160;
class ATrainingDummy;
class UBowWeaponComponent;

struct FBowFocusTarget
{
	TWeakObjectPtr<AEm160> Monster;
	FName Part;
	TWeakObjectPtr<ABowProjectile> Embedded;
	TWeakObjectPtr<ATrainingDummy> Dummy;

	bool GetLocation(FVector& Out) const;
	bool operator==(const FBowFocusTarget& Other) const
	{
		return Monster == Other.Monster && Part == Other.Part && Embedded == Other.Embedded && Dummy == Other.Dummy;
	}
};

UCLASS()
class MHW_API ABowFocusArrow : public ABowProjectile
{
	GENERATED_BODY()
public:
	void SetFocusTarget(const FBowFocusTarget& InTarget, UBowWeaponComponent* Bow, int32 VolleyId);
	virtual void Tick(float DeltaSeconds) override;
	void ScheduleExplosion();
private:
	virtual void HandleProjectileStop(const FHitResult& Hit) override;
	FBowFocusTarget Target;
	TWeakObjectPtr<UBowWeaponComponent> Source;
	int32 SourceVolley = INDEX_NONE;
	FHitResult PinnedHit;
	bool bPendingExplosion = false;
};
