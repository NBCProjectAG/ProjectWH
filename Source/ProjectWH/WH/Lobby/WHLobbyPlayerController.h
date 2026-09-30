#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "WHLobbyPlayerController.generated.h"

/**
 * L_Lobby 전용 PlayerController. 레디 요청(Client->Server)과
 * 세션 종료 통보 / 데디서버 이동 지시(Server->Client)의 네트워크 창구.
 */
UCLASS()
class PROJECTWH_API AWHLobbyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AWHLobbyPlayerController();

	/** 로비 UI의 레디 버튼에서 호출 */
	UFUNCTION(BlueprintCallable, Category = "WH|Lobby")
	void RequestSetReady(bool bReady);

	/** 호스트가 세션을 끝냈음을 원격 클라이언트에 통보 (UWHSessionSubsystem::EndSession 경유) */
	UFUNCTION(Client, Reliable)
	void Client_NotifySessionTerminated(const FString& Reason);

	/** 전원 레디 — 런 데디서버로 이동하라. 앞 URL부터 시도한다 (AWHLobbyGameMode가 호출) */
	UFUNCTION(Client, Reliable)
	void Client_TravelToRunServer(const TArray<FString>& RunServerURLs);

protected:
	UFUNCTION(Server, Reliable)
	void Server_SetReady(bool bReady);
};
