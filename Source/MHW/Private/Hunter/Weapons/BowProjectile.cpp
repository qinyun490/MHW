#include "Hunter/Weapons/BowProjectile.h"

#include "Combat/AttackHitReceiver.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "TimerManager.h"
#include "Combat/MonsterBlastVisualComponent.h"
#include "Components/PointLightComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogBowProjectile, Log, All);

namespace
{
	bool IsArrowPathClear(UWorld& World, const FVector& From, const FVector& To, const AActor* Shooter, const AActor* Receiver)
	{
		FCollisionQueryParams Query(SCENE_QUERY_STAT(BowBurstOcclusion), false, Shooter);
		Query.AddIgnoredActor(Receiver);
		FHitResult Obstruction;
		return !World.LineTraceSingleByChannel(Obstruction, From, To, ECC_Visibility, Query)
			|| FVector::DistSquared(Obstruction.ImpactPoint, To) < 9.f;
	}
}

ABowProjectile::ABowProjectile()
{
	PrimaryActorTick.bCanEverTick = true;

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));

	SetRootComponent(Collision);

	Collision->InitSphereRadius(2.f);
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Collision->SetCollisionObjectType(ECC_GameTraceChannel1);

	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);

	Collision->SetGenerateOverlapEvents(false);
	ArrowVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ArrowVisual"));
	ArrowVisual->SetupAttachment(Collision);
	ArrowVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ArrowVisual->SetGenerateOverlapEvents(false);

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));

	ProjectileMovement->SetUpdatedComponent(Collision);
	ProjectileMovement->bAutoActivate = false;

	ProjectileMovement->bSweepCollision = true;
	ProjectileMovement->bShouldBounce = false;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->ProjectileGravityScale = 0.f;

	// 先移动，再由 Actor 的 Tick 统计本帧路程。
	ProjectileMovement->bTickBeforeOwner = true;

	ProjectileMovement->OnProjectileStop.AddDynamic(this, &ABowProjectile::HandleProjectileStop);
}

void ABowProjectile::SetArrowVisual(UStaticMesh* Mesh, const FTransform& VisualTransform)
{
	ArrowVisual->SetStaticMesh(Mesh);
	ArrowVisual->SetRelativeTransform(VisualTransform);
}

void ABowProjectile::InitializeShot(const FVector& Direction, float Speed, float Damage, float TravelDistance, bool bArc)
{
	if (bFlightActive) return;
	const FVector FlightDirection = Direction.GetSafeNormal();
	if (Direction.ContainsNaN()
		|| FlightDirection.IsNearlyZero()
		|| !FMath::IsFinite(Speed) || Speed <= 0.f
		|| !FMath::IsFinite(Damage) || Damage < 0.f
		|| !FMath::IsFinite(TravelDistance) || TravelDistance <= 0.f)
	{
		FinishFlight();
		return;
	}

	// Actor 在真正发射时创建，出生位置就是当前动画挂点的位置。
	ShotDamage = Damage;
	MaxTravelDistance = TravelDistance;
	TraveledDistance = 0.f;
	PreviousLocation = GetActorLocation();

	SetActorRotation(FlightDirection.Rotation());

	if (AActor* Shooter = GetOwner())
	{
		Collision->IgnoreActorWhenMoving(Shooter, true);
	}

	// 开启飞行前检查出生位置及身体到弓口的遮挡。
	if (IsLaunchBlocked())
	{
		FinishFlight();
		return;
	}
	Collision->SetCollisionEnabled(PierceLimit > 0 ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
	ProjectileMovement->bSweepCollision = PierceLimit == 0;

	ProjectileMovement->InitialSpeed = Speed;
	ProjectileMovement->ProjectileGravityScale = bArc ? 1.f : 0.f;
    ProjectileMovement->MaxSpeed = bArc ? 0.f : Speed;
	ProjectileMovement->Velocity = FlightDirection * Speed;

	bFlightActive = true;
	ProjectileMovement->Activate();
}

bool ABowProjectile::IsLaunchBlocked() const
{
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	AActor* Shooter = GetOwner();
	if (Shooter) Params.AddIgnoredActor(Shooter);
	const FCollisionShape Shape = FCollisionShape::MakeSphere(Collision->GetScaledSphereRadius());
	const FCollisionResponseParams Responses(Collision->GetCollisionResponseToChannels());
	// 初始已与阻挡物重叠时，不制造一次来源不明的伤害。
	if (GetWorld()->OverlapBlockingTestByChannel(GetActorLocation(), FQuat::Identity,
		ECC_GameTraceChannel1, Shape, Params, Responses)) return true;
	if (!Shooter) return false;

	// 从人物中心检查到箭的位置，防止动画把弓口直接伸到薄墙另一侧。
	// 这段仅检查环境，不能用身体到弓口的路径给怪物计算命中。
	FCollisionResponseContainer EnvironmentResponses(ECR_Ignore);
	EnvironmentResponses.SetResponse(ECC_WorldStatic, ECR_Block);
	EnvironmentResponses.SetResponse(ECC_WorldDynamic, ECR_Block);
	FHitResult Hit;
	return GetWorld()->SweepSingleByChannel(Hit, Shooter->GetActorLocation(), GetActorLocation(),
		FQuat::Identity, ECC_GameTraceChannel1, Shape, Params,
		FCollisionResponseParams(EnvironmentResponses));
}

void ABowProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bFlightActive)
	{
		return;
	}

	const FVector CurrentLocation = GetActorLocation();
	const FVector End = PreviousLocation + (CurrentLocation - PreviousLocation).GetClampedToMaxSize(MaxTravelDistance - TraveledDistance);
	if (PierceLimit > 0) TracePiercingSegment(PreviousLocation, End);
	else if (bTriggersEmbedded) CheckEmbeddedAlongPath(PreviousLocation, End);
	if (!bFlightActive) return;
	if (ProjectileMovement->bIsHomingProjectile && (!GuidanceMarker.IsValid() || !GuidanceMarker->CanFocusDetonate()))
	{
		ProjectileMovement->bIsHomingProjectile = false;
		ProjectileMovement->HomingTargetComponent.Reset();
	}

	TraveledDistance += FVector::Distance(PreviousLocation, CurrentLocation);

	PreviousLocation = CurrentLocation;

	if (TraveledDistance >= MaxTravelDistance)
	{
		FinishFlight();
	}
}

