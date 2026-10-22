#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "Components/SlateWrapperTypes.h"
#include "WHPartyMemberViewModel.generated.h"

/**
 * 파티원 한 칸. 파티 보드의 참가자 칸(WBP_WHPartyMemberSlot)과 대기실 카드(WBP_WHLobbyMemberCard)가 같이 쓴다.
 * UWHPartyBoardViewModel / UWHLobbyViewModel이 만들고 값을 채운다.
 */
UCLASS()
class PROJECTWH_API UWHPartyMemberViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	/** HeroName이 비어 있으면(아직 모름) 영웅 이름 칸도 비운다 */
	void SetMember(const FString& InName, bool bHost, bool bReady, const FText& InHeroName);
	void SetEmpty();

protected:
	/** 파티원 이름. 빈 자리면 "빈 자리" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Name;

	/** 고른 영웅 이름. 빈 자리거나 알 수 없으면 빈 글 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText HeroName;

	/** 방장 표시 (왕관) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility HostIconVisibility = ESlateVisibility::Hidden;

	/** 준비 완료 표시 (대기실) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility ReadyVisibility = ESlateVisibility::Hidden;

	/** 캐릭터 그림. 빈 자리면 숨긴다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility PortraitVisibility = ESlateVisibility::Hidden;
};
