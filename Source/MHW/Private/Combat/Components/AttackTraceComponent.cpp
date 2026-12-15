#include "Combat/Components/AttackTraceComponent.h"
#include "Combat/TrainingDummy.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Math/RotationMatrix.h"
#include "Engine/HitResult.h"
#include "Combat/AttackHitReceiver.h"
#include "Combat/AttackSampleContact.h"

static TAutoConsoleVariable<float> CVarAttackTraceLifetime(
	TEXT("mhw.TraceLifetime"), 0.32f,
	TEXT("Seconds to display attack debug samples. Clamped to [0, 3]."));
static TAutoConsoleVariable<int32> CVarTraceDebugSegment(
	TEXT("mhw.TraceSegment"), -1,
	TEXT("Draw one segment per part. -1 draws all, 0 is the first point. Debug display only."));
static TAutoConsoleVariable<int32> CVarTraceDebugStride(
	TEXT("mhw.TraceDrawStride"), 1,
	TEXT("Display every Nth intermediate sample and always show the current pose. Does not affect collision."));

UAttackTraceComponent::UAttackTraceComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UAttackTraceComponent::BeginWindow(USkeletalMeshComponent* Mesh, const TArray<FName>& EnabledParts)
{
	EndWindow();
	
	if (!bAttackPrepared)
	{
		return;
	}

	if (ActiveHitSettings.Policy == EAttackHitPolicy::RepeatByInterval
		&& (!FMath::IsFinite(ActiveHitSettings.RepeatInterval)
			|| ActiveHitSettings.RepeatInterval <= 0.f))
	{
		return;
	}
	
	if (USkeletalMeshComponent* SourceMesh = TraceSourceMesh.Get())
	{
		Mesh = SourceMesh;
	}

	if (!BindWindowParts(Mesh, EnabledParts))
	{
		EndWindow();
		return;
	}
	bWindowOpen = true;
	RequestSampleAttack();
}

bool UAttackTraceComponent::BindWindowParts(USkeletalMeshComponent* Mesh, const TArray<FName>& EnabledParts)
{
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("[AttackTrace] No mesh supplied. Owner=%s"),
			*GetNameSafe(GetOwner()));
		return false;
	}

	if (AttackParts.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[AttackTrace] Configure Attack Parts on the AttackTrace component."));
		return false;
	}

	if (EnabledParts.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[AttackTrace] Select Enabled Parts on the Attack Window notify."));
		return false;
	}

	TSet<FName> SelectedNames;
	for (const FName PartName : EnabledParts)
	{
		if (SelectedNames.Contains(PartName))
		{
			continue;
		}

		const FAttackTracePart* Part = AttackParts.FindByPredicate(
			[PartName](const FAttackTracePart& Item) { return Item.PartName == PartName; });

		if (!Part)
		{
			UE_LOG(LogTemp, Warning, TEXT("[AttackTrace] Unknown attack part: %s"), *PartName.ToString());
			return false;
		}

		if (Part->PartName.IsNone())
		{
			UE_LOG(LogTemp, Warning, TEXT("[AttackTrace] PartName is None."));
			return false;
		}
		
		if (Part->BonesOrSockets.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("[AttackTrace] No bones configured for part: %s"), *Part->PartName.ToString());
			return false;
		}
		
		for (const FName SocketName : Part->BonesOrSockets)
		{
			if (!Mesh->DoesSocketExist(SocketName))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[AttackTrace] Part=%s Socket/bone '%s' not found. MeshAsset=%s"),
					*Part->PartName.ToString(), *SocketName.ToString(), *GetPathNameSafe(Mesh->GetSkeletalMeshAsset()));
				return false;
			}
		}

		SelectedNames.Add(PartName);
		ActiveAttackParts.Add(*Part);
	}
	
	for (const FAttackTracePart& Part : ActiveAttackParts)
	{
		TArray<FVector>& Positions = PreviousPositions.AddDefaulted_GetRef();
		for (const FName SocketName : Part.BonesOrSockets)
		{
			Positions.Add(Mesh->GetSocketLocation(SocketName));
		}
	}
	
	AttackMesh = Mesh;
	UE_LOG(LogTemp, VeryVerbose, TEXT("[AttackTrace] Bound %s on %s (%d points)"),
		*ActiveAttackParts[0].PartName.ToString(), *Mesh->GetName(), ActiveAttackParts[0].BonesOrSockets.Num());
	return true;
}

