#include "HunterClothLibrary.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/ScopeExit.h"

FString UHunterClothLibrary::SampleAnimationComponent(const FString& MeshPath,const FString& AnimationPath,float Time)
{
    auto* Mesh=LoadObject<USkeletalMesh>(nullptr,*MeshPath);
    auto* Anim=LoadObject<UAnimSequence>(nullptr,*AnimationPath);
    if(!Mesh||!Anim)return TEXT("{}");
    Anim->WaitOnExistingCompression();
    UWorld::InitializationValues IV;
    IV.AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false).CreateFXSystem(false);
    UWorld* World=UWorld::CreateWorld(EWorldType::EditorPreview,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&IV);
    if(!World)return TEXT("{}");
    auto* C=NewObject<USkeletalMeshComponent>(World,NAME_None,RF_Transient);
    ON_SCOPE_EXIT { C->UnregisterComponent();C->DestroyComponent();World->DestroyWorld(false);World->RemoveFromRoot(); };
    C->SetSkeletalMesh(Mesh);C->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    C->SetDisablePostProcessBlueprint(true);C->SetDisableAnimCurves(true);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    C->RegisterComponentWithWorld(World);C->SetAnimation(Anim);C->Stop();C->SetPosition(Time,false);
    if(!C->GetSingleNodeInstance()||C->GetSingleNodeInstance()->GetCurrentAsset()!=Anim)return TEXT("{}");
    C->TickAnimation(0,false);C->RefreshBoneTransforms();
    auto Root=MakeShared<FJsonObject>();
    const auto& Transforms=C->GetBoneSpaceTransforms();
    auto Numbers=[](std::initializer_list<double> V){TArray<TSharedPtr<FJsonValue>> A;for(double X:V)A.Add(MakeShared<FJsonValueNumber>(X));return A;};
    for(int32 I=0;I<Transforms.Num();++I)
    {
        const auto& T=Transforms[I];auto P=T.GetTranslation();auto Q=T.GetRotation();auto S=T.GetScale3D();
        auto J=MakeShared<FJsonObject>();J->SetArrayField(TEXT("t"),Numbers({P.X,P.Y,P.Z}));J->SetArrayField(TEXT("q"),Numbers({Q.W,Q.X,Q.Y,Q.Z}));J->SetArrayField(TEXT("s"),Numbers({S.X,S.Y,S.Z}));
        Root->SetObjectField(Mesh->GetRefSkeleton().GetBoneName(I).ToString(),J);
    }
    FString Out;FJsonSerializer::Serialize(Root,TJsonWriterFactory<>::Create(&Out));return Out;
}
