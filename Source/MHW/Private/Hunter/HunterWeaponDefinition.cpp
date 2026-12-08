#include "Hunter/HunterWeaponDefinition.h"

FName UHunterWeaponDefinition::GetGuardRecoilAction(EGuardRecoilLevel Level) const
{
	if (Level == EGuardRecoilLevel::None)
	{
		return NAME_None;
	}
	const FName* ActionName = GuardRecoilActions.Find(Level);
	return ActionName ? *ActionName : NAME_None;
}