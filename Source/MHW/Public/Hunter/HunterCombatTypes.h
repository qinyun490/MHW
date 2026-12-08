#pragma once

#include "CoreMinimal.h"
#include "HunterCombatTypes.generated.h"

UENUM(BlueprintType)
enum class EChargeBladeForm : uint8
{
	SwordAndShield UMETA(DisplayName = "剑盾"),
	Axe            UMETA(DisplayName = "斧")
};

UENUM(BlueprintType)
enum class EHunterCombatInput : uint8
{
	Primary      UMETA(DisplayName = "主操作"),
	Secondary    UMETA(DisplayName = "次操作"),
	WeaponSpecial UMETA(DisplayName = "武器特殊操作"),
	Aim          UMETA(DisplayName = "瞄准或集中"),
	Evade        UMETA(DisplayName = "回避"),
	PrimarySecondary UMETA(DisplayName = "主操作与次操作组合"),
	ToggleWeapon UMETA(DisplayName = "收刀／拔刀"),
	FocusStrike UMETA(DisplayName = "集中弱点攻击")
};

UENUM(BlueprintType)
enum class EHunterWeaponCarryState : uint8
{
	Sheathed UMETA(DisplayName = "收刀"),
	Drawn UMETA(DisplayName = "持武")
};


struct FHunterInputState
{
	bool bHeld = false;
	double PressedTime = 0.0;
};

// 游戏确认的姿势；集中键单独记录，因此可以边集中边拉弓。
UENUM(BlueprintType)
enum class EHunterWeaponPose : uint8
{
    Normal UMETA(DisplayName = "普通姿态"),
    RaisingShield UMETA(DisplayName = "举盾中"),
    Guarding UMETA(DisplayName = "持续防御"),
    BowCharge UMETA(DisplayName = "拉弓蓄力")
};

UENUM(BlueprintType)
enum class EHunterActionPlayback : uint8
{
    Montage UMETA(DisplayName = "一次性蒙太奇"),
    HeldShield UMETA(DisplayName = "持续举盾"),
    HeldBowCharge UMETA(DisplayName = "持续拉弓"),
	GuardRecoil   UMETA(DisplayName = "防御后退")
};

UENUM(BlueprintType)
enum class EHunterEvadeStyle : uint8
{
    None UMETA(DisplayName = "无"),
    Roll UMETA(DisplayName = "翻滚"),
    Sidestep UMETA(DisplayName = "滑步"),
	PerfectEvade UMETA(DisplayName = "精准滑步成功动作")
};

UENUM(BlueprintType)
enum class EHunterInputPhase : uint8
{
	Pressed  UMETA(DisplayName = "按下"),
	Released UMETA(DisplayName = "松开")
};

UENUM(BlueprintType)
enum class EHunterMoveCondition : uint8
{
    Any      UMETA(DisplayName = "不限"),
    NoInput  UMETA(DisplayName = "无方向输入"),
    Forward  UMETA(DisplayName = "向前"),
    Backward UMETA(DisplayName = "向后"),
    Left     UMETA(DisplayName = "向左"),
    Right    UMETA(DisplayName = "向右")
};

// 一次输入发生时记录的信息。
struct FHunterInputRequest
{
    EHunterCombatInput Input = EHunterCombatInput::Primary;
    EHunterInputPhase Phase = EHunterInputPhase::Pressed;
	
    double EventTime = 0.0;
    double HeldDuration = 0.0;
    // 输入发生时，哪些操作处于保持状态。
    TSet<EHunterCombatInput> HeldInputs;
    // 世界空间中的移动意图，后续也可用于步伐方向。
    FVector MoveWorldDirection = FVector::ZeroVector;
    // 相对于角色朝向，用于招式规则匹配。
    EHunterMoveCondition MoveDirection = EHunterMoveCondition::NoInput;
};

