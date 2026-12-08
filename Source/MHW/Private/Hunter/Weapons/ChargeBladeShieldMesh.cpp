#include "Hunter/Weapons/ChargeBladeShieldMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

UChargeBladeShieldMesh::UChargeBladeShieldMesh()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Trail(TEXT("/Game/BP/Hunter/特效/M_红斧旋刃残影.M_红斧旋刃残影"));
    TrailPlane = Plane.Object;
    TrailMaterial = Trail.Object;
}

void UChargeBladeShieldMesh::EnsureTrail()
{
    AActor* Owner = GetOwner();
    if (EdgeTrail || !Owner || !TrailPlane || !TrailMaterial || Owner->GetNetMode() == NM_DedicatedServer) return;

    EdgeTrail = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
    EdgeTrail->SetStaticMesh(TrailPlane);
    EdgeTrail->SetMaterial(0, TrailMaterial);
    EdgeTrail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    EdgeTrail->SetGenerateOverlapEvents(false);
    EdgeTrail->SetCanEverAffectNavigation(false);
    EdgeTrail->SetCastShadow(false);
    EdgeTrail->SetVisibility(false);
    EdgeTrail->SetupAttachment(this);
    EdgeTrail->RegisterComponent();
}

void UChargeBladeShieldMesh::SetSawSwingActive(bool bActive)
{
    if (bActive == bSwingActive) return;
    bSwingActive = bActive;
    if (!bActive)
    {
        ContactEnd = -1.;
        return;
    }
    EnsureTrail();
    if (LastPoseTime < 0.) LastPoseTime = GetWorld()->GetTimeSeconds();
}

void UChargeBladeShieldMesh::PulseSaw(float ContactInterval)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (LastPoseTime < 0.) LastPoseTime = Now;
    EnsureTrail();
    // A second body part contacted on this frame extends the same spin.
    ContactEnd = FMath::Max(ContactEnd, Now + FMath::Clamp(ContactInterval * 1.6f, .12f, .3f));
    ContactSpeed = FMath::Clamp(.34f / ContactInterval, 2.8f, 4.2f);
}

void UChargeBladeShieldMesh::StopSaw()
{
    bSwingActive = false;
    LastPoseTime = ContactEnd = CoastStartTime = -1.;
    PhaseTurns = TurnsPerSecond = 0.f;
    if (EdgeTrail) EdgeTrail->SetVisibility(false);
}

void UChargeBladeShieldMesh::AdvanceSpin(double Now)
{
    const float Delta = FMath::Clamp(float(Now - LastPoseTime), 0.f, .1f);
    LastPoseTime = Now;
    if (bSwingActive || Now < ContactEnd)
    {
        CoastStartTime = -1.;
        const float TargetSpeed = Now < ContactEnd ? ContactSpeed : 1.65f;
        TurnsPerSecond = FMath::FInterpTo(TurnsPerSecond, TargetSpeed, Delta, 14.f);
        PhaseTurns = FMath::Frac(PhaseTurns + Delta * TurnsPerSecond);
        return;
    }
    if (CoastStartTime < 0.)
    {
        if (PhaseTurns < UE_KINDA_SMALL_NUMBER)
        {
            StopSaw();
            return;
        }
        CoastStartTime = Now;
        CoastStartTurns = PhaseTurns;
        CoastDuration = FMath::Clamp(2.f * (1.f - PhaseTurns) / FMath::Max(TurnsPerSecond, 1.f), .07f, .34f);
    }
    const float Alpha = float((Now - CoastStartTime) / CoastDuration);
    if (Alpha >= 1.f)
    {
        StopSaw();
        return;
    }
    PhaseTurns = 1.f - (1.f - CoastStartTurns) * FMath::Square(1.f - Alpha);
    TurnsPerSecond = 2.f * (1.f - CoastStartTurns) * (1.f - Alpha) / CoastDuration;
}

void UChargeBladeShieldMesh::FinalizeBoneTransform()
{
    if (bNeedToFlipSpaceBaseBuffers && LastPoseTime >= 0. && GetWorld())
    {
        AdvanceSpin(GetWorld()->GetTimeSeconds());
        TArray<FTransform>& Pose = GetEditableComponentSpaceTransforms();
        const int32 Hub = GetBoneIndex(TEXT("Emblem"));
        const int32 Left = GetBoneIndex(TEXT("L_Blade"));
        const int32 Right = GetBoneIndex(TEXT("R_Blade"));
        const int32 Tip = GetBoneIndex(TEXT("VFX_Attack"));
        if (LastPoseTime >= 0. && Pose.IsValidIndex(Hub) && Pose.IsValidIndex(Left) && Pose.IsValidIndex(Right) && Pose.IsValidIndex(Tip))
        {
            const FVector Centre = Pose[Hub].GetLocation();
            const FVector Width = Pose[Right].GetLocation() - Pose[Left].GetLocation();
            const FVector Radial = Pose[Tip].GetLocation() - Centre;
            const FVector Axis = FVector::CrossProduct(Width, Radial).GetSafeNormal();
            if (!Axis.IsNearlyZero())
            {
                const FQuat Spin(Axis, UE_TWO_PI * PhaseTurns);
                // These four bones skin all visible blade vertices on it0900_0021.
                // Holder skins the grip. Keep it and all trace reference sockets fixed.
                static const FName BladeBones[] = {TEXT("HJ_1"), TEXT("HJ_0"), TEXT("L_HJ_0"), TEXT("R_HJ_0")};
                for (const FName Bone : BladeBones)
                {
                    const int32 Index = GetBoneIndex(Bone);
                    if (!Pose.IsValidIndex(Index)) continue;
                    FTransform& Blade = Pose[Index];
                    Blade.SetLocation(Centre + Spin.RotateVector(Blade.GetLocation() - Centre));
                    Blade.SetRotation((Spin * Blade.GetRotation()).GetNormalized());
                }
                if (EdgeTrail)
                {
                    // The outer fins reach 105 cm from the hub in the open pose.
                    // The tip reference is 59 cm from the same hub on this shield.
                    const float PlaneScale = Radial.Size() * (110.f / (59.f * 50.f));
                    const FQuat PlaneRotation = Spin * FRotationMatrix::MakeFromXZ(Width, Axis).ToQuat();
                    EdgeTrail->SetRelativeTransform(FTransform(PlaneRotation, Centre - Axis * 5.f, FVector(PlaneScale, PlaneScale, 1.f)));
                    EdgeTrail->SetCustomPrimitiveDataFloat(0, FMath::Clamp(TurnsPerSecond / 3.25f, 0.f, 1.f));
                    EdgeTrail->SetVisibility(true);
                }
            }
            else if (EdgeTrail) EdgeTrail->SetVisibility(false);
        }
    }
    Super::FinalizeBoneTransform();
}

void UChargeBladeShieldMesh::OnUnregister()
{
    StopSaw();
    if (EdgeTrail)
    {
        EdgeTrail->DestroyComponent();
        EdgeTrail = nullptr;
    }
    Super::OnUnregister();
}
