#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AN_MonsterBlast.generated.h"

UCLASS(meta=(DisplayName="怪物：放置爆点"))
class MHW_API UAN_MonsterBlast : public UAnimNotify
{
	GENERATED_BODY()

public:
	virtual void Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

	UPROPERTY(EditAnywhere, Category="爆点", meta=(DisplayName="起点骨骼或插槽"))
	FName OriginSocket = NAME_None;

	// 双锁刃扎地取两端中点，左右转向的蒙太奇共用同一条规则。
	UPROPERTY(EditAnywhere, Category="爆点", meta=(DisplayName="第二起点（可选，取两点中间）"))
	FName SecondOriginSocket = NAME_None;

	UPROPERTY(EditAnywhere, Category="爆点", meta=(DisplayName="投到地面"))
	bool bGrounded = true;

	UPROPERTY(EditAnywhere, Category="爆点", meta=(DisplayName="起点偏移（怪物前、右、上）", Units="cm"))
	FVector LocalOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category="连续爆炸", meta=(DisplayName="爆点数量", ClampMin="1", ClampMax="16"))
	int32 Count = 1;

	UPROPERTY(EditAnywhere, Category="连续爆炸", meta=(DisplayName="向前间距", ClampMin="0", Units="cm", EditCondition="Count > 1"))
	float Spacing = 0.f;

	UPROPERTY(EditAnywhere, Category="连续爆炸", meta=(DisplayName="相邻起爆间隔", ClampMin="0", Units="s", EditCondition="Count > 1"))
	float WaveInterval = 0.f;

	UPROPERTY(EditAnywhere, Category="连续爆炸", meta=(DisplayName="每波半径增量", Units="cm", EditCondition="Count > 1"))
	float RadiusStep = 0.f;
};
