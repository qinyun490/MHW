#include "Combat/MonsterBlastArea.h"

#include "Combat/MonsterBlastVisualComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Hunter/HunterCharacter.h"
#include "Em160.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogMonsterBlast, Log, All);

namespace
{
struct FBlastTarget
{
    bool bTouchesBody = false;
    UPrimitiveComponent* Shield = nullptr;
};

bool FindBodyHit(AHunterCharacter& Hunter, const FVector& Origin, float Radius, FHitResult& Hit)
{
    USkeletalMeshComponent* Mesh = Hunter.GetMesh();
    const FVector Center = Hunter.GetActorLocation();
    const FVector RayEnd = Center + (Center - Origin).GetSafeNormal() * 2.0;
    if (Mesh->LineTraceComponent(Hit, Origin, RayEnd, FCollisionQueryParams::DefaultQueryParam)
        && FVector::DistSquared(Origin, Hit.ImpactPoint) <= FMath::Square(double(Radius)))
    {
        return true;
    }

    // 爆炸可能只擦到腿，或者角色正在弯腰，射向胶囊中心的线会落空。
    FClosestPointOnPhysicsAsset Closest;
    if (!Mesh->GetClosestPointOnPhysicsAsset(Origin, Closest, false)
        || Closest.Distance < 0.f || Closest.Distance > Radius)
    {
        return false;
    }
    Hit = FHitResult(&Hunter, Mesh, Closest.ClosestWorldPosition, Closest.Normal);
    Hit.BoneName = Closest.BoneName;
    Hit.TraceStart = Origin;
    Hit.TraceEnd = Closest.ClosestWorldPosition;
    return true;
}
}

AMonsterBlastArea::AMonsterBlastArea()
{
    PrimaryActorTick.bCanEverTick = false;
    Visuals = CreateDefaultSubobject<UMonsterBlastVisualComponent>(TEXT("BlastVisuals"));
    SetRootComponent(Visuals);
}

void AMonsterBlastArea::Arm(const FMonsterBlastSettings& Settings, float DelaySeconds, bool bGrounded)
{
    if (bArmed || IsActorBeingDestroyed()) return;
    if (!FMath::IsFinite(Settings.Radius) || Settings.Radius <= 0.f
        || !FMath::IsFinite(DelaySeconds) || !FMath::IsFinite(Settings.DelaySeconds))
    {
        Destroy();
        return;
    }
    bArmed = true;
    Blast = Settings;
    if (bGrounded) SurfaceClearance = GetActorUpVector() * 2.0;
    const float Fuse = FMath::Max(0.f, DelaySeconds);
    const float Warning = FMath::Clamp(Settings.DelaySeconds, 0.f, Fuse);
    const float TravelTime = Fuse - Warning;
    const double DetonationTime = GetWorld()->GetTimeSeconds() + Fuse;
    if (TravelTime > 0.f)
    {
        GetWorldTimerManager().SetTimer(FuseTimer,
            FTimerDelegate::CreateUObject(this, &ThisClass::BeginWarning, DetonationTime, bGrounded), TravelTime, false);
        return;
    }
    BeginWarning(DetonationTime, bGrounded);
}

void AMonsterBlastArea::BeginWarning(double DetonationTime, bool bGrounded)
{
    // 一波传播到这里才显形。若卡帧跨过起爆时刻，先初始化视觉，再于本帧起爆。
    const float Remaining = FMath::Max(0.0, DetonationTime - GetWorld()->GetTimeSeconds());
    Visuals->StartWarning(Blast.Radius, Remaining, bGrounded);
    if (Remaining <= 0.f)
    {
        Detonate();
        return;
    }
    GetWorldTimerManager().SetTimer(FuseTimer, this, &ThisClass::Detonate, Remaining, false);
}

void AMonsterBlastArea::Detonate()
{
    // 已经放置的地雷有独立计时器，怪物停止当前招式不会撤掉它们。
    const AEm160* Source = Cast<AEm160>(GetOwner());
    if (Source && (!IsValid(Source) || Source->MonsterState->GetState() == EMonsterState::Dead))
    {
        Destroy();
        return;
    }
    Visuals->PlayBurst();
    if (HasAuthority() && FMath::IsFinite(Blast.Damage) && Blast.Damage > 0.f)
    {
        ApplyBlastHits();
    }
    SetLifeSpan(0.9f);
}

