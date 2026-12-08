#include "Hunter/Weapons/ChargeBladeWeaponComponent.h"
#include "Engine/World.h"
#include "Hunter/HunterActionRow.h"
#include "Hunter/HunterCharacter.h"
#include "Engine/HitResult.h"
#include "Components/MaterialBillboardComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

UChargeBladeWeaponComponent::UChargeBladeWeaponComponent()
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/BP/Hunter/特效/M_红斧锯击火屑.M_红斧锯击火屑"));
	SawSparkMaterial = Material.Object;
}

void UChargeBladeWeaponComponent::PlaySawContactFeedback(const FHitResult& Hit)
{
	UWorld* World = GetWorld();
	AActor* Hunter = GetOwner();
	if (!World || !Hunter || World->GetNetMode() == NM_DedicatedServer) return;

	// 窗口使用胶囊扫掠。初始重叠时 ImpactPoint 可能在肉里，沿同一受击骨骼找靠猎人一侧的表面。
	const FVector Outward = (Hunter->GetActorLocation() - Hit.ImpactPoint).GetSafeNormal();
	FVector Contact = Hit.ImpactPoint;
	if (Hit.bStartPenetrating && Hit.GetComponent())
	{
		FVector Surface;
		if (Hit.GetComponent()->GetClosestPointOnCollision(Contact + Outward * 36.f, Surface, Hit.BoneName) > 0.f)
			Contact = Surface;
	}
	Contact += Outward * 3.f;
	if (!SawSparkMaterial) return;

	auto* Spark = NewObject<UMaterialBillboardComponent>(Hunter);
	auto* Material = UMaterialInstanceDynamic::Create(SawSparkMaterial, Spark);
	Material->SetScalarParameterValue(TEXT("Start"), World->GetTimeSeconds());
	Material->SetScalarParameterValue(TEXT("Seed"), FMath::FRand());
	Spark->ComponentTags.Add(TEXT("AxeSawSpark"));
	Spark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Spark->SetGenerateOverlapEvents(false);
	Spark->SetCanEverAffectNavigation(false);
	Spark->SetWorldLocation(Contact);
	Spark->AddElement(Material, nullptr, false, 32.f, 32.f, nullptr);
	Spark->RegisterComponent();
	FTimerHandle Lifetime;
	World->GetTimerManager().SetTimer(Lifetime, FTimerDelegate::CreateWeakLambda(Spark, [Spark]()
	{
		Spark->DestroyComponent();
	}), .18f, false);
}

namespace ChargeBladeBuffs
{
	const FName ShieldBoost(TEXT("盾斧.强化.红盾"));
	const FName SwordBoost(TEXT("盾斧.强化.红剑"));
	const FName AxeBoost(TEXT("盾斧.强化.红斧"));
}

namespace ChargeBladeForms
{
	const FName SwordForm(TEXT("盾斧.形态.剑盾"));
	const FName AxeForm(TEXT("盾斧.形态.斧"));
}

namespace ChargeBladeActionEvents
{
	const FName ActivateShieldBoost(TEXT("盾斧.事件.开启红盾"));
	const FName LoadPhials(TEXT("盾斧.事件.装瓶"));
	const FName ActivateSwordBoost(TEXT("盾斧.事件.开启红剑"));
	const FName EnterSwordForm(TEXT("盾斧.事件.切换剑盾"));
	const FName EnterAxeForm(TEXT("盾斧.事件.切换斧"));
	const FName ActivateAxeBoost(TEXT("盾斧.事件.开启红斧"));
}

bool UChargeBladeWeaponComponent::HandleActionEvent(FName EventName)
{
	if (EventName == ChargeBladeActionEvents::ActivateShieldBoost)
	{
		ActivateShieldBoost();
		return true;
	}

	if (EventName == ChargeBladeActionEvents::ActivateSwordBoost)
	{
		ActivateSwordBoost();
		return true;
	}

	if (EventName == ChargeBladeActionEvents::EnterSwordForm)
	{
		WeaponForm = EChargeBladeForm::SwordAndShield;
		return true;
	}

	if (EventName == ChargeBladeActionEvents::EnterAxeForm)
	{
		WeaponForm = EChargeBladeForm::Axe;
		return true;
	}

	if (EventName == ChargeBladeActionEvents::LoadPhials)
	{
		LoadPhials();
		return true;
	}

	if (EventName == ChargeBladeActionEvents::ActivateAxeBoost)
	{
		ActivateAxeBoost();
		return true;
	}
	return Super::HandleActionEvent(EventName);
}

