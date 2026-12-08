#include "Combat/Animation/Em160AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimMontageEvaluationState.h"
#include "Animation/AnimSequence.h"
#include "Combat/Components/MonsterStateComponent.h"
#include "Em160.h"

namespace
{
struct FArkveldBladeProxy final : FAnimInstanceProxy
{
    explicit FArkveldBladeProxy(UEm160AnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

    void Initialize(UAnimInstance* Instance) override
    {
        FAnimInstanceProxy::Initialize(Instance);
        const auto* Arkveld = CastChecked<UEm160AnimInstance>(Instance);
        Pairs = Arkveld->BladeClipPairs;
        SharedClips = Arkveld->SharedBladeClips;
        SharedReference = Arkveld->SharedPoseReference;
        BoneSerial.Reset();
    }

    void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
    {
        FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
        const AEm160* Monster = Cast<AEm160>(Instance->TryGetPawnOwner());
        if (!Monster || !Monster->MonsterState) return;
        const EArkveldBladeForm Form = Monster->MonsterState->GetBladeForm();
        const float Left = Form == EArkveldBladeForm::Both || Form == EArkveldBladeForm::Left ? 1.f : 0.f;
        const float Right = Form == EArkveldBladeForm::Both || Form == EArkveldBladeForm::Right ? 1.f : 0.f;
        LeftAlpha = FMath::FInterpConstantTo(LeftAlpha, Left, DeltaSeconds, 8.f);
        RightAlpha = FMath::FInterpConstantTo(RightAlpha, Right, DeltaSeconds, 8.f);
    }

    // Bone indices change with LOD. A sweep also uses the wing carrying each blade.
    void CacheBladeBones(const FPoseContext& Output)
    {
        const FCompactPose& Pose = Output.Pose;
        const FBoneContainer& Bones = Pose.GetBoneContainer();
        if (BoneSerial.IsSet() && BoneSerial.GetValue() == Bones.GetSerialNumber()) return;
        BoneSerial = Bones.GetSerialNumber();
        BladeBones.Reset();
        const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
        const int32 Left = Ref.FindBoneIndex(TEXT("L_Blade"));
        const int32 Right = Ref.FindBoneIndex(TEXT("R_Blade"));
        const int32 LeftShoulder = Ref.FindBoneIndex(TEXT("L_ScapulaW"));
        const int32 RightShoulder = Ref.FindBoneIndex(TEXT("R_ScapulaW"));
        Hip = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Ref.FindBoneIndex(TEXT("Hip"))));
        if (Left == INDEX_NONE || Right == INDEX_NONE) return;
        for (FCompactPoseBoneIndex Index : Pose.ForEachBoneIndex())
        {
            const int32 MeshIndex = Bones.MakeMeshPoseIndex(Index).GetInt();
            const bool bLeftBlade = MeshIndex == Left || Ref.BoneIsChildOf(MeshIndex, Left);
            const bool bRightBlade = MeshIndex == Right || Ref.BoneIsChildOf(MeshIndex, Right);
            const bool bLeftWing = LeftShoulder != INDEX_NONE && (MeshIndex == LeftShoulder || Ref.BoneIsChildOf(MeshIndex, LeftShoulder));
            const bool bRightWing = RightShoulder != INDEX_NONE && (MeshIndex == RightShoulder || Ref.BoneIsChildOf(MeshIndex, RightShoulder));
            if (bLeftBlade || bRightBlade || bLeftWing || bRightWing)
                BladeBones.Add({Index, bLeftWing || bLeftBlade, bLeftBlade || bRightBlade, MeshIndex == LeftShoulder || MeshIndex == RightShoulder});
        }
        if (SharedReference.Closed && SharedReference.Open)
        {
            FPoseContext Closed(Output), Open(Output);
            FAnimationPoseData ClosedData(Closed), OpenData(Open);
            const FAnimExtractContext AtRest(0.0);
            SharedReference.Closed->GetAnimationPose(ClosedData, AtRest);
            SharedReference.Open->GetAnimationPose(OpenData, AtRest);
            for (auto& Bone : BladeBones)
            {
                if (!Bone.bBlade) continue;
                const FTransform& A = Closed.Pose[Bone.Index];
                const FTransform& B = Open.Pose[Bone.Index];
                Bone.Extend = B.GetTranslation() - A.GetTranslation();
                Bone.OpenRotation = (B.GetRotation() * A.GetRotation().Inverse()).GetNormalized();
            }
        }
    }

