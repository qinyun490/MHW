#pragma once
#include "CoreMinimal.h"
#include "AnimGraphNode_Base.h"
#include "AnimNode_HunterNativeCloth.h"
#include "AnimGraphNode_HunterNativeCloth.generated.h"
UCLASS()
class HUNTERCLOTHTOOLS_API UAnimGraphNode_HunterNativeCloth : public UAnimGraphNode_Base
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere,Category=Settings) FAnimNode_HunterNativeCloth Node;
    virtual FText GetNodeTitle(ENodeTitleType::Type Type) const override{return FText::FromString(TEXT("原模组披风与裙摆骨链"));}
    virtual FText GetTooltipText() const override{return FText::FromString(TEXT("Uses preserved mod chain geometry and explicit UE integration rules."));}
    virtual FString GetNodeCategory() const override{return TEXT("Hunter");}
};
