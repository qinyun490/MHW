#include "AI/BTTask_ChanceChase.h"
#include "AI/MonsterTargeting.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "Em160.h"
#include "AIController.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"
#include "MotionWarpingComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "UObject/UObjectGlobals.h"
#include "AnimNotifyState_MotionWarping.h"
#include "RootMotionModifier_SkewWarp.h"


UBTTask_ChanceChase::UBTTask_ChanceChase()
{
    NodeName = TEXT("Chance Chase Target (Montage)");
    MaxDuration = 12.f;
}

bool UBTTask_ChanceChase::IsConfigurationValid() const
{
    for (float Value : {NearMaxDistance, MediumMaxDistance, FarMaxDistance,
        NearStopDistance, MediumStopDistance, FarStopDistance,
        NearDestinationWeight, MediumDestinationWeight, FarDestinationWeight,
        StartDistanceMargin, MaxTargetDistance, MaxTravelDistance,
        PlayRate, MaxHeadingAngle, MaxFollowAngle, ChaseTurnRate, StuckTimeout})
    {
        if (!FMath::IsFinite(Value) || Value < 0.0f) return false;
    }
    for (float Chance : {MediumChance, FarChance, VeryFarChance})
    {
        if (!FMath::IsFinite(Chance) || Chance < 0.0f || Chance > 1.0f) return false;
    }
    return NearMaxDistance > 0.0f && MediumMaxDistance > NearMaxDistance
        && FarMaxDistance > MediumMaxDistance
        && NearStopDistance > 0.0f && NearStopDistance <= NearMaxDistance
        && MediumStopDistance > NearMaxDistance && MediumStopDistance <= MediumMaxDistance
        && FarStopDistance > MediumMaxDistance && FarStopDistance <= FarMaxDistance
        && MaxTargetDistance > FarMaxDistance && MaxTravelDistance > 0.0f
        && PlayRate > 0.f && MaxHeadingAngle > 0.f && MaxHeadingAngle <= 90.f
        && MaxFollowAngle >= MaxHeadingAngle && MaxFollowAngle <= 180.f && ChaseTurnRate > 0.f
        && StuckTimeout > 0.f;
}

void UBTTask_ChanceChase::GetDestinationOptions(float CurrentDistance, TArray<TPair<float, float>>& OutOptions) const
{
    OutOptions.Reset();
    const auto AddCloserBand = [&](float BandUpperBound, float StopDistance, float Weight)
    {
        if (CurrentDistance > BandUpperBound && Weight > 0.0f && CurrentDistance > StopDistance + StartDistanceMargin)
        {
            OutOptions.Emplace(StopDistance, Weight);
        }
    };
    AddCloserBand(NearMaxDistance, NearStopDistance, NearDestinationWeight);
    AddCloserBand(MediumMaxDistance, MediumStopDistance, MediumDestinationWeight);
    AddCloserBand(FarMaxDistance, FarStopDistance, FarDestinationWeight);
}

float UBTTask_ChanceChase::GetStartChance(const AEm160& Monster, const AActor& Target) const
{
    const FVector Delta = Target.GetActorLocation() - Monster.GetActorLocation();
    const float Distance = Delta.Size2D();
    if (Distance <= NearMaxDistance || Distance > MaxTargetDistance || !MonsterTargeting::IsHeightReachable(Monster, Target)) return 0.0f;
    if (FMath::Abs(FMath::FindDeltaAngleDegrees(Monster.GetActorRotation().Yaw, Delta.Rotation().Yaw)) > MaxHeadingAngle)
        return 0.f;
    TArray<TPair<float, float>> Options;
    GetDestinationOptions(Distance, Options);
    if (Options.IsEmpty()) return 0.0f;
    if (Distance <= MediumMaxDistance) return MediumChance;
    if (Distance <= FarMaxDistance) return FarChance;
    return VeryFarChance;
}


