#include "WHAnimNotify_SendGameplayEvent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Components/SkeletalMeshComponent.h"

UWHAnimNotify_SendGameplayEvent::UWHAnimNotify_SendGameplayEvent()
{
	// 데디 서버에선 루트 모션 몽타주를 이동 컴포넌트가 따로 틱해서, 대기열(Queued) 노티파이가 가끔 누락된다.
	// 판정용 이벤트이므로 몽타주가 그 시점을 지나는 순간 바로 터지는 브랜칭 포인트로 쓴다.
	bIsNativeBranchingPoint = true;
}

void UWHAnimNotify_SendGameplayEvent::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (MeshComp && MeshComp->GetOwner() && EventTag.IsValid())
	{
		FGameplayEventData EventData;
		EventData.EventTag = EventTag;
		UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(MeshComp->GetOwner(), EventTag, EventData);
	}
}

#if WITH_EDITOR
FString UWHAnimNotify_SendGameplayEvent::GetNotifyName_Implementation() const
{
	return EventTag.IsValid() ? FString::Printf(TEXT("Send: %s"), *EventTag.ToString()) : TEXT("WH Send Gameplay Event");
}
#endif
