#include "Combat/Components/MonsterPartComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Hunter/HunterCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "ReferenceSkeleton.h"
#include "Engine/HitResult.h"

namespace
{
	bool TryGetWoundContactPoint(const USkeletalMeshComponent& Mesh, const FHitResult& Hit, FVector& OutPoint)
	{
		if (!Hit.bStartPenetrating)
		{
			OutPoint = Hit.ImpactPoint;
			return !OutPoint.ContainsNaN();
		}

		// 初始重叠只给出采样形状的中心，不能将它当作怪物皮肤上的命中点。
		const FBodyInstance* Body = Mesh.GetBodyInstance(Hit.BoneName, false);
		if (!Body || Hit.Location.ContainsNaN()) return false;
		const float Distance = Body->GetDistanceToBody(Hit.Location, OutPoint);
		if (Distance > 0.f) return !OutPoint.ContainsNaN();
		if (Distance < 0.f) return false;

		// 采样中心已经在碰撞体内：从该侧体外沿脱离法线回查，只检测这块 Body。
		const FBox Bounds = Body->GetBodyBounds();
		FVector Outward = Hit.Normal.GetSafeNormal();
		if (Outward.IsNearlyZero()) Outward = (Hit.Location - Bounds.GetCenter()).GetSafeNormal();
		if (Outward.IsNearlyZero()) return false;
		const FVector Outside = Hit.Location + Outward * (Bounds.GetSize().Size() + 1.);
		FHitResult Surface;
		if (!Body->LineTrace(Surface, Outside, Hit.Location, false)) return false;
		OutPoint = Surface.ImpactPoint;
		return !OutPoint.ContainsNaN();
	}
}

UMonsterPartComponent::UMonsterPartComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/Combat/Materials/M_Wound.M_Wound"));
	WoundMaterial = Material.Object;
}

void UMonsterPartComponent::SpawnWoundVisual(FName PartId, FName Bone, const FVector& Point, const FVector& Normal)
{
	USkeletalMeshComponent* Mesh = MappedMesh.Get();
	if (!Mesh || !WoundMaterial || GetNetMode() == NM_DedicatedServer) return;

	const FVector Outward = Normal.GetSafeNormal();
	if (Outward.IsNearlyZero()) return;
	UDecalComponent* Decal = NewObject<UDecalComponent>(GetOwner());
	Decal->SetupAttachment(Mesh, Bone);
	Decal->SetAbsolute(false, false, true);
	Decal->DecalSize = FVector(9.f, 16.f, 16.f);
	Decal->SetDecalMaterial(WoundMaterial);
	Decal->RegisterComponent();
	Decal->SetWorldLocationAndRotation(Point + Outward * 2.f, (-Outward).Rotation());
	Decal->CreateDynamicMaterialInstance();
	WoundVisuals.Add(PartId, Decal);
	SetComponentTickEnabled(true);
}

void UMonsterPartComponent::ClearWoundVisuals()
{
	for (const auto& Entry : WoundVisuals)
		if (IsValid(Entry.Value)) Entry.Value->DestroyComponent();
	WoundVisuals.Reset();
	WoundFadeElapsed.Reset();
	SetComponentTickEnabled(false);
}

void UMonsterPartComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	FVector Eye, Ray;
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const auto* Hunter = Player ? Cast<AHunterCharacter>(Player->GetPawn()) : nullptr;
	const bool bAiming = Hunter && Hunter->IsAimRequested() && Hunter->GetCenterAimRay(Eye, Ray);
	for (auto It = WoundVisuals.CreateIterator(); It; ++It)
	{
		UDecalComponent* Decal = It.Value();
		const FName Part = It.Key();
		const bool bOpen = HasOpenWound(Part);
		float Opacity = 1.f;
		float Glow = 1.5f;
		if (!bOpen)
		{
			float& Elapsed = WoundFadeElapsed.FindOrAdd(Part);
			Elapsed += DeltaTime;
			Opacity = 1.f - FMath::Clamp(Elapsed / .45f, 0.f, 1.f);
			Glow = 6.f * Opacity;
		}
		else if (bAiming)
		{
			const FVector Delta = Decal->GetComponentLocation() - Eye;
			if (FVector::DotProduct(Ray, Delta.GetSafeNormal()) > .985f &&
				IsWoundVisibleFrom(Eye, Decal->GetComponentLocation(), Hunter))
				Glow = 4.f;
		}
		if (Opacity <= 0.f)
		{
			Decal->DestroyComponent();
			WoundFadeElapsed.Remove(Part);
			It.RemoveCurrent();
		}
		else if (auto* Material = Cast<UMaterialInstanceDynamic>(Decal->GetDecalMaterial()))
		{
			Material->SetScalarParameterValue(TEXT("Glow"), Glow);
			Material->SetScalarParameterValue(TEXT("Opacity"), Opacity);
		}
	}
	if (WoundVisuals.IsEmpty()) SetComponentTickEnabled(false);
}

FName UMonsterPartComponent::FindPartForBodyBone(FName BodyBoneName) const
{
	const FName* FoundPart = BodyBoneToPart.Find(BodyBoneName);
	
	if (FoundPart)
	{
		return *FoundPart;
	}

	return NAME_None;
}

