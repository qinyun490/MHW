#include "Hunter/HunterPlayerController.h"

#include "Hunter/HunterCharacter.h"
#include "Hunter/HunterGameMode.h"
#include "Hunter/WeaponDisplayStand.h"
#include "Hunter/Weapons/BowWeaponComponent.h"
#include "EngineUtils.h"
#include "UI/CombatHUD.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputActionValue.h"

void AHunterPlayerController::BeginPlay()
{
    Super::BeginPlay();

    if (!IsLocalController())
    {
        return;
    }

    if (CombatHUDClass && GetLocalPlayer())
    {
        CombatHUD = CreateWidget<UCombatHUD>(this, CombatHUDClass);
        if (CombatHUD) CombatHUD->AddToPlayerScreen();
    }

    ULocalPlayer* LocalPlayer = GetLocalPlayer();

    if (!LocalPlayer || !DefaultMappingContext)
    {
        return;
    }

    UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();

    if (InputSubsystem)
    {
        InputSubsystem->AddMappingContext(DefaultMappingContext, 0);
    }
}

void AHunterPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (CombatHUD)
    {
        CombatHUD->RemoveFromParent();
        CombatHUD = nullptr;
    }
    if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
    {
        UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();

        if (InputSubsystem && DefaultMappingContext)
        {
            InputSubsystem->RemoveMappingContext(DefaultMappingContext);
        }
    }

    Super::EndPlay(EndPlayReason);
}

void AHunterPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    if (InputComponent)
    {
        InputComponent->BindKey(EKeys::E, IE_Pressed, this, &AHunterPlayerController::HandleWeaponExchange);
        for (const FKey& Key : {EKeys::MouseScrollUp, EKeys::MouseScrollDown, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down})
            InputComponent->BindKey(Key, IE_Pressed, this, &AHunterPlayerController::HandleCoatingSelection).bConsumeInput = false;
        for (const FKey& Key : { EKeys::Enter, EKeys::Gamepad_Special_Right })
            InputComponent->BindKey(Key, IE_Pressed, this, &AHunterPlayerController::HandleRetryHunt).bConsumeInput = false;
    }
    UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent);

    if (!EnhancedInput)
    {
        return;
    }
    if (MoveAction)
    {
        EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered,this, &AHunterPlayerController::HandleMove);
        EnhancedInput->BindAction(MoveAction, ETriggerEvent::Completed,this, &AHunterPlayerController::HandleMoveStopped);
        EnhancedInput->BindAction(MoveAction, ETriggerEvent::Canceled, this, &AHunterPlayerController::HandleMoveStopped);
    }
    if (LookAction)
    {
        EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered,this, &AHunterPlayerController::HandleLook);
    }
    if (SprintAction)
    {
        EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &AHunterPlayerController::HandleSprintStarted);
        EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &AHunterPlayerController::HandleSprintStopped);
        EnhancedInput->BindAction(SprintAction, ETriggerEvent::Canceled, this, &AHunterPlayerController::HandleSprintStopped);
    }
    for (const auto& Pair : CombatActions)
    {
        const EHunterCombatInput Input = Pair.Key;
        const UInputAction* Action = Pair.Value.Get();
        if (!Action)
        {
            continue;
        }
        EnhancedInput->BindAction(Action, ETriggerEvent::Started,this, &AHunterPlayerController::HandleCombatPressed, Input);
        EnhancedInput->BindAction(Action, ETriggerEvent::Completed,this, &AHunterPlayerController::HandleCombatReleased, Input);
        EnhancedInput->BindAction(Action, ETriggerEvent::Canceled,this, &AHunterPlayerController::HandleCombatCanceled, Input);
    }
}

void AHunterPlayerController::HandleRetryHunt()
{
    if (AHunterGameMode* Hunt = GetWorld()->GetAuthGameMode<AHunterGameMode>())
        Hunt->RetryHunt();
}

void AHunterPlayerController::HandleWeaponExchange()
{
    AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetPawn());
    if (!Hunter) return;
    if (UBowWeaponComponent* Bow = Cast<UBowWeaponComponent>(Hunter->GetEquippedWeaponLogic()); Bow && Bow->HandleChargingInteract()) return;
    AWeaponDisplayStand* Nearest = nullptr;
    float BestDistance = TNumericLimits<float>::Max();
    for (TActorIterator<AWeaponDisplayStand> It(GetWorld()); It; ++It)
    {
        const float Distance = It->GetSquaredDistanceTo(Hunter);
        if (Distance < BestDistance && It->IsInReach(*Hunter))
        {
            Nearest = *It;
            BestDistance = Distance;
        }
    }
    if (Nearest) Nearest->Exchange(*Hunter);
}

void AHunterPlayerController::HandleCoatingSelection()
{
    AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetPawn());
    if (UBowWeaponComponent* Bow = Hunter ? Cast<UBowWeaponComponent>(Hunter->GetEquippedWeaponLogic()) : nullptr)
        Bow->CycleCoating();
}

void AHunterPlayerController::HandleMove(const FInputActionValue& Value)
{
    AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetPawn());
    if (Hunter)
    {
        Hunter->Move(Value.Get<FVector2D>());
    }
}

void AHunterPlayerController::HandleMoveStopped()
{
    if (AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetPawn()))
    {
        Hunter->Move(FVector2D::ZeroVector);
    }
}

void AHunterPlayerController::HandleLook(const FInputActionValue& Value)
{
    AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetPawn());
    if (Hunter)
    {
        Hunter->Look(Value.Get<FVector2D>());
    }
}

void AHunterPlayerController::HandleSprintStarted()
{
    if (AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetPawn()))
    {
        Hunter->SetSprintRequested(true);
    }
}

void AHunterPlayerController::HandleSprintStopped()
{
    if (AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetPawn()))
    {
        Hunter->SetSprintRequested(false);
    }
}

void AHunterPlayerController::HandleCombatPressed(EHunterCombatInput Input)
{
    if (AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetPawn()))
    {
        Hunter->CombatInputPressed(Input);
    }
}

void AHunterPlayerController::HandleCombatReleased(EHunterCombatInput Input)
{
    if (AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetPawn()))
    {
        Hunter->CombatInputReleased(Input);
    }
}

void AHunterPlayerController::HandleCombatCanceled(EHunterCombatInput Input)
{
    if (AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetPawn()))
    {
        Hunter->CombatInputCanceled(Input);
    }
}
