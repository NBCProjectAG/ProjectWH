#pragma once

#include "CoreMinimal.h"
#include "Engine/LocalPlayer.h"
#include "WHLocalPlayer.generated.h"

/**
 * 엔진이 로그인할 때마다(혼자 하는 맵, 리슨 방장, 서버 접속) 붙이는 옵션에 고른 영웅을 넣는다.
 * 그래서 Tutorial·Hub·로비·런 서버 어디로 가든 서버가 InitNewPlayer에서 ?Hero=를 받는다.
 * DefaultEngine.ini [/Script/Engine.Engine] LocalPlayerClassName으로 지정.
 */
UCLASS()
class PROJECTWH_API UWHLocalPlayer : public ULocalPlayer
{
	GENERATED_BODY()

public:
	virtual FString GetGameLoginOptions() const override;
};