bool UChargeBladeWeaponComponent::SupportsActionPlayback(EHunterActionPlayback Playback) const
{
	return Super::SupportsActionPlayback(Playback) ||
		Playback == EHunterActionPlayback::GuardRecoil ||
		(Playback == EHunterActionPlayback::HeldShield && CanUseNormalGuard());
}

void UChargeBladeWeaponComponent::BeginAction(const FHunterActionRow& Action)
{
	Super::BeginAction(Action);
	bShieldBoostedAtActionStart = bShieldBoosted;
	ShieldPose = Action.Playback == EHunterActionPlayback::HeldShield
		? EHunterWeaponPose::RaisingShield
		: EHunterWeaponPose::Normal;
}

void UChargeBladeWeaponComponent::EnterHeldGuardPose()
{
	ShieldPose = EHunterWeaponPose::Guarding;
}

void UChargeBladeWeaponComponent::EndAction()
{
	ShieldPose = EHunterWeaponPose::Normal;
	bShieldBoostedAtActionStart = false;
	Super::EndAction();
}

EHunterWeaponPose UChargeBladeWeaponComponent::GetWeaponPose() const
{
	return CanUseNormalGuard() ? ShieldPose : EHunterWeaponPose::Normal;
}

void UChargeBladeWeaponComponent::BuildAdditionalHitDamage(const FHunterActionRow& Action, const FHitResult& Hit, TArray<FAttackDamageEntry>& OutDamage) const
{
	OutDamage.Reset();
	FAttackDamageEntry Entry;
	if (Action.ChargeBladeForm == EChargeBladeForm::Axe && WeaponForm == EChargeBladeForm::Axe && (bAxeBoosted || Action.bAutomaticAxeSaw))
	{
		Entry.IncomingDamage = Action.AxeSawDamage;
		Entry.FeedbackId = TEXT("盾斧.红斧首击追加");
	}
	else if (Action.ChargeBladeForm == EChargeBladeForm::SwordAndShield && bSwordBoosted)
	{
		Entry.IncomingDamage = Action.SwordBoostBonusDamage;
		Entry.FeedbackId = TEXT("盾斧.红剑追加");
	}
	else
	{
		return;
	}
	if (FMath::IsFinite(Entry.IncomingDamage) && Entry.IncomingDamage > 0.f)
	{
		OutDamage.Add(Entry);
	}
}

void UChargeBladeWeaponComponent::HandleBaseHitCommitted(const FHunterActionRow& Action, const FHitResult& Hit)
{
	if (Action.ChargeBladeForm == EChargeBladeForm::SwordAndShield)
	{
		AddSwordEnergy(Action.WeaponEnergyGainOnHit);
	}
}

void UChargeBladeWeaponComponent::AddSwordEnergy(float Amount)
{
	if (!FMath::IsFinite(Amount) || Amount <= 0.f)
	{
		return;
	}
	SwordEnergy = FMath::Clamp(SwordEnergy + Amount, 0.f, MaxSwordEnergy);
}

bool UChargeBladeWeaponComponent::CanSpendResource(int32 Amount) const
{
	return Amount >= 0 && PhialUnits >= Amount;
}

bool UChargeBladeWeaponComponent::TrySpendResource(int32 Amount)
{
	if (!CanSpendResource(Amount))
	{
		return false;
	}
	PhialUnits -= Amount;
	return true;
}

int32 UChargeBladeWeaponComponent::GetLoadablePhialUnits() const
{
	if (SwordEnergy >= RedEnergyThreshold)
	{
		return 10;
	}
	if (SwordEnergy >= YellowEnergyThreshold)
	{
		return 6;
	}
	return 0;
}

