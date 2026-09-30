#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WH/Core/Session/WHSessionTypes.h"
#include "WHPartySessionEntryWidget.generated.h"

class UButton;
class UTextBlock;

DECLARE_DELEGATE_OneParam(FOnWHPartySessionEntryClicked, int32 /*Index*/);

/** 파티 창 왼쪽 목록의 한 줄 (WBP_WHPartySessionEntry). 빈 줄은 "빈 세션" */
UCLASS(Abstract)
class PROJECTWH_API UWHPartySessionEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetSession(int32 InIndex, const FWHLobbySessionEntryStruct& Entry);
	void SetEmpty();
	void SetSelected(bool bSelected);

	FOnWHPartySessionEntryClicked OnClicked;

protected:
	virtual void NativeConstruct() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> EntryButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> NameText;

	/** "2명 / 3명" */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> CountText;

	/** 선택된 줄 강조 (겹테두리 등). 선택됐을 때만 보인다 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> SelectedFrame;

	UPROPERTY(EditAnywhere, Category = "WH|Party")
	FText EmptyText = NSLOCTEXT("WHParty", "EmptySession", "빈 세션");

private:
	UFUNCTION()
	void HandleClicked();

	int32 Index = INDEX_NONE;
};
