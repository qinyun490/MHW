#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Hunter/HunterCharacter.h"
#include "Hunter/HunterWeaponDefinition.h"
#include "Hunter/Weapons/ChargeBladeWeaponComponent.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHunterAxeSawTest, "MHW.Hunter.AxeSaw",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHunterAxeSawTest::RunTest(const FString& Parameters)
{
    UClass* HunterClass = LoadClass<AHunterCharacter>(nullptr, TEXT("/Game/BP/Hunter/BP_Hunter.BP_Hunter_C"));
    FHunterActionRow Row;
    Row.Montage = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/BP/Hunter/动画/盾斧/猎人招式/蒙太奇/敲击.敲击"));
    if (!TestNotNull(TEXT("Hunter blueprint"), HunterClass) || !TestNotNull(TEXT("Axe montage"), Row.Montage.Get())) return false;
    Row.ChargeBladeForm = EChargeBladeForm::Axe;
    Row.AxeSawMaxHitsPerWindow = 1;

    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
    World->InitializeActorsForPlay(FURL());
    UHunterWeaponDefinition* Weapon = NewObject<UHunterWeaponDefinition>();
    Weapon->WeaponLogicClass = UChargeBladeWeaponComponent::StaticClass();
    Weapon->ActionTable = NewObject<UDataTable>(Weapon);
    Weapon->ActionTable->RowStruct = FHunterActionRow::StaticStruct();
    Weapon->ActionTable->AddRow(TEXT("Swing"), Row);
    FHunterActionRule Rule;
    Rule.Input = EHunterCombatInput::Primary;
    Rule.ActionName = TEXT("Swing");
    Weapon->EntryRules.Add(Rule);
    Weapon->SheathedEntryRules.Add(Rule);
    auto SpawnHunter = [&](const FVector& Location)
    {
        AHunterCharacter* Actor = World->SpawnActor<AHunterCharacter>(HunterClass, Location, FRotator::ZeroRotator);
        if (Actor)
        {
            FindFieldChecked<FObjectProperty>(HunterClass, TEXT("CurrentWeapon"))->SetObjectPropertyValue_InContainer(Actor, Weapon);
            Actor->DispatchBeginPlay();
            Actor->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        }
        return Actor;
    };
    AHunterCharacter* Hunter = SpawnHunter(FVector::ZeroVector);
    if (!TestNotNull(TEXT("Test hunter"), Hunter)) return false;
    auto* Blade = Cast<UChargeBladeWeaponComponent>(Hunter->GetEquippedWeaponLogic());
    if (!TestNotNull(TEXT("Charge blade"), Blade)) return false;
    const auto AttackKey = EHunterCombatInput::Primary;
    Hunter->CombatInputPressed(AttackKey);
    if (!TestTrue(TEXT("Attack started from player input"), Hunter->IsAttacking())) return false;

    AActor* Target = World->SpawnActor<AActor>();
    FHitResult Hit(Target, nullptr, FVector::ZeroVector, FVector::UpVector);
    TArray<FAttackDamageEntry> Instant;
    Blade->BuildAdditionalHitDamage(Row, Hit, Instant);
    TestTrue(TEXT("Ordinary axe has no immediate extra hit"), Instant.IsEmpty());
    Blade->HandleActionEvent(TEXT("盾斧.事件.开启红斧"));
    Blade->BuildAdditionalHitDamage(Row, Hit, Instant);
    TestTrue(TEXT("An axe move still assembling the head cannot saw with the sword"), Instant.IsEmpty() && !Blade->CanSawOnContact(Row));
    Blade->HandleActionEvent(TEXT("盾斧.事件.切换斧"));
    Blade->BuildAdditionalHitDamage(Row, Hit, Instant);
    TestTrue(TEXT("Boost adds exactly one immediate damage segment"), Instant.Num() == 1 && Instant[0].IncomingDamage == Row.AxeSawDamage);
    FAttackDamageEntry Saw;
    const double Now = World->GetTimeSeconds();
    TestFalse(TEXT("First contact cannot also tick the saw"), Blade->TryBuildContactDamage(Row, Hit, 1, Now, Saw));
    TestTrue(TEXT("Original press allows a saw tick after the interval"), Blade->TryBuildContactDamage(Row, Hit, 1, Now - 1.0, Saw));
    Blade->OnContactDamageCommitted(Target, 1);
    // 按正常帧长推进到下一次锯击，避免让角色移动在一帧里模拟整个间隔。
    const float Elapsed = Row.AxeSawInterval + 0.02f;
    const int32 Frames = FMath::Max(1, FMath::CeilToInt(Elapsed * 60.f));
    for (int32 Frame = 0; Frame < Frames; ++Frame)
    {
        World->Tick(LEVELTICK_All, Elapsed / Frames);
    }
    TestFalse(TEXT("Window cap still applies after another interval"), Blade->TryBuildContactDamage(Row, Hit, 1, Now - 1.0, Saw));
    TestTrue(TEXT("New window has its own budget"), Blade->TryBuildContactDamage(Row, Hit, 2, Now - 1.0, Saw));
    Hunter->CombatInputPressed(EHunterCombatInput::Aim);
    Hunter->CombatInputReleased(AttackKey);
    TestFalse(TEXT("Holding aim cannot continue the saw"), Blade->TryBuildContactDamage(Row, Hit, 2, Now - 1.0, Saw));
    Blade->BuildAdditionalHitDamage(Row, Hit, Instant);
    TestTrue(TEXT("Tap still earns the immediate extra hit"), Instant.Num() == 1);
    Hunter->CombatInputPressed(AttackKey);
    TestFalse(TEXT("Repressing cannot restart the same swing"), Blade->TryBuildContactDamage(Row, Hit, 2, Now - 1.0, Saw));

    Weapon->bEnablePrimarySecondaryChord = true;
    Weapon->ChordGraceTime = 0.1f;
    Rule.Input = EHunterCombatInput::PrimarySecondary;
    Weapon->EntryRules = {Rule};
    Weapon->SheathedEntryRules = {Rule};
    AHunterCharacter* ComboHunter = SpawnHunter(FVector(1000, 0, 0));
    if (!TestNotNull(TEXT("Chord hunter"), ComboHunter)) return false;
    ComboHunter->CombatInputPressed(AttackKey);
    ComboHunter->CombatInputPressed(EHunterCombatInput::Secondary);
    TestTrue(TEXT("Chord starts a held attack"), ComboHunter->IsAttacking() && ComboHunter->IsActionInputStillHeld());
    ComboHunter->CombatInputCanceled(AttackKey);
    TestFalse(TEXT("Canceling either half of the chord ends its hold"), ComboHunter->IsActionInputStillHeld());
    return true;
}
#endif
