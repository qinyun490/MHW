#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Templates/UnrealTemplate.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Combat/Components/MonsterPartComponent.h"
#include "Em160.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/UnrealType.h"
#include "GameFramework/Actor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterStateFlowTest, "MHW.AI.State.Flow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterStateFlowTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    AActor* Owner = World->SpawnActor<AActor>();
    UMonsterStateComponent* State = NewObject<UMonsterStateComponent>(Owner);
    Owner->AddInstanceComponent(State);
    State->RegisterComponent();

    TestFalse(TEXT("Idle cannot bypass alert"), State->HandleTargetAcquired());
    TestTrue(TEXT("Alert request"), State->HandleAlertRequested());
    TestFalse(TEXT("Wrong completion does not exit special"),
        State->HandleSpecialFinished(EMonsterSpecialAction::EnrageRoar, true, true));
    TestTrue(TEXT("Alert completes"), State->HandleSpecialFinished(EMonsterSpecialAction::AlertRoar, true, true));
    TestTrue(TEXT("Combat"), State->GetState() == EMonsterState::Combat);

    TestFalse(TEXT("Cannot bypass charge gate"), State->SetCombatMode(EMonsterCombatMode::Enraged));
    State->UpdateHealthRatio(0.2f);
    TestTrue(TEXT("Low health is exhausted"), State->GetCombatMode() == EMonsterCombatMode::Exhausted);
    State->AdvanceEnrageCharge(49.f);
    TestEqual(TEXT("Attack time charge"), State->GetEnrageCharge(), 98.f);
    TestTrue(TEXT("Below threshold stays combat"), State->GetState() == EMonsterState::Combat);
    State->AdvanceEnrageCharge(1.f);
    TestTrue(TEXT("Threshold requests roar"), State->GetSpecialAction() == EMonsterSpecialAction::EnrageRoar);
    TestFalse(TEXT("Roar has not granted enrage yet"), State->IsEnraged());
    TestTrue(TEXT("Failed roar exits"), State->HandleSpecialFinished(EMonsterSpecialAction::EnrageRoar, false, true));
    TestEqual(TEXT("Failure preserves charge"), State->GetEnrageCharge(), 100.f);
    TestFalse(TEXT("Retry cooldown"), State->HandleSpecialRequested(EMonsterSpecialAction::EnrageRoar));
    for (int32 I = 0; I < 40; ++I) World->Tick(LEVELTICK_All, 0.1f);
    State->AdvanceEnrageCharge(0.f);
    TestTrue(TEXT("Retry after cooldown"), State->GetSpecialAction() == EMonsterSpecialAction::EnrageRoar);
    State->HandleSpecialFinished(EMonsterSpecialAction::EnrageRoar, true, true);
    TestTrue(TEXT("Enrage overrides exhaustion"), State->IsEnraged());
    TestTrue(TEXT("Enrage does not imply liberation"), State->GetEnergyMode() == EMonsterEnergyMode::Normal);
    TestEqual(TEXT("Successful roar consumes charge"), State->GetEnrageCharge(), 0.f);
    State->AdvanceEnrageCharge(50.f);
    State->AdvanceEnrageCharge(100.f);
    TestEqual(TEXT("No charging while enraged"), State->GetEnrageCharge(), 0.f);
    TestTrue(TEXT("Control request"), State->HandleControlRequested(EMonsterControlType::Flinch));
    TestFalse(TEXT("Control does not stack"), State->HandleControlRequested(EMonsterControlType::Flinch));
    TestTrue(TEXT("Mode survives control"), State->GetCombatMode() == EMonsterCombatMode::Enraged);
    TestTrue(TEXT("End flinch early"), State->RequestControlRelease());
    TestTrue(TEXT("Release flag"), State->IsControlReleaseRequested());
    State->HandleControlFinished(false);
    TestTrue(TEXT("Lost target after control enters search"), State->GetState() == EMonsterState::Searching);
    TestFalse(TEXT("Release flag reset"), State->IsControlReleaseRequested());
    State->HandleTargetAcquired();
    TestTrue(TEXT("Reacquired without roar"), State->GetState() == EMonsterState::Combat);
    State->UpdateCombatTargetStatus(false, false, 2.f);
    TestTrue(TEXT("Invalid target enters search immediately"), State->GetState() == EMonsterState::Searching);
    State->HandleSearchExpired();
    TestTrue(TEXT("Search timeout enters idle"), State->GetState() == EMonsterState::Idle);

    TestTrue(TEXT("Death"), State->HandleDeathRequested());
    TestFalse(TEXT("Late alert cannot revive"), State->HandleAlertRequested());
    TestFalse(TEXT("Late control cannot revive"), State->HandleControlRequested(EMonsterControlType::Flinch));
    TestFalse(TEXT("Late mode change cannot revive"), State->SetCombatMode(EMonsterCombatMode::Normal));
    TestTrue(TEXT("Death presentation once"), State->TryStartDeathPresentation());
    TestFalse(TEXT("No replay"), State->TryStartDeathPresentation());
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterModeExpiryTest, "MHW.AI.State.ModeExpiry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMonsterModeExpiryTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    AActor* Owner = World->SpawnActor<AActor>();
    UMonsterStateComponent* State = NewObject<UMonsterStateComponent>(Owner);
    Owner->AddInstanceComponent(State);
    State->RegisterComponent();
    State->HandleAlertRequested();
    State->HandleSpecialFinished(EMonsterSpecialAction::AlertRoar, true, true);
    State->UpdateHealthRatio(0.2f);
    State->AdvanceEnrageCharge(50.f);
    State->AdvanceEnrageCharge(0.f);
    State->HandleSpecialFinished(EMonsterSpecialAction::EnrageRoar, true, true);
    TestTrue(TEXT("Starts enraged"), State->IsEnraged());
    // TimerManager ticks at most once per engine frame. Restore the test frame counter.
    {
        TGuardValue<uint64> FrameGuard(GFrameCounter, GFrameCounter + 1);
        World->GetTimerManager().Tick(0.01f);
        ++GFrameCounter;
        World->GetTimerManager().Tick(31.f);
    }
    TestTrue(TEXT("Expiry returns to low-health exhaustion"), State->GetCombatMode() == EMonsterCombatMode::Exhausted);
    TestTrue(TEXT("Anger expiry does not grant liberation"), State->GetEnergyMode() == EMonsterEnergyMode::Normal);
    State->UpdateHealthRatio(0.8f);
    TestTrue(TEXT("Healing returns to normal"), State->GetCombatMode() == EMonsterCombatMode::Normal);
    for (int32 I = 0; I < 40; ++I) World->Tick(LEVELTICK_All, 0.1f);
    State->HandleControlRequested(EMonsterControlType::Flinch);
    State->AdvanceEnrageCharge(50.f);
    State->AdvanceEnrageCharge(20.f);
    TestTrue(TEXT("Charge cannot interrupt control"), State->GetState() == EMonsterState::Controlled);
    State->HandleControlFinished(true);
    State->AdvanceEnrageCharge(0.f);
    TestTrue(TEXT("Control time does not accumulate enrage"), State->GetState() == EMonsterState::Combat);
    State->HandleDeathRequested();
    TestFalse(TEXT("Late roar completion cannot grant enrage"), State->HandleSpecialFinished(EMonsterSpecialAction::EnrageRoar, true, true));
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterLiberationTest, "MHW.AI.State.Liberation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMonsterLiberationTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    AActor* Owner = World->SpawnActor<AActor>();
    UMonsterStateComponent* State = NewObject<UMonsterStateComponent>(Owner);
    Owner->AddInstanceComponent(State);
    State->RegisterComponent();
    // 这个无 GameMode 的测试世界手动推进组件；正式关卡由组件 Tick 调度。
    State->SetComponentTickEnabled(false);
    auto TickSeconds = [World, Component = static_cast<UActorComponent*>(State)](int32 Seconds)
    {
        for (int32 Step = 0; Step < Seconds * 5; ++Step)
        {
            World->Tick(LEVELTICK_All, .2f);
            Component->TickComponent(.2f, LEVELTICK_All, &Component->PrimaryComponentTick);
        }
    };
    TickSeconds(2);
    TestEqual(TEXT("Patrol does not charge"), State->GetLiberationCharge(), 0.f);
    State->HandleAlertRequested();
    State->HandleSpecialFinished(EMonsterSpecialAction::AlertRoar, true, true);
    TestEqual(TEXT("Normal wait chance"), State->GetWaitActionChance(.5f, .85f), .5f);
    State->ApplyBladeHit(TEXT("R_Blade"), 1000.f);
    TestEqual(TEXT("Closed blade damage cannot accelerate liberation"), State->GetLiberationCharge(), 0.f);
    TickSeconds(10);
    const float Partial = State->GetLiberationCharge();
    TestTrue(TEXT("Combat charges without any attacks"), FMath::IsNearlyEqual(Partial, 40.f, 1.5f));
    State->HandleControlRequested(EMonsterControlType::Flinch);
    TickSeconds(3);
    TestEqual(TEXT("Control pauses the charging clock"), State->GetLiberationCharge(), Partial);
    State->HandleControlFinished(true);
    TickSeconds(16);
    TestTrue(TEXT("Charge alone requests liberation roar"), State->GetSpecialAction() == EMonsterSpecialAction::EnterEnergy);
    TestFalse(TEXT("Liberation waits for successful roar"), State->IsLiberated());
    State->HandleSpecialFinished(EMonsterSpecialAction::EnterEnergy, false, true);
    TestEqual(TEXT("Failed liberation preserves charge"), State->GetLiberationCharge(), 100.f);
    TestFalse(TEXT("Liberation retry cooldown"), State->HandleSpecialRequested(EMonsterSpecialAction::EnterEnergy));
    State->AdvanceEnrageCharge(50.f);
    State->HandleSpecialFinished(EMonsterSpecialAction::EnrageRoar, true, true);
    TestTrue(TEXT("Anger is independent"), State->IsEnraged() && !State->IsLiberated());
    TestEqual(TEXT("Anger skips wait"), State->GetWaitActionChance(.5f, .85f), 0.f);
    for (int32 I = 0; I < 40; ++I) World->Tick(LEVELTICK_All, .1f);
    State->TryStartPendingRoar();
    TestTrue(TEXT("Liberation roar succeeds"), State->HandleSpecialFinished(EMonsterSpecialAction::EnterEnergy, true, true));
    TestTrue(TEXT("Both modes coexist"), State->IsEnraged() && State->IsLiberated());
    TickSeconds(5);
    TestEqual(TEXT("Open blades do not precharge the next liberation"), State->GetLiberationCharge(), 0.f);
    State->UpdateHealthRatio(.2f);
    TestTrue(TEXT("Low health cannot replace active anger"), State->IsEnraged());
    {
        TGuardValue<uint64> FrameGuard(GFrameCounter, GFrameCounter + 1);
        World->GetTimerManager().Tick(.01f);
        ++GFrameCounter;
        World->GetTimerManager().Tick(31.f);
    }
    TestTrue(TEXT("Anger expiry preserves liberation"), State->IsLiberated() && State->GetCombatMode() == EMonsterCombatMode::Exhausted);
    TestEqual(TEXT("Exhaustion increases wait chance"), State->GetWaitActionChance(.5f, .85f), .85f);
    State->ApplyBladeHit(TEXT("R_Blade"), 60.f);
    State->ApplyBladeHit(TEXT("L_Blade"), 120.f);
    TestTrue(TEXT("Only the left blade closes"), State->GetBladeForm() == EArkveldBladeForm::Right);
    TestTrue(TEXT("The reaction identifies the blade just suppressed"), State->GetHitReaction() == EArkveldHitReaction::LeftBladeSuppressed);
    TestTrue(TEXT("The first suppressed blade causes flinch"), State->GetControlType() == EMonsterControlType::Flinch);
    State->ApplyBladeHit(TEXT("L_Blade"), 120.f);
    TestTrue(TEXT("A closed blade cannot suppress the opposite side"), State->GetBladeForm() == EArkveldBladeForm::Right);
    State->ApplyBladeHit(TEXT("R_Blade"), 60.f);
    TestFalse(TEXT("The last blade closes"), State->IsLiberated());
    TestTrue(TEXT("The final blade uses the liberation ending reaction"), State->GetHitReaction() == EArkveldHitReaction::LiberationEnded);
    TestTrue(TEXT("Both blades suppressed during flinch cause a topple"), State->GetControlType() == EMonsterControlType::Topple);
    State->HandleControlFinished(true);
    TickSeconds(26);
    TestTrue(TEXT("Second liberation completes"), State->HandleSpecialFinished(EMonsterSpecialAction::EnterEnergy, true, true));
    State->ApplyBladeHit(TEXT("R_Blade"), 60.f);
    TestTrue(TEXT("The next liberation starts with fresh blade thresholds"), State->GetBladeForm() == EArkveldBladeForm::Both);
    State->EndLiberation();
    TestEqual(TEXT("Next liberation starts fresh"), State->GetLiberationCharge(), 0.f);
    State->HandleDeathRequested();
    TickSeconds(2);
    TestEqual(TEXT("Death stops the liberation clock"), State->GetLiberationCharge(), 0.f);
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterLethalBreakTest, "MHW.AI.State.LethalPartBreak",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterLethalBreakTest::RunTest(const FString& Parameters)
{
    USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Engine/EngineMeshes/SkeletalCube.SkeletalCube"));
    if (!TestNotNull(TEXT("Test mesh"), Mesh)) return false;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    // 只测致死与破坏的优先级，裸 C++ 怪物没有蓝图上的行为树。
    AEm160* Monster = World->SpawnActorDeferred<AEm160>(AEm160::StaticClass(), FTransform::Identity);
    Monster->AutoPossessAI = EAutoPossessAI::Disabled;
    Monster->FinishSpawning(FTransform::Identity);
    FMonsterPartDefinition Chain;
    Chain.PartId = TEXT("TestChain");
    Chain.RootBoneName = Mesh->GetRefSkeleton().GetBoneName(0);
    Chain.BreakThreshold = 100.f;
    Chain.BreakReaction = EMonsterControlType::Flinch;
    Chain.bIsChainBlade = true;
    auto* Property = FindFProperty<FArrayProperty>(UMonsterPartComponent::StaticClass(), TEXT("PartDefinitions"));
    Property->ContainerPtrToValuePtr<TArray<FMonsterPartDefinition>>(Monster->MonsterParts.Get())->Add(Chain);
    UPhysicsAsset* Physics = NewObject<UPhysicsAsset>(Monster);
    auto* Body = NewObject<USkeletalBodySetup>(Physics);
    Body->BoneName = Chain.RootBoneName;
    Body->AggGeom.SphereElems.AddDefaulted_GetRef().Radius = 10.f;
    Physics->SkeletalBodySetups.Add(Body);
    Physics->UpdateBodySetupIndexMap();
    Monster->GetMesh()->SetSkeletalMeshAsset(Mesh);
    Monster->GetMesh()->SetPhysicsAsset(Physics, true);
    Monster->DispatchBeginPlay();
    int32 Breaks = 0;
    int32 Flinches = 0;
    Monster->MonsterParts->OnPartBroken.AddLambda([&](FName Part){ if (Part == Chain.PartId) ++Breaks; });
    Monster->MonsterState->OnStateChanged.AddLambda([&](EMonsterState, EMonsterState Next)
    {
        if (Next == EMonsterState::Controlled) ++Flinches;
    });
    FAttackHitRequest Request;
    Request.Hit = FHitResult(Monster, Monster->GetMesh(), FVector::ZeroVector, FVector::UpVector);
    Request.Hit.BoneName = Chain.RootBoneName;
    Request.IncomingDamage = 10.f;
    TestTrue(TEXT("Chain hit committed"), Monster->CommitAttackHit(Request, Monster->EvaluateAttackHit(Request)));
    TestEqual(TEXT("A physical hit on a closed blade does not charge liberation"), Monster->MonsterState->GetLiberationCharge(), 0.f);
    Request.IncomingDamage = 1000.f;
    TestTrue(TEXT("Lethal hit committed"), Monster->CommitAttackHit(Request, Monster->EvaluateAttackHit(Request)));
    TestEqual(TEXT("Broken once"), Breaks, 1);
    TestEqual(TEXT("No flinch on lethal break"), Flinches, 0);
    TestTrue(TEXT("Death wins"), Monster->MonsterState->GetState() == EMonsterState::Dead);
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArkveldApproachAndBladeTest, "MHW.AI.State.ArkveldCombatData",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FArkveldApproachAndBladeTest::RunTest(const FString& Parameters)
{
    UClass* MonsterClass = LoadClass<AEm160>(nullptr, TEXT("/Game/BP/em_160/BP_Em160.BP_Em160_C"));
    if (!TestNotNull(TEXT("Arkveld Blueprint"), MonsterClass)) return false;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    AEm160* Monster = World->SpawnActor<AEm160>(MonsterClass);
    Monster->DispatchBeginPlay();
    ACharacter* Target = World->SpawnActor<ACharacter>(FVector(400.f, 0.f, 100.f), FRotator::ZeroRotator);
    const FVector Front = Monster->GetActorForwardVector();
    const FVector LevelOrigin = Monster->GetActorLocation() +
        FVector::UpVector * (Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Monster->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    Target->SetActorLocation(LevelOrigin + Front * 400.f);
    Monster->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    TestFalse(TEXT("Long leap overshoots a target 4 metres ahead"), Monster->CanUseActionAgainst(TEXT("飞天位移"), *Target));
    TestTrue(TEXT("Short leap closes on a target 4 metres ahead"), Monster->CanUseActionAgainst(TEXT("飞天位移_近"), *Target));
    Target->SetActorLocation(LevelOrigin + Front * 2100.f);
    TestTrue(TEXT("Long approach jump closes a 21 metre gap"), Monster->CanUseActionAgainst(TEXT("飞天位移"), *Target));
    Target->SetActorLocation(LevelOrigin - Front * 2100.f);
    TestFalse(TEXT("Forward jump cannot close on a target behind"), Monster->CanUseActionAgainst(TEXT("飞天位移"), *Target));

    Monster->MonsterState->SetBladeForm(EArkveldBladeForm::Both);
    for (const FName Bone : { FName(TEXT("L_BladeU5")), FName(TEXT("R_BladeU5")) })
    {
        FAttackHitRequest Request;
        Request.Hit = FHitResult(Monster, Monster->GetMesh(), FVector::ZeroVector, FVector::UpVector);
        Request.Hit.BoneName = Bone;
        Request.IncomingDamage = 250.f;
        const FAttackHitResolution Result = Monster->EvaluateAttackHit(Request);
        TestTrue(TEXT("Real blade bone maps to the correct side"), Monster->MonsterParts->IsChainBlade(Result.HitPartId));
        TestTrue(TEXT("Real part hit commits"), Monster->CommitAttackHit(Request, Result));
        TestTrue(TEXT("Each committed hit closes its own side"), Monster->MonsterState->GetBladeForm()
            == (Bone == TEXT("L_BladeU5") ? EArkveldBladeForm::Right : EArkveldBladeForm::Closed));
    }
    TestTrue(TEXT("The real two-blade break causes a nonlethal topple"), Monster->MonsterState->GetControlType() == EMonsterControlType::Topple);
    Monster->MonsterState->HandleControlFinished(true);
    auto HitPart = [this, Monster](FName Bone, float RawDamage, FName Part, float Angle)
    {
        FAttackHitRequest Hit;
        Hit.Hit = FHitResult(Monster, Monster->GetMesh(), FVector::ZeroVector, FVector::UpVector);
        Hit.Hit.BoneName = Bone;
        Hit.DirectionToHitSource = FRotator(0.f, Monster->GetActorRotation().Yaw + Angle, 0.f).Vector();
        Hit.IncomingDamage = RawDamage;
        const FAttackHitResolution Result = Monster->EvaluateAttackHit(Hit);
        TestEqual(TEXT("Hit maps to the expected configured part"), Result.HitPartId, Part);
        TestTrue(TEXT("Part damage commits through the receiver"), Monster->CommitAttackHit(Hit, Result));
    };
    HitPart(TEXT("Tail0"), 120.f, TEXT("尾部"), 0.f);
    TestTrue(TEXT("Below stagger threshold"), Monster->MonsterState->GetControlType() == EMonsterControlType::None);
    HitPart(TEXT("Tail0"), 100.f, TEXT("尾部"), -45.f);
    TestTrue(TEXT("Unbroken part hits cumulatively stagger"), Monster->MonsterState->GetControlType() == EMonsterControlType::Flinch);
    TestEqual(TEXT("Oblique stagger remembers the hit angle"), Monster->MonsterState->GetControlHitAngle(), -45.f, .01f);
    HitPart(TEXT("L_LegU0"), 1400.f, TEXT("左腿"), 135.f);
    TestTrue(TEXT("A broken leg overrides the ongoing flinch with a topple"), Monster->MonsterState->GetControlType() == EMonsterControlType::Topple);
    TestEqual(TEXT("Topple adopts the breaking hit's angle"), Monster->MonsterState->GetControlHitAngle(), 135.f, .01f);
    HitPart(TEXT("Tail0"), 1.f, TEXT("尾部"), -90.f);
    TestEqual(TEXT("Hits while down do not redirect the recovery"), Monster->MonsterState->GetControlHitAngle(), 135.f, .01f);
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
#endif
