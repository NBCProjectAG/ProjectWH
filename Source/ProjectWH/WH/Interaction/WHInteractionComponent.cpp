#include "WHInteractionComponent.h"
#include "WHInteractableComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "WH/Core/Message/WHMessageTags.h"

namespace
{
	// 서버 검증 때 클라/서버 위치 오차를 허용하는 여유 거리
	constexpr float ServerRangeTolerance = 100.0f;

	// 액터 중심이 아니라 몸 표면 기준 거리 (보스처럼 큰 몬스터는 중심이 멀다)
	float DistanceToSurface(const FVector& From, const AActor* Actor)
	{
		return FMath::Max(0.0f, FVector::Dist(From, Actor->GetActorLocation()) - Actor->GetSimpleCollisionRadius());
	}
}

UWHInteractionComponent::UWHInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f;
	SetIsReplicatedByDefault(true); // Server_Interact RPC용
}

void UWHInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// 안내 표시는 조종 중인 본인 화면에서만 필요하다
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (OwnerPawn && OwnerPawn->IsLocallyControlled())
	{
		UpdateFocus();
	}
}

bool UWHInteractionComponent::IsOwnerAlive() const
{
	// 사망 태그는 복제되므로 클라/서버 모두 같은 판정
	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	const FGameplayTag DeadTag = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
	return !(ASC && DeadTag.IsValid() && ASC->HasMatchingGameplayTag(DeadTag));
}

void UWHInteractionComponent::UpdateFocus()
{
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	UWHInteractableComponent* Best = nullptr;

	if (OwnerPawn && IsOwnerAlive())
	{
		const FVector Origin = OwnerPawn->GetActorLocation();
		FCollisionObjectQueryParams ObjectTypes;
		ObjectTypes.AddObjectTypesToQuery(ECC_Pawn);
		ObjectTypes.AddObjectTypesToQuery(ECC_WorldDynamic);
		ObjectTypes.AddObjectTypesToQuery(ECC_PhysicsBody);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WHInteraction), false, OwnerPawn);

		TArray<FOverlapResult> Overlaps;
		GetWorld()->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, ObjectTypes, FCollisionShape::MakeSphere(InteractionRange), Params);

		float BestDist = TNumericLimits<float>::Max();
		for (const FOverlapResult& Overlap : Overlaps)
		{
			const AActor* Actor = Overlap.GetActor();
			UWHInteractableComponent* Interactable = Actor ? Actor->FindComponentByClass<UWHInteractableComponent>() : nullptr;
			if (!Interactable || !Interactable->CanInteract(OwnerPawn))
			{
				continue;
			}
			// 겹친 충돌체가 큰 트리거(예: 화톳불 방 영역)여도 액터 몸 기준으로 범위 안이어야 한다
			const float Dist = DistanceToSurface(Origin, Actor);
			if (Dist <= InteractionRange && Dist < BestDist)
			{
				BestDist = Dist;
				Best = Interactable;
			}
		}
	}

	const FText Text = Best ? Best->GetInteractionText() : FText::GetEmpty();
	// The same chest can change from a ritual trigger to a reward without losing focus.
	if (Best == FocusedInteractable.Get() && Text.EqualTo(FocusedInteractionText))
	{
		return;
	}
	FocusedInteractable = Best;
	FocusedInteractionText = Text;

	FWHInteractionFocusMessageStruct Message;
	Message.Target = Best ? Best->GetOwner() : nullptr;
	Message.Text = Text;
	WHMessageTags::Broadcast(this, WHMessageTags::Interaction_FocusChanged, Message);
}

void UWHInteractionComponent::Interact()
{
	if (UWHInteractableComponent* Target = FocusedInteractable.Get())
	{
		Server_Interact(Target);
	}
}

bool UWHInteractionComponent::CanReach(const UWHInteractableComponent* Target) const
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || !IsValid(Target) || !Target->GetOwner() || !IsOwnerAlive())
	{
		return false;
	}
	return DistanceToSurface(OwnerPawn->GetActorLocation(), Target->GetOwner()) <= InteractionRange + ServerRangeTolerance;
}

void UWHInteractionComponent::Server_Interact_Implementation(UWHInteractableComponent* Target)
{
	// 클라가 보낸 대상은 믿지 않고 서버에서 거리와 조건을 다시 본다
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!CanReach(Target) || !Target->CanInteract(OwnerPawn))
	{
		return;
	}

	Target->Interact(OwnerPawn);
}
