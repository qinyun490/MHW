#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BowProjectile.generated.h"

class USphereComponent;
class UProjectileMovementComponent;
class UStaticMesh;
class UStaticMeshComponent;
DECLARE_DELEGATE_OneParam(FOnBowPiercedTarget, AActor*);

UCLASS()
class MHW_API ABowProjectile : public AActor
{
	GENERATED_BODY()

public:
	
	ABowProjectile();
	void SetArrowVisual(UStaticMesh* Mesh, const FTransform& VisualTransform);

	virtual void Tick(float DeltaSeconds) override;

	// 生成箭之后，由发射者传入本支箭的参数。
	void InitializeShot(const FVector& Direction, float Speed, float Damage, float TravelDistance, bool bArc = false);
	void EnablePiercing(int32 MaxHitsPerTarget = 5, float StepDistance = 90.f, float RepeatDamageScale = .45f);
	void SetEmbedding(bool bTracer);
	void GuideTowards(ABowProjectile* Marker);
	void EnableEmbeddedDetonation() { bTriggersEmbedded = true; }
	bool CanFocusDetonate() const;
	bool DetonateEmbedded();
	FOnBowPiercedTarget OnPiercedTarget;
	FSimpleDelegate OnFirstDirectHit;
protected:
	
	UPROPERTY(VisibleAnywhere, Category = "Bow")
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category = "Bow")
	TObjectPtr<UStaticMeshComponent> ArrowVisual;

	UPROPERTY(VisibleAnywhere, Category = "Bow")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	// ProjectileMovement 停止在阻挡物上时调用。
	UFUNCTION()
	virtual void HandleProjectileStop(const FHitResult& Hit);
	bool DealHit(const FHitResult& Hit, float Damage, FName FeedbackId, bool bAdditional = false);
	bool StopAndAttach(const FHitResult& Hit, float Lifetime);
	bool IsWithinFlightRange(const FHitResult& Hit) const;
	void PlayImpactBurst(float Radius);

	void FinishFlight();
	bool IsLaunchBlocked() const;

	float ShotDamage = 0.f;

	float MaxTravelDistance = 0.f;

	float TraveledDistance = 0.f;

	FVector PreviousLocation = FVector::ZeroVector;

	bool bFlightActive = false;
private:
	void TracePiercingSegment(const FVector& From, const FVector& To);
	void CheckEmbeddedAlongPath(const FVector& From, const FVector& To);
	void CountGuidedHit(AActor* Target);
	struct FPierceContact { float LastDistance = 0.f; int32 Count = 0; };
	TMap<TWeakObjectPtr<AActor>, FPierceContact> PierceContacts;
	int32 PierceLimit = 0;
	float PierceSpacing = 90.f;
	float PierceScale = .45f;
	bool bCanEmbed = false;
	bool bTracerArrow = false;
	bool bEmbedded = false;
	bool bTriggersEmbedded = false;
	int32 GuidedHits = 0;
	FHitResult EmbeddedHit;
	TWeakObjectPtr<ABowProjectile> GuidanceMarker;
	FTimerHandle MarkExpiration;
};
