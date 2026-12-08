#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Animation/AnimSequence.h"
#include "Combat/Components/AttackTraceComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Hunter/HunterCharacter.h"
#include "Hunter/HunterWeaponDefinition.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChargeBladeAxeTraceTest, "MHW.Hunter.ChargeBlade.AxeHeadTrace",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FChargeBladeAxeTraceTest::RunTest(const FString& Parameters)
{
    auto* Weapon = LoadObject<UHunterWeaponDefinition>(nullptr, TEXT("/Game/BP/Hunter/DA_盾斧.DA_盾斧"));
    auto* Blueprint = LoadClass<AHunterCharacter>(nullptr, TEXT("/Game/BP/Hunter/BP_Hunter.BP_Hunter_C"));
    if (!TestNotNull(TEXT("Production weapon definition"), Weapon) ||
        !TestNotNull(TEXT("Production hunter class"), Blueprint)) return false;
    const auto* Form = Weapon->ChargeBladeFormVisuals.Find(EChargeBladeForm::Axe);
    auto* Template = Blueprint->GetDefaultObject<AHunterCharacter>()->FindComponentByClass<UAttackTraceComponent>();
    if (!TestNotNull(TEXT("Saved hunter attack profiles"), Template) || !Form ||
        !TestNotNull(TEXT("Actual axe holding pose"), Form->Shield.Get())) return false;

    const auto Init = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
    World->InitializeActorsForPlay(FURL());
    AActor* Hunter = World->SpawnActor<AActor>();
    auto* Shield = NewObject<USkeletalMeshComponent>(Hunter);
    Hunter->SetRootComponent(Shield);
    Hunter->AddInstanceComponent(Shield);
    Shield->SetSkeletalMeshAsset(Weapon->SecondaryModel);
    Shield->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shield->RegisterComponent();
    Shield->PlayAnimation(Form->Shield, false);
    Shield->TickAnimation(0.f, false);
    Shield->RefreshBoneTransforms();

    auto* Trace = NewObject<UAttackTraceComponent>(Hunter, UAttackTraceComponent::StaticClass(), NAME_None, RF_Transient, Template);
    Hunter->AddInstanceComponent(Trace);
    Trace->RegisterComponent();
    TSet<AActor*> Hits;
    Trace->AttackBodyHitHandler.BindLambda([&](const FHitResult& Hit) { Hits.Add(Hit.GetActor()); });
    auto Probe = [World](FVector Point)
    {
        AActor* Actor = World->SpawnActor<AActor>();
        auto* Box = NewObject<UBoxComponent>(Actor);
        Actor->SetRootComponent(Box);
        Actor->AddInstanceComponent(Box);
        Box->InitBoxExtent(FVector(2.f));
        Box->SetWorldLocation(Point);
        Box->SetCollisionObjectType(ECC_WorldDynamic);
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Block);
        Box->RegisterComponent();
        return Actor;
    };
    const FVector Base = Shield->GetSocketLocation(TEXT("Base"));
    const FVector Hub = Shield->GetSocketLocation(TEXT("Emblem"));
    if (!TestTrue(TEXT("Shield is extended away from grip"), FVector::Distance(Base, Hub) > 145.f)) return false;
    AActor* Grip = Probe(Base);
    AActor* Shaft = Probe(FMath::Lerp(Base, Hub, .45));
    AActor* Left = Probe(Shield->GetSocketLocation(TEXT("CB_AxeWing_L")));
    AActor* Right = Probe(Shield->GetSocketLocation(TEXT("CB_AxeWing_R")));
    AActor* Crest = Probe(Shield->GetSocketLocation(TEXT("CB_AxeCrest")));
    World->Tick(LEVELTICK_All, 1.f / 60.f);
    Trace->PrepareAttack(FAttackHitSettings{});
    Trace->SetDeferredSampling(false);
    Trace->SetTraceSourceMesh(Shield);
    Trace->BeginWindow(Shield, { TEXT("盾斧斧刃") });
    TestFalse(TEXT("Hand grip cannot hit"), Hits.Contains(Grip));
    TestFalse(TEXT("Middle of the shaft cannot hit"), Hits.Contains(Shaft));
    TestTrue(TEXT("Left cutting wing hits"), Hits.Contains(Left));
    TestTrue(TEXT("Right cutting wing hits"), Hits.Contains(Right));
    TestTrue(TEXT("Crest hits"), Hits.Contains(Crest));
    return true;
}
#endif
