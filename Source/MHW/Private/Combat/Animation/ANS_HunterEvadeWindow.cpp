#include "Combat/Animation/ANS_HunterEvadeWindow.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Hunter/HunterCharacter.h"

UANS_HunterEvadeWindow::UANS_HunterEvadeWindow()
{
    bIsNativeBranchingPoint = true;
}

void UANS_HunterEvadeWindow::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload)
{
    SetWindow(Payload, true);
}

void UANS_HunterEvadeWindow::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload)
{
    SetWindow(Payload, false);
}

void UANS_HunterEvadeWindow::SetWindow(FBranchingPointNotifyPayload& Payload, bool bOpen) const
{
    USkeletalMeshComponent* Mesh = Payload.SkelMeshComponent;
    if (!Mesh || !Mesh->GetWorld() || !Mesh->GetWorld()->IsGameWorld()) return;

    AHunterCharacter* Hunter = Cast<AHunterCharacter>(Mesh->GetOwner());
    if (Hunter && Mesh == Hunter->GetMesh())
    {
        Hunter->SetEvadeWindow(Payload.MontageInstanceID, *this, bOpen);
    }
}
