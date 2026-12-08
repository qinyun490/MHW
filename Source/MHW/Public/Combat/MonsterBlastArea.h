#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Combat/MonsterActionRow.h"
#include "MonsterBlastArea.generated.h"

class UMonsterBlastVisualComponent;

// 一次已经放出的爆炸。怪物切换招式后仍按放出时的参数结算。
UCLASS()
class MHW_API AMonsterBlastArea : public AActor
{
    GENERATED_BODY()

public:
    AMonsterBlastArea();

    UFUNCTION(BlueprintCallable, Category = "怪物|爆炸", meta = (DisplayName = "启动延时爆炸"))
    void Arm(const FMonsterBlastSettings& Settings, float DelaySeconds, bool bGrounded);

private:
    void BeginWarning(double DetonationTime, bool bGrounded);
    void Detonate();
    void ApplyBlastHits();

    UPROPERTY(VisibleAnywhere, Category = "怪物|爆炸")
    TObjectPtr<UMonsterBlastVisualComponent> Visuals;

    UPROPERTY(Transient)
    FMonsterBlastSettings Blast;

    bool bArmed = false;
    FVector SurfaceClearance = FVector::ZeroVector;
    FTimerHandle FuseTimer;
};