void UMonsterPartComponent::BuildPartMapping(USkeletalMeshComponent* Mesh)
{
	ClearWoundVisuals();
	BodyBoneToPart.Reset();
	MappedMesh = Mesh;

	if (!Mesh) return;

	USkeletalMesh* MeshAsset = Mesh->GetSkeletalMeshAsset();
	UPhysicsAsset* PhysicsAsset = Mesh->GetPhysicsAsset();

	if (!MeshAsset || !PhysicsAsset) return;

	const FReferenceSkeleton& Skeleton = MeshAsset->GetRefSkeleton();

	for (const TObjectPtr<USkeletalBodySetup>& BodySetup : PhysicsAsset->SkeletalBodySetups)
	{
		const USkeletalBodySetup* Body = BodySetup.Get();

		if (!Body) continue;

		int32 BoneIndex = Skeleton.FindBoneIndex(Body->BoneName);

		while (BoneIndex != INDEX_NONE)
		{
			const FName BoneName = Skeleton.GetBoneName(BoneIndex);
			bool bFoundPart = false;

			for (const FMonsterPartDefinition& Definition : PartDefinitions)
			{
				if (Definition.PartId.IsNone())
				{
					continue;
				}

				if (Definition.RootBoneName == BoneName)
				{
					// 父骨骼用于判断归属，映射的键始终是当前 Body 自己的骨骼名。
					BodyBoneToPart.Add(Body->BoneName, Definition.PartId);
					bFoundPart = true;
					break;
				}
			}

			if (bFoundPart)
			{
				break;
			}

			BoneIndex = Skeleton.GetParentIndex(BoneIndex);
		}
	}
}

void UMonsterPartComponent::ResetPartStates()
{
	ClearWoundVisuals();
	PartStates.Reset();

	for (const FMonsterPartDefinition& Definition : PartDefinitions)
	{
		if (Definition.PartId.IsNone())
		{
			continue;
		}

		PartStates.FindOrAdd(Definition.PartId);
	}
}

const FMonsterPartDefinition* UMonsterPartComponent::FindPartDefinition(FName PartId) const
{
	return PartDefinitions.FindByPredicate([PartId](const FMonsterPartDefinition& Definition)
	{
		return Definition.PartId == PartId;
	});
}

bool UMonsterPartComponent::ApplyPartDamage(FName PartId, float Damage)
{
	if (!FMath::IsFinite(Damage) || Damage <= 0.f)
	{
		return false;
	}

	FMonsterPartRuntimeState* State = PartStates.Find(PartId);

	if (!State || State->bBroken)
	{
		return false;
	}

	const FMonsterPartDefinition* Definition = FindPartDefinition(PartId);

	if (!Definition || !FMath::IsFinite(Definition->BreakThreshold) || Definition->BreakThreshold <= 0.f)
	{
		return false;
	}
	
	State->AccumulatedBreakDamage += Damage;
	if (Definition->BreakThreshold > State->AccumulatedBreakDamage) return false;
	State->bBroken = true;
	OnPartBroken.Broadcast(PartId);
	return true;
}

void UMonsterPartComponent::AccumulateWoundDamage(const FHitResult& Hit, float Damage)
{
	const FName PartId = FindPartFromHit(Hit);
	FMonsterPartRuntimeState* State = PartStates.Find(PartId);
	const USkeletalMeshComponent* Mesh = MappedMesh.Get();
	if (!State || State->WoundState != EMonsterWoundState::Closed || !Mesh || !FMath::IsFinite(Damage) || Damage <= 0.f) return;

	const FMonsterPartDefinition* Definition = FindPartDefinition(PartId);
	if (!Definition || !FMath::IsFinite(Definition->WoundThreshold) || Definition->WoundThreshold <= 0.f) return;

	FVector ContactPoint;
	State->AccumulatedWoundDamage = FMath::Min(State->AccumulatedWoundDamage + Damage, Definition->WoundThreshold);
	if (State->AccumulatedWoundDamage < Definition->WoundThreshold || !TryGetWoundContactPoint(*Mesh, Hit, ContactPoint)) return;

	// 记录开伤当下的接触点。随后转头、倒地时由同一块骨骼带着标记移动。
	State->WoundBone = Hit.BoneName;
	State->WoundBoneLocalPosition = Mesh->GetSocketTransform(Hit.BoneName).InverseTransformPosition(ContactPoint);
	State->WoundState = EMonsterWoundState::Open;
	SpawnWoundVisual(PartId, Hit.BoneName, ContactPoint, Hit.bStartPenetrating ? Hit.Normal : Hit.ImpactNormal);
}

bool UMonsterPartComponent::TryConsumeOpenWound(FName PartId)
{
	FMonsterPartRuntimeState* State = PartStates.Find(PartId);
	if (!State || State->WoundState != EMonsterWoundState::Open) return false;
	State->WoundState = EMonsterWoundState::Destroyed;
	return true;
}

float UMonsterPartComponent::GetWoundAimRadius(FName PartId) const
{
	const FMonsterPartDefinition* Definition = FindPartDefinition(PartId);
	return Definition ? FMath::Max(0.f, Definition->WoundHitRadius) : 0.f;
}

