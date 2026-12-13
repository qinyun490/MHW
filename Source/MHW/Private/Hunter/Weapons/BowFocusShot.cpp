#include "Hunter/Weapons/BowWeaponComponent.h"
#include "Hunter/HunterCharacter.h"
#include "Em160.h"
#include "Combat/Components/MonsterPartComponent.h"
#include "CollisionQueryParams.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Combat/TrainingDummy.h"
#include "GameFramework/PlayerController.h"

void UBowWeaponComponent::ResetFocusAction()
{
	FocusLocks.Reset();
	FocusAcquisition.Reset();
	FocusPins.Reset();
	PendingFocusImpacts.Reset();
	FocusImpactDeadline = 0.;
	bWaitingForFocusImpact = false;
	FocusVolleyId = INDEX_NONE;
	bFocusReleased = false;
	bFocusFollowUpReady = false;
	FocusScanDelay = 0.f;
}

void UBowWeaponComponent::GetFocusLockLocations(TArray<FVector>& OutLocations) const
{
	OutLocations.Reset();
	for (const FBowFocusTarget& Target : FocusLocks)
	{
		FVector Location;
		if (Target.GetLocation(Location)) OutLocations.Add(Location);
	}
}

void UBowWeaponComponent::RefreshFocusLocks(const AHunterCharacter& Hunter, const FBowShotSettings& Settings)
{
	FVector Eye, Forward;
	UWorld* World = GetWorld();
	if (!World || !Hunter.GetCenterAimRay(Eye, Forward))
	{
		FocusAcquisition.Reset();
		return;
	}
	const TArray<FBowFocusTarget> Previous = MoveTemp(FocusLocks);
	struct FCandidate { FBowFocusTarget Target; float Score; };
	TArray<FCandidate> Candidates;
	const auto* Controller = Cast<APlayerController>(Hunter.GetController());
	int32 Width = 0, Height = 0;
	if (Controller) Controller->GetViewportSize(Width, Height);
	const FVector2D Center(Width * .5, Height * .5);
	const double ScanRadius = FMath::Min(Width, Height) * FocusScanRadiusFraction;
	const double Now = World->GetTimeSeconds();
	constexpr double WoundLockSeconds = .35;
	auto PreviousAcquisition = MoveTemp(FocusAcquisition);
	FocusAcquisition.Reset();
	auto Consider = [&](const FBowFocusTarget& Target)
	{
		FVector Position;
		if (!Target.GetLocation(Position)) return;
		const FVector ViewDelta = Position - Eye;
		if (ViewDelta.IsNearlyZero() || FVector::DistSquared(Hunter.GetActorLocation(), Position) >
			FMath::Square(Settings.MaxTravelDistance)) return;
		const float Alignment = FVector::DotProduct(Forward, ViewDelta.GetSafeNormal());
		if (Previous.Contains(Target))
		{
			Candidates.Add({Target, Alignment + 3.f});
			return;
		}
		FVector2D Screen;
		if (!Controller || ScanRadius <= 0. || Alignment <= 0.f
			|| !Controller->ProjectWorldLocationToScreen(Position, Screen, true)
			|| FVector2D::DistSquared(Screen, Center) > FMath::Square(ScanRadius)) return;
		if (const AEm160* Monster = Target.Monster.Get())
		{
			if (!Monster->MonsterParts->IsWoundVisibleFrom(Eye, Position, &Hunter)) return;
		}
		else if (const ATrainingDummy* Dummy = Target.Dummy.Get())
		{
			if (!Dummy->IsWoundVisibleFrom(Eye, Position, &Hunter)) return;
		}
		if (!Target.Embedded.IsValid())
		{
			const auto* Tracked = PreviousAcquisition.FindByPredicate([&](const auto& Entry) { return Entry.Key == Target; });
			const double Started = Tracked ? Tracked->Value : Now;
			FocusAcquisition.Emplace(Target, Started);
			if (Now - Started < WoundLockSeconds) return;
		}
		Candidates.Add({Target, Alignment});
	};
	for (TActorIterator<AEm160> It(World); It; ++It)
	{
		if (!It->MonsterParts) continue;
		TArray<FName> Parts;
		It->MonsterParts->GetOpenWoundParts(Parts);
		for (FName Part : Parts) Consider({*It, Part, nullptr});
	}
	for (TActorIterator<ATrainingDummy> It(World); It; ++It)
		Consider({nullptr, NAME_None, nullptr, *It});
	for (TActorIterator<ABowProjectile> It(World); It; ++It)
		if (It->GetOwner() == &Hunter && It->CanFocusDetonate()) Consider({nullptr, NAME_None, *It});
	Candidates.StableSort([](const FCandidate& A, const FCandidate& B){ return A.Score > B.Score; });
	const int32 Limit = FMath::Clamp(Settings.FocusTargetLimit, 1, 12);
	// 旧目标继续优先，插箭只占自己的名额，不能挤掉触发追击所需的伤口。
    int32 WoundsLeft = Limit;
    int32 ArrowsLeft = FMath::Clamp(Settings.FocusArrowLimit, 0, 12);
    for (const FCandidate& Candidate : Candidates)
    {
        int32& Remaining = Candidate.Target.Embedded.IsValid() ? ArrowsLeft : WoundsLeft;
        if (Remaining <= 0) continue;
        FocusLocks.Add(Candidate.Target);
        --Remaining;
    }
}

bool UBowWeaponComponent::AcceptsFocusImpact(int32 VolleyId) const
{
	const AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
	const FHunterActionRow* Action = Hunter ? Hunter->GetCurrentActionData() : nullptr;
	return VolleyId != INDEX_NONE && FocusVolleyId == VolleyId && Action &&
		(Action->BowShot.FocusStage == EBowFocusStage::Gather || Action->BowShot.FocusStage == EBowFocusStage::Dragon);
}

