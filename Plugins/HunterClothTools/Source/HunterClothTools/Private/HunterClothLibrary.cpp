#include "HunterClothLibrary.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "PhysicsEngine/SphylElem.h"
#include "ClothingAsset.h"
#include "ChaosCloth/ChaosClothConfig.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace HunterCloth
{
using FJson = TSharedPtr<FJsonObject>;
static FString JsonText(const FJson& Object)
{
    FString Text; auto Writer=TJsonWriterFactory<>::Create(&Text); FJsonSerializer::Serialize(Object.ToSharedRef(),Writer); return Text;
}
static FString ClothError(const FString& Message)
{
    auto J=MakeShared<FJsonObject>(); J->SetBoolField(TEXT("success"),false);J->SetStringField(TEXT("error"),Message);
    UE_LOG(LogTemp,Error,TEXT("HunterCloth: %s"),*Message);return JsonText(J);
}
static FJson ReadJson(const FString& Path)
{
    FString Text;FJson J;if(FFileHelper::LoadFileToString(Text,*Path))FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),J);return J;
}
static double Num(const FJson& J,const TCHAR* Name,double Default)
{
    double V=Default;if(J)J->TryGetNumberField(Name,V);return V;
}
static bool Flag(const FJson& J,const TCHAR* Name,bool Default)
{
    bool V=Default;if(J)J->TryGetBoolField(Name,V);return V;
}
static FVector Vec(const TSharedPtr<FJsonValue>& J)
{
    const auto& A=J->AsArray();return A.Num()==3?FVector(A[0]->AsNumber(),A[1]->AsNumber(),A[2]->AsNumber()):FVector::ZeroVector;
}
static FJson Child(const FJson& J,const TCHAR* Name)
{
    const FJson* P=nullptr;return J&&J->TryGetObjectField(Name,P)?*P:nullptr;
}
static FString DiskHash(UObject* Object)
{
    const FString File=FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension());
    TArray<uint8> Bytes;if(!FFileHelper::LoadFileToArray(Bytes,*File))return TEXT("missing");
    FSHAHash H;FSHA1::HashBuffer(Bytes.GetData(),Bytes.Num(),H.Hash);return H.ToString();
}
static bool Save(UObject* Asset)
{
    UPackage* Package=Asset->GetOutermost();const FString File=FPackageName::LongPackageNameToFilename(Package->GetName(),FPackageName::GetAssetPackageExtension());
    FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;Args.SaveFlags=SAVE_NoError;
    return UPackage::SavePackage(Package,Asset,*File,Args);
}
static bool SameSkeleton(USkeleton* Skeleton,const TArray<FTransform>& Ref,const FString& Hash)
{
    const auto& Now=Skeleton->GetReferenceSkeleton().GetRefBonePose();if(Now.Num()!=Ref.Num()||DiskHash(Skeleton)!=Hash)return false;
    for(int32 I=0;I<Now.Num();++I)if(!Now[I].Equals(Ref[I],1.e-6))return false;return true;
}
static void WeightMap(FClothLODDataCommon& LOD,EWeightMapTargetCommon Target,const FString& Name,const TArray<float>& Values)
{
    auto& M=LOD.PhysicalMeshData.FindOrAddWeightMap(Target);M.Values=Values;M.CurrentTarget=(uint8)Target;M.bEnabled=true;M.Name=FName(*Name);
    LOD.PointWeightMaps.Add(M);
}
static TArray<float> FloatArray(const FJson& J,const TCHAR* Key,int32 Count,float Default)
{
    TArray<float> Result;Result.Init(Default,Count);const TArray<TSharedPtr<FJsonValue>>* A=nullptr;
    if(J->TryGetArrayField(Key,A)&&A->Num()==Count)for(int32 I=0;I<Count;++I)Result[I]=float((*A)[I]->AsNumber());return Result;
}
}

