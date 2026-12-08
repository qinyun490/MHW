#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Combat/AttackHitTypes.h"
#include "Hunter/HunterCombatTypes.h"
#include "HunterActionRow.generated.h"

class UAnimMontage;
class UStaticMesh;
class UBlendSpace;

UENUM(BlueprintType)
enum class EHunterWeaponPart : uint8
{
    MainWeapon UMETA(DisplayName = "剑／主武器"),
    Shield UMETA(DisplayName = "盾"),
    Bow UMETA(DisplayName = "弓")
};

USTRUCT(BlueprintType)
struct MHW_API FHunterPartMontage
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "动画", meta = (DisplayName = "武器部件"))
    EHunterWeaponPart Part = EHunterWeaponPart::MainWeapon;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "动画", meta = (DisplayName = "部件蒙太奇"))
    TObjectPtr<UAnimMontage> Montage = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "动画", meta = (DisplayName = "限制盾斧起手形态"))
    bool bFilterByStartForm = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "动画", meta = (DisplayName = "招式开始时的形态", EditCondition = "bFilterByStartForm"))
    EChargeBladeForm RequiredStartForm = EChargeBladeForm::SwordAndShield;
};

UENUM(BlueprintType)
enum class EBowShotTiming : uint8
{
	ActionStarted UMETA(DisplayName = "动作开始时发射"),
	AnimationNotify UMETA(DisplayName = "动画通知时发射")
};

UENUM(BlueprintType)
enum class EBowArrowKind : uint8
{
	Normal UMETA(DisplayName = "普通箭（支持瓶和引导箭）"),
	DragonPiercer UMETA(DisplayName = "龙之箭"),
	ThousandDragons UMETA(DisplayName = "龙之千矢"),
	ArcRain UMETA(DisplayName = "曲射残留箭")
};

UENUM(BlueprintType)
enum class EBowShotChargeRule : uint8
{
	Reset           UMETA(DisplayName = "从一级开始"),
	Inherit         UMETA(DisplayName = "继承上一箭等级"),
	Increase        UMETA(DisplayName = "提升一级，达到上限保持"),
	IncreaseOrReset UMETA(DisplayName = "提升一级，已达上限则重置")
};

USTRUCT(BlueprintType)
struct MHW_API FBowShotLevelSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "箭矢数量", ClampMin = "1"))
	int32 ArrowCount = 1;

	// 相对于招式基础伤害的倍率，作用于每支箭。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "每支箭的伤害倍率", ClampMin = "0"))
	float DamageMultiplier = 1.f;

	// 最左箭到最右箭之间的总夹角。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "散射总夹角", ClampMin = "0", ClampMax = "180", Units = "deg"))
	float SpreadAngle = 0.f;
};

UENUM(BlueprintType)
enum class EBowFocusStage : uint8
{
	None UMETA(DisplayName = "普通射击"),
	Gather UMETA(DisplayName = "锁定并释放追踪箭"),
	Dragon UMETA(DisplayName = "破伤后的集中龙之箭")
};