void ABowProjectile::HandleProjectileStop(const FHitResult& Hit)
{
	if (!bFlightActive) return;
	bFlightActive = false;
	if (!Hit.bStartPenetrating && IsWithinFlightRange(Hit))
	{
		const FName Feedback = bCanEmbed ? (bTracerArrow ? FName(TEXT("弓.引导箭")) : FName(TEXT("弓.曲射"))) : FName(TEXT("弓.普通箭"));
		const bool bDamageApplied = DealHit(Hit, ShotDamage, Feedback);
		if (bDamageApplied) CountGuidedHit(Hit.GetActor());
		if (bTriggersEmbedded) CheckEmbeddedAlongPath(PreviousLocation, Hit.ImpactPoint);
		if (bCanEmbed && (!bTracerArrow || bDamageApplied) && StopAndAttach(Hit, bTracerArrow ? 12.f : 20.f))
		{
			EmbeddedHit = Hit;
			bEmbedded = true;
			// 供特殊箭的小范围检测发现这个残留点，普通箭仍只与场景和身体碰撞。
			Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
			Collision->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Overlap);
			Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			if (bTracerArrow)
			{
				if (GetNetMode() != NM_DedicatedServer)
				{
					auto* Glow = NewObject<UPointLightComponent>(this);
					Glow->SetupAttachment(Collision);
					Glow->SetCastShadows(false);
					Glow->SetLightColor(FLinearColor(.16f, .7f, 1.f));
					Glow->SetAttenuationRadius(95.f);
					Glow->SetIntensity(850.f);
					Glow->RegisterComponent();
				}
				SetLifeSpan(0.f);
				GetWorldTimerManager().SetTimer(MarkExpiration, FTimerDelegate::CreateWeakLambda(this, [this]() { DetonateEmbedded(); }), 12.f, false);
			}
			return;
		}
	}
	FinishFlight();
}

bool ABowProjectile::IsWithinFlightRange(const FHitResult& Hit) const
{
	return TraveledDistance + FVector::Distance(PreviousLocation, Hit.Location) <= MaxTravelDistance;
}

bool ABowProjectile::DealHit(const FHitResult& Hit, float Damage, FName FeedbackId, bool bAdditional)
{
	AActor* Target = Hit.GetActor();
	if (!IsValid(Target) || Target == GetOwner() || !IsValid(GetOwner())) return false;
	IAttackHitReceiver* Receiver = Cast<IAttackHitReceiver>(Target);
	if (!Receiver) return false;
	FAttackHitRequest Request;
	Request.Attacker = GetOwner();
	Request.EffectCauser = this;
	Request.Hit = Hit;
	Request.AttackOrigin = Hit.TraceStart;
	Request.DirectionToHitSource = (Hit.TraceStart - Hit.TraceEnd).GetSafeNormal();
	Request.IncomingDamage = Damage;
	Request.FeedbackId = FeedbackId;
	Request.DamageStage = bAdditional ? EAttackDamageStage::Additional : EAttackDamageStage::Base;
	const FAttackHitResolution Resolution = Receiver->EvaluateAttackHit(Request);
	if (Resolution.Outcome == EAttackHitOutcome::Ignored || !Receiver->CommitAttackHit(Request, Resolution)) return false;
	if (!bAdditional && OnFirstDirectHit.IsBound())
	{
		OnFirstDirectHit.Execute();
		OnFirstDirectHit.Unbind();
	}
	return true;
}

