#include "Hunter/Weapons/HunterWeaponComponent.h"
#include "Hunter/HunterActionRow.h"


UHunterWeaponComponent::UHunterWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UHunterWeaponComponent::HandleActionEvent(FName EventName)
{
	// 保留既有通知名；支付结果只约束附加效果，不约束基础攻击。
	if (EventName == FName(TEXT("Hunter.CommitResource")) && bHasActiveAction)
	{
		if (!bEffectPaymentAttempted)
		{
			bEffectPaymentAttempted = true;
			bEffectPaymentSucceeded = TrySpendResource(ActiveEffectCost);
		}
		return true;
	}
	return false;
}

void UHunterWeaponComponent::BuildAdditionalHitDamage(const FHunterActionRow& Action, const FHitResult& Hit, TArray<FAttackDamageEntry>& OutDamage) const
{
	OutDamage.Reset();
}

void UHunterWeaponComponent::HandleBaseHitCommitted(const FHunterActionRow& Action, const FHitResult& Hit)
{
}

void UHunterWeaponComponent::BeginAction(const FHunterActionRow& Action)
{
	// 切招只重置基类资源记录，不调用派生类的终止清理。
	UHunterWeaponComponent::EndAction();
	ActiveEffectCost = Action.WeaponResourceCost;
	bHasActiveAction = true;
}

void UHunterWeaponComponent::EndAction()
{
	ActiveEffectCost = 0;
	bEffectPaymentAttempted = false;
	bEffectPaymentSucceeded = false;
	bHasActiveAction = false;
}

bool UHunterWeaponComponent::CanExecuteAction(const FHunterActionRow& Action) const
{
    if (!SupportsActionPlayback(Action.Playback) ||
        (!Action.AllowedStartPoses.IsEmpty() && !Action.AllowedStartPoses.Contains(GetWeaponPose())))
    {
        return false;
    }
	if (Action.WeaponResourceCost < 0)
	{
		return false;
	}
	for (FName StateName : Action.RequiredWeaponStates)
	{
		if (!HasWeaponState(StateName))
		{
			return false;
		}
	}
	for (FName StateName : Action.BlockedWeaponStates)
	{
		if (HasWeaponState(StateName))
		{
			return false;
		}
	}
	return true;
}

bool UHunterWeaponComponent::HasWeaponState(FName StateName) const
{
	return false;
}

bool UHunterWeaponComponent::CanSpendResource(int32 Amount) const
{
	return Amount == 0;
}

bool UHunterWeaponComponent::TrySpendResource(int32 Amount)
{
	return Amount == 0;
}

void UHunterWeaponComponent::OnActionStarted(const FHunterActionRow& Action)
{
}

bool UHunterWeaponComponent::GetActionAimTarget(FVector& OutTargetPoint) const
{
	return false;
}

void UHunterWeaponComponent::PrepareChargeResult(const FHunterActionRow& ChargeAction, double ChargeDuration)
{
}

void UHunterWeaponComponent::UpdateChargeProgress(const FHunterActionRow& ChargeAction, double ChargeDuration)
{
}

void UHunterWeaponComponent::OnChargeEnded()
{
}

bool UHunterWeaponComponent::TryBuildContactDamage(const FHunterActionRow& Action, const FHitResult& Hit, uint32 WindowSerial, double FirstBodyHitTime, FAttackDamageEntry& OutEntry)
{
	return false;
}

void UHunterWeaponComponent::OnContactDamageCommitted(AActor* Target, uint32 WindowSerial)
{
}
