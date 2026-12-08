#include "AI/Em160AIController.h"
#include "Em160.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Enum.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BrainComponent.h"

namespace Em160Blackboard
{
    const FName MonsterState(TEXT("MonsterState"));
    const FName ControlType(TEXT("ControlType"));
    const FName TargetActor(TEXT("TargetActor"));
    const FName SpecialAction(TEXT("SpecialAction"));
    const FName CombatMode(TEXT("CombatMode"));
    const FName EnergyMode(TEXT("EnergyMode"));
}
void AEm160AIController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);
    AEm160* Monster = Cast<AEm160>(InPawn);
    if (!Monster || !Monster->MonsterState) return;
    if (!BehaviorTreeAsset || !BehaviorTreeAsset->BlackboardAsset)
    {
        UE_LOG(LogTemp, Warning, TEXT("Em160: configure BehaviorTree and Blackboard."));
        return;
    }
    UBlackboardComponent* BB = nullptr;
    if (!UseBlackboard(BehaviorTreeAsset->BlackboardAsset.Get(), BB) || !BB) return;
    for (const FName Key : {Em160Blackboard::MonsterState, Em160Blackboard::ControlType, Em160Blackboard::SpecialAction})
    {
        if (BB->GetKeyType(BB->GetKeyID(Key)) != UBlackboardKeyType_Enum::StaticClass())
        {
            UE_LOG(LogTemp, Warning, TEXT("Em160: Blackboard requires Enum key %s."), *Key.ToString());
            return;
        }
    }
    // CombatMode is the only mode key for new trees. EnergyMode below is a derived legacy view.
    for (const FName Key : {Em160Blackboard::CombatMode})
    {
        if (BB->GetKeyType(BB->GetKeyID(Key)) != UBlackboardKeyType_Enum::StaticClass())
            UE_LOG(LogTemp, Warning, TEXT("Em160: add optional Enum key %s to route combat modes."), *Key.ToString());
    }
    UMonsterStateComponent* State = Monster->MonsterState.Get();
    State->OnStateChanged.RemoveAll(this);
    State->OnCombatSettingsChanged.RemoveAll(this);
    State->OnStateChanged.AddUObject(this, &AEm160AIController::HandleMonsterStateChanged);
    State->OnCombatSettingsChanged.AddUObject(this, &AEm160AIController::SyncMonsterStateToBlackboard);
    SyncMonsterStateToBlackboard();
    if (!RunBehaviorTree(BehaviorTreeAsset.Get()))
    {
        State->OnStateChanged.RemoveAll(this);
        State->OnCombatSettingsChanged.RemoveAll(this);
        UE_LOG(LogTemp, Warning, TEXT("Em160: BehaviorTree failed to start."));
    }
}
void AEm160AIController::OnUnPossess()
{
    if (AEm160* Monster = Cast<AEm160>(GetPawn()); Monster && Monster->MonsterState)
    {
        Monster->MonsterState->OnStateChanged.RemoveAll(this);
        Monster->MonsterState->OnCombatSettingsChanged.RemoveAll(this);
    }
    if (UBrainComponent* Brain = GetBrainComponent()) Brain->StopLogic(TEXT("Unpossessed"));
    StopMovement();
    Super::OnUnPossess();
}
void AEm160AIController::HandleMonsterStateChanged(EMonsterState PreviousState, EMonsterState NewState)
{
    SyncMonsterStateToBlackboard();
}
void AEm160AIController::SyncMonsterStateToBlackboard()
{
    const AEm160* Monster = Cast<AEm160>(GetPawn());
    UBlackboardComponent* BB = GetBlackboardComponent();
    if (!Monster || !Monster->MonsterState || !BB) return;
    const UMonsterStateComponent* State = Monster->MonsterState.Get();
    BB->PauseObserverNotifications();
    BB->SetValueAsEnum(Em160Blackboard::MonsterState, static_cast<uint8>(State->GetState()));
    BB->SetValueAsEnum(Em160Blackboard::ControlType, static_cast<uint8>(State->GetControlType()));
    BB->SetValueAsEnum(Em160Blackboard::SpecialAction, static_cast<uint8>(State->GetSpecialAction()));
    if (BB->GetKeyType(BB->GetKeyID(Em160Blackboard::CombatMode)) == UBlackboardKeyType_Enum::StaticClass())
        BB->SetValueAsEnum(Em160Blackboard::CombatMode, static_cast<uint8>(State->GetCombatMode()));
    if (BB->GetKeyType(BB->GetKeyID(Em160Blackboard::EnergyMode)) == UBlackboardKeyType_Enum::StaticClass())
        BB->SetValueAsEnum(Em160Blackboard::EnergyMode, static_cast<uint8>(State->GetEnergyMode()));
    BB->ResumeObserverNotifications(true);
}
bool AEm160AIController::SetTargetActor(AActor* NewTarget)
{
    UBlackboardComponent* BB = GetBlackboardComponent();
    if (!BB) return false;
    if (BB->GetKeyType(BB->GetKeyID(Em160Blackboard::TargetActor)) != UBlackboardKeyType_Object::StaticClass()) return false;
    if (!IsValid(NewTarget) || NewTarget == GetPawn())
    {
        BB->ClearValue(Em160Blackboard::TargetActor);
        return false;
    }
    BB->SetValueAsObject(Em160Blackboard::TargetActor, NewTarget);
    return BB->GetValueAsObject(Em160Blackboard::TargetActor) == NewTarget;
}