bool ABowProjectile::StopAndAttach(const FHitResult& Hit, float Lifetime)
{
	UPrimitiveComponent* Surface = Hit.GetComponent();
	if (!IsValid(Surface)) return false;
	bFlightActive = false;
	ProjectileMovement->StopMovementImmediately();
	ProjectileMovement->Deactivate();
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorLocation(Hit.ImpactPoint);
	if (!AttachToComponent(Surface, FAttachmentTransformRules::KeepWorldTransform, Hit.BoneName)) return false;
	SetLifeSpan(Lifetime);
	SetActorTickEnabled(false);
	return true;
}

void ABowProjectile::EnablePiercing(int32 MaxHitsPerTarget, float StepDistance, float RepeatDamageScale)
{
	PierceLimit = FMath::Max(1, MaxHitsPerTarget);
	PierceSpacing = FMath::Max(10.f, StepDistance);
	PierceScale = FMath::Clamp(RepeatDamageScale, 0.f, 1.f);
}

void ABowProjectile::TracePiercingSegment(const FVector& From, const FVector& To)
{
	const FVector Span = To - From;
	const float Length = Span.Size();
	if (Length <= UE_KINDA_SMALL_NUMBER) return;
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(Length / (PierceSpacing * .5f)));
	const FCollisionObjectQueryParams Objects(FCollisionObjectQueryParams::AllObjects);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BowPenetration), false, GetOwner());
	Params.AddIgnoredActor(this);
	Params.bFindInitialOverlaps = true;
	const FCollisionShape Shape = FCollisionShape::MakeSphere(Collision->GetScaledSphereRadius());
	for (int32 Index = 0; Index < Steps; ++Index)
	{
		const FVector Start = From + Span * (double(Index) / Steps);
		const FVector End = From + Span * (double(Index + 1) / Steps);
		TArray<FHitResult> Hits;
		GetWorld()->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, Objects, Shape, Params);
		Hits.StableSort([](const FHitResult& A, const FHitResult& B) { return A.Time < B.Time; });
		for (const FHitResult& Hit : Hits)
		{
			const UPrimitiveComponent* Part = Hit.GetComponent();
			if (!Part || Part->GetCollisionResponseToChannel(ECC_GameTraceChannel1) != ECR_Block) continue;
			AActor* Target = Hit.GetActor();
			if (!Cast<IAttackHitReceiver>(Target))
			{
				UE_LOG(LogBowProjectile, Verbose, TEXT("Pierce %s stopped by %s"), *GetName(), *GetNameSafe(Part));
				if (bTriggersEmbedded) CheckEmbeddedAlongPath(Start, Hit.Location);
				SetActorLocation(Hit.Location);
				FinishFlight();
				return;
			}
			const float Distance = TraveledDistance + Length * (Index + Hit.Time) / Steps;
			FPierceContact& Contact = PierceContacts.FindOrAdd(Target);
			if (Contact.Count >= PierceLimit || (Contact.Count && Distance - Contact.LastDistance < PierceSpacing)) continue;
			const bool bRepeat = Contact.Count > 0;
			if (DealHit(Hit, ShotDamage * (bRepeat ? PierceScale : 1.f), TEXT("弓.贯穿"), bRepeat))
			{
				Contact.LastDistance = Distance;
				++Contact.Count;
				UE_LOG(LogBowProjectile, Verbose, TEXT("Pierce %s on %s count=%d distance=%.0f"), *GetName(), *GetNameSafe(Target), Contact.Count, Distance);
				CountGuidedHit(Target);
				OnPiercedTarget.ExecuteIfBound(Target);
			}
		}
		if (bTriggersEmbedded) CheckEmbeddedAlongPath(Start, End);
	}
}

void ABowProjectile::SetEmbedding(bool bTracer)
{
	bCanEmbed = true;
	bTracerArrow = bTracer;
}

bool ABowProjectile::CanFocusDetonate() const
{
	return bEmbedded && !IsActorBeingDestroyed() && GetRootComponent()->GetAttachParent() && IsValid(GetOwner());
}

