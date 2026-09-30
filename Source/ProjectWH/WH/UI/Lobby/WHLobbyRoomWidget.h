#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateTypes.h"
#include "WHLobbyRoomWidget.generated.h"

class UButton;
class UPanelWidget;
class UTextBlock;
class UWHPartyMemberSlotWidget;

/**
 * L_Lobby 대기실 창 (WBP_WHLobbyRoom, AWHLobbyPlayerController가 띄움).
 *  - 파티원 카드 (방장 먼저, 방장은 왕관). 빈 자리도 카드로.
 *  - 나가기: 방장이면 방을 닫음, 아니면 혼자 허브로.
 *  - 준비 버튼: 파티원은 "준비 완료" ↔ "준비 취소" (준비 중이면 눌린 모양),
 *    방장은 "등반 시작" (다른 파티원이 전부 준비됐을 때만 누를 수 있음).
 */
UCLASS(Abstract)
class PROJECTWH_API UWHLobbyRoomWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> MemberCards;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> LeaveButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ReadyButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ReadyButtonText;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Lobby")
	TSubclassOf<UWHPartyMemberSlotWidget> MemberCardClass;

	UPROPERTY(EditAnywhere, Category = "WH|Lobby")
	FText ReadyText = NSLOCTEXT("WHLobby", "Ready", "준비 완료");

	UPROPERTY(EditAnywhere, Category = "WH|Lobby")
	FText CancelReadyText = NSLOCTEXT("WHLobby", "CancelReady", "준비 취소");

	UPROPERTY(EditAnywhere, Category = "WH|Lobby")
	FText StartText = NSLOCTEXT("WHLobby", "Start", "등반 시작");

private:
	UFUNCTION()
	void HandleReadyClicked();

	UFUNCTION()
	void HandleLeaveClicked();

	/** 입장/퇴장/준비 변화를 반영 (짧은 주기로) */
	void Refresh();

	/** 준비 중이면 버튼을 눌린 모양으로 고정 */
	void SetReadyButtonPressedLook(bool bPressed);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWHPartyMemberSlotWidget>> CardWidgets;

	FButtonStyle OriginalReadyStyle;
	bool bPressedLook = false;
	FTimerHandle RefreshTimerHandle;
};
