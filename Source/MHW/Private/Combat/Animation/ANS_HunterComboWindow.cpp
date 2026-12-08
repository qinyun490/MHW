#include "Combat/Animation/ANS_HunterComboWindow.h"

#include "Animation/AnimNotifies/AnimNotify.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Hunter/HunterCharacter.h"

UANS_HunterComboWindow::UANS_HunterComboWindow()
{
	bIsNativeBranchingPoint = true;
}

void UANS_HunterComboWindow::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload)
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
	if (Hunter && MeshComp == Hunter->GetMesh())
	{
		Hunter->BeginComboInputWindow(Payload.MontageInstanceID, WindowIndex);
	}
}

void UANS_HunterComboWindow::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload)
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
	if (Hunter && MeshComp == Hunter->GetMesh())
	{
		Hunter->EndComboInputWindow(Payload.MontageInstanceID, WindowIndex, Payload.bReachedEnd);
	}
}