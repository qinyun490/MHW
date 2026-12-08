#pragma once
#include "GameFramework/Actor.h"
#include "Combat/AttackHitReceiver.h"
#include "TrainingDummy.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UDecalComponent;
class UMaterialInstanceDynamic;

UCLASS(Blueprintable, meta=(DisplayName="测试木桩"))
class MHW_API ATrainingDummy : public AActor, public IAttackHitReceiver
{
    GENERATED_BODY()

public:
    ATrainingDummy();
    bool GetOpenWoundLocation(FVector& OutPoint) const;
    bool IsWoundVisibleFrom(const FVector& Eye, const FVector& Point, const AActor* Viewer) const;
    bool TryBreakFocusedWound();
    float GetWoundAimRadius() const { return WoundAimRadius; }

    void Tick(float DeltaSeconds) override;
    virtual FAttackHitResolution EvaluateAttackHit(const FAttackHitRequest& Request) const override;
    virtual bool CommitAttackHit(const FAttackHitRequest& Request, const FAttackHitResolution& Resolution) override;

protected:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="木桩")
    TObjectPtr<UBoxComponent> HitBox;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="木桩")
    TObjectPtr<UStaticMeshComponent> Mesh;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="木桩")
    float TotalDamageReceived = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="木桩|伤口", meta=(ClampMin="1", DisplayName="出伤所需伤害"))
    float WoundOpenDamage = 30.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="木桩|伤口", meta=(ClampMin="1", DisplayName="破伤所需伤害"))
    float WoundBreakDamage = 30.f;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="木桩|伤口")
    TObjectPtr<UDecalComponent> WoundDecal;

    UPROPERTY(EditAnywhere, Category="木桩|伤口", meta=(ClampMin="1", DisplayName="伤口瞄准半径"))
    float WoundAimRadius = 35.f;

private:
    void ApplyWoundDamage(float Damage, const FHitResult& Hit);
    void PlaceWoundDecal(const FHitResult& Hit);

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> WoundMaterial;

    enum class EWoundPhase : uint8 { Closed, Open, Fading };
    EWoundPhase WoundPhase = EWoundPhase::Closed;
    float PhaseDamage = 0.f;
    float FadeElapsed = 0.f;
};
