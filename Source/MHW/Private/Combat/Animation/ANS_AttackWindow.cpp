#include "Combat/Animation/ANS_AttackWindow.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Combat/Components/AttackTraceComponent.h"
#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Hunter/HunterCharacter.h"
#include "Em160.h"

namespace
{
	bool CanHandleAttackNotify(USkeletalMeshComponent* Mesh, const FAnimNotifyEventReference& EventReference, bool bEnding)
	{
		if (!Mesh) return false;
		const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
		if (const AEm160* Monster = Cast<AEm160>(Mesh->GetOwner()))
		{
			return Mesh == Monster->GetMesh() && Context && Monster->IsCurrentActionInstance(Context->MontageInstanceID);
		}
		const AHunterCharacter* Hunter = Cast<AHunterCharacter>(Mesh->GetOwner());
		if (!Hunter) return true;
		// 不猜测当前实例：通知可能来自仍在淡出的旧蒙太奇，甚至同一资产的上一次播放。
		if (Mesh != Hunter->GetMesh() || !Context) return false;
		return bEnding ? Hunter->IsCurrentActionInstance(Context->MontageInstanceID)
			: Hunter->CanSampleAttackInstance(Context->MontageInstanceID);
	}
}

// 手动配置成 Branching Point 的蒙太奇通知也走同一套实例检查。
void UANS_AttackWindow::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload)
{
	FAnimNotifyEventReference Reference;
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyBegin(Payload.SkelMeshComponent, Payload.SequenceAsset,
		Payload.NotifyEvent ? Payload.NotifyEvent->GetDuration() : 0.f, Reference);
}

void UANS_AttackWindow::BranchingPointNotifyTick(FBranchingPointNotifyPayload& Payload, float FrameDeltaTime)
{
	FAnimNotifyEventReference Reference;
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyTick(Payload.SkelMeshComponent, Payload.SequenceAsset, FrameDeltaTime, Reference);
}

void UANS_AttackWindow::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload)
{
	FAnimNotifyEventReference Reference;
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyEnd(Payload.SkelMeshComponent, Payload.SequenceAsset, Reference);
}

void UANS_AttackWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	if (!CanHandleAttackNotify(MeshComp, EventReference, false))
	{
		return;
	}

	const UWorld* World = MeshComp->GetWorld();

	if (!World || !World->IsGameWorld())
	{
		return;
	}
	
	AActor* Owner = MeshComp->GetOwner();
	if (Owner)
	{
		if (UAttackTraceComponent* Trace = Owner->FindComponentByClass<UAttackTraceComponent>())
		{
			Trace->BeginWindow(MeshComp, EnabledParts);
		}
	}
}

void UANS_AttackWindow::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);
	
	if (!CanHandleAttackNotify(MeshComp, EventReference, false))
	{
		return;
	}

	const UWorld* World = MeshComp->GetWorld();
	AActor* Owner = MeshComp->GetOwner();

	if (!World || !World->IsGameWorld() || !Owner)
	{
		return;
	}

	if (UAttackTraceComponent* Trace = Owner->FindComponentByClass<UAttackTraceComponent>())
	{
		Trace->RequestSampleAttack();
	}
}

void UANS_AttackWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);

	if (!CanHandleAttackNotify(MeshComp, EventReference, true))
	{
		return;
	}

	const UWorld* World = MeshComp->GetWorld();

	if (!World || !World->IsGameWorld())
	{
		return;
	}

	if (AActor* Owner = MeshComp->GetOwner())
	{
		if (UAttackTraceComponent* Trace = Owner->FindComponentByClass<UAttackTraceComponent>())
		{
			Trace->RequestEndWindow();
		}
	}
	UE_LOG(LogTemp, Warning, TEXT("[AttackWindow] CLOSE Owner=%s"), *GetNameSafe(MeshComp->GetOwner()));
}
