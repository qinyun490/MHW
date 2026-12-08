#include "Combat/Animation/ANS_ShieldGuardWindow.h"

#include "Animation/AnimNotifies/AnimNotify.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Hunter/HunterCharacter.h"

UANS_ShieldGuardWindow::UANS_ShieldGuardWindow()
{
	bIsNativeBranchingPoint = true;
}

void UANS_ShieldGuardWindow::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload)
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
		Hunter->SetShieldGuardWindow(Payload.MontageInstanceID, *this, true);
	}
}

void UANS_ShieldGuardWindow::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload)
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
		Hunter->SetShieldGuardWindow(Payload.MontageInstanceID, *this, false);
	}
}