USTRUCT(BlueprintType)
struct MHW_API FBowShotSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "启用弓箭射击"))
	bool bEnabled = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "箭种"))
	EBowArrowKind ArrowKind = EBowArrowKind::Normal;

	// 蓄力准备动作只勾此项；释放招式再开启 bEnabled。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭 · 持箭", meta = (DisplayName = "准备箭矢"))
	bool bPrepareArrow = false;

    UPROPERTY(EditAnywhere, Category="弓箭 · 连射", meta=(DisplayName="平射后下次拉弓升一级"))
    bool bAdvanceNextDraw = false;

    UPROPERTY(EditAnywhere, Category="弓箭 · 连射", meta=(DisplayName="一级起弓动作"))
    TObjectPtr<UAnimSequence> FirstDrawAnimation;

    UPROPERTY(EditAnywhere, Category="弓箭 · 连射", meta=(DisplayName="二三级起弓动作"))
    TObjectPtr<UAnimSequence> ChainDrawAnimation;

    UPROPERTY(EditAnywhere, Category="弓箭 · 连射", meta=(DisplayName="满级平射招式"))
    FName FullChargeRelease = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭 · 持箭", meta = (DisplayName = "箭矢模型"))
	TObjectPtr<UStaticMesh> ArrowMesh = nullptr;

	// false 挂在弓网格，true 挂在人物网格；LaunchSocket 为对应挂点。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭 · 持箭", meta = (DisplayName = "挂在猎人身上"))
	bool bAttachToHunterMesh = false;

	// 整支箭相对挂点的位置和朝向；模型尺寸应在 ArrowVisualTransform 中调整。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭 · 持箭", meta = (DisplayName = "持箭时相对挂点的变换"))
	FTransform HeldRelativeTransform = FTransform::Identity;

	// 只调整模型表现，不改变箭头碰撞体或实际飞行方向。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭 · 持箭", meta = (DisplayName = "箭矢模型变换"))
	FTransform ArrowVisualTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "发射挂点"))
	FName LaunchSocket = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "箭矢数量", ClampMin = "1"))
	int32 ArrowCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "箭矢初速度", ClampMin = "1", Units = "cm/s"))
	float InitialSpeed = 6000.f;

    // 搭箭点跟随拉弦手。飞行碰撞从持弓手的箭台开始。
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "放箭时的箭台骨骼（猎人）"))
    FName ArrowRestSocket = NAME_None;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "多箭在箭台的总宽度", ClampMin = "0", Units="cm"))
    float VolleyWidth = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "吊射高于目标的弧顶高度", ClampMin="0", Units="cm"))
    float ArcHeight = 0.f;

	// 最左箭到最右箭之间的总夹角。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "散射总夹角", ClampMin = "0", ClampMax = "180", Units = "deg"))
	float SpreadAngle = 0.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "最大飞行距离", ClampMin = "1", Units = "cm"))
	float MaxTravelDistance = 3000.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "发射时机"))
	EBowShotTiming ShotTiming = EBowShotTiming::ActionStarted;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭 · 蓄力", meta = (DisplayName = "各蓄力等级的射击参数"))
	TArray<FBowShotLevelSettings> ChargeLevels;
	
	// 达到二级、三级等所需的累计有效蓄力时间，单位为秒；按正数严格递增配置。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭 · 蓄力", meta = (ClampMin = "0.001", DisplayName = "蓄力升级时间（秒）"))
	TArray<float> ChargeLevelTimes;
	// 没有本次蓄力释放结果时，如何使用上一箭的等级。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭 · 蓄力", meta = (DisplayName = "射击等级继承规则"))
	EBowShotChargeRule ChargeRule = EBowShotChargeRule::Reset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭 · 集中", meta = (DisplayName = "集中射击阶段"))
	EBowFocusStage FocusStage = EBowFocusStage::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭 · 集中", meta = (DisplayName = "破伤成功派生", EditCondition = "FocusStage == EBowFocusStage::Gather"))
	FName FocusFollowUpAction;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭 · 集中", meta = (DisplayName = "最多锁定目标", ClampMin = "1", ClampMax = "12", EditCondition = "FocusStage == EBowFocusStage::Gather"))
	int32 FocusTargetLimit = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭 · 集中", meta = (DisplayName = "集中锁定半角", Units = "deg", ClampMin = "1", ClampMax = "60", EditCondition = "FocusStage == EBowFocusStage::Gather"))
	float FocusHalfAngle = 15.f;
};

USTRUCT(BlueprintType)
struct MHW_API FHunterComboRuleGroup
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "连招", meta = (DisplayName = "派生规则"))
    TArray<FHunterActionRule> Rules;
};

USTRUCT(BlueprintType)
struct MHW_API FHunterActionRow : public FTableRowBase
{
	GENERATED_BODY()