void UChargeBladeWeaponComponent::LoadPhials()
{
	const int32 LoadUnits = GetLoadablePhialUnits();
	if (LoadUnits <= 0)
	{
		return;
	}

	// 目前只实现普通瓶，溢出部分截掉；强化瓶后续接入。
	PhialUnits = FMath::Min(PhialUnits + LoadUnits, MaxPhialUnits);
	SwordEnergy = 0.f;
}

void UChargeBladeWeaponComponent::ActivateSwordBoost()
{
	// Use the shield state captured when the release action started.
	if (!bShieldBoostedAtActionStart)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (!FMath::IsFinite(SwordBoostDuration) || SwordBoostDuration <= 0.f)
	{
		ClearSwordBoost();
		return;
	}
	bSwordBoosted = true;
	World->GetTimerManager().SetTimer(SwordBoostTimer,this, &UChargeBladeWeaponComponent::ClearSwordBoost, SwordBoostDuration,false);
}

bool UChargeBladeWeaponComponent::HasWeaponState(FName StateName) const
{
	if (StateName == ChargeBladeBuffs::ShieldBoost)
	{
		return bShieldBoosted;
	}

	if (StateName == ChargeBladeBuffs::SwordBoost)
	{
		return bSwordBoosted;
	}

	if (StateName == ChargeBladeForms::SwordForm)
	{
		return WeaponForm == EChargeBladeForm::SwordAndShield;
	}

	if (StateName == ChargeBladeForms::AxeForm)
	{
		return WeaponForm == EChargeBladeForm::Axe;
	}
	
	if (StateName == ChargeBladeBuffs::AxeBoost)
	{
		return bAxeBoosted;
	}

	return Super::HasWeaponState(StateName);
}

void UChargeBladeWeaponComponent::ClearSwordBoost()
{
	bSwordBoosted = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SwordBoostTimer);
	}
}

void UChargeBladeWeaponComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearSwordBoost();
	ClearShieldBoost();
	ClearAxeBoost();
	Super::EndPlay(EndPlayReason);
}

void UChargeBladeWeaponComponent::ActivateShieldBoost()
{
	if (PhialUnits <= 0)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (!FMath::IsFinite(ShieldBoostSecondsPerPhial) || ShieldBoostSecondsPerPhial <= 0.f
		|| !FMath::IsFinite(MaxShieldBoostDuration) || MaxShieldBoostDuration <= 0.f)
	{
		return;
	}

	FTimerManager& TimerManager = World->GetTimerManager();
	const float RemainingTime = FMath::Max(TimerManager.GetTimerRemaining(ShieldBoostTimer), 0.f);
	const float AddedTime = PhialUnits * 0.5f * ShieldBoostSecondsPerPhial;
	const float NewDuration = FMath::Min(RemainingTime + AddedTime, MaxShieldBoostDuration);

	// 动画事件生效时才消耗瓶；上限之外的时间不保留。
	PhialUnits = 0;
	bShieldBoosted = true;
	TimerManager.SetTimer(ShieldBoostTimer, this, &UChargeBladeWeaponComponent::ClearShieldBoost, NewDuration, false);
}

void UChargeBladeWeaponComponent::ClearShieldBoost()
{
	bShieldBoosted = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ShieldBoostTimer);
	}
}

void UChargeBladeWeaponComponent::ActivateAxeBoost()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (!FMath::IsFinite(AxeBoostDuration) || AxeBoostDuration <= 0.f)
	{
		return;
	}
	bAxeBoosted = true;
	World->GetTimerManager().SetTimer(AxeBoostTimer,this, &UChargeBladeWeaponComponent::ClearAxeBoost,AxeBoostDuration,false);
}

void UChargeBladeWeaponComponent::ClearAxeBoost()
{
	bAxeBoosted = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AxeBoostTimer);
	}
}

