#include "WHMenuGameMode.h"
#include "WHGameState.h"
#include "WHPlayerController.h"
#include "WHPlayerState.h"

AWHMenuGameMode::AWHMenuGameMode()
{
	// 전에 쓰던 AWHGameMode와 같은 클래스 — 캐릭터만 뺀다
	GameStateClass = AWHGameState::StaticClass();
	PlayerControllerClass = AWHPlayerController::StaticClass();
	PlayerStateClass = AWHPlayerState::StaticClass();
	DefaultPawnClass = nullptr;
}
