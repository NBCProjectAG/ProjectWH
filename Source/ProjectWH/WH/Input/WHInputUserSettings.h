#pragma once

#include "CoreMinimal.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "WHInputUserSettings.generated.h"

/**
 * UWHInputUserSettings
 * 로컬 플레이어별 입력 옵션. Enhanced Input User Settings(키매핑)를 그대로 확장해서,
 * 키 변경과 같은 세이브 슬롯에 함께 저장된다 (부모가 USaveGame — SaveSettings()로 저장, 시작 시 자동 로드).
 * Project Settings > Enhanced Input > User Settings Class 에 지정돼 있어야 한다 (Config/DefaultInput.ini).
 *
 * 옵션 UI: EnhancedInputLocalPlayerSubsystem -> GetUserSettings()를 이 클래스로 캐스트해서 값 변경 후 SaveSettings().
 */
UCLASS()
class PROJECTWH_API UWHInputUserSettings : public UEnhancedInputUserSettings
{
	GENERATED_BODY()

public:
	/** 시점 좌우 반전 (AWHCharacter::Input_Look) */
	UPROPERTY(BlueprintReadWrite, SaveGame, Category = "WH|Input|Options")
	bool bInvertLookX = false;

	/** 시점 상하 반전 (AWHCharacter::Input_Look) */
	UPROPERTY(BlueprintReadWrite, SaveGame, Category = "WH|Input|Options")
	bool bInvertLookY = true;

	/** 시점 감도 배율 (AWHCharacter::Input_Look). 범위·단위는 WH UI 설정 > Settings Screen */
	UPROPERTY(BlueprintReadWrite, SaveGame, Category = "WH|Input|Options")
	float LookSensitivity = 1.0f;

	/**
	 * 키 변경 (충돌 시 맞바꾸기). 옵션 창은 엔진 MapPlayerKey 대신 이걸 쓴다.
	 * NewKey를 이미 다른 동작이 쓰고 있으면, 그 동작에는 이 동작의 원래 키를 넣어준다 (예: 대시 Shift <-> 회피 우클릭).
	 * 저장은 따로 SaveSettings().
	 * @param MappingName IMC_Default의 Player Mappable Key Settings 이름 (MoveForward, Dash, Skill1 ...)
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|Input|Options", meta = (AutoCreateRefTerm = "FailureReason"))
	void MapPlayerKeyWithSwap(FName MappingName, FKey NewKey, FGameplayTagContainer& FailureReason, EPlayerMappableKeySlot Slot = EPlayerMappableKeySlot::First);
};
