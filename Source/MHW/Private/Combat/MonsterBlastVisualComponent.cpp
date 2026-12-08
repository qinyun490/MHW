#include "Combat/MonsterBlastVisualComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float BurstDuration = 0.86f;
}

UMonsterBlastVisualComponent::UMonsterBlastVisualComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> GroundAsset(
        TEXT("/Game/BP/em_160/特效/M_锁刃龙地脉.M_锁刃龙地脉"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> PlumeAsset(
        TEXT("/Game/BP/em_160/特效/M_锁刃龙爆流.M_锁刃龙爆流"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneAsset(TEXT("/Engine/BasicShapes/Plane.Plane"));
    GroundMaterial = GroundAsset.Object;
    PlumeMaterial = PlumeAsset.Object;
    Plane = PlaneAsset.Object;
}

void UMonsterBlastVisualComponent::StartWarning(float Radius, float Delay, bool bGrounded)
{
    AActor* Owner = GetOwner();
    if (!Owner || Owner->GetNetMode() == NM_DedicatedServer || Radius <= 0.f || Glow) return;

    BlastRadius = Radius;
    WarningDuration = FMath::Max(Delay, UE_SMALL_NUMBER);
    bOnGround = bGrounded;
    const FVector Location = GetComponentLocation();
    const float Seed = FRandomStream(GetTypeHash(Location)).FRand();

    if (bOnGround && GroundMaterial)
    {
        Ground = UMaterialInstanceDynamic::Create(GroundMaterial, this);
        Ground->SetScalarParameterValue(TEXT("Seed"), Seed);
        auto* Decal = NewObject<UDecalComponent>(Owner);
        Decal->SetupAttachment(this);
        Decal->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
        Decal->DecalSize = FVector(FMath::Clamp(Radius * .20f, 18.f, 70.f), Radius, Radius);
        Decal->SetDecalMaterial(Ground);
        Decal->SetFadeScreenSize(0.f);
        Decal->RegisterComponent();
    }
    if (Plane && PlumeMaterial)
    {
        Plume = UMaterialInstanceDynamic::Create(PlumeMaterial, this);
        Plume->SetScalarParameterValue(TEXT("Seed"), Seed);
        PlumeCard = NewObject<UStaticMeshComponent>(Owner);
        PlumeCard->SetupAttachment(this);
        PlumeCard->SetStaticMesh(Plane);
        PlumeCard->SetMaterial(0, Plume);
        PlumeCard->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
        PlumeCard->SetGenerateOverlapEvents(false);
        PlumeCard->SetCanEverAffectNavigation(false);
        PlumeCard->SetCastShadow(false);
        PlumeCard->SetReceivesDecals(false);
        PlumeCard->RegisterComponent();
    }
    Glow = NewObject<UPointLightComponent>(Owner);
    Glow->SetupAttachment(this);
    Glow->SetRelativeLocation(FVector(0.f, 0.f, bOnGround ? Radius*.16f : 0.f));
    Glow->SetCastShadows(false);
    Glow->SetLightColor(FLinearColor(1.f,.025f,.065f));
    Glow->SetAttenuationRadius(Radius*1.45f);
    Glow->RegisterComponent();
    UpdateEffect();
    SetComponentTickEnabled(true);
}

void UMonsterBlastVisualComponent::PlayBurst()
{
    if (!Glow || bBurst) return;
    bBurst = true;
    Elapsed = 0.f;
    UpdateEffect();
}

void UMonsterBlastVisualComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    Elapsed += DeltaTime;
    UpdateEffect();
    if (bBurst && Elapsed >= BurstDuration) SetComponentTickEnabled(false);
}

void UMonsterBlastVisualComponent::UpdateEffect()
{
    const float Phase = bBurst ? FMath::Clamp(Elapsed / BurstDuration, 0.f, 1.f)
                               : FMath::Clamp(Elapsed / WarningDuration - 1.f, -1.f, -.0001f);
    if (Ground) Ground->SetScalarParameterValue(TEXT("Phase"), Phase);
    if (Plume && PlumeCard)
    {
        // 地面效果沿坡面法线喷起，刃尖爆点允许火花向中心下方扩散。
        const FVector Up = GetUpVector();
        const float Height = BlastRadius * 1.6f;
        const FVector Base = GetComponentLocation() - Up * (bOnGround ? 0.f : Height * .33f);
        Plume->SetScalarParameterValue(TEXT("Phase"), Phase);
        Plume->SetScalarParameterValue(TEXT("Height"), Height);
        Plume->SetVectorParameterValue(TEXT("Origin"), FLinearColor(Base.X, Base.Y, Base.Z));
        Plume->SetVectorParameterValue(TEXT("Axis"), FLinearColor(Up.X, Up.Y, Up.Z));

        const FVector Center = Base + Up * (Height * .5f);
        FVector Right = GetRightVector();
        if (const auto* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
        {
            const FVector CameraTangent = FVector::CrossProduct(Up, Camera->GetCameraLocation() - Center);
            if (!CameraTangent.IsNearlyZero()) Right = CameraTangent.GetSafeNormal();
        }
        PlumeCard->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXY(Right, Up).ToQuat(), Center,
            FVector(2.f * BlastRadius / 100.f, Height / 100.f, 1.f)));
    }
    const float Intensity = bBurst ? 7500.f * FMath::Square(1.f - Phase)
                                  : (1.f + Phase) * (130.f + 65.f * FMath::Sin(Elapsed * 21.f));
    Glow->SetIntensity(Intensity);
}
