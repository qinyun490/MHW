#include "UI/CombatHUD.h"
#include "Combat/TrainingDummy.h"
#include "EngineUtils.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Combat/MonsterActionRow.h"
#include "Combat/CombatDamageFeed.h"
#include "Styling/CoreStyle.h"
#include "Combat/Components/MonsterPartComponent.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "Combat/Em160AttributeSet.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Em160.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Hunter/HunterAttributeSet.h"
#include "Hunter/HunterCharacter.h"
#include "Hunter/HunterGameMode.h"
#include "Hunter/Weapons/ChargeBladeWeaponComponent.h"
#include "Hunter/Weapons/BowWeaponComponent.h"
#include "Rendering/DrawElements.h"
#include "TimerManager.h"
#include "Widgets/SWidget.h"

namespace
{
    constexpr float DamageNumberLifetime = 0.95f;
    FString CoatingName(EBowCoating Coating)
    {
        switch (Coating)
        {
        case EBowCoating::CloseRange: return TEXT("接击瓶");
        case EBowCoating::Pierce: return TEXT("贯穿瓶");
        default: return TEXT("无瓶");
        }
    }

    void UpdateBar(UProgressBar* Bar, UTextBlock* Label, float Value, float Max)
    {
        Bar->SetPercent(Max > 0.f ? FMath::Clamp(Value / Max, 0.f, 1.f) : 0.f);
        const FText Text = FText::Format(NSLOCTEXT("CombatHUD","Fraction","{0} / {1}"),
            FText::AsNumber(FMath::CeilToInt(Value)), FText::AsNumber(FMath::CeilToInt(Max)));
        if (!Text.EqualTo(Label->GetText())) Label->SetText(Text);
    }
}

