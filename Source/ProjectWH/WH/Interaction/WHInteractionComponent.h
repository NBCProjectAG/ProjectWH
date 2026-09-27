#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHInteractionComponent.generated.h"

class UWHInteractableComponent;

/** GMR payload: Message.Interaction.FocusChanged (로컬 플레이어 클라이언트에서만 발행) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHInteractionFocusMessageStruct
{
	GENERATED_BODY()

	/** 새 대상 액터. nullptr이면 대상 없음 = 안내 숨기기 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Interaction")
	TObjectPtr<AActor> Target = nullptr;

	/** 안내 문구 (예: "루팅") */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Interaction")
	FText Text;
};

/**
 * UWHInteractionComponent (플레이어 캐릭터에 붙음)
 * 로컬 플레이어: 주변 UWHInteractableComponent 중 가장 가까운 것을 대상으로 잡고 GMR로 안내 표시를 알린다.
 * F(IA_Interact) → Interact() → 서버에서 거리/조건 재검증 후 대상의 Interact 호출.
 */
UCLASS(ClassGroup = (WH))
class PROJECTWH_API UWHInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHInteractionComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 로컬 입력(F)에서 호출. 현재 대상이 있으면 서버에 요청한다. */
	void Interact();

	UFUNCTION(BlueprintPure, Category = "WH|Interaction")
	UWHInteractableComponent* GetFocusedInteractable() const { return FocusedInteractable.Get(); }

protected:
	/** 대상으로 잡는 최대 거리 (액터 중심 기준) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Interaction")
	float InteractionRange = 250.0f;

private:
	UFUNCTION(Server, Reliable)
	void Server_Interact(UWHInteractableComponent* Target);

	void UpdateFocus();
	bool IsOwnerAlive() const;

	TWeakObjectPtr<UWHInteractableComponent> FocusedInteractable;
};
