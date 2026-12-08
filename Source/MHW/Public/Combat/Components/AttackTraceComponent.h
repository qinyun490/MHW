#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/AttackHitTypes.h"
#include "Combat/AttackResolutionTypes.h"
#include "AttackTraceComponent.generated.h"

class USkeletalMeshComponent;

struct FHitResult;

DECLARE_DELEGATE_OneParam(FAttackBodyHitHandler, const FHitResult&);
DECLARE_DELEGATE_RetVal_OneParam(bool, FCanSampleAttackPart, FName);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnAttackBodyContact, const FHitResult&, uint32, double);

USTRUCT(BlueprintType)
struct MHW_API FAttackTracePart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack")
	FName PartName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack")
	TArray<FName> BonesOrSockets;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack", meta = (ClampMin = "1.0"))
	float Radius = 100.0f;
};

UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class MHW_API UAttackTraceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	
	UAttackTraceComponent();

	void BeginWindow(USkeletalMeshComponent* Mesh, const TArray<FName>& EnabledParts);
	void SampleAttack();
    // 通知只提出请求，猎人可选择在独立武器骨骼更新后统一采样。
    void RequestSampleAttack();
    void RequestEndWindow();
    void SetDeferredSampling(bool bEnabled);
	void EndWindow();
	void PrepareAttack(const FAttackHitSettings& Settings);
	void ClearAttack();
	void SetTraceSourceMesh(USkeletalMeshComponent* Mesh);
	
	FAttackBodyHitHandler AttackBodyHitHandler;
	FCanSampleAttackPart CanSamplePart;
	FOnAttackBodyContact OnAttackBodyContact;
	
	// 对当前近战窗口中的一次接触进行判定和提交。
	// 返回 true 时，OutResolution 才代表已成功提交的处理结果。
	bool SubmitAttackHit(const FAttackHitRequest& Request, FAttackHitResolution& OutResolution);
	
	bool IsWindowCurrent(uint32 Serial) const { return bWindowOpen && WindowSerial == Serial; }
	bool IsWindowOpen() const { return bWindowOpen; }
	
protected:
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	
	UPROPERTY(EditDefaultsOnly, Category = "Attack", meta = (TitleProperty = "PartName"))
	TArray<FAttackTracePart> AttackParts;

	UPROPERTY(EditDefaultsOnly, Category = "Attack|Sampling", meta = (ClampMin = "1", ClampMax = "64"))
	int32 MaxTemporalSteps = 16;

	UPROPERTY(EditDefaultsOnly, Category = "Attack|Debug")
	bool bDrawAttackDebug = true;

private:
	
	TWeakObjectPtr<USkeletalMeshComponent> AttackMesh;
	bool BindWindowParts(USkeletalMeshComponent* Mesh, const TArray<FName>& EnabledParts);
	TArray<FAttackTracePart> ActiveAttackParts;
	TArray<TArray<FVector>> PreviousPositions;
	
	TMap<TWeakObjectPtr<AActor>, double> LastBodyHitTimes;
	
    bool bDeferredSampling = false;
    bool bSampleRequested = false;
    bool bEndRequested = false;

	uint32 WindowSerial = 0;
	
	bool bWindowOpen = false;
	bool bReportedSamplingLimit = false;
	bool bAttackPrepared = false;
	
	FAttackHitSettings ActiveHitSettings;
	TWeakObjectPtr<USkeletalMeshComponent> TraceSourceMesh;
	
	TSet<TWeakObjectPtr<AActor>> PendingHitTargets;
	TMap<TWeakObjectPtr<AActor>, double> FirstBodyHitTimes;
	
	bool CanHitTarget(AActor* Target) const;
	
};
