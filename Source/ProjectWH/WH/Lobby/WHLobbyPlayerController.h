#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "WHLobbyPlayerController.generated.h"

class UUserWidget;

/**
 * L_Lobby 전용 PlayerController. 레디/출발 요청(Client->Server)과
 * 세션 종료 통보 / 데디서버 이동 지시(Server->Client)의 네트워크 창구.
 * 로컬 플레이어 화면에 대기실 창(WBP_WHLobbyRoom)을 띄운다.
 */
UCLASS()
class PROJECTWH_API AWHLobbyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AWHLobbyPlayerController();

	/** 대기실 UI의 준비 버튼에서 호출 */
	UFUNCTION(BlueprintCallable, Category = "WH|Lobby")
	void RequestSetReady(bool bReady);

	/** 방장의 "등반 시작" 버튼 — 전원 준비됐으면 출발 */
	UFUNCTION(BlueprintCallable, Category = "WH|Lobby")
	void RequestStartRun();

	/** 나가기 — 방장이면 방을 닫고(파티원도 허브로), 아니면 혼자 허브로 */
	UFUNCTION(BlueprintCallable, Category = "WH|Lobby")
	void RequestLeave();

	/** 호스트가 세션을 끝냈음을 원격 클라이언트에 통보 (UWHSessionSubsystem::EndSession 경유) */
	UFUNCTION(Client, Reliable)
	void Client_NotifySessionTerminated(const FString& Reason);

	/** 전원 레디 — 런 데디서버로 이동하라. 앞 URL부터 시도한다 (AWHLobbyGameMode가 호출) */
	UFUNCTION(Client, Reliable)
	void Client_TravelToRunServer(const TArray<FString>& RunServerURLs);

protected:
	virtual void BeginPlay() override;

	UFUNCTION(Server, Reliable)
	void Server_SetReady(bool bReady);

	UFUNCTION(Server, Reliable)
	void Server_StartRun();

	/** 기본 /Game/WH/UI/Lobby/WBP_WHLobbyRoom */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Lobby")
	TSubclassOf<UUserWidget> RoomWidgetClass;
};
