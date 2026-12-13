#include "Hunter/HunterCharacter.h"
#include "Combat/RoarStunEffect.h"
#include "Hunter/Weapons/BowWeaponComponent.h"
#include "Hunter/HunterBodyMesh.h"
#include "Combat/TrainingDummy.h"
#include "Hunter/HunterMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Math/RotationMatrix.h"
#include "Hunter/HunterActionRow.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/Skeleton.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Hunter/Weapons/ChargeBladeWeaponComponent.h"
#include "Hunter/Weapons/ChargeBladeShieldMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Combat/Components/AttackTraceComponent.h"
#include "Combat/Components/MonsterPartComponent.h"
#include "Combat/Animation/ANS_AttackWindow.h"
#include "Em160.h"
#include "EngineUtils.h"
#include "Combat/AttackHitReceiver.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "Hunter/HunterWeaponDefinition.h"
#include "Engine/DataTable.h"
#include "Hunter/Weapons/HunterWeaponComponent.h"
#include "MotionWarpingComponent.h"
#include "MotionWarpingAdapter.h"
#include "AbilitySystemComponent.h"
#include "Combat/HealthAttributeSet.h"
#include "Combat/HealthDamageEffect.h"
#include "GameplayEffectTypes.h"
#include "Combat/Animation/ANS_ShieldGuardWindow.h"
#include "Combat/Animation/ANS_HunterEvadeWindow.h"
#include "Hunter/HunterAttributeSet.h"
#include "Hunter/HunterGuardCostEffect.h"

namespace
{
    bool UsesButton(EHunterCombatInput Trigger, EHunterCombatInput Button)
    {
        return Trigger == Button || (Trigger == EHunterCombatInput::PrimarySecondary &&
            (Button == EHunterCombatInput::Primary || Button == EHunterCombatInput::Secondary));
    }
}

AHunterCharacter::AHunterCharacter(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer.SetDefaultSubobjectClass<UHunterMovementComponent>(ACharacter::CharacterMovementComponentName)
        .SetDefaultSubobjectClass<UHunterBodyMesh>(ACharacter::MeshComponentName))
{
    PrimaryActorTick.bCanEverTick = true;
    
    ASC = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("ASC"));
    AttributeSet = CreateDefaultSubobject<UHunterAttributeSet>(TEXT("AttributeSet"));

    // 身体不直接跟随控制器的视角旋转。
    bUseControllerRotationPitch = false;
    bUseControllerRotationYaw = false;
    bUseControllerRotationRoll = false;

    UCharacterMovementComponent* Movement = GetCharacterMovement();

    // 自由移动阶段：身体朝移动输入产生的加速度方向转动。
    Movement->bOrientRotationToMovement = true;
    Movement->bUseControllerDesiredRotation = false;
    Movement->RotationRate = FRotator(0.f, 540.f, 0.f);
    Movement->MaxWalkSpeed = NormalMoveSpeed;

    CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
    CameraBoom->SetupAttachment(GetRootComponent());
    CameraBoom->TargetArmLength = 350.f;
    CameraBoom->TargetOffset = FVector(0.f, 0.f, 60.f);
    CameraBoom->bUsePawnControlRotation = true;
    CameraBoom->bDoCollisionTest = true;
    CameraBoom->ProbeChannel = ECC_Camera;
    CameraBoom->ProbeSize = 12.f;

    FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
    FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
    FollowCamera->bUsePawnControlRotation = false;
    
    AttackTrace = CreateDefaultSubobject<UAttackTraceComponent>(TEXT("AttackTrace"));
    
    WeaponMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WeaponMesh"));
    WeaponMesh->SetupAttachment(GetMesh());
    WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ShieldMesh = CreateDefaultSubobject<UChargeBladeShieldMesh>(TEXT("ShieldMesh"));
    ShieldMesh->SetupAttachment(GetMesh());
    ShieldMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ShieldMesh->SetCollisionObjectType(ECC_WorldDynamic);
    ShieldMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
    ShieldMesh->SetGenerateOverlapEvents(false);
    BowMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BowMesh"));
    BowMesh->SetupAttachment(GetMesh());
    BowMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    QuiverMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("QuiverMesh"));
    QuiverMesh->SetupAttachment(GetMesh());
    QuiverMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    // 跟随者在人物之后更新。挂接暂用共同原点，Socket 留待素材配置。
    for (USkeletalMeshComponent* Part : {WeaponMesh.Get(), ShieldMesh.Get(), BowMesh.Get()})
    {
        Part->AddTickPrerequisiteComponent(GetMesh());
        Part->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    }
    MotionWarping = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("MotionWarping"));
}

void AHunterCharacter::Move(const FVector2D& Input)
{
    const bool bHadMoveInput = !MoveInput.IsNearlyZero();
    MoveInput = Input.GetClampedToMaxSize(1.f);
    // 保持派生的方向条件也会随移动输入改变。
    UpdateComboInput();
    if (!Controller || !CanUseMovementInput())
    {
        return;
    }
    const FVector Direction = GetDesiredMoveDirection();
    float InputStrength = MoveInput.Size();
    const bool bHasMoveInput = !MoveInput.IsNearlyZero();
    if (bHasMoveInput && !bRunPivotActive)
    {
        TryBeginRunPivot(Direction);
    }
    if (bRunPivotActive)
    {
        // 仍然记录松键；刹步阶段让移动组件自然制动，蹬地后才沿新方向施加输入。
        if (bHasMoveInput && GetMesh()->GetAnimInstance())
        {
            const float Drive = GetMesh()->GetAnimInstance()->GetCurveValue(TEXT("PivotDrive"));
            AddMovementInput(PivotDirection, InputStrength * FMath::Clamp(Drive, 0.f, 1.f));
        }
        return;
    }
    const bool bCanRecordStart = !bHadMoveInput && bHasMoveInput && GetCharacterMovement()->IsMovingOnGround() && GetVelocity().Size2D() <= StartMoveSpeedThreshold;
    if (bCanRecordStart)
    {
        const FRotator FacingRotation(0.f, GetActorRotation().Yaw, 0.f);
        const FVector LocalDirection = FacingRotation.UnrotateVector(Direction);
        StartMoveAngle = FMath::RadiansToDegrees(FMath::Atan2(LocalDirection.Y, LocalDirection.X));
    }
    if (bHasMoveInput && !bActionPlaying && GetWeaponCarryState() == EHunterWeaponCarryState::Sheathed
        && GetCharacterMovement()->IsMovingOnGround())
    {
        if (const UAnimInstance* Anim = GetMesh()->GetAnimInstance())
        {
            // 起步动画用曲线描述步幅；混入跑步循环时，限速也随动画权重一起退出。
            static const FName StartSpeedReduction(TEXT("StartSpeedReduction"));
            const float Reduction = FMath::Clamp(Anim->GetCurveValue(StartSpeedReduction), 0.f, 1.f);
            const float MaxSpeed = GetCharacterMovement()->MaxWalkSpeed;
            if (Reduction > 0.f && MaxSpeed > UE_SMALL_NUMBER)
            {
                const float StartSpeed = NormalMoveSpeed * (1.f - Reduction);
                InputStrength = FMath::Min(InputStrength, StartSpeed / MaxSpeed);
            }
        }
    }
    AddMovementInput(Direction, InputStrength);
}

void AHunterCharacter::TryBeginRunPivot(const FVector& Direction)
{
    const FVector Velocity = GetVelocity();
    if (bActionPlaying || GetWeaponCarryState() != EHunterWeaponCarryState::Sheathed
        || !GetCharacterMovement()->IsMovingOnGround() || Velocity.SizeSquared2D() < FMath::Square(MinRunPivotSpeed)
        || FVector::DotProduct(Velocity.GetSafeNormal2D(), Direction) > FMath::Cos(FMath::DegreesToRadians(MinRunPivotAngle)))
    {
        return;
    }
    UAnimInstance* Anim = GetMesh()->GetAnimInstance();
    static const FName GroundMachine(TEXT("地面移动"));
    static const FName Running(TEXT("移动循环"));
    const int32 Machine = Anim ? Anim->GetStateMachineIndex(GroundMachine) : INDEX_NONE;
    if (Machine == INDEX_NONE || Anim->GetCurrentStateName(Machine) != Running)
    {
        return;
    }
    PivotStartYaw = GetActorRotation().Yaw;
    PivotDirection = Direction;
    PivotYawDelta = FMath::FindDeltaAngleDegrees(PivotStartYaw, Direction.Rotation().Yaw);
    // 022 原片沿负 Yaw 转身；正后方及其两侧均沿同一只支撑脚转到目标。
    if (PivotYawDelta > 0.f) PivotYawDelta -= 360.f;
    bRunPivotActive = true;
    RefreshFacingMode();
}

void AHunterCharacter::UpdateRunPivot()
{
    if (!bRunPivotActive) return;
    UAnimInstance* Anim = GetMesh()->GetAnimInstance();
    if (!Controller || !Anim || bActionPlaying || !CanUseMovementInput()
        || GetWeaponCarryState() != EHunterWeaponCarryState::Sheathed || !GetCharacterMovement()->IsMovingOnGround())
    {
        bRunPivotActive = false;
        return;
    }
    const float Turn = FMath::Clamp(Anim->GetCurveValue(TEXT("PivotYaw")), 0.f, 1.f);
    FRotator Rotation = GetActorRotation();
    Rotation.Yaw = PivotStartYaw + Turn * PivotYawDelta;
    SetActorRotation(Rotation);
    if (Turn >= 0.99f && Anim->GetCurveValue(TEXT("StartToRun")) >= 0.5f)
    {
        bRunPivotActive = false;
    }
}

void AHunterCharacter::Look(const FVector2D& Input)
{
    if (bUsePowerClashCamera && !PowerClashPhase.IsNone()) return;
    constexpr float LookSensitivity = 1.35f;
    AddControllerYawInput(Input.X * LookSensitivity);
    AddControllerPitchInput(Input.Y * LookSensitivity);
    // 招式中的身体转向由蒙太奇的 HunterAttackFacing 窗口驱动。
}

void AHunterCharacter::BeginPlay()
{
    Super::BeginPlay();
    ASC->RegisterGameplayTagEvent(TAG_RoarStun, EGameplayTagEventType::NewOrRemoved)
        .AddUObject(this, &AHunterCharacter::OnRoarTagChanged);
    ASC->InitAbilityActorInfo(this, this);
    ASC->GetGameplayAttributeValueChangeDelegate(UHealthAttributeSet::GetHealthAttribute())
        .AddUObject(this, &AHunterCharacter::HandleHealthAttributeChanged);
    DefaultCameraArmLength = CameraBoom->TargetArmLength;
    DefaultCameraFieldOfView = FollowCamera->FieldOfView;
    DefaultCameraSocketOffset = CameraBoom->SocketOffset;
    CameraBoom->bDoCollisionTest = true;
    CameraBoom->ProbeChannel = ECC_Camera;
    CameraBoom->AddTickPrerequisiteActor(this);
    GetMesh()->AddTickPrerequisiteActor(this);
    // 人物通知先执行，实际查询等待所有独立武器网格完成骨骼更新。
    AttackTrace->SetDeferredSampling(true);
    AttackTrace->AddTickPrerequisiteComponent(GetMesh());
    AttackTrace->AddTickPrerequisiteComponent(WeaponMesh.Get());
    AttackTrace->AddTickPrerequisiteComponent(ShieldMesh.Get());
    AttackTrace->AddTickPrerequisiteComponent(BowMesh.Get());
    AttackTrace->SetTraceSourceMesh(WeaponMesh.Get());
    AttackTrace->AttackBodyHitHandler.BindUObject(this, &AHunterCharacter::HandleAttackBodyHit);
    AttackTrace->OnAttackBodyContact.AddUObject(this, &AHunterCharacter::HandleAttackBodyContact);
    MotionWarping->OnPreUpdate.AddDynamic(this, &AHunterCharacter::HandleMotionWarpingPreUpdate);
    InitializeWeaponLogic();
    RefreshFacingMode();
    RefreshMovementSpeed();
    RefreshWeaponVisuals();
    RefreshStateFromHealth();
    OnGuardCommitted.AddUObject(this, &AHunterCharacter::HandleGuardCommitted);
    HunterClashMontage = HunterClashAnimation.LoadSynchronous();
    ArkveldClashMontage = ArkveldClashAnimation.LoadSynchronous();
}

void AHunterCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bEndingPlay = true;
    CancelPowerClash();
    ClearDefenseWindows();
    ASC->GetGameplayAttributeValueChangeDelegate(UHealthAttributeSet::GetHealthAttribute())
        .RemoveAll(this);
    ApplyCameraFade(0.f);
    ClearAttackHitSlow();
    StopPartMontages(0.1f);
    ClearCharge();
    ClearComboInput();
    AttackTrace->AttackBodyHitHandler.Unbind();
    AttackTrace->OnAttackBodyContact.RemoveAll(this);
    AttackTrace->ClearAttack();
    CancelPendingCombatPress();
    ChordConsumedInputs.Reset();
    CombatInputStates.Reset();
    bHasAimTarget = false;
    MotionWarping->OnPreUpdate.RemoveDynamic(this, &AHunterCharacter::HandleMotionWarpingPreUpdate);
    MotionWarping->RemoveWarpTarget(TEXT("HunterAttackFacing"));
    OnGuardCommitted.RemoveAll(this);
    Super::EndPlay(EndPlayReason);
}

void AHunterCharacter::SetSprintRequested(bool bRequested)
{
    bSprintRequested = bRequested
        && WeaponCarryState == EHunterWeaponCarryState::Sheathed
        && !bActionBlocked
        && AttributeSet->GetStamina() > 0.f;
    RefreshMovementSpeed();
}

void AHunterCharacter::RefreshMovementSpeed()
{
    const bool bDrawn = GetWeaponCarryState() == EHunterWeaponCarryState::Drawn;
    float MoveSpeed = bDrawn ? DrawnMoveSpeed : NormalMoveSpeed;
    if (bDrawn)
    {
        const auto* Form = GetChargeBladeFormVisuals();
        if (Form && Form->MoveSpeed > 0.f) MoveSpeed = Form->MoveSpeed;
        const EHunterWeaponPose Pose = GetWeaponPose();
        if ((Pose == EHunterWeaponPose::RaisingShield || Pose == EHunterWeaponPose::Guarding) && CurrentWeapon->GuardMoveSpeed > 0.f)
        {
            MoveSpeed = CurrentWeapon->GuardMoveSpeed;
        }
    }
    if (bActionPlaying && ActiveAction.bAllowMovementInput)
    {
        MoveSpeed *= FMath::Clamp(ActiveAction.MovementSpeedScale, 0.f, 1.f);
    }
    else if (!bDrawn && !bActionPlaying && bSprintRequested && !bActionBlocked)
    {
        MoveSpeed = SprintMoveSpeed;
    }
    GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
}

void AHunterCharacter::UnPossessed()
{
    CancelPowerClash();
    CameraBoom->TargetArmLength = DefaultCameraArmLength;
    CameraBoom->SocketOffset = DefaultCameraSocketOffset;
    FollowCamera->SetFieldOfView(DefaultCameraFieldOfView);
    ApplyCameraFade(0.f);
    MoveInput = FVector2D::ZeroVector;
    bRunPivotActive = false;
    SetSprintRequested(false);
    StartMoveAngle = 0.f;
    StopAction();
    CombatInputStates.Reset();
    bHasAimTarget = false;
    RefreshMovementSpeed();
    RefreshFacingMode();
    ChordConsumedInputs.Reset();
    Super::UnPossessed();
}
FVector AHunterCharacter::GetDesiredMoveDirection() const
{
    if (!Controller || MoveInput.IsNearlyZero())
    {
        return FVector::ZeroVector;
    }
    const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
    const FRotationMatrix DirectionMatrix(YawRotation);
    const FVector Forward = DirectionMatrix.GetUnitAxis(EAxis::X);
    const FVector Right = DirectionMatrix.GetUnitAxis(EAxis::Y);
    return (Forward * MoveInput.Y + Right * MoveInput.X).GetSafeNormal();
}

bool AHunterCharacter::TryAttack(const FHunterInputRequest& Request)
{
    const bool bPressEvade = Request.Input == EHunterCombatInput::Evade && Request.Phase == EHunterInputPhase::Pressed;
    if (bPressEvade && WeaponCarryState == EHunterWeaponCarryState::Sheathed)
    {
        return TryDefaultRoll();
    }
    // Aim 是持续控制请求，只作为其他招式的保持条件，不单独触发攻击。
    if (!CanAcceptActionInput() || Request.Input == EHunterCombatInput::Aim || Request.Input == EHunterCombatInput::ToggleWeapon)
    {
        return false;
    }
    if (bCharging && ActiveComboWindowIndex == 0)
    {
        if (!bActionPlaying || bActionEnding || !bComboInputOpen)
        {
            return false;
        }
        const FName NextAction = FindMatchingAction(ActiveAction.ChargeSettings.InputRules, Request);
        if (NextAction.IsNone())
        {
            return false;
        }
        return PlayAction(NextAction, EActionStartReason::FollowUp, Request.Input);
    }
    if (bActionPlaying)
    {
        return UpdateComboInput(&Request);
    }
    const FName ActionName = FindMatchingAction(WeaponCarryState == EHunterWeaponCarryState::Sheathed
        ? CurrentWeapon->SheathedEntryRules : CurrentWeapon->EntryRules, Request);
    if (ActionName.IsNone())
    {
        return bPressEvade && TryDefaultRoll();
    }
    return PlayAction(ActionName, EActionStartReason::Entry, Request.Input);
}

bool AHunterCharacter::TryDefaultRoll()
{
    if (!CurrentWeapon || bActionPlaying || bActionEnding || !CurrentWeapon->ActionTable ||
        CurrentWeapon->RollActionName.IsNone()) return false;
    const FHunterActionRow* Row = CurrentWeapon->ActionTable->FindRow<FHunterActionRow>(
        CurrentWeapon->RollActionName, TEXT("Default roll"), false);
    return Row && Row->EvadeStyle == EHunterEvadeStyle::Roll && PlayAction(CurrentWeapon->RollActionName, EActionStartReason::Entry, EHunterCombatInput::Evade);
}

UAnimMontage* AHunterCharacter::ResolveRollMontage(const FHunterActionRow& Row, FVector& OutFacingDirection, FVector& OutFocusDirection) const
{
    OutFacingDirection = FVector::ZeroVector;
    OutFocusDirection = FVector::ZeroVector;
    const FHunterInputRequest Input = MakeInputRequest(EHunterCombatInput::Evade, EHunterInputPhase::Pressed);
    const bool bDrawnChargeBlade = WeaponCarryState == EHunterWeaponCarryState::Drawn
        && IsValid(Cast<UChargeBladeWeaponComponent>(CurrentWeaponLogic));
    const FChargeBladeFormVisuals* Form = bDrawnChargeBlade ? GetChargeBladeFormVisuals() : nullptr;
    if (bDrawnChargeBlade && IsAimRequested())
    {
        // 动画已经包含相对角色的位移，保留当前身体朝向。
        const EHunterMoveCondition Direction = Input.MoveDirection == EHunterMoveCondition::NoInput
            ? EHunterMoveCondition::Forward : Input.MoveDirection;
        const auto* Montage = Form ? Form->FocusRollMontages.Find(Direction) : nullptr;
        if (!Montage || !Montage->Get())
        {
            UE_LOG(LogTemp, Warning, TEXT("[HunterAction] Missing focus roll montage for direction %s on weapon %s."),
                *UEnum::GetValueAsString(Direction), *GetNameSafe(CurrentWeapon.Get()));
            return nullptr;
        }
        OutFocusDirection = Input.MoveWorldDirection.IsNearlyZero()
            ? GetActorForwardVector().GetSafeNormal2D() : Input.MoveWorldDirection.GetSafeNormal2D();
        return Montage->Get();
    }

    OutFacingDirection = Input.MoveWorldDirection;
    return Form && Form->NormalRollMontage ? Form->NormalRollMontage.Get() : Row.Montage.Get();
}

bool AHunterCharacter::ToggleWeaponCarry()
{
    if (!CurrentWeapon || bActionBlocked || !GetCharacterMovement()->IsMovingOnGround() ||
        (bActionPlaying && (bActionEnding || ActiveAction.Playback == EHunterActionPlayback::Montage)))
    {
        return false;
    }
    const FName ActionName = WeaponCarryState == EHunterWeaponCarryState::Sheathed
        ? CurrentWeapon->DrawActionName : CurrentWeapon->SheatheActionName;
    const UDataTable* Table = CurrentWeapon->ActionTable.Get();
    if (!Table || Table->GetRowStruct() != FHunterActionRow::StaticStruct() || ActionName.IsNone())
    {
        return false;
    }
    // 收刀可以退出持续姿势。PlayAction 会先验证收刀行，成功才交接。
    return PlayAction(ActionName, bActionPlaying ? EActionStartReason::FollowUp : EActionStartReason::Entry);
}

