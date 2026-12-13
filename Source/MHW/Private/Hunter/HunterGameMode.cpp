#include "Hunter/HunterGameMode.h"
#include "Hunter/HunterCharacter.h"
#include "Hunter/HunterPlayerController.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "Em160.h"
#include "Combat/MonsterBlastArea.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

AHunterGameMode::AHunterGameMode()
{
	DefaultPawnClass = AHunterCharacter::StaticClass();
	PlayerControllerClass = AHunterPlayerController::StaticClass();
}

AEm160* AHunterGameMode::GetHuntTarget() const
{
    return Target.Get();
}

void AHunterGameMode::StartPlay()
{
    Super::StartPlay();
    // PIE 和关卡重开时，玩家控制的 Pawn 可能晚于 GameMode 出现。
    GetWorldTimerManager().SetTimer(FindParticipantsTimer, this, &AHunterGameMode::BindParticipants, 0.25f, true);
    BindParticipants();
}

void AHunterGameMode::BindParticipants()
{
    AHunterCharacter* Player = Cast<AHunterCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (!Player) return;
    AEm160* Nearest = nullptr;
    for (TActorIterator<AEm160> It(GetWorld()); It; ++It)
    {
        if (!Nearest || Player->GetSquaredDistanceTo(*It) < Player->GetSquaredDistanceTo(Nearest))
            Nearest = *It;
    }
    if (!Nearest) return;

    GetWorldTimerManager().ClearTimer(FindParticipantsTimer);
    Target = Nearest;
    Hunter = Player;
    Player->OnDefeated.AddUObject(this, &AHunterGameMode::HandleHunterDefeated);
    Nearest->MonsterState->OnStateChanged.AddUObject(this, &AHunterGameMode::HandleTargetState);
    if (Player->IsDead()) HandleHunterDefeated();
    else HandleTargetState(EMonsterState::Idle, Nearest->MonsterState->GetState());
}

void AHunterGameMode::HandleTargetState(EMonsterState Previous, EMonsterState Current)
{
    if (Current == EMonsterState::Dead) FinishHunt(EHuntPhase::Won);
    else if (Phase == EHuntPhase::Tracking && Current == EMonsterState::Combat) Phase = EHuntPhase::Fighting;
}

void AHunterGameMode::HandleHunterDefeated()
{
    FinishHunt(EHuntPhase::Lost);
}

void AHunterGameMode::FinishHunt(EHuntPhase Result)
{
    if (Phase == EHuntPhase::Won || Phase == EHuntPhase::Lost) return;
    Phase = Result;
    for (TActorIterator<AMonsterBlastArea> It(GetWorld()); It; ++It)
    {
        if (It->GetOwner() == Target.Get()) It->Destroy();
    }
    // 等这一击的采样和伤害回调返回，再结束战斗动作。
    GetWorldTimerManager().SetTimerForNextTick(this, &AHunterGameMode::EndCombat);
}

void AHunterGameMode::EndCombat()
{
    if (Phase == EHuntPhase::Lost && Target.IsValid() && Target->MonsterState->GetState() != EMonsterState::Dead)
    {
        if (AAIController* AI = Cast<AAIController>(Target->GetController()))
        {
            if (UBrainComponent* Brain = AI->GetBrainComponent()) Brain->StopLogic(TEXT("Hunter defeated"));
            AI->StopMovement();
        }
        Target->StopAction();
    }
}

void AHunterGameMode::RetryHunt()
{
    if (bRetryRequested || (Phase != EHuntPhase::Lost && Phase != EHuntPhase::Won)) return;
    bRetryRequested = true;
    UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}

void AHunterGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearAllTimersForObject(this);
    if (Target.IsValid()) Target->MonsterState->OnStateChanged.RemoveAll(this);
    if (Hunter.IsValid()) Hunter->OnDefeated.RemoveAll(this);
    Super::EndPlay(Reason);
}
