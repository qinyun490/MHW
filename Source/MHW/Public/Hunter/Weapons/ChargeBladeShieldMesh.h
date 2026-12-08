#pragma once

#include "Components/SkeletalMeshComponent.h"
#include "ChargeBladeShieldMesh.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// The same shield can be driven by a form pose or a synchronized part montage.
UCLASS()
class MHW_API UChargeBladeShieldMesh : public USkeletalMeshComponent
{
    GENERATED_BODY()
public:
    UChargeBladeShieldMesh();
    void SetSawSwingActive(bool bActive);
    void PulseSaw(float ContactInterval);
    void StopSaw();
protected:
    virtual void FinalizeBoneTransform() override;
    virtual void OnUnregister() override;
private:
    void EnsureTrail();
    void AdvanceSpin(double Now);

    UPROPERTY()
    TObjectPtr<UStaticMesh> TrailPlane;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> TrailMaterial;
    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> EdgeTrail;

    bool bSwingActive = false;
    double LastPoseTime = -1.;
    double ContactEnd = -1.;
    float PhaseTurns = 0.f;
    float TurnsPerSecond = 0.f;
    float ContactSpeed = 3.25f;
    float CoastStartTurns = 0.f;
    double CoastStartTime = -1.;
    float CoastDuration = 0.f;
};