bool AHunterCharacter::IsCarryAction(FName ActionName) const
{
    return CurrentWeapon && !ActionName.IsNone()
        && (ActionName == CurrentWeapon->DrawActionName || ActionName == CurrentWeapon->SheatheActionName);
}

bool AHunterCharacter::MeetsCarryRequirement(FName ActionName, const FHunterActionRow& Action) const
{
    if (!IsCarryAction(ActionName))
    {
        if (WeaponCarryState == EHunterWeaponCarryState::Sheathed)
        {
            if (bActionPlaying || !CurrentWeapon) return false;
            if (Action.EvadeStyle == EHunterEvadeStyle::Roll)
                return ActionName == CurrentWeapon->RollActionName;
            return Action.Playback == EHunterActionPlayback::Montage && Action.EvadeStyle == EHunterEvadeStyle::None &&
                CurrentWeapon->SheathedEntryRules.ContainsByPredicate([ActionName](const FHunterActionRule& Rule)
                {
                    return Rule.ActionName == ActionName;
                });
        }
        return WeaponCarryState == EHunterWeaponCarryState::Drawn
            && (!bActionPlaying || !IsCarryAction(ActiveActionName));
    }
    // 两个入口不能指向同一行；收拔刀过程由当前动作负责。
    if (CurrentWeapon->DrawActionName == CurrentWeapon->SheatheActionName
        || (bActionPlaying && ActiveAction.Playback == EHunterActionPlayback::Montage)
        || Action.Playback != EHunterActionPlayback::Montage || Action.ChargeSettings.bEnabled || Action.WeaponResourceCost != 0)
    {
        return false;
    }
    return ActionName == CurrentWeapon->DrawActionName
        ? WeaponCarryState == EHunterWeaponCarryState::Sheathed
        : WeaponCarryState == EHunterWeaponCarryState::Drawn;
}

void AHunterCharacter::SetActionBlocked(bool bBlocked)
{
    bExternalActionBlocked = bBlocked;
    if (bBlocked) CancelPowerClash();
    RefreshActionBlock();
}

bool AHunterCharacter::PlayAction(FName ActionName, EActionStartReason Reason, TOptional<EHunterCombatInput> TriggerInput, double ReleaseDuration)
{
    const bool bEvadeSuccess = Reason == EActionStartReason::PerfectEvadeSuccess;
    const bool bInRecoil = bActionPlaying && ActiveAction.Playback == EHunterActionPlayback::GuardRecoil;
    const bool bCounter = Reason == EActionStartReason::GuardCounter;
    if (bInRecoil != bCounter || (bCounter && !bComboInputOpen))
    {
        return false;
    }
    const bool bPerfectGuardImpact = Reason == EActionStartReason::PerfectGuardImpact;
    const bool bGuardImpact = Reason == EActionStartReason::GuardImpact || bPerfectGuardImpact;
    const bool bResumeGuard = Reason == EActionStartReason::ResumeGuard;
    const bool bFromCurrentAction = Reason == EActionStartReason::FollowUp || bGuardImpact || bCounter || bEvadeSuccess;
    if (bActionBlocked || !CurrentWeapon || !GetCharacterMovement()->IsMovingOnGround())
    {
        return false;
    }    
    if (bFromCurrentAction)
    {
        if (!bActionPlaying || bActionEnding)
        {
            return false;
        }
    }
    else if (bActionPlaying)
    {
        return false;
    }
    UDataTable* ActionTable = CurrentWeapon->ActionTable.Get();
    if (!ActionTable || ActionTable->GetRowStruct() != FHunterActionRow::StaticStruct() || ActionName.IsNone())
    {
        return false;
    }
    const FHunterActionRow* Action = ActionTable->FindRow<FHunterActionRow>(ActionName, TEXT("Hunter attack"));
    if (!Action || !CanStartActionRow(ActionName, *Action))
    {
        return false;
    }
    const bool bSuccessRow = Action->EvadeStyle == EHunterEvadeStyle::PerfectEvade;
    if (bSuccessRow != bEvadeSuccess) return false;
    if (bEvadeSuccess && (ActiveAction.EvadeStyle != EHunterEvadeStyle::Sidestep || ActiveAction.PerfectEvadeAction != ActionName))
    {
        return false;
    }
    const bool bRecoilRow = Action->Playback == EHunterActionPlayback::GuardRecoil;
    if (bRecoilRow != bGuardImpact)
    {
        return false;
    }
    if (bResumeGuard && Action->Playback != EHunterActionPlayback::HeldShield)
    {
        return false;
    }
    if (bCounter && (Action->Playback != EHunterActionPlayback::Montage || IsCarryAction(ActionName)))
    {
        return false;
    }

    const bool bUseMontage = !bResumeGuard &&
     (Action->Playback == EHunterActionPlayback::Montage ||
      Action->Playback == EHunterActionPlayback::HeldShield ||
      Action->Playback == EHunterActionPlayback::GuardRecoil);
    UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
    FHunterActionRow ResolvedAction = *Action;
    FVector NormalRollDirection = FVector::ZeroVector;
    FVector NewFocusRollDirection = FVector::ZeroVector;
    if (ResolvedAction.EvadeStyle == EHunterEvadeStyle::Roll)
    {
        ResolvedAction.Montage = ResolveRollMontage(ResolvedAction, NormalRollDirection, NewFocusRollDirection);
        if (!ResolvedAction.Montage || !ResolvedAction.Montage->GetSkeleton()
            || !ResolvedAction.Montage->GetSkeleton()->IsCompatibleMesh(GetMesh()->GetSkeletalMeshAsset()))
        {
            return false;
        }
        // 起滚后只让当前翻滚动画驱动位移，避免行走输入再次改变方向。
        ResolvedAction.bAllowMovementInput = false;
    }
    const auto* Blade = Cast<UChargeBladeWeaponComponent>(CurrentWeaponLogic);
    const EChargeBladeForm StartForm = Blade ? Blade->GetWeaponForm() : EChargeBladeForm::SwordAndShield;
    // 只在起手时筛选。招式中途的切形态通知不会替换正在播放的部件蒙太奇。
    ResolvedAction.PartMontages.RemoveAll([Blade, StartForm](const FHunterPartMontage& Part)
    {
        return Part.bFilterByStartForm && (!Blade || Part.RequiredStartForm != StartForm);
    });
    if (bUseMontage && (!AnimInstance || !ValidatePartMontages(ResolvedAction)))
    {
        return false;
    }

    UAnimMontage* PreviousMontage = ActiveActionMontage.Get();
    if (bFromCurrentAction && PreviousMontage)
    {
        FAnimMontageInstance* PreviousInstance = AnimInstance 
            ? AnimInstance->GetMontageInstanceForID(ActiveMontageInstanceId) : nullptr;
        if (!bGuardImpact && (!PreviousInstance || PreviousInstance->IsStopped() || !PreviousInstance->IsPlaying()))
        {
            return false;
        }
        if (bUseMontage && PreviousMontage->GetGroupName() != ResolvedAction.Montage->GetGroupName())
        {
            return false;
        }
    }
    // 已在拉弓时派生到带 Hold 段的准备动作，直接接替持弦姿势。
    const bool bEnterDrawHold = Reason == EActionStartReason::FollowUp && bCharging
        && ActiveAction.Playback == EHunterActionPlayback::HeldBowCharge
        && ResolvedAction.ChargeSettings.bEnabled && bUseMontage
        && ResolvedAction.Montage->GetSectionIndex(TEXT("Hold")) != INDEX_NONE;
    if (Reason == EActionStartReason::FollowUp && bCharging && CurrentWeaponLogic && !IsCarryAction(ActionName))
    {
        const double Duration = ReleaseDuration >= 0.0
            ? ReleaseDuration : GetChargeDuration(GetWorld()->GetTimeSeconds());
        CurrentWeaponLogic->PrepareChargeResult(ActiveAction, Duration);
    }
    // 输入可能先于本帧角色Tick到达，切换前刷新一次，避免锁定上一帧准星。
    UpdateAimTarget();
    CastChecked<UHunterMovementComponent>(GetCharacterMovement())->EndWoundApproach();
    ClearAttackHitSlow();
    const bool bReplacingPartAnimations = !ActivePartMontages.IsEmpty();
    ClashCounterDeadline = -1.;
    StopPartMontages(0.1f);
    if (bReplacingPartAnimations) ApplyChargeBladePartPoses(bMechanismMoving);
    ActionSpeedScale = 1.f;
    ClearDefenseWindows();
    // 先使旧动画回调失效。
    ActiveMontageInstanceId = INDEX_NONE;
    // 进入持续姿势时没有新蒙太奇替我们停止旧实例。
    if (!bUseMontage && PreviousMontage && AnimInstance)
    {
        AnimInstance->Montage_Stop(0.1f, PreviousMontage);
    }
    // 关闭旧招式的检测、清理其输入选择。
    AttackTrace->ClearAttack();
    ClearComboInput();
    ClearCharge();
    bActionEnding = false;
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    // 从这里起，当前招式才正式变为新招式。
    if (ResolvedAction.DirectionalMotion)
    {
        // GP 延续触发它的滑步。飞燕允许重新推方向，松开摇杆时延续上一步。
        FVector Direction = bEvadeSuccess ? FVector::ZeroVector : GetDesiredMoveDirection();
        if (Direction.IsNearlyZero() && bFromCurrentAction && ActiveAction.DirectionalMotion)
            Direction = ActionTravelDirection;
        ActionTravelDirection = Direction.IsNearlyZero() ? -GetActorForwardVector() : Direction;
        const FVector Local = GetActorRotation().UnrotateVector(ActionTravelDirection);
        ActionTravelAngle = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
    }
    ActiveActionName = ActionName;
    bWoundFollowUpQueued = false;
    FocusRollDirection = NewFocusRollDirection;
    ActiveAction = MoveTemp(ResolvedAction);
    HeldActionInput = TriggerInput;
    if (HeldActionInput.IsSet() && !IsCombatInputHeld(HeldActionInput.GetValue())) HeldActionInput.Reset();
    if (bPerfectGuardImpact && !ActiveAction.PerfectGuardCounterRules.IsEmpty())
    {
        if (ActiveAction.ComboWindows.IsEmpty())
        {
            ActiveAction.ComboWindows.AddDefaulted();
        }
        ActiveAction.ComboWindows[0].Rules.Insert(ActiveAction.PerfectGuardCounterRules, 0);
    }
    if (CurrentWeaponLogic)
    {
        CurrentWeaponLogic->BeginAction(ActiveAction);
    }
    ActiveActionMontage = bUseMontage ? ActiveAction.Montage.Get() : nullptr;
    bActionPlaying = true;
    RefreshAttackAimTarget();
    if (IsAttacking())
    {
        AttackTrace->SetTraceSourceMesh(GetWeaponPartMesh(ActiveAction.TracePart));
        FAttackHitSettings Settings = ActiveAction.HitSettings;
        if (Blade && (Blade->IsAxeBoosted() || ActiveAction.bAutomaticAxeSaw) && ActiveAction.ChargeBladeForm == EChargeBladeForm::Axe)
        {
            // 同一窗口的后续接触由电锯计数，不再重复提交基础斩击。
            Settings.Policy = EAttackHitPolicy::OncePerWindow;
        }
        AttackTrace->PrepareAttack(Settings);
    }
    if (!CanUseMovementInput())
    {
        Movement->StopMovementImmediately();
        ConsumeMovementInputVector();
    }
    RefreshMovementSpeed();
    RefreshFacingMode();
    if (bResumeGuard)
    {
        EnterHeldGuardPose();
        return true;
    }
    if (!bUseMontage)
    {
        RefreshBowPose();
        CurrentWeaponLogic->OnActionStarted(ActiveAction);
        if (ActiveAction.Playback == EHunterActionPlayback::HeldBowCharge)
        {
            return StartChargeTiming() && bActionPlaying;
        }
        bComboInputOpen = GetWeaponPose() == EHunterWeaponPose::Guarding;
        RefreshShieldGuardCollision();
        return true;
    }
    const float Duration = AnimInstance->Montage_Play(ActiveActionMontage.Get(), ActiveAction.PlayRate);
    if (Duration <= 0.f)
    {
        if (bFromCurrentAction && PreviousMontage)
        {
            AnimInstance->Montage_Stop(0.1f, PreviousMontage);
        }
        FinishAction();
        return false;
    }
    FAnimMontageInstance* MontageInstance = AnimInstance->GetActiveInstanceForMontage(ActiveActionMontage.Get());
    if (!MontageInstance)
    {
        AnimInstance->Montage_Stop(0.f, ActiveActionMontage.Get());
        if (bFromCurrentAction && PreviousMontage && PreviousMontage != ActiveActionMontage.Get())
        {
            AnimInstance->Montage_Stop(0.1f, PreviousMontage);
        }
        FinishAction();
        return false;
    }

    ActiveMontageInstanceId = MontageInstance->GetInstanceID();
    if (bEnterDrawHold)
    {
        AnimInstance->Montage_JumpToSection(TEXT("Hold"), ActiveActionMontage.Get());
    }
    if (!PlayPartMontages())
    {
        // 任一部件播放失败，整组回滚。
        StopPartMontages(0.f);
        AnimInstance->Montage_Stop(0.f, ActiveActionMontage.Get());
        FinishAction();
        return false;
    }
    RefreshBowPose();


    if (WeaponCarryState == EHunterWeaponCarryState::Sheathed && !IsCarryAction(ActionName)
        && ActiveAction.EvadeStyle == EHunterEvadeStyle::None)
    {
        // 直接拔刀攻击的第一帧已经握住武器，人物和部件均成功启动后再提交持武状态。
        WeaponCarryState = EHunterWeaponCarryState::Drawn;
        RefreshChargeBladeAttachments();
        RefreshBowAttachments();
        SetSprintRequested(false);
        UpdateAimTarget();
        RefreshFacingMode();
        RefreshAttackAimTarget();
    }

    FOnMontageEnded EndDelegate;
    EndDelegate.BindUObject(this, &AHunterCharacter::HandleActionMontageEnded, ActiveMontageInstanceId);
    AnimInstance->Montage_SetEndDelegate(EndDelegate, ActiveActionMontage.Get());
    
    FOnMontageBlendingOutStarted BlendOutDelegate;
    BlendOutDelegate.BindUObject(this, &AHunterCharacter::HandleActionMontageBlendingOut, ActiveMontageInstanceId);
    AnimInstance->Montage_SetBlendingOutDelegate(BlendOutDelegate,ActiveActionMontage.Get());

    if (ActiveAction.EvadeStyle == EHunterEvadeStyle::Roll || ActiveAction.EvadeStyle == EHunterEvadeStyle::Sidestep)
    {
        const float Cost = ActiveAction.EvadeStaminaCost;
        if (AttributeSet->GetStamina() < Cost)
        {
            StopAction();
            return false;
        }
        if (Cost > 0.f)
        {
            ASC->ApplyModToAttribute(UHunterAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, -Cost);
            StaminaRecoveryStartTime = GetWorld()->GetTimeSeconds() + StaminaRecoveryDelay;
        }
        // 前向根运动翻滚朝摇杆方向起步；侧移使用招式自身的方向位移。
        if (!NormalRollDirection.IsNearlyZero())
        {
            SetActorRotation(FRotator(0.f, NormalRollDirection.Rotation().Yaw, 0.f));
        }
    }
    if (ActiveAction.bFollowAirborneRootMotion && ActiveAction.DirectionalMotion && Movement->IsMovingOnGround())
    {
        CastChecked<UHunterMovementComponent>(Movement)->BeginAnimationFlight(
            *ActiveAction.DirectionalMotion, ActionTravelAngle, ActiveMontageInstanceId);
    }
    else if (ActiveAction.LeapHeight > 0.f && Movement->IsMovingOnGround())
    {
        // Walking 会投影掉根运动的垂直分量。离地后由重力决定落点，水平位移仍用动画。
        const float Lift = FMath::Sqrt(2.f * FMath::Abs(Movement->GetGravityZ()) * ActiveAction.LeapHeight);
        LaunchCharacter(FVector(0.f, 0.f, Lift), false, true);
    }
    // 先准备持箭等表现，再开始蓄力；提前松手可能立即切换释放招式。
    if (CurrentWeaponLogic)
    {
        CurrentWeaponLogic->OnActionStarted(ActiveAction);
    }
    if (ActiveAction.ChargeSettings.bEnabled)
    {
        return BeginCharge(ActiveMontageInstanceId) && bActionPlaying;
    }
    if (Blade && ActiveAction.bCanBreakWounds && !ActiveAction.WoundFollowUpAction.IsNone() && IsAimRequested())
    {
        CommitAimedWound(*MontageInstance);
    }
    return true;
}

void AHunterCharacter::HandleActionMontageEnded(UAnimMontage* Montage, bool bInterrupted, int32 MontageInstanceId)
{
    if (!bActionPlaying || ActiveMontageInstanceId == INDEX_NONE ||
        MontageInstanceId != ActiveMontageInstanceId || Montage != ActiveActionMontage.Get())
    {
        return;
    }
    if (ActiveAction.Playback == EHunterActionPlayback::GuardRecoil)
    {
        const bool bEndedNaturally = !bInterrupted && !bActionEnding;
        FinishAction();
        if (bEndedNaturally)
        {
            ResumeHeldGuardAfterRecoil();
        }
        return;
    }
    if (!bInterrupted && CanContinueHeldShield())
    {
        EnterHeldGuardPose();
        return;
    }
    FinishAction();
}

void AHunterCharacter::FinishAction()
{
    bWoundFollowUpQueued = false;
    CastChecked<UHunterMovementComponent>(GetCharacterMovement())->EndWoundApproach();
    ClearDefenseWindows();
    ClearAttackHitSlow();
    StopPartMontages(0.1f);
    ClearCharge();
    ClearComboInput();
    bActionEnding = false;
    if (!bActionPlaying)
    {
        return;
    }
    AttackTrace->ClearAttack();
    bActionPlaying = false;
    RefreshAttackAimTarget();
    ActiveMontageInstanceId = INDEX_NONE;
    ActiveActionMontage = nullptr;
    ActiveActionName = NAME_None;
    ActiveAction = FHunterActionRow{};
    HeldActionInput.Reset();
    RefreshBowPose();
    RefreshChargeBladePose();
    if (CurrentWeaponLogic)
    {
        CurrentWeaponLogic->EndAction();
    }
    RefreshFacingMode();
    RefreshMovementSpeed();
}

void AHunterCharacter::StopAction()
{
    bWoundFollowUpQueued = false;
    CastChecked<UHunterMovementComponent>(GetCharacterMovement())->EndWoundApproach();
    CastChecked<UHunterMovementComponent>(GetCharacterMovement())->InterruptAnimationFlight();
    if (bActionPlaying && !ActiveActionMontage)
    {
        // 持续姿势没有蒙太奇结束回调，这一帧直接走公共收尾。
        FinishAction();
        return;
    }
    ClearDefenseWindows();
    ClearAttackHitSlow();
    StopPartMontages(0.1f);
    ClearCharge();
    ClearComboInput();
    if (!bActionPlaying)
    {
        bActionEnding = false;
        return;
    }
    bActionEnding = true;
    AttackTrace->ClearAttack();
    if (CurrentWeaponLogic) CurrentWeaponLogic->EndAction();
    RefreshMovementSpeed();
    RefreshFacingMode();
    UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
    if (AnimInstance && ActiveActionMontage && AnimInstance->Montage_IsActive(ActiveActionMontage.Get()))
    {
        AnimInstance->Montage_Stop(0.1f, ActiveActionMontage.Get());
    }
    else
    {
        FinishAction();
    }
}

