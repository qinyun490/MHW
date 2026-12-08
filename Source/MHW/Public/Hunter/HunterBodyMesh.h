#pragma once
#include "Components/SkeletalMeshComponent.h"
#include "HunterBodyMesh.generated.h"

UCLASS()
class MHW_API UHunterBodyMesh : public USkeletalMeshComponent
{
    GENERATED_BODY()
protected:
    virtual void FinalizeBoneTransform() override;
};
