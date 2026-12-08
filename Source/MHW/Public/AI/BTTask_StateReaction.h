#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "Combat/MonsterStateTypes.h"
#include "BTTask_StateReaction.generated.h"

class AEm160;
class UAnimInstance;
class UAnimMontage;
class UCharacterMovementComponent;
USTRUCT(BlueprintType)
struct FArkveldReactionClip
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, meta=(DisplayName="触发条件"))
    EArkveldHitReaction Reaction = EArkveldHitReaction::Flinch;
    UPROPERTY(EditAnywhere, meta=(DisplayName="来袭角度（前0、右90）", ClampMin="-180", ClampMax="180"))
    float HitAngle = 0.f;
    UPROPERTY(EditAnywhere, meta=(DisplayName="受击蒙太奇"))
    TObjectPtr<UAnimMontage> Montage;
    UPROPERTY(EditAnywhere, meta=(DisplayName="接续起身蒙太奇"))
    TObjectPtr<UAnimMontage> Recovery;
    UPROPERTY(EditAnywhere, meta=(DisplayName="起身从第几秒播放", ClampMin="0", Units="s", EditCondition="Recovery != nullptr"))
    float RecoveryStartTime = 0.f;
};

// Configure one node as Controlled and another as Dead; existing field names are retained.
UCLASS()
class MHW_API UBTTask_StateReaction : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UBTTask_StateReaction();
protected:
    UPROPERTY(EditAnywhere, Category = "Reaction")
    EMonsterState ExpectedState = EMonsterState::Controlled;
    UPROPERTY(EditAnywhere, Category="受击", meta=(DisplayName="原始受击动作", TitleProperty="Montage"))
    TArray<FArkveldReactionClip> ReactionClips;
    UPROPERTY(EditAnywhere, Category = "Reaction")
    TObjectPtr<UAnimMontage> DeathMontage;
    UPROPERTY(EditAnywhere, Category = "Liberation", meta = (DisplayName = "LiberatedDeathMontage"))
    TObjectPtr<UAnimMontage> EnragedDeathMontage;
    UPROPERTY(EditAnywhere, Category = "Reaction", meta = (ClampMin = "0.01"))
    float PlayRate = 1.f;
    UPROPERTY(EditAnywhere, Category = "Reaction", meta = (ClampMin = "1", Units = "cm"))
    float ResumeCombatDistance = 3000.f;

    EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
    EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result) override;
private:
    bool PlayReaction(UAnimMontage* Montage, float StartTime = 0.f);
    FTransform RedirectToppleMotion(const FTransform& WorldDelta, UCharacterMovementComponent*, float);
    float RootMotionYawOffset = 0.f;
    void StopPlayback();
    void Cleanup();
    void FinishControl(UBehaviorTreeComponent& OwnerComp);
    TWeakObjectPtr<AEm160> ActiveMonster;
    TWeakObjectPtr<UAnimInstance> ActiveAnim;
    UPROPERTY(Transient)
    TObjectPtr<UAnimMontage> ActiveMontage;
    int32 ActiveInstanceId = INDEX_NONE;
    int32 ActiveClip = INDEX_NONE;
    EArkveldHitReaction ActiveReaction = EArkveldHitReaction::Flinch;
    bool bRecovering = false;
};