void UAttackTraceComponent::SampleAttack()
{
	USkeletalMeshComponent* Mesh = AttackMesh.Get();
	UWorld* World = GetWorld();

	if (!bWindowOpen || !Mesh || !World)
	{
		return;
	}

	FCollisionObjectQueryParams ObjectTypes;
	ObjectTypes.AddObjectTypesToQuery(ECC_Pawn);
	ObjectTypes.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectTypes.AddObjectTypesToQuery(ECC_PhysicsBody);

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(GetOwner());
	QueryParams.bFindInitialOverlaps = true;
	QueryParams.bTraceComplex = false;

	const uint32 SampleWindowSerial = WindowSerial;
	TArray<FAttackSampleContact> Results;
	TArray<FHitResult> ContactResults;
	for (int32 PartIndex = 0; PartIndex < ActiveAttackParts.Num(); ++PartIndex)
	{
		const FAttackTracePart& Part = ActiveAttackParts[PartIndex];
		const float Radius = FMath::Max(Part.Radius, 1.0f);
		TArray<FVector>& Previous = PreviousPositions[PartIndex];
		if (CanSamplePart.IsBound() && !CanSamplePart.Execute(Part.PartName))
		{
			Previous.Reset();
			continue;
		}
		// 解放后从当前姿势开始扫，避免把闭合期间的移动补算成攻击。
		const bool bFirstSample = Previous.IsEmpty();
		TArray<FVector> Current;
		Current.Reserve(Part.BonesOrSockets.Num());
		double MaxTravel = 0.0;
		for (int32 Index = 0; Index < Part.BonesOrSockets.Num(); ++Index)
		{
			const FVector Point = Mesh->GetSocketLocation(Part.BonesOrSockets[Index]);
			Current.Add(Point);
			if (bFirstSample) Previous.Add(Point);
			MaxTravel = FMath::Max(MaxTravel, FVector::Distance(Previous[Index], Point));

			if (!Previous[Index].Equals(Point, KINDA_SMALL_NUMBER))
			{
				TArray<FHitResult> SweepHits;
				World->SweepMultiByObjectType(SweepHits, Previous[Index], Point,
					FQuat::Identity, ObjectTypes, FCollisionShape::MakeSphere(Radius), QueryParams);
				// 采样全部完成后再广播，避免回调清空正在遍历的窗口数据。
                // 此球从上一帧骨骼点扫到当前点，Hit.Time 正好覆盖整次采样。
                for (const FHitResult& Hit : SweepHits)
                {
                    Results.Emplace(Hit, Hit.bStartPenetrating ? 0.f : Hit.Time);
                }
				if (bDrawAttackDebug)
				{
					DrawDebugLine(World, Previous[Index], Point, FColor::Cyan, false, 0.05f);
				}
			}
		}
		
		const int32 StepLimit = FMath::Clamp(MaxTemporalSteps, 1, 64);
		const double DesiredSteps = MaxTravel / FMath::Max(Radius * 0.5, 1.0);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(FMath::Min(DesiredSteps, double(StepLimit))));
		if (DesiredSteps > StepLimit && !bReportedSamplingLimit)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[AttackTrace] Temporal sampling capped at %d steps for %s; fast motion may miss targets."),
				StepLimit, *Part.PartName.ToString());
			bReportedSamplingLimit = true;
		}
        // 移动时也检查起始姿势；静止时同一个姿势只查一次。
        const bool bStationary = MaxTravel <= KINDA_SMALL_NUMBER;
		const int32 DebugSegment = bDrawAttackDebug ? CVarTraceDebugSegment.GetValueOnGameThread() : -1;
		const int32 DrawStride = bDrawAttackDebug ? FMath::Max(1, CVarTraceDebugStride.GetValueOnGameThread()) : 1;
		const float DrawLifetime = bDrawAttackDebug ? FMath::Clamp(CVarAttackTraceLifetime.GetValueOnGameThread(), 0.f, 3.f) : 0.f;
		for (int32 Step = bStationary ? Steps : 0; Step <= Steps; ++Step)
		{
			const double Alpha = bStationary ? 0.0 : double(Step) / Steps;
			FVector PreviousPoint = FVector::ZeroVector;
			for (int32 Index = 0; Index < Part.BonesOrSockets.Num(); ++Index)
			{
				const FVector Point = FMath::Lerp(Previous[Index], Current[Index], Alpha);
				const FVector Segment = Index > 0 ? Point - PreviousPoint : FVector::ZeroVector;
				const float Length = Segment.Size();
				const FVector Center = Index > 0 ? (Point + PreviousPoint) * 0.5f : Point;
				const FQuat Rotation = Length > KINDA_SMALL_NUMBER
					? FRotationMatrix::MakeFromZ(Segment).ToQuat() : FQuat::Identity;
				const float HalfHeight = Length * 0.5f + Radius;
				const FCollisionShape Shape = Length > KINDA_SMALL_NUMBER
					? FCollisionShape::MakeCapsule(Radius, HalfHeight)
					: FCollisionShape::MakeSphere(Radius);

				TArray<FHitResult> SegmentResults;
				// 零距离扫掠保留初始重叠的 Body 信息；接触点不保证是精确表面位置。
				World->SweepMultiByObjectType(SegmentResults, Center, Center, Rotation,
					ObjectTypes, Shape, QueryParams);
                for (const FHitResult& Hit : SegmentResults)
                {
                    // 零距离查询描述这个插值姿势，Hit.Time 通常为 0。
                    Results.Emplace(Hit, static_cast<float>(Alpha));
                }
				
				if (Step == Steps)
				{
					ContactResults.Append(SegmentResults);
				}

				if (bDrawAttackDebug && (DebugSegment < 0 || Index == DebugSegment)
					&& (Step == Steps || (Step > 0 && Step % DrawStride == 0) || DrawStride == 1))
				{
					const FColor DebugColor = Step == Steps ? FColor::Red : FColor::Yellow;
					if (Length > KINDA_SMALL_NUMBER)
					{
						DrawDebugCapsule(World, Center, HalfHeight, Radius, Rotation, DebugColor, false, DrawLifetime);
					}
					else
					{
						DrawDebugSphere(World, Center, Radius, 16, DebugColor, false, DrawLifetime);
					}
				}
				PreviousPoint = Point;
			}
		}
		Previous = MoveTemp(Current);
	}

    Results.StableSort();
	for (const FAttackSampleContact& Contact : Results)
	{
		if (!bWindowOpen || WindowSerial != SampleWindowSerial) return;
		if (CanHitTarget(Contact.Hit.GetActor()))
		{
			AttackBodyHitHandler.ExecuteIfBound(Contact.Hit);
		}
	}
	

	for (const FHitResult& Hit : ContactResults)
	{
		if (!bWindowOpen || WindowSerial != SampleWindowSerial)
		{
			return;
		}
		AActor* Target = Hit.GetActor();
		if (!IsValid(Target) || Target == GetOwner())
		{
			continue;
		}
		const bool bSkeletalBodyContact = Cast<USkeletalMeshComponent>(Hit.GetComponent()) && !Hit.BoneName.IsNone();
		// The training dummy receives hits through its box and has no hit bones.
		if (!bSkeletalBodyContact && !Target->IsA<ATrainingDummy>())
		{
			continue;
		}
		const TWeakObjectPtr<AActor> TargetKey(Target);
		const double* FirstHitTime = FirstBodyHitTimes.Find(TargetKey);
		if (!FirstHitTime || PendingHitTargets.Contains(TargetKey))
		{
			continue;
		}
		// 在目标提交伤害、广播反馈期间，同一窗口不能递归处理同一目标。
		PendingHitTargets.Add(TargetKey);
		OnAttackBodyContact.Broadcast(Hit, SampleWindowSerial, *FirstHitTime);
		if (!IsWindowCurrent(SampleWindowSerial))
		{
			return; 
		}
		PendingHitTargets.Remove(TargetKey);
	}
}

