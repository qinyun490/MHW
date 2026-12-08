#include "Combat/Animation/AN_MonsterBlast.h"

#include "Em160.h"
#include "Animation/ActiveMontageInstanceScope.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

void UAN_MonsterBlast::Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	if (!Mesh || !Mesh->GetWorld() || !Mesh->GetWorld()->IsGameWorld()) return;
	// 在当前帧骨骼求值后读取刃尖。分支点在蒙太奇推进过程中触发，会读到上一帧的骨骼位置。
	const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	AEm160* Monster = Cast<AEm160>(Mesh->GetOwner());
	if (Context && Monster && Mesh == Monster->GetMesh())
	{
		Monster->PlaceActionBlasts(*this, Context->MontageInstanceID);
	}
}