USTRUCT(BlueprintType)
struct MHW_API FHunterActionRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "输入", meta = (DisplayName = "触发操作"))
	EHunterCombatInput Input = EHunterCombatInput::Primary;
	
	// 仅用于当前动作的派生；开启后不要求重新按下，按规则顺序检查保持状态。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "输入", meta = (DisplayName = "使用持续按住判定"))
	bool bUseHeldInput = false;

	// 保持规则忽略 Phase；普通规则仍按按下或松开匹配。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "输入", meta = (DisplayName = "按下或松开", EditCondition = "!bUseHeldInput"))
	EHunterInputPhase Phase = EHunterInputPhase::Pressed;

	// 从派生窗口内条件满足时开始计时。0 表示立即派生，窗口外的时间不计入。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "输入", meta = (DisplayName = "派生窗口内所需按住时长", EditCondition = "bUseHeldInput", ClampMin = "0", Units = "s"))
	float RequiredHoldTime = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "输入", meta = (DisplayName = "移动方向条件"))
	EHunterMoveCondition MoveCondition = EHunterMoveCondition::Any;

	// 这些操作必须全部处于保持状态。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "输入", meta = (DisplayName = "必须按住的操作"))
	TArray<EHunterCombatInput> RequiredHeldInputs;

	// 这些操作不能处于保持状态。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "输入", meta = (DisplayName = "禁止按住的操作"))
	TArray<EHunterCombatInput> BlockedHeldInputs;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "招式", meta = (DisplayName = "目标招式行名"))
	FName ActionName = NAME_None;
	
	// 松开时，至少保持多久才匹配。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "输入", meta = (DisplayName = "最短按住时长", ClampMin = "0", Units = "s"))
	float MinHeldDuration = 0.f;

	// 松开时，保持时间必须小于此值；0 表示不限制上限。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "输入", meta = (DisplayName = "按住时长上限", ClampMin = "0", Units = "s"))
	float MaxHeldDuration = 0.f;
};

UENUM(BlueprintType)
enum class EHunterChargeLimitBehavior : uint8
{
	KeepHolding UMETA(DisplayName = "继续保持"),
	AutoRelease UMETA(DisplayName = "自动释放")
};

USTRUCT(BlueprintType)
struct MHW_API FHunterChargeReleaseRule
{
	GENERATED_BODY()

	// 有效蓄力时间的下限，包含此值。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力", meta = (DisplayName = "最低蓄力时长", ClampMin = "0", Units = "s"))
	float MinChargeTime = 0.f;

	// 上限不包含此值；0 表示没有上限。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力", meta = (DisplayName = "蓄力时长上限", ClampMin = "0", Units = "s"))
	float MaxChargeTime = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力", meta = (DisplayName = "目标招式行名"))
	FName ActionName = NAME_None;
};

UENUM(BlueprintType)
enum class EHunterChargeEvaluation : uint8
{
	ElapsedTime UMETA(DisplayName = "有效时间"),
	AnimationWindow UMETA(DisplayName = "动画成功窗口")
};

USTRUCT(BlueprintType)
struct MHW_API FHunterChargeSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力", meta = (DisplayName = "启用蓄力"))
	bool bEnabled = false;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力", meta = (ClampMin = "0", DisplayName = "每秒蓄力耐力消耗"))
	float StaminaCostPerSecond = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力", meta = (DisplayName = "蓄力按键"))
	EHunterCombatInput HoldInput = EHunterCombatInput::Primary;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力", meta = (DisplayName = "松开派生规则"))
	TArray<FHunterChargeReleaseRule> ReleaseRules;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力", meta = (DisplayName = "蓄力达到上限时的处理"))
	EHunterChargeLimitBehavior LimitBehavior = EHunterChargeLimitBehavior::KeepHolding;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力", meta = (DisplayName = "自动释放时间", ClampMin = "0", Units = "s"))
	float AutoReleaseTime = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力", meta = (DisplayName = "自动释放招式"))
	FName AutoReleaseAction = NAME_None;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力", meta = (DisplayName = "蓄力判定方式"))
	EHunterChargeEvaluation Evaluation = EHunterChargeEvaluation::ElapsedTime;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力 · 判定窗口", meta = (DisplayName = "提前松开招式"))
	FName EarlyReleaseAction = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力 · 判定窗口", meta = (DisplayName = "窗口内松开招式"))
	FName SuccessReleaseAction = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力 · 判定窗口", meta = (DisplayName = "超时释放招式"))
	FName TimeoutReleaseAction = NAME_None;
	// 派生窗口内允许的蓄力阶段按下／松开派生。
    // 支持输入层识别出的主次组合；暂不使用保持规则。
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力 · 输入", meta = (DisplayName = "蓄力期间的输入派生规则"))
    TArray<FHunterActionRule> InputRules;
	
};