bool UBTTask_ChanceChase::PrepareLoopMontage(FName& OutStartSection)
{
    UAnimMontage* SourceMontage = ActiveMonster->MonsterState->SelectModeMontage(ChaseMontage.Get(), EnragedChaseMontage.Get());
    LoopMontage = nullptr;
    if (!SourceMontage || !SourceMontage->HasRootMotion())
    {
        UE_LOG(LogTemp, Warning, TEXT("Chase: missing root-motion start montage: %s"), *GetNameSafe(SourceMontage));
        return false;
    }
    UAnimSequence* Cycle = ActiveMonster->MonsterState->GetBladeForm() == EArkveldBladeForm::Both
        && EnragedChaseMontage && LiberatedChaseCycle ? LiberatedChaseCycle.Get() : ChaseCycle.Get();
    if (Cycle && (!Cycle->HasRootMotion() || Cycle->GetSkeleton() != SourceMontage->GetSkeleton()))
    {
        UE_LOG(LogTemp, Warning, TEXT("Chase: incompatible root-motion cycle: %s"), *GetNameSafe(Cycle));
        return false;
    }

    const FAnimNotifyEvent* Window = nullptr;
    if (!Cycle)
    {
        for (const FAnimNotifyEvent& Event : SourceMontage->Notifies)
        {
            if (!Event.NotifyStateClass) continue;
            if (Event.NotifyName != LoopNotifyName
                && FName(*Event.NotifyStateClass->GetNotifyName()) != LoopNotifyName) continue;
            if (Window)
            {
                UE_LOG(LogTemp, Warning, TEXT("Chase: multiple '%s' windows in %s."),
                    *LoopNotifyName.ToString(), *GetNameSafe(SourceMontage));
                return false;
            }
            Window = &Event;
        }
    }
    if (!Cycle && !Window)
    {
        UE_LOG(LogTemp, Warning, TEXT("Chase: add one '%s' Notify State to the Montage notify track."), *LoopNotifyName.ToString());
        return false;
    }
    const float Start = Cycle ? SourceMontage->GetPlayLength() : Window->GetTime();
    const float End = Start + (Cycle ? Cycle->GetPlayLength() : Window->GetDuration());
    if (!FMath::IsFinite(Start) || !FMath::IsFinite(End) || Start < 0.f
        || (!Cycle && End > SourceMontage->GetPlayLength()) || End - Start <= KINDA_SMALL_NUMBER) return false;

    // 只改变本次播放副本的 Section，不修改共享动画资产。
    LoopMontage = DuplicateObject<UAnimMontage>(SourceMontage, this);
    if (!LoopMontage) return false;
    LoopMontage->SetFlags(RF_Transient);
    if (Cycle)
    {
        if (LoopMontage->SlotAnimTracks.Num() != 1) return false;
        FAnimSegment& Segment = LoopMontage->SlotAnimTracks[0].AnimTrack.AnimSegments.AddDefaulted_GetRef();
        Segment.SetAnimReference(Cycle, true);
        Segment.StartPos = Start;
        static_cast<UAnimCompositeBase*>(LoopMontage.Get())->SetCompositeLength(End);
    }
    LoopMontage->CompositeSections.Reset();
    const auto AddSection = [this](FName Name, float Time)
    {
        FCompositeSection Section;
        Section.SectionName = Name;
        Section.Link(LoopMontage.Get(), Time);
        LoopMontage->CompositeSections.Add(Section);
    };
    if (Start > 0.f) AddSection(TEXT("BeforeLoop"), 0.f);
    AddSection(TEXT("ChaseLoop"), Start);
    if (End < LoopMontage->GetPlayLength()) AddSection(TEXT("AfterLoop"), End);
    const int32 LoopIndex = LoopMontage->GetSectionIndex(TEXT("ChaseLoop"));
    if (LoopIndex == INDEX_NONE) return false;
    LoopMontage->CompositeSections[LoopIndex].NextSectionName = TEXT("ChaseLoop");
    if (Cycle) LoopMontage->CompositeSections[0].NextSectionName = TEXT("ChaseLoop");

    // 副本上统一配置追击转向，避免旧窗口叠加；保留 GameplayCue 等其他通知。
    LoopMontage->Notifies.RemoveAll([](const FAnimNotifyEvent& Event)
    {
        return Event.NotifyStateClass && Event.NotifyStateClass->IsA<UAnimNotifyState_MotionWarping>();
    });
    UAnimNotifyState_MotionWarping* SteeringNotify = NewObject<UAnimNotifyState_MotionWarping>(LoopMontage.Get());
    URootMotionModifier_SkewWarp* SteeringWarp = NewObject<URootMotionModifier_SkewWarp>(SteeringNotify);
    SteeringWarp->WarpTargetName = TEXT("ChaseFacing");
    SteeringWarp->bWarpTranslation = false;
    SteeringWarp->bWarpRotation = true;
    SteeringWarp->RotationType = EMotionWarpRotationType::Default;
    SteeringWarp->RotationMethod = EMotionWarpRotationMethod::ConstantRate;
    SteeringWarp->WarpMaxRotationRate = ChaseTurnRate;
    SteeringWarp->WarpPointAnimProvider = EWarpPointAnimProvider::None;
    SteeringNotify->RootMotionModifier = SteeringWarp;
    FAnimNotifyEvent SteeringEvent;
    SteeringEvent.NotifyName = TEXT("ChaseSteering");
    SteeringEvent.NotifyStateClass = SteeringNotify;
    const float SteeringStart = Cycle ? 0.f : Start;
    SteeringEvent.Link(LoopMontage.Get(), SteeringStart);
    SteeringEvent.SetDuration(End - SteeringStart);
    SteeringEvent.EndLink.Link(LoopMontage.Get(), End);
    LoopMontage->Notifies.Add(SteeringEvent);
    OutStartSection = Cycle ? NAME_None : FName(TEXT("ChaseLoop"));
    UE_LOG(LogTemp, Log, TEXT("Chase: %s loops %s [%.3f, %.3f] seconds."),
        *GetNameSafe(SourceMontage), Cycle ? *Cycle->GetName() : *LoopNotifyName.ToString(), Start, End);
    return true;
}