void ABowProjectile::GuideTowards(ABowProjectile* Marker)
{
	if (!IsValid(Marker) || !Marker->CanFocusDetonate() || Marker->GetOwner() != GetOwner()) return;
	GuidanceMarker = Marker;
	ProjectileMovement->bIsHomingProjectile = true;
	ProjectileMovement->HomingTargetComponent = Marker->GetRootComponent();
	ProjectileMovement->HomingAccelerationMagnitude = 90000.f;
	ProjectileMovement->bForceSubStepping = true;
}

void ABowProjectile::CountGuidedHit(AActor* Target)
{
	ABowProjectile* Marker = GuidanceMarker.Get();
	if (Marker && Marker->CanFocusDetonate() && Marker->EmbeddedHit.GetActor() == Target && ++Marker->GuidedHits >= 6)
		Marker->DetonateEmbedded();
}

void ABowProjectile::CheckEmbeddedAlongPath(const FVector& From, const FVector& To)
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BowEmbedded), false, this);
	TArray<FHitResult> Marks;
	GetWorld()->SweepMultiByObjectType(Marks, From, To, FQuat::Identity, FCollisionObjectQueryParams(ECC_GameTraceChannel1),
		FCollisionShape::MakeSphere(42.f), Params);
	for (const FHitResult& Hit : Marks)
	{
		ABowProjectile* Mark = Cast<ABowProjectile>(Hit.GetActor());
		if (Mark && Mark->GetOwner() == GetOwner() && Mark->CanFocusDetonate())
		{
			const FVector MarkPosition = Mark->GetActorLocation();
			const FVector AlongPath = FMath::ClosestPointOnSegment(MarkPosition, From, To);
			if (IsArrowPathClear(*GetWorld(), AlongPath, MarkPosition, GetOwner(), Mark->GetAttachParentActor()))
				Mark->DetonateEmbedded();
		}
	}
}

bool ABowProjectile::DetonateEmbedded()
{
	if (!CanFocusDetonate()) return false;
	bEmbedded = false;
	GetWorldTimerManager().ClearTimer(MarkExpiration);
	const FVector Center = GetActorLocation();
	FHitResult Contact = EmbeddedHit;
	Contact.Location = Contact.ImpactPoint = Center;
	const FName Feedback = bTracerArrow ? FName(TEXT("弓.引导箭引爆")) : FName(TEXT("弓.曲射引爆"));
	TSet<AActor*> Damaged;
	if (DealHit(Contact, ShotDamage * 1.5f, Feedback, true)) Damaged.Add(Contact.GetActor());
	TArray<FHitResult> Hits;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BowDetonation), false, GetOwner());
	Params.bFindInitialOverlaps = true;
	GetWorld()->SweepMultiByObjectType(Hits, Center, Center + FVector::UpVector, FQuat::Identity,
		FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects), FCollisionShape::MakeSphere(150.f), Params);
	for (const FHitResult& Hit : Hits)
	{
		UPrimitiveComponent* Part = Hit.GetComponent();
		if (!Part || !Cast<IAttackHitReceiver>(Hit.GetActor()) || Damaged.Contains(Hit.GetActor())) continue;
		FVector Surface = Hit.ImpactPoint;
		if (Hit.bStartPenetrating && Part->GetClosestPointOnCollision(Center, Surface, Hit.BoneName) < 0.f)
			Surface = Hit.GetActor()->GetActorLocation();
		if (IsArrowPathClear(*GetWorld(), Center, Surface, GetOwner(), Hit.GetActor())
			&& DealHit(Hit, ShotDamage * 1.5f, Feedback, true)) Damaged.Add(Hit.GetActor());
	}
	PlayImpactBurst(74.f);
	return true;
}

void ABowProjectile::PlayImpactBurst(float Radius)
{
	// 解除锁定与伤害立即生效。留下这一小段时间让爆流材质完整播出。
	bFlightActive = false;
	ProjectileMovement->StopMovementImmediately();
	ProjectileMovement->Deactivate();
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ArrowVisual->SetVisibility(false);
	if (GetNetMode() != NM_DedicatedServer)
	{
		auto* Burst = NewObject<UMonsterBlastVisualComponent>(this);
		Burst->SetupAttachment(Collision);
		Burst->RegisterComponent();
		Burst->StartWarning(Radius, .01f, false);
		Burst->PlayBurst();
	}
	SetLifeSpan(.9f);
}

void ABowProjectile::FinishFlight()
{
	bFlightActive = false;

	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ProjectileMovement->StopMovementImmediately();
	ProjectileMovement->Deactivate();

	Destroy();
}