void UAttackTraceComponent::EndWindow()
{
    bSampleRequested = false;
    bEndRequested = false;
	++WindowSerial;
	bWindowOpen = false;
	AttackMesh.Reset();
	LastBodyHitTimes.Reset();
	ActiveAttackParts.Reset();
	PreviousPositions.Reset();
	bReportedSamplingLimit = false;
	PendingHitTargets.Reset();
	FirstBodyHitTimes.Reset();
}

bool UAttackTraceComponent::CanHitTarget(AActor* Target) const
{
	const UWorld* World = GetWorld();
	if (!bWindowOpen || !World || !IsValid(Target) || Target == GetOwner())
	{
		return false;
	}
	const TWeakObjectPtr<AActor> TargetKey(Target);
	if (PendingHitTargets.Contains(TargetKey))
	{
		return false;
	}
	const double* LastTime = LastBodyHitTimes.Find(TargetKey);
	if (!LastTime)
	{
		return true;
	}
	if (ActiveHitSettings.Policy == EAttackHitPolicy::OncePerWindow)
	{
		return false;
	}
	return World->GetTimeSeconds() - *LastTime >= ActiveHitSettings.RepeatInterval;
}

void UAttackTraceComponent::PrepareAttack(const FAttackHitSettings& Settings)
{
    ClearAttack();

    ActiveHitSettings = Settings;
    bAttackPrepared = true;
}