FString UHunterClothLibrary::Configure(const FString& MeshPath,const FString& PhysicsJsonPath,const FString& ClothJsonPath)
{
    using namespace HunterCloth;
    USkeletalMesh* Mesh=LoadObject<USkeletalMesh>(nullptr,*MeshPath);
    FJson Physics=ReadJson(PhysicsJsonPath),Cloths=ReadJson(ClothJsonPath);
    if(!Mesh||!Physics||!Cloths)return ClothError(TEXT("Missing mesh or invalid input JSON"));
    USkeleton* Skeleton=Mesh->GetSkeleton();if(!Skeleton||Mesh->GetRefSkeleton().GetNum()!=236)return ClothError(TEXT("Expected the existing 236-bone hunter mesh"));
    const TArray<FTransform> SkeletonRef=Skeleton->GetReferenceSkeleton().GetRefBonePose();const FString SkeletonHash=DiskHash(Skeleton);
    if(SkeletonHash==TEXT("missing"))return ClothError(TEXT("Cannot snapshot shared Skeleton package"));
    const TArray<TSharedPtr<FJsonValue>> *Items=nullptr,*Caps=nullptr;
    if(!Cloths->TryGetArrayField(TEXT("cloths"),Items)||Items->IsEmpty()||!Physics->TryGetArrayField(TEXT("capsules"),Caps))return ClothError(TEXT("Input needs cloths and capsules arrays"));
    FSkeletalMeshModel* Model=Mesh->GetImportedModel();if(!Model||Model->LODModels.IsEmpty())return ClothError(TEXT("Mesh has no imported LOD0"));
    // Validate every proxy and section before changing asset data.
    TArray<int32> Sections;TSet<int32> UniqueSections;
    for(const auto& Item:*Items)
    {
        const FJson J=Item->AsObject();FString Slot,Name;
        if(!J||!J->TryGetStringField(TEXT("material_slot"),Slot)||!J->TryGetStringField(TEXT("name"),Name))return ClothError(TEXT("Cloth requires name/material_slot"));
        int32 Section=INDEX_NONE;
        for(int32 I=0;I<Model->LODModels[0].Sections.Num();++I)
        {
            int32 MI=Model->LODModels[0].Sections[I].MaterialIndex;
            if(Mesh->GetMaterials().IsValidIndex(MI)&&Mesh->GetMaterials()[MI].ImportedMaterialSlotName==FName(*Slot))
            { if(Section!=INDEX_NONE)return ClothError(TEXT("Cloth material is split across sections; make a unique section per proxy"));Section=I; }
        }
        if(Section==INDEX_NONE||UniqueSections.Contains(Section))return ClothError(TEXT("Missing or repeated cloth material section: ")+Slot);
        UniqueSections.Add(Section);Sections.Add(Section);
        const TArray<TSharedPtr<FJsonValue>> *V=nullptr,*N=nullptr,*I=nullptr,*W=nullptr,*D=nullptr;
        if(!J->TryGetArrayField(TEXT("vertices"),V)||!J->TryGetArrayField(TEXT("normals"),N)||!J->TryGetArrayField(TEXT("indices"),I)||!J->TryGetArrayField(TEXT("weights"),W)||!J->TryGetArrayField(TEXT("max_distances"),D))return ClothError(TEXT("Proxy arrays missing"));
        if(V->Num()<3||V->Num()!=N->Num()||V->Num()!=W->Num()||V->Num()!=D->Num()||I->Num()%3)return ClothError(TEXT("Proxy array lengths inconsistent"));
        bool Pinned=false,Dynamic=false;
        for(int32 K=0;K<V->Num();++K)
        {
            if((*V)[K]->AsArray().Num()!=3||Vec((*V)[K]).ContainsNaN())return ClothError(TEXT("Invalid proxy position"));
            double Distance=(*D)[K]->AsNumber();if(!FMath::IsFinite(Distance)||Distance<0)return ClothError(TEXT("Invalid max distance"));Pinned|=Distance<=.001;Dynamic|=Distance>.001;
            const auto& Weights=(*W)[K]->AsArray();if(Weights.IsEmpty()||Weights.Num()>FClothVertBoneData::MaxTotalInfluences)return ClothError(TEXT("Invalid proxy skin influences"));
            double Total=0;for(const auto& Value:Weights){auto B=Value->AsObject();FString Bone;if(!B||!B->TryGetStringField(TEXT("bone"),Bone)||Mesh->GetRefSkeleton().FindBoneIndex(FName(*Bone))==INDEX_NONE)return ClothError(TEXT("Unknown proxy bone"));double Weight=Num(B,TEXT("weight"),0);if(!FMath::IsFinite(Weight)||Weight<0)return ClothError(TEXT("Invalid proxy weight"));Total+=Weight;}if(Total<.00001)return ClothError(TEXT("Zero total proxy skin weight"));
        }
        if(!Pinned||!Dynamic)return ClothError(TEXT("Every proxy must have fixed anchors and movable vertices"));
        for(const auto& Index:*I)if(Index->AsNumber()<0||Index->AsNumber()>=V->Num())return ClothError(TEXT("Proxy triangle index out of range"));
    }
    for(const auto& Value:*Caps)
    {auto C=Value->AsObject();FString Bone;if(!C||!C->TryGetStringField(TEXT("bone"),Bone)||Mesh->GetRefSkeleton().FindBoneIndex(FName(*Bone))==INDEX_NONE||Num(C,TEXT("radius"),0)<=0||!C->HasField(TEXT("a"))||!C->HasField(TEXT("b")))return ClothError(TEXT("Invalid collision capsule"));}

    FString PAPath=TEXT("/Game/提取资源/猎人/替罪羊_Scapegoat/布料/PA_Scapegoat_Cloth");Physics->TryGetStringField(TEXT("asset_path"),PAPath);
    if(!PAPath.StartsWith(TEXT("/Game/提取资源/猎人/替罪羊_Scapegoat/")))return ClothError(TEXT("Physics asset must remain inside Scapegoat folder"));
    UPhysicsAsset* PA=LoadObject<UPhysicsAsset>(nullptr,*PAPath);
    if(!PA){UPackage* Package=CreatePackage(*PAPath);PA=NewObject<UPhysicsAsset>(Package,*FPackageName::GetLongPackageAssetName(PAPath),RF_Public|RF_Standalone|RF_Transactional);FAssetRegistryModule::AssetCreated(PA);}
    PA->Modify();PA->SkeletalBodySetups.Empty();PA->ConstraintSetup.Empty();
    TMap<FName,USkeletalBodySetup*> Bodies;
    for(const auto& Value:*Caps)
    {
        auto J=Value->AsObject();FName Bone(*J->GetStringField(TEXT("bone")));USkeletalBodySetup*& Body=Bodies.FindOrAdd(Bone);
        if(!Body){Body=NewObject<USkeletalBodySetup>(PA,NAME_None,RF_Transactional);Body->BoneName=Bone;Body->PhysicsType=EPhysicsType::PhysType_Kinematic;PA->SkeletalBodySetups.Add(Body);}
        FVector A=Vec(J->TryGetField(TEXT("a"))),B=Vec(J->TryGetField(TEXT("b")));float Radius=float(Num(J,TEXT("radius"),1));
        if(A.Equals(B,.0001)){FKSphereElem S(Radius);S.Center=A;Body->AggGeom.SphereElems.Add(S);}
        else {FKSphylElem C(Radius,float((B-A).Size()));C.Center=(A+B)*.5;C.Rotation=FQuat::FindBetweenNormals(FVector::UpVector,(B-A).GetSafeNormal()).Rotator();Body->AggGeom.SphylElems.Add(C);}
    }
    PA->UpdateBodySetupIndexMap();PA->UpdateBoundsBodiesArray();PA->MarkPackageDirty();
    Mesh->Modify();
    TArray<TSharedPtr<FJsonValue>> ResultAssets;
    {
    // Match Persona's ApplyClothing: keep rebuild suspended until source-section metadata is set.
    FScopedSkeletalMeshPostEditChange ScopedPostEditChange(Mesh);
    // This tool owns cloth configuration on this mesh; rebuild its bindings deterministically.
    auto OldAssets=Mesh->GetMeshClothingAssets();
    for(UClothingAssetBase* Old:OldAssets)if(Old)Old->UnbindFromSkeletalMesh(Mesh);
    Mesh->GetMeshClothingAssets().Empty();
    auto* Shared=NewObject<UChaosClothSharedSimConfig>(Mesh,NAME_None,RF_Transactional);
    auto GlobalConfig=Child(Cloths,TEXT("config"));Shared->IterationCount=int32(Num(GlobalConfig,TEXT("iterations"),8));Shared->MaxIterationCount=int32(Num(GlobalConfig,TEXT("max_iterations"),16));Shared->SubdivisionCount=int32(Num(GlobalConfig,TEXT("substeps"),4));
    for(int32 ItemIndex=0;ItemIndex<Items->Num();++ItemIndex)
    {
        const FJson J=(*Items)[ItemIndex]->AsObject(),Config=Child(J,TEXT("config"));
        UClothingAssetCommon* Asset=NewObject<UClothingAssetCommon>(Mesh,MakeUniqueObjectName(Mesh,UClothingAssetCommon::StaticClass(),FName(*J->GetStringField(TEXT("name")))),RF_Transactional);
        *FindFProperty<FStructProperty>(UClothingAssetBase::StaticClass(),TEXT("AssetGuid"))->ContainerPtrToValuePtr<FGuid>(Asset)=FGuid::NewGuid();Asset->PhysicsAsset=PA;Asset->LodData.AddDefaulted();
        auto* ChaosConfig=NewObject<UChaosClothConfig>(Asset,NAME_None,RF_Transactional);
        ChaosConfig->CollisionThickness=float(Num(Config,TEXT("collision_thickness"),.6));ChaosConfig->FrictionCoefficient=float(Num(Config,TEXT("friction"),.3));
        ChaosConfig->bUseCCD=Flag(Config,TEXT("ccd"),true);ChaosConfig->bUseSelfCollisions=Flag(Config,TEXT("self_collision"),true);ChaosConfig->bUseSelfIntersections=Flag(Config,TEXT("self_intersections"),true);
        ChaosConfig->SelfCollisionThickness=float(Num(Config,TEXT("self_collision_thickness"),.4));ChaosConfig->SelfCollisionFriction=.2f;
        ChaosConfig->Density=float(Num(Config,TEXT("density"),.35));ChaosConfig->DampingCoefficient=float(Num(Config,TEXT("damping"),.1));
        ChaosConfig->EdgeStiffnessWeighted={float(Num(Config,TEXT("edge_stiffness"),.95)),float(Num(Config,TEXT("edge_stiffness"),.95))};
        ChaosConfig->BendingStiffnessWeighted={float(Num(Config,TEXT("bending_stiffness"),.08)),float(Num(Config,TEXT("bending_stiffness"),.08))};
        ChaosConfig->AreaStiffnessWeighted={float(Num(Config,TEXT("area_stiffness"),.9)),float(Num(Config,TEXT("area_stiffness"),.9))};
        ChaosConfig->TetherStiffness={float(Num(Config,TEXT("tether_stiffness"),1)),float(Num(Config,TEXT("tether_stiffness"),1))};
        ChaosConfig->AnimDriveStiffness={float(Num(Config,TEXT("anim_drive_low"),.02)),float(Num(Config,TEXT("anim_drive_high"),.18))};
        ChaosConfig->bUseGravityOverride=true;ChaosConfig->Gravity=FVector(0,0,-980.665);
        Asset->ClothConfigs.Add(UChaosClothConfig::StaticClass()->GetFName(),ChaosConfig);Asset->ClothConfigs.Add(UChaosClothSharedSimConfig::StaticClass()->GetFName(),Shared);
        const auto& Vertices=J->GetArrayField(TEXT("vertices"));const auto& Normals=J->GetArrayField(TEXT("normals"));const auto& Indices=J->GetArrayField(TEXT("indices"));const auto& Weights=J->GetArrayField(TEXT("weights"));
        auto& LOD=Asset->LodData[0];auto& Physical=LOD.PhysicalMeshData;Physical.Reset(Vertices.Num(),Indices.Num());
        for(int32 I=0;I<Mesh->GetRefSkeleton().GetNum();++I)Asset->UsedBoneNames.Add(Mesh->GetRefSkeleton().GetBoneName(I));
        for(int32 I=0;I<Vertices.Num();++I)
        {
            Physical.Vertices[I]=FVector3f(Vec(Vertices[I]));Physical.Normals[I]=FVector3f(Vec(Normals[I]).GetSafeNormal());
            const auto& W=Weights[I]->AsArray();double Total=0;for(const auto& V:W)Total+=V->AsObject()->GetNumberField(TEXT("weight"));
            auto& Bone=Physical.BoneData[I];Bone.NumInfluences=W.Num();
            for(int32 K=0;K<W.Num();++K){auto B=W[K]->AsObject();Bone.BoneIndices[K]=uint16(Mesh->GetRefSkeleton().FindBoneIndex(FName(*B->GetStringField(TEXT("bone")))));Bone.BoneWeights[K]=float(B->GetNumberField(TEXT("weight"))/Total);}
        }
        for(int32 I=0;I<Indices.Num();++I)Physical.Indices[I]=uint32(Indices[I]->AsNumber());
        WeightMap(LOD,EWeightMapTargetCommon::MaxDistance,TEXT("MaxDistance"),FloatArray(J,TEXT("max_distances"),Vertices.Num(),0));
        WeightMap(LOD,EWeightMapTargetCommon::BackstopDistance,TEXT("BackstopDistance"),FloatArray(J,TEXT("backstop_distances"),Vertices.Num(),0));
        WeightMap(LOD,EWeightMapTargetCommon::BackstopRadius,TEXT("BackstopRadius"),FloatArray(J,TEXT("backstop_radii"),Vertices.Num(),0));
        WeightMap(LOD,EWeightMapTargetCommon::AnimDriveStiffness,TEXT("AnimDrive"),FloatArray(J,TEXT("anim_drive"),Vertices.Num(),0));
        LOD.bUseMultipleInfluences=false;LOD.bSmoothTransition=true;
        Asset->RefreshBoneMapping(Mesh);Asset->InvalidateAllCachedData();Asset->BuildLodTransitionData();Mesh->AddClothingAsset(Asset);
        if(!Asset->BindToSkeletalMesh(Mesh,0,Sections[ItemIndex],0))return ClothError(TEXT("Cloth binding failed"));
        auto& BoundLOD=Mesh->GetImportedModel()->LODModels[0];
        const auto& BoundSection=BoundLOD.Sections[Sections[ItemIndex]];
        auto& SourceSection=BoundLOD.UserSectionsData.FindOrAdd(BoundSection.OriginalDataSectionIndex);
        SourceSection.CorrespondClothAssetIndex=int16(Mesh->GetMeshClothingAssets().IndexOfByKey(Asset));
        SourceSection.ClothingData.AssetGuid=Asset->GetAssetGuid();SourceSection.ClothingData.AssetLodIndex=0;
        int32 PinnedCount=0;for(float Distance:Physical.FindWeightMap(EWeightMapTargetCommon::MaxDistance)->Values)if(Distance<=KINDA_SMALL_NUMBER)++PinnedCount;
        auto A=MakeShared<FJsonObject>();A->SetStringField(TEXT("name"),Asset->GetName());A->SetNumberField(TEXT("vertices"),Physical.Vertices.Num());A->SetNumberField(TEXT("section"),Sections[ItemIndex]);A->SetNumberField(TEXT("fixed"),PinnedCount);ResultAssets.Add(MakeShared<FJsonValueObject>(A));
    }
    if(!Mesh->GetPhysicsAsset())Mesh->SetPhysicsAsset(PA);
    }
    Mesh->MarkPackageDirty();
    if(!SameSkeleton(Skeleton,SkeletonRef,SkeletonHash))return ClothError(TEXT("Shared Skeleton changed unexpectedly; nothing saved"));
    if(!Save(PA)||!Save(Mesh))return ClothError(TEXT("Saving cloth mesh/physics asset failed"));
    if(!SameSkeleton(Skeleton,SkeletonRef,SkeletonHash))return ClothError(TEXT("Shared Skeleton changed after save"));
    int32 ImportedBound=0,RenderBound=0;
    for(const auto& S:Mesh->GetImportedModel()->LODModels[0].Sections)if(S.HasClothingData()&&S.ClothingData.AssetGuid.IsValid())++ImportedBound;
    if(auto* Render=Mesh->GetResourceForRendering())if(Render->LODRenderData.Num())for(const auto& S:Render->LODRenderData[0].RenderSections)if(S.HasClothingData()&&S.ClothingData.AssetGuid.IsValid())++RenderBound;
    TArray<UClothingAssetBase*> InUse;Mesh->GetClothingAssetsInUse(InUse);
    auto Result=MakeShared<FJsonObject>();Result->SetBoolField(TEXT("success"),ImportedBound==Items->Num()&&RenderBound==Items->Num()&&InUse.Num()==Items->Num());Result->SetBoolField(TEXT("skeleton_unchanged"),true);Result->SetStringField(TEXT("physics_asset"),PA->GetPathName());Result->SetArrayField(TEXT("cloths"),ResultAssets);Result->SetNumberField(TEXT("imported_bound_sections"),ImportedBound);Result->SetNumberField(TEXT("render_bound_sections"),RenderBound);Result->SetNumberField(TEXT("assets_in_use"),InUse.Num());return JsonText(Result);
}

