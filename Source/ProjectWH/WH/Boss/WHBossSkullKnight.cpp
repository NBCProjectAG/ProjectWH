#include "WHBossSkullKnight.h"

#include "WHBossSkullKnightController.h"

AWHBossSkullKnight::AWHBossSkullKnight()
{
	AIControllerClass = AWHBossSkullKnightController::StaticClass(); // 누가 제어할 것인가
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned; // 언제 제어할 것인가
}
