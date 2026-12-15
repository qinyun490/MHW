#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTask_RepositionBase.generated.h"

class AEm160;
class AAIController;
class UAnimMontage;
class UAnimInstance;

// 两个具体任务共用目标检查、超时、互斥和收尾。不要直接放进行为树。
UCLASS(Abstract)
class MHW_API UBTTask_RepositionBase : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UBTTask_RepositionBase();
protected:
    UPROPERTY(EditAnywhere, Category = "Reposition", meta = (ClampMin = "0.0", Units = "s"))
    float CooldownSeconds = 3.0f;

    // 未抽中也要等待一小段时间，防止失败循环快速反复抽签。
    UPROPERTY(EditAnywhere, Category = "Reposition", meta = (ClampMin = "0.1", Units = "s"))
    float RetryDelay = 0.75f;

    UPROPERTY(EditAnywhere, Category = "Reposition", meta = (ClampMin = "0.1", Units = "s"))
    float MaxDuration = 6.0f;

    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
    virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    virtual void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result) override;

    virtual bool IsTurnTask() const { return false; }
    virtual bool IsConfigurationValid() const { return true; }
    virtual float GetStartChance(const AEm160& Monster, const AActor& Target) const { return 0.0f; }
    virtual EBTNodeResult::Type StartAdjustment() { return EBTNodeResult::Failed; }
    virtual EBTNodeResult::Type UpdateAdjustment(float DeltaSeconds) { return EBTNodeResult::Failed; }
    virtual void StopAdjustment() {}

    bool PlayMovementMontage(UAnimMontage* Montage, float Rate, FName Section = NAME_None);
    // 在同一调整任务的两个动画阶段之间恢复播放状态，但不释放任务所有权。
    void StopMovementMontage(float BlendOutSeconds = 0.f);
    static bool HasWarpWindow(const UAnimMontage* Montage, FName Target, bool bTranslation,
        float MinTime = 0.f, float MaxTime = -1.f);
    bool bMontageEnded = false;
    bool bMontageInterrupted = false;
    TWeakObjectPtr<UAnimInstance> MovementAnim;
    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> MovementMontage;

    TWeakObjectPtr<AEm160> ActiveMonster;
    TWeakObjectPtr<AAIController> ActiveController;
    TWeakObjectPtr<AActor> ActiveTarget;
private:
    void Cleanup();
    void OnMovementBlendOut(UAnimMontage* Montage, bool bInterrupted);
    bool bSavedRotation = false;
    bool bOldYaw = false;
    bool bOldOrient = false;
    bool bOldDesired = false;
    bool bOwnsAdjustment = false;
    double StartedAt = 0.0;
};
