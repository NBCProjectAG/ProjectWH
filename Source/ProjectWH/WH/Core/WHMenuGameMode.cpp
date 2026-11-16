#include "WHMenuGameMode.h"
#include "WHGameState.h"
#include "WHMenuPlayerController.h"
#include "WHPlayerState.h"

AWHMenuGameMode::AWHMenuGameMode()
{
	// 전에 쓰던 AWHGameMode와 같은 클래스 — 캐릭터를 빼고, 컨트롤러는 메뉴 화면 전용
	GameStateClass = AWHGameState::StaticClass();
	PlayerControllerClass = AWHMenuPlayerController::StaticClass();
	PlayerStateClass = AWHPlayerState::StaticClass();
	DefaultPawnClass = nullptr;
}
