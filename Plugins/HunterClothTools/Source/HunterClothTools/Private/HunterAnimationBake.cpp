#include "HunterClothLibrary.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"
#include "Animation/AnimBoneCompressionSettings.h"
#include "Animation/AnimCompress_BitwiseCompressOnly.h"

bool UHunterClothLibrary::ConfigureLosslessTestCompression(const FString& SettingsPath)
{
    if(!SettingsPath.StartsWith(TEXT("/Game/提取资源/校准测试/")))return false;
    auto* Settings=LoadObject<UAnimBoneCompressionSettings>(nullptr,*SettingsPath);if(!Settings)return false;
    auto* Codec=NewObject<UAnimCompress_BitwiseCompressOnly>(Settings);
    for(const auto* Name:{TEXT("TranslationCompressionFormat"),TEXT("RotationCompressionFormat"),TEXT("ScaleCompressionFormat")})
    {
        auto* Property=FindFProperty<FByteProperty>(Codec->GetClass(),Name);if(!Property)return false;
        Property->SetPropertyValue_InContainer(Codec,static_cast<uint8>(ACF_None));
    }
    Settings->Codecs={Codec};Settings->MarkPackageDirty();return Settings->AreSettingsValid();
}

bool UHunterClothLibrary::ApplyVerifiedAnimation(const FString& StagedPath,const FString& DestinationPath,const FString& MeshPath)
{
    const FString Prefix=TEXT("/Game/提取资源/校准测试/替罪羊原始骨链/全猎人动作/");
    if(!StagedPath.StartsWith(Prefix)||StagedPath==DestinationPath)return false;
    if(!DestinationPath.StartsWith(TEXT("/Game/提取资源/校准测试/"))&&DestinationPath!=TEXT("/Game/提取资源/")+StagedPath.Mid(Prefix.Len()))return false;
    auto* Source=LoadObject<UAnimSequence>(nullptr,*StagedPath);
    auto* Dest=LoadObject<UAnimSequence>(nullptr,*DestinationPath);
    auto* Mesh=LoadObject<USkeletalMesh>(nullptr,*MeshPath);
    if(!Source||!Dest||!Mesh||Mesh->GetRefSkeleton().GetNum()!=376||Source->IsValidAdditive()||Dest->IsValidAdditive())return false;
    if(!FMath::IsNearlyEqual(Source->GetPlayLength(),Dest->GetPlayLength(),1.e-6))return false;
    Dest->WaitOnExistingCompression();
    Dest->BoneCompressionSettings=Source->BoneCompressionSettings;
    Dest->SetSkeleton(Mesh->GetSkeleton());
    auto& Controller=Dest->GetController();
    Controller.UpdateWithSkeleton(Mesh->GetSkeleton(),false);
    Controller.OpenBracket(FText::FromString(TEXT("Apply validated hunter bone tracks")),false);
    Controller.RemoveAllBoneTracks(false);
    Controller.SetFrameRate(Source->GetDataModel()->GetFrameRate(),false);
    Controller.SetNumberOfFrames(Source->GetDataModel()->GetNumberOfFrames(),false);
    bool Good=true;
    TArray<FName> Tracks;Source->GetDataModel()->GetBoneTrackNames(Tracks);
    Good&=Tracks.Num()==236;
    TArray<FFrameNumber> Frames;
    for(int32 F=0;F<=Source->GetDataModel()->GetNumberOfFrames();++F)Frames.Add(FFrameNumber(F));
    for(const FName Bone:Tracks)
    {
        TArray<FTransform> Transforms;Source->GetDataModel()->GetBoneTrackTransforms(Bone,Frames,Transforms);
        if(Transforms.Num()!=Frames.Num()){Good=false;break;}
        TArray<FVector3f> P,S;TArray<FQuat4f> Q;
        for(const auto& T:Transforms){P.Add(FVector3f(T.GetTranslation()));Q.Add(FQuat4f(T.GetRotation()));S.Add(FVector3f(T.GetScale3D()));}
        Good&=Controller.AddBoneCurve(Bone,false);
        Good&=Controller.SetBoneTrackKeys(Bone,P,Q,S,false);
    }
    Controller.CloseBracket(false);Controller.NotifyPopulated();
    Dest->SetPreviewMesh(Mesh);
    Dest->MarkPackageDirty();
    Dest->CacheDerivedDataForCurrentPlatform();Dest->WaitOnExistingCompression();
    return Good&&Dest->GetDataModel()->GetNumberOfFrames()==Source->GetDataModel()->GetNumberOfFrames();
}

