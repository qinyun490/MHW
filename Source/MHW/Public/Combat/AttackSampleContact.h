#pragma once

#include "Combat/AttackHitReceiver.h"
#include "GameFramework/Actor.h"

// 同一次采样从上一姿势到当前姿势的比例。不同扫掠的原始 Hit.Time 不能直接混排。
struct FAttackSampleContact
{
    FHitResult Hit;
    float SampleTime;
    bool bGuardSurface;

    FAttackSampleContact(const FHitResult& InHit, float InSampleTime)
        : Hit(InHit), SampleTime(InSampleTime)
    {
        const IAttackHitReceiver* Receiver = Cast<IAttackHitReceiver>(Hit.GetActor());
        bGuardSurface = Receiver && Receiver->IsGuardSurface(Hit.GetComponent());
    }

    bool operator<(const FAttackSampleContact& Other) const
    {
        if (SampleTime != Other.SampleTime) return SampleTime < Other.SampleTime;
        return bGuardSurface && !Other.bGuardSurface;
    }
};
