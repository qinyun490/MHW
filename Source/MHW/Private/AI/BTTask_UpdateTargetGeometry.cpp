#include "AI/BTTask_UpdateTargetGeometry.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/Pawn.h"
#include "AI/MonsterDecisionTypes.h"

namespace TargetGeometryKeys
{
    const FName TargetActor(TEXT("TargetActor"));
    const FName TargetDistance(TEXT("TargetDistance"));
    const FName TargetAngle(TEXT("TargetAngle"));
    const FName TargetRange(TEXT("TargetRange"));
    const FName TargetDirection(TEXT("TargetDirection"));
}

UBTTask_UpdateTargetGeometry::UBTTask_UpdateTargetGeometry()
{
    NodeName = TEXT("Update Target Geometry");
}

EBTNodeResult::Type UBTTask_UpdateTargetGeometry::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();

    if (!Blackboard)
    {
        return EBTNodeResult::Failed;
    }
    
    Blackboard->ClearValue(TargetGeometryKeys::TargetRange);
    Blackboard->ClearValue(TargetGeometryKeys::TargetDirection);

    if (!FMath::IsFinite(NearMaxDistance) || !FMath::IsFinite(MediumMaxDistance) || !FMath::IsFinite(FarMaxDistance) || NearMaxDistance <= 0.0f || MediumMaxDistance <= NearMaxDistance || FarMaxDistance <= MediumMaxDistance)
    {
        UE_LOG(LogTemp, Warning, TEXT("距离阈值必须满足：0 < Near < Medium < Far。"));
        return EBTNodeResult::Failed;
    }

    AAIController* Controller = OwnerComp.GetAIOwner();
    APawn* Monster = Controller ? Controller->GetPawn() : nullptr;

    AActor* Target = Cast<AActor>(Blackboard->GetValueAsObject(TargetGeometryKeys::TargetActor));

    if (!IsValid(Monster) || !IsValid(Target) || Monster == Target)
    {
        Blackboard->ClearValue(TargetGeometryKeys::TargetDistance);
        Blackboard->ClearValue(TargetGeometryKeys::TargetAngle);

        return EBTNodeResult::Failed;
    }

    FVector ToTarget = Target->GetActorLocation() - Monster->GetActorLocation();

    ToTarget.Z = 0.0f;

    const float Distance = ToTarget.Size();

    float Angle = 0.0f;

    if (Distance > KINDA_SMALL_NUMBER)
    {
        const FVector Direction = ToTarget / Distance;

        const FRotator YawRotation(0.0f, Monster->GetActorRotation().Yaw, 0.0f);

        const FVector Forward = YawRotation.RotateVector(FVector::ForwardVector);

        const FVector Right = YawRotation.RotateVector(FVector::RightVector);

        const float ForwardAmount = FVector::DotProduct(Direction, Forward);

        const float RightAmount = FVector::DotProduct(Direction, Right);

        Angle = FMath::RadiansToDegrees(FMath::Atan2(RightAmount, ForwardAmount));
    }
    
    EMonsterTargetRange Range = EMonsterTargetRange::VeryFar;

    if (Distance <= NearMaxDistance)
    {
        Range = EMonsterTargetRange::Near;
    }
    else if (Distance <= MediumMaxDistance)
    {
        Range = EMonsterTargetRange::Medium;
    }
    else if (Distance <= FarMaxDistance)
    {
        Range = EMonsterTargetRange::Far;
    }

    const EMonsterTargetDirection TargetDirection = MonsterDirection::FromAngle(Angle);

    Blackboard->PauseObserverNotifications();

    Blackboard->SetValueAsFloat(TargetGeometryKeys::TargetDistance, Distance);

    Blackboard->SetValueAsFloat(TargetGeometryKeys::TargetAngle, Angle);
    
    Blackboard->SetValueAsEnum(TargetGeometryKeys::TargetRange, static_cast<uint8>(Range));

    Blackboard->SetValueAsEnum(TargetGeometryKeys::TargetDirection, static_cast<uint8>(TargetDirection));

    Blackboard->ResumeObserverNotifications(true);

    return EBTNodeResult::Succeeded;
}
