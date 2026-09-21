#include "WHGameMode.h"
#include "WHGameState.h"
#include "WHPlayerController.h"
#include "WHPlayerState.h"
#include "../Characters/WHCharacter.h"

AWHGameMode::AWHGameMode()
{
	GameStateClass = AWHGameState::StaticClass();
	PlayerControllerClass = AWHPlayerController::StaticClass();
	PlayerStateClass = AWHPlayerState::StaticClass();
	DefaultPawnClass = AWHCharacter::StaticClass();
}
