#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WHAnimNotify_Footstep.h"
#include "WHAudioSettings.generated.h"

class USoundAttenuation;
class USoundBase;

/** BGM·발소리 설정. 지역 곡·잔향은 DA_WHDungeonConfig 지역 항목의 Music, 그 밖의 맵 곡은 여기 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "WH Audio"))
class PROJECTWH_API UWHAudioSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** 맵마다 트는 곡 (메인 메뉴, 튜토리얼, 허브 ...). 없는 맵은 무음. 런 중 지역 곡이 정해지면 그쪽이 우선 */
	UPROPERTY(Config, EditAnywhere, Category = "Music")
	TMap<TSoftObjectPtr<UWorld>, TSoftObjectPtr<USoundBase>> LevelMusic;

	/** 곡이 바뀔 때 이전 곡이 사라지고 새 곡이 커지는 시간 */
	UPROPERTY(Config, EditAnywhere, Category = "Music", meta = (ClampMin = "0.0", Units = "s"))
	float CrossfadeSeconds = 2.0f;

	/** 로딩화면(맵 이동·층 이동) 동안 곡 크기 (1 = 원래 크기) */
	UPROPERTY(Config, EditAnywhere, Category = "Music", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LoadingDuckVolume = 0.4f;

	/** 로딩화면이 뜰 때 줄이는 / 걷힐 때 되돌리는 시간. 로딩 중 곡이 바뀌면 이전 곡도 이 시간에 사라진다 */
	UPROPERTY(Config, EditAnywhere, Category = "Music", meta = (ClampMin = "0.0", Units = "s"))
	float LoadingDuckFadeSeconds = 1.0f;

	/** 방 전투가 끝난 뒤 평상시 곡으로 돌아가기까지 기다리는 시간 */
	UPROPERTY(Config, EditAnywhere, Category = "Music", meta = (ClampMin = "0.0", Units = "s"))
	float CombatEndDelaySeconds = 3.0f;

	/** 지역 잔향(곡 묶음의 Reverb)이 켜지고 꺼지는 시간 */
	UPROPERTY(Config, EditAnywhere, Category = "Music", meta = (ClampMin = "0.0", Units = "s"))
	float RegionReverbFadeSeconds = 1.0f;

	/** 발소리 종류별 소리 (WH Footstep 노티파이). 없는 종류는 무음 */
	UPROPERTY(Config, EditAnywhere, Category = "Footstep")
	TMap<EWHFootstepType, TSoftObjectPtr<USoundBase>> FootstepSounds;

	UPROPERTY(Config, EditAnywhere, Category = "Footstep")
	TSoftObjectPtr<USoundAttenuation> FootstepAttenuation;

	/** 처음 부를 때 올리고 쥐고 있는다 */
	USoundBase* GetFootstepSound(EWHFootstepType Type) const;
	USoundAttenuation* GetFootstepAttenuation() const;

private:
	UPROPERTY(Transient)
	mutable TMap<EWHFootstepType, TObjectPtr<USoundBase>> LoadedFootstepSounds;

	UPROPERTY(Transient)
	mutable TObjectPtr<USoundAttenuation> LoadedFootstepAttenuation;
};
