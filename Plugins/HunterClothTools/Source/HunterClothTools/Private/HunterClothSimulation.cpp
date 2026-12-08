#include "HunterClothLibrary.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "ClothingAsset.h"
#include "ClothingSimulationInstance.h"
#include "ClothingSimulationFactory.h"
#include "ClothingSystemRuntimeTypes.h"
#include "ChaosCloth/ChaosClothingSimulation.h"
#include "ChaosCloth/ChaosClothingSimulationSolver.h"
#include "ChaosCloth/ChaosClothingSimulationFactory.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"

namespace HunterClothSimulation
{
using JArray = TArray<TSharedPtr<FJsonValue>>;
static TSharedPtr<FJsonValue> Number(double V) { return MakeShared<FJsonValueNumber>(FMath::IsFinite(V) ? V : 0.0); }
static TSharedPtr<FJsonValue> Vector(const FVector& V) { return MakeShared<FJsonValueArray>(JArray{Number(V.X),Number(V.Y),Number(V.Z)}); }
static TSharedPtr<FJsonValue> Object(const TSharedPtr<FJsonObject>& V) { return MakeShared<FJsonValueObject>(V); }
static FString Json(const TSharedPtr<FJsonObject>& V)
{
    FString Text;
    auto Writer=TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
    FJsonSerializer::Serialize(V.ToSharedRef(),Writer);
    return Text;
}
static FString Failure(const FString& Message)
{
    auto J=MakeShared<FJsonObject>();J->SetBoolField(TEXT("success"),false);J->SetStringField(TEXT("error"),Message);return Json(J);
}
static int32 ActualSubsteps(FClothingSimulationInstance& Instance)
{
    // UE 5.7's interface statistic is only initialized before actors load their solver config.
    if(Instance.GetClothingSimulationFactory()->IsA<UChaosClothingSimulationFactory>())
    {
        PRAGMA_DISABLE_DEPRECATION_WARNINGS
        auto* Simulation=static_cast<Chaos::FClothingSimulation*>(Instance.GetClothingSimulation());
        PRAGMA_ENABLE_DEPRECATION_WARNINGS
        return Simulation->GetSolver()->GetNumUsedSubsteps();
    }
    return Instance.GetClothingSimulation()->GetNumSubsteps();
}
struct FCapsule
{
    FString Name;
    FName Bone;
    int32 BoneIndex=INDEX_NONE;
    FVector A=FVector::ZeroVector, B=FVector::ZeroVector;
    double Radius=0;
};
struct FSample
{
    double Time=0;
    FString Label;
    double MinimumDistance=0;
    TArray<FTransform> Bones;
    TMap<int32,FClothSimulData> Cloth;
    TArray<FCapsule> Capsules;
};
static TArray<FCapsule> LocalCapsules(USkeletalMesh* Mesh)
{
    TArray<FCapsule> Out;
    TSet<UPhysicsAsset*> Seen;
    for(UClothingAssetBase* Base:Mesh->GetMeshClothingAssets())
    {
        auto* Asset=Cast<UClothingAssetCommon>(Base);
        UPhysicsAsset* PA=Asset?Asset->PhysicsAsset.Get():nullptr;
        if(!PA||Seen.Contains(PA))continue;
        Seen.Add(PA);
        for(USkeletalBodySetup* Body:PA->SkeletalBodySetups)
        {
            if(!Body)continue;
            const int32 Bone=Mesh->GetRefSkeleton().FindBoneIndex(Body->BoneName);
            if(Bone==INDEX_NONE)continue;
            int32 Index=0;
            for(const FKSphylElem& S:Body->AggGeom.SphylElems)
            {
                FCapsule C;C.Name=Body->BoneName.ToString()+FString::Printf(TEXT("_capsule_%d"),Index++);C.Bone=Body->BoneName;C.BoneIndex=Bone;
                const FVector Offset=S.Rotation.RotateVector(FVector(0,0,S.Length*.5));
                C.A=S.Center-Offset;C.B=S.Center+Offset;C.Radius=S.Radius;Out.Add(C);
            }
            for(const FKSphereElem& S:Body->AggGeom.SphereElems)
            {
                FCapsule C;C.Name=Body->BoneName.ToString()+FString::Printf(TEXT("_sphere_%d"),Index++);C.Bone=Body->BoneName;C.BoneIndex=Bone;C.A=C.B=S.Center;C.Radius=S.Radius;Out.Add(C);
            }
        }
    }
    return Out;
}
static TArray<FCapsule> PoseCapsules(const TArray<FCapsule>& Local,const TArray<FTransform>& Bones)
{
    TArray<FCapsule> Out=Local;
    for(FCapsule& C:Out)
    {
        const FTransform& T=Bones[C.BoneIndex];C.A=T.TransformPosition(C.A);C.B=T.TransformPosition(C.B);C.Radius*=T.GetScale3D().GetAbsMax();
    }
    return Out;
}
static JArray CapsuleJson(const TArray<FCapsule>& Capsules)
{
    JArray Out;
    for(const auto& C:Capsules)
    {
        auto J=MakeShared<FJsonObject>();J->SetStringField(TEXT("name"),C.Name);J->SetStringField(TEXT("bone"),C.Bone.ToString());J->SetField(TEXT("a"),Vector(C.A));J->SetField(TEXT("b"),Vector(C.B));J->SetNumberField(TEXT("radius"),C.Radius);Out.Add(Object(J));
    }
    return Out;
}
static TArray<FTransform> ReferenceGlobal(USkeletalMesh* Mesh)
{
    TArray<FTransform> Result=Mesh->GetRefSkeleton().GetRefBonePose();
    for(int32 I=0;I<Result.Num();++I)
    {
        const int32 Parent=Mesh->GetRefSkeleton().GetParentIndex(I);if(Parent!=INDEX_NONE)Result[I]=Result[I]*Result[Parent];
    }
    return Result;
}
static double ClothBlend(const FSkelMeshSection& S,int32 V)
{
    return S.ClothMappingDataLODs.Num()&&S.ClothMappingDataLODs[0].IsValidIndex(V)?1.0-S.ClothMappingDataLODs[0][V].SourceMeshVertIndices[3]/65535.0:0.0;
}
static TSharedPtr<FJsonObject> Topology(USkeletalMesh* Mesh,const FSkeletalMeshLODModel& LOD)
{
    auto J=MakeShared<FJsonObject>();JArray Pos,UV,Indices,Blend,Sections;
    Pos.SetNum(LOD.NumVertices);UV.SetNum(LOD.NumVertices);Blend.SetNum(LOD.NumVertices);
    for(int32 SIndex=0;SIndex<LOD.Sections.Num();++SIndex)
    {
        const auto& S=LOD.Sections[SIndex];
        for(int32 V=0;V<S.SoftVertices.Num();++V)
        {
            const int32 I=S.BaseVertexIndex+V;const auto& SV=S.SoftVertices[V];Pos[I]=Vector(FVector(SV.Position));UV[I]=MakeShared<FJsonValueArray>(JArray{Number(SV.UVs[0].X),Number(SV.UVs[0].Y)});Blend[I]=Number(ClothBlend(S,V));
        }
        auto SJ=MakeShared<FJsonObject>();SJ->SetNumberField(TEXT("index"),SIndex);SJ->SetStringField(TEXT("material_slot"),Mesh->GetMaterials()[S.MaterialIndex].ImportedMaterialSlotName.ToString());SJ->SetNumberField(TEXT("base_index"),S.BaseIndex);SJ->SetNumberField(TEXT("num_triangles"),S.NumTriangles);SJ->SetNumberField(TEXT("base_vertex"),S.BaseVertexIndex);SJ->SetNumberField(TEXT("num_vertices"),S.SoftVertices.Num());SJ->SetNumberField(TEXT("cloth_asset_index"),S.CorrespondClothAssetIndex);Sections.Add(Object(SJ));
    }
    for(uint32 I:LOD.IndexBuffer)Indices.Add(Number(I));
    J->SetArrayField(TEXT("positions_ref"),Pos);J->SetArrayField(TEXT("uv0"),UV);J->SetArrayField(TEXT("indices"),Indices);J->SetArrayField(TEXT("cloth_blend"),Blend);J->SetArrayField(TEXT("sections"),Sections);return J;
}
static FVector ClothWorldPosition(const FClothSimulData& D,int32 I)
{
    return D.Transform.TransformPosition(FVector(D.Positions[I]));
}
static JArray RenderPositions(const FSkeletalMeshLODModel& LOD,const TArray<FTransform>& Ref,const FSample& Sample)
{
    JArray Out;Out.SetNum(LOD.NumVertices);
    for(const auto& Section:LOD.Sections)
    {
        const FClothSimulData* Sim=Sample.Cloth.Find(Section.CorrespondClothAssetIndex);
        for(int32 V=0;V<Section.SoftVertices.Num();++V)
        {
            const auto& Vertex=Section.SoftVertices[V];FVector Position=FVector::ZeroVector;
            for(int32 W=0;W<MAX_TOTAL_INFLUENCES;++W)
            {
                if(!Vertex.InfluenceWeights[W])continue;
                const int32 Bone=Section.BoneMap[Vertex.InfluenceBones[W]];
                Position+=Sample.Bones[Bone].TransformPosition(Ref[Bone].InverseTransformPosition(FVector(Vertex.Position)))*(Vertex.InfluenceWeights[W]/65535.0);
            }
            const double Blend=ClothBlend(Section,V);
            if(Sim&&Blend>0)
            {
                const auto& M=Section.ClothMappingDataLODs[0][V];const auto& BC=M.PositionBaryCoordsAndDist;FVector SimPosition=FVector::ZeroVector;
                for(int32 K=0;K<3;++K)
                {
                    const int32 Index=M.SourceMeshVertIndices[K];
                    if(Sim->Positions.IsValidIndex(Index)&&Sim->Normals.IsValidIndex(Index))
                    {
                        SimPosition+=(ClothWorldPosition(*Sim,Index)+Sim->Transform.TransformVector(FVector(Sim->Normals[Index]))*BC.W)*BC[K];
                    }
                }
                // Component transform is identity; this is the engine CPU cloth mapping formula in component centimeters.
                Position=FMath::Lerp(Position,SimPosition,Blend);
            }
            Out[Section.BaseVertexIndex+V]=Vector(Position);
        }
    }
    return Out;
}
static TSharedPtr<FJsonObject> Snapshot(USkeletalMesh* Mesh,const FSkeletalMeshLODModel& LOD,const TArray<FTransform>& Ref,const FSample& S,double Duration,const FString& Label)
{
    auto J=MakeShared<FJsonObject>();J->SetNumberField(TEXT("time"),S.Time);J->SetNumberField(TEXT("fraction"),Duration>0?S.Time/Duration:0);J->SetStringField(TEXT("label"),Label);J->SetNumberField(TEXT("min_capsule_distance"),S.MinimumDistance);
    J->SetArrayField(TEXT("positions"),RenderPositions(LOD,Ref,S));J->SetArrayField(TEXT("capsules"),CapsuleJson(S.Capsules));
    JArray Bones,Cloths;
    for(int32 I=0;I<S.Bones.Num();++I)
    {
        auto B=MakeShared<FJsonObject>();const auto& T=S.Bones[I];const FQuat Q=T.GetRotation();B->SetStringField(TEXT("name"),Mesh->GetRefSkeleton().GetBoneName(I).ToString());B->SetField(TEXT("translation"),Vector(T.GetTranslation()));B->SetArrayField(TEXT("rotation_xyzw"),JArray{Number(Q.X),Number(Q.Y),Number(Q.Z),Number(Q.W)});B->SetField(TEXT("scale"),Vector(T.GetScale3D()));Bones.Add(Object(B));
    }
    for(const auto& Entry:S.Cloth)
    {
        auto C=MakeShared<FJsonObject>();C->SetNumberField(TEXT("asset_index"),Entry.Key);JArray P,N,M;
        const auto& D=Entry.Value;for(int32 I=0;I<D.Positions.Num();++I){P.Add(Vector(ClothWorldPosition(D,I)));N.Add(Vector(D.Transform.TransformVector(FVector(D.Normals[I]))));}
        auto* Asset=Cast<UClothingAssetCommon>(Mesh->GetMeshClothingAssets()[Entry.Key]);
        if(Asset&&Asset->LodData.IsValidIndex(D.LODIndex))
        {
            const auto* Map=Asset->LodData[D.LODIndex].PhysicalMeshData.WeightMaps.Find(uint32(EWeightMapTargetCommon::MaxDistance));if(Map)for(float W:Map->Values)M.Add(Number(W));
        }
        C->SetArrayField(TEXT("positions"),P);C->SetArrayField(TEXT("normals"),N);C->SetArrayField(TEXT("max_distances"),M);Cloths.Add(Object(C));
    }
    J->SetArrayField(TEXT("bones"),Bones);J->SetArrayField(TEXT("cloths"),Cloths);return J;
}
}