void AHunterCharacter::HandleAttackBodyHit(const FHitResult& Hit)
{
    if (!bActionPlaying || IsCarryAction(ActiveActionName))
    {
        return;
    }
    const FHunterActionRow ActionSnapshot = ActiveAction;
    if (!FMath::IsFinite(ActionSnapshot.Damage) || ActionSnapshot.Damage <= 0.f)
    {
        return;
    }
    UHunterWeaponComponent* Weapon = CurrentWeaponLogic;
    const TWeakObjectPtr<UHunterWeaponComponent> HitWeapon(Weapon);
    const int32 HitInstanceId = ActiveMontageInstanceId;
    FAttackHitRequest Request;
    Request.Attacker = this;
    Request.EffectCauser = this;
    Request.Hit = Hit;
    Request.IncomingDamage = ActionSnapshot.Damage;
    Request.bBuildsWoundDamage = !ActionSnapshot.bCanBreakWounds;
    Request.AttackOrigin = Hit.TraceStart;
    if (Weapon)
    {
        Weapon->BuildAdditionalHitDamage(ActionSnapshot, Hit, Request.AdditionalDamage);
    }
    FAttackHitResolution Resolution;
    if (!AttackTrace->SubmitAttackHit(Request, Resolution))
    {
        return;
    }
    if (Resolution.Outcome != EAttackHitOutcome::BodyHit || Resolution.DamageToApply <= 0.f)
    {
        return;
    }
    if (UHunterWeaponComponent* CommittedWeapon = HitWeapon.Get())
    {
        CommittedWeapon->HandleBaseHitCommitted(ActionSnapshot, Hit);
        // 第一跳有间隔。持续按住时先给斧刃短暂卡肉，让它有机会留在接触部位。
        auto* Blade = Cast<UChargeBladeWeaponComponent>(CommittedWeapon);
        if (Blade && CurrentWeaponLogic.Get() == Blade && IsCurrentActionInstance(HitInstanceId)
            && !Request.AdditionalDamage.IsEmpty() && Blade->CanSawOnContact(ActionSnapshot))
        {
            PlayAxeSawContact(*Blade, Hit, ActionSnapshot);
        }
    }
    
}

void AHunterCharacter::HandleAttackBodyContact(const FHitResult& Hit, uint32 WindowSerial, double FirstBodyHitTime)
{
    if (!bActionPlaying || bActionEnding || bActionBlocked || IsCarryAction(ActiveActionName) || !CurrentWeaponLogic)
    {
        return;
    }
    AActor* Target = Hit.GetActor();
    if (!IsValid(Target) || Target == this)
    {
        return;
    }
    IAttackHitReceiver* Receiver = Cast<IAttackHitReceiver>(Target);
    if (!Receiver)
    {
        return;
    }
    FAttackDamageEntry Entry;
    if (!CurrentWeaponLogic->TryBuildContactDamage(ActiveAction, Hit, WindowSerial, FirstBodyHitTime, Entry))
    {
        return;
    }
    // 提交可能触发部位破坏、结束动作或切换武器。先记住本次使用的是谁。
    const TWeakObjectPtr<UHunterWeaponComponent> HitWeapon(CurrentWeaponLogic.Get());
    const TWeakObjectPtr<AActor> HitTarget(Target);
    const int32 ContactInstanceId = ActiveMontageInstanceId;

    FAttackHitRequest Request;
    Request.Attacker = this;
    Request.EffectCauser = this;
    Request.Hit = Hit;
    Request.AttackOrigin = Hit.TraceStart;
    Request.IncomingDamage = Entry.IncomingDamage;
    Request.DamageStage = EAttackDamageStage::Additional;
    Request.FeedbackId = Entry.FeedbackId;

    const FAttackHitResolution Resolution = Receiver->EvaluateAttackHit(Request);
    if (Resolution.Outcome != EAttackHitOutcome::BodyHit || !FMath::IsFinite(Resolution.DamageToApply) || Resolution.DamageToApply <= 0.f)
    {
        return;
    }

    if (!Receiver->CommitAttackHit(Request, Resolution))
    {
        return;
    }
    // 到这里，伤害已经提交。后面的 return 只放弃旧动作的记账和减速。
    UHunterWeaponComponent* Weapon = HitWeapon.Get();
    if (!AttackTrace->IsWindowCurrent(WindowSerial) || !Weapon || CurrentWeaponLogic.Get() != Weapon)
    {
        return;
    }
    Weapon->OnContactDamageCommitted(HitTarget.Get(), WindowSerial);
    if (bActionPlaying && !bActionEnding && !bActionBlocked && ActiveMontageInstanceId == ContactInstanceId)
    {
        if (auto* Blade = Cast<UChargeBladeWeaponComponent>(Weapon))
            PlayAxeSawContact(*Blade, Hit, ActiveAction, Blade->HasFinishedSawContact(HitTarget.Get(), ActiveAction.AxeSawMaxHitsPerWindow));
    }
}

void AHunterCharacter::HandleActionMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted, int32 MontageInstanceId)
{
    if (!bActionPlaying || ActiveMontageInstanceId == INDEX_NONE || MontageInstanceId != ActiveMontageInstanceId || Montage != ActiveActionMontage.Get())
    {
        return;
    }
    const bool bRecoilFinishing = ActiveAction.Playback == EHunterActionPlayback::GuardRecoil && !bActionEnding;
    if (bInterrupted) CastChecked<UHunterMovementComponent>(GetCharacterMovement())->InterruptAnimationFlight();
    if (!bInterrupted && (CanContinueHeldShield() || bRecoilFinishing))
    {
        StopPartMontages(Montage->BlendOut.GetBlendTime());
        return;
    }
    ClearDefenseWindows();
    ClearAttackHitSlow();
    StopPartMontages(Montage->BlendOut.GetBlendTime());
    if (!ActiveAction.PartMontages.IsEmpty()) RefreshChargeBladePose();
    ClearCharge();
    bActionEnding = true;
    RefreshBowPose();
    if (bInterrupted)
    {
        ClearComboInput();
        AttackTrace->ClearAttack();
        if (CurrentWeaponLogic) CurrentWeaponLogic->EndAction();
        RefreshMovementSpeed();
        RefreshFacingMode();
    }
    else
    {
        CloseComboInputWindow();
    }
}

bool AHunterCharacter::TryGuardChord(EHunterCombatInput Input, double Now)
{
    if (!CurrentWeapon || WeaponCarryState != EHunterWeaponCarryState::Drawn || bActionEnding ||
        (bActionPlaying && ActiveAction.Playback != EHunterActionPlayback::HeldShield) ||
        !IsCombatInputHeld(EHunterCombatInput::WeaponSpecial))
    {
        return false;
    }

    const double Grace = CurrentWeapon->ChordGraceTime;
    if (!FMath::IsFinite(Grace) || Grace <= 0.0) return false;
    // Y/B 先到时它还在等组合键。RT 先到时，举盾可能刚开始，派生窗口还没打开。
    EHunterCombatInput AttackButton = Input;
    if (Input == EHunterCombatInput::WeaponSpecial)
    {
        if (!bHasPendingCombatPress || Now - PendingCombatRequest.EventTime > Grace) return false;
        AttackButton = PendingCombatRequest.Input;
    }
    else if (GetCombatInputHeldTime(EHunterCombatInput::WeaponSpecial) > Grace)
    {
        return false;
    }
    if (AttackButton != EHunterCombatInput::Primary && AttackButton != EHunterCombatInput::Secondary) return false;
    const FHunterInputRequest Chord = MakeInputRequest(AttackButton, EHunterInputPhase::Pressed);
    for (const FHunterActionRule& Rule : CurrentWeapon->EntryRules)
    {
        if (Rule.RequiredHeldInputs.Contains(EHunterCombatInput::WeaponSpecial) &&
            MatchesActionInput(Rule, Chord) && IsActionAvailable(Rule.ActionName))
        {
            return PlayAction(Rule.ActionName, bActionPlaying ? EActionStartReason::FollowUp : EActionStartReason::Entry, AttackButton);
        }
    }
    return false;
}

bool AHunterCharacter::TryWindowGuardChord(const FHunterInputRequest& Request, float GraceTime)
{
    using EInput = EHunterCombatInput;
    if (!bActionPlaying || !bComboInputOpen || bCharging ||
        (Request.Input != EInput::WeaponSpecial && Request.Input != EInput::Primary && Request.Input != EInput::Secondary))
    {
        return false;
    }
    FHunterInputRequest Chord = Request;
    Chord.Input = EInput::PrimarySecondary;
    Chord.HeldInputs.Add(EInput::Primary);
    Chord.HeldInputs.Add(EInput::Secondary);
    Chord.HeldInputs.Add(EInput::PrimarySecondary);
    Chord.HeldInputs.Add(EInput::WeaponSpecial);
    const auto& Rules = GetActiveComboRules();
    const FHunterActionRule* ThreeButtonRule = Rules.FindByPredicate([&](const FHunterActionRule& Rule)
    {
        return Rule.RequiredHeldInputs.Contains(EInput::WeaponSpecial) && MatchesActionInput(Rule, Chord) && IsActionAvailable(Rule.ActionName);
    });
    if (!ThreeButtonRule) return false;

    if (Request.HeldInputs.Contains(EInput::PrimarySecondary) && Request.HeldInputs.Contains(EInput::WeaponSpecial))
    {
        const FName Target = ThreeButtonRule->ActionName;
        if (!PlayAction(Target, EActionStartReason::FollowUp, Chord.Input)) return false;
        ChordConsumedInputs.Add(EInput::Primary);
        ChordConsumedInputs.Add(EInput::Secondary);
        return true;
    }
    // 留到宽限期末尾再发当前匹配的招式。第三键没到，Y+B 仍然是高输出。
    FHunterInputRequest Fallback = Request;
    if (Request.HeldInputs.Contains(EInput::PrimarySecondary))
    {
        Fallback.Input = EInput::PrimarySecondary;
    }
    else if (Request.Input == EInput::WeaponSpecial && bHasPendingCombatPress)
    {
        const EInput FirstButton = PendingCombatRequest.Input;
        if (Request.HeldInputs.Contains(FirstButton))
        {
            Fallback.Input = FirstButton;
            if (FindMatchingAction(Rules, Fallback).IsNone()) Fallback = Request;
        }
    }
    if (!bHasPendingCombatPress || !FindMatchingAction(Rules, Fallback).IsNone())
    {
        PendingCombatRequest = Fallback;
    }
    if (!bHasPendingCombatPress)
    {
        bHasPendingCombatPress = true;
        GetWorldTimerManager().SetTimer(CombatChordTimer,this,&AHunterCharacter::SubmitPendingCombatPress,GraceTime,false);
    }
    return true;
}

void AHunterCharacter::CombatInputPressed(EHunterCombatInput Input)
{
    if (Input == EHunterCombatInput::PrimarySecondary)
    {
        return;
    }
    if (IsCombatInputHeld(Input))
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    FHunterInputState& State = CombatInputStates.FindOrAdd(Input);
    State.bHeld = true;
    State.PressedTime = Now;
    if (!PowerClashPhase.IsNone())
    {
        if (Input == EHunterCombatInput::Primary || Input == EHunterCombatInput::Secondary)
            CommitClashPush();
        return;
    }
    if (Input == EHunterCombatInput::Primary && Now <= ClashCounterDeadline)
    {
        const EActionStartReason Reason = bActionPlaying && ActiveAction.Playback == EHunterActionPlayback::HeldShield
            ? EActionStartReason::FollowUp : EActionStartReason::Entry;
        if (PlayAction(ClashVictoryCounter, Reason, Input)) return;
    }
    if (Input == EHunterCombatInput::WeaponSpecial)
    {
        RefreshShieldGuardCollision();
    }
    if (Input == EHunterCombatInput::ToggleWeapon)
    {
        ToggleWeaponCarry();
        return;
    }
    if (Input == EHunterCombatInput::Aim)
    {
        RefreshFocusInput();
        return;
    }
    if (TryGuardChord(Input, Now)) return;
    const FHunterInputRequest Request = MakeInputRequest(Input, EHunterInputPhase::Pressed);
    if (!CurrentWeapon)
    {
        return;
    }
    if (Input == EHunterCombatInput::Evade && WeaponCarryState == EHunterWeaponCarryState::Sheathed)
    {
        TryAttack(Request);
        return;
    }
    if (!CanAcceptActionInput())
    {
        return;
    }
    const bool bIsChordButton = Input == EHunterCombatInput::Primary || Input == EHunterCombatInput::Secondary;
    const float GraceTime = CurrentWeapon->ChordGraceTime;
    const bool bCanRecognizeChord = CurrentWeapon->bEnablePrimarySecondaryChord && FMath::IsFinite(GraceTime) && GraceTime > 0.f;
    if (bHasPendingCombatPress && Now - PendingCombatRequest.EventTime > GraceTime)
    {
        const int32 PreviousInstanceId = ActiveMontageInstanceId;
        const FName PreviousActionName = ActiveActionName;
        SubmitPendingCombatPress();
        if (PreviousActionName != ActiveActionName || PreviousInstanceId != ActiveMontageInstanceId ||
            !CanAcceptActionInput())
        {
            return;
        }
    }
    if (bCanRecognizeChord && TryWindowGuardChord(Request, GraceTime)) return;
    if (!bIsChordButton || !bCanRecognizeChord)
    {
        TryAttack(Request);
        return;
    }
    if (bHasPendingCombatPress)
    {
        const bool bDifferentButtons = PendingCombatRequest.Input != Input;
        const bool bFirstStillHeld = IsCombatInputHeld(PendingCombatRequest.Input);
        if (bDifferentButtons && bFirstStillHeld)
        {
            // 组合以第二个键到达时的方向和保持状态为准。
            FHunterInputRequest CombinedRequest = Request;
            CombinedRequest.Input = EHunterCombatInput::PrimarySecondary;
            const FHunterInputRequest FirstRequest = PendingCombatRequest;
            const int32 PreviousInstanceId = ActiveMontageInstanceId;
            const FName PreviousActionName = ActiveActionName;
            CancelPendingCombatPress();
            if (TryAttack(CombinedRequest))
            {
                if (PreviousActionName != ActiveActionName || PreviousInstanceId != ActiveMontageInstanceId)
                {
                    ChordConsumedInputs.Add(EHunterCombatInput::Primary);
                    ChordConsumedInputs.Add(EHunterCombatInput::Secondary);
                }
                return;
            }
            // 无匹配组合时，按到达顺序尝试单键；一次输入批次最多启动一个动作。
            if (PreviousActionName != ActiveActionName || PreviousInstanceId != ActiveMontageInstanceId || !CanAcceptActionInput())
            {
                return;
            }
            if (!TryAttack(FirstRequest) && PreviousActionName == ActiveActionName && PreviousInstanceId == ActiveMontageInstanceId && CanAcceptActionInput())
            {
                TryAttack(Request);
            }
            return;
        }
    }
    PendingCombatRequest = Request;
    bHasPendingCombatPress = true;
    GetWorldTimerManager().SetTimer(CombatChordTimer,this, &AHunterCharacter::SubmitPendingCombatPress,GraceTime,false);
}

void AHunterCharacter::CombatInputReleased(EHunterCombatInput Input)
{
    FHunterInputState* State = CombatInputStates.Find(Input);
    if (!State || !State->bHeld)
    {
        return;
    }
    const double HeldDuration = GetWorld()->GetTimeSeconds() - State->PressedTime;
    State->bHeld = false;
    if (!PowerClashPhase.IsNone()) return;
    ReleaseActionInput(Input);
    if (Input == EHunterCombatInput::ToggleWeapon)
    {
        return;
    }
    if (TryReleaseShieldGuard(Input)) return;
    if (Input == EHunterCombatInput::WeaponSpecial)
    {
        RefreshShieldGuardCollision();
    }
    if (Input == EHunterCombatInput::Aim)
    {
        RefreshFocusInput();
        return;
    }
    const FHunterInputRequest Request = MakeInputRequest(Input, EHunterInputPhase::Released, HeldDuration);
    // 蓄力键松开优先释放，不被组合键的松开抑制吞掉。
    if (bCharging && Input == ActiveAction.ChargeSettings.HoldInput)
    {
        CancelPendingCombatPress();
        ChordConsumedInputs.Remove(Input);
        ReleaseCharge(Request.EventTime);
        return;
    }
    // 快速点按时，先提交仍在等待中的按下请求。
    if (bHasPendingCombatPress && UsesButton(PendingCombatRequest.Input, Input))
    {
        const int32 PreviousInstanceId = ActiveMontageInstanceId;
        const FName PreviousActionName = ActiveActionName;
        SubmitPendingCombatPress();
        if (PreviousActionName != ActiveActionName || PreviousInstanceId != ActiveMontageInstanceId)
        {
            ChordConsumedInputs.Remove(Input);
            return;
        }
    }
    // 参与过组合操作的单键，不重复提交普通松开。
    if (ChordConsumedInputs.Remove(Input) > 0)
    {
        UpdateComboInput();
        return;
    }
    TryAttack(Request);
}

void AHunterCharacter::CombatInputCanceled(EHunterCombatInput Input)
{
    ReleaseActionInput(Input);
    if (bHasPendingCombatPress && UsesButton(PendingCombatRequest.Input, Input))
    {
        CancelPendingCombatPress();
    }
    ChordConsumedInputs.Remove(Input);
    if (FHunterInputState* State = CombatInputStates.Find(Input))
    {
        State->bHeld = false;
    }
    if (Input == EHunterCombatInput::Aim)
    {
        RefreshFocusInput();
        return;
    }
    if (TryReleaseShieldGuard(Input)) return;
    if (Input == EHunterCombatInput::WeaponSpecial)
    {
        RefreshShieldGuardCollision();
    }
    if (bCharging && Input == ActiveAction.ChargeSettings.HoldInput)
    {
        StopAction();
        return;
    }
    UpdateComboInput();
}

void AHunterCharacter::RefreshFocusInput()
{
    UpdateAimTarget();
    RefreshFacingMode();
    UpdateComboInput();
}

bool AHunterCharacter::TryReleaseShieldGuard(EHunterCombatInput Input)
{
    if (Input != EHunterCombatInput::WeaponSpecial || !bActionPlaying ||
        ActiveAction.Playback != EHunterActionPlayback::HeldShield)
    {
        return false;
    }
    StopAction();
    return true;
}

void AHunterCharacter::ReleaseActionInput(EHunterCombatInput Input)
{
    if (HeldActionInput.IsSet() && UsesButton(HeldActionInput.GetValue(), Input))
    {
        HeldActionInput.Reset();
        if (HitSlowMontageInstanceId != INDEX_NONE) ClearAttackHitSlow();
    }
}

bool AHunterCharacter::IsCombatInputHeld(EHunterCombatInput Input) const
{
    if (Input == EHunterCombatInput::PrimarySecondary)
    {
        return IsCombatInputHeld(EHunterCombatInput::Primary) && IsCombatInputHeld(EHunterCombatInput::Secondary);
    }
    const FHunterInputState* State = CombatInputStates.Find(Input);
    return State && State->bHeld;
}

double AHunterCharacter::GetCombatInputHeldTime(EHunterCombatInput Input) const
{
    const FHunterInputState* State = CombatInputStates.Find(Input);
    if (!State || !State->bHeld)
    {
        return 0.0;
    }
    return GetWorld()->GetTimeSeconds() - State->PressedTime;
}

FName AHunterCharacter::FindMatchingAction(const TArray<FHunterActionRule>& Rules, const FHunterInputRequest& Request) const
{
    for (const FHunterActionRule& Rule : Rules)
    {
        if (!MatchesActionInput(Rule, Request))
        {
            continue;
        }
        if (!IsActionAvailable(Rule.ActionName))
        {
            continue;
        }
        return Rule.ActionName;
    }
    return NAME_None;
}

bool AHunterCharacter::MatchesActionConditions(const FHunterActionRule& Rule, const FHunterInputRequest& Request) const
{
    if (Rule.ActionName.IsNone() || Rule.Input == EHunterCombatInput::Aim ||
        (Rule.MoveCondition != EHunterMoveCondition::Any && Rule.MoveCondition != Request.MoveDirection))
    {
        return false;
    }
    for (EHunterCombatInput Required : Rule.RequiredHeldInputs)
    {
        if (!Request.HeldInputs.Contains(Required))
        {
            return false;
        }
    }
    for (EHunterCombatInput Blocked : Rule.BlockedHeldInputs)
    {
        if (Request.HeldInputs.Contains(Blocked))
        {
            return false;
        }
    }
    return true;
}

bool AHunterCharacter::MatchesActionInput(const FHunterActionRule& Rule, const FHunterInputRequest& Request) const
{
    if (Rule.bUseHeldInput || Rule.Input != Request.Input || Rule.Phase != Request.Phase ||
        !MatchesActionConditions(Rule, Request))
    {
        return false;
    }
    if (Request.Phase == EHunterInputPhase::Released)
    {
        return Request.HeldDuration >= Rule.MinHeldDuration &&
            (Rule.MaxHeldDuration <= 0.f || Request.HeldDuration < Rule.MaxHeldDuration);
    }
    return true;
}

