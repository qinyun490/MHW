#include "Combat/Animation/AN_HunterChargeBegin.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Hunter/HunterCharacter.h"

UAN_HunterChargeBegin::UAN_HunterChargeBegin()
{
	bIsNativeBranchingPoint = true;
}

void UAN_HunterChargeBegin::BranchingPointNotify(FBranchingPointNotifyPayload& Payload)
{
	USkeletalMeshComponent* MeshComp = Payload.SkelMeshComponent;
	if (!MeshComp)
	{
		return;
	}
	const UWorld* World = MeshComp->GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	AHunterCharacter* Hunter = Cast<AHunterCharacter>(MeshComp->GetOwner());
	if (!Hunter || MeshComp != Hunter->GetMesh())
	{
		return;
	}
	Hunter->BeginCharge(Payload.MontageInstanceID);
}