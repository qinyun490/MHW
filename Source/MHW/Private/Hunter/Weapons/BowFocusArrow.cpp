#include "Hunter/Weapons/BowFocusArrow.h"
#include "Combat/TrainingDummy.h"
#include "Hunter/Weapons/BowWeaponComponent.h"
#include "Em160.h"
#include "Combat/Components/MonsterPartComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "TimerManager.h"

bool FBowFocusTarget::GetLocation(FVector& Out) const
{
	if (const AEm160* Actor = Monster.Get())
		return Actor->MonsterParts && Actor->MonsterParts->GetOpenWoundLocation(Part, Out);
	if (const ATrainingDummy* Actor = Dummy.Get()) return Actor->GetOpenWoundLocation(Out);
	const ABowProjectile* Mark = Embedded.Get();
	if (!Mark || !Mark->CanFocusDetonate()) return false;
	Out = Mark->GetActorLocation();
	return true;
}

void ABowFocusArrow::SetFocusTarget(const FBowFocusTarget& InTarget, UBowWeaponComponent* Bow, int32 VolleyId)
{
	Target = InTarget;
	Source = Bow;
	SourceVolley = VolleyId;
}

void ABowFocusArrow::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FVector Destination;
	if (!bFlightActive || !Target.GetLocation(Destination)) return;
	const FVector Desired = (Destination - GetActorLocation()).GetSafeNormal();
	if (Desired.IsNearlyZero()) return;
	const FVector Velocity = ProjectileMovement->Velocity;
	ProjectileMovement->Velocity = FMath::VInterpNormalRotationTo(Velocity.GetSafeNormal(), Desired,
		DeltaSeconds, 600.f) * Velocity.Size();
}

void ABowFocusArrow::HandleProjectileStop(const FHitResult& Hit)
{
	if (!bFlightActive) return;
	FVector AimPoint;
	if (Hit.bStartPenetrating || !IsWithinFlightRange(Hit) || !Target.GetLocation(AimPoint))
	{
		Super::HandleProjectileStop(Hit);
		return;
	}
	if (ABowProjectile* Mark = Target.Embedded.Get())
	{
		if (Hit.GetComponent() == Mark->GetRootComponent()->GetAttachParent() &&
			FVector::DistSquared(Hit.ImpactPoint, AimPoint) <= FMath::Square(48.f))
		{
			Mark->DetonateEmbedded();
			FinishFlight();
			return;
		}
	}
	AEm160* Monster = Target.Monster.Get();
	UBowWeaponComponent* Bow = Source.Get();
	ATrainingDummy* Dummy = Target.Dummy.Get();
	const bool bCanPin = Bow && Bow->AcceptsFocusImpact(SourceVolley) && GetOwner();
	const bool bBrokeWound = bCanPin && (
		(Monster && Hit.GetComponent() == Monster->GetMesh() && !Hit.BoneName.IsNone() &&
			Monster->MonsterParts->FindPartFromHit(Hit) == Target.Part &&
			FVector::DistSquared(Hit.ImpactPoint, AimPoint) <= FMath::Square(Monster->MonsterParts->GetWoundAimRadius(Target.Part)) &&
			Monster->TryBreakFocusedWound(Target.Part, *GetOwner())) ||
		(Dummy && Hit.GetActor() == Dummy &&
			FVector::DistSquared(Hit.ImpactPoint, AimPoint) <= FMath::Square(Dummy->GetWoundAimRadius()) &&
			Dummy->TryBreakFocusedWound()));
	if (!bBrokeWound)
	{
		Super::HandleProjectileStop(Hit);
		return;
	}
	if (!StopAndAttach(Hit, 8.f)) { FinishFlight(); return; }
	PinnedHit = Hit;
	DealHit(Hit, ShotDamage, TEXT("弓.集中破伤"));
	Bow->RegisterFocusPin(this, SourceVolley);
}

void ABowFocusArrow::ScheduleExplosion()
{
	if (bPendingExplosion || !PinnedHit.GetActor()) return;
	bPendingExplosion = true;
	FTimerHandle Delay;
	GetWorldTimerManager().SetTimer(Delay, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (!PinnedHit.GetComponent() || !GetAttachParentActor()) { Destroy(); return; }
		PinnedHit.Location = PinnedHit.ImpactPoint = GetActorLocation();
		DealHit(PinnedHit, ShotDamage * 2.f, TEXT("弓.集中箭引爆"), true);
		PlayImpactBurst(92.f);
	}), .12f, false);
}