void AHunterCharacter::CancelPendingCombatPress()
{
    GetWorldTimerManager().ClearTimer(CombatChordTimer);
    bHasPendingCombatPress = false;
    PendingCombatRequest = FHunterInputRequest{};
}

void AHunterCharacter::SubmitPendingCombatPress()
{
    if (!bHasPendingCombatPress)
    {
        return;
    }
    const FHunterInputRequest Request = PendingCombatRequest;
    CancelPendingCombatPress();
    if (TryAttack(Request) && Request.Input == EHunterCombatInput::PrimarySecondary)
    {
        if (IsCombatInputHeld(EHunterCombatInput::Primary)) ChordConsumedInputs.Add(EHunterCombatInput::Primary);
        if (IsCombatInputHeld(EHunterCombatInput::Secondary)) ChordConsumedInputs.Add(EHunterCombatInput::Secondary);
    }
}

FHunterInputRequest AHunterCharacter::MakeInputRequest( EHunterCombatInput Input, EHunterInputPhase Phase, double HeldDuration) const
{
    FHunterInputRequest Request;
    Request.Input = Input;
    Request.Phase = Phase;
    Request.EventTime = GetWorld()->GetTimeSeconds();
    Request.HeldDuration = HeldDuration;
    for (const auto& Pair : CombatInputStates)
    {
        if (Pair.Value.bHeld)
        {
            Request.HeldInputs.Add(Pair.Key);
        }
    }
    if (Request.HeldInputs.Contains(EHunterCombatInput::Primary) &&
        Request.HeldInputs.Contains(EHunterCombatInput::Secondary))
    {
        Request.HeldInputs.Add(EHunterCombatInput::PrimarySecondary);
    }
    // 暂定小于这个幅度视为没有方向输入。
    constexpr float DirectionDeadZone = 0.2f;
    if (MoveInput.SizeSquared() <= FMath::Square(DirectionDeadZone))
    {
        return Request;
    }
    Request.MoveWorldDirection = GetDesiredMoveDirection();
    if (Request.MoveWorldDirection.IsNearlyZero())
    {
        return Request;
    }
    const FRotator FacingRotation(0.f, GetActorRotation().Yaw, 0.f);
    const FVector LocalDirection = FacingRotation.UnrotateVector(Request.MoveWorldDirection);
    if (FMath::Abs(LocalDirection.X) >= FMath::Abs(LocalDirection.Y))
    {
        Request.MoveDirection = LocalDirection.X >= 0.f ? EHunterMoveCondition::Forward : EHunterMoveCondition::Backward;
    }
    else
    {
        Request.MoveDirection = LocalDirection.Y >= 0.f ? EHunterMoveCondition::Right : EHunterMoveCondition::Left;
    }
    return Request;
}

bool AHunterCharacter::IsCurrentActionInstance(int32 MontageInstanceId) const
{
    return bActionPlaying &&
        MontageInstanceId != INDEX_NONE &&
        MontageInstanceId == ActiveMontageInstanceId;
}

bool AHunterCharacter::CanSampleAttackInstance(int32 MontageInstanceId) const
{
    return IsCurrentActionInstance(MontageInstanceId) && !bActionEnding && !bActionBlocked
        && ActiveAction.EvadeStyle == EHunterEvadeStyle::None && !IsCarryAction(ActiveActionName) && WeaponCarryState == EHunterWeaponCarryState::Drawn;
}

bool AHunterCharacter::CanAcceptActionInput() const
{
    return CurrentWeapon && !bActionBlocked &&
        (WeaponCarryState == EHunterWeaponCarryState::Drawn || (!bActionPlaying && !CurrentWeapon->SheathedEntryRules.IsEmpty()))
        && !bActionEnding && (!bActionPlaying || (!IsCarryAction(ActiveActionName) && bComboInputOpen));
}

void AHunterCharacter::BeginComboInputWindow(int32 MontageInstanceId, int32 WindowIndex)
{
    if (!IsCurrentActionInstance(MontageInstanceId) || bActionEnding || bComboInputOpen
        || IsCarryAction(ActiveActionName) || bActionBlocked)
    {
        return;
    }
    if (!(WindowIndex == 0 && bCharging) && !ActiveAction.ComboWindows.IsValidIndex(WindowIndex))
    {
        UE_LOG(LogTemp, Warning, TEXT("[HunterAction] %s has no combo window %d."), *ActiveActionName.ToString(), WindowIndex);
        return;
    }
    ActiveComboWindowIndex = WindowIndex;
    bComboInputOpen = true;
    if (!bCharging || WindowIndex > 0)
    {
        UpdateComboInput();
    }
}

void AHunterCharacter::EndComboInputWindow(int32 MontageInstanceId, int32 WindowIndex, bool bReachedEnd)
{
    if (!IsCurrentActionInstance(MontageInstanceId) ||
        !bComboInputOpen || ActiveComboWindowIndex != WindowIndex)
    {
        return;
    }

    // 正常到达窗口末尾，结算窗口内已收到的按下；中断则直接丢弃。
    if (bReachedEnd && !bActionEnding)
    {
        SubmitPendingCombatPress();
        if (!IsCurrentActionInstance(MontageInstanceId))
        {
            return;
        }
        UpdateComboInput();
        if (!IsCurrentActionInstance(MontageInstanceId))
        {
            return;
        }
    }
    CloseComboInputWindow();
}

void AHunterCharacter::CloseComboInputWindow()
{
    ClearComboInput();
}

void AHunterCharacter::ClearComboInput()
{
    CancelPendingCombatPress();
    ClearComboHold();
    bComboInputOpen = false;
    ActiveComboWindowIndex = 0;
}

void AHunterCharacter::ClearComboHold()
{
    GetWorldTimerManager().ClearTimer(ComboHoldTimer);
    PendingHeldRuleIndex = INDEX_NONE;
    ComboHoldStartTime = 0.0;
}

void AHunterCharacter::HandleComboHoldElapsed(int32 MontageInstanceId)
{
    if (IsCurrentActionInstance(MontageInstanceId) ||
        (MontageInstanceId == INDEX_NONE && bActionPlaying && ActiveAction.Playback == EHunterActionPlayback::HeldShield))
    {
        UpdateComboInput();
    }
}

const TArray<FHunterActionRule>& AHunterCharacter::GetActiveComboRules() const
{
    static const TArray<FHunterActionRule> EmptyRules;
    return ActiveAction.ComboWindows.IsValidIndex(ActiveComboWindowIndex)
        ? ActiveAction.ComboWindows[ActiveComboWindowIndex].Rules
        : EmptyRules;
}

bool AHunterCharacter::UpdateComboInput(const FHunterInputRequest* Request)
{
    if (bWoundFollowUpQueued) return false;
    if (!bActionPlaying || bActionEnding || (bCharging && ActiveComboWindowIndex == 0) || !bComboInputOpen || bHasPendingCombatPress)
    {
        return false;
    }
    const TArray<FHunterActionRule>& Rules = GetActiveComboRules();
    // 这里只使用实时保持和方向信息，不把它当成一次新按下。
    const FHunterInputRequest HeldRequest = MakeInputRequest(EHunterCombatInput::Primary, EHunterInputPhase::Pressed);
    const EActionStartReason NextReason = ActiveAction.Playback == EHunterActionPlayback::GuardRecoil
        ? EActionStartReason::GuardCounter
        : EActionStartReason::FollowUp;
    // 组合请求只匹配组合，不能让前面的单键保持规则抢走。
    if (Request && Request->Input == EHunterCombatInput::PrimarySecondary)
    {
        const FName ActionName = FindMatchingAction(Rules, *Request);
        if (!ActionName.IsNone())
        {
            return PlayAction(ActionName, NextReason, Request->Input);
        }
    }
    // 先看双键保持，再按表内顺序处理其他规则。
    for (int32 Pass = 0; Pass < 2; ++Pass)
    {
        for (int32 Index = 0; Index < Rules.Num(); ++Index)
        {
            const FHunterActionRule& Rule = Rules[Index];
            const bool bHeldChord = Rule.bUseHeldInput && Rule.Input == EHunterCombatInput::PrimarySecondary;
            if ((Pass == 0) != bHeldChord ||
                (Request && Request->Input == EHunterCombatInput::PrimarySecondary && !bHeldChord))
            {
                continue;
            }
            if (!IsActionAvailable(Rule.ActionName))
            {
                continue;
            }
            if (!Rule.bUseHeldInput)
            {
                if (Request && MatchesActionInput(Rule, *Request))
                {
                    const FName NextAction = Rule.ActionName;
                    ClearComboHold();
                    return PlayAction(NextAction, NextReason, Request->Input);
                }
                continue;
            }
            if (!HeldRequest.HeldInputs.Contains(Rule.Input) ||
                !MatchesActionConditions(Rule, HeldRequest) ||
                !FMath::IsFinite(Rule.RequiredHoldTime) || Rule.RequiredHoldTime < 0.f)
            {
                continue;
            }
            const double Now = GetWorld()->GetTimeSeconds();
            if (PendingHeldRuleIndex != Index)
            {
                ClearComboHold();
                PendingHeldRuleIndex = Index;
                ComboHoldStartTime = Now;
            }
            double RemainingTime = Rule.RequiredHoldTime - (Now - ComboHoldStartTime);
            // 窗口打开时已按住的单键，也给第二个键保留组合识别时间。
            if (!Request && CurrentWeapon && CurrentWeapon->bEnablePrimarySecondaryChord &&
                (Rule.Input == EHunterCombatInput::Primary || Rule.Input == EHunterCombatInput::Secondary) &&
                FMath::IsFinite(CurrentWeapon->ChordGraceTime) && CurrentWeapon->ChordGraceTime > 0.f)
            {
                RemainingTime = FMath::Max(RemainingTime,
                    static_cast<double>(CurrentWeapon->ChordGraceTime) - GetCombatInputHeldTime(Rule.Input));
            }
            if (RemainingTime <= 0.0)
            {
                const FName NextAction = Rule.ActionName;
                const bool bConsumeChord = Rule.Input == EHunterCombatInput::PrimarySecondary;
                ClearComboHold();
                const bool bStarted = PlayAction(NextAction, NextReason, Rule.Input);
                if (bStarted && bConsumeChord)
                {
                    ChordConsumedInputs.Add(EHunterCombatInput::Primary);
                    ChordConsumedInputs.Add(EHunterCombatInput::Secondary);
                }
                return bStarted;
            }
            // 第一条符合条件的保持规则占用本次判定，不让后面的规则抢先执行。
            FTimerDelegate Delegate;
            Delegate.BindUObject(this, &AHunterCharacter::HandleComboHoldElapsed, ActiveMontageInstanceId);
            GetWorldTimerManager().SetTimer(ComboHoldTimer, Delegate, static_cast<float>(RemainingTime), false);
            return true;
        }
    }
    ClearComboHold();
    return false;
}

bool AHunterCharacter::BeginCharge(int32 MontageInstanceId)
{
    if (!IsCurrentActionInstance(MontageInstanceId) || bActionEnding || !ActiveAction.ChargeSettings.bEnabled || bCharging)
    {
        return false;
    }
    return StartChargeTiming();
}

bool AHunterCharacter::StartChargeTiming()
{
    const FHunterChargeSettings& Settings = ActiveAction.ChargeSettings;
    if (Settings.HoldInput == EHunterCombatInput::Aim || Settings.HoldInput == EHunterCombatInput::PrimarySecondary)
    {
        UE_LOG(LogTemp, Warning, TEXT("Charge action %s must use a single attack input as HoldInput, not Aim or PrimarySecondary."), *ActiveActionName.ToString());
        StopAction();
        return false;
    }
    const bool bAutoRelease =
    Settings.Evaluation == EHunterChargeEvaluation::ElapsedTime &&
    Settings.LimitBehavior == EHunterChargeLimitBehavior::AutoRelease;

    // 自动释放需要有效的期限和目标动作。
    if (bAutoRelease && (!FMath::IsFinite(Settings.AutoReleaseTime) || Settings.AutoReleaseTime <= 0.f || Settings.AutoReleaseAction.IsNone()))
    {
        StopAction();
        return false;
    }
    
    const float ChargeRate = Settings.StaminaCostPerSecond;
    if (!FMath::IsFinite(ChargeRate) || ChargeRate < 0.f || (ChargeRate > 0.f && AttributeSet->GetStamina() <= 0.f))
    {
        StopAction();
        return false;
    }
    ClearComboInput();
    bCharging = true;
    // 持弓姿势的派生仅查本行 InputRules；普通蒙太奇仍由通知控制窗口。
    bComboInputOpen = ActiveAction.Playback == EHunterActionPlayback::HeldBowCharge;
    bChargeSuccessWindowOpen = false;
    ChargeStartTime = GetWorld()->GetTimeSeconds();
    if (CurrentWeaponLogic)
    {
        CurrentWeaponLogic->UpdateChargeProgress(ActiveAction, 0.0);
    }
    // 在准备动作期间已松开：按零有效蓄力时间处理。
    if (!IsCombatInputHeld(Settings.HoldInput))
    {
        ReleaseCharge(ChargeStartTime);
        return true;
    }
    if (bAutoRelease)
    {
        GetWorldTimerManager().SetTimer(ChargeAutoReleaseTimer,this, &AHunterCharacter::HandleChargeAutoRelease, Settings.AutoReleaseTime, false);
    }
    return true;
}

double AHunterCharacter::GetChargeDuration(double EvaluationTime) const
{
    if (!bCharging)
    {
        return 0.0;
    }
    double Duration = FMath::Max(0.0, EvaluationTime - ChargeStartTime);
    const FHunterChargeSettings& Settings = ActiveAction.ChargeSettings;
    if (Settings.Evaluation == EHunterChargeEvaluation::ElapsedTime
        && Settings.LimitBehavior == EHunterChargeLimitBehavior::AutoRelease)
    {
        Duration = FMath::Min(Duration,static_cast<double>(Settings.AutoReleaseTime));
    }
    return Duration;
}

FName AHunterCharacter::FindChargeReleaseAction(double ChargeDuration) const
{
    if (!ActiveAction.BowShot.FullChargeRelease.IsNone())
    {
        const auto* Bow = Cast<UBowWeaponComponent>(CurrentWeaponLogic);
        if (Bow && Bow->IsFullChargeAt(ActiveAction, ChargeDuration))
            return ActiveAction.BowShot.FullChargeRelease;
    }
    for (const FHunterChargeReleaseRule& Rule : ActiveAction.ChargeSettings.ReleaseRules)
    {
        if (Rule.ActionName.IsNone())
        {
            continue;
        }
        if (ChargeDuration < Rule.MinChargeTime)
        {
            continue;
        }
        if (Rule.MaxChargeTime > 0.f && ChargeDuration >= Rule.MaxChargeTime)
        {
            continue;
        }
        return Rule.ActionName;
    }
    return NAME_None;
}

void AHunterCharacter::ClearCharge()
{
    const bool bWasCharging = bCharging;
    GetWorldTimerManager().ClearTimer(ChargeAutoReleaseTimer);
    bCharging = false;
    bChargeSuccessWindowOpen = false;
    ChargeStartTime = 0.0;
    if (bWasCharging && CurrentWeaponLogic)
    {
        CurrentWeaponLogic->OnChargeEnded();
    }
}
void AHunterCharacter::CommitChargeAction(FName ActionName, double ChargeDuration)
{
    if (!bCharging)
    {
        return;
    }
    // 释放结果必须是实际释放动作，不能再次进入蓄力，
    // 否则已松手时可能在配置形成的循环中不断递归切招。
    const UDataTable* ActionTable = CurrentWeapon ? CurrentWeapon->ActionTable.Get() : nullptr;
    const FHunterActionRow* ReleaseAction = ActionTable && !ActionName.IsNone()
        ? ActionTable->FindRow<FHunterActionRow>(ActionName, TEXT("Hunter charge release"))
        : nullptr;
    if (ReleaseAction && ReleaseAction->ChargeSettings.bEnabled)
    {
        UE_LOG(LogTemp, Warning, TEXT("Charge release action %s must not enable charging."), *ActionName.ToString());
        StopAction();
        return;
    }
    if (ActionName.IsNone() || !PlayAction(ActionName, EActionStartReason::FollowUp, ActiveAction.ChargeSettings.HoldInput, ChargeDuration))
    {
        StopAction();
    }
}

void AHunterCharacter::ReleaseCharge(double EventTime)
{
    if (!bCharging)
    {
        return;
    }
    const FHunterChargeSettings& Settings = ActiveAction.ChargeSettings;
    if (Settings.Evaluation == EHunterChargeEvaluation::AnimationWindow)
    {
        const FName ReleaseAction = bChargeSuccessWindowOpen
            ? Settings.SuccessReleaseAction
            : Settings.EarlyReleaseAction;
        CommitChargeAction(ReleaseAction,GetChargeDuration(EventTime));
        return;
    }
    const double Duration = GetChargeDuration(EventTime);
    const bool bTimedOut = Settings.LimitBehavior == EHunterChargeLimitBehavior::AutoRelease 
    && Duration >= Settings.AutoReleaseTime;
    const FName ReleaseAction = bTimedOut
        ? Settings.AutoReleaseAction
        : FindChargeReleaseAction(Duration);
    const double EffectiveDuration = bTimedOut
    ? static_cast<double>(Settings.AutoReleaseTime)
    : Duration;
    CommitChargeAction(ReleaseAction, EffectiveDuration);
}

void AHunterCharacter::HandleChargeAutoRelease()
{
    if (!bCharging)
    {
        return;
    }
    const FName ReleaseAction = ActiveAction.ChargeSettings.AutoReleaseAction;
    const double Duration = ActiveAction.ChargeSettings.AutoReleaseTime;
    CommitChargeAction(ReleaseAction, Duration);
}

void AHunterCharacter::InitializeWeaponLogic()
{
    if (CurrentWeaponLogic)
    {
        return;
    }
    if (!CurrentWeapon || !CurrentWeapon->WeaponLogicClass)
    {
        return;
    }
    UClass* LogicClass = CurrentWeapon->WeaponLogicClass.Get();
    if (LogicClass->HasAnyClassFlags(CLASS_Abstract))
    {
        return;
    }
    CurrentWeaponLogic = NewObject<UHunterWeaponComponent>(this, LogicClass);
    AddInstanceComponent(CurrentWeaponLogic.Get());
    CurrentWeaponLogic->RegisterComponent();
}

bool AHunterCharacter::HandleWeaponActionEvent(FName EventName, int32 MontageInstanceId)
{
    if (!IsCurrentActionInstance(MontageInstanceId) || bActionEnding || bActionBlocked || EventName.IsNone())
    {
        return false;
    }
    if (EventName == FName(TEXT("猎人.事件.伤口追击")) && !ActiveAction.WoundFollowUpAction.IsNone())
    {
        if (bWoundFollowUpQueued)
        {
            bWoundFollowUpQueued = false;
            const FName NextAction = ActiveAction.WoundFollowUpAction;
            PlayAction(NextAction, EActionStartReason::FollowUp, HeldActionInput);
        }
        return true;
    }
    if (EventName == FName(TEXT("Hunter.DrawWeapon")) || EventName == FName(TEXT("Hunter.SheatheWeapon")))
    {
        const bool bDraw = EventName == FName(TEXT("Hunter.DrawWeapon"));
        const FName ExpectedAction = CurrentWeapon
            ? (bDraw ? CurrentWeapon->DrawActionName : CurrentWeapon->SheatheActionName) : NAME_None;
        if (ExpectedAction.IsNone() || ActiveActionName != ExpectedAction)
        {
            return false;
        }
        if (!bDraw)
        {
            if (UChargeBladeWeaponComponent* Blade = Cast<UChargeBladeWeaponComponent>(CurrentWeaponLogic))
                Blade->HandleActionEvent(TEXT("盾斧.事件.切换剑盾"));
        }
        if (!bDraw) RefreshChargeBladePose();
        WeaponCarryState = bDraw ? EHunterWeaponCarryState::Drawn : EHunterWeaponCarryState::Sheathed;
        BlendChargeBladeAttachments(true);
        RefreshBowAttachments();
        UpdateAimTarget();
        if (bDraw)
        {
            SetSprintRequested(false);
        }
        else
        {
            RefreshMovementSpeed();
        }
        RefreshFacingMode();
        RefreshAttackAimTarget();
        return true;
    }
    if (IsCarryAction(ActiveActionName) || !CurrentWeaponLogic)
    {
        return false;
    }
    if (EventName == FName(TEXT("盾斧.事件.举盾就绪")))
    {
        if (!CurrentWeaponLogic->IsA<UChargeBladeWeaponComponent>() || !CanContinueHeldShield() ||
            ActiveShieldGuardWindows.IsEmpty() || ActiveShieldGuardWindows.FindKey(true))
        {
            return false;
        }
        EnterHeldGuardPose(0.10f);
        return true;
    }
    const UChargeBladeWeaponComponent* Blade = Cast<UChargeBladeWeaponComponent>(CurrentWeaponLogic);
    const EChargeBladeForm Before = Blade ? Blade->GetWeaponForm() : EChargeBladeForm::SwordAndShield;
    const bool bHandled = CurrentWeaponLogic->HandleActionEvent(EventName);
    if (Blade && Before != Blade->GetWeaponForm())
    {
        RefreshMovementSpeed();
        BlendChargeBladeAttachments(false);
        bMechanismMoving = true;
        UpdateChargeBladeMechanism(0.f);
    }
    if (bHandled)
    {
        RefreshShieldGuardCollision();
    }
    return bHandled;
}

