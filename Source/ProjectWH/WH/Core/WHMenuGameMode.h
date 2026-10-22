#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "WHMenuGameMode.generated.h"

/**
 * L_MainMenu 전용. 메뉴 화면만 보여 주므로 캐릭터를 스폰하지 않는다 (영웅 에셋도 안 올라온다).
 * L_MainMenu의 World Settings > GameMode Override로 지정.
 */
UCLASS()
class PROJECTWH_API AWHMenuGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AWHMenuGameMode();
};
