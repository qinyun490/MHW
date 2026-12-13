#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Combat/Animation/ANS_ShieldGuardWindow.h"
#include "Combat/Components/AttackTraceComponent.h"
#include "Combat/HealthAttributeSet.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Hunter/HunterCharacter.h"
#include "Hunter/HunterAnimInstance.h"
#include "Hunter/HunterWeaponDefinition.h"
#include "Hunter/Weapons/BowWeaponComponent.h"
#include "Hunter/Weapons/ChargeBladeWeaponComponent.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHunterGuardContactTest, "MHW.Hunter.GuardContact",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHunterGuardContactTest::RunTest(const FString& Parameters)
{
    USkeletalMesh* Cube = LoadObject<USkeletalMesh>(nullptr, TEXT("/Engine/EngineMeshes/SkeletalCube.SkeletalCube"));
    if (!TestNotNull(TEXT("Engine test skeleton"), Cube)) return false;
    const FName Root = Cube->GetRefSkeleton().GetBoneName(0);
    const auto Init = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    // 与关卡启动一致，让 ASC 在 InitializeComponent 阶段注册角色的属性集。
    World->InitializeActorsForPlay(FURL());
    AHunterCharacter* Hunter = World->SpawnActor<AHunterCharacter>();
    UHunterWeaponDefinition* Weapon = NewObject<UHunterWeaponDefinition>(Hunter);
    Weapon->WeaponLogicClass = UChargeBladeWeaponComponent::StaticClass();
    Weapon->ActionTable = NewObject<UDataTable>(Weapon);
    Weapon->ActionTable->RowStruct = FHunterActionRow::StaticStruct();
    FHunterActionRow Guard;
    Guard.Playback = EHunterActionPlayback::HeldShield;
    UAnimMontage* Montage = NewObject<UAnimMontage>(Weapon);
    Montage->SetSkeleton(Cube->GetSkeleton());
    static_cast<UAnimCompositeBase*>(Montage)->SetCompositeLength(1.f);
    if (Montage->SlotAnimTracks.IsEmpty()) Montage->AddSlot(TEXT("DefaultSlot"));
    FCompositeSection& Section = Montage->CompositeSections.AddDefaulted_GetRef();
    Section.SectionName = TEXT("Default");
    Section.Link(Montage, 0.f);
    Guard.Montage = Montage;
    Weapon->ActionTable->AddRow(TEXT("Guard"), Guard);
    FHunterActionRule& Rule = Weapon->EntryRules.AddDefaulted_GetRef();
    Rule.Input = EHunterCombatInput::WeaponSpecial;
    Rule.ActionName = TEXT("Guard");
    FindFieldChecked<FObjectProperty>(Hunter->GetClass(), TEXT("CurrentWeapon"))
        ->SetObjectPropertyValue_InContainer(Hunter, Weapon);
    Hunter->DispatchBeginPlay();
    TestNotNull(TEXT("GAS registered the target health set"), Hunter->GetAbilitySystemComponent()->GetSet<UHealthAttributeSet>());
    Hunter->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    USkeletalMeshComponent* Shield = CastChecked<USkeletalMeshComponent>(
        FindFieldChecked<FObjectProperty>(Hunter->GetClass(), TEXT("ShieldMesh"))->GetObjectPropertyValue_InContainer(Hunter));
    UPhysicsAsset* Physics = NewObject<UPhysicsAsset>(Hunter);
    USkeletalBodySetup* Body = NewObject<USkeletalBodySetup>(Physics);
    Body->BoneName = Root;
    Body->PhysicsType = PhysType_Kinematic;
    Body->AggGeom.SphereElems.AddDefaulted_GetRef().Radius = 10.f;
    Physics->SkeletalBodySetups.Add(Body);
    Physics->UpdateBodySetupIndexMap();
    Physics->UpdateBoundsBodiesArray();
    for (USkeletalMeshComponent* Mesh : {Hunter->GetMesh(), Shield})
    {
        Mesh->SetSkeletalMeshAsset(Cube);
        Mesh->SetPhysicsAsset(Physics, true);
    }
    Hunter->GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Hunter->GetMesh()->SetAnimInstanceClass(UHunterAnimInstance::StaticClass());
    Hunter->CombatInputPressed(EHunterCombatInput::WeaponSpecial);
    const int32 StartupId = Hunter->GetActionMontageInstanceId();
    UANS_ShieldGuardWindow* Window = NewObject<UANS_ShieldGuardWindow>(Montage);
    Hunter->SetShieldGuardWindow(StartupId, *Window, true);
    TestTrue(TEXT("Guard ready handoff"),Hunter->HandleWeaponActionEvent(TEXT("盾斧.事件.举盾就绪"), StartupId));
    TestTrue(TEXT("RT opens a physical shield"), Hunter->GetWeaponPose() == EHunterWeaponPose::Guarding &&
        Shield->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
    TestNotNull(TEXT("Hunter body exists"), Hunter->GetMesh()->GetBodyInstance(Root));
    TestNotNull(TEXT("Shield body exists"), Shield->GetBodyInstance(Root));

    AActor* Attacker = World->SpawnActor<AActor>();
    USkeletalMeshComponent* Blade = NewObject<USkeletalMeshComponent>(Attacker);
    Attacker->SetRootComponent(Blade);
    Attacker->AddInstanceComponent(Blade);
    Blade->SetSkeletalMeshAsset(Cube);
    Blade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Blade->RegisterComponent();
    UAttackTraceComponent* Trace = NewObject<UAttackTraceComponent>(Attacker);
    Attacker->AddInstanceComponent(Trace);
    Trace->RegisterComponent();
    auto* Parts = FindFieldChecked<FArrayProperty>(Trace->GetClass(), TEXT("AttackParts"))
        ->ContainerPtrToValuePtr<TArray<FAttackTracePart>>(Trace);
    FAttackTracePart& Part = Parts->AddDefaulted_GetRef();
    Part.PartName = TEXT("Blade");
    Part.BonesOrSockets.Add(Root);
    Part.Radius = 30.f;
    bool bBlockable = true;
    float Fraction = 0.2f;
    int32 DamageEvents = 0;
    int32 GuardEvents = 0;
    Hunter->OnDamageSegmentCommitted.AddLambda([&](const FAttackHitRequest&, const FAttackDamageResult&) { ++DamageEvents; });
    Hunter->OnGuardCommitted.AddLambda([&](const FAttackHitRequest&, const FAttackHitResolution&) { ++GuardEvents; });
    Trace->AttackBodyHitHandler.BindLambda([&](const FHitResult& Hit)
    {
        FAttackHitRequest Request;
        Request.Hit = Hit;
        Request.Attacker = Attacker;
        Request.EffectCauser = Attacker;
        Request.IncomingDamage = 20.f;
        // 这里只比较接触顺序，躯干命中后不启动位移，以便重复使用同一组采样点。
        Request.BodyHitReaction = EBodyHitReaction::None;
        Request.bCanBeGuarded = bBlockable;
        Request.GuardDamageFraction = Fraction;
        FAttackHitResolution Resolution;
        Trace->SubmitAttackHit(Request, Resolution);
    });
    auto MoveRoot = [&](USkeletalMeshComponent* Mesh, FVector To)
    {
        Mesh->SetWorldLocation(Mesh->GetComponentLocation() + To - Mesh->GetSocketLocation(Root),
            false, nullptr, ETeleportType::TeleportPhysics);
    };
    auto Swing = [&](float ShieldX)
    {
        DamageEvents = GuardEvents = 0;
        MoveRoot(Hunter->GetMesh(), FVector(0, 0, 250));
        MoveRoot(Shield, FVector(ShieldX, 0, 250));
        // 和游戏帧一样，先让物理场景同步目标姿势，再采样攻击。
        World->Tick(LEVELTICK_All, 1.f / 60.f);
        if (FBodyInstance* Instance = Hunter->GetMesh()->GetBodyInstance(Root))
        {
            TestTrue(TEXT("Body collider at the sampling height"),
                Instance->GetUnrealWorldTransform().GetLocation().Equals(FVector(0, 0, 250), 0.1));
        }
        MoveRoot(Blade, FVector(-100, 0, 250));
        Trace->PrepareAttack(FAttackHitSettings{});
        Trace->BeginWindow(Blade, {Part.PartName});
        MoveRoot(Blade, FVector(100, 0, 250));
        const float Before = Hunter->GetHealth();
        Trace->SampleAttack();
        Trace->SampleAttack();
        Trace->EndWindow();
        return Before - Hunter->GetHealth();
    };
    TestNearlyEqual(TEXT("Shield first: chip once"), Swing(-40.f), 4.f);
    TestTrue(TEXT("Chip and guard have separate events"), GuardEvents == 1 && DamageEvents == 1);
    TestNearlyEqual(TEXT("Body first: full damage even with shield held"), Swing(40.f), 20.f);
    TestTrue(TEXT("Only body feedback"), GuardEvents == 0 && DamageEvents == 1);
    Fraction = 0.f;
    TestNearlyEqual(TEXT("Equal contact: shield wins even with zero chip"), Swing(0.f), 0.f);
    TestTrue(TEXT("Zero chip still accepts the guard"), GuardEvents == 1 && DamageEvents == 0);
    bBlockable = false;
    TestNearlyEqual(TEXT("Unblockable: pass through shield to body"), Swing(-40.f), 20.f);
    TestTrue(TEXT("No guard on unblockable attack"), GuardEvents == 0 && DamageEvents == 1);
    Hunter->CombatInputReleased(EHunterCombatInput::WeaponSpecial);
    bBlockable = true;
    TestNearlyEqual(TEXT("Released shield: body hit"), Swing(-40.f), 20.f);
    TestTrue(TEXT("No guard after release"), GuardEvents == 0 && DamageEvents == 1);

    // 用真实招式实例驱动通知入口，验证变形斩的窗口与 RT 独立。
    Hunter->GetMesh()->SetAnimInstanceClass(UHunterAnimInstance::StaticClass());
    FHunterActionRow Morph;
    Morph.Montage = Montage;
    Weapon->ActionTable->AddRow(TEXT("Morph"), Morph);
    FHunterActionRule& MorphRule = Weapon->EntryRules.AddDefaulted_GetRef();
    MorphRule.Input = EHunterCombatInput::Primary;
    MorphRule.ActionName = TEXT("Morph");
    Hunter->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    FHunterInputRequest Primary;
    Primary.EventTime = World->GetTimeSeconds();
    TestTrue(TEXT("Start morph through its action rule"), Hunter->TryAttack(Primary));
    UAnimInstance* Anim = Hunter->GetMesh()->GetAnimInstance();
    FAnimMontageInstance* Instance = Anim ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
    if (TestNotNull(TEXT("Current morph montage instance"), Instance))
    {
        const int32 Id = Instance->GetInstanceID();
        UANS_ShieldGuardWindow* Notify = NewObject<UANS_ShieldGuardWindow>(Montage);
        FBranchingPointNotifyPayload Payload(Hunter->GetMesh(), Montage, nullptr, Id);
        FBranchingPointNotifyPayload OtherInstance(Hunter->GetMesh(), Montage, nullptr, Id + 1);
        UChargeBladeWeaponComponent* Logic = Hunter->FindComponentByClass<UChargeBladeWeaponComponent>();
        Logic->HandleActionEvent(TEXT("盾斧.事件.切换斧"));
        TestFalse(TEXT("Axe form cannot raise the shield normally"), Logic->CanUseNormalGuard());
        TestTrue(TEXT("Before the window the shield is closed"), Shield->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
        Notify->BranchingPointNotifyBegin(Payload);
        Notify->BranchingPointNotifyEnd(OtherInstance);
        TestTrue(TEXT("The active window opens without RT and ignores other instances"), Shield->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
        TestNearlyEqual(TEXT("The axe-form guard point actually catches the swing"), Swing(-40.f), 0.f);
        TestTrue(TEXT("Exactly one guard, no body damage"), GuardEvents == 1 && DamageEvents == 0);
        Hunter->CombatInputPressed(EHunterCombatInput::WeaponSpecial);
        Hunter->CombatInputReleased(EHunterCombatInput::WeaponSpecial);
        TestTrue(TEXT("Releasing RT during morph preserves its window"), Shield->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
        Notify->BranchingPointNotifyEnd(Payload);
        TestTrue(TEXT("Window end closes the shield"), Shield->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
        Notify->BranchingPointNotifyBegin(Payload);
        Hunter->SetActionBlocked(true);
        Notify->BranchingPointNotifyBegin(Payload);
        TestTrue(TEXT("Interrupt closes the window and rejects a late begin"), Shield->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
    }
    TestFalse(TEXT("Bow has no shield guard points"), GetDefault<UBowWeaponComponent>()->SupportsGuardPoint());
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
#endif