void AHunterCharacter::BeginChargeSuccessWindow(int32 MontageInstanceId)
{
    if (!IsCurrentActionInstance(MontageInstanceId) || bActionEnding || !bCharging || 
    ActiveAction.ChargeSettings.Evaluation !=EHunterChargeEvaluation::AnimationWindow)
    {
        return;
    }
    bChargeSuccessWindowOpen = true;
}
void AHunterCharacter::EndChargeSuccessWindow(int32 MontageInstanceId, bool bReachedEnd)
{
    if (!IsCurrentActionInstance(MontageInstanceId) ||!bCharging ||
    ActiveAction.ChargeSettings.Evaluation != EHunterChargeEvaluation::AnimationWindow)
    {
        return;
    }
    const bool bWasOpen = bChargeSuccessWindowOpen;
    bChargeSuccessWindowOpen = false;
    if (!bReachedEnd || bActionEnding)
    {
        ClearCharge();
        return;
    }
    if (!bWasOpen)
    {
        return;
    }
    const FName TimeoutAction = ActiveAction.ChargeSettings.TimeoutReleaseAction;
    CommitChargeAction(TimeoutAction, GetChargeDuration(GetWorld()->GetTimeSeconds()));
}

void AHunterCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!PowerClashPhase.IsNone()) UpdatePowerClash();
    if (BowHandoffAlpha < 1.f)
    {
        BowHandoffAlpha = FMath::Min(1.f, BowHandoffAlpha + DeltaSeconds / HandoffDuration);
        FTransform Relative;
        Relative.Blend(BowHandoffStart, BowHandoffTarget, FMath::SmoothStep(0.f, 1.f, BowHandoffAlpha));
        BowMesh->SetRelativeLocationAndRotation(Relative.GetLocation(), Relative.GetRotation());
    }
    if (ShieldHandoffAlpha < 1.f)
    {
        ShieldHandoffAlpha = FMath::Min(1.f, ShieldHandoffAlpha + DeltaSeconds / HandoffDuration);
        FTransform Relative;
        const float Weight = FMath::SmoothStep(0.f, 1.f, ShieldHandoffAlpha);
        Relative.Blend(SwordHandoffStart, SwordHandoffTarget, Weight);
        WeaponMesh->SetRelativeTransform(Relative);
        Relative.Blend(ShieldHandoffStart, ShieldHandoffTarget, Weight);
        ShieldMesh->SetRelativeTransform(Relative);
    }
    if (bMechanismMoving) UpdateChargeBladeMechanism(DeltaSeconds);
    if (const auto* Blade = Cast<UChargeBladeWeaponComponent>(CurrentWeaponLogic))
    {
        const bool bSpinDuringSwing = bActionPlaying && !bActionEnding && ShieldMesh->GetAttachParent() == WeaponMesh
            && (ActiveAction.bSpinAxeBladeDuringAction || (AttackTrace->IsWindowOpen() && Blade->CanSawOnContact(ActiveAction)));
        CastChecked<UChargeBladeShieldMesh>(ShieldMesh)->SetSawSwingActive(bSpinDuringSwing);
    }
    UpdateDownRecovery(DeltaSeconds);
    UpdateStamina(DeltaSeconds);
    const APlayerController* PlayerController = Cast<APlayerController>(GetController());
    if (CameraFadeAmount > 0.f && (!PlayerController || !PlayerController->IsLocalController() || PlayerController->GetViewTarget() != this))
    {
        ApplyCameraFade(0.f);
    }
    UpdateAimCamera(DeltaSeconds);
    UpdateAimTarget();
    UpdateRunPivot();
    RefreshFacingMode();
    UpdateAimFacing(DeltaSeconds);
    if (bActionPlaying && ActiveAction.Playback == EHunterActionPlayback::HeldShield)
    {
        // 抬盾期间禁派生；举稳后只允许本招窗口 0 配置的派生。
        const bool bGuardReady = GetWeaponPose() == EHunterWeaponPose::Guarding;
        if (bGuardReady && !bComboInputOpen)
        {
            bComboInputOpen = true;
            UpdateComboInput();
        }
        RefreshShieldGuardCollision();
    }
    if (bCharging && CurrentWeaponLogic)
    {
        CurrentWeaponLogic->UpdateChargeProgress(ActiveAction, GetChargeDuration(GetWorld()->GetTimeSeconds()));
    }
}

void AHunterCharacter::UpdateAimTarget()
{
    bHasAimTarget = false;
    if (!IsLocallyControlled() || !IsAimRequested()) return;
    bHasAimTarget = TryGetAimTargetPoint(CurrentWeapon->AimTraceDistance, CurrentAimTargetPoint);
}

bool AHunterCharacter::GetCurrentAimTargetPoint(FVector& OutTargetPoint) const
{
    if (!IsAimRequested() || !bHasAimTarget) return false;
    OutTargetPoint = CurrentAimTargetPoint;
    return true;
}

bool AHunterCharacter::GetAimFacingTarget(FVector& OutTargetPoint) const
{
    if (!Controller || !CurrentWeapon || bActionBlocked || WeaponCarryState != EHunterWeaponCarryState::Drawn)
        return false;
    if (bActionPlaying && (IsCarryAction(ActiveActionName) ||
        (ActiveAction.Playback == EHunterActionPlayback::Montage && !ActiveAction.bAllowAimRotation))) return false;
    if (IsAimRequested()) return GetCurrentAimTargetPoint(OutTargetPoint);
    return bActionPlaying && CurrentWeaponLogic && CurrentWeaponLogic->GetActionAimTarget(OutTargetPoint);
}

void AHunterCharacter::UpdateAimFacing(float DeltaSeconds)
{
    // 持弓自由移动和持续拉弓没有招式窗口，沿用普通瞄准转身。
    if (!CurrentWeapon || CurrentWeapon->WeaponType != EHunterWeaponType::Ranged ||
        (bActionPlaying && ActiveAction.Playback == EHunterActionPlayback::Montage)) return;
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    FVector Target;
    if (Movement->HasRootMotionSources() || !GetAimFacingTarget(Target)) return;
    const FVector Direction = Target - GetActorLocation();
    if (Direction.SizeSquared2D() <= UE_SMALL_NUMBER) return;
    const float MaxStep = Movement->RotationRate.Yaw < 0.f ? 360.f : Movement->RotationRate.Yaw * DeltaSeconds;
    FRotator Facing = GetActorRotation();
    Facing.Yaw = FMath::FixedTurn(Facing.Yaw, Direction.Rotation().Yaw, MaxStep);
    Movement->MoveUpdatedComponent(FVector::ZeroVector, Facing, true);
}

void AHunterCharacter::UpdateAimCamera(float DeltaSeconds)
{
    if (!IsLocallyControlled()) return;
    // 近战集中不改变镜头构图；远程才切换到肩侧视角。
    const bool bRangedAim = IsAimRequested() && CurrentWeapon->WeaponType == EHunterWeaponType::Ranged;
    const float ArmLength = bRangedAim ? CurrentWeapon->AimArmLength : DefaultCameraArmLength;
    const float FieldOfView = bRangedAim ? CurrentWeapon->AimFieldOfView : DefaultCameraFieldOfView;
    const FVector SocketOffset = DefaultCameraSocketOffset + (bRangedAim ? CurrentWeapon->AimSocketOffset : FVector::ZeroVector);
    const float Speed = CurrentWeapon ? FMath::Max(0.1f, CurrentWeapon->AimCameraInterpSpeed) : 10.f;
    CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, ArmLength, DeltaSeconds, Speed);
    CameraBoom->SocketOffset = FMath::VInterpTo(CameraBoom->SocketOffset, SocketOffset, DeltaSeconds, Speed);
    FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, FieldOfView, DeltaSeconds, Speed));
}

void AHunterCharacter::RefreshFacingMode()
{
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    const bool bMovementAllowed = CanUseMovementInput();
    const bool bFocusMovement = IsAimRequested();
    const bool bGuarding = GetWeaponPose() == EHunterWeaponPose::Guarding;
    FVector TargetPoint;
    const bool bFollowAim = GetAimFacingTarget(TargetPoint);
    // 持近战武器自由集中时，移动组件按镜头的水平朝向转身，侧移/后退输入只产生位移。
    Movement->bUseControllerDesiredRotation = bFocusMovement && CurrentWeapon->WeaponType == EHunterWeaponType::Melee
        && (!bActionPlaying || bGuarding) && bMovementAllowed && Movement->IsMovingOnGround();
    // 持稳盾时保持正面，用移动输入绕行；集中时还能用镜头改变正面。
    // 已有动作瞄准目标时，由对应的朝向逻辑负责。
    Movement->bOrientRotationToMovement = bMovementAllowed && !bGuarding && !bFocusMovement && !bFollowAim && !bRunPivotActive;
    Movement->bAllowPhysicsRotationDuringAnimRootMotion = false;
}

bool AHunterCharacter::CanUseWaistAim() const
{
    FVector TargetPoint;
    return CurrentWeapon && CurrentWeapon->WeaponType == EHunterWeaponType::Ranged
        && CurrentWeapon->bUseWaistAim && GetAimFacingTarget(TargetPoint);
}

void AHunterCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    Super::CalcCamera(DeltaTime, OutResult);
    // 使用相机最终输出位置，避免拿碰撞缩臂之前的期望位置计算淡化。
    if (IsLocallyControlled())
    {
        UpdatePowerClashCamera(DeltaTime, OutResult);
        UpdateCameraFade(DeltaTime, OutResult.Location);
    }
}

void AHunterCharacter::UpdateCameraFade(float DeltaSeconds, const FVector& CameraLocation)
{
    if (!bEnableCameraFade || CameraFadeDataIndex < 0
        || CameraFadeFarDistance <= CameraFadeNearDistance)
    {
        ApplyCameraFade(0.f);
        return;
    }
    // 以身体胶囊表面作为近距离参考，俯视、仰视及墙角缩臂都能统一处理。
    const UCapsuleComponent* Capsule = GetCapsuleComponent();
    const float Radius = Capsule->GetScaledCapsuleRadius();
    const float SegmentHalfLength = FMath::Max(0.f, Capsule->GetScaledCapsuleHalfHeight() - Radius);
    const FVector Center = Capsule->GetComponentLocation();
    const FVector Up = Capsule->GetUpVector();
    const float AlongAxis = FMath::Clamp(FVector::DotProduct(CameraLocation - Center, Up), -SegmentHalfLength, SegmentHalfLength);
    const FVector ClosestCenter = Center + Up * AlongAxis;
    const float SurfaceDistance = FMath::Max(0.f, FVector::Distance(CameraLocation, ClosestCenter) - Radius);
    const float TargetFade = 1.f - FMath::Clamp((SurfaceDistance - CameraFadeNearDistance) / (CameraFadeFarDistance - CameraFadeNearDistance), 0.f, 1.f);
    ApplyCameraFade(FMath::FInterpTo(CameraFadeAmount, TargetFade, DeltaSeconds, CameraFadeInterpSpeed));
}

void AHunterCharacter::ApplyCameraFade(float Amount)
{
    CameraFadeAmount = FMath::Clamp(Amount, 0.f, 1.f);
    if (CameraFadeDataIndex < 0) return;
    TInlineComponentArray<UMeshComponent*> Meshes;
    GetComponents(Meshes);
    for (UMeshComponent* PartMesh : Meshes)
    {
        // 包含人物、武器和射前持箭组件，不会修改独立飞行箭Actor。
        PartMesh->SetCustomPrimitiveDataFloat(CameraFadeDataIndex, CameraFadeAmount);
    }
}

void AHunterCharacter::RefreshAttackAimTarget()
{
    static const FName TargetName(TEXT("HunterAttackFacing"));
    if (!bActionPlaying || ActiveAction.Playback != EHunterActionPlayback::Montage ||
        IsCarryAction(ActiveActionName) || !ActiveAction.bAllowAimRotation
        || (ActiveAction.bFollowAirborneRootMotion && ActiveAction.DirectionalMotion && ActiveAction.BowShot.bEnabled))
    {
        MotionWarping->RemoveWarpTarget(TargetName);
        return;
    }
    // 缺少目标会让 UE 禁用本次窗口。暂停扭曲可保留原始根运动，并支持中途按下、松开再按。
    FMotionWarpingTarget WarpTarget(TargetName, GetActorTransform());
    WarpTarget.bWarpingPaused = true;
    FVector TargetPoint;
    const auto* Movement = CastChecked<UHunterMovementComponent>(GetCharacterMovement());
    if (Movement->GetWoundApproachTarget(TargetPoint) || GetCurrentAimTargetPoint(TargetPoint))
    {
        const FVector Direction = TargetPoint - GetActorLocation();
        if (Direction.SizeSquared2D() > UE_SMALL_NUMBER)
        {
            WarpTarget.Rotation = FRotator(0.f, Direction.Rotation().Yaw, 0.f);
            WarpTarget.bWarpingPaused = false;
        }
    }
    MotionWarping->AddOrUpdateWarpTarget(WarpTarget);
}

void AHunterCharacter::HandleMotionWarpingPreUpdate(UMotionWarpingComponent* MotionWarpingComp)
{
    RefreshAttackAimTarget();
}

void AHunterCharacter::ApplyInPlaceActionWarp(const FAnimMontageInstance& Instance, float DeltaSeconds)
{
    // 原地蒙太奇不会进入 CharacterMovement 的根运动回调。让同一个扭曲窗口处理零位移。
    UMotionWarpingBaseAdapter* Adapter = MotionWarping->GetOwnerAdapter();
    if (!Adapter || !Adapter->WarpLocalRootMotionDelegate.IsBound() || !ActiveAction.bAllowAimRotation ||
        IsCarryAction(ActiveActionName) || ActiveAction.Playback != EHunterActionPlayback::Montage) return;

    FMotionWarpingUpdateContext Context;
    Context.Animation = Instance.Montage;
    Context.PreviousPosition = Instance.GetPreviousPosition();
    Context.CurrentPosition = Instance.GetPosition();
    Context.PlayRate = Instance.GetPlayRate() * Instance.Montage->RateScale;
    Context.Weight = Instance.GetWeight();
    Context.DeltaSeconds = DeltaSeconds;
    const FTransform LocalDelta = Adapter->WarpLocalRootMotionDelegate.Execute(FTransform::Identity, DeltaSeconds, &Context);
    if (!LocalDelta.GetRotation().IsIdentity())
    {
        const FQuat WorldDelta = GetMesh()->ConvertLocalRootMotionToWorld(LocalDelta).GetRotation();
        GetCharacterMovement()->MoveUpdatedComponent(FVector::ZeroVector, WorldDelta * GetActorQuat(), true);
    }
}

bool AHunterCharacter::IsActionAvailable(FName ActionName) const
{
    if (bActionBlocked || !CurrentWeapon || ActionName.IsNone())
    {
        return false;
    }
    const UDataTable* ActionTable = CurrentWeapon->ActionTable.Get();
    if (!ActionTable || ActionTable->GetRowStruct() != FHunterActionRow::StaticStruct())
    {
        return false;
    }
    const FHunterActionRow* Action = ActionTable->FindRow<FHunterActionRow>(ActionName, TEXT("Hunter action requirements"));

    if (!Action || Action->Playback == EHunterActionPlayback::GuardRecoil || Action->EvadeStyle == EHunterEvadeStyle::PerfectEvade)
    {
        return false;
    }

    if (bActionPlaying && ActiveAction.Playback == EHunterActionPlayback::GuardRecoil &&
        (Action->Playback != EHunterActionPlayback::Montage || IsCarryAction(ActionName)))
    {
        return false;
    }

    return CanStartActionRow(ActionName, *Action);
}

bool AHunterCharacter::CanStartActionRow(FName ActionName, const FHunterActionRow& Row) const
{
    if (!MeetsCarryRequirement(ActionName, Row) || !FMath::IsFinite(Row.Damage) || Row.Damage < 0.f)
    {
        return false;
    }
    const bool bUsesMontage =
    Row.Playback == EHunterActionPlayback::Montage ||
    Row.Playback == EHunterActionPlayback::HeldShield ||
    Row.Playback == EHunterActionPlayback::GuardRecoil;
    if (bUsesMontage && (!Row.Montage || !FMath::IsFinite(Row.PlayRate) || Row.PlayRate <= 0.f))
    {
        return false;
    }
    if (Row.EvadeStyle != EHunterEvadeStyle::None)
    {
        if (Row.Playback != EHunterActionPlayback::Montage ||
            Row.ChargeSettings.bEnabled || IsCarryAction(ActionName) ||
            Row.BowShot.bEnabled || Row.BowShot.bPrepareArrow)
        {
            return false;
        }

        const bool bPaysEvadeCost = Row.EvadeStyle == EHunterEvadeStyle::Roll || Row.EvadeStyle == EHunterEvadeStyle::Sidestep;

        if (bPaysEvadeCost && (!FMath::IsFinite(Row.EvadeStaminaCost) || Row.EvadeStaminaCost < 0.f || AttributeSet->GetStamina() < Row.EvadeStaminaCost))
        {
            return false;
        }
    }
    if (Row.Playback == EHunterActionPlayback::HeldShield)
    {
        if (!CurrentWeaponLogic || IsCarryAction(ActionName) || Row.ChargeSettings.bEnabled ||  !IsCombatInputHeld(EHunterCombatInput::WeaponSpecial))
        {
            return false;
        }
    }
    else if (Row.Playback == EHunterActionPlayback::HeldBowCharge)
    {
        if (!CurrentWeaponLogic || IsCarryAction(ActionName) ||
            !Row.ChargeSettings.bEnabled ||
            Row.ChargeSettings.Evaluation != EHunterChargeEvaluation::ElapsedTime ||
            Row.ChargeSettings.HoldInput == EHunterCombatInput::Aim ||
            Row.ChargeSettings.HoldInput == EHunterCombatInput::PrimarySecondary)
        {
            return false;
        }
    }
    if (!CurrentWeaponLogic)
    {
        return Row.RequiredWeaponStates.IsEmpty() && Row.BlockedWeaponStates.IsEmpty() &&
            (Row.AllowedStartPoses.IsEmpty() || Row.AllowedStartPoses.Contains(EHunterWeaponPose::Normal));
    }
    return CurrentWeaponLogic->CanExecuteAction(Row);
}

EHunterWeaponPose AHunterCharacter::GetWeaponPose() const
{
    return CurrentWeaponLogic && GetWeaponCarryState() == EHunterWeaponCarryState::Drawn &&
        !bActionBlocked && !bEndingPlay ? CurrentWeaponLogic->GetWeaponPose() : EHunterWeaponPose::Normal;
}

const FChargeBladeFormVisuals* AHunterCharacter::GetChargeBladeFormVisuals() const
{
    const auto* Blade = Cast<UChargeBladeWeaponComponent>(CurrentWeaponLogic);
    return Blade && CurrentWeapon ? CurrentWeapon->ChargeBladeFormVisuals.Find(Blade->GetWeaponForm()) : nullptr;
}

UAnimSequence* AHunterCharacter::GetStationaryFocusTransition(bool bEnteringFocus) const
{
    const auto* Form = GetChargeBladeFormVisuals();
    return Form ? (bEnteringFocus ? Form->FocusEnter.Get() : Form->FocusExit.Get()) : nullptr;
}

UAnimSequence* AHunterCharacter::GetStationaryFocusTurn(bool bTurningRight, float& OutCycleDegrees) const
{
    const auto* Form = GetChargeBladeFormVisuals();
    OutCycleDegrees = Form ? Form->FocusTurnCycleDegrees : 0.f;
    return Form ? (bTurningRight ? Form->FocusTurnRight.Get() : Form->FocusTurnLeft.Get()) : nullptr;
}

