#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WeaponDisplayStand.generated.h"

class AHunterCharacter;
class UHunterWeaponDefinition;
class USkeletalMeshComponent;

UCLASS(Blueprintable)
class MHW_API AWeaponDisplayStand : public AActor
{
    GENERATED_BODY()

public:
    AWeaponDisplayStand();
    virtual void OnConstruction(const FTransform& Transform) override;
    bool IsInReach(const AHunterCharacter& Hunter) const;
    bool Exchange(AHunterCharacter& Hunter);

private:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="展示台", meta=(DisplayName="台上武器", AllowPrivateAccess="true"))
    TObjectPtr<UHunterWeaponDefinition> DisplayedWeapon;

    UPROPERTY(EditAnywhere, Category="展示台", meta=(DisplayName="交互距离", ClampMin="1", Units="cm"))
    float InteractionDistance = 230.f;

    UPROPERTY(VisibleAnywhere, Category="展示台")
    TObjectPtr<USkeletalMeshComponent> PrimaryPreview;

    UPROPERTY(VisibleAnywhere, Category="展示台")
    TObjectPtr<USkeletalMeshComponent> SecondaryPreview;

    void RefreshDisplay();
};
