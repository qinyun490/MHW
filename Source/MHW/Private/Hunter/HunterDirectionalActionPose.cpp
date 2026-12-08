#include "Hunter/HunterAnimInstance.h"
#include "Hunter/HunterCharacter.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"

namespace
{
class FHunterActionPoseProxy final : public FAnimInstanceProxy
{
public:
    using FAnimInstanceProxy::FAnimInstanceProxy;

    void PreEvaluateAnimation(UAnimInstance* Instance) override
    {
        FAnimInstanceProxy::PreEvaluateAnimation(Instance);
        Space = nullptr;
        const auto* Hunter = Cast<AHunterCharacter>(Instance->TryGetPawnOwner());
        const auto* Action = Hunter ? Hunter->GetCurrentActionData() : nullptr;
        if (!Action || !Action->DirectionalMotion || !Action->Montage || Action->Montage->SlotAnimTracks.IsEmpty()) return;
        const auto* Playing = Instance->GetMontageInstanceForID(Hunter->GetActionMontageInstanceId());
        if (!Playing || Playing->Montage != Action->Montage) return;
        const float Position = Playing->GetPosition();
        const auto* Segment = Action->Montage->SlotAnimTracks[0].AnimTrack.GetSegmentAtTime(Position);
        Reference = Segment ? Cast<UAnimSequence>(Segment->GetAnimReference()) : nullptr;
        if (!Reference || Reference->GetPlayLength() <= 0.f) return;
        ReferenceTime = Segment->ConvertTrackPosToAnimPos(Position);
        Weight = Playing->GetWeight();
        Angle = Hunter->GetActionTravelAngle();
        Space = Action->DirectionalMotion;
    }

    bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* Root) override
    {
        if (!Space || Root != GetRootNode() || Weight <= ZERO_ANIMWEIGHT_THRESH) return false;
        TArray<FBlendSampleData> Samples;
        int32 Triangle = INDEX_NONE;
        if (!Space->GetSamplesFromBlendInput(FVector(Angle, 0, 0), Samples, Triangle, true) || Samples.IsEmpty()) return false;
        if (Samples.Num() == 1 && Space->GetBlendSample(Samples[0].SampleDataIndex).Animation == Reference) return false;

        // 正常求值原动画图，保留 Slot 的权重、通知、腰部瞄准和根运动。
        EvaluateAnimationNode_WithRoot(Output, Root);
        const float Phase = ReferenceTime / Reference->GetPlayLength();
        for (auto& Sample : Samples)
        {
            const auto* Clip = Space->GetBlendSample(Sample.SampleDataIndex).Animation.Get();
            if (Clip) Sample.Time = Phase * Clip->GetPlayLength();
        }
        FPoseContext Cardinal(Output), Directional(Output);
        FAnimationPoseData CardinalData(Cardinal), DirectionalData(Directional);
        const FAnimExtractContext Extract(static_cast<double>(ReferenceTime), true);
        Reference->GetAnimationPose(CardinalData, Extract);
        Space->GetAnimationPose(Samples, Extract, DirectionalData);
        // 只把原方向与混合方向之间的局部姿势差叠回。根位移由移动组件扫掠。
        for (FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
        {
            if (Bone.GetInt() == 0) continue;
            const FTransform& From = Cardinal.Pose[Bone];
            const FTransform& To = Directional.Pose[Bone];
            FTransform& Result = Output.Pose[Bone];
            const FQuat Delta = To.GetRotation() * From.GetRotation().Inverse();
            Result.SetRotation((FQuat::Slerp(FQuat::Identity, Delta, Weight) * Result.GetRotation()).GetNormalized());
            Result.AddToTranslation((To.GetTranslation() - From.GetTranslation()) * Weight);
        }
        return true;
    }

private:
    const UBlendSpace* Space = nullptr;
    const UAnimSequence* Reference = nullptr;
    float Angle = 0.f;
    float Weight = 0.f;
    float ReferenceTime = 0.f;
};
}

FAnimInstanceProxy* UHunterAnimInstance::CreateAnimInstanceProxy()
{
    return new FHunterActionPoseProxy(this);
}

void UHunterAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete static_cast<FHunterActionPoseProxy*>(Proxy);
}
