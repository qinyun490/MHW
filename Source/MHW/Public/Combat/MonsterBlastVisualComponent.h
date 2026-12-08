#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "MonsterBlastVisualComponent.generated.h"

class UDecalComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** 地面龙气与爆流的表现。计时与命中由范围攻击 Actor 负责。 */
UCLASS()
class MHW_API UMonsterBlastVisualComponent : public USceneComponent
{
    GENERATED_BODY()

public:
    UMonsterBlastVisualComponent();

    void StartWarning(float Radius, float Delay, bool bGrounded);
    void PlayBurst();
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    void UpdateEffect();

    UPROPERTY() TObjectPtr<UMaterialInterface> GroundMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> PlumeMaterial;
    UPROPERTY() TObjectPtr<UStaticMesh> Plane;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Ground;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Plume;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> PlumeCard;
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Glow;

    float BlastRadius = 0.f;
    float WarningDuration = 0.f;
    float Elapsed = 0.f;
    bool bBurst = false;
    bool bOnGround = true;
};
