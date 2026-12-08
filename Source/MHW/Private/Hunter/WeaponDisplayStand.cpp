#include "Hunter/WeaponDisplayStand.h"
#include "Hunter/HunterCharacter.h"
#include "Hunter/HunterWeaponDefinition.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

AWeaponDisplayStand::AWeaponDisplayStand()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("StandRoot")));
    auto* Base = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CubeBase"));
    Base->SetupAttachment(GetRootComponent());
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Base->SetStaticMesh(Cube.Object);
    Base->SetRelativeLocation(FVector(0, 0, 32));
    Base->SetRelativeScale3D(FVector(1.2, 1.6, .64));
    Base->SetCanEverAffectNavigation(false);

    PrimaryPreview = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("PrimaryPreview"));
    SecondaryPreview = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SecondaryPreview"));
    for (auto* Part : {PrimaryPreview.Get(), SecondaryPreview.Get()})
    {
        Part->SetupAttachment(GetRootComponent());
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
    }

    auto* KeyLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("InteractionKey"));
    KeyLabel->SetupAttachment(GetRootComponent());
    KeyLabel->SetText(FText::FromString(TEXT("E")));
    KeyLabel->SetWorldSize(30.f);
    KeyLabel->SetHorizontalAlignment(EHTA_Center);
    KeyLabel->SetRelativeLocation(FVector(61, 0, 19));
    static ConstructorHelpers::FObjectFinder<UHunterWeaponDefinition> Bow(TEXT("/Game/BP/Hunter/DA_弓箭.DA_弓箭"));
    DisplayedWeapon = Bow.Object;
}

void AWeaponDisplayStand::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    RefreshDisplay();
}

void AWeaponDisplayStand::RefreshDisplay()
{
    auto Place = [](USkeletalMeshComponent* Part, USkeletalMesh* Model, float Side, float Height)
    {
        Part->SetSkeletalMesh(Model);
        if (!Model) return;
        const FBoxSphereBounds Bounds = Model->GetBounds();
        int32 LongAxis = Bounds.BoxExtent.X > Bounds.BoxExtent.Y ? 0 : 1;
        if (Bounds.BoxExtent.Z > Bounds.BoxExtent[LongAxis]) LongAxis = 2;
        const FVector Axes[] = {FVector::ForwardVector, FVector::RightVector, FVector::UpVector};
        const FQuat Rotation = FQuat::FindBetweenNormals(Axes[LongAxis], FVector::UpVector);
        const float Scale = Height / FMath::Max(1.f, 2.f * Bounds.BoxExtent[LongAxis]);
        const FVector Center(0, Side, 67.f + Height * .5f);
        Part->SetRelativeTransform(FTransform(Rotation, Center - Rotation.RotateVector(Bounds.Origin * Scale), FVector(Scale)));
    };
    Place(PrimaryPreview, DisplayedWeapon ? DisplayedWeapon->PrimaryModel.Get() : nullptr, -26, 131);
    Place(SecondaryPreview, DisplayedWeapon ? DisplayedWeapon->SecondaryModel.Get() : nullptr, 33, 89);
}

bool AWeaponDisplayStand::IsInReach(const AHunterCharacter& Hunter) const
{
    const FVector Center = GetActorLocation() + FVector::UpVector * 64.f;
    return FVector::DistSquared(Center, Hunter.GetActorLocation()) <= FMath::Square(InteractionDistance);
}

bool AWeaponDisplayStand::Exchange(AHunterCharacter& Hunter)
{
    UHunterWeaponDefinition* PreviousWeapon = Hunter.GetWeaponDefinition();
    if (!PreviousWeapon || !IsInReach(Hunter) || !Hunter.EquipWeapon(DisplayedWeapon)) return false;
    DisplayedWeapon = PreviousWeapon;
    RefreshDisplay();
    return true;
}