FHunterLocomotionSet AHunterCharacter::GetLocomotionSet(EHunterWeaponPose Pose, bool bFocus) const
{
    if (GetWeaponCarryState() == EHunterWeaponCarryState::Sheathed) return SheathedLocomotion;

    FHunterLocomotionSet Result;
    if (const FHunterLocomotionSet* Base = CurrentWeapon->LocomotionByPose.Find(Pose))
    {
        Result = *Base;
    }
    const FChargeBladeFormVisuals* FormVisuals = nullptr;
    if (Pose == EHunterWeaponPose::Normal)
    {
        FormVisuals = GetChargeBladeFormVisuals();
        if (FormVisuals)
        {
            if (FormVisuals->bOverrideLocomotion) Result = FormVisuals->HunterLocomotion;
            if (FormVisuals->HunterIdle) Result.Idle = FormVisuals->HunterIdle;
        }
    }
    if (bFocus)
    {
        if (const FHunterLocomotionSet* Focus = CurrentWeapon->FocusLocomotionByPose.Find(Pose))
        {
            if (Focus->Idle) Result.Idle = Focus->Idle;
            if (Focus->Movement) Result.Movement = Focus->Movement;
            if (Focus->ForwardStart) Result.ForwardStart = Focus->ForwardStart;
            if (Focus->LeftStart) Result.LeftStart = Focus->LeftStart;
            if (Focus->RightStart) Result.RightStart = Focus->RightStart;
            if (Focus->BackwardStart) Result.BackwardStart = Focus->BackwardStart;
            if (Focus->Stop) Result.Stop = Focus->Stop;
        }
        if (FormVisuals)
        {
            if (FormVisuals->FocusIdle) Result.Idle = FormVisuals->FocusIdle;
            if (FormVisuals->FocusMovement) Result.Movement = FormVisuals->FocusMovement;
        }
    }
    return Result;
}


void AHunterCharacter::PlayAxeSawContact(UChargeBladeWeaponComponent& Blade, const FHitResult& Hit, const FHunterActionRow& Action, bool bLastTooth)
{
    if (ShieldMesh->GetAttachParent() != WeaponMesh) return;
    CastChecked<UChargeBladeShieldMesh>(ShieldMesh)->PulseSaw(Action.AxeSawInterval);
    Blade.PlaySawContactFeedback(Hit);
    // 最后一齿只留一个收尾顿点，下一拍就继续上捞。
    const float Duration = bLastTooth ? FMath::Min(Action.AxeSawHitSlowDuration, .03f) : Action.AxeSawHitSlowDuration;
    ApplyAttackHitSlow(Action.AxeSawHitSlowScale, Duration);
}

void AHunterCharacter::ApplyAttackHitSlow(float Scale, float Duration)
{
    if (!bActionPlaying || bActionEnding || ActiveMontageInstanceId == INDEX_NONE ||
        !FMath::IsFinite(Scale) || Scale <= 0.f || Scale >= 1.f ||
        !FMath::IsFinite(Duration) || Duration <= 0.f)
    {
        return;
    }
    HitSlowMontageInstanceId = ActiveMontageInstanceId;
    HitSlowScale = Scale;
    RefreshActionPlayRates();
    GetWorldTimerManager().SetTimer(AttackHitSlowTimer, this,
        &AHunterCharacter::ClearAttackHitSlow, Duration, false);
}

void AHunterCharacter::ClearAttackHitSlow()
{
    GetWorldTimerManager().ClearTimer(AttackHitSlowTimer);
    const int32 PreviousId = HitSlowMontageInstanceId;
    HitSlowMontageInstanceId = INDEX_NONE;
    HitSlowScale = 1.f;
    if (PreviousId != INDEX_NONE && PreviousId == ActiveMontageInstanceId)
    {
        RefreshActionPlayRates();
    }
}

bool AHunterCharacter::EquipWeapon(UHunterWeaponDefinition* Weapon)
{
    if (!Weapon || Weapon == CurrentWeapon || !Weapon->ActionTable || !Weapon->WeaponLogicClass ||
        Weapon->WeaponLogicClass->HasAnyClassFlags(CLASS_Abstract) || bDead || bEndingPlay ||
        bActionBlocked || bActionPlaying || !GetCharacterMovement()->IsMovingOnGround()) return false;

    ClearComboInput();
    ClearDefenseWindows();
    AttackTrace->ClearAttack();
    CombatInputStates.Reset();
    ChordConsumedInputs.Reset();
    if (CurrentWeaponLogic)
    {
        CurrentWeaponLogic->DestroyComponent();
        CurrentWeaponLogic = nullptr;
    }
    CurrentWeapon = Weapon;
    GuardedOpponent.Reset();
    ClashGuardPoints = 0;
    ClashCounterDeadline = -1.;
    BowHandoffAlpha = 1.f;
    WeaponCarryState = EHunterWeaponCarryState::Sheathed;
    ShieldHandoffAlpha = 1.f;
    bMechanismMoving = false;
    InitializeWeaponLogic();
    RefreshWeaponVisuals();
    RefreshShieldGuardCollision();
    UpdateAimTarget();
    RefreshMovementSpeed();
    RefreshFacingMode();
    return true;
}

void AHunterCharacter::RefreshWeaponVisuals()
{
    const bool bRanged = CurrentWeapon && CurrentWeapon->WeaponType == EHunterWeaponType::Ranged;
    const bool bMelee = CurrentWeapon && !bRanged;
    WeaponMesh->SetVisibility(bMelee);
    ShieldMesh->SetVisibility(bMelee);
    BowMesh->SetVisibility(bRanged);
    QuiverMesh->SetVisibility(bRanged);
    if (bRanged)
    {
        CastChecked<UChargeBladeShieldMesh>(ShieldMesh)->StopSaw();
        BowMesh->SetSkeletalMesh(CurrentWeapon->PrimaryModel);
        QuiverMesh->SetSkeletalMesh(CurrentWeapon->SecondaryModel);
        RefreshBowAttachments();
    }
    else if (bMelee)
    {
        // Older melee definitions can still supply the models on the character blueprint.
        if (CurrentWeapon->PrimaryModel) WeaponMesh->SetSkeletalMesh(CurrentWeapon->PrimaryModel);
        if (CurrentWeapon->SecondaryModel) ShieldMesh->SetSkeletalMesh(CurrentWeapon->SecondaryModel);
        RefreshChargeBladeAttachments();
        RefreshChargeBladePose();
    }
}

void AHunterCharacter::RefreshBowAttachments()
{
    if (!CurrentWeapon || CurrentWeapon->WeaponType != EHunterWeaponType::Ranged) return;
    // 逻辑角色或尚未装配模型的角色没有可查询的手部、背部挂点。
    if (!GetMesh() || !GetMesh()->GetSkeletalMeshAsset()) return;
    const bool bDrawn = WeaponCarryState == EHunterWeaponCarryState::Drawn;
    auto Mount = [this](USkeletalMeshComponent* Part, FName Bone, const FTransform& Offset)
    {
        Part->SetAbsolute(false, false, true);
        Part->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetIncludingScale, Bone);
        Part->SetRelativeLocationAndRotation(Offset.GetTranslation(), Offset.GetRotation());
        Part->SetWorldScale3D(GetMesh()->GetComponentScale() * Offset.GetScale3D());
    };
    const FName Socket = bDrawn ? TEXT("l_wep") : TEXT("spine_2");
    const bool bHandoff = bActionPlaying && BowMesh->GetAttachParent() == GetMesh()
        && !BowMesh->GetAttachSocketName().IsNone() && BowMesh->GetAttachSocketName() != Socket;
    const FTransform Before = BowMesh->GetComponentTransform();
    Mount(BowMesh, Socket, bDrawn ? CurrentWeapon->BowHandTransform : CurrentWeapon->BowBackTransform);
    BowHandoffAlpha = bHandoff ? 0.f : 1.f;
    if (bHandoff)
    {
        BowHandoffTarget = BowMesh->GetRelativeTransform();
        BowHandoffStart = Before.GetRelativeTransform(GetMesh()->GetSocketTransform(Socket));
        BowMesh->SetRelativeLocationAndRotation(BowHandoffStart.GetLocation(), BowHandoffStart.GetRotation());
    }
    Mount(QuiverMesh, TEXT("spine_2"), CurrentWeapon->QuiverTransform);
    RefreshBowPose();
}

void AHunterCharacter::RefreshBowPose()
{
    if (!CurrentWeapon || CurrentWeapon->WeaponType != EHunterWeaponType::Ranged) return;
    // 换挂点时保留正在跟随人物的部件蒙太奇。
    if (ActivePartMontages.ContainsByPredicate([this](const FActivePartMontage& Part)
    {
        return Part.AnimInstance.IsValid() && Part.AnimInstance.Get() == BowMesh->GetAnimInstance();
    })) return;
    UAnimSequence* Pose = WeaponCarryState == EHunterWeaponCarryState::Drawn
        ? CurrentWeapon->DrawnBowPose : CurrentWeapon->SheathedBowPose;
    const bool bPull = bActionPlaying && !bActionEnding && ActiveAction.Playback == EHunterActionPlayback::HeldBowCharge
        && CurrentWeapon->BowChargeMotion;
    if (bPull) Pose = CurrentWeapon->BowChargeMotion;
    if (!Pose) return;
    UAnimSingleNodeInstance* Single = BowMesh->GetSingleNodeInstance();
    if (!Single || Single->GetCurrentAsset() != Pose)
    {
        BowMesh->PlayAnimation(Pose, false);
        if (!bPull) BowMesh->Stop();
    }
}

void AHunterCharacter::RefreshChargeBladeAttachments()
{
    if ((CurrentWeapon && CurrentWeapon->WeaponType != EHunterWeaponType::Melee)
        || !WeaponMesh->GetSkeletalMeshAsset() || !ShieldMesh->GetSkeletalMeshAsset())
    {
        return;
    }

    ShieldHandoffAlpha = 1.f;
    const bool bDrawn = GetWeaponCarryState() == EHunterWeaponCarryState::Drawn;
    const FName SwordSocket = bDrawn ? TEXT("CB_Sword_Hand") : TEXT("CB_Sword_Back");
    const FName ShieldSocket = bDrawn ? TEXT("CB_Shield_Hand") : TEXT("CB_Shield_Back");
    const USkeletalMeshSocket* SwordMount = GetMesh()->GetSocketByName(SwordSocket);
    const USkeletalMeshSocket* ShieldMount = GetMesh()->GetSocketByName(ShieldSocket);
    if (!SwordMount || !ShieldMount) return;

    // 手部动画含非等比骨骼缩放。武器跟随挂点的位置和旋转，尺寸取自挂点配置和人物网格。
    auto AttachToHunter = [this](USkeletalMeshComponent* Part, const USkeletalMeshSocket* Mount)
    {
        Part->SetAbsolute(false, false, true);
        Part->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetIncludingScale, Mount->SocketName);
        Part->SetWorldScale3D(GetMesh()->GetComponentScale() * Mount->RelativeScale);
    };
    AttachToHunter(WeaponMesh, SwordMount);
    const UChargeBladeWeaponComponent* Blade = Cast<UChargeBladeWeaponComponent>(CurrentWeaponLogic);
    if (bDrawn && Blade && Blade->GetWeaponForm() == EChargeBladeForm::Axe)
    {
        WeaponMesh->SetWorldScale3D(WeaponMesh->GetComponentScale() * CurrentWeapon->AxeScaleMultiplier);
        ShieldMesh->SetAbsolute(false, false, false);
        ShieldMesh->AttachToComponent(WeaponMesh, FAttachmentTransformRules::SnapToTargetIncludingScale);
        ShieldMesh->SetRelativeTransform(FTransform::Identity);
    }
    else
    {
        CastChecked<UChargeBladeShieldMesh>(ShieldMesh)->StopSaw();
        AttachToHunter(ShieldMesh, ShieldMount);
    }
}

void AHunterCharacter::BlendChargeBladeAttachments(bool bMoveSword)
{
    if (!Cast<UChargeBladeWeaponComponent>(CurrentWeaponLogic) ||
        !WeaponMesh->GetSkeletalMeshAsset() || !ShieldMesh->GetSkeletalMeshAsset()) return;

    const FTransform SwordWorld = WeaponMesh->GetComponentTransform();
    const FTransform ShieldWorld = ShieldMesh->GetComponentTransform();
    RefreshChargeBladeAttachments();
    SwordHandoffTarget = WeaponMesh->GetRelativeTransform();
    ShieldHandoffTarget = ShieldMesh->GetRelativeTransform();
    // 拔收时两件武器都要随手接过。变形时剑柄继续由手驱动，仅平滑尺寸。
    if (bMoveSword) WeaponMesh->SetWorldTransform(SwordWorld);
    else WeaponMesh->SetWorldScale3D(SwordWorld.GetScale3D());
    ShieldMesh->SetWorldTransform(ShieldWorld);
    SwordHandoffStart = WeaponMesh->GetRelativeTransform();
    ShieldHandoffStart = ShieldMesh->GetRelativeTransform();
    HandoffDuration = bMoveSword ? 0.18f : 0.12f;
    ShieldHandoffAlpha = 0.f;
}

void AHunterCharacter::RefreshChargeBladePose()
{
    const UChargeBladeWeaponComponent* Blade = Cast<UChargeBladeWeaponComponent>(CurrentWeaponLogic);
    if (!CurrentWeapon || !Blade) return;
    AxeOpeningAlpha = Blade->GetWeaponForm() == EChargeBladeForm::Axe ? 1.f : 0.f;
    bMechanismMoving = false;
    ApplyChargeBladePartPoses(false);
}

void AHunterCharacter::UpdateChargeBladeMechanism(float DeltaSeconds)
{
    const auto* Blade = Cast<UChargeBladeWeaponComponent>(CurrentWeaponLogic);
    if (!CurrentWeapon || !Blade) { bMechanismMoving = false; return; }
    const float Target = Blade->GetWeaponForm() == EChargeBladeForm::Axe ? 1.f : 0.f;
    const float Rate = bActionPlaying ? ActiveAction.PlayRate * ActionSpeedScale * HitSlowScale : 1.f;
    AxeOpeningAlpha = FMath::FInterpConstantTo(AxeOpeningAlpha, Target, DeltaSeconds,
        Rate / FMath::Max(0.01f, CurrentWeapon->OpeningDuration));
    bMechanismMoving = AxeOpeningAlpha != Target;
    ApplyChargeBladePartPoses(bMechanismMoving);
}

void AHunterCharacter::ApplyChargeBladePartPoses(bool bTransition)
{
    const auto* Visuals = GetChargeBladeFormVisuals();
    if (!Visuals) return;
    auto Apply = [&](USkeletalMeshComponent* PartMesh, UAnimSequence* Opening, UAnimSequence* Hold)
    {
        if (ActivePartMontages.ContainsByPredicate([PartMesh](const FActivePartMontage& Part)
            { return Part.AnimInstance.Get() == PartMesh->GetAnimInstance(); })) return;
        const bool bSample = bTransition && Opening;
        UAnimSequence* Asset = bSample ? Opening : Hold;
        if (!Asset) return;
        UAnimSingleNodeInstance* Single = PartMesh->GetSingleNodeInstance();
        if (!Single || Single->GetCurrentAsset() != Asset)
        {
            PartMesh->PlayAnimation(Asset, !bSample);
            Single = PartMesh->GetSingleNodeInstance();
        }
        if (Single && bSample)
        {
            Single->SetPlaying(false);
            const float Start = FMath::Clamp(CurrentWeapon->OpeningStartFraction, 0.f, .99f);
            Single->SetPosition(FMath::Lerp(Start, 1.f, AxeOpeningAlpha) * Asset->GetPlayLength(), false);
        }
    };
    Apply(WeaponMesh, CurrentWeapon->SwordOpening, Visuals->Sword);
    Apply(ShieldMesh, CurrentWeapon->ShieldOpening, Visuals->Shield);
}

USkeletalMeshComponent* AHunterCharacter::GetWeaponPartMesh(EHunterWeaponPart Part) const
{
    switch (Part)
    {
    case EHunterWeaponPart::MainWeapon: return WeaponMesh.Get();
    case EHunterWeaponPart::Shield: return ShieldMesh.Get();
    case EHunterWeaponPart::Bow: return BowMesh.Get();
    default: return nullptr;
    }
}

bool AHunterCharacter::ValidatePartMontages(const FHunterActionRow& Action) const
{
    TSet<EHunterWeaponPart> UsedParts;
    for (const FHunterPartMontage& Part : Action.PartMontages)
    {
        USkeletalMeshComponent* PartMesh = GetWeaponPartMesh(Part.Part);
        UAnimMontage* Montage = Part.Montage.Get();
        if (UsedParts.Contains(Part.Part) || !PartMesh || !PartMesh->GetAnimInstance() ||
            !PartMesh->GetSkeletalMeshAsset() || !Montage || !Montage->GetSkeleton() ||
            !Montage->GetSkeleton()->IsCompatibleMesh(PartMesh->GetSkeletalMeshAsset()))
        {
            UE_LOG(LogTemp, Warning, TEXT("[HunterAction] Invalid or duplicate part montage configuration."));
            return false;
        }
        UsedParts.Add(Part.Part);
        // 原生跟随使用绝对秒数，因此不悄悄拉伸不同长度的素材。
        if (!FMath::IsNearlyEqual(Montage->GetPlayLength(), Action.Montage->GetPlayLength(), 0.001f) ||
            !FMath::IsNearlyEqual(Montage->RateScale, Action.Montage->RateScale) ||
            Montage->CompositeSections.Num() != Action.Montage->CompositeSections.Num() ||
            Montage->bEnableAutoBlendOut != Action.Montage->bEnableAutoBlendOut ||
            !FMath::IsNearlyEqual(Montage->BlendOutTriggerTime, Action.Montage->BlendOutTriggerTime) ||
            !FMath::IsNearlyEqual(Montage->BlendOut.GetBlendTime(), Action.Montage->BlendOut.GetBlendTime()))
        {
            UE_LOG(LogTemp, Warning, TEXT("[HunterAction] Part %s must match the main timeline, rate and blend-out settings."), *GetNameSafe(Montage));
            return false;
        }
        for (int32 Index = 0; Index < Montage->CompositeSections.Num(); ++Index)
        {
            const FCompositeSection& Section = Montage->CompositeSections[Index];
            const FCompositeSection& MainSection = Action.Montage->CompositeSections[Index];
            if (Section.SectionName != MainSection.SectionName ||
                Section.NextSectionName != MainSection.NextSectionName ||
                !FMath::IsNearlyEqual(Section.GetTime(), MainSection.GetTime(), 0.001f))
            {
                UE_LOG(LogTemp, Warning, TEXT("[HunterAction] Part %s has a different Section layout."), *GetNameSafe(Montage));
                return false;
            }
        }
    }
    return true;
}

bool AHunterCharacter::PlayPartMontages()
{
    UAnimInstance* MainAnim = GetMesh()->GetAnimInstance();
    FAnimMontageInstance* Leader = MainAnim ? MainAnim->GetMontageInstanceForID(ActiveMontageInstanceId) : nullptr;
    if (!Leader) return false;
    for (const FHunterPartMontage& Part : ActiveAction.PartMontages)
    {
        USkeletalMeshComponent* PartMesh = GetWeaponPartMesh(Part.Part);
        UAnimInstance* Anim = PartMesh ? PartMesh->GetAnimInstance() : nullptr;
        if (UAnimSingleNodeInstance* Single = Cast<UAnimSingleNodeInstance>(Anim))
        {
            Single->SetAnimationAsset(Part.Montage, false, ActiveAction.PlayRate);
            Single->SetPlaying(true);
        }
        else if (!Anim || Anim->Montage_Play(Part.Montage.Get(), ActiveAction.PlayRate) <= 0.f)
        {
            UE_LOG(LogTemp, Warning, TEXT("[HunterAction] Failed to play part montage %s."), *GetNameSafe(Part.Montage.Get()));
            return false;
        }
        FAnimMontageInstance* Instance = Anim->GetActiveInstanceForMontage(Part.Montage.Get());
        if (!Instance)
        {
            Anim->Montage_Stop(0.f, Part.Montage.Get());
            return false;
        }
        FActivePartMontage& Playing = ActivePartMontages.AddDefaulted_GetRef();
        Playing.AnimInstance = Anim;
        Playing.InstanceId = Instance->GetInstanceID();
        Instance->SetPosition(Leader->GetPosition());
        Instance->MontageSync_Follow(Leader);
    }
    return true;
}

