#pragma once

#include "CoreMinimal.h"
#include "WHViewModelBase.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TimerManager.h"
#include "Components/SlateWrapperTypes.h"
#include "WH/AbilitySystem/Component/WHAugmentTypes.h"
#include "WHAugmentSelectViewModel.generated.h"

class UTexture2D;

/** 카드 한 장 */
UCLASS()
class PROJECTWH_API UWHAugmentCardViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void SetContent(const FText& InTitle, const FText& InDescription, UTexture2D* InIcon, const FLinearColor& InRarityColor = FLinearColor::White)
	{
		UE_MVVM_SET_PROPERTY_VALUE(RarityColor, InRarityColor);
		UE_MVVM_SET_PROPERTY_VALUE(Title, InTitle);
		UE_MVVM_SET_PROPERTY_VALUE(Description, InDescription);
		UE_MVVM_SET_PROPERTY_VALUE(Icon, InIcon);
		UE_MVVM_SET_PROPERTY_VALUE(IconVisibility, InIcon ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
	}

protected:
	/** 아이콘 테두리 색 = 증강 등급색 (아이템 등급과 같은 색) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FLinearColor RarityColor = FLinearColor::White;

	/** 아이콘이 없으면 흰 네모가 그려지므로 숨긴다 (Hidden = 자리는 유지) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility IconVisibility = ESlateVisibility::Hidden;

	/** 스킬 아이콘. 없으면 null */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TObjectPtr<UTexture2D> Icon;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Title;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Description;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FWHOnAugmentSelectVisibilityChanged, bool /*bVisible*/);

/**
 * 증강 카드 3장 / 시작 원소 3장 선택. (전역 이름 "AugmentSelect")
 * - 증강: 화톳불 상호작용 → Message.Augment.OfferReceived. 마감이 지나면 서버가 무작위로 고르므로 여기선 창만 닫는다.
 * - 원소: 원소 화톳불 상호작용 → Message.Augment.ElementSelectionPrompted. 마감 없음.
 * 둘 다 내 클라이언트에서만 발행된다. 열기/닫기는 UI 매니저가 OnVisibilityChanged를 받아 처리.
 */
UCLASS()
class PROJECTWH_API UWHAugmentSelectViewModel : public UWHViewModelBase
{
	GENERATED_BODY()

public:
	UWHAugmentSelectViewModel();

	virtual void Bind(APlayerController* InController) override;
	virtual void Unbind() override;

	/** 카드 클릭 (0~2) */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SelectCard(int32 CardIndex);

	FWHOnAugmentSelectVisibilityChanged OnVisibilityChanged;

	/** 창을 닫는다 (내 화면만, 선택은 보내지 않는다). UI 매니저가 런 결과 직전에도 부른다 */
	void Close();

	/** 티어 노드: 1/2/3 = 일반/고급/희귀. 조합: 두 줄 티어 합 3 = 희귀, 4 이상 = 영웅. 조합의 강화판 = 영웅 (선택 카드와 스킬창 테두리가 같이 쓴다) */
	static FLinearColor GetNodeRarityColor(const FWHAugmentNodeRow& Row);

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bVisible = false;

	/** true면 시작 원소 선택, false면 증강 선택 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bElementMode = false;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TObjectPtr<UWHAugmentCardViewModel> Card1;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TObjectPtr<UWHAugmentCardViewModel> Card2;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TObjectPtr<UWHAugmentCardViewModel> Card3;

	/** 마감까지 남은 초. -1이면 마감 없음 (원소 선택) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 RemainingSeconds = -1;

	/** "증강 선택" / "원소 선택" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText TitleText;

	/** "30초 안에 고르지 않으면 무작위로 선택됩니다" (원소 선택이면 TimerVisibility = Collapsed) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText TimerText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility TimerVisibility = ESlateVisibility::Collapsed;

private:
	static constexpr int32 CardCount = 3;

	void HandleOffer(FGameplayTag Channel, const FWHAugmentOfferMessageStruct& Message);
	void HandleElementPrompt(FGameplayTag Channel, const FWHAugmentOfferMessageStruct& Message);
	bool IsForLocalPawn(const FWHAugmentOfferMessageStruct& Message) const;
	void Open(bool bInElementMode, float InEndTimeSeconds);
	void UpdateRemainingSeconds();

	UWHAugmentCardViewModel* GetCard(int32 Index) const;
	static const FWHAugmentNodeRow* FindNodeRow(FName NodeID);
	TArray<FName> CardNodeIDs;
	float EndTimeSeconds = -1.f;
	FGameplayMessageListenerHandle OfferListener;
	FGameplayMessageListenerHandle ElementListener;
	FTimerHandle CountdownTimer;
};
