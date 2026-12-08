#include "Combat/TrainingDummy.h"
#include "Combat/CombatDamageFeed.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float WoundFadeDuration = .45f;
}

ATrainingDummy::ATrainingDummy()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
    SetRootComponent(HitBox);
    HitBox->InitBoxExtent(FVector(35.f, 35.f, 85.f));
    HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    HitBox->SetCollisionObjectType(ECC_WorldDynamic);
    HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
    HitBox->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
    HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    HitBox->SetGenerateOverlapEvents(false);

    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(HitBox);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetReceivesDecals(true);

    WoundDecal = CreateDefaultSubobject<UDecalComponent>(TEXT("WoundDecal"));
    WoundDecal->SetupAttachment(Mesh);
    WoundDecal->DecalSize = FVector(16.f, 16.f, 16.f);
    WoundDecal->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/Combat/Materials/M_Wound.M_Wound"));
    WoundDecal->SetDecalMaterial(Material.Object);
}

void ATrainingDummy::PlaceWoundDecal(const FHitResult& Hit)
{
    FVector Normal = (Hit.bStartPenetrating ? Hit.Normal : Hit.ImpactNormal).GetSafeNormal();
    if (Normal.IsNearlyZero()) Normal = (Hit.TraceStart - Hit.TraceEnd).GetSafeNormal();
    if (Normal.IsNearlyZero()) Normal = GetActorForwardVector();
    FVector Point = Hit.bStartPenetrating ? Hit.Location : Hit.ImpactPoint;
    FVector Closest;
    if (Hit.bStartPenetrating && HitBox->GetClosestPointOnCollision(Point, Closest) > 0.f) Point = Closest;

    // 用命中方向回查自定义模型表面，碰撞盒与模型有间隔时也能贴近皮肤。
    const float SearchDepth = HitBox->GetScaledBoxExtent().Size() * 2.f;
    FHitResult Surface;
    if (Mesh->LineTraceComponent(Surface, Point + Normal * SearchDepth, Point - Normal * SearchDepth,
        FCollisionQueryParams(SCENE_QUERY_STAT(DummyWoundSurface), true)))
    {
        Point = Surface.ImpactPoint;
        Normal = Surface.ImpactNormal;
    }
    WoundDecal->SetWorldLocationAndRotation(Point + Normal * 2.f, (-Normal).Rotation());
}

bool ATrainingDummy::GetOpenWoundLocation(FVector& OutPoint) const
{
    if (WoundPhase != EWoundPhase::Open) return false;
    OutPoint = WoundDecal->GetComponentLocation();
    return true;
}

bool ATrainingDummy::IsWoundVisibleFrom(const FVector& Eye, const FVector& Point, const AActor* Viewer) const
{
    FHitResult Hit;
    return !GetWorld()->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility,
        FCollisionQueryParams(SCENE_QUERY_STAT(DummyWoundVisibility), false, Viewer))
        || (Hit.GetActor() == this && FVector::DistSquared(Hit.ImpactPoint, Point) <= FMath::Square(WoundAimRadius));
}

bool ATrainingDummy::TryBreakFocusedWound()
{
    if (WoundPhase != EWoundPhase::Open) return false;
    WoundPhase = EWoundPhase::Fading;
    PhaseDamage = 0.f;
    FadeElapsed = 0.f;
    SetActorTickEnabled(true);
    return true;
}

void ATrainingDummy::ApplyWoundDamage(float Damage, const FHitResult& Hit)
{
    if (WoundPhase == EWoundPhase::Fading) return;
    const bool bOpening = WoundPhase == EWoundPhase::Closed;
    PhaseDamage += Damage;
    if (PhaseDamage < (bOpening ? WoundOpenDamage : WoundBreakDamage)) return;
    PhaseDamage = 0.f;
    if (bOpening)
    {
        WoundPhase = EWoundPhase::Open;
        PlaceWoundDecal(Hit);
        if (GetNetMode() == NM_DedicatedServer || !WoundDecal->GetDecalMaterial()) return;
        if (!WoundMaterial) WoundMaterial = WoundDecal->CreateDynamicMaterialInstance();
        if (WoundMaterial)
        {
            WoundMaterial->SetScalarParameterValue(TEXT("Opacity"), 1.f);
            WoundMaterial->SetScalarParameterValue(TEXT("Glow"), 1.5f);
            WoundDecal->SetVisibility(true);
        }
        return;
    }
    TryBreakFocusedWound();
}

void ATrainingDummy::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (WoundPhase != EWoundPhase::Fading) return;
    FadeElapsed += DeltaSeconds;
    const float Opacity = 1.f - FMath::Clamp(FadeElapsed / WoundFadeDuration, 0.f, 1.f);
    if (WoundMaterial)
    {
        WoundMaterial->SetScalarParameterValue(TEXT("Opacity"), Opacity);
        WoundMaterial->SetScalarParameterValue(TEXT("Glow"), 6.f * Opacity);
    }
    if (Opacity > 0.f) return;
    WoundDecal->SetVisibility(false);
    WoundPhase = EWoundPhase::Closed;
    SetActorTickEnabled(false);
}

FAttackHitResolution ATrainingDummy::EvaluateAttackHit(const FAttackHitRequest& Request) const
{
    FAttackHitResolution Resolution;
    if (Request.Hit.GetActor() == this && FMath::IsFinite(Request.IncomingDamage) && Request.IncomingDamage > 0.f)
    {
        Resolution.Outcome = EAttackHitOutcome::BodyHit;
        Resolution.DamageToApply = Request.IncomingDamage;
        Resolution.bConsumeHit = true;
    }
    return Resolution;
}

bool ATrainingDummy::CommitAttackHit(const FAttackHitRequest& Request, const FAttackHitResolution& Resolution)
{
    if (Request.Hit.GetActor() != this || Resolution.Outcome != EAttackHitOutcome::BodyHit ||
        !FMath::IsFinite(Resolution.DamageToApply) || Resolution.DamageToApply <= 0.f) return false;

    UCombatDamageFeed* Feed = GetWorld()->GetSubsystem<UCombatDamageFeed>();
    const auto EmitSegment = [&](float Damage, EAttackDamageStage Stage, FName FeedbackId)
    {
        if (!FMath::IsFinite(Damage) || Damage <= 0.f) return;
        TotalDamageReceived += Damage;
        ApplyWoundDamage(Damage, Request.Hit);
        if (Feed) Feed->OnDamageCommitted.Broadcast(Request, {Stage, NAME_None, FeedbackId, Damage});
    };
    EmitSegment(Resolution.DamageToApply, Request.DamageStage, Request.FeedbackId);
    for (const FAttackDamageEntry& Entry : Request.AdditionalDamage)
        EmitSegment(Entry.IncomingDamage, EAttackDamageStage::Additional, Entry.FeedbackId);
    return true;
}