void AMonsterBlastArea::ApplyBlastHits()
{
    UWorld* World = GetWorld();
    const FVector Origin = GetActorLocation();
    FCollisionObjectQueryParams Objects(ECC_Pawn);
    Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(MonsterBlast), false, this);
    Query.AddIgnoredActor(GetOwner());
    TArray<FOverlapResult> Overlaps;
    World->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, Objects,
        FCollisionShape::MakeSphere(Blast.Radius), Query);
    UE_LOG(LogMonsterBlast, Verbose, TEXT("Origin=%s R=%.1f overlaps=%d"), *Origin.ToCompactString(), Blast.Radius, Overlaps.Num());

    TMap<AHunterCharacter*, FBlastTarget> Targets;
    for (const FOverlapResult& Overlap : Overlaps)
    {
        AHunterCharacter* Hunter = Cast<AHunterCharacter>(Overlap.GetActor());
        if (!IsValid(Hunter)) continue;
        UPrimitiveComponent* Part = Overlap.GetComponent();
        UE_LOG(LogMonsterBlast, Verbose, TEXT("Hunter overlap: %s"), *GetNameSafe(Part));
        if (Part == Hunter->GetMesh()) Targets.FindOrAdd(Hunter).bTouchesBody = true;
        else if (Hunter->IsGuardSurface(Part)) Targets.FindOrAdd(Hunter).Shield = Part;
    }

    for (const auto& Pair : Targets)
    {
        AHunterCharacter* Hunter = Pair.Key;
        FHitResult BodyHit;
        if (!IsValid(Hunter) || !Pair.Value.bTouchesBody || !FindBodyHit(*Hunter, Origin, Blast.Radius, BodyHit)) continue;

        FCollisionQueryParams CoverQuery = Query;
        CoverQuery.AddIgnoredActor(Hunter);
        // 地雷位于地表接触点。查询端点稍稍离开承载面，避免把地板自身当成遮挡墙。
        const FVector ExposureOrigin = Origin + SurfaceClearance;
        FHitResult Cover;
        if (World->LineTraceSingleByChannel(Cover, ExposureOrigin, BodyHit.ImpactPoint, ECC_Visibility, CoverQuery))
        {
            UE_LOG(LogMonsterBlast, Verbose, TEXT("Cover=%s hit=%s t=%.3f"), *GetNameSafe(Cover.GetActor()), *Cover.ImpactPoint.ToCompactString(), Cover.Time);
            continue;
        }

        FAttackHitRequest Request;
        Request.Attacker = GetOwner();
        Request.EffectCauser = this;
        Request.AttackOrigin = Origin;
        Request.DirectionToHitSource = (Origin - Hunter->GetActorLocation()).GetSafeNormal2D();
        Request.IncomingDamage = Blast.Damage;
        Request.BodyHitReaction = Blast.BodyHitReaction;
        Request.bCanBeGuarded = Blast.bCanBeGuarded;
        Request.FeedbackId = TEXT("锁刃龙.爆炸");

        // 盾只有在爆心到身体的路径上才拦截。格挡失败（如耐力耗尽）后才提交身体接触。
        if (Request.bCanBeGuarded && Pair.Value.Shield &&
            Pair.Value.Shield->LineTraceComponent(Request.Hit, Origin, BodyHit.ImpactPoint, Query))
        {
            const FAttackHitResolution Guard = Hunter->EvaluateAttackHit(Request);
            if (Guard.Outcome == EAttackHitOutcome::Guarded && Hunter->CommitAttackHit(Request, Guard)) continue;
        }
        Request.Hit = BodyHit;
        const FAttackHitResolution Resolution = Hunter->EvaluateAttackHit(Request);
        UE_LOG(LogMonsterBlast, Verbose, TEXT("Body=%s %s bone=%s outcome=%d"), *GetNameSafe(BodyHit.GetActor()),
            *BodyHit.ImpactPoint.ToCompactString(), *BodyHit.BoneName.ToString(), int32(Resolution.Outcome));
        if (Resolution.Outcome != EAttackHitOutcome::Ignored)
        {
            Hunter->CommitAttackHit(Request, Resolution);
        }
    }
}