void AHunterCharacter::StopPartMontages(float BlendOutTime)
{
    // 先取出旧记录，避免停止期间回调修改当前列表。
    TArray<FActivePartMontage> Stopping = MoveTemp(ActivePartMontages);
    ActivePartMontages.Reset();
    for (const FActivePartMontage& Part : Stopping)
    {
        UAnimInstance* Anim = Part.AnimInstance.Get();
        FAnimMontageInstance* Instance = Anim ? Anim->GetMontageInstanceForID(Part.InstanceId) : nullptr;
        if (Instance)
        {
            Instance->MontageSync_StopFollowing();
            Instance->Stop(FAlphaBlend(FMath::Max(0.f, BlendOutTime)));
        }
    }
}

bool AHunterCharacter::TryWeaponFollowUp(const UHunterWeaponComponent* Source, int32 MontageInstanceId, FName NextAction)
{
	return CurrentWeaponLogic == Source && CanSampleAttackInstance(MontageInstanceId) &&
		!NextAction.IsNone() && PlayAction(NextAction, EActionStartReason::FollowUp);
}

void AHunterCharacter::SetWeaponAimHold(int32 MontageInstanceId, bool bHold)
{
	if (!CanSampleAttackInstance(MontageInstanceId)) return;
	// UE 以零速继续播放时会积存尚未推进的时间。真正暂停实例，松开时才从持弓帧继续。
	auto SetPlaying = [bHold](UAnimInstance* Anim, int32 InstanceId)
	{
		FAnimMontageInstance* Instance = Anim ? Anim->GetMontageInstanceForID(InstanceId) : nullptr;
		if (Instance && !Instance->IsStopped()) Instance->SetPlaying(!bHold);
	};
	SetPlaying(GetMesh()->GetAnimInstance(), MontageInstanceId);
	for (const FActivePartMontage& Part : ActivePartMontages)
		SetPlaying(Part.AnimInstance.Get(), Part.InstanceId);
}

void AHunterCharacter::SetActionSpeedScale(float Scale)
{
    if (!FMath::IsFinite(Scale) || Scale <= 0.f) return;
    ActionSpeedScale = Scale;
    RefreshActionPlayRates();
}

void AHunterCharacter::RefreshActionPlayRates()
{
    if (!bActionPlaying) return;
    const float Rate = ActiveAction.PlayRate * ActionSpeedScale * HitSlowScale;
    UAnimInstance* MainAnim = GetMesh()->GetAnimInstance();
    if (FAnimMontageInstance* Main = MainAnim ? MainAnim->GetMontageInstanceForID(ActiveMontageInstanceId) : nullptr)
    {
        Main->SetPlayRate(Rate);
    }
    for (const FActivePartMontage& Part : ActivePartMontages)
    {
        UAnimInstance* Anim = Part.AnimInstance.Get();
        if (FAnimMontageInstance* Instance = Anim ? Anim->GetMontageInstanceForID(Part.InstanceId) : nullptr)
        {
            Instance->SetPlayRate(Rate);
        }
    }
}

bool AHunterCharacter::GetCenterAimRay(FVector& OutOrigin, FVector& OutDirection) const
{
    APlayerController* PlayerController = Cast<APlayerController>(GetController());
    if (!PlayerController || !PlayerController->IsLocalController()) return false;
    int32 ViewportWidth = 0;
    int32 ViewportHeight = 0;
    PlayerController->GetViewportSize(ViewportWidth, ViewportHeight);
    if (ViewportWidth <= 0 || ViewportHeight <= 0 ||
        !PlayerController->DeprojectScreenPositionToWorld(ViewportWidth * 0.5f, ViewportHeight * 0.5f, OutOrigin, OutDirection))
    {
        FRotator ViewRotation;
        PlayerController->GetPlayerViewPoint(OutOrigin, ViewRotation);
        OutDirection = ViewRotation.Vector();
    }
    return true;
}

void AHunterCharacter::CommitAimedWound(const FAnimMontageInstance& Instance)
{
    FVector Eye, Ray;
    if (ActiveAction.WoundApproachRange <= 0.f || !GetCenterAimRay(Eye, Ray)) return;

    // 只在起手成功这一帧选目标；之后镜头、武器和怪物的移动都不会重新判定。
    const FVector Center = GetActorLocation();
    const double MinAimDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(ActiveAction.WoundAimHalfAngle, 0.f, 89.f)));
    double BestDot = -1.;
    double BestDistance = TNumericLimits<double>::Max();
    AEm160* BestMonster = nullptr;
    ATrainingDummy* BestDummy = nullptr;
    FVector BestDummyPoint;
    FName BestId;
    TArray<FName> OpenParts;
    for (TActorIterator<AEm160> It(GetWorld()); It; ++It)
    {
        UMonsterPartComponent* Parts = It->MonsterParts;
        if (!Parts) continue;
        Parts->GetOpenWoundParts(OpenParts);
        for (FName Id : OpenParts)
        {
            FVector Location;
            if (!Parts->GetOpenWoundLocation(Id, Location)) continue;
            const double Distance = FVector::DistSquared(Location, Center);
            if (Distance > FMath::Square(ActiveAction.WoundApproachRange)) continue;
            const FVector ToWound = Location - Eye;
            const double AlongRay = FVector::DotProduct(ToWound, Ray);
            if (AlongRay <= 0.) continue;
            const double AimDot = AlongRay / ToWound.Size();
            const double MissDistanceSquared = (ToWound - Ray * AlongRay).SizeSquared();
            if (AimDot < MinAimDot && MissDistanceSquared > FMath::Square(Parts->GetWoundAimRadius(Id))) continue;
            if (AimDot < BestDot || (AimDot == BestDot && Distance >= BestDistance) ||
                !Parts->IsWoundVisibleFrom(Eye, Location, this)) continue;
            BestDot = AimDot;
            BestDistance = Distance;
            BestMonster = *It;
            BestId = Id;
        }
    }
    for (TActorIterator<ATrainingDummy> It(GetWorld()); It; ++It)
    {
        FVector Location;
        if (!It->GetOpenWoundLocation(Location)) continue;
        const double Distance = FVector::DistSquared(Location, Center);
        if (Distance > FMath::Square(ActiveAction.WoundApproachRange)) continue;
        const FVector ToWound = Location - Eye;
        const double AlongRay = FVector::DotProduct(ToWound, Ray);
        if (AlongRay <= 0.) continue;
        const double AimDot = AlongRay / ToWound.Size();
        if (AimDot < MinAimDot && (ToWound - Ray * AlongRay).SizeSquared() > FMath::Square(It->GetWoundAimRadius())) continue;
        if (AimDot < BestDot || (AimDot == BestDot && Distance >= BestDistance) ||
            !It->IsWoundVisibleFrom(Eye, Location, this)) continue;
        BestDot = AimDot;
        BestDistance = Distance;
        BestDummy = *It;
        BestDummyPoint = Location;
    }

    const int32 InstanceId = Instance.GetInstanceID();
    const bool bBroken = BestDummy ? BestDummy->TryBreakFocusedWound()
        : BestMonster && BestMonster->TryBreakFocusedWound(BestId, *this);
    if (!bBroken || bActionEnding || !IsCurrentActionInstance(InstanceId)) return;

    bWoundFollowUpQueued = true;
    float StrikeTime = ActiveAction.WoundAlignmentTime;
    if (StrikeTime <= 0.f)
    {
        float EarliestWindow = TNumericLimits<float>::Max();
        for (const FAnimNotifyEvent& Event : Instance.Montage->Notifies)
        {
            if (Event.NotifyStateClass.IsA<UANS_AttackWindow>())
                EarliestWindow = FMath::Min(EarliestWindow, Event.GetTriggerTime());
        }
        if (EarliestWindow < TNumericLimits<float>::Max()) StrikeTime = EarliestWindow;
    }
    if (StrikeTime > Instance.GetPosition())
    {
        auto* Movement = CastChecked<UHunterMovementComponent>(GetCharacterMovement());
        if (BestDummy) Movement->BeginWoundApproach(*BestDummy, BestDummyPoint, InstanceId, StrikeTime);
        else Movement->BeginWoundApproach(*BestMonster->MonsterParts, BestId, InstanceId, StrikeTime);
    }
}

bool AHunterCharacter::TryGetAimTargetPoint(float MaxDistance, FVector& OutTargetPoint) const
{
    UWorld* World = GetWorld();
    FVector RayOrigin, RayDirection;
    if (!World || !FMath::IsFinite(MaxDistance) || MaxDistance <= 0.f || !GetCenterAimRay(RayOrigin, RayDirection)) return false;

    const FVector TraceEnd = RayOrigin + RayDirection.GetSafeNormal() * MaxDistance;
    FHitResult Hit;
    FCollisionQueryParams QueryParams;
    QueryParams.AddIgnoredActor(this);
    const bool bHit = World->LineTraceSingleByChannel(Hit, RayOrigin, TraceEnd, ECC_Visibility, QueryParams);

    // 未命中仍有合法瞄准点；只有无法构造查询时才返回失败。
    OutTargetPoint = bHit ? Hit.ImpactPoint : TraceEnd;
    return true;
}

bool AHunterCharacter::CanUseMovementInput() const
{
    // 起身自然混出时只提前交还移动，攻击等操作仍等受击蒙太奇结束。
    if (bActionBlocked && (!bGetUpBlendingOut || IsBlockedOutsideHitReaction()
        || bEndingPlay || !GetCharacterMovement()->IsMovingOnGround()))
    {
        return false;
    }
    if (bActionPlaying)
    {
        return ActiveAction.bAllowMovementInput &&
            (ActiveAction.Playback != EHunterActionPlayback::HeldShield || GetWeaponPose() == EHunterWeaponPose::Guarding);
    }
    return true;
}

UAbilitySystemComponent* AHunterCharacter::GetAbilitySystemComponent() const
{
    return ASC.Get();
}

float AHunterCharacter::GetHealth() const
{
    return AttributeSet->GetHealth();
}

float AHunterCharacter::GetMaxHealth() const
{
    return AttributeSet->GetMaxHealth();
}

void AHunterCharacter::SetEvadeWindow(int32 MontageInstanceId, const UANS_HunterEvadeWindow& Window, bool bOpen)
{
    if (!IsCurrentActionInstance(MontageInstanceId)) return;

    const FObjectKey Key(&Window);
    if (!bOpen)
    {
        ActiveEvadeWindows.Remove(Key);
    }
    else if (!bActionEnding && !bActionBlocked && !bEndingPlay && !bDead && ActiveAction.EvadeStyle != EHunterEvadeStyle::None)
    {
        ActiveEvadeWindows.Add(Key);
    }
}

bool AHunterCharacter::IsEvadeWindowActive() const
{
    if (ActiveEvadeWindows.IsEmpty() || !bActionPlaying || bActionEnding || bActionBlocked)
        return false;
    UAnimInstance* Anim = GetMesh()->GetAnimInstance();
    const FAnimMontageInstance* Instance = Anim ? Anim->GetMontageInstanceForID(ActiveMontageInstanceId) : nullptr;
    return Instance && Instance->IsPlaying() && !Instance->IsStopped();
}

FAttackHitResolution AHunterCharacter::EvaluateAttackHit(const FAttackHitRequest& Request) const
{
    FAttackHitResolution Resolution;
    if (bEndingPlay || bDead || !PowerClashPhase.IsNone() || GetHealth() <= 0.f)
    {
        return Resolution;
    }
    if (Request.Hit.GetActor() != this)
    {
        return Resolution;
    }
    if (!FMath::IsFinite(Request.IncomingDamage) || Request.IncomingDamage <= 0.f)
    {
        return Resolution;
    }
    if (IsGuardSurface(Request.Hit.GetComponent()))
    {
        const EDefenseMethod Method = GetActiveShieldGuardMethod();
        if (!Request.bCanBeGuarded || Method == EDefenseMethod::None)
        {
            return Resolution;
        }

        const bool bPerfect = ActiveShieldGuardWindows.FindKey(true) != nullptr;
        const FGuardMultipliers Multipliers = CurrentWeaponLogic->GetGuardMultipliers(bPerfect);

        if (!FMath::IsFinite(Multipliers.DamageMultiplier) || !FMath::IsFinite(Multipliers.RecoilMultiplier))
        {
            return Resolution;
        }

        const float Impact = Request.IncomingDamage * Multipliers.RecoilMultiplier;
        const EGuardRecoilLevel Level = CurrentWeaponLogic->GetGuardRecoilLevel(Impact);
        const float Cost = CurrentWeaponLogic->GetGuardStaminaCost(Level);

        if (!FMath::IsFinite(Cost) || Cost < 0.f || AttributeSet->GetStamina() < Cost)
        {
            return Resolution;
        }

        Resolution.Outcome = EAttackHitOutcome::Guarded;
        Resolution.DefenseMethod = Method;
        Resolution.bPerfect = bPerfect;
        // 怪物招式指定基础削血比例，武器普通/精防/红盾倍率只修正一次。
        if (!FMath::IsFinite(Request.GuardDamageFraction)) return FAttackHitResolution{};
        Resolution.DamageToApply = Request.IncomingDamage * FMath::Clamp(
            Request.GuardDamageFraction * Multipliers.DamageMultiplier, 0.f, 1.f);
        Resolution.GuardRecoilLevel = Level;
        Resolution.StaminaCost = Cost;
        Resolution.bApplyHitReaction = Level != EGuardRecoilLevel::None;
        Resolution.bConsumeHit = true;
        Resolution.bNotifyDefenseSuccess = true;
        return Resolution;
    }
    if (Request.Hit.GetComponent() != GetMesh() || IsProtectedByDownReaction()) return Resolution;
    if (Request.bCanBeEvaded && IsEvadeWindowActive())
    {
        Resolution.Outcome = EAttackHitOutcome::Evaded;
        Resolution.DefenseMethod = EDefenseMethod::Evade;
        Resolution.EvadeMontageInstanceId = ActiveMontageInstanceId;
        Resolution.bPerfect = ActiveAction.EvadeStyle == EHunterEvadeStyle::Sidestep
            && CurrentWeaponLogic
            && CurrentWeaponLogic->SupportsPerfectEvade();
        return Resolution;
    }
    Resolution.Outcome = EAttackHitOutcome::BodyHit;
    Resolution.HitDirection = Request.ResolveHitDirection(GetActorRotation().Yaw);
    if (Request.BodyHitReaction != EBodyHitReaction::None)
    {
        const float ForwardDot = FVector::DotProduct(GetActorForwardVector().GetSafeNormal2D(),
            Request.DirectionToHitSource.GetSafeNormal2D());
        Resolution.HitDirection = ForwardDot < -KINDA_SMALL_NUMBER ? EHitDirection::Back : EHitDirection::Front;
    }
    Resolution.DamageToApply = Request.IncomingDamage;
    Resolution.bConsumeHit = true;
    const bool bHasSuperArmor = bActionPlaying && ActiveAction.EvadeStyle == EHunterEvadeStyle::PerfectEvade;
    Resolution.bApplyHitReaction =
        Request.DamageStage == EAttackDamageStage::Base &&
        Request.BodyHitReaction != EBodyHitReaction::None &&
        !bHasSuperArmor && !bActionBlocked;
    return Resolution;
}

bool AHunterCharacter::CommitDamageSegment(const FAttackHitRequest& Request, EAttackDamageStage Stage, float Damage, FName FeedbackId)
{
    if (bEndingPlay || bDead || GetHealth() <= 0.f || !FMath::IsFinite(Damage) || Damage <= 0.f)
    {
        return false;
    }
    FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
    Context.AddInstigator(Request.Attacker.Get(), Request.EffectCauser.Get());
    Context.AddHitResult(Request.Hit);
    FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(UHealthDamageEffect::StaticClass(), 1.f, Context);
    if (!Spec.IsValid())
    {
        return false;
    }
    Spec.Data->SetSetByCallerMagnitude(TAG_Data_HealthDelta, -Damage);
    const FActiveGameplayEffectHandle Applied = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    if (!Applied.WasSuccessfullyApplied())
    {
        return false;
    }
    FAttackDamageResult Result;
    Result.Stage = Stage;
    Result.FeedbackId = FeedbackId;
    Result.ResolvedDamage = Damage;
    OnDamageSegmentCommitted.Broadcast(Request, Result);
    return true;
}

bool AHunterCharacter::CommitAttackHit(const FAttackHitRequest& Request, const FAttackHitResolution& Resolution)
{
    if (Request.Hit.GetActor() != this || bEndingPlay || bDead || !PowerClashPhase.IsNone() || GetHealth() <= 0.f)
    {
        return false;
    }
    const FAttackHitRequest HitSnapshot = Request;
    if (Resolution.Outcome == EAttackHitOutcome::Guarded)
    {
        const EDefenseMethod CurrentMethod = GetActiveShieldGuardMethod();
        if (!HitSnapshot.bCanBeGuarded || !IsGuardSurface(HitSnapshot.Hit.GetComponent()) ||
            CurrentMethod == EDefenseMethod::None || CurrentMethod != Resolution.DefenseMethod ||
            !FMath::IsFinite(Resolution.DamageToApply) || Resolution.DamageToApply < 0.f)
        {
            return false;
        }
        const float Cost = Resolution.StaminaCost;
        if (!FMath::IsFinite(Cost) || Cost < 0.f || AttributeSet->GetStamina() < Cost)
        {
            return false;
        }

        FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
        Context.AddInstigator(HitSnapshot.Attacker.Get(), HitSnapshot.EffectCauser.Get());
        Context.AddHitResult(HitSnapshot.Hit);

        FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(UHunterGuardCostEffect::StaticClass(), 1.f, Context);
        if (!Spec.IsValid()) return false;

        Spec.Data->SetSetByCallerMagnitude(TAG_Data_HealthDelta, -Resolution.DamageToApply);
        Spec.Data->SetSetByCallerMagnitude(TAG_Data_StaminaDelta, -Cost);

        if (!ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()).WasSuccessfullyApplied())
        {
            return false;
        }
        
        if (Cost > 0.f)
        {
            StaminaRecoveryStartTime = GetWorld()->GetTimeSeconds() + StaminaRecoveryDelay;
        }
        
        if (Resolution.DamageToApply > 0.f)
        {
            FAttackDamageResult Result;
            Result.Stage = HitSnapshot.DamageStage;
            Result.FeedbackId = TEXT("猎人.格挡削血");
            Result.ResolvedDamage = Resolution.DamageToApply;
            OnDamageSegmentCommitted.Broadcast(HitSnapshot, Result);
        }
        // 成功挡住的接触不触发身体命中追加。削血为零时仍登记格挡。
        if (Resolution.bNotifyDefenseSuccess) OnGuardCommitted.Broadcast(HitSnapshot, Resolution);
        return true;
    }
    if (Resolution.Outcome == EAttackHitOutcome::Evaded)
    {
        const int32 EvadeId = Resolution.EvadeMontageInstanceId;
        if (HitSnapshot.Hit.GetComponent() != GetMesh() || !HitSnapshot.bCanBeEvaded ||
            !IsCurrentActionInstance(EvadeId) || !IsEvadeWindowActive())
        {
            return false;
        }
        if (!HasAuthority() || !Resolution.bPerfect || LastRewardedEvadeInstanceId == EvadeId)
        {
            return true;
        }
        LastRewardedEvadeInstanceId = EvadeId;
        const FName SuccessAction = ActiveAction.PerfectEvadeAction;
        const float MissingStamina = AttributeSet->GetMaxStamina() - AttributeSet->GetStamina();
        if (MissingStamina > 0.f)
        {
            ASC->ApplyModToAttribute(UHunterAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, MissingStamina);
        }
        if (IsCurrentActionInstance(EvadeId))
        {
            if (SuccessAction.IsNone() || !PlayAction(SuccessAction, EActionStartReason::PerfectEvadeSuccess))
            {
                UE_LOG(LogTemp, Warning, TEXT("Bow GP committed, but success action '%s' could not start."), *SuccessAction.ToString());
            }
        }
        return true;
    }
    if (Resolution.Outcome != EAttackHitOutcome::BodyHit || HitSnapshot.Hit.GetComponent() != GetMesh()) return false;
    if (IsProtectedByDownReaction()) return false;
    const TOptional<EHitDirection> LaunchDirection = Resolution.bApplyHitReaction
        ? TOptional<EHitDirection>(Resolution.HitDirection) : TOptional<EHitDirection>();
    TGuardValue<TOptional<EHitDirection>> PendingLaunch(PendingLaunchDirection, LaunchDirection);
    TGuardValue<FVector> LaunchAway(PendingLaunchAway, -HitSnapshot.DirectionToHitSource.GetSafeNormal2D());
    const FName HitActionName = ActiveActionName;
    const int32 HitMontageInstanceId = ActiveMontageInstanceId;
    if (!CommitDamageSegment(HitSnapshot, HitSnapshot.DamageStage, Resolution.DamageToApply, HitSnapshot.FeedbackId))
    {
        return false;
    }
    for (const FAttackDamageEntry& Entry : HitSnapshot.AdditionalDamage)
    {
        if (bEndingPlay || bDead || GetHealth() <= 0.f)
        {
            break;
        }
        CommitDamageSegment(HitSnapshot, EAttackDamageStage::Additional, Entry.IncomingDamage, Entry.FeedbackId);
    }
    if (Resolution.bApplyHitReaction && !bDead && !bEndingPlay &&
        ActiveActionName == HitActionName &&
        ActiveMontageInstanceId == HitMontageInstanceId)
    {
        StartHitReaction(Resolution.HitDirection);
    }
    return true;
}

