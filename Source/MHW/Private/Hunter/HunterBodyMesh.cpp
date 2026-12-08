#include "Hunter/HunterBodyMesh.h"
#include "Hunter/HunterAnimInstance.h"

void UHunterBodyMesh::FinalizeBoneTransform()
{
    const UHunterAnimInstance* Anim = Cast<UHunterAnimInstance>(GetAnimInstance());
    if (bNeedToFlipSpaceBaseBuffers && Anim && !Anim->GetWaistAimRotation().IsNearlyZero())
    {
        TArray<FTransform>& Pose = GetEditableComponentSpaceTransforms();
        const int32 Spine = GetBoneIndex(Anim->GetWaistAimBone());
        if (Pose.IsValidIndex(Spine) && GetSkeletalMeshAsset())
        {
            const FReferenceSkeleton& Skeleton = GetSkeletalMeshAsset()->GetRefSkeleton();
            const FVector Pivot = Pose[Spine].GetLocation();
            const FQuat Tilt = Anim->GetWaistAimRotation().Quaternion();
            for (int32 Bone = Spine; Bone < Pose.Num(); ++Bone)
            {
                if (Bone != Spine && !Skeleton.BoneIsChildOf(Bone, Spine)) continue;
                FTransform& Transform = Pose[Bone];
                Transform.SetLocation(Pivot + Tilt.RotateVector(Transform.GetLocation() - Pivot));
                Transform.SetRotation(Tilt * Transform.GetRotation());
            }
        }
    }
    Super::FinalizeBoneTransform();
}
