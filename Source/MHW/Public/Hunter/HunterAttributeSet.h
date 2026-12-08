#pragma once

#include "CoreMinimal.h"
#include "Combat/HealthAttributeSet.h"
#include "HunterAttributeSet.generated.h"

UCLASS()
class MHW_API UHunterAttributeSet : public UHealthAttributeSet
{
	GENERATED_BODY()

public:
	UHunterAttributeSet();

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Stamina")
	FGameplayAttributeData Stamina;
	MHW_ATTRIBUTE_ACCESSORS(UHunterAttributeSet, Stamina)

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Stamina")
	FGameplayAttributeData MaxStamina;
	MHW_ATTRIBUTE_ACCESSORS(UHunterAttributeSet, MaxStamina)

	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;

	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;
};