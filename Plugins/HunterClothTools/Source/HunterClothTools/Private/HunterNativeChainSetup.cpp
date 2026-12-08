#include "HunterClothLibrary.h"
#include "HunterChainData.h"
#include "AnimGraphNode_HunterNativeCloth.h"
#include "AnimGraphNode_LinkedInputPose.h"
#include "AnimGraphNode_Root.h"
#include "AnimationGraphSchema.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimBlueprintGeneratedClass.h"
#include "Factories/AnimBlueprintFactory.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/FileHelper.h"
#include "JsonObjectConverter.h"

bool UHunterClothLibrary::ConfigureNativeChains(const FString& TestMeshPath,const FString& JsonPath,const FString& DataPath,const FString& BlueprintPath)
{
    if(!TestMeshPath.StartsWith(TEXT("/Game/提取资源/校准测试/"))||!DataPath.StartsWith(TEXT("/Game/提取资源/猎人/原模组布料/"))||!BlueprintPath.StartsWith(TEXT("/Game/提取资源/猎人/原模组布料/")))return false;
    auto* Mesh=LoadObject<USkeletalMesh>(nullptr,*TestMeshPath);if(!Mesh||Mesh->GetRefSkeleton().GetNum()!=376)return false;
    FString Text;if(!FFileHelper::LoadFileToString(Text,*JsonPath))return false;
    FHunterChainConfiguration Config;
    if(!FJsonObjectConverter::JsonObjectStringToUStruct(Text,&Config,0,0)||Config.Chains.Num()!=13||Config.ProtectedBones.Num()!=236)return false;
    TSet<FName> Driven;
    for(const auto& Chain:Config.Chains)for(const auto& P:Chain.Nodes)
    {if(Driven.Contains(P.Bone)||Config.ProtectedBones.Contains(P.Bone)||Mesh->GetRefSkeleton().FindBoneIndex(P.Bone)<0)return false;Driven.Add(P.Bone);}
    if(Driven.Num()!=98)return false;
    auto* Data=LoadObject<UHunterChainData>(nullptr,*DataPath);
    if(!Data){auto* Package=CreatePackage(*DataPath);Data=NewObject<UHunterChainData>(Package,*FPackageName::GetLongPackageAssetName(DataPath),RF_Public|RF_Standalone);FAssetRegistryModule::AssetCreated(Data);}
    Data->Configuration=MoveTemp(Config);Data->MarkPackageDirty();
    auto* BP=LoadObject<UAnimBlueprint>(nullptr,*BlueprintPath);
    if(!BP)
    {
        auto* Factory=NewObject<UAnimBlueprintFactory>();
        Factory->TargetSkeleton=LoadObject<USkeleton>(nullptr,TEXT("/Game/提取资源/猎人/骨架与模型/猎人统一骨架_Skeleton"));
        auto* Package=CreatePackage(*BlueprintPath);
        BP=Cast<UAnimBlueprint>(Factory->FactoryCreateNew(UAnimBlueprint::StaticClass(),Package,*FPackageName::GetLongPackageAssetName(BlueprintPath),RF_Public|RF_Standalone,nullptr,GWarn));
        if(!BP)return false;FAssetRegistryModule::AssetCreated(BP);
    }
    TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);UEdGraph* Graph=nullptr;
    for(auto* G:Graphs)if(G->GetFName()==TEXT("AnimGraph"))Graph=G;
    if(!Graph)return false;
    TArray<UAnimGraphNode_Root*> Roots;Graph->GetNodesOfClass(Roots);if(Roots.Num()!=1)return false;
    TArray<UAnimGraphNode_LinkedInputPose*> Inputs;Graph->GetNodesOfClass(Inputs);
    if(Inputs.IsEmpty()){FGraphNodeCreator<UAnimGraphNode_LinkedInputPose> Create(*Graph);auto* N=Create.CreateNode();N->Node.Name=FAnimNode_LinkedInputPose::DefaultInputPoseName;Create.Finalize();Inputs.Add(N);}
    TArray<UAnimGraphNode_HunterNativeCloth*> Cloth;Graph->GetNodesOfClass(Cloth);
    if(Cloth.IsEmpty()){FGraphNodeCreator<UAnimGraphNode_HunterNativeCloth> Create(*Graph);auto* N=Create.CreateNode();Create.Finalize();Cloth.Add(N);}
    Cloth[0]->Node.Data=Data;Inputs[0]->NodePosX=-600;Cloth[0]->NodePosX=-300;
    auto PosePin=[](UEdGraphNode* Node,EEdGraphPinDirection Direction)->UEdGraphPin*{for(auto* P:Node->Pins)if(P->Direction==Direction&&UAnimationGraphSchema::IsPosePin(P->PinType))return P;return nullptr;};
    auto* A=PosePin(Inputs[0],EGPD_Output);auto* B=PosePin(Cloth[0],EGPD_Input);auto* C=PosePin(Cloth[0],EGPD_Output);auto* D=PosePin(Roots[0],EGPD_Input);
    if(!A||!B||!C||!D)return false;
    B->BreakAllPinLinks();D->BreakAllPinLinks();A->MakeLinkTo(B);C->MakeLinkTo(D);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    FKismetEditorUtilities::CompileBlueprint(BP,EBlueprintCompileOptions::SkipGarbageCollection);
    if(BP->Status==BS_Error||!BP->GeneratedClass)return false;
    BP->MarkPackageDirty();Mesh->SetPostProcessAnimBlueprint(TSubclassOf<UAnimInstance>(BP->GeneratedClass.Get()));Mesh->MarkPackageDirty();return true;
}