void UHunterVitalsWidget::Refresh(const AHunterCharacter* Hunter)
{
    const auto* Stats = Hunter && Hunter->GetAbilitySystemComponent()
        ? Hunter->GetAbilitySystemComponent()->GetSet<UHunterAttributeSet>() : nullptr;
    SetVisibility(Stats ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (!Stats) return;
    UpdateBar(HealthBar, HealthValue, Stats->GetHealth(), Stats->GetMaxHealth());
    UpdateBar(StaminaBar, StaminaValue, Stats->GetStamina(), Stats->GetMaxStamina());
}

void UMonsterVitalsWidget::Refresh(const AEm160* Monster)
{
    const auto* Stats = Monster ? Monster->AttributeSet.Get() : nullptr;
    SetVisibility(Stats ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (!Stats) return;
    MonsterTitle->SetText(MonsterName);
    UpdateBar(HealthBar, HealthValue, Stats->GetHealth(), Stats->GetMaxHealth());
    const auto* State = Monster->MonsterState.Get();
    if (!State) return;
    FString Label;
    switch (State->GetState())
    {
        case EMonsterState::Dead: Label = TEXT("死亡"); break;
        case EMonsterState::Controlled: Label = TEXT("受控"); break;
        case EMonsterState::Searching: Label = TEXT("搜索"); break;
        case EMonsterState::Idle: Label = TEXT("待机"); break;
        default: Label = TEXT("战斗"); break;
    }
    if (State->GetState() != EMonsterState::Dead)
    {
        if (State->IsEnraged()) Label += TEXT(" · 愤怒");
        if (State->GetCombatMode() == EMonsterCombatMode::Exhausted) Label += TEXT(" · 疲惫");
        if (State->IsLiberated()) Label += TEXT(" · 解放");
    }
    StateLabel->SetText(FText::FromString(Label));
    const AHunterGameMode* Hunt = GetWorld()->GetAuthGameMode<AHunterGameMode>();
    if (!Hunt || Hunt->GetHuntTarget() != Monster) return;
    switch (Hunt->GetHuntPhase())
    {
        case EHuntPhase::Tracking:
            if (const APawn* Player = GetOwningPlayerPawn())
                StateLabel->SetText(FText::Format(NSLOCTEXT("CombatHUD","Approach","接近目标 · {0} 米"),
                    FText::AsNumber(FMath::RoundToInt(Player->GetDistanceTo(Monster) / 100.f))));
            break;
        case EHuntPhase::Fighting:
            MonsterTitle->SetText(FText::Format(NSLOCTEXT("CombatHUD","HuntTarget","讨伐{0}"), MonsterName));
            break;
        case EHuntPhase::Won:
        case EHuntPhase::Lost:
            MonsterTitle->SetText(Hunt->GetHuntPhase() == EHuntPhase::Won
                ? NSLOCTEXT("CombatHUD","HuntWon","讨伐成功") : NSLOCTEXT("CombatHUD","HuntLost","猎人力尽"));
            StateLabel->SetText(NSLOCTEXT("CombatHUD","RetryHunt","Enter / 手柄菜单键 · 再次挑战"));
            break;
    }
}

void UChargeBladeStatusWidget::Refresh(const UChargeBladeWeaponComponent* Blade)
{
    SetVisibility(Blade ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (!Blade) return;
    ShieldIcon->SetColorAndOpacity(Blade->IsShieldBoosted() ? ActiveTint : InactiveTint);
    SwordIcon->SetColorAndOpacity(Blade->IsSwordBoosted() ? ActiveTint : InactiveTint);
    AxeIcon->SetColorAndOpacity(Blade->IsAxeBoosted() ? ActiveTint : InactiveTint);
    EnergyBar->SetPercent(Blade->GetSwordEnergyRatio());
    PhialValue->SetText(FText::Format(NSLOCTEXT("CombatHUD","Phials","瓶  {0} / {1}"),
        FText::AsNumber(Blade->GetPhialCount()), FText::AsNumber(Blade->GetMaxPhialCount())));
}

void UCombatHUD::NativeConstruct()
{
    Super::NativeConstruct();
    if (auto* Feed = GetWorld()->GetSubsystem<UCombatDamageFeed>())
        Feed->OnDamageCommitted.AddUObject(this, &UCombatHUD::AddDamageNumber);
    Refresh();
    GetWorld()->GetTimerManager().SetTimer(RefreshTimer,this,&UCombatHUD::Refresh,.1f,true);
}

void UCombatHUD::NativeDestruct()
{
    if (auto* Feed = GetWorld() ? GetWorld()->GetSubsystem<UCombatDamageFeed>() : nullptr)
        Feed->OnDamageCommitted.RemoveAll(this);
    DamageNumbers.Reset();
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);
    Super::NativeDestruct();
}

void UCombatHUD::AddDamageNumber(const FAttackHitRequest& Request, const FAttackDamageResult& Result)
{
    if (!GetOwningPlayerPawn() || Request.Attacker.Get() != GetOwningPlayerPawn() ||
        !FMath::IsFinite(Result.ResolvedDamage) || Result.ResolvedDamage <= 0.f ||
        Request.Hit.ImpactPoint.ContainsNaN()) return;

    constexpr int32 MaxVisibleNumbers = 64;
    if (DamageNumbers.Num() >= MaxVisibleNumbers) DamageNumbers.RemoveAt(0);
    FNumberFormattingOptions Format;
    Format.SetMaximumFractionalDigits(2);
    FDamageNumber& Number = DamageNumbers.AddDefaulted_GetRef();
    Number.WorldPosition = Request.Hit.ImpactPoint;
    Number.Text = Result.ResolvedDamage < .01f ? NSLOCTEXT("CombatHUD","TinyDamage","<0.01")
        : FText::AsNumber(Result.ResolvedDamage, &Format);
    Number.bAdditional = Result.Stage == EAttackDamageStage::Additional;
    Number.HorizontalOffset = FMath::RandRange(-28.f, 28.f) + (Number.bAdditional ? 20.f : 0.f);
}

void UCombatHUD::NativeTick(const FGeometry& MyGeometry, float DeltaSeconds)
{
    Super::NativeTick(MyGeometry, DeltaSeconds);
    const bool bHadDamageNumbers = !DamageNumbers.IsEmpty();
    for (FDamageNumber& Number : DamageNumbers) Number.Age += DeltaSeconds;
    DamageNumbers.RemoveAll([](const FDamageNumber& Number) { return Number.Age >= DamageNumberLifetime; });
    TArray<FVector2D> Positions;
    TArray<FVector2D> Locks;
    ProjectAimMarkers(MyGeometry, Positions, Locks);
    const auto* Hunter = Cast<AHunterCharacter>(GetOwningPlayerPawn());
    const float PreviousAlpha = FocusReticleAlpha;
    FocusReticleAlpha = FMath::FInterpConstantTo(PreviousAlpha, Hunter && Hunter->IsAimRequested() ? 1.f : 0.f, DeltaSeconds, 8.f);
    const auto* Bow = Hunter ? Cast<UBowWeaponComponent>(Hunter->GetEquippedWeaponLogic()) : nullptr;
    const bool bWasScanning = bBowFocusScanning;
    bBowFocusScanning = Bow && Bow->IsScanningFocus();
    if (bWasScanning != bBowFocusScanning || PreviousAlpha != FocusReticleAlpha || bHadDamageNumbers || Positions != VisibleWoundPositions || Locks != BowLockPositions)
    {
        VisibleWoundPositions = MoveTemp(Positions);
        BowLockPositions = MoveTemp(Locks);
        if (const TSharedPtr<SWidget> Widget = GetCachedWidget())
            Widget->Invalidate(EInvalidateWidgetReason::Paint);
    }
}

void UCombatHUD::ProjectAimMarkers(const FGeometry& Geometry, TArray<FVector2D>& Wounds, TArray<FVector2D>& BowLocks) const
{
    const auto* Hunter = Cast<AHunterCharacter>(GetOwningPlayerPawn());
    const AEm160* Monster = MonsterTarget.Get();
    APlayerController* Player = GetOwningPlayer();
    if (!Player || !Hunter || !Hunter->IsAimRequested()) return;

    const FGeometry PlayerScreen = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(Player);
    const auto Project = [&](const FVector& Location, TArray<FVector2D>& ScreenPoints)
    {
        FVector2D Position;
        if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Player, Location, Position, true)) return;
        const FVector2D Absolute = PlayerScreen.LocalToAbsolute(Position);
        if (Geometry.IsUnderLocation(Absolute)) ScreenPoints.Add(Geometry.AbsoluteToLocal(Absolute));
    };
    TArray<FVector> Locations;
    if (const auto* Bow = Cast<UBowWeaponComponent>(Hunter->GetEquippedWeaponLogic()))
    {
        Bow->GetFocusLockLocations(Locations);
        for (const FVector& Location : Locations) Project(Location, BowLocks);
        Locations.Reset();
    }
    FVector EyeLocation;
    FRotator EyeRotation;
    Player->GetPlayerViewPoint(EyeLocation, EyeRotation);
    for (TActorIterator<ATrainingDummy> It(Player->GetWorld()); It; ++It)
    {
        FVector Point;
        if (It->GetOpenWoundLocation(Point) && It->IsWoundVisibleFrom(EyeLocation, Point, Hunter))
            Project(Point, Wounds);
    }
    if (!Monster || !Monster->MonsterParts || !Monster->MonsterState ||
        Monster->MonsterState->GetState() == EMonsterState::Dead) return;
    Monster->MonsterParts->GetOpenWoundLocations(Locations);
    if (Locations.IsEmpty()) return;

    for (const FVector& Location : Locations)
    {
        if (Monster->MonsterParts->IsWoundVisibleFrom(EyeLocation, Location, Hunter)) Project(Location, Wounds);
    }
}

