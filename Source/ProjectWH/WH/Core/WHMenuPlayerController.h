#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "WHMenuPlayerController.generated.h"

/**
 * L_MainMenu 전용 컨트롤러 (AWHMenuGameMode). 폰도 게임 입력도 없고, 화면은 UI 매니저의 프론트엔드 기본 화면이 맡는다.
 * 데디 서버 접속 전의 로컬 화면이라 서버 RPC가 없다.
 */
UCLASS()
class PROJECTWH_API AWHMenuPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
};
