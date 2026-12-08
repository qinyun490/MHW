#include "Combat/Animation/ANS_HunterChargeSuccessWindow.h"

#include "Animation/AnimNotifies/AnimNotify.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Hunter/HunterCharacter.h"

UANS_HunterChargeSuccessWindow::UANS_HunterChargeSuccessWindow()
{
	bIsNativeBranchingPoint = true;
}

void UANS_HunterChargeSuccessWindow::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload)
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
		Hunter->BeginChargeSuccessWindow(Payload.MontageInstanceID);
	}
}

void UANS_HunterChargeSuccessWindow::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload)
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
		Hunter->EndChargeSuccessWindow(Payload.MontageInstanceID, Payload.bReachedEnd);
	}
}