FString UHunterClothLibrary::Simulate(const FString& MeshPath,const FString& AnimationPath,const FString& OutputPath,float TimeStep)
{
    using namespace HunterClothSimulation;
    if(TimeStep<1.0f/240.f||TimeStep>.1f)return Failure(TEXT("TimeStep must be within [1/240, 0.1] seconds"));
    USkeletalMesh* Mesh=LoadObject<USkeletalMesh>(nullptr,*MeshPath);UAnimSequence* Animation=LoadObject<UAnimSequence>(nullptr,*AnimationPath);
    if(!Mesh||!Animation||Mesh->GetSkeleton()!=Animation->GetSkeleton())return Failure(TEXT("Mesh/animation missing or skeleton mismatch"));
    if(!Mesh->GetImportedModel()||!Mesh->GetImportedModel()->LODModels.Num()||!Mesh->GetMeshClothingAssets().Num())return Failure(TEXT("Mesh has no imported LOD or cloth"));
    const auto& LOD=Mesh->GetImportedModel()->LODModels[0];const TArray<FTransform> Ref=ReferenceGlobal(Mesh);const TArray<FCapsule> Local=LocalCapsules(Mesh);
    if(!Local.Num())return Failure(TEXT("No cloth PhysicsAsset capsules found"));
    UWorld::InitializationValues IV;
    IV.AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(true).SetTransactional(false).CreateFXSystem(false);
    UWorld* World=UWorld::CreateWorld(EWorldType::EditorPreview,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&IV);
    if(!World)return Failure(TEXT("Could not create transient preview world"));
    USkeletalMeshComponent* Component=NewObject<USkeletalMeshComponent>(World,NAME_None,RF_Transient);
    ON_SCOPE_EXIT
    {
        Component->ReleaseAllClothingResources();Component->UnregisterComponent();Component->DestroyComponent();World->DestroyWorld(false);World->RemoveFromRoot();
    };
    Component->SetAnimationMode(EAnimationMode::AnimationSingleNode);Component->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Component->SetDisablePostProcessBlueprint(true);Component->bEnableUpdateRateOptimizations=false;Component->SetUpdateClothInEditor(true);Component->ClothBlendWeight=1;Component->bWaitForParallelClothTask=true;
    Component->SetSkeletalMesh(Mesh);Component->SetForcedLOD(1);Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->RegisterComponentWithWorld(World);
    // InitAnim creates the SingleNodeInstance only during registration. Before this, SetAnimation silently does nothing.
    Component->SetAnimation(Animation);Component->Stop();Component->SetPosition(0,false);
    if(!Component->GetSingleNodeInstance()||Component->GetSingleNodeInstance()->GetCurrentAsset()!=Animation)return Failure(TEXT("SingleNode animation assignment failed after component registration"));
    Component->TickAnimation(0,false);Component->RefreshBoneTransforms();
    auto& Instances=Component->GetClothingSimulationInstances();
    if(!Instances.Num())
    {
        TArray<UClothingAssetBase*> InUse;Mesh->GetClothingAssetsInUse(InUse);
        UClothingSimulationFactory* Factory=UClothingSimulationFactory::GetClothingSimulationFactory(Mesh->GetMeshClothingAssets()[0]);
        return Failure(FString::Printf(TEXT("Chaos created no simulation instances: registered=%d physics_scene=%d simulate_physics=%d assets=%d in_use=%d predicted_lod=%d factory=%s"),Component->IsRegistered(),World->GetPhysicsScene()!=nullptr,World->bShouldSimulatePhysics,Mesh->GetMeshClothingAssets().Num(),InUse.Num(),Component->GetPredictedLODLevel(),Factory?*Factory->GetClass()->GetName():TEXT("none")));
    }
    Component->ForceClothNextUpdateTeleportAndReset();
    TMap<int32,FClothSimulData> Data;
    double LastSolverWallMs=0,LastPoseEvaluationMs=0;
    const auto Step=[&](double Time,float DT)
    {
        const double PoseStart=FPlatformTime::Seconds();
        Component->SetPosition(float(Time),false);Component->TickAnimation(0,false);Component->RefreshBoneTransforms();
        LastPoseEvaluationMs=(FPlatformTime::Seconds()-PoseStart)*1000.;LastSolverWallMs=0;
        for(auto& Instance:Instances)
        {
            Instance.FillContextAndPrepareTick(Component,DT,false);Instance.SyncClothingInteractor();
            const double SolverStart=FPlatformTime::Seconds();Instance.Simulate();LastSolverWallMs+=(FPlatformTime::Seconds()-SolverStart)*1000.;
        }
        Data.Reset();for(auto& Instance:Instances)Instance.AppendSimulationData(Data,Component,nullptr);
        Component->ResetClothTeleportMode();
    };
    const int32 WarmupSteps=FMath::CeilToInt(1.0/TimeStep);
    for(int32 I=0;I<WarmupSteps;++I)Step(0,TimeStep);
    if(Data.IsEmpty())return Failure(TEXT("Simulation returned no particle data after warmup"));
    int32 DynamicCount=0,FixedCount=0;
    for(auto& I:Instances){DynamicCount+=I.GetClothingSimulation()->GetNumDynamicParticles();FixedCount+=I.GetClothingSimulation()->GetNumKinematicParticles();}
    if(!DynamicCount)return Failure(TEXT("Simulation has no dynamic particles"));
    const double Duration=Animation->GetPlayLength();const int32 NumSteps=FMath::CeilToInt(Duration/TimeStep);
    TSet<int32> CaptureSteps;TMap<int32,FString> CaptureLabels;
    for(int32 I=0;I<5;++I){const int32 Index=FMath::RoundToInt(NumSteps*I/4.0);CaptureSteps.Add(Index);CaptureLabels.Add(Index,FString::Printf(TEXT("fraction_%d"),I));}
    for(double Time:{.9333333,3.1666667,3.7833333})if(Duration>=Time)
    {
        const int32 Index=FMath::RoundToInt(Time/TimeStep);CaptureSteps.Add(Index);
        if(!CaptureLabels.Contains(Index))CaptureLabels.Add(Index,FString::Printf(TEXT("regression_%.6fs"),Time));
    }
    TArray<FSample> Samples;FSample Worst;double WorstDistance=DBL_MAX,MaxSpeed=0,MaxSkinSeparation=0,MaxBoneTranslation=0,MaxBoneAngle=0;bool AllFinite=true;JArray Steps;
    const TArray<FTransform> FirstBones=Component->GetComponentSpaceTransforms();
    double ReportedSolverTotal=0,ReportedSolverMax=0,SolverWallTotal=0,SolverWallMax=0,PoseEvaluationTotal=0;
    TMap<int32,TArray<FVector>> Previous;
    const auto Record=[&](int32 StepIndex,double Time,float DT)
    {
        FSample S;S.Time=Time;S.Bones=Component->GetComponentSpaceTransforms();S.Capsules=PoseCapsules(Local,S.Bones);
        for(int32 I=0;I<S.Bones.Num();++I)
        {
            MaxBoneTranslation=FMath::Max(MaxBoneTranslation,FVector::Distance(FirstBones[I].GetTranslation(),S.Bones[I].GetTranslation()));
            MaxBoneAngle=FMath::Max(MaxBoneAngle,FMath::RadiansToDegrees(FirstBones[I].GetRotation().AngularDistance(S.Bones[I].GetRotation())));
        }
        double Minimum=DBL_MAX,Speed=0,Separation=0;int32 Penetrating=0,ObservedDynamic=0;bool Finite=true;
        for(const auto& Entry:Data)
        {
            auto* Asset=Cast<UClothingAssetCommon>(Mesh->GetMeshClothingAssets()[Entry.Key]);const auto& D=Entry.Value;
            if(!Asset||!Asset->LodData.IsValidIndex(D.LODIndex)){Finite=false;continue;}
            const auto& Physical=Asset->LodData[D.LODIndex].PhysicalMeshData;const auto* Mask=Physical.WeightMaps.Find(uint32(EWeightMapTargetCommon::MaxDistance));
            auto& Prev=Previous.FindOrAdd(Entry.Key);const bool HasPrevious=Prev.Num()==D.Positions.Num();TArray<FVector> Current;Current.Reserve(D.Positions.Num());
            for(int32 I=0;I<D.Positions.Num();++I)
            {
                const FVector P=ClothWorldPosition(D,I);Current.Add(P);
                if(P.ContainsNaN()||P.GetAbsMax()>1.e8){Finite=false;continue;}
                if(!Mask||!Mask->Values.IsValidIndex(I)||Mask->Values[I]<=KINDA_SMALL_NUMBER)continue;
                ++ObservedDynamic;
                if(HasPrevious&&DT>0)Speed=FMath::Max(Speed,FVector::Distance(P,Prev[I])/DT);
                double PointMinimum=DBL_MAX;for(const auto& C:S.Capsules)PointMinimum=FMath::Min(PointMinimum,FMath::PointDistToSegment(P,C.A,C.B)-C.Radius);
                Minimum=FMath::Min(Minimum,PointMinimum);if(PointMinimum<-.1)++Penetrating;
                if(Physical.BoneData.IsValidIndex(I)&&Physical.Vertices.IsValidIndex(I))
                {
                    FVector Skin=FVector::ZeroVector;const auto& B=Physical.BoneData[I];
                    for(int32 W=0;W<B.NumInfluences;++W)
                    {
                        const int32 MeshBone=Asset->UsedBoneIndices[B.BoneIndices[W]];Skin+=S.Bones[MeshBone].TransformPosition(Ref[MeshBone].InverseTransformPosition(FVector(Physical.Vertices[I])))*B.BoneWeights[W];
                    }
                    Separation=FMath::Max(Separation,FVector::Distance(P,Skin));
                }
            }
            Prev=MoveTemp(Current);
        }
        if(!ObservedDynamic||Minimum==DBL_MAX){Finite=false;Minimum=0;}
        S.MinimumDistance=Minimum;
        double SolverMs=0;for(auto& Instance:Instances)SolverMs+=Instance.GetClothingSimulation()->GetSimulationTime();
        ReportedSolverTotal+=SolverMs;ReportedSolverMax=FMath::Max(ReportedSolverMax,SolverMs);SolverWallTotal+=LastSolverWallMs;SolverWallMax=FMath::Max(SolverWallMax,LastSolverWallMs);PoseEvaluationTotal+=LastPoseEvaluationMs;
        auto J=MakeShared<FJsonObject>();J->SetNumberField(TEXT("time"),Time);J->SetNumberField(TEXT("min_capsule_distance"),Minimum);J->SetNumberField(TEXT("max_speed"),Speed);J->SetNumberField(TEXT("max_skin_separation"),Separation);J->SetBoolField(TEXT("finite"),Finite);J->SetNumberField(TEXT("dynamic_particles"),ObservedDynamic);J->SetNumberField(TEXT("penetrating_particles_0_1cm"),Penetrating);Steps.Add(Object(J));
        J->SetNumberField(TEXT("solver_ms"),SolverMs);J->SetNumberField(TEXT("solver_wall_ms"),LastSolverWallMs);J->SetNumberField(TEXT("pose_evaluation_ms"),LastPoseEvaluationMs);
        AllFinite&=Finite;MaxSpeed=FMath::Max(MaxSpeed,Speed);MaxSkinSeparation=FMath::Max(MaxSkinSeparation,Separation);
        const bool IsWorst=Minimum<WorstDistance;const bool Capture=CaptureSteps.Contains(StepIndex);
        if(IsWorst||Capture)S.Cloth=Data;
        if(IsWorst){WorstDistance=Minimum;Worst=S;}
        if(Capture){S.Label=CaptureLabels[StepIndex];Samples.Add(MoveTemp(S));}
    };
    Record(0,0,TimeStep);
    for(int32 I=1;I<=NumSteps;++I)
    {
        const double Time=FMath::Min(Duration,I*double(TimeStep));const double PrevTime=FMath::Min(Duration,(I-1)*double(TimeStep));const float DT=float(Time-PrevTime);
        Step(Time,DT);Record(I,Time,DT);
        if((I%60)==0)UE_LOG(LogTemp,Display,TEXT("Hunter cloth simulation %s: %.2f / %.2f seconds"),*Animation->GetName(),Time,Duration);
    }
    auto Result=MakeShared<FJsonObject>();Result->SetBoolField(TEXT("success"),AllFinite);Result->SetStringField(TEXT("mesh"),MeshPath);Result->SetStringField(TEXT("animation"),AnimationPath);Result->SetStringField(TEXT("coordinates"),TEXT("UE component-local centimeters; identity component/world; bones are component-space; topology UV0 unmodified"));Result->SetNumberField(TEXT("duration"),Duration);Result->SetNumberField(TEXT("time_step"),TimeStep);Result->SetNumberField(TEXT("warmup_seconds"),WarmupSteps*TimeStep);Result->SetObjectField(TEXT("topology"),Topology(Mesh,LOD));Result->SetArrayField(TEXT("steps"),Steps);
    JArray Frames;for(int32 I=0;I<Samples.Num();++I)Frames.Add(Object(Snapshot(Mesh,LOD,Ref,Samples[I],Duration,Samples[I].Label)));Frames.Add(Object(Snapshot(Mesh,LOD,Ref,Worst,Duration,TEXT("worst_penetration"))));Result->SetArrayField(TEXT("snapshots"),Frames);
    auto Summary=MakeShared<FJsonObject>();Summary->SetBoolField(TEXT("all_finite"),AllFinite);Summary->SetNumberField(TEXT("dynamic_particles"),DynamicCount);Summary->SetNumberField(TEXT("fixed_particles"),FixedCount);Summary->SetNumberField(TEXT("min_capsule_distance"),WorstDistance);Summary->SetNumberField(TEXT("worst_time"),Worst.Time);Summary->SetNumberField(TEXT("max_speed_cm_s"),MaxSpeed);Summary->SetNumberField(TEXT("max_skin_separation_cm"),MaxSkinSeparation);Summary->SetNumberField(TEXT("steps"),Steps.Num());Summary->SetNumberField(TEXT("capsules"),Local.Num());Summary->SetNumberField(TEXT("iterations"),Instances[0].GetClothingSimulation()->GetNumIterations());Summary->SetNumberField(TEXT("substeps"),ActualSubsteps(Instances[0]));Result->SetObjectField(TEXT("summary"),Summary);
    Summary->SetStringField(TEXT("assigned_animation"),Component->GetSingleNodeInstance()->GetCurrentAsset()->GetPathName());Summary->SetNumberField(TEXT("max_bone_translation_change_cm"),MaxBoneTranslation);Summary->SetNumberField(TEXT("max_bone_angle_change_deg"),MaxBoneAngle);
    Summary->SetNumberField(TEXT("solver_smoothed_ms_average"),ReportedSolverTotal/Steps.Num());Summary->SetNumberField(TEXT("solver_smoothed_ms_max"),ReportedSolverMax);Summary->SetNumberField(TEXT("solver_wall_ms_average"),SolverWallTotal/Steps.Num());Summary->SetNumberField(TEXT("solver_wall_ms_max"),SolverWallMax);Summary->SetNumberField(TEXT("pose_evaluation_ms_average"),PoseEvaluationTotal/Steps.Num());Summary->SetStringField(TEXT("solver_timing_note"),TEXT("solver_ms is the engine's exponentially smoothed simulation time in milliseconds; solver_wall_ms times the synchronous Simulate call only, excluding pose evaluation, collision diagnostics, and JSON export"));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutputPath),true);
    if(!FFileHelper::SaveStringToFile(Json(Result),*OutputPath,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return Failure(TEXT("Could not save simulation JSON"));
    auto Reply=MakeShared<FJsonObject>();Reply->SetBoolField(TEXT("success"),AllFinite);Reply->SetStringField(TEXT("output"),OutputPath);Reply->SetObjectField(TEXT("summary"),Summary);return Json(Reply);
}
