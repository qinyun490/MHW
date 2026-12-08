#include "Combat/Animation/AN_HunterWeaponEvent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Hunter/HunterCharacter.h"

UAN_HunterWeaponEvent::UAN_HunterWeaponEvent()
{
	bIsNativeBranchingPoint = true;
}

void UAN_HunterWeaponEvent::BranchingPointNotify(FBranchingPointNotifyPayload& Payload)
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
	Hunter->HandleWeaponActionEvent(EventName, Payload.MontageInstanceID);
}