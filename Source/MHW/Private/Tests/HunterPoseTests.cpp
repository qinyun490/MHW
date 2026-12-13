#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "Engine/SkeletalMesh.h"
#include "Combat/Animation/ANS_ShieldGuardWindow.h"
#include "Animation/BlendSpace.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Hunter/HunterCharacter.h"
#include "Hunter/HunterAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Hunter/HunterWeaponDefinition.h"
#include "Hunter/Weapons/BowWeaponComponent.h"
#include "Hunter/Weapons/ChargeBladeWeaponComponent.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHunterHeldPoseTest, "MHW.Hunter.HeldPose",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHunterHeldPoseTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    const FName Hold(TEXT("Hold"));
    const EHunterCombatInput RT = EHunterCombatInput::WeaponSpecial;

    // 和角色蓝图设置同一个默认武器属性，再通过正常输入、数据表及 BeginPlay 驱动角色。
    auto SpawnHunter = [&](UHunterWeaponDefinition* Weapon, const FHunterActionRow& Row)
    {
        Weapon->ActionTable = NewObject<UDataTable>(Weapon);
        Weapon->ActionTable->RowStruct = FHunterActionRow::StaticStruct();
        Weapon->ActionTable->AddRow(Hold, Row);
        FHunterActionRule& Entry = Weapon->EntryRules.AddDefaulted_GetRef();
        Entry.Input = RT;
        Entry.ActionName = Hold;
        FActorSpawnParameters SpawnParams;
        SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AHunterCharacter* Hunter = World->SpawnActor<AHunterCharacter>(
            AHunterCharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
        FObjectProperty* Property = FindFieldChecked<FObjectProperty>(
            AHunterCharacter::StaticClass(), TEXT("CurrentWeapon"));
        Property->SetObjectPropertyValue_InContainer(Hunter, Weapon);
        Hunter->DispatchBeginPlay();
        Hunter->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        return Hunter;
    };

    UHunterWeaponDefinition* Shield = NewObject<UHunterWeaponDefinition>();
    Shield->WeaponLogicClass = UChargeBladeWeaponComponent::StaticClass();
    FHunterActionRow Guard;
    Guard.Playback = EHunterActionPlayback::HeldShield;
    USkeletalMesh* Cube = LoadObject<USkeletalMesh>(nullptr, TEXT("/Engine/EngineMeshes/SkeletalCube.SkeletalCube"));
    if (!TestNotNull(TEXT("Test skeleton"), Cube)) return false;
    UAnimMontage* Montage = NewObject<UAnimMontage>(Shield);
    Montage->SetSkeleton(Cube->GetSkeleton());
    static_cast<UAnimCompositeBase*>(Montage)->SetCompositeLength(1.f);
    if (Montage->SlotAnimTracks.IsEmpty()) Montage->AddSlot(TEXT("DefaultSlot"));
    FCompositeSection& Section = Montage->CompositeSections.AddDefaulted_GetRef();
    Section.SectionName = TEXT("Default");
    Section.Link(Montage, 0.f);
    Guard.Montage = Montage;
    Guard.bAllowMovementInput = true;
    AHunterCharacter* GuardHunter = SpawnHunter(Shield, Guard);
    GuardHunter->GetMesh()->SetSkeletalMeshAsset(Cube);
    GuardHunter->GetMesh()->SetAnimInstanceClass(UHunterAnimInstance::StaticClass());
    GuardHunter->CombatInputPressed(RT);
    TestTrue(TEXT("RT starts the shield montage"), GuardHunter->GetWeaponPose() == EHunterWeaponPose::RaisingShield);
    FHunterActionRow Counter;
    Counter.AllowedStartPoses.Add(EHunterWeaponPose::Guarding);
    UChargeBladeWeaponComponent* GuardLogic = GuardHunter->FindComponentByClass<UChargeBladeWeaponComponent>();
    TestTrue(TEXT("Raising cannot start a guard-only follow-up"), GuardLogic && !GuardLogic->CanExecuteAction(Counter));
    GuardHunter->CombatInputReleased(RT);
    TestTrue(TEXT("Release immediately exits the guard pose"), GuardHunter->GetWeaponPose() == EHunterWeaponPose::Normal);
    // 测试世界没有正常渲染帧。推进 0.1 秒混出并派发结束委托后，再验证下一次按下。
    GuardHunter->GetMesh()->TickAnimation(0.12f, false);
    GuardHunter->GetMesh()->ConditionallyDispatchQueuedAnimEvents();
    TestTrue(TEXT("Early release cancels raising"), !GuardHunter->IsActionPlaying() && GuardHunter->GetWeaponPose() == EHunterWeaponPose::Normal);
    GuardHunter->CombatInputPressed(RT);
    const int32 Id = GuardHunter->GetActionMontageInstanceId();
    const FName Ready(TEXT("盾斧.事件.举盾就绪"));
    TestFalse(TEXT("No handoff before the guard window"), GuardHunter->HandleWeaponActionEvent(Ready, Id));
    auto* Normal = NewObject<UANS_ShieldGuardWindow>(Montage);
    auto* Perfect = NewObject<UANS_ShieldGuardWindow>(Montage);
    Perfect->bAllowsPerfectGuard = true;
    GuardHunter->SetShieldGuardWindow(Id, *Normal, true);
    GuardHunter->SetShieldGuardWindow(Id, *Perfect, true);
    TestFalse(TEXT("Do not drop an active perfect window"), GuardHunter->HandleWeaponActionEvent(Ready, Id));
    GuardHunter->SetShieldGuardWindow(Id, *Perfect, false);
    TestTrue(TEXT("Ready event transfers to held guard"), GuardHunter->HandleWeaponActionEvent(Ready, Id));
    TestTrue(TEXT("Held guard can move"), GuardHunter->CanUseMovementInput());
    TestTrue(TEXT("Guard matures while held"), GuardHunter->GetWeaponPose() == EHunterWeaponPose::Guarding);
    TestTrue(TEXT("Guard-only follow-up is allowed when ready"), GuardLogic && GuardLogic->CanExecuteAction(Counter));
    GuardHunter->CombatInputPressed(EHunterCombatInput::Aim);
    TestTrue(TEXT("Focus coexists with guard"), GuardHunter->IsAimRequested() && GuardHunter->GetWeaponPose() == EHunterWeaponPose::Guarding);
    GuardHunter->SetActionBlocked(true);
    TestTrue(TEXT("Control cancels guard"), GuardHunter->GetWeaponPose() == EHunterWeaponPose::Normal && !GuardHunter->IsActionPlaying());

    UHunterWeaponDefinition* Bow = NewObject<UHunterWeaponDefinition>();
    Bow->WeaponType = EHunterWeaponType::Ranged;
    Bow->WeaponLogicClass = UBowWeaponComponent::StaticClass();
    FHunterActionRow Draw;
    Draw.Playback = EHunterActionPlayback::HeldBowCharge;
    Draw.bAllowMovementInput = true;
    Draw.ChargeSettings.bEnabled = true;
    Draw.ChargeSettings.HoldInput = RT;
    Draw.BowShot.ChargeLevelTimes.Add(0.2f);
    AHunterCharacter* Archer = SpawnHunter(Bow, Draw);
    Archer->CombatInputPressed(RT);
    TestTrue(TEXT("Bow gets its own RT posture"), Archer->GetWeaponPose() == EHunterWeaponPose::BowCharge && Archer->CanUseMovementInput());
    Archer->Move(FVector2D(1.f, 0.f));
    Archer->CombatInputPressed(EHunterCombatInput::Aim);
    World->Tick(LEVELTICK_All, 0.3f);
    Archer->Tick(0.f);
    UBowWeaponComponent* Logic = Archer->FindComponentByClass<UBowWeaponComponent>();
    TestTrue(TEXT("Focus/movement preserve elapsed charge"), Logic && Logic->IsChargeActive() && Logic->GetChargeLevel() >= 2);

    FHunterLocomotionSet& Free = Bow->LocomotionByPose.Add(EHunterWeaponPose::BowCharge);
    Free.Idle = NewObject<UAnimSequence>(Bow);
    Free.Movement = NewObject<UBlendSpace>(Bow);
    FHunterLocomotionSet& Focus = Bow->FocusLocomotionByPose.Add(EHunterWeaponPose::BowCharge);
    Focus.Movement = NewObject<UBlendSpace>(Bow);
    const FHunterLocomotionSet Selected = Archer->GetLocomotionSet(EHunterWeaponPose::BowCharge, true);
    TestTrue(TEXT("Focus overrides movement but keeps bow idle"), Selected.Idle == Free.Idle && Selected.Movement == Focus.Movement);

    // 读取真正暴露给 AnimGraph 的变量，验证停步/侧移切换不会重新进入蓄力。
    UHunterAnimInstance* Anim = NewObject<UHunterAnimInstance>(Archer->GetMesh());
    FBoolProperty* Moving = FindFieldChecked<FBoolProperty>(Anim->GetClass(), TEXT("bMoving"));
    FStructProperty* Assets = FindFieldChecked<FStructProperty>(Anim->GetClass(), TEXT("LocomotionAnimations"));
    Archer->GetCharacterMovement()->Velocity = FVector::ZeroVector;
    Anim->NativeUpdateAnimation(0.f);
    const FHunterLocomotionSet* View = Assets->ContainerPtrToValuePtr<FHunterLocomotionSet>(Anim);
    TestTrue(TEXT("Stationary charge selects idle"), !Moving->GetPropertyValue_InContainer(Anim) && View->Idle == Free.Idle);
    Archer->GetCharacterMovement()->Velocity = FVector(0.f, 180.f, 0.f);
    Anim->NativeUpdateAnimation(0.f);
    TestTrue(TEXT("Sideways velocity selects focused movement"), Moving->GetPropertyValue_InContainer(Anim) && View->Movement == Focus.Movement);
    Archer->GetCharacterMovement()->Velocity = FVector::ZeroVector;
    Anim->NativeUpdateAnimation(0.f);
    TestTrue(TEXT("Stopping returns to idle without losing charge"), !Moving->GetPropertyValue_InContainer(Anim) && Logic && Logic->GetChargeLevel() >= 2);

    Archer->CombatInputCanceled(RT);
    TestTrue(TEXT("Canceled charge returns to ordinary pose"), !Archer->IsActionPlaying() && Archer->GetWeaponPose() == EHunterWeaponPose::Normal);
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
#endif
