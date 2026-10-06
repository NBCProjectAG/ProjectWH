#pragma once

#include "CoreMinimal.h"
#include "WHViewModelBase.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WHToastViewModel.generated.h"

struct FWHGoldNotEnoughMessageStruct;
struct FWHInventoryFullMessageStruct;
struct FWHRunPhasePayloadStruct;

/**
 * 화면 가운데 위에 잠깐 뜨는 알림. (전역 이름 "Toast")
 * 같은 문구가 연달아 와도 다시 보여주도록, 새 알림마다 ToastSerial이 1 늘어난다. WBP는 이 값이 바뀌면 등장 애니메이션을 재생한다.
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
	int32 ToastSerial = 0;

private:
	void HandleGoldNotEnough(FGameplayTag Channel, const FWHGoldNotEnoughMessageStruct& Message);
	void HandleInventoryFull(FGameplayTag Channel, const FWHInventoryFullMessageStruct& Message);
	void HandlePayloadUpdated(FGameplayTag Channel, const FWHRunPhasePayloadStruct& Payload);

	bool bWasFloorCleared = false;
	FGameplayMessageListenerHandle GoldListener;
	FGameplayMessageListenerHandle InventoryListener;
	FGameplayMessageListenerHandle PayloadListener;
};
