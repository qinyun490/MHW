#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/MonsterPartTypes.h"
#include "MonsterPartComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FOnMonsterPartBroken, FName);

class USkeletalMeshComponent;
class UDecalComponent;
class UMaterialInterface;

struct FHitResult;

UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class MHW_API UMonsterPartComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMonsterPartComponent();
	void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	
	void BuildPartMapping(USkeletalMeshComponent* Mesh);

	FName FindPartForBodyBone(FName BodyBoneName) const;
	
	void ResetPartStates();
	
	bool ApplyPartDamage(FName PartId, float Damage);

	void AccumulateWoundDamage(const FHitResult& Hit, float Damage);
	bool TryConsumeOpenWound(FName PartId);
	float GetWoundAimRadius(FName PartId) const;
	void ClearOpenWounds();

	bool IsWoundVisibleFrom(const FVector& EyeLocation, const FVector& WoundLocation, const AActor* Viewer) const;

	UFUNCTION(BlueprintPure, Category = "怪物|伤口", meta = (DisplayName = "部位是否有伤口"))
	bool HasOpenWound(FName PartId) const;

	UFUNCTION(BlueprintPure, Category = "怪物|伤口", meta = (DisplayName = "获取开放伤口世界位置"))
	void GetOpenWoundLocations(TArray<FVector>& OutLocations) const;
	void GetOpenWoundParts(TArray<FName>& OutPartIds) const;
	bool GetOpenWoundLocation(FName PartId, FVector& OutLocation) const;
	bool GetRecordedWoundLocation(FName PartId, FVector& OutLocation) const;
	
	FOnMonsterPartBroken OnPartBroken;
	
	FName FindPartFromHit(const FHitResult& Hit) const;
	
	bool IsChainBlade(FName PartId) const;
    FName GetPartRootBone(FName PartId) const;

	EMonsterControlType GetBreakReaction(FName PartId) const;
	
	float CalculatePartHitDamage(FName PartId, float IncomingDamage) const;

private:
	void SpawnWoundVisual(FName PartId, FName Bone, const FVector& Point, const FVector& Normal);
	void ClearWoundVisuals();

	UPROPERTY(EditAnywhere, Category="怪物|伤口", meta=(DisplayName="伤口贴花材质"))
	TObjectPtr<UMaterialInterface> WoundMaterial;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UDecalComponent>> WoundVisuals;

	TMap<FName, float> WoundFadeElapsed;
	const FMonsterPartDefinition* FindPartDefinition(FName PartId) const;
	
	UPROPERTY(EditAnywhere, Category = "Monster|Parts")
	TArray<FMonsterPartDefinition> PartDefinitions;
	
	// 只收录物理资产中实际存在的 Body，以其绑定骨骼名查询游戏部位。
	UPROPERTY(Transient)
	TMap<FName, FName> BodyBoneToPart;
	
	UPROPERTY(Transient)
	TMap<FName, FMonsterPartRuntimeState> PartStates;
	
	TWeakObjectPtr<USkeletalMeshComponent> MappedMesh;
};