void AHunterCharacter::HandleHealthAttributeChanged(const FOnAttributeChangeData& Data)
{
    RefreshStateFromHealth();
}

void AHunterCharacter::RefreshStateFromHealth()
{
    if (bEndingPlay || bDead || GetHealth() > 0.f)
    {
        return;
    }
    bDead = true;
    if (PendingLaunchDirection.IsSet())
        StartHitReaction(PendingLaunchDirection.GetValue(), true);
    RefreshActionBlock();
    if (ActiveBodyHitReaction == EBodyHitReaction::None)
    {
        PlayDeathMontage(false);
    }
    OnDefeated.Broadcast();
}

void AHunterCharacter::PlayDeathMontage(bool bGroundedPose)
{
    UAnimInstance* Anim = GetMesh()->GetAnimInstance();
    if (!Anim || bEndingPlay) return;

    UAnimMontage* Death = bGroundedPose ? GroundedDeathMontage.Get() : StandingDeathMontage.Get();
    if (Death && Anim->Montage_Play(Death) > 0.f)
    {
        if (FAnimMontageInstance* Instance = Anim->GetActiveInstanceForMontage(Death))
        {
            Instance->bEnableAutoBlendOut = false;
        }
    }
}

void AHunterCharacter::SetShieldGuardWindow(int32 MontageInstanceId, const UANS_ShieldGuardWindow& Window, bool bOpen)
{
    if (!IsCurrentActionInstance(MontageInstanceId))
    {
        return;
    }
    const FObjectKey WindowKey(&Window);
    if (bOpen)
    {
        if (bActionEnding || bActionBlocked || bEndingPlay || bDead)
        {
            return;
        }
        ActiveShieldGuardWindows.Add(WindowKey, Window.bAllowsPerfectGuard);
    }
    else
    {
        ActiveShieldGuardWindows.Remove(WindowKey);
    }
    RefreshShieldGuardCollision();
}

bool AHunterCharacter::IsGuardSurface(const UPrimitiveComponent* Component) const
{
    return Component && Component == ShieldMesh.Get();
}

EDefenseMethod AHunterCharacter::GetActiveShieldGuardMethod() const
{
    if (!CurrentWeaponLogic || bEndingPlay || bDead || bActionBlocked || bActionEnding ||
    WeaponCarryState != EHunterWeaponCarryState::Drawn || IsCarryAction(ActiveActionName))
    {
        return EDefenseMethod::None;
    }
    
    const bool bHasMontageWindow = !ActiveShieldGuardWindows.IsEmpty() &&
    IsCurrentActionInstance(ActiveMontageInstanceId);

    if (bActionPlaying && ActiveAction.Playback == EHunterActionPlayback::HeldShield)
    {
        if (!IsCombatInputHeld(EHunterCombatInput::WeaponSpecial) || !CurrentWeaponLogic->CanUseNormalGuard())
        {
            return EDefenseMethod::None;
        }

        const bool bCanGuard = bHasMontageWindow || GetWeaponPose() == EHunterWeaponPose::Guarding;

        return bCanGuard ? EDefenseMethod::Guard : EDefenseMethod::None;
    }

    if (bHasMontageWindow && CurrentWeaponLogic->SupportsGuardPoint())
    {
        return EDefenseMethod::GuardPoint;
    }

    return EDefenseMethod::None;
}

void AHunterCharacter::RefreshShieldGuardCollision()
{
    const ECollisionEnabled::Type DesiredCollision = GetActiveShieldGuardMethod() != EDefenseMethod::None
        ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision;

    if (ShieldMesh->GetCollisionEnabled() != DesiredCollision)
    {
        ShieldMesh->SetCollisionEnabled(DesiredCollision);
    }
}

void AHunterCharacter::ClearDefenseWindows()
{
    ActiveEvadeWindows.Reset();
    ActiveShieldGuardWindows.Reset();
    ShieldMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

bool AHunterCharacter::CanContinueHeldShield() const
{
    return bActionPlaying &&
        ActiveAction.Playback == EHunterActionPlayback::HeldShield &&
        !bActionEnding && !bActionBlocked && !bDead && !bEndingPlay &&
        WeaponCarryState == EHunterWeaponCarryState::Drawn &&
        IsCombatInputHeld(EHunterCombatInput::WeaponSpecial) &&
        CurrentWeaponLogic && CurrentWeaponLogic->CanUseNormalGuard();
}

void AHunterCharacter::EnterHeldGuardPose(float StartupBlendOutTime)
{
    UAnimMontage* Startup = ActiveActionMontage.Get();
    CurrentWeaponLogic->EnterHeldGuardPose();
    // 先接管防御并注销起手实例，随后淡出产生的旧通知和结束委托不能清掉持续防御。
    ActiveMontageInstanceId = INDEX_NONE;
    ActiveActionMontage = nullptr;
    ActiveShieldGuardWindows.Reset();
    RefreshFacingMode();
    RefreshMovementSpeed();
    RefreshShieldGuardCollision();
    if (Startup && StartupBlendOutTime > 0.f)
    {
        StopPartMontages(StartupBlendOutTime);
        if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
        {
            Anim->Montage_Stop(StartupBlendOutTime, Startup);
        }
    }
    ClearComboInput();
    bComboInputOpen = true;
    UpdateComboInput();
}

void AHunterCharacter::HandleGuardCommitted(const FAttackHitRequest& Request, const FAttackHitResolution& Resolution)
{
    if (bDead || bEndingPlay || bActionBlocked || !CurrentWeapon ||
        GetActiveShieldGuardMethod() != Resolution.DefenseMethod)
    {
        return;
    }
    if (TryStartPowerClash(Request, Resolution) || !Resolution.bApplyHitReaction) return;
    const FName ActionName = CurrentWeapon->GetGuardRecoilAction(Resolution.GuardRecoilLevel);
    if (!ActionName.IsNone())
    {
        const EActionStartReason Reason = Resolution.bPerfect
            ? EActionStartReason::PerfectGuardImpact
            : EActionStartReason::GuardImpact;
        PlayAction(ActionName, Reason);
    }
}

void AHunterCharacter::ResumeHeldGuardAfterRecoil()
{
    if (bDead || bEndingPlay || bActionBlocked || bActionPlaying ||
        !CurrentWeapon || !CurrentWeaponLogic ||
        !CurrentWeaponLogic->CanUseNormalGuard() ||
        !IsCombatInputHeld(EHunterCombatInput::WeaponSpecial))
    {
        return;
    }
    const FHunterInputRequest Request = MakeInputRequest(EHunterCombatInput::WeaponSpecial, EHunterInputPhase::Pressed);
    for (const FHunterActionRule& Rule : CurrentWeapon->EntryRules)
    {
        if (MatchesActionInput(Rule, Request) && PlayAction(Rule.ActionName, EActionStartReason::ResumeGuard))
        {
            return;
        }
    }
}

void AHunterCharacter::UpdateStamina(float DeltaSeconds)
{
    if (!HasAuthority() || bDead || bEndingPlay || DeltaSeconds <= 0.f)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    const float Current = AttributeSet->GetStamina();
    const float Maximum = AttributeSet->GetMaxStamina();

    const bool bSprinting = bSprintRequested
        && !bActionPlaying
        && !bActionBlocked
        && WeaponCarryState == EHunterWeaponCarryState::Sheathed
        && GetCharacterMovement()->IsMovingOnGround()
        && !MoveInput.IsNearlyZero()
        && GetVelocity().SizeSquared2D() > 1.f;

    if (bSprinting)
    {
        const float Cost = FMath::Min(Current, SprintStaminaPerSecond * DeltaSeconds);
        if (Cost > 0.f)
        {
            ASC->ApplyModToAttribute(UHunterAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, -Cost);
            StaminaRecoveryStartTime = Now + StaminaRecoveryDelay;
        }

        if (AttributeSet->GetStamina() <= 0.f)
        {
            SetSprintRequested(false);
        }
        return;
    }
    
    const float ChargeRate = ActiveAction.ChargeSettings.StaminaCostPerSecond;
    if (bCharging && ChargeRate > 0.f)
    {
        const float ChargeSeconds = FMath::Clamp(static_cast<float>(Now - ChargeStartTime), 0.f, DeltaSeconds);
        const float Cost = FMath::Min(Current, ChargeRate * ChargeSeconds);
        if (Cost > 0.f)
        {
            ASC->ApplyModToAttribute(UHunterAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, -Cost);
            StaminaRecoveryStartTime = Now + StaminaRecoveryDelay;
        }

        if (AttributeSet->GetStamina() <= 0.f)
        {
            // 最后一帧可能只够维持一小段时间，按真正耗尽的时刻结算等级。
            const double ExhaustedAt = Now - ChargeSeconds + Cost / ChargeRate;
            ReleaseCharge(ExhaustedAt);
        }
        return;
    }

    if (Current >= Maximum || Now <= StaminaRecoveryStartTime)
    {
        return;
    }

    const float RecoverySeconds = FMath::Min(DeltaSeconds, static_cast<float>(Now - StaminaRecoveryStartTime));
    const float Recovery = FMath::Min(Maximum - Current, StaminaRecoveryPerSecond * RecoverySeconds);

    if (Recovery > 0.f)
    {
        ASC->ApplyModToAttribute(UHunterAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, Recovery);
    }
}

UAnimMontage* AHunterCharacter::GetActiveHitReactionMontage() const
{
    if (ActiveBodyHitReaction == EBodyHitReaction::None) return nullptr;
    return ActiveHitDirection == EHitDirection::Back ? ForwardLaunchMontage.Get() : LaunchHitMontage.Get();
}

void AHunterCharacter::OnRoarTagChanged(const FGameplayTag Tag, int32 Count)
{
    if (bDead || bEndingPlay) return;
    UAnimInstance* Anim = GetMesh()->GetAnimInstance();
    const FName Loop(TEXT("Loop"));
    if (Count > 0)
    {
        bRecoveringFromRoar = false;
        RefreshActionBlock();
        if (!Anim || ActiveBodyHitReaction != EBodyHitReaction::None) return;
        UAnimMontage* Montage = RoarStunMontage.Get();
        if (Montage && Anim->Montage_Play(Montage) > 0.f)
        {
            RoarReaction = Montage;
            if (Montage->IsValidSectionName(Loop)) Anim->Montage_SetNextSection(Loop, Loop, Montage);
            FOnMontageEnded EndDelegate;
            EndDelegate.BindUObject(this, &AHunterCharacter::OnRoarReactionEnded);
            Anim->Montage_SetEndDelegate(EndDelegate, Montage);
        }
        return;
    }

    if (UAnimMontage* Montage = RoarReaction.Get(); Anim && Montage && Anim->Montage_IsPlaying(Montage))
    {
        bRecoveringFromRoar = true;
        const FName Recover(TEXT("Recover"));
        if (Montage->IsValidSectionName(Recover))
        {
            Anim->Montage_JumpToSection(Recover, Montage);
        }
        else
        {
            Anim->Montage_Stop(.1f, Montage);
        }
    }
    RefreshActionBlock();
}

void AHunterCharacter::OnRoarReactionEnded(UAnimMontage* Montage, bool bInterrupted)
{
    if (Montage != RoarReaction.Get()) return;
    RoarReaction.Reset();
    bRecoveringFromRoar = false;
    if (!bEndingPlay) RefreshActionBlock();
}

bool AHunterCharacter::IsBlockedOutsideHitReaction() const
{
    return bDead || bRecoveringFromRoar || ASC->HasMatchingGameplayTag(TAG_RoarStun)
        || bExternalActionBlocked || !PowerClashPhase.IsNone();
}

void AHunterCharacter::RefreshActionBlock()
{
    const bool bShouldBlock = IsBlockedOutsideHitReaction() || ActiveBodyHitReaction != EBodyHitReaction::None;
    if (bActionBlocked == bShouldBlock) return;

    bActionBlocked = bShouldBlock;
    if (bActionBlocked)
    {
        bHasAimTarget = false;
        StopAction();
        CancelPendingCombatPress();
        ChordConsumedInputs.Reset();
        MoveInput = FVector2D::ZeroVector;
        SetSprintRequested(false);
        GetCharacterMovement()->StopMovementImmediately();
        ConsumeMovementInputVector();
    }
    else
    {
        // 起身时玩家可能仍按着集中，重新应用该武器的速度。
        RefreshMovementSpeed();
    }
    RefreshFacingMode();
}

bool AHunterCharacter::IsProtectedByDownReaction() const
{
    const UAnimInstance* Anim = GetMesh()->GetAnimInstance();
    UAnimMontage* Montage = GetActiveHitReactionMontage();
    if (!Anim || !Montage || !Anim->Montage_IsPlaying(Montage)) return false;
    const FName Section = Anim->Montage_GetCurrentSection(Montage);
    return Section == TEXT("Impact") || Section == TEXT("WaitGround") || Section == TEXT("Land")
        || Section == TEXT("Settle") || Section == TEXT("DownLoop");
}

void AHunterCharacter::UpdateDownRecovery(float DeltaSeconds)
{
    if (bEndingPlay) return;
    if (ActiveBodyHitReaction == EBodyHitReaction::None) return;
    UAnimInstance* Anim = GetMesh()->GetAnimInstance();
    UAnimMontage* Montage = GetActiveHitReactionMontage();
    if (!Anim || !Montage) return;

    static const FName DownLoopSection(TEXT("DownLoop"));
    static const FName RecoverSection(TEXT("Recover"));
    const FName Section = Anim->Montage_GetCurrentSection(Montage);

    // 后飞动画沿角色局部后方运动。用命中当帧的来向校正偏航，保持弹道和镜头独立。
    // 前滚的转向已在移动组件中处理。起身时也逐步转到起身方向，避免侧击后瞬间转回。
    if ((Montage == LaunchHitMontage && Section == TEXT("Impact"))
        || (Section == RecoverSection && !bGetUpBlendingOut))
    {
        FRotator Facing = GetActorRotation();
        const float TurnRate = Section == RecoverSection ? 420.f : 600.f;
        const float Yaw = FMath::FixedTurn(Facing.Yaw, HitFacingYaw, TurnRate * DeltaSeconds);
        if (!FMath::IsNearlyZero(FMath::FindDeltaAngleDegrees(Facing.Yaw, Yaw)))
        {
            Facing.Yaw = Yaw;
            GetCharacterMovement()->MoveUpdatedComponent(FVector::ZeroVector, Facing, true);
        }
        return;
    }

    // 只有向后腾空才有等待落地段，向前翻滚的 002 保持完整。
    if (Section == TEXT("WaitGround") && Montage == LaunchHitMontage)
    {
        if (GetCharacterMovement()->IsMovingOnGround())
            Anim->Montage_JumpToSection(TEXT("Land"), Montage);
        return;
    }
    if (Section == DownLoopSection)
    {
        // 台阶或落差处，接触地面后才计时和起身。
        if (!GetCharacterMovement()->IsMovingOnGround()) return;
        if (bDead)
        {
            ActiveBodyHitReaction = EBodyHitReaction::None;
            PlayDeathMontage(true);
            return;
        }
        // 循环重播时保留同一个截止时间。
        const double Now = GetWorld()->GetTimeSeconds();
        if (AutoGetUpTime < 0.0)
        {
            AutoGetUpTime = Now + MaxDownWaitSeconds;
        }

        constexpr float GetUpInputThreshold = 0.2f;
        const FVector Direction = MoveInput.SizeSquared() >= FMath::Square(GetUpInputThreshold)
            ? GetDesiredMoveDirection() : FVector::ZeroVector;
        if (Direction.IsNearlyZero() && Now < AutoGetUpTime) return;
        HitFacingYaw = Direction.IsNearlyZero() ? GetActorRotation().Yaw : Direction.Rotation().Yaw;
    }
    else
    {
        return;
    }

    if (Montage->GetSectionIndex(RecoverSection) == INDEX_NONE)
    {
        UE_LOG(LogTemp, Warning, TEXT("倒地蒙太奇 %s 缺少 Recover，结束本次受击。"), *GetNameSafe(Montage));
        Anim->Montage_Stop(0.08f, Montage);
        return;
    }
    // 只给真正进入 Recover 的实例注册，受击中断和死亡均不提前解锁。
    FOnMontageBlendingOutStarted BlendOut;
    BlendOut.BindWeakLambda(this, [this](UAnimMontage* Finished, bool bInterrupted)
    {
        if (bInterrupted || bDead || bEndingPlay || Finished != GetActiveHitReactionMontage()) return;
        bGetUpBlendingOut = true;
        RefreshFacingMode();
    });
    Anim->Montage_SetBlendingOutDelegate(BlendOut, Montage);
    Anim->Montage_JumpToSection(RecoverSection, Montage);
}

void AHunterCharacter::StartHitReaction(EHitDirection Direction, bool bFatalLaunch)
{
    if (bEndingPlay || (!bFatalLaunch && (bDead || bActionBlocked)))
    {
        return;
    }

    AutoGetUpTime = -1.0;
    bGetUpBlendingOut = false;
    HitFacingYaw = GetActorRotation().Yaw;
    ActiveBodyHitReaction = EBodyHitReaction::Launch;
    ActiveHitDirection = Direction;
    RefreshActionBlock();

    UAnimInstance* Anim = GetMesh()->GetAnimInstance();
    UAnimMontage* Montage = GetActiveHitReactionMontage();

    if ((!bDead || bFatalLaunch) && !bEndingPlay && Anim && Montage)
    {
        const float Result = Anim->Montage_Play(Montage, 1.f, EMontagePlayReturnType::MontageLength, 0.f, false);
        if (Result > 0.f)
        {
            // Direction 是攻击来源。背后受击向前滚，正面受击向后飞。
            if (FAnimMontageInstance* Instance = Anim->GetActiveInstanceForMontage(Montage))
            {
                const bool bForward = Direction == EHitDirection::Back;
                const FVector Away = PendingLaunchAway.IsNearlyZero()
                    ? GetActorForwardVector() * (bForward ? 1.f : -1.f) : PendingLaunchAway;
                if (bForward)
                {
                    CastChecked<UHunterMovementComponent>(GetCharacterMovement())->BeginHitRoll(
                        *Instance, Away, ForwardRollDistance);
                }
                else if (Montage->IsValidSectionName(TEXT("WaitGround")) && Montage->IsValidSectionName(TEXT("Land")))
                {
                    HitFacingYaw = (-Away).Rotation().Yaw;
                    const float Gravity = FMath::Abs(GetCharacterMovement()->GetGravityZ());
                    if (Gravity > UE_KINDA_SMALL_NUMBER && BackLaunchHeight > 0.f)
                    {
                        Instance->PushDisableRootMotion();
                        const float UpSpeed = FMath::Sqrt(2.f * Gravity * BackLaunchHeight);
                        const float FlightTime = 2.f * UpSpeed / Gravity;
                        Anim->Montage_SetNextSection(TEXT("WaitGround"), TEXT("WaitGround"), Montage);
                        LaunchCharacter(Away * (BackLaunchDistance / FlightTime) + FVector::UpVector * UpSpeed, true, true);
                    }
                }
            }
            if (FOnMontageEnded* EndDelegate = Anim->Montage_GetEndedDelegate(Montage))
            {
                EndDelegate->BindUObject(this, &AHunterCharacter::HandleHitReactionMontageEnded);
                return;
            }
        }
    }
    ActiveBodyHitReaction = EBodyHitReaction::None;
    if (!bEndingPlay) RefreshActionBlock();
}

void AHunterCharacter::HandleHitReactionMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
    if (Montage != GetActiveHitReactionMontage()) return;
    bGetUpBlendingOut = false;
    CastChecked<UHunterMovementComponent>(GetCharacterMovement())->EndHitRoll();
    ActiveBodyHitReaction = EBodyHitReaction::None;
    if (bDead) PlayDeathMontage(true);
    else if (!bEndingPlay) RefreshActionBlock();
}
