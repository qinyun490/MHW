#include "AI/BTTask_PlayAction.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Em160.h"
#include "Animation/AnimMontage.h"
#include "MotionWarpingComponent.h"
#include "BehaviorTree/BlackboardComponent.h"

UBTTask_PlayAction::UBTTask_PlayAction()
{
    NodeName = TEXT("Play Monster Action");

    bCreateNodeInstance = true;
    bNotifyTick = true;
    bNotifyTaskFinished = true;
}

EBTNodeResult::Type UBTTask_PlayAction::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    ClearBinding();

    AAIController* Controller = OwnerComp.GetAIOwner();
    AEm160* Monster = Controller ? Cast<AEm160>(Controller->GetPawn()) : nullptr;

    if (!IsValid(Monster))
    {
        return EBTNodeResult::Failed;
    }

    Monster->MonsterState->TryStartPendingRoar();
    if (Monster->MonsterState->GetState() != EMonsterState::Combat)
        return EBTNodeResult::Failed;


    UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
    if (!Blackboard)
    {
        return EBTNodeResult::Failed;
    }

    AActor* Target = Cast<AActor>(Blackboard->GetValueAsObject(TEXT("TargetActor")));

    if (!IsValid(Target))
    {
        return EBTNodeResult::Failed;
    }

    FName ActionName;
    if (!SelectAction(*Monster, *Target, ActionName)) return EBTNodeResult::Failed;

    Controller->StopMovement();
    ActiveMonster = Monster;
    ActionTarget = Target;
    ActiveTree = &OwnerComp;
    
    UpdateAttackFacing();
    
    if (!Monster->PlayAction(ActionName))
    {
        ClearBinding();
        return EBTNodeResult::Failed;
    }
    
    ActionFinishedHandle = Monster->OnActionFinished.AddUObject(this, &UBTTask_PlayAction::HandleActionFinished);
    
    return EBTNodeResult::InProgress;
}

bool UBTTask_PlayAction::SelectAction(const AEm160& Monster, const AActor& Target, FName& OutActionName) const
{
    OutActionName = NAME_None;

    TArray<FName> ValidActions;
    TArray<double> ValidWeights;
    double TotalWeight = 0.0;
    const EArkveldBladeForm Form = Monster.MonsterState->GetBladeForm();
    for (const FMonsterActionCandidate& Candidate : Candidates)
    {
        if (Candidate.RequiredBlades != EArkveldBladeForm::Closed && Form != EArkveldBladeForm::Both
            && Form != Candidate.RequiredBlades) continue;
        FName ActionName;
        UAnimMontage* Montage = Monster.MonsterState->SelectModeMontage(Candidate.Montage.Get(), Candidate.EnragedMontage.Get());
        if (!FMath::IsFinite(Candidate.Weight) || Candidate.Weight <= 0.0f
            || !Monster.FindActionNameForMontage(Montage, ActionName) || !Monster.CanUseActionAgainst(ActionName, Target))
        {
            continue;
        }
        const double SelectionWeight = Monster.GetActionSelectionWeight(ActionName, Candidate.Weight);
        ValidActions.Add(ActionName);
        ValidWeights.Add(SelectionWeight);
        TotalWeight += SelectionWeight;
    }

    if (ValidActions.IsEmpty())
    {
        return false;
    }

    double Roll = static_cast<double>(FMath::FRand()) * TotalWeight;
    OutActionName = ValidActions.Last();
    for (int32 Index = 0; Index < ValidActions.Num(); ++Index)
    {
        if (Roll < ValidWeights[Index])
        {
            OutActionName = ValidActions[Index];
            break;
        }
        Roll -= ValidWeights[Index];
    }
    return true;
}

void UBTTask_PlayAction::HandleActionFinished(bool bInterrupted)
{
    UBehaviorTreeComponent* Tree = ActiveTree.Get();

    ClearBinding();

    if (!IsValid(Tree))
    {
        return;
    }

    FinishLatentTask(*Tree, bInterrupted ? EBTNodeResult::Failed : EBTNodeResult::Succeeded);
}

EBTNodeResult::Type UBTTask_PlayAction::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    AEm160* Monster = ActiveMonster.Get();

    ClearBinding();

    if (IsValid(Monster))
    {
        Monster->StopAction();
    }

    return EBTNodeResult::Aborted;
}

void UBTTask_PlayAction::OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type TaskResult)
{
    ClearBinding();

    Super::OnTaskFinished(OwnerComp, NodeMemory, TaskResult);
}

void UBTTask_PlayAction::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    AEm160* Monster = ActiveMonster.Get();
    if (!Monster || Monster->IsPowerClashing()) return;
    if (Monster->IsActionInProgress()) Monster->MonsterState->AdvanceEnrageCharge(DeltaSeconds);
    UpdateAttackFacing();
}

void UBTTask_PlayAction::UpdateAttackFacing()
{
    AEm160* Monster = ActiveMonster.Get();
    AActor* Target = ActionTarget.Get();

    if (!IsValid(Monster) || !Monster->MotionWarping)
    {
        return;
    }

    if (!IsValid(Target))
    {
        Monster->MotionWarping->RemoveWarpTarget(TEXT("AttackFacing"));
        return;
    }
    
    FVector ToTarget = Target->GetActorLocation() - Monster->GetActorLocation();

    ToTarget.Z = 0.0f;

    if (ToTarget.IsNearlyZero())
    {
        Monster->MotionWarping->RemoveWarpTarget(TEXT("AttackFacing"));
        return;
    }

    const float TargetYaw = ToTarget.Rotation().Yaw;
    
    Monster->MotionWarping->AddOrUpdateWarpTargetFromLocationAndRotation(
    TEXT("AttackFacing"),
    Monster->GetActorLocation(),
    FRotator(0.0f, TargetYaw, 0.0f));
}

void UBTTask_PlayAction::ClearBinding()
{
    if (AEm160* Monster = ActiveMonster.Get())
    {
        if (Monster->MotionWarping)
        {
            Monster->MotionWarping->RemoveWarpTarget(TEXT("AttackFacing"));
        }
        
        Monster->OnActionFinished.Remove(ActionFinishedHandle);
    }

    ActionFinishedHandle.Reset();
    ActiveMonster.Reset();
    ActiveTree.Reset();
    ActionTarget.Reset();
}
