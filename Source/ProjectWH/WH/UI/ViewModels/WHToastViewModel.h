#pragma once

#include "CoreMinimal.h"
#include "WHViewModelBase.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Components/SlateWrapperTypes.h"
#include "TimerManager.h"
#include "WHToastViewModel.generated.h"

struct FWHGoldNotEnoughMessageStruct;
struct FWHInventoryFullMessageStruct;
struct FWHRunPhasePayloadStruct;

/**
 * 화면 가운데 위에 잠깐 뜨는 알림. (전역 이름 "Toast")
 * 새 알림이 오면 ToastVisibility가 켜지고 ShowSeconds 뒤에 꺼진다. 연달아 오면 마지막 것 기준으로 다시 센다.
 */
UCLASS()
class PROJECTWH_API UWHToastViewModel : public UWHViewModelBase
{
	GENERATED_BODY()

public:
	virtual void Bind(APlayerController* InController) override;
	virtual void Unbind() override;

	void ShowToast(const FText& InText);

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText ToastText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility ToastVisibility = ESlateVisibility::Collapsed;

private:
	void HandleGoldNotEnough(FGameplayTag Channel, const FWHGoldNotEnoughMessageStruct& Message);
	void HandleInventoryFull(FGameplayTag Channel, const FWHInventoryFullMessageStruct& Message);
	void HandlePayloadUpdated(FGameplayTag Channel, const FWHRunPhasePayloadStruct& Payload);

	void HideToast();

	static constexpr float ShowSeconds = 2.5f;
	FTimerHandle HideTimer;
	bool bWasFloorCleared = false;
	FGameplayMessageListenerHandle GoldListener;
	FGameplayMessageListenerHandle InventoryListener;
	FGameplayMessageListenerHandle PayloadListener;
};
