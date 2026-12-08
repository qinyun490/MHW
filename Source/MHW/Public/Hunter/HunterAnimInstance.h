#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Hunter/HunterMovementTypes.h"
#include "Hunter/HunterCombatTypes.h"
#include "HunterAnimInstance.generated.h"

UCLASS()
class MHW_API UHunterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
    virtual void NativeInitializeAnimation() override;
    virtual void Montage_Advance(float DeltaSeconds) override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	FVector GetFlightShotDirection() const { return FlightShotDirection; }
	FRotator GetWaistAimRotation() const { return WaistAimRotation; }
	FName GetWaistAimBone() const { return WaistAimBone; }

protected:
	// 必须与动画图中实际修改的单根脊柱骨骼一致；None表示尚未配置。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hunter|Aim")
	FName WaistAimBone = TEXT("Spine_2");

	// 输出给腰部 Transform (Modify) Bone 的额外旋转，未启用时平滑回零。
	UPROPERTY(BlueprintReadOnly, Category = "Hunter|Aim")
	FRotator WaistAimRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "Hunter|Aim")
	float WaistAimPitch = 0.f;
	float FlightUpperBodyYaw = 0.f;
	FVector FlightShotDirection = FVector::ZeroVector;

	// 以下为初始调试范围，实际需根据骨骼和动画调整。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hunter|Aim", meta = (ClampMin = "0", ClampMax = "89"))
	float MaxWaistAimUp = 45.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hunter|Aim", meta = (ClampMin = "0", ClampMax = "89"))
	float MaxWaistAimDown = 35.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hunter|Aim", meta = (ClampMin = "0"))
	float WaistAimInterpSpeed = 10.f;



	UPROPERTY(BlueprintReadOnly, Category = "Hunter|Weapon")
	EHunterWeaponCarryState WeaponCarryState = EHunterWeaponCarryState::Drawn;

	// 为集中模式选择前进、后退和侧移动画。
	UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
	bool bUseFocusLocomotion = false;

    // 在输出姿态前接入惯性混合节点的动画蓝图可启用；0 表示关闭。
    UPROPERTY(EditDefaultsOnly, Category = "Hunter|Locomotion", meta = (DisplayName = "集中姿态切换混合时间", ClampMin = "0", Units = "s"))
    float FocusPoseBlendTime = 0.f;

    // 集中起手、收势、原地转步互斥，共用地面姿态与动作 Slot 之间的采样器。
    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    TObjectPtr<UAnimSequence> FocusTransitionAnimation;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    float FocusTransitionTime = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    bool bPlayFocusTransition = false;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    bool bPlayingFocusTurn = false;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    EHunterWeaponPose WeaponPose = EHunterWeaponPose::Normal;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    FHunterLocomotionSet LocomotionAnimations;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    bool bMoving = false;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    TObjectPtr<UAnimSequence> WeaponStartAnimation = nullptr;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    TObjectPtr<UAnimSequence> WeaponStopAnimation = nullptr;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    bool bEnterWeaponStart = false;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    bool bEnterWeaponLoopDirectly = false;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    bool bFinishWeaponStart = false;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    bool bEnterWeaponStop = false;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    bool bReturnFromWeaponLoop = false;


	UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
	float GroundSpeed = 0.f;

    // 移动 Blend Space 的 X 轴：输入变向时前瞻，制动时跟随实际行进方向。
    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
    float MovementDirection = 0.f;

    // 给 Blendspace Player 的 X 输入。收刀转弯资源用 [-1, 1]，方向移动资源用角度。
    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Locomotion")
    float LocomotionBlendX = 0.f;

    UPROPERTY(EditDefaultsOnly, Category = "Hunter|Turn", meta = (ClampMin = "1", Units = "deg"))
    float FullTurnAngle = 90.f;

    // 身体持续以此角速度转弯时，达到最大转步权重。
    UPROPERTY(EditDefaultsOnly, Category = "Hunter|Turn", meta = (ClampMin = "1"))
    float FullTurnRateDegreesPerSecond = 300.f;

    UPROPERTY(EditDefaultsOnly, Category = "Hunter|Turn", meta = (ClampMin = "1", Units = "cm/s"))
    float FullTurnSpeed = 550.f;

    UPROPERTY(EditDefaultsOnly, Category = "Hunter|Turn", meta = (ClampMin = "0", Units = "s"))
    float TurnSmoothingTime = 0.10f;

    // 相对于身体的实际水平速度角；惯性、碰撞时可能不同于 DesiredMoveAngle。
    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
    float VelocityMoveAngle = 0.f;

    // 每秒允许动画采样方向转过的度数。0 表示直接跟随目标角。
    UPROPERTY(EditDefaultsOnly, Category = "Hunter|Movement", meta = (ClampMin = "0"))
    float MoveDirectionDegreesPerSecond = 1080.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
	bool bIsFalling = false;

	UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
	bool bHasAcceleration = false;
	
	UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
	bool bHasMoveInput = false;

	UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
	float DesiredMoveAngle = 0.f;
	
	UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
	float StartMoveAngle = 0.f;
	
	UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
	EHunterStartDirection StartDirection = EHunterStartDirection::Forward;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
    bool bRunPivotActive = false;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
    bool bExitPivotToRun = false;

    UPROPERTY(BlueprintReadOnly, Category = "Hunter|Movement")
    bool bExitPivotToIdle = false;
	
	UPROPERTY(BlueprintReadOnly, Category = "Hunter|Head")
	FRotator HeadLookRotation = FRotator::ZeroRotator;
	
private:
    float SampleWorldYaw = 0.f;
    bool bHasSampleHeading = false;
    TOptional<float> PreviousTurnYaw;
    bool bFocusInputHeldLastUpdate = false;
    TOptional<float> PreviousFocusYaw;
    float FocusTurnYawRate = 0.f;

    void UpdateStationaryFocusTransition(const class AHunterCharacter& Hunter, bool bCanPlay, float DeltaSeconds);
    void UpdateStationaryFocusTurn(const class AHunterCharacter& Hunter, float FacingYaw, bool bCanPlay, float DeltaSeconds);
    void UpdateMovementDirection(float FacingYaw, float InputYaw, const FVector& HorizontalVelocity, bool bFollowMoveInput, float DeltaSeconds);
    void UpdateLocomotionBlendX(const class AHunterCharacter& Hunter, float FacingYaw, bool bFreeGroundMovement, float DeltaSeconds);
	
	static EHunterStartDirection SelectStartDirection(float Angle);
};
