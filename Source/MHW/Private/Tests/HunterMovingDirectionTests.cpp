#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "AIController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Hunter/HunterAnimInstance.h"
#include "Hunter/HunterCharacter.h"
#include "Hunter/HunterWeaponDefinition.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHunterMovingDirectionTest, "MHW.Hunter.MovingDirection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHunterMovingDirectionTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    AHunterCharacter* Hunter = World->SpawnActor<AHunterCharacter>();
    UHunterWeaponDefinition* Weapon = NewObject<UHunterWeaponDefinition>(Hunter);
    FindFieldChecked<FObjectProperty>(Hunter->GetClass(), TEXT("CurrentWeapon"))
        ->SetObjectPropertyValue_InContainer(Hunter, Weapon);
    Hunter->DispatchBeginPlay();
    AAIController* Controller = World->SpawnActor<AAIController>();
    Controller->Possess(Hunter);
    Controller->SetControlRotation(FRotator::ZeroRotator);
    Hunter->SetActorRotation(FRotator::ZeroRotator);
    UCharacterMovementComponent* Movement = Hunter->GetCharacterMovement();
    Movement->SetMovementMode(MOVE_Walking);
    Movement->Velocity = FVector(200.f, 0.f, 0.f);
    UHunterAnimInstance* Anim = NewObject<UHunterAnimInstance>(Hunter->GetMesh());
    auto Angle = [Anim](const TCHAR* Name)
    {
        return FindFieldChecked<FFloatProperty>(Anim->GetClass(), Name)->GetPropertyValue_InContainer(Anim);
    };
    auto CheckAngle = [&](const TCHAR* What, const TCHAR* Property, float Expected)
    {
        TestNearlyEqual(What, Angle(Property), Expected, 0.01f);
    };

    Hunter->Move(FVector2D(0.f, 1.f));
    Anim->NativeUpdateAnimation(1.f / 60.f);
    Hunter->Move(FVector2D(1.f, 0.f));  // 朝前跑时改推右，实际速度仍沿 +X。
    Anim->NativeUpdateAnimation(1.f / 60.f);
    CheckAngle(TEXT("Input is already right of the hunter"), TEXT("DesiredMoveAngle"), 90.f);
    CheckAngle(TEXT("Travel is still forward"), TEXT("VelocityMoveAngle"), 0.f);
    TestTrue(TEXT("Animation starts steering before velocity changes"),
        Angle(TEXT("MovementDirection")) > 0.f && Angle(TEXT("MovementDirection")) < 90.f);

    Hunter->SetActorRotation(FRotator(0.f, 30.f, 0.f));
    Anim->NativeUpdateAnimation(0.1f);
    CheckAngle(TEXT("Only the remaining 60 degrees are sampled"), TEXT("MovementDirection"), 60.f);
    Hunter->SetActorRotation(FRotator(0.f, 90.f, 0.f));
    Anim->NativeUpdateAnimation(1.f / 60.f);
    CheckAngle(TEXT("Aligned body returns to forward gait"), TEXT("MovementDirection"), 0.f);

    Hunter->SetActorRotation(FRotator::ZeroRotator);
    Hunter->CombatInputPressed(EHunterCombatInput::Aim);
    Anim->NativeUpdateAnimation(1.f / 60.f);
    TestFalse(TEXT("Focused movement does not turn body to input"), Movement->bOrientRotationToMovement);
    CheckAngle(TEXT("Focused right input stays a right strafe"), TEXT("MovementDirection"), 90.f);

    Hunter->Move(FVector2D(0.f, 1.f));
    Controller->SetControlRotation(FRotator(0.f, 179.f, 0.f));
    Anim->NativeUpdateAnimation(0.1f);
    Controller->SetControlRotation(FRotator(0.f, -179.f, 0.f));
    Anim->NativeUpdateAnimation(1.f / 60.f);
    CheckAngle(TEXT("Camera-relative input crosses rear seam by two degrees"), TEXT("MovementDirection"), -179.f);
    Movement->Velocity = FVector(0.f, -150.f, 0.f);
    Hunter->Move(FVector2D::ZeroVector);
    Anim->NativeUpdateAnimation(1.f / 60.f);
    CheckAngle(TEXT("Released input follows braking velocity"), TEXT("MovementDirection"), -90.f);
    Movement->Velocity = FVector::ZeroVector;
    Anim->NativeUpdateAnimation(1.f / 60.f);
    CheckAngle(TEXT("Standing has no moving-direction sample"), TEXT("MovementDirection"), 0.f);

    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
#endif
