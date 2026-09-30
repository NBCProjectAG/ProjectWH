#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHPartyMemberSlotWidget.generated.h"

class UTextBlock;

/**
 * 파티원 한 칸. 파티 창의 참가자 칸(WBP_WHPartyMemberSlot)과 대기실 카드(WBP_WHLobbyMemberCard)가 같이 쓴다.
 * 필수는 NameText뿐, 나머지는 WBP에 있으면 채운다.
 */
UCLASS(Abstract)
class PROJECTWH_API UWHPartyMemberSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 빈 자리면 Name을 비운다 */
	void SetMember(const FString& Name, bool bHost, bool bReady);
	void SetEmpty();

protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> NameText;

	/** 방장 표시 (왕관) */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> HostIcon;

	/** 캐릭터 이름. 캐릭터 선택이 생기기 전까지 DefaultClassName */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ClassText;

	/** 캐릭터 그림. 빈 자리면 숨긴다 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Portrait;

	/** 준비 완료 표시 (대기실) */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ReadyMark;

	UPROPERTY(EditAnywhere, Category = "WH|Party")
	FText DefaultClassName = NSLOCTEXT("WHParty", "DefaultClass", "배틀메이지");

	UPROPERTY(EditAnywhere, Category = "WH|Party")
	FText EmptyText = NSLOCTEXT("WHParty", "EmptySlot", "빈 자리");
};
