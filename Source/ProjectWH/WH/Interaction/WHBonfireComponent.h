#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "WHBonfireComponent.generated.h"

UENUM(BlueprintType)
enum class EWHBonfireType : uint8
{
	Rest,			// 각 층 마지막 화톳불 방: 휴식 + 증강 + 포탈 열기 (Bonfire 페이즈에서만)
	ElementSelect,	// 1층 첫 방: 시작 원소 선택 (원소를 아직 안 고른 사람만)
	AugmentTest		// 테스트 맵 전용: 런 페이즈와 상관없이 증강 카드만 띄운다
};

/**
 * UWHBonfireComponent — 화톳불 상호작용. AWHBonfire에 붙어 있다.
 * Rest: AWHGameMode::NotifyBonfireInteracted (휴식/증강 카드/포탈 열림은 UWHRunState_Bonfire가 처리)
 * ElementSelect: 원소 선택 창 열기 (UWHAugmentComponent::PromptStartingElementSelection)
 * AugmentTest: 증강 후보를 뽑아 바로 보여준다. 시간이 지나면 후보 중 무작위 적용 (런 흐름 없는 테스트 맵용)
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHBonfireComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHBonfireComponent();

	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;

	EWHBonfireType GetBonfireType() const { return BonfireType; }

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Bonfire")
	EWHBonfireType BonfireType = EWHBonfireType::Rest;

private:
	void ShowTestAugmentOffer(APawn* Instigator);
};
