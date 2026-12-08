#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "HunterChainData.generated.h"

USTRUCT()
struct HUNTERNATIVECLOTH_API FHunterChainPoint
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Bone;
    UPROPERTY(EditAnywhere) FVector Axis=FVector::ForwardVector;
    UPROPERTY(EditAnywhere) float Angle=0;
    UPROPERTY(EditAnywhere) float Radius=0;
    UPROPERTY(EditAnywhere) float GravityCoef=1;
    UPROPERTY(EditAnywhere) int32 Filter=-1;
};
USTRUCT()
struct HUNTERNATIVECLOTH_API FHunterChainDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FString SourcePart;
    UPROPERTY(EditAnywhere) FName Terminal;
    UPROPERTY(EditAnywhere) TArray<FHunterChainPoint> Nodes;
    UPROPERTY(EditAnywhere) float Damping=0;
    UPROPERTY(EditAnywhere) float Spring=0;
    UPROPERTY(EditAnywhere) float StretchInteraction=.5f;
    UPROPERTY(EditAnywhere) float AngleInteraction=.5f;
    UPROPERTY(EditAnywhere) FVector Gravity=FVector(0,0,-980);
    UPROPERTY(EditAnywhere) int32 Flags=0;
    UPROPERTY(EditAnywhere) int32 ClspFlags=-1;
    UPROPERTY(EditAnywhere) TArray<int32> CollisionIndices;
};
USTRUCT()
struct HUNTERNATIVECLOTH_API FHunterChainCapsule
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FString SourcePart;
    UPROPERTY(EditAnywhere) FString Domain;
    UPROPERTY(EditAnywhere) int32 SourceIndex=0;
    UPROPERTY(EditAnywhere) FName BoneA;
    UPROPERTY(EditAnywhere) FName BoneB;
    UPROPERTY(EditAnywhere) FVector OffsetA=FVector::ZeroVector;
    UPROPERTY(EditAnywhere) FVector OffsetB=FVector::ZeroVector;
    UPROPERTY(EditAnywhere) float Radius=0;
    UPROPERTY(EditAnywhere) int32 Filter=-1;
};
USTRUCT()
struct HUNTERNATIVECLOTH_API FHunterChainLink
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) int32 ChainA=0;
    UPROPERTY(EditAnywhere) int32 NodeA=0;
    UPROPERTY(EditAnywhere) int32 ChainB=0;
    UPROPERTY(EditAnywhere) int32 NodeB=0;
    UPROPERTY(EditAnywhere) float RestDistance=0;
    UPROPERTY(EditAnywhere) float MinRatio=0;
    UPROPERTY(EditAnywhere) float MaxRatio=1;
    UPROPERTY(EditAnywhere) float Radius=0;
    UPROPERTY(EditAnywhere) int32 Filter=-1;
};
USTRUCT()
struct HUNTERNATIVECLOTH_API FHunterChainConfiguration
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) TArray<FHunterChainDefinition> Chains;
    UPROPERTY(EditAnywhere) TArray<FHunterChainCapsule> Capsules;
    UPROPERTY(EditAnywhere) TArray<FHunterChainLink> Links;
    UPROPERTY(EditAnywhere) TArray<FName> ProtectedBones;
    UPROPERTY(VisibleAnywhere) FString SourceArchive;
    UPROPERTY(EditAnywhere) float FixedStep=1.f/120.f;
    UPROPERTY(EditAnywhere) int32 Iterations=12;
};
UCLASS(BlueprintType)
class HUNTERNATIVECLOTH_API UHunterChainData : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere) FHunterChainConfiguration Configuration;
};