	// 分向动作或蓄力阶段可以有不同的行名，但在 HUD 上使用同一招式名。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "招式", meta = (DisplayName = "界面招式名（留空使用行名）"))
	FText DisplayActionName;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "招式", meta = (DisplayName = "四向动作混合空间"))
    TObjectPtr<UBlendSpace> DirectionalMotion;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "招式", meta = (DisplayName = "方向动作水平位移倍率", ClampMin = "0"))
    float TravelScale = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "招式", meta = (DisplayName = "跟随四向动画的腾空轨迹"))
    bool bFollowAirborneRootMotion = false;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "招式", meta = (DisplayName = "起跳高度", ClampMin="0", Units="cm", EditCondition="!bFollowAirborneRootMotion"))
    float LeapHeight = 0.f;

    // 保持姿势由 AnimGraph 播放，照常通过当前武器的起手/派生规则进入。
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "招式", meta = (DisplayName = "招式播放方式"))
    EHunterActionPlayback Playback = EHunterActionPlayback::Montage;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "回避", meta = (DisplayName = "回避类型"))
    EHunterEvadeStyle EvadeStyle = EHunterEvadeStyle::None;

    UPROPERTY(EditAnywhere, Category = "回避", meta = (DisplayName = "回避耐力消耗", ClampMin = "0", EditCondition = "EvadeStyle != EHunterEvadeStyle::None"))
    float EvadeStaminaCost = 15.f;
	
	UPROPERTY(EditAnywhere, Category = "回避", meta = (DisplayName = "精准滑步成功招式", EditCondition = "EvadeStyle == EHunterEvadeStyle::Sidestep"))
	FName PerfectEvadeAction = NAME_None;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "起手条件", meta = (DisplayName = "允许起手的姿态"))
    TArray<EHunterWeaponPose> AllowedStartPoses;

    // 普通举盾从开始抬盾到盾生效的时间，和抬盾动画对齐。
    UPROPERTY(EditAnywhere, Category = "防御", meta = (DisplayName = "举盾生效延迟", ClampMin = "0", Units = "s", EditCondition = "Playback == EHunterActionPlayback::HeldShield"))
    float GuardRaiseSeconds = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "招式", meta = (DisplayName = "猎人蒙太奇"))
	TObjectPtr<UAnimMontage> Montage = nullptr;

    // 人物为主时间轴；部件必须使用相同长度和 Section 布局。
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "动画", meta = (DisplayName = "部件蒙太奇列表", TitleProperty = "Part"))
    TArray<FHunterPartMontage> PartMontages;

    // 当前招式的近战碰撞读取哪个独立部件。
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "动画", meta = (DisplayName = "近战命中检测部件"))
    EHunterWeaponPart TracePart = EHunterWeaponPart::MainWeapon;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "招式", meta = (DisplayName = "播放速率", ClampMin = "0.01"))
	float PlayRate = 1.f;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "招式", meta = (DisplayName = "基础伤害", ClampMin = "0.0"))
	float Damage = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "伤口", meta = (DisplayName = "集中起手可破坏瞄准的伤口", ToolTip = "招式成功开始时，从准星附近选一个可见的开放伤口，确认破伤并启动后续派生。"))
	bool bCanBreakWounds = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "招式", meta = (DisplayName = "破坏伤口后的派生招式", EditCondition = "bCanBreakWounds"))
	FName WoundFollowUpAction = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "伤口", meta = (DisplayName = "起手伤口捕获距离", Units = "cm", ClampMin = "0", EditCondition = "bCanBreakWounds"))
	float WoundApproachRange = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "伤口", meta = (DisplayName = "准星捕获半角", Units = "deg", ClampMin = "0", ClampMax = "89", EditCondition = "bCanBreakWounds"))
	float WoundAimHalfAngle = 14.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "伤口", meta = (DisplayName = "出刀时与伤口的水平距离", Units = "cm", ClampMin = "0", EditCondition = "bCanBreakWounds"))
	float WoundStrikeDistance = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "伤口", meta = (DisplayName = "伤口对位时刻", ToolTip = "蒙太奇中刀刃挥到目标正面的时间，0 使用首个攻击窗口起点。", Units = "s", ClampMin = "0", EditCondition = "bCanBreakWounds"))
	float WoundAlignmentTime = 0.f;

	// 每次有效命中提供的武器能量，由具体武器解释。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "武器", meta = (DisplayName = "每次命中获得的武器能量", ClampMin = "0"))
	float WeaponEnergyGainOnHit = 0.f;

	// 本招按哪种攻击形态结算强化和剑能量，不改变角色当前持武形态。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "盾斧", meta = (DisplayName = "攻击使用的盾斧形态"))
	EChargeBladeForm ChargeBladeForm = EChargeBladeForm::SwordAndShield;

	// 红剑下本次基础命中追加的 Demo 伤害；0 表示不触发。
	// 暂不区分榴弹／强属性瓶公式。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "盾斧", meta = (DisplayName = "红剑追加伤害", ClampMin = "0"))
	float SwordBoostBonusDamage = 0.f;
	
	// 红斧首击追加与每一跳持续锯击使用相同的基础数值。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "盾斧 · 电锯", meta = (DisplayName = "电锯单次追加伤害", ClampMin = "0"))
	float AxeSawDamage = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "盾斧 · 电锯", meta = (DisplayName = "自动锯击", ToolTip = "斧形态攻击命中时自动锯击，无需红斧或长按。"))
	bool bAutomaticAxeSaw = false;

	// 同一目标两次追加之间的最短间隔。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "盾斧 · 电锯", meta = (DisplayName = "电锯追加间隔", ClampMin = "0.01", Units = "s"))
	float AxeSawInterval = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "盾斧 · 电锯", meta = (DisplayName = "斧形态期间持续旋转斧刃", ToolTip = "用于集中追击等自带旋刃演出的招式，只控制模型。"))
	bool bSpinAxeBladeDuringAction = false;

	// 每个窗口、每个目标单独计数。首击追加不占持续锯击次数。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "盾斧 · 电锯", meta = (DisplayName = "每窗口对同一目标的持续锯击上限", ClampMin = "0"))
	int32 AxeSawMaxHitsPerWindow = 4;
	
	// 电锯追加时，相对于原播放速度的倍率。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "盾斧 · 电锯", meta = (DisplayName = "电锯命中时的播放速率倍率", ClampMin = "0.01", ClampMax = "1"))
	float AxeSawHitSlowScale = 0.2f;

	// 一次追加造成的短暂减速时长；0 表示关闭。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "盾斧 · 电锯", meta = (DisplayName = "电锯命中减速时长", ClampMin = "0", Units = "s"))
	float AxeSawHitSlowDuration = 0.05f;

	// 附加效果的固定资源消耗；盾斧 2 单位为一瓶。
	// Hunter.CommitResource 尝试支付；失败不取消动作或基础伤害。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "武器", meta = (DisplayName = "武器资源消耗", ClampMin = "0"))
	int32 WeaponResourceCost = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "招式", meta = (DisplayName = "命中设置"))
	FAttackHitSettings HitSettings;
	
    // 数组下标与蒙太奇的派生窗口编号一致。
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "连招", meta = (DisplayName = "派生窗口"))
    TArray<FHunterComboRuleGroup> ComboWindows;
	
	UPROPERTY(EditAnywhere, Category = "防御", meta = (DisplayName = "精准防御反击规则", EditCondition = "Playback == EHunterActionPlayback::GuardRecoil"))
	TArray<FHunterActionRule> PerfectGuardCounterRules;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "蓄力", meta = (DisplayName = "蓄力设置"))
	FHunterChargeSettings ChargeSettings;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "朝向", meta = (DisplayName = "允许瞄准转向"))
	bool bAllowAimRotation = false;
	// 这些武器状态必须全部成立。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "起手条件", meta = (DisplayName = "必须具备的武器状态"))
	TArray<FName> RequiredWeaponStates;
	// 这些武器状态必须全部不成立。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "起手条件", meta = (DisplayName = "禁止起手的武器状态"))
	TArray<FName> BlockedWeaponStates;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "弓箭射击设置"))
	FBowShotSettings BowShot;
	// 非射击、非蓄力动作是否把已有连携等级传给下一招。
	// 例如保级滑步；默认关闭。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "弓箭", meta = (DisplayName = "向下一招传递弓蓄力等级"))
	bool bPreserveBowCharge = false;
	
	// 本招执行期间，是否允许玩家通过方向输入移动。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "移动", meta = (DisplayName = "允许移动输入"))
	bool bAllowMovementInput = false;

	// 相对于普通移动速度的倍率。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "移动", meta = (DisplayName = "移动速度倍率", ClampMin = "0", ClampMax = "1", EditCondition = "bAllowMovementInput"))
	float MovementSpeedScale = 1.f;
};