int32 UCombatHUD::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
    FSlateWindowElementList& DrawElements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
    const int32 ContentLayer = Super::NativePaint(Args, Geometry, CullingRect, DrawElements, LayerId, Style, bParentEnabled);
    if (FocusReticleAlpha <= 0.f && VisibleWoundPositions.IsEmpty() && BowLockPositions.IsEmpty() && DamageNumbers.IsEmpty()) return ContentLayer;

    const FPaintGeometry PaintGeometry = Geometry.ToPaintGeometry();
    if (FocusReticleAlpha > 0.f && GetOwningPlayer())
    {
        const FGeometry Screen = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(GetOwningPlayer());
        const FVector2D Mid = Geometry.AbsoluteToLocal(Screen.LocalToAbsolute(Screen.GetLocalSize() * .5));
        const FVector2f Center(Mid);
        const bool bOverWound = VisibleWoundPositions.ContainsByPredicate([&](const FVector2D& P)
        {
            return FVector2D::DistSquared(P, Mid) <= 14.f * 14.f;
        });
        FLinearColor Ink = bOverWound ? FocusWoundColor : FLinearColor(.94f, .96f, .89f);
        Ink.A *= FocusReticleAlpha;
        const auto* Hunter = Cast<AHunterCharacter>(GetOwningPlayerPawn());
        const auto* Bow = Hunter ? Cast<UBowWeaponComponent>(Hunter->GetEquippedWeaponLogic()) : nullptr;
        const float Radius = Bow ? 12.f : 8.f;
        if (bBowFocusScanning)
        {
            const FVector2D Size = Screen.GetLocalSize();
            const float ScanRadius = FMath::Min(Size.X, Size.Y) * UBowWeaponComponent::FocusScanRadiusFraction;
            for (int32 Arc = 0; Arc < 8; ++Arc)
            {
                TArray<FVector2f> Points;
                for (int32 Step = 0; Step <= 10; ++Step)
                {
                    const float Angle = Arc * 45.f + Step * 3.8f + 3.5f;
                    Points.Add(Center + FVector2f(ScanRadius, 0.f).GetRotated(Angle));
                }
                FSlateDrawElement::MakeLines(DrawElements, ContentLayer + 2, PaintGeometry, Points,
                    ESlateDrawEffect::None, FLinearColor(.30f, .90f, .86f, FocusReticleAlpha), true, 2.f);
            }
        }
        for (int32 Index = 0; Index < 4; ++Index)
        {
            const FVector2f Axis = FVector2f(1, 0).GetRotated(45.f + Index * 90.f);
            const FVector2f Across(-Axis.Y, Axis.X);
            const FVector2f Tip = Center + Axis * Radius;
            const TArray<FVector2f> Points = {Tip + Axis * 3.f - Across * 3.f, Tip, Tip + Axis * 3.f + Across * 3.f};
            FSlateDrawElement::MakeLines(DrawElements, ContentLayer + 1, PaintGeometry, Points,
                ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, .8f * FocusReticleAlpha), true, 3.5f);
            FSlateDrawElement::MakeLines(DrawElements, ContentLayer + 2, PaintGeometry, Points,
                ESlateDrawEffect::None, Ink, true, 1.5f);
        }
    }
    for (const FVector2D& Position : VisibleWoundPositions)
    {
        const FVector2f Center(Position);
        const auto Stroke = [&](TArray<FVector2f> Points, const FLinearColor& Color)
        {
            for (FVector2f& Point : Points) Point += Center;
            FSlateDrawElement::MakeLines(DrawElements, ContentLayer + 1, PaintGeometry, Points,
                ESlateDrawEffect::None, FLinearColor(0.06f, 0.005f, 0.005f, 0.90f), true, 4.f);
            FSlateDrawElement::MakeLines(DrawElements, ContentLayer + 2, PaintGeometry, MoveTemp(Points),
                ESlateDrawEffect::None, Color, true, 2.f);
        };
        Stroke({{-5.f, -9.f}, {-12.f, 0.f}, {-5.f, 9.f}}, FocusWoundColor);
        Stroke({{5.f, -9.f}, {12.f, 0.f}, {5.f, 9.f}}, FocusWoundColor);
        Stroke({{4.f, -6.f}, {-1.f, -1.f}, {1.f, 1.f}, {-4.f, 6.f}}, FLinearColor(1.f, 0.65f, 0.42f));
    }
    for (const FVector2D& Position : BowLockPositions)
    {
        const FVector2f Center(Position);
        const float Radius = 18.f;
        const TArray<FVector2f> Diamond = {Center + FVector2f(0,-Radius), Center + FVector2f(Radius,0),
            Center + FVector2f(0,Radius), Center + FVector2f(-Radius,0), Center + FVector2f(0,-Radius)};
        FSlateDrawElement::MakeLines(DrawElements, ContentLayer + 3, PaintGeometry, Diamond,
            ESlateDrawEffect::None, FLinearColor(1.f,.68f,.12f), true, 2.f);
    }
    if (APlayerController* Player = GetOwningPlayer(); Player && !DamageNumbers.IsEmpty())
    {
        const FGeometry PlayerScreen = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(Player);
        for (const FDamageNumber& Number : DamageNumbers)
        {
            FVector2D Screen;
            if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Player, Number.WorldPosition, Screen, true)) continue;
            const FVector2D Absolute = PlayerScreen.LocalToAbsolute(Screen);
            if (!Geometry.IsUnderLocation(Absolute)) continue;
            const float Progress = Number.Age / DamageNumberLifetime;
            const FVector2D Position = Geometry.AbsoluteToLocal(Absolute)
                + FVector2D(Number.HorizontalOffset, -18.f - 52.f * Progress);
            FLinearColor Color = Number.bAdditional ? FLinearColor(1.f, .61f, .2f) : FLinearColor::White;
            Color.A = FMath::Clamp((1.f - Progress) * 2.f, 0.f, 1.f);
            FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", Number.bAdditional ? 17 : 22);
            Font.OutlineSettings.OutlineSize = 2;
            Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, Color.A);
            FSlateDrawElement::MakeText(DrawElements, ContentLayer + 4,
                Geometry.ToPaintGeometry(FVector2D(90.f, 30.f), FSlateLayoutTransform(Position)),
                Number.Text, Font, ESlateDrawEffect::None, Color);
        }
    }
    return ContentLayer + 4;
}