bool UMonsterPartComponent::IsWoundVisibleFrom(const FVector& EyeLocation, const FVector& WoundLocation, const AActor* Viewer) const
{
	const UWorld* World = GetWorld();
	if (!World) return false;
	FCollisionQueryParams Sight(SCENE_QUERY_STAT(FocusWoundVisibility), false, Viewer);
	if (const ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		Sight.AddIgnoredComponent(Character->GetCapsuleComponent());
	}
	FHitResult Obstruction;
	if (!World->LineTraceSingleByChannel(Obstruction, EyeLocation, WoundLocation, ECC_Visibility, Sight)) return true;

	// 镜头可能先擦到伤口附近的表面，远处的躯干或墙仍应挡住视线。
	constexpr float SurfaceTolerance = 22.f;
	return Obstruction.GetComponent() == MappedMesh.Get() &&
		FVector::DistSquared(Obstruction.ImpactPoint, WoundLocation) <= FMath::Square(SurfaceTolerance);
}

bool UMonsterPartComponent::HasOpenWound(FName PartId) const
{
	const FMonsterPartRuntimeState* State = PartStates.Find(PartId);
	return State && State->WoundState == EMonsterWoundState::Open;
}

bool UMonsterPartComponent::GetOpenWoundLocation(FName PartId, FVector& OutLocation) const
{
	return HasOpenWound(PartId) && GetRecordedWoundLocation(PartId, OutLocation);
}

bool UMonsterPartComponent::GetRecordedWoundLocation(FName PartId, FVector& OutLocation) const
{
	const FMonsterPartRuntimeState* State = PartStates.Find(PartId);
	const USkeletalMeshComponent* Mesh = MappedMesh.Get();
	if (!State || State->WoundBone.IsNone() || !Mesh) return false;
	OutLocation = Mesh->GetSocketTransform(State->WoundBone).TransformPosition(State->WoundBoneLocalPosition);
	return true;
}

void UMonsterPartComponent::GetOpenWoundParts(TArray<FName>& OutPartIds) const
{
	OutPartIds.Reset();
	for (const TPair<FName, FMonsterPartRuntimeState>& Entry : PartStates)
	{
		if (Entry.Value.WoundState == EMonsterWoundState::Open) OutPartIds.Add(Entry.Key);
	}
}

void UMonsterPartComponent::GetOpenWoundLocations(TArray<FVector>& OutLocations) const
{
	OutLocations.Reset();
	for (const TPair<FName, FMonsterPartRuntimeState>& Entry : PartStates)
	{
		FVector Location;
		if (GetOpenWoundLocation(Entry.Key, Location)) OutLocations.Add(Location);
	}
}

void UMonsterPartComponent::ClearOpenWounds()
{
	for (TPair<FName, FMonsterPartRuntimeState>& Entry : PartStates)
	{
		if (Entry.Value.WoundState == EMonsterWoundState::Open)
			Entry.Value.WoundState = EMonsterWoundState::Destroyed;
	}
}

FName UMonsterPartComponent::FindPartFromHit(const FHitResult& Hit) const
{
	USkeletalMeshComponent* Mesh = MappedMesh.Get();

	if (!Mesh || Hit.GetComponent() != Mesh)
	{
		return NAME_None;
	}

	if (Hit.BoneName.IsNone())
	{
		return NAME_None;
	}

	return FindPartForBodyBone(Hit.BoneName);
}

bool UMonsterPartComponent::IsChainBlade(FName PartId) const
{
    for (const FMonsterPartDefinition& Definition : PartDefinitions)
    {
        if (Definition.PartId == PartId) return Definition.bIsChainBlade;
    }
    return false;
}

FName UMonsterPartComponent::GetPartRootBone(FName PartId) const
{
    for (const FMonsterPartDefinition& Definition : PartDefinitions)
        if (Definition.PartId == PartId) return Definition.RootBoneName;
    return NAME_None;
}

EMonsterControlType UMonsterPartComponent::GetBreakReaction(FName PartId) const
{
	for (const FMonsterPartDefinition& Definition : PartDefinitions)
	{
		if (Definition.PartId == PartId)
		{
			if (Definition.BreakReaction == EMonsterControlType::Topple) return Definition.BreakReaction;
            // 其余历史控制类型沿用硬直。
            return Definition.BreakReaction == EMonsterControlType::None
                ? EMonsterControlType::None : EMonsterControlType::Flinch;
		}
	}

	return EMonsterControlType::None;
}

float UMonsterPartComponent::CalculatePartHitDamage(FName PartId, float IncomingDamage) const
{
	if (!FMath::IsFinite(IncomingDamage) || IncomingDamage <= 0.f)
	{
		return 0.f;
	}
	for (const FMonsterPartDefinition& Definition : PartDefinitions)
	{
		if (Definition.PartId != PartId)
		{
			continue;
		}
		const float Damage = IncomingDamage * Definition.DamageMultiplier;
		return FMath::IsFinite(Damage) && Damage > 0.f ? Damage : 0.f;
	}
	return 0.f;
}
