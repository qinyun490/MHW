#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"
#include "AttackResolutionTypes.generated.h"

class AActor;

// 本次接触采用哪一种处理方式。
enum class EAttackHitOutcome : uint8
{
    Ignored,
    BodyHit,
    Guarded,
    Evaded
};

UENUM(BlueprintType)
enum class EHitDirection : uint8
{
    Unknown UMETA(DisplayName = "方向不明"),
    Front   UMETA(DisplayName = "来自前方"),
    Back    UMETA(DisplayName = "来自后方"),
    Left    UMETA(DisplayName = "来自左侧"),
    Right   UMETA(DisplayName = "来自右侧")
};

UENUM(BlueprintType)
enum class EBodyHitReaction : uint8
{
    None      UMETA(DisplayName = "无身体受击反应"),
    Light     UMETA(DisplayName = "踉跄"),
    Knockdown UMETA(DisplayName = "倒地"),
    Launch    UMETA(DisplayName = "击飞")
};

// 防御或回避采用的方法。
enum class EDefenseMethod : uint8
{
    None,
    Guard,
    GuardPoint,
    Evade
};

USTRUCT(BlueprintType)
struct MHW_API FGuardMultipliers
{
    GENERATED_BODY()

    FGuardMultipliers() = default;

    FGuardMultipliers(float InDamage, float InRecoil)
        : DamageMultiplier(InDamage), RecoilMultiplier(InRecoil)
    {
    }

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard", meta = (ClampMin = "0", ClampMax = "1", DisplayName = "承伤倍率"))
    float DamageMultiplier = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guard", meta = (ClampMin = "0", DisplayName = "后退倍率"))
    float RecoilMultiplier = 1.f;
};

UENUM(BlueprintType)
enum class EGuardRecoilLevel : uint8
{
    None   UMETA(DisplayName = "无后退"),
    Small  UMETA(DisplayName = "小退"),
    Medium UMETA(DisplayName = "中退"),
    Large  UMETA(DisplayName = "大退")
};

// 表示本次反馈来自基础段还是追加段。
enum class EAttackDamageStage : uint8
{
    Base,
    Additional
};

// 同一次有效接触准备触发的一个追加段。
struct MHW_API FAttackDamageEntry
{

    float IncomingDamage = 0.f;
    FName FeedbackId = NAME_None;
};

// 攻击方提供的接触信息与攻击规则。
struct MHW_API FAttackHitRequest
{
    // 发起攻击的角色，例如猎人或怪物。
    TWeakObjectPtr<AActor> Attacker;

    // 直接造成这次攻击的对象。
    // 近战可以是角色，箭矢攻击则是箭矢 Actor。
    TWeakObjectPtr<AActor> EffectCauser;

    // 接触位置、组件、Body 骨骼名等信息。
    FHitResult Hit;

    // 本次基础段进入目标侧计算前的伤害。
    float IncomingDamage = 0.f;

    EAttackDamageStage DamageStage = EAttackDamageStage::Base;
    FName FeedbackId = NAME_None; 

    bool bBuildsWoundDamage = true;

    // 基础段成功后，按数组顺序处理的即时追加段。
    TArray<FAttackDamageEntry> AdditionalDamage;

    // 世界空间中的来袭参考点，用于方向判断。
    FVector AttackOrigin = FVector::ZeroVector;
    
    FVector DirectionToHitSource = FVector::ZeroVector;

    EHitDirection ResolveHitDirection(double ReceiverYaw) const
    {
        const FVector Horizontal = DirectionToHitSource.GetSafeNormal2D();
        if (Horizontal.IsNearlyZero())
        {
            return EHitDirection::Unknown;
        }

        const FRotator Facing(0.0, ReceiverYaw, 0.0);
        const FVector Local = Facing.UnrotateVector(Horizontal);

        if (FMath::Abs(Local.X) >= FMath::Abs(Local.Y))
        {
            return Local.X >= 0.0 ? EHitDirection::Front : EHitDirection::Back;
        }

        return Local.Y >= 0.0 ? EHitDirection::Right : EHitDirection::Left;
    }

    // 攻击自身是否允许被防御或回避。
    bool bCanBeGuarded = true;
    // 普通格挡后的基础伤害比例，0 表示完全挡下。
    float GuardDamageFraction = 0.2f;
    bool bCanBeEvaded = true;
    
    EBodyHitReaction BodyHitReaction = EBodyHitReaction::Knockdown;
};

// 目标侧给出的处理计划。
// 创建这个结构体本身不会扣血、扣耐力或播放动画。
struct MHW_API FAttackHitResolution
{
    EAttackHitOutcome Outcome = EAttackHitOutcome::Ignored;

    EDefenseMethod DefenseMethod = EDefenseMethod::None;

    // 是否满足精准防御或精准回避的时机。
    bool bPerfect = false;
    
    int32 EvadeMontageInstanceId = INDEX_NONE;

    // 目标侧修正后，准备结算的伤害。
    float DamageToApply = 0.f;
    
    EGuardRecoilLevel GuardRecoilLevel = EGuardRecoilLevel::None;
    
    // 目标侧确认的游戏部位。
    // 没有部位系统的目标可以保持 NAME_None。
    FName HitPartId = NAME_None;
    
    EHitDirection HitDirection = EHitDirection::Unknown;

    // 本次防御等行为需要目标消耗的耐力。
    // 不表示攻击方发动招式的消耗。
    float StaminaCost = 0.f;

    // 是否请求目标产生受击或防御后退反应。
    // 具体反应类型由后续反应规则决定。
    bool bApplyHitReaction = false;

    // 是否按当前攻击的命中策略登记这次接触。
    bool bConsumeHit = false;

    // 是否申请发出防御或回避成功通知。
    // 提交时仍需按攻击身份去重。
    bool bNotifyDefenseSuccess = false;
};

// 一段伤害提交后，交给表现层的数据。
struct MHW_API FAttackDamageResult
{
    EAttackDamageStage Stage = EAttackDamageStage::Base;

    FName HitPartId = NAME_None;

    FName FeedbackId = NAME_None;
    
    float ResolvedDamage = 0.f;
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnAttackDamageSegmentCommitted, const FAttackHitRequest&, const FAttackDamageResult&);