void UCombatHUD::SetMonsterTarget(AEm160* Target)
{
    MonsterTarget = Target;
    NextSearchTime = 0.;
}

void UCombatHUD::Refresh()
{
    const auto* Hunter = Cast<AHunterCharacter>(GetOwningPlayerPawn());
    HunterVitals->Refresh(Hunter);
    ChargeBladeStatus->Refresh(Hunter ? Cast<UChargeBladeWeaponComponent>(Hunter->GetEquippedWeaponLogic()) : nullptr);
    if (BowStatusLabel)
    {
        const auto* Bow = Hunter ? Cast<UBowWeaponComponent>(Hunter->GetEquippedWeaponLogic()) : nullptr;
        BowStatusLabel->SetVisibility(Bow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (Bow)
        {
            const FText Status = FText::FromString(FString::Printf(TEXT("技巧槽 %.1f / 3　%s\n待装 %s　当前 %s × %d"),
                Bow->GetTrickArrowGauge(), Bow->IsTracerReady() ? TEXT("引导箭已装填") : TEXT("普通箭"),
                *CoatingName(Bow->GetSelectedCoating()), *CoatingName(Bow->GetLoadedCoating()),
                Bow->GetCoatingShotsRemaining()));
            if (!Status.EqualTo(BowStatusLabel->GetText())) BowStatusLabel->SetText(Status);
        }
    }
    if (const AHunterGameMode* Hunt = GetWorld()->GetAuthGameMode<AHunterGameMode>(); Hunt && Hunt->GetHuntTarget())
        MonsterTarget = Hunt->GetHuntTarget();
    if (Hunter && !MonsterTarget.IsValid() && GetWorld()->GetTimeSeconds() >= NextSearchTime)
    {
        NextSearchTime = GetWorld()->GetTimeSeconds() + 1.;
        double Best = TNumericLimits<double>::Max();
        for (TActorIterator<AEm160> It(GetWorld()); It; ++It)
        {
            const double Distance = FVector::DistSquared(Hunter->GetActorLocation(), It->GetActorLocation());
            if (Distance < Best) { Best = Distance; MonsterTarget = *It; }
        }
    }
    MonsterVitals->Refresh(MonsterTarget.Get());
    const auto ShowAction = [](UTextBlock* Label, const FText& Format, FName Name, const FText& DisplayName)
    {
        if (!Label) return;
        const FText Value = Name.IsNone() ? NSLOCTEXT("CombatHUD","NoAction","—") : FText::FromName(Name);
        const FText Text = FText::Format(Format, DisplayName.IsEmpty() ? Value : DisplayName);
        if (!Text.EqualTo(Label->GetText())) Label->SetText(Text);
    };
    const FHunterActionRow* HunterAction = Hunter ? Hunter->GetCurrentActionData() : nullptr;
    const FText ClashPrompt = Hunter ? Hunter->GetPowerClashPrompt() : FText::GetEmpty();
    ShowAction(HunterActionLabel, NSLOCTEXT("CombatHUD","HunterAction","猎人招式　{0}"),
        Hunter ? Hunter->GetActiveActionName() : NAME_None, !ClashPrompt.IsEmpty() ? ClashPrompt :
            (HunterAction ? HunterAction->DisplayActionName : FText::GetEmpty()));
    const FMonsterActionRow* Action = MonsterTarget.IsValid() ? MonsterTarget->GetCurrentActionData() : nullptr;
    ShowAction(MonsterActionLabel, NSLOCTEXT("CombatHUD","MonsterAction","怪物招式　{0}"),
        Action && Action->Montage ? Action->Montage->GetFName() : NAME_None, FText::GetEmpty());
}
