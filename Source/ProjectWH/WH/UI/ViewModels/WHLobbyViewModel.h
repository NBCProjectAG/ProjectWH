#pragma once

#include "CoreMinimal.h"
#include "WHViewModelBase.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "UObject/PrimaryAssetId.h"
#include "WHLobbyViewModel.generated.h"

class UWHPartyMemberViewModel;
struct FWHLobbyMembersChangedMessageStruct;
struct FWHLobbyReadyChangedMessageStruct;

/**
 * L_Lobby 대기실 창. (전역 이름 "Lobby") 로비의 기본 화면이라 UI 매니저가 로딩이 끝나면 띄운다.
 *  - 파티원 카드 (방장 먼저, 방장은 왕관). 빈 자리도 카드로. 영웅 이름은 각자 고른 HeroData의 DisplayName.
 *  - 나가기: 방장이면 방을 닫음, 아니면 혼자 허브로.
 *  - 준비 버튼: 파티원은 "준비 완료" ↔ "준비 취소" (준비 중이면 눌린 모양),
 *    방장은 "등반 시작" (다른 파티원이 전부 준비됐을 때만 누를 수 있음).
 * 들어옴·나감·방장·이름·영웅은 Message.Lobby.MembersChanged, 준비는 Message.Lobby.ReadyChanged로 받는다.
 */
UCLASS()
class PROJECTWH_API UWHLobbyViewModel : public UWHViewModelBase
{
	GENERATED_BODY()

public:
	virtual void Bind(APlayerController* InController) override;
	virtual void Unbind() override;

	/** 준비 / 준비 취소 / 등반 시작 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void PressReady();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Leave();

protected:
	/** 파티원 카드 (패널 Set Items). 개수 = 방 정원 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHPartyMemberViewModel>> Members;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText ReadyButtonText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bReadyEnabled = false;

	/** 준비 중이면 준비 버튼을 눌린 모양으로 (방장은 항상 꺼짐) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bReadyPressed = false;

private:
	void HandleMembersChanged(FGameplayTag Channel, const FWHLobbyMembersChangedMessageStruct& Message);
	void HandleReadyChanged(FGameplayTag Channel, const FWHLobbyReadyChangedMessageStruct& Message);
	void Refresh();

	/** 영웅 정의가 로드돼 있으면 이름, 아니면 로드를 요청하고(끝나면 Refresh) 빈 글 */
	FText GetHeroName(const FPrimaryAssetId& HeroId);

	FGameplayMessageListenerHandle MembersListener;
	FGameplayMessageListenerHandle ReadyListener;
	TSet<FPrimaryAssetId> RequestedHeroes;
};
