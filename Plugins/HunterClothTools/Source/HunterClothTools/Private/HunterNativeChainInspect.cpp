#include "HunterClothLibrary.h"
#include "AnimNode_HunterNativeCloth.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"
namespace
{
TArray<TSharedPtr<FJsonValue>> Values(std::initializer_list<double> V){TArray<TSharedPtr<FJsonValue>> A;for(double X:V)A.Add(MakeShared<FJsonValueNumber>(X));return A;}
TSharedPtr<FJsonObject> Pose(USkeletalMeshComponent* C,bool ComponentSpace=false)
{
    auto O=MakeShared<FJsonObject>();const auto& P=ComponentSpace?C->GetComponentSpaceTransforms():C->GetBoneSpaceTransforms();const auto& Ref=C->GetSkeletalMeshAsset()->GetRefSkeleton();
    for(int32 I=0;I<P.Num();++I){auto T=MakeShared<FJsonObject>();auto V=P[I].GetLocation(),S=P[I].GetScale3D();auto Q=P[I].GetRotation();T->SetArrayField(TEXT("t"),Values({V.X,V.Y,V.Z}));T->SetArrayField(TEXT("q"),Values({Q.W,Q.X,Q.Y,Q.Z}));T->SetArrayField(TEXT("s"),Values({S.X,S.Y,S.Z}));O->SetObjectField(Ref.GetBoneName(I).ToString(),T);}return O;
}
}
bool UHunterClothLibrary::InspectNativeChains(const FString& MeshPath,const FString& AnimationPath,const FString& OutputPath,float TimeStep,float TravelSpeed,float TurnSpeed)
{
    if(TimeStep<1.f/240.f||TimeStep>1.f/20.f)return false;
    auto* Mesh=LoadObject<USkeletalMesh>(nullptr,*MeshPath);auto* Anim=LoadObject<UAnimSequence>(nullptr,*AnimationPath);
    if(!Mesh||!Anim||!Mesh->GetPostProcessAnimBlueprint())return false;Anim->WaitOnExistingCompression();
    UWorld::InitializationValues IV;IV.AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false).CreateFXSystem(false);
    UWorld* W=UWorld::CreateWorld(EWorldType::EditorPreview,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&IV);if(!W)return false;
    auto* C=NewObject<USkeletalMeshComponent>(W,NAME_None,RF_Transient);auto* Base=NewObject<USkeletalMeshComponent>(W,NAME_None,RF_Transient);
    ON_SCOPE_EXIT{C->UnregisterComponent();C->DestroyComponent();Base->UnregisterComponent();Base->DestroyComponent();W->DestroyWorld(false);W->RemoveFromRoot();};
    for(auto* Item:{C,Base}){Item->SetSkeletalMesh(Mesh);Item->SetAnimationMode(EAnimationMode::AnimationSingleNode);Item->SetDisablePostProcessBlueprint(Item==Base);Item->SetAllowAnimCurveEvaluation(false);Item->SetCollisionEnabled(ECollisionEnabled::NoCollision);Item->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;Item->RegisterComponentWithWorld(W);Item->SetAnimation(Anim);Item->Stop();}
    auto* Instance=C->GetPostProcessInstance();if(!Instance)return false;
    FAnimNode_HunterNativeCloth* Node=nullptr;
    for(TFieldIterator<FStructProperty> P(Instance->GetClass());P;++P)if(P->Struct==FAnimNode_HunterNativeCloth::StaticStruct())Node=P->ContainerPtrToValuePtr<FAnimNode_HunterNativeCloth>(Instance);
    if(!Node||!Node->Data)return false;
    TArray<int32> Body;for(FName N:Node->Data->Configuration.ProtectedBones)Body.Add(Mesh->GetRefSkeleton().FindBoneIndex(N));
    double Pen=0,WorstPen=-1,LengthError=0,Displacement=0,BodyError=0;bool Finite=true;TSharedPtr<FJsonObject> Worst;
    TArray<TSharedPtr<FJsonValue>> Samples;const int32 Frames=FMath::CeilToInt(Anim->GetPlayLength()/TimeStep),Warm=FMath::CeilToInt(1./TimeStep);int32 Sample=0;
    for(int32 Frame=-Warm;Frame<=Frames;++Frame)
    {
        const float T=FMath::Clamp(Frame*TimeStep,0.f,Anim->GetPlayLength());
        for(auto* Item:{C,Base}){Item->SetWorldLocationAndRotation(FVector(T*TravelSpeed,0,0),FRotator(0,T*TurnSpeed,0));Item->SetPosition(T,false);Item->TickAnimation(TimeStep,false);Item->RefreshBoneTransforms();}
        const auto& A=C->GetBoneSpaceTransforms();const auto& B=Base->GetBoneSpaceTransforms();
        for(const auto& X:A)Finite&=!X.ContainsNaN();
        for(int32 I:Body){if(I<0)return false;BodyError=FMath::Max(BodyError,FVector::Dist(A[I].GetLocation(),B[I].GetLocation()));BodyError=FMath::Max(BodyError,A[I].GetRotation().AngularDistance(B[I].GetRotation()));BodyError=FMath::Max(BodyError,(A[I].GetScale3D()-B[I].GetScale3D()).Size());}
        if(Frame>=0&&Node->MaxPenetration>WorstPen)
        {WorstPen=Node->MaxPenetration;Worst=MakeShared<FJsonObject>();Worst->SetNumberField(TEXT("time"),T);Worst->SetNumberField(TEXT("penetration_cm"),Node->MaxPenetration);Worst->SetObjectField(TEXT("cloth"),Pose(C));Worst->SetObjectField(TEXT("base"),Pose(Base));}
        Pen=FMath::Max(Pen,Node->MaxPenetration);LengthError=FMath::Max(LengthError,Node->MaxLengthError);Displacement=FMath::Max(Displacement,Node->MaxDisplacement);
        if(Frame>=0&&Frame>=FMath::RoundToInt(Frames*Sample/4.0)&&Sample<5)
        {auto J=MakeShared<FJsonObject>();J->SetNumberField(TEXT("time"),T);J->SetObjectField(TEXT("cloth"),Pose(C));J->SetObjectField(TEXT("base"),Pose(Base));J->SetObjectField(TEXT("cloth_component"),Pose(C,true));J->SetObjectField(TEXT("base_component"),Pose(Base,true));J->SetNumberField(TEXT("penetration_cm"),Node->MaxPenetration);Samples.Add(MakeShared<FJsonValueObject>(J));++Sample;}
    }
    if(Worst)Samples.Add(MakeShared<FJsonValueObject>(Worst));
    auto R=MakeShared<FJsonObject>();R->SetStringField(TEXT("mesh"),MeshPath);R->SetStringField(TEXT("animation"),AnimationPath);R->SetNumberField(TEXT("step"),TimeStep);R->SetNumberField(TEXT("evaluations"),Node->Evaluations);R->SetNumberField(TEXT("resets"),Node->Resets);R->SetNumberField(TEXT("nodes"),Node->SimulatedNodes);R->SetNumberField(TEXT("max_body_error"),BodyError);R->SetNumberField(TEXT("max_length_error_cm"),LengthError);R->SetNumberField(TEXT("max_node_penetration_cm"),Pen);R->SetNumberField(TEXT("max_displacement_cm"),Displacement);R->SetBoolField(TEXT("finite"),Finite);R->SetBoolField(TEXT("success"),Finite&&BodyError<1.e-5&&LengthError<.01&&Node->Evaluations>Frames&&Node->SimulatedNodes==98);R->SetArrayField(TEXT("snapshots"),Samples);
    FString Text;FJsonSerializer::Serialize(R,TJsonWriterFactory<>::Create(&Text));return FFileHelper::SaveStringToFile(Text,*OutputPath,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
