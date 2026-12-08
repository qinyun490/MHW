#pragma once

#include "Blueprint/UserWidget.h"
#include "Combat/AttackResolutionTypes.h"
#include "CombatHUD.generated.h"

class AEm160;
class AHunterCharacter;
class UImage;
class UProgressBar;
class UTextBlock;
class UChargeBladeWeaponComponent;

UCLASS(Abstract)
class MHW_API UHunterVitalsWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void Refresh(const AHunterCharacter* Hunter);
protected:
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UProgressBar> HealthBar;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UProgressBar> StaminaBar;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> HealthValue;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> StaminaValue;
};

UCLASS(Abstract)
class MHW_API UMonsterVitalsWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void Refresh(const AEm160* Monster);
protected:
    UPROPERTY(EditDefaultsOnly, Category="目标") FText MonsterName = NSLOCTEXT("CombatHUD","Arkveld","锁刃龙");
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> MonsterTitle;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UProgressBar> HealthBar;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> HealthValue;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> StateLabel;
};

UCLASS(Abstract)
class MHW_API UChargeBladeStatusWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void Refresh(const UChargeBladeWeaponComponent* Blade);
protected:
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UImage> ShieldIcon;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UImage> SwordIcon;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UImage> AxeIcon;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UProgressBar> EnergyBar;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> PhialValue;
    UPROPERTY(EditDefaultsOnly, Category="强化图标") FLinearColor ActiveTint = FLinearColor(1.f,.12f,.045f);
    UPROPERTY(EditDefaultsOnly, Category="强化图标") FLinearColor InactiveTint = FLinearColor(.48f,.49f,.48f);
};

UCLASS(Abstract)
class MHW_API UCombatHUD : public UUserWidget
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="目标") void SetMonsterTarget(AEm160* Target);
protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float DeltaSeconds) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
        FSlateWindowElementList& DrawElements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UHunterVitalsWidget> HunterVitals;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UMonsterVitalsWidget> MonsterVitals;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UChargeBladeStatusWidget> ChargeBladeStatus;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> HunterActionLabel;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> MonsterActionLabel;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> BowStatusLabel;
    UPROPERTY(EditDefaultsOnly, Category="集中|伤口", meta=(DisplayName="伤口标记颜色"))
    FLinearColor FocusWoundColor = FLinearColor(1.0f, 0.055f, 0.025f);
    UPROPERTY(Transient, BlueprintReadOnly, Category="集中|伤口", meta=(DisplayName="当前可见伤口（界面坐标）"))
    float FocusReticleAlpha = 0.f;
    bool bBowFocusScanning = false;
    TArray<FVector2D> VisibleWoundPositions;
private:
    struct FDamageNumber
    {
        FVector WorldPosition;
        FText Text;
        float Age = 0.f;
        float HorizontalOffset = 0.f;
        bool bAdditional = false;
    };
    void AddDamageNumber(const FAttackHitRequest& Request, const FAttackDamageResult& Result);
    TArray<FDamageNumber> DamageNumbers;
    void Refresh();
    void ProjectAimMarkers(const FGeometry& Geometry, TArray<FVector2D>& Wounds, TArray<FVector2D>& BowLocks) const;
    TArray<FVector2D> BowLockPositions;
    TWeakObjectPtr<AEm160> MonsterTarget;
    double NextSearchTime = 0.;
    FTimerHandle RefreshTimer;
};