void UAttackTraceComponent::ClearAttack()
{
    EndWindow();

    bAttackPrepared = false;
    ActiveHitSettings = FAttackHitSettings();
}

void UAttackTraceComponent::SetTraceSourceMesh(USkeletalMeshComponent* Mesh)
{
	TraceSourceMesh = Mesh;
}



void UAttackTraceComponent::SetDeferredSampling(bool bEnabled)
{
    EndWindow();
    bDeferredSampling = bEnabled;
    SetComponentTickEnabled(bEnabled);
}

void UAttackTraceComponent::RequestSampleAttack()
{
    if (!bWindowOpen) return;
    if (bDeferredSampling)
    {
        bSampleRequested = true;
    }
    else
    {
        SampleAttack();
    }
}

void UAttackTraceComponent::RequestEndWindow()
{
    if (!bWindowOpen) return;
    if (bDeferredSampling)
    {
        // 最后一帧先采样，再关闭，不能在人物通知中直接丢弃请求。
        bSampleRequested = true;
        bEndRequested = true;
    }
    else
    {
        EndWindow();
    }
}

void UAttackTraceComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (!bDeferredSampling || !bWindowOpen || !bSampleRequested) return;

    const uint32 SampleSerial = WindowSerial;
    const bool bCloseAfterSample = bEndRequested;
    bSampleRequested = false;
    bEndRequested = false;
    SampleAttack();

    // 命中可能触发新动作；只关闭采样前的旧窗口。
    if (bCloseAfterSample && WindowSerial == SampleSerial)
    {
        EndWindow();
    }
}

bool UAttackTraceComponent::SubmitAttackHit(const FAttackHitRequest& Request, FAttackHitResolution& OutResolution)
{
	OutResolution = FAttackHitResolution();
	AActor* Target = Request.Hit.GetActor();
	if (!CanHitTarget(Target))
	{
		return false;
	}
	IAttackHitReceiver* Receiver = Cast<IAttackHitReceiver>(Target);
	if (!Receiver)
	{
		return false;
	}
	const uint32 HitWindowSerial = WindowSerial;
	const FAttackHitResolution Resolution = Receiver->EvaluateAttackHit(Request);
	if (Resolution.Outcome == EAttackHitOutcome::Ignored || WindowSerial != HitWindowSerial || !CanHitTarget(Target))
	{
		return false;
	}
	const TWeakObjectPtr<AActor> TargetKey(Target);
	// 保存原记录的值，提交失败时用于恢复。
	const double* PreviousTimePtr = LastBodyHitTimes.Find(TargetKey);
	const bool bHadPreviousTime = PreviousTimePtr != nullptr;
	const double PreviousTime = bHadPreviousTime ? *PreviousTimePtr : 0.0;
	// 无论是否消耗命中机会，提交期间都禁止同目标重入。
	PendingHitTargets.Add(TargetKey);
	if (Resolution.bConsumeHit)
	{
		LastBodyHitTimes.Add(TargetKey,GetWorld()->GetTimeSeconds());
	}
	const bool bCommitted = Receiver->CommitAttackHit(Request, Resolution);
	// 提交可能触发新动作，只处理原窗口的记录。
	if (WindowSerial == HitWindowSerial)
	{
		PendingHitTargets.Remove(TargetKey);
		if (bCommitted && Resolution.Outcome == EAttackHitOutcome::BodyHit && Resolution.DamageToApply > 0.f)
		{
			FirstBodyHitTimes.FindOrAdd(TargetKey, GetWorld()->GetTimeSeconds());
		}
        else if (bCommitted && Resolution.Outcome == EAttackHitOutcome::Guarded)
        {
            FirstBodyHitTimes.Remove(TargetKey);
        }
		if (!bCommitted && Resolution.bConsumeHit)
		{
			if (bHadPreviousTime)
			{
				LastBodyHitTimes.Add(TargetKey, PreviousTime);
			}
			else
			{
				LastBodyHitTimes.Remove(TargetKey);
			}
		}
	}
	if (!bCommitted)
	{
		return false;
	}
	OutResolution = Resolution;
	return true;
} 
