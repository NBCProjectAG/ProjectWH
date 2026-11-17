#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHMapRenderSettings.generated.h"

/**
 * AWHMapRenderSettings
 * 맵에 하나 놓으면 그 맵에 있는 동안만 콘솔 변수(렌더 설정)를 바꾼다.
 * 각 플레이어 화면에서 시작할 때 원래 값을 저장하고 바꾼 뒤, 맵을 나갈 때 되돌린다 (콘솔 변수는 맵 이동 후에도 남으므로).
 * 화면이 없는 데디케이티드 서버에서는 아무것도 하지 않는다.
 */
UCLASS()
class PROJECTWH_API AWHMapRenderSettings : public AActor
{
	GENERATED_BODY()

public:
	AWHMapRenderSettings();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 이름 → 이 맵에서 쓸 값. 예: r.Shadow.Virtual.Cache → 0 */
	UPROPERTY(EditAnywhere, Category = "Render")
	TMap<FString, FString> ConsoleVariables;

private:
	/** 바꾸기 전 값. EndPlay에서 되돌린다 */
	TMap<FString, FString> OriginalValues;
};
