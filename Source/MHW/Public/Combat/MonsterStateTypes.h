#pragma once

#include "CoreMinimal.h"
#include "MonsterStateTypes.generated.h"

// 主状态：决定主行为树进入哪个分支。
// 保留原有四个值的顺序，新增状态放在后面。
UENUM(BlueprintType)
enum class EMonsterState : uint8
{
	Idle       UMETA(DisplayName = "待机"),
	Combat     UMETA(DisplayName = "战斗"),
	Controlled UMETA(DisplayName = "受控"),
	Dead       UMETA(DisplayName = "死亡"),
	Searching  UMETA(DisplayName = "搜索"),
	Special    UMETA(DisplayName = "特殊行为")
};

// 解放形态独立于愤怒/疲惫。保留枚举标识以兼容已保存资源。
UENUM(BlueprintType)
enum class EMonsterEnergyMode : uint8
{
	Normal         UMETA(DisplayName = "普通"),
	DragonEnhanced UMETA(DisplayName = "锁刃解放")
};

UENUM(BlueprintType)
enum class EArkveldBladeForm : uint8
{
    Closed UMETA(DisplayName = "双侧闭合"),
    Left UMETA(DisplayName = "左侧强化"),
    Right UMETA(DisplayName = "右侧强化"),
    Both UMETA(DisplayName = "双侧强化")
};

// 受控原因：决定播放哪一种反应。
UENUM(BlueprintType)
enum class EMonsterControlType : uint8
{
	None      UMETA(DisplayName = "无"),
	Flinch    UMETA(DisplayName = "小硬直"),
	Topple    UMETA( DisplayName = "倒地"),
	Stun      UMETA(Hidden, DisplayName = "眩晕"),
	Paralysis UMETA(Hidden, DisplayName = "麻痹"),
	Sleep     UMETA(Hidden, DisplayName = "睡眠"),
	Trap      UMETA(Hidden, DisplayName = "陷阱")
};

UENUM(BlueprintType)
enum class EArkveldHitReaction : uint8
{
    Flinch UMETA(DisplayName="普通硬直"),
    EnhancedFlinch UMETA(DisplayName="强化硬直"),
    Topple UMETA(DisplayName="普通倒地"),
    EnhancedTopple UMETA(DisplayName="强化倒地"),
    LeftBladeSuppressed UMETA(DisplayName="左锁刃强化解除"),
    RightBladeSuppressed UMETA(DisplayName="右锁刃强化解除"),
    LiberationEnded UMETA(DisplayName="双侧解除解放")
};

// 一次性的特殊动作，不是长期战斗模式。
UENUM(BlueprintType)
enum class EMonsterSpecialAction : uint8
{
	None         UMETA(DisplayName = "无"),
	AlertRoar    UMETA(DisplayName = "发现目标吼叫"),
	EnrageRoar   UMETA(DisplayName = "入怒吼叫"),
	EnterEnergy  UMETA(DisplayName = "锁刃解放吼叫"),
	AbsorbEnergy UMETA(Hidden)
};
// 愤怒与主状态独立，硬直期间可保留。
UENUM(BlueprintType)
enum class EMonsterCombatMode : uint8
{
    Normal UMETA(DisplayName = "普通"),
    Enraged UMETA(DisplayName = "强化愤怒"),
    Exhausted UMETA(DisplayName = "疲倦")
};