bool UHunterClothLibrary::BakeTestAnimation(const FString& SourceMeshPath,const FString& SourceAnimationPath,const FString& TargetMeshPath,const FString& CopyAnimationPath)
{
    if(!CopyAnimationPath.StartsWith(TEXT("/Game/提取资源/校准测试/"))||CopyAnimationPath==SourceAnimationPath)return false;
    auto* SourceMesh=LoadObject<USkeletalMesh>(nullptr,*SourceMeshPath);
    auto* TargetMesh=LoadObject<USkeletalMesh>(nullptr,*TargetMeshPath);
    auto* Source=LoadObject<UAnimSequence>(nullptr,*SourceAnimationPath);
    auto* Copy=LoadObject<UAnimSequence>(nullptr,*CopyAnimationPath);
    if(!SourceMesh||!TargetMesh||!Source||!Copy||Source==Copy||Source->IsValidAdditive())return false;
    Source->WaitOnExistingCompression();
    const auto& Ref=SourceMesh->GetRefSkeleton();const auto& TargetRef=TargetMesh->GetRefSkeleton();
    const int32 Frames=Source->GetDataModel()->GetNumberOfFrames();
    const FFrameRate Rate=Source->GetDataModel()->GetFrameRate();
    if(Frames<1||Frames>30000||Ref.GetNum()!=236||TargetRef.GetNum()!=376)return false;
    for(int32 I=0;I<Ref.GetNum();++I)
    {
        int32 J=TargetRef.FindBoneIndex(Ref.GetBoneName(I));if(J==INDEX_NONE)return false;
        const int32 P=Ref.GetParentIndex(I),Q=TargetRef.GetParentIndex(J);
        if((P==INDEX_NONE)!=(Q==INDEX_NONE)||(P!=INDEX_NONE&&Ref.GetBoneName(P)!=TargetRef.GetBoneName(Q)))return false;
    }
    UWorld::InitializationValues IV;IV.AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false).CreateFXSystem(false);
    UWorld* World=UWorld::CreateWorld(EWorldType::EditorPreview,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&IV);
    if(!World)return false;
    auto* C=NewObject<USkeletalMeshComponent>(World,NAME_None,RF_Transient);
    ON_SCOPE_EXIT{C->UnregisterComponent();C->DestroyComponent();World->DestroyWorld(false);World->RemoveFromRoot();};
    C->SetSkeletalMesh(SourceMesh);C->SetAnimationMode(EAnimationMode::AnimationSingleNode);C->SetDisablePostProcessBlueprint(true);
    C->SetDisableAnimCurves(true);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    C->RegisterComponentWithWorld(World);C->SetAnimation(Source);C->Stop();
    if(!C->GetSingleNodeInstance()||C->GetSingleNodeInstance()->GetCurrentAsset()!=Source)return false;
    struct FKeys{TArray<FVector3f> P,S;TArray<FQuat4f> Q;};TArray<FKeys> Keys;Keys.SetNum(Ref.GetNum());
    for(int32 F=0;F<=Frames;++F)
    {
        const double Time=F==Frames?Source->GetPlayLength():Rate.AsSeconds(FFrameTime(F));
        C->SetPosition(Time,false);C->TickAnimation(0,false);C->RefreshBoneTransforms();
        const auto& Pose=C->GetBoneSpaceTransforms();if(Pose.Num()!=Ref.GetNum())return false;
        for(int32 I=0;I<Pose.Num();++I)
        {
            FTransform T=Pose[I];
            // Store the unlocked root track, retaining the original root-motion
            // settings on the duplicated asset rather than baking away movement.
            if(I==0)Source->GetBoneTransform(T,FSkeletonPoseBoneIndex(0),FAnimExtractContext(Time),false);
            if(T.ContainsNaN())return false;
            Keys[I].P.Add(FVector3f(T.GetTranslation()));Keys[I].Q.Add(FQuat4f(T.GetRotation()));Keys[I].S.Add(FVector3f(T.GetScale3D()));
        }
    }
    Copy->SetSkeleton(TargetMesh->GetSkeleton());
    auto& Controller=Copy->GetController();
    Controller.UpdateWithSkeleton(TargetMesh->GetSkeleton(),false);
    Controller.OpenBracket(FText::FromString(TEXT("Bake verified hunter pose to test skeleton")),false);
    Controller.RemoveAllBoneTracks(false);Controller.SetFrameRate(Rate,false);Controller.SetNumberOfFrames(FFrameNumber(Frames),false);
    bool Good=true;
    for(int32 I=0;I<Ref.GetNum();++I)
    {
        const FName Bone=Ref.GetBoneName(I);
        Good&=Controller.AddBoneCurve(Bone,false);
        Good&=Controller.SetBoneTrackKeys(Bone,Keys[I].P,Keys[I].Q,Keys[I].S,false);
    }
    Controller.CloseBracket(false);Controller.NotifyPopulated();
    Copy->SetPreviewMesh(TargetMesh);Copy->CacheDerivedDataForCurrentPlatform();Copy->WaitOnExistingCompression();
    const auto* Notifies=FindFProperty<FArrayProperty>(UAnimSequenceBase::StaticClass(),TEXT("Notifies"));
    if(!Notifies)return false;
    FScriptArrayHelper SrcNotifies(Notifies,Notifies->ContainerPtrToValuePtr<void>(Source));
    FScriptArrayHelper DstNotifies(Notifies,Notifies->ContainerPtrToValuePtr<void>(Copy));
    if(SrcNotifies.Num()!=DstNotifies.Num())return false;
    for(int32 I=0;I<SrcNotifies.Num();++I)
    {
        const auto& A=*reinterpret_cast<FAnimNotifyEvent*>(SrcNotifies.GetRawPtr(I));
        const auto& B=*reinterpret_cast<FAnimNotifyEvent*>(DstNotifies.GetRawPtr(I));
        if(A.NotifyName!=B.NotifyName||!FMath::IsNearlyEqual(A.GetTriggerTime(),B.GetTriggerTime(),1.e-6f)||!FMath::IsNearlyEqual(A.GetDuration(),B.GetDuration(),1.e-6f))return false;
    }
    return Good&&FMath::IsNearlyEqual(Copy->GetPlayLength(),Source->GetPlayLength(),1.e-6);
}
