#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WH/Core/Session/WHSessionTypes.h"
#include "WHPartyBoardWidget.generated.h"

class UButton;
class UCheckBox;
class UComboBoxString;
class UEditableTextBox;
class UPanelWidget;
class UTextBlock;
class UWidgetSwitcher;
class UWHPartySessionEntryWidget;
class UWHPartyMemberSlotWidget;

/**
 * 허브 파티 창 (WBP_WHPartyBoard, AWHPartyBoard에 F).
 *  - 왼쪽: 탑 공략조(방) 목록. 열 때와 새로고침 때 검색.
 *  - 오른쪽: 아무것도 안 골랐으면 "파티 만들기"(인원, 시드), 방을 고르면 "참가"(시드 여부, 참가자, 방장 왕관).
 *    고른 방을 다시 누르면 선택 해제.
 * 만들기/참가에 성공하면 L_Lobby(대기실)로 이동한다 (UWHSessionSubsystem).
 */
UCLASS(Abstract)
class PROJECTWH_API UWHPartyBoardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "WH|Party")
	void Close();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	// --- 목록 ---
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> SessionList;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> RefreshButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> CloseButton;

	/** 0 = 파티 만들기, 1 = 참가 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidgetSwitcher> DetailSwitcher;

	// --- 파티 만들기 ---
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UComboBoxString> PlayerCountCombo;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCheckBox> SeedModeCheck;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UEditableTextBox> SeedInput;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> CreateButton;

	// --- 참가 ---
	/** 고른 방이 시드 모드인지 (표시만) */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCheckBox> JoinSeedModeCheck;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> MemberList;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> JoinButton;

	/** 검색 중 / 실패 사유 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Party")
	TSubclassOf<UWHPartySessionEntryWidget> SessionEntryClass;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Party")
	TSubclassOf<UWHPartyMemberSlotWidget> MemberSlotClass;

	/** 방이 적어도 이만큼 줄을 채운다 (남는 줄은 "빈 세션") */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Party", meta = (ClampMin = "0"))
	int32 MinSessionRows = 4;

private:
	UFUNCTION()
	void Refresh();

	UFUNCTION()
	void HandleFindSessionsComplete(bool bWasSuccessful, const TArray<FWHLobbySessionEntryStruct>& Results);

	UFUNCTION()
	void HandleCreateSessionComplete(bool bWasSuccessful);

	UFUNCTION()
	void HandleJoinFailed(const FText& FailureReason);

	UFUNCTION()
	void HandleSeedModeChanged(bool bIsChecked);

	UFUNCTION()
	void HandleCreateClicked();

	UFUNCTION()
	void HandleJoinClicked();

	void HandleEntryClicked(int32 Index);
	void RebuildSessionList();
	void ShowSelected();
	void SetStatus(const FText& Text);

	TArray<FWHLobbySessionEntryStruct> Sessions;
	int32 SelectedIndex = INDEX_NONE;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWHPartySessionEntryWidget>> EntryWidgets;
};
