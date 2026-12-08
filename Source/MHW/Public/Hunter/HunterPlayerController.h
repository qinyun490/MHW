#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Hunter/HunterCombatTypes.h"
#include "HunterPlayerController.generated.h"

class UCombatHUD;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

UCLASS()
class MHW_API AHunterPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:
	UPROPERTY(EditDefaultsOnly, Category="界面", meta=(DisplayName="战斗界面"))
    TSubclassOf<UCombatHUD> CombatHUDClass;
    UPROPERTY(Transient, BlueprintReadOnly, Category="界面")
    TObjectPtr<UCombatHUD> CombatHUD;

    virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void SetupInputComponent() override;

private:
	
	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Input")
	TObjectPtr<UInputAction> LookAction;
	
	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Input")
	TObjectPtr<UInputAction> SprintAction;
	
	UPROPERTY(EditDefaultsOnly, Category = "Hunter|Input")
	TMap<EHunterCombatInput, TObjectPtr<UInputAction>> CombatActions;

	void HandleCombatPressed(EHunterCombatInput Input);
	void HandleCombatReleased(EHunterCombatInput Input);
	void HandleCombatCanceled(EHunterCombatInput Input);
	void HandleMove(const FInputActionValue& Value);
	void HandleMoveStopped();
	void HandleLook(const FInputActionValue& Value);
	void HandleSprintStarted();
	void HandleSprintStopped();
    void HandleRetryHunt();
    void HandleWeaponExchange();
    void HandleCoatingSelection();
};
