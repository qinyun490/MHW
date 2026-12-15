#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "HunterGameMode.generated.h"

class AEm160;
class AHunterCharacter;
enum class EMonsterState : uint8;

UENUM(BlueprintType)
enum class EHuntPhase : uint8
{
    Tracking UMETA(DisplayName="寻找目标"),
    Fighting UMETA(DisplayName="交战中"),
    Won UMETA(DisplayName="讨伐成功"),
    Lost UMETA(DisplayName="猎人力尽")
};

UCLASS()
class MHW_API AHunterGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:

	AHunterGameMode();
    UFUNCTION(BlueprintPure, Category="狩猎")
    EHuntPhase GetHuntPhase() const { return Phase; }

    UFUNCTION(BlueprintPure, Category="狩猎")
    AEm160* GetHuntTarget() const;

    UFUNCTION(BlueprintCallable, Category="狩猎")
    void RetryHunt();

protected:
    virtual void StartPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    void BindParticipants();
    void HandleTargetState(EMonsterState Previous, EMonsterState Current);
    void HandleHunterDefeated();
    void FinishHunt(EHuntPhase Result);
    void EndCombat();
    TWeakObjectPtr<AEm160> Target;
    TWeakObjectPtr<AHunterCharacter> Hunter;
    FTimerHandle FindParticipantsTimer;
    EHuntPhase Phase = EHuntPhase::Tracking;
    bool bRetryRequested = false;
};