void UBowWeaponComponent::RegisterFocusPin(ABowFocusArrow* Arrow, int32 VolleyId)
{
	if (IsValid(Arrow) && AcceptsFocusImpact(VolleyId)) FocusPins.AddUnique(Arrow);
}

void UBowWeaponComponent::UpdateFocusAction(float DeltaTime)
{
	if (FocusVolleyId == INDEX_NONE) return;
	AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
	const FHunterActionRow* Action = Hunter ? Hunter->GetCurrentActionData() : nullptr;
	if (!Action || Action->BowShot.FocusStage != EBowFocusStage::Gather) return;
	if (!bFocusReleased)
	{
		const bool bRelease = !Hunter->IsAimRequested() || !Hunter->IsCombatInputHeld(EHunterCombatInput::FocusStrike);
		FocusScanDelay -= DeltaTime;
		if (FocusScanDelay <= 0.f || bRelease)
		{
			RefreshFocusLocks(*Hunter, Action->BowShot);
			FocusScanDelay = .05f;
		}
		if (bRelease)
		{
			bFocusReleased = true;
			Hunter->SetWeaponAimHold(FocusVolleyId, false);
			const bool bHasWound = FocusLocks.ContainsByPredicate([](const FBowFocusTarget& Target)
			{
				FVector Location;
				return (Target.Monster.IsValid() || Target.Dummy.IsValid()) && Target.GetLocation(Location);
			});
			if (bHasWound) QueueShot(*Action);
		}
	}
	// 掉帧时放箭和追击通知可能落在同一帧，要先把本帧已提交的箭生成。
	if (bFocusFollowUpReady && bShotQueued && PendingShots.IsEmpty())
	{
		PendingFocusImpacts.RemoveAll([](const auto& Arrow)
		{
			return !Arrow.IsValid() || Arrow->IsActorBeingDestroyed() || Arrow->GetAttachParentActor();
		});
		// 短收招在远距离会先于箭到达。只为飞向开放伤口的箭等待，撞墙后立即恢复。
		const bool bWait = !PendingFocusImpacts.IsEmpty() &&
			GetWorld()->GetTimeSeconds() < FocusImpactDeadline;
		if (bWait != bWaitingForFocusImpact)
		{
			bWaitingForFocusImpact = bWait;
			Hunter->SetWeaponAimHold(FocusVolleyId, bWait);
		}
		if (bWait) return;
		const FName FollowUp = Action->BowShot.FocusFollowUpAction;
		bFocusFollowUpReady = false;
		Hunter->TryWeaponFollowUp(this, FocusVolleyId, FollowUp);
	}
}

bool UBowWeaponComponent::LaunchFocusShot(const FPendingBowShot& Shot, const FVector& Origin, const FTransform& Visual)
{
	if (Shot.Settings.FocusStage == EBowFocusStage::None) return false;
	FActorSpawnParameters Params;
	Params.Owner = GetOwner();
	Params.Instigator = Cast<APawn>(GetOwner());
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (Shot.Settings.FocusStage == EBowFocusStage::Gather)
	{
		for (const FBowFocusTarget& Target : Shot.FocusLocks)
		{
			if (Target.Embedded.IsValid()) continue;
			FVector Point;
			if (!Target.GetLocation(Point)) continue;
			const FVector Direction = (Point - Origin).GetSafeNormal();
			if (Direction.IsNearlyZero()) continue;
			auto* Arrow = GetWorld()->SpawnActor<ABowFocusArrow>(Origin, Direction.Rotation(), Params);
			if (!Arrow) continue;
			Arrow->SetArrowVisual(Shot.Settings.ArrowMesh.Get(), Visual);
			Arrow->SetFocusTarget(Target, this, Shot.FocusVolleyId);
			Arrow->InitializeShot(Direction, Shot.Settings.InitialSpeed, Shot.Damage, Shot.Settings.MaxTravelDistance);
			if ((Target.Monster.IsValid() || Target.Dummy.IsValid()) && Shot.FocusVolleyId == FocusVolleyId && !Arrow->IsActorBeingDestroyed())
			{
				PendingFocusImpacts.Add(Arrow);
				FocusImpactDeadline = GetWorld()->GetTimeSeconds() + Shot.Settings.MaxTravelDistance / Shot.Settings.InitialSpeed + .15f;
			}
		}
		return true;
	}
	const AHunterCharacter* Hunter = CastChecked<AHunterCharacter>(GetOwner());
	const FVector Direction = Hunter->IsAimRequested() ? (Shot.TargetPoint - Origin).GetSafeNormal()
		: Hunter->GetActorForwardVector();
	if (Direction.IsNearlyZero()) return true;
	auto* Dragon = GetWorld()->SpawnActor<ABowProjectile>(Origin, Direction.Rotation(), Params);
	if (Dragon)
	{
		Dragon->SetArrowVisual(Shot.Settings.ArrowMesh.Get(), Visual);
		Dragon->EnablePiercing();
		Dragon->EnableEmbeddedDetonation();
		Dragon->InitializeShot(Direction, Shot.Settings.InitialSpeed, Shot.Damage, Shot.Settings.MaxTravelDistance);
		for (const auto& Pin : Shot.FocusPins)
			if (Pin.IsValid()) Pin->ScheduleExplosion();
		for (const FBowFocusTarget& Target : Shot.FocusLocks)
			if (ABowProjectile* Mark = Target.Embedded.Get()) Mark->DetonateEmbedded();
	}
	return true;
}
