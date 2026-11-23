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

	/** 로컬 입력(F 뗌)에서 호출. 꾹 누르기 상호작용 중이면 끝낸다. */
	void ReleaseInteract();
	/** End a held interaction only when it belongs to this target (e.g. an interrupted cart push). */
	void ReleaseHoldIfTarget(const UWHInteractableComponent* Target);

	/** 꾹 누르기 상호작용 중(또는 뗀 직후 잠깐)이라 이동 외 입력을 막아야 하는지. 로컬 플레이어 전용. */
	bool IsInteractInputBlocked() const;

	/** 서버 검증용: 살아 있고 대상이 닿는 거리(여유 포함)인지. 상점 거래처럼 F 이후 요청도 이걸로 다시 본다. */
	bool CanReach(const UWHInteractableComponent* Target) const;

	UFUNCTION(BlueprintPure, Category = "WH|Interaction")
	UWHInteractableComponent* GetFocusedInteractable() const { return FocusedInteractable.Get(); }

protected:
	/** 대상으로 잡는 최대 거리 (액터 중심 기준) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Interaction")
	float InteractionRange = 250.0f;

	/** 꾹 누르기를 끝낸 뒤에도 입력을 더 막는 시간 (뗀 순간 다른 입력이 섞이지 않게) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Interaction")
	float HoldReleaseInputBlockTime = 0.1f;

private:
	UFUNCTION(Server, Reliable)
	void Server_Interact(UWHInteractableComponent* Target);

	UFUNCTION(Server, Reliable)
	void Server_EndHoldInteract(UWHInteractableComponent* Target);

	void UpdateFocus();
	bool IsOwnerAlive() const;
	void EndHold();

	TWeakObjectPtr<UWHInteractableComponent> FocusedInteractable;
	FText FocusedInteractionText;

	/** 지금 F를 누르고 있는 꾹 누르기 대상 (로컬 플레이어 전용) */
	TWeakObjectPtr<UWHInteractableComponent> HeldInteractable;

	/** 꾹 누르기를 끝낸 뒤 입력을 막는 시간 */
	FTimerHandle HoldReleaseBlockTimer;
};