EBTNodeResult::Type UBTTask_ChanceChase::StartAdjustment()
{
    AEm160* Monster = ActiveMonster.Get();
    FName StartSection;
    if (!PrepareLoopMontage(StartSection))
    {
        return EBTNodeResult::Failed;
    }
    const FName MovementSection(TEXT("ChaseLoop"));
    TArray<TPair<float, float>> Options;
    GetDestinationOptions(FVector::Dist2D(Monster->GetActorLocation(), ActiveTarget->GetActorLocation()), Options);
    if (Options.IsEmpty()) return EBTNodeResult::Succeeded;
    double TotalWeight = 0.;
    for (const auto& Option : Options) TotalWeight += Option.Value;
    double Roll = static_cast<double>(FMath::FRand()) * TotalWeight;
    ChosenStoppingDistance = Options.Last().Key;
    for (const auto& Option : Options)
    {
        if (Roll < Option.Value) { ChosenStoppingDistance = Option.Key; break; }
        Roll -= Option.Value;
    }
    LastLocation = ProgressLocation = Monster->GetActorLocation();
    TravelDistance = StuckSeconds = 0.f;

    const float Yaw = (ActiveTarget->GetActorLocation() - LastLocation).Rotation().Yaw;
    Monster->MotionWarping->AddOrUpdateWarpTargetFromLocationAndRotation(TEXT("ChaseFacing"),
        LastLocation, FRotator(0.f, Yaw, 0.f));
    if (!PlayMovementMontage(LoopMontage, PlayRate, StartSection)) return EBTNodeResult::Failed;

    MovementAnim->Montage_SetNextSection(MovementSection, MovementSection, LoopMontage);
    return UpdateAdjustment(0.f);
}
EBTNodeResult::Type UBTTask_ChanceChase::UpdateAdjustment(float DeltaSeconds)
{
    AEm160* Monster = ActiveMonster.Get();
    const FVector Location = Monster->GetActorLocation();

    if (bMontageEnded || !MovementAnim.IsValid() || !MovementAnim->Montage_IsPlaying(LoopMontage)) return EBTNodeResult::Failed;
    TravelDistance += FVector::Dist2D(Location, LastLocation);
    LastLocation = Location;
    const FVector Delta = ActiveTarget->GetActorLocation() - Location;
    if (TravelDistance > MaxTravelDistance || Delta.Size2D() > MaxTargetDistance || !MonsterTargeting::IsHeightReachable(*Monster, *ActiveTarget)) return EBTNodeResult::Failed;

    if (Delta.Size2D() <= ChosenStoppingDistance)
    {
        return EBTNodeResult::Succeeded;
    }

    StuckSeconds += DeltaSeconds;
    if (FVector::Dist2D(Location, ProgressLocation) >= 10.f)
    {
        ProgressLocation = Location;
        StuckSeconds = 0.f;
    }
    if (StuckSeconds >= StuckTimeout) return EBTNodeResult::Failed;
    const float Yaw = Delta.Rotation().Yaw;
    if (FMath::Abs(FMath::FindDeltaAngleDegrees(Monster->GetActorRotation().Yaw, Yaw)) > MaxFollowAngle)
        return EBTNodeResult::Failed;

    Monster->MotionWarping->AddOrUpdateWarpTargetFromLocationAndRotation(TEXT("ChaseFacing"), Location, FRotator(0.f, Yaw, 0.f));
    return EBTNodeResult::InProgress;
}

void UBTTask_ChanceChase::StopAdjustment()
{
    // 到位、目标转到身后、超出行程或被中断，都先停根运动，再混出当前步态。
    StopMovementMontage(0.16f);
    LoopMontage = nullptr;
    if (ActiveMonster.IsValid() && ActiveMonster->MotionWarping)
        ActiveMonster->MotionWarping->RemoveWarpTarget(TEXT("ChaseFacing"));
}
