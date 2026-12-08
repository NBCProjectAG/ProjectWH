#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "WHBonfireComponent.generated.h"

class APlayerState;

UENUM(BlueprintType)
enum class EWHBonfireType : uint8
{
	Rest,			// 각 층 마지막 화톳불 방: 휴식 + 증강 + 포탈 열기 (Bonfire 페이즈에서만)
	ElementSelect,	// 1층 첫 방: 시작 원소 선택 (원소를 아직 안 고른 사람만)
	AugmentTest,	// 테스트 맵 전용: 런 페이즈와 상관없이 증강 카드만 띄운다
	StartAugment	// 매 층 시작 방: 층 진행(Floor) 중 증강 카드 1인 1회 (휴식·포탈 없음)
};

/**
 * UWHBonfireComponent — 화톳불 상호작용. AWHBonfire에 붙어 있다.
 * Rest: AWHGameMode::NotifyBonfireInteracted (휴식/증강 카드/포탈 열림은 UWHRunState_Bonfire가 처리)
 * ElementSelect: 원소 선택 창 열기 (UWHAugmentComponent::PromptStartingElementSelection)
 * AugmentTest: 증강 후보를 뽑아 바로 보여준다. 시간이 지나면 후보 중 무작위 적용 (런 흐름 없는 테스트 맵용)
 * StartAugment: AugmentTest와 같은 순서지만 Floor 페이즈에서만, 1인 1회. 층마다 시작 방과 함께 새로 스폰된다 (UWHRunState_Floor)
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHBonfireComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHBonfireComponent();

	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	EWHBonfireType GetBonfireType() const { return BonfireType; }

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Bonfire")
	EWHBonfireType BonfireType = EWHBonfireType::Rest;

private:
	/** 서버: 증강 후보 뽑기 → 보여주기 → 마감되면 무작위 적용 */
	void ShowAugmentOffer(APawn* Instigator);

	/** StartAugment: 이미 쓴 사람. 복제돼서 클라에서도 쓴 사람은 상호작용 안내가 사라진다 */
	UPROPERTY(Replicated)
	TArray<TObjectPtr<APlayerState>> UsedPlayers;
};