bool UChargeBladeWeaponComponent::CanSawOnContact(const FHunterActionRow& Action) const
{
	const AHunterCharacter* Hunter = Cast<AHunterCharacter>(GetOwner());
	return WeaponForm == EChargeBladeForm::Axe && Action.ChargeBladeForm == EChargeBladeForm::Axe
		&& (Action.bAutomaticAxeSaw || (bAxeBoosted && Hunter && Hunter->IsActionInputStillHeld()))
		&& FMath::IsFinite(Action.AxeSawDamage) && Action.AxeSawDamage > 0.f
		&& FMath::IsFinite(Action.AxeSawInterval) && Action.AxeSawInterval > 0.f && Action.AxeSawMaxHitsPerWindow > 0;
}

bool UChargeBladeWeaponComponent::TryBuildContactDamage(const FHunterActionRow& Action, const FHitResult& Hit, uint32 WindowSerial, double FirstBodyHitTime, FAttackDamageEntry& OutEntry)
{
	if (AxeSawWindowSerial != WindowSerial)
	{
		AxeSawWindowSerial = WindowSerial;
		AxeSawTargets.Reset();
	}
	if (!CanSawOnContact(Action))
	{
		return false;
	}

	AActor* Target = Hit.GetActor();
	UWorld* World = GetWorld();
	if (!IsValid(Target) || !World)
	{
		return false;
	}
	const TWeakObjectPtr<AActor> TargetKey(Target);
	const FAxeSawTargetState* State = AxeSawTargets.Find(TargetKey);
	const double LastHitTime = State ? State->LastHitTime : FirstBodyHitTime;
	if ((State && State->HitCount >= Action.AxeSawMaxHitsPerWindow) ||
		World->GetTimeSeconds() - LastHitTime < Action.AxeSawInterval)
	{
		return false;
	}
	OutEntry.IncomingDamage = Action.AxeSawDamage;
	OutEntry.FeedbackId = FName(TEXT("盾斧.红斧锯击"));
	return true;
}

bool UChargeBladeWeaponComponent::HasFinishedSawContact(AActor* Target, int32 MaxHits) const
{
	const FAxeSawTargetState* State = AxeSawTargets.Find(TWeakObjectPtr<AActor>(Target));
	return State && State->HitCount >= MaxHits;
}

void UChargeBladeWeaponComponent::OnContactDamageCommitted(AActor* Target, uint32 WindowSerial)
{
	if (WindowSerial != AxeSawWindowSerial || !IsValid(Target))
	{
		return;
	}
	FAxeSawTargetState& State = AxeSawTargets.FindOrAdd(TWeakObjectPtr<AActor>(Target));
	++State.HitCount;
	State.LastHitTime = GetWorld()->GetTimeSeconds();
}

FGuardMultipliers UChargeBladeWeaponComponent::GetGuardMultipliers(bool bPerfect) const
{
	FGuardMultipliers Result = bPerfect ? PerfectGuard : NormalGuard;

	if (bShieldBoosted)
	{
		Result.DamageMultiplier *= RedShieldGuard.DamageMultiplier;
		Result.RecoilMultiplier *= RedShieldGuard.RecoilMultiplier;
	}

	Result.DamageMultiplier = FMath::Clamp(Result.DamageMultiplier, 0.f, 1.f);
	Result.RecoilMultiplier = FMath::Max(0.f, Result.RecoilMultiplier);
	return Result;
}

EGuardRecoilLevel UChargeBladeWeaponComponent::GetGuardRecoilLevel(float Impact) const
{
	if (Impact <= 0.f) return EGuardRecoilLevel::None;
	if (Impact >= LargeRecoilThreshold) return EGuardRecoilLevel::Large;
	if (Impact >= MediumRecoilThreshold) return EGuardRecoilLevel::Medium;
	return EGuardRecoilLevel::Small;
}

float UChargeBladeWeaponComponent::GetGuardStaminaCost(EGuardRecoilLevel Level) const
{
	switch (Level)
	{
		case EGuardRecoilLevel::Small:  return SmallRecoilStaminaCost;
		case EGuardRecoilLevel::Medium: return MediumRecoilStaminaCost;
		case EGuardRecoilLevel::Large:  return LargeRecoilStaminaCost;
		default:                       return 0.f;
	}
}