    FTransform RelativeToHip(const FCompactPose& Pose, FCompactPoseBoneIndex Index) const
    {
        FTransform Transform = FTransform::Identity;
        for (; Index.IsValid() && Index != Hip; Index = Pose.GetParentBoneIndex(Index))
            Transform *= Pose[Index];
        return Transform;
    }

    void ApplyClip(FPoseContext& Output, UAnimationAsset* Source, float Time, float Weight)
    {
        if (!Source || !FAnimWeight::IsRelevant(Weight)) return;
        const FArkveldBladeClipPair* Pair = Pairs.FindByPredicate([Source](const FArkveldBladeClipPair& P)
        {
            return P.Closed == Source || P.Open == Source || P.AlternateBase == Source;
        });
        if (!Pair)
        {
            const FVector2D* Authored = SharedClips.Find(Cast<UAnimSequence>(Source));
            if (!Authored) return;
            for (const auto& Bone : BladeBones)
            {
                if (!Bone.bBlade) continue;
                const float Amount = Weight * (Bone.bLeft ? LeftAlpha - Authored->X : RightAlpha - Authored->Y);
                if (FMath::IsNearlyZero(Amount)) continue;
                FTransform& Current = Output.Pose[Bone.Index];
                Current.AddToTranslation(Amount * Bone.Extend);
                const FQuat Rotation = Amount < 0 ? Bone.OpenRotation.Inverse() : Bone.OpenRotation;
                Current.SetRotation((FQuat::Slerp(FQuat::Identity, Rotation, FMath::Abs(Amount)) * Current.GetRotation()).GetNormalized());
            }
            return;
        }
        if (!Pair->Closed || !Pair->Open) return;
        if ((Pair->Closed == Source && LeftAlpha == 0.f && RightAlpha == 0.f)
            || (Pair->Open == Source && LeftAlpha == 1.f && RightAlpha == 1.f)) return;
        UAnimSequence* Base = CastChecked<UAnimSequence>(Source);
        const float Phase = FMath::Clamp(Time / FMath::Max(Base->GetPlayLength(), SMALL_NUMBER), 0.f, 1.f);
        auto Sample = [Phase](UAnimSequence* Sequence, FPoseContext& Context)
        {
            FAnimationPoseData PoseData(Context);
            Sequence->GetAnimationPose(PoseData, FAnimExtractContext(double(Phase) * Sequence->GetPlayLength()));
        };
        FPoseContext Closed(Output), Open(Output), Alternate(Output);
        Sample(Pair->Closed, Closed);
        Sample(Pair->Open, Open);
        const FCompactPose* Reference = &Closed.Pose;
        if (Source == Pair->Open) Reference = &Open.Pose;
        else if (Source != Pair->Closed)
        {
            Sample(Base, Alternate);
            Reference = &Alternate.Pose;
        }
        for (const FBladeBone& Bone : BladeBones)
        {
            if (!Bone.bBlade && !Pair->bMatchWingTrajectory) continue;
            const float Alpha = Bone.bLeft ? LeftAlpha : RightAlpha;
            if ((Source == Pair->Closed && Alpha == 0.f) || (Source == Pair->Open && Alpha == 1.f)) continue;
            const auto Index = Bone.Index;
            FTransform Target;
            Target.Blend(Closed.Pose[Index], Open.Pose[Index], Alpha);
            if (Bone.bShoulder && Hip.IsValid())
            {
                // The two recordings turn the chest by different amounts. Express the
                // authored shoulder in the base chest frame so the wing and blade stay attached.
                FTransform Shoulder;
                Shoulder.Blend(RelativeToHip(Closed.Pose, Index), RelativeToHip(Open.Pose, Index), Alpha);
                Target = Shoulder.GetRelativeTransform(RelativeToHip(*Reference, Reference->GetParentBoneIndex(Index)));
            }
            const FTransform& From = (*Reference)[Index];
            FTransform& Current = Output.Pose[Index];
            Current.AddToTranslation(Weight * (Target.GetTranslation() - From.GetTranslation()));
            FQuat Delta = Target.GetRotation() * From.GetRotation().Inverse();
            Current.SetRotation((FQuat::Slerp(FQuat::Identity, Delta, Weight) * Current.GetRotation()).GetNormalized());
        }
    }

    bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* Root) override
    {
        if (Root != GetRootNode() || !Root || Pairs.IsEmpty()) return false;
        EvaluateAnimationNode_WithRoot(Output, Root);
        CacheBladeBones(Output);
        // Use the same segment clock and blend weights as the original slot, including interrupted montages.
        float MontageWeight = 0.f;
        const auto& States = GetMontageEvaluationData();
        for (const auto& State : States)
            if (State.Montage.IsValid() && State.Montage->IsValidSlot(TEXT("DefaultSlot")))
                MontageWeight += State.BlendInfo.GetBlendedValue();
        const float IdleWeight = FMath::Max(0.f, 1.f - MontageWeight);
        float PlayerWeight = 0.f;
        auto EachPlayer = [this](auto Visit)
        {
            for (const auto& Record : GetUngroupedActivePlayersRead())
                if (Record.TimeAccumulator && Record.SourceAsset.IsA<UAnimSequence>()) Visit(Record);
            for (const auto& Group : GetSyncGroupMapRead())
                for (const auto& Record : Group.Value.ActivePlayers)
                    if (Record.TimeAccumulator && Record.SourceAsset.IsA<UAnimSequence>()) Visit(Record);
        };
        if (FAnimWeight::IsRelevant(IdleWeight))
        {
            EachPlayer([&](const FAnimTickRecord& Record) { PlayerWeight += Record.EffectiveBlendWeight; });
            if (PlayerWeight > SMALL_NUMBER)
                EachPlayer([&](const FAnimTickRecord& Record)
                {
                    ApplyClip(Output, Record.SourceAsset, *Record.TimeAccumulator, IdleWeight * Record.EffectiveBlendWeight / PlayerWeight);
                });
        }
        for (const auto& State : States)
        {
            const UAnimMontage* Montage = State.Montage.Get();
            if (!Montage) continue;
            const FAnimTrack* Track = Montage->GetAnimationData(TEXT("DefaultSlot"));
            if (!Track) continue;
            const FAnimSegment* Segment = Track->GetSegmentAtTime(State.MontagePosition);
            if (!Segment) continue;
            const float Time = Segment->ConvertTrackPosToAnimPos(State.MontagePosition);
            const float Weight = State.BlendInfo.GetBlendedValue() / FMath::Max(1.f, MontageWeight);
            ApplyClip(Output, Segment->GetAnimReference(), Time, Weight);
        }
        return true;
    }

private:
    struct FBladeBone
    {
        FCompactPoseBoneIndex Index;
        bool bLeft, bBlade, bShoulder;
        FVector Extend = FVector::ZeroVector;
        FQuat OpenRotation = FQuat::Identity;
    };
    FCompactPoseBoneIndex Hip{INDEX_NONE};
    TArray<FBladeBone> BladeBones;
    TOptional<uint16> BoneSerial;
    TArray<FArkveldBladeClipPair> Pairs;
    FArkveldBladeClipPair SharedReference;
    TMap<TObjectPtr<UAnimSequence>, FVector2D> SharedClips;
    float LeftAlpha = 0.f;
    float RightAlpha = 0.f;
};
}

FAnimInstanceProxy* UEm160AnimInstance::CreateAnimInstanceProxy()
{
    return new FArkveldBladeProxy(this);
}

void UEm160AnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete static_cast<FArkveldBladeProxy*>(Proxy);
}
