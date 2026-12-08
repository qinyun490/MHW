#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Hunter/HunterCombatTypes.h"
#include "Hunter/HunterMovementTypes.h"
#include "Combat/AttackResolutionTypes.h"
#include "HunterWeaponDefinition.generated.h"

class UAnimSequence;
class UAnimMontage;

USTRUCT()
struct FChargeBladeFormVisuals
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, meta = (DisplayName = "剑的保持动画"))
    TObjectPtr<UAnimSequence> Sword;

    UPROPERTY(EditAnywhere, meta = (DisplayName = "盾的保持动画"))
    TObjectPtr<UAnimSequence> Shield;

    UPROPERTY(EditAnywhere, meta = (DisplayName = "猎人待机动画"))
    TObjectPtr<UAnimSequence> HunterIdle;
	
	UPROPERTY(EditAnywhere, meta = (DisplayName = "使用形态专属移动"))
	bool bOverrideLocomotion = false;

	UPROPERTY(EditAnywhere, meta = (DisplayName = "猎人移动动画", EditCondition = "bOverrideLocomotion"))
	FHunterLocomotionSet HunterLocomotion;

    UPROPERTY(EditAnywhere, meta = (DisplayName = "形态专属集中待机"))
    TObjectPtr<UAnimSequence> FocusIdle;

    UPROPERTY(EditAnywhere, meta = (DisplayName = "形态专属集中移动"))
    TObjectPtr<UBlendSpace> FocusMovement;

    UPROPERTY(EditAnywhere, meta = (DisplayName = "原地进入集中"))
    TObjectPtr<UAnimSequence> FocusEnter;

    UPROPERTY(EditAnywhere, meta = (DisplayName = "原地退出集中"))
    TObjectPtr<UAnimSequence> FocusExit;

    UPROPERTY(EditAnywhere, meta = (DisplayName = "形态移动速度（0 沿用持武速度）", ClampMin = "0", Units = "cm/s"))
    float MoveSpeed = 0.f;

    UPROPERTY(EditAnywhere, meta = (DisplayName = "集中原地左转循环"))
    TObjectPtr<UAnimSequence> FocusTurnLeft;

    UPROPERTY(EditAnywhere, meta = (DisplayName = "集中原地右转循环"))
    TObjectPtr<UAnimSequence> FocusTurnRight;

    UPROPERTY(EditAnywhere, meta = (DisplayName = "原地转步每循环角度", ClampMin = "1", Units = "deg"))
    float FocusTurnCycleDegrees = 45.f;

	UPROPERTY(EditAnywhere, Category = "翻滚", meta = (DisplayName = "普通前滚蒙太奇"))
	TObjectPtr<UAnimMontage> NormalRollMontage;

	UPROPERTY(EditAnywhere, Category = "翻滚", meta = (DisplayName = "集中方向翻滚蒙太奇"))
	TMap<EHunterMoveCondition, TObjectPtr<UAnimMontage>> FocusRollMontages;
};

class UDataTable;
class UHunterWeaponComponent;

UENUM(BlueprintType)
enum class EHunterWeaponType : uint8
{
	Melee UMETA(DisplayName = "近战武器"),
	Ranged UMETA(DisplayName = "远程武器")
};

