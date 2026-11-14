#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "WHGameUserSettings.generated.h"

class USoundClass;
class USoundMix;

/** 사용자 음량 채널 (설정 화면 사운드 탭 줄 순서) */
UENUM()
enum class EWHVolumeChannelType : uint8
{
	Master,
	Music,
	SFX,
	UI
};

/**
 * 해상도·화면 모드(엔진 기본)에 사용자 음량 4개를 더한 게임 사용자 설정 (GameUserSettings.ini).
 * DefaultEngine.ini [/Script/Engine.Engine] GameUserSettingsClassName 으로 지정한다.
 * 음량은 WH UI 설정의 믹스(SCM_WH_UserVolume)에 사운드 클래스 덮어쓰기로 건다. 믹스는 레벨이 바뀌어도 오디오 장치에 남는다.
 */
UCLASS()
class PROJECTWH_API UWHGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	static UWHGameUserSettings* Get();

	virtual void SetToDefaults() override;

	/** 0 ~ 1 */
	float GetVolume(EWHVolumeChannelType Channel) const;
	void SetVolume(EWHVolumeChannelType Channel, float Volume);

	/** 지금 음량을 WorldContext의 오디오 장치에 건다 (로컬 PC BeginPlay, 설정 적용) */
	void ApplyAudioVolumes(const UObject* WorldContextObject);

private:
	UPROPERTY(Config)
	float MasterVolume = 1.0f;

	UPROPERTY(Config)
	float MusicVolume = 1.0f;

	UPROPERTY(Config)
	float SFXVolume = 1.0f;

	UPROPERTY(Config)
	float UIVolume = 1.0f;

	/** 처음 걸 때 올려서 쥐고 있는다 */
	UPROPERTY(Transient)
	TObjectPtr<USoundMix> UserVolumeMix;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundClass>> ChannelClasses;
};
