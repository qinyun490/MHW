#include "HunterClothLibrary.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Animation/AnimSequence.h"

bool UHunterClothLibrary::RebindTestAnimation(const FString& AnimationPath,const FString& SkeletonPath)
{
    if(!AnimationPath.StartsWith(TEXT("/Game/提取资源/校准测试/"))||!SkeletonPath.StartsWith(TEXT("/Game/提取资源/校准测试/"))) return false;
    auto* Anim=LoadObject<UAnimSequence>(nullptr,*AnimationPath);
    auto* Skeleton=LoadObject<USkeleton>(nullptr,*SkeletonPath);
    if(!Anim||!Skeleton)return false;
    Anim->SetSkeleton(Skeleton);
    Anim->PostEditChange();
    Anim->CacheDerivedDataForCurrentPlatform();
    Anim->WaitOnExistingCompression();
    return true;
}

bool UHunterClothLibrary::RefreshAnimationCache(const FString& AnimationPath)
{
    UAnimSequence* Anim = LoadObject<UAnimSequence>(nullptr, *AnimationPath);
    if (!Anim) return false;
    Anim->WaitOnExistingCompression();
    Anim->CacheDerivedDataForCurrentPlatform();
    Anim->WaitOnExistingCompression();
    return true;
}

bool UHunterClothLibrary::RefreshBoneMapping(const FString& MeshPath)
{
    USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *MeshPath);
    if (!Mesh || !Mesh->GetSkeleton()) return false;
    Mesh->GetSkeleton()->ClearCacheData();
    Mesh->GetSkeleton()->RebuildLinkup(Mesh);
    return true;
}