UCLASS(BlueprintType)
class MHW_API UHunterWeaponDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
    UPROPERTY(EditDefaultsOnly, Category="武器|外观", meta=(DisplayName="主部件模型（剑或弓）"))
    TObjectPtr<USkeletalMesh> PrimaryModel;

    UPROPERTY(EditDefaultsOnly, Category="武器|外观", meta=(DisplayName="副部件模型（盾或箭袋）"))
    TObjectPtr<USkeletalMesh> SecondaryModel;

    UPROPERTY(EditDefaultsOnly, Category="武器|弓|外观", meta=(DisplayName="持弓相对左手武器骨骼"))
    FTransform BowHandTransform;

    UPROPERTY(EditDefaultsOnly, Category="武器|弓|外观", meta=(DisplayName="背弓相对上脊柱"))
    FTransform BowBackTransform;

    UPROPERTY(EditDefaultsOnly, Category="武器|弓|外观", meta=(DisplayName="箭袋相对上脊柱"))
    FTransform QuiverTransform;

    UPROPERTY(EditDefaultsOnly, Category="武器|弓|外观", meta=(DisplayName="背弓折叠姿势（挂点空间）"))
    TObjectPtr<UAnimSequence> SheathedBowPose;

    UPROPERTY(EditDefaultsOnly, Category="武器|弓|外观", meta=(DisplayName="持弓展开姿势"))
    TObjectPtr<UAnimSequence> DrawnBowPose;

    UPROPERTY(EditDefaultsOnly, Category="武器|弓|外观", meta=(DisplayName="持续蓄力拉弦动画（末帧保持）"))
    TObjectPtr<UAnimSequence> BowChargeMotion;

    // 共享的闭合→展开序列；收回时从当前进度逆向采样。
    UPROPERTY(EditDefaultsOnly, Category="武器|盾斧|机构", meta=(DisplayName="剑展开动画"))
    TObjectPtr<UAnimSequence> SwordOpening;
    UPROPERTY(EditDefaultsOnly, Category="武器|盾斧|机构", meta=(DisplayName="盾展开动画"))
    TObjectPtr<UAnimSequence> ShieldOpening;
    UPROPERTY(EditDefaultsOnly, Category="武器|盾斧|机构", meta=(DisplayName="展开段起始占比", ClampMin="0", ClampMax="0.99"))
    float OpeningStartFraction = 0.5f;
    UPROPERTY(EditDefaultsOnly, Category="武器|盾斧|机构", meta=(DisplayName="展开段播放时长", ClampMin="0.01", Units="s"))
    float OpeningDuration = 0.65f;

    UPROPERTY(EditDefaultsOnly, Category = "武器|盾斧", meta = (DisplayName = "盾斧形态表现"))
    TMap<EChargeBladeForm, FChargeBladeFormVisuals> ChargeBladeFormVisuals;

    UPROPERTY(EditDefaultsOnly, Category = "武器|盾斧", meta = (ClampMin = "0.01", DisplayName = "斧形态整体尺寸倍率"))
    float AxeScaleMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器", meta = (DisplayName = "武器类型"))
	EHunterWeaponType WeaponType = EHunterWeaponType::Melee;

    UPROPERTY(EditDefaultsOnly, Category = "武器|移动", meta = (DisplayName = "各姿态移动动画"))
    TMap<EHunterWeaponPose, FHunterLocomotionSet> LocomotionByPose;

    // 集中时可只覆盖 Idle 或 Movement，其余沿用该姿势的普通资源。
    UPROPERTY(EditDefaultsOnly, Category = "武器|移动", meta = (DisplayName = "各姿态集中移动动画"))
    TMap<EHunterWeaponPose, FHunterLocomotionSet> FocusLocomotionByPose;

    UPROPERTY(EditDefaultsOnly, Category = "武器|盾斧", meta = (DisplayName = "举盾移动速度（0 沿用形态速度）", ClampMin = "0", Units = "cm/s"))
    float GuardMoveSpeed = 0.f;

	// 每个武器定义引用自己的表：盾斧和弓共用行结构，但招式数据独立。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器", meta = (DisplayName = "招式表"))
	TObjectPtr<UDataTable> ActionTable;
	
	// 值是本武器 ActionTable 里的招式行名。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器|防御", meta = (DisplayName = "防御后退招式"))
	TMap<EGuardRecoilLevel, FName> GuardRecoilActions;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器", meta = (DisplayName = "持武起手规则"))
	TArray<FHunterActionRule> EntryRules;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="输入", meta=(DisplayName="收刀攻击起手规则"))
    TArray<FHunterActionRule> SheathedEntryRules;

    // 空闲时按回避的默认招式。持武时显式输入规则优先，可选择滑步。
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器|回避", meta = (DisplayName = "翻滚招式名"))
    FName RollActionName = NAME_None;

	// 引用同一招式表中的收拔刀动作，蒙太奇仍统一在表中配置。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器|收拔刀", meta = (DisplayName = "拔刀招式名"))
	FName DrawActionName = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器|收拔刀", meta = (DisplayName = "收刀招式名"))
	FName SheatheActionName = NAME_None;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器|输入", meta = (DisplayName = "启用主次操作组合键"))
	bool bEnablePrimarySecondaryChord = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器|输入", meta = (DisplayName = "组合键判定时限", ClampMin = "0.001", Units = "s"))
	float ChordGraceTime = 0.04f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器", meta = (DisplayName = "武器逻辑类"))
	TSubclassOf<UHunterWeaponComponent> WeaponLogicClass;

	// 仅远程武器使用；保留开关，方便尚未配置动画图时关闭姿势修正。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器|瞄准", meta = (DisplayName = "启用腰部瞄准", EditCondition = "WeaponType == EHunterWeaponType::Ranged"))
	bool bUseWaistAim = true;

	// 从屏幕中心射线起点计算的查询距离，与箭矢实际飞行射程分别配置。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器|瞄准", meta = (DisplayName = "瞄准检测距离", ClampMin = "1", Units = "cm"))
	float AimTraceDistance = 3000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器|瞄准|镜头", meta = (DisplayName = "瞄准镜头臂长", ClampMin = "0"))
	float AimArmLength = 220.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器|瞄准|镜头", meta = (DisplayName = "瞄准视野角度", ClampMin = "5", ClampMax = "170"))
	float AimFieldOfView = 75.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器|瞄准|镜头", meta = (DisplayName = "瞄准镜头过渡速度", ClampMin = "0.1"))
	float AimCameraInterpSpeed = 10.f;

	// 远程瞄准时相对于普通弹簧臂SocketOffset的增量，Y正值移向右肩。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "武器|瞄准|镜头", meta = (DisplayName = "瞄准镜头偏移"))
	FVector AimSocketOffset = FVector(0.f, 65.f, 0.f);
	
	FName GetGuardRecoilAction(EGuardRecoilLevel Level) const;
};
