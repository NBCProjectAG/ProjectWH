#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "WHMusicSubsystem.generated.h"

class UAudioComponent;
class UReverbEffect;
class USoundBase;
struct FActorsInitializedParams;
struct FStreamableHandle;
struct FWHLoadingMessageStruct;

/**
 * BGM 재생 (소리를 내는 머신에서만, 데디 서버 월드에서는 아무것도 안 한다).
 * - 런 중: AWHGameState의 지역 곡 묶음 + 전투 상태로 곡을 고른다 (복제되면 GameState가 Refresh를 부름)
 * - 그 밖: UWHAudioSettings::LevelMusic에서 지금 맵의 곡. 없으면 무음
 * - 로딩화면(맵 이동·층 이동) 동안: 곡을 줄여 두고, 같은 곡이면 끝날 때 원래 크기로.
 *   다른 곡이면 이전 곡은 사라지고 새 곡은 로딩화면이 걷힐 때 시작
 * 로딩화면 밖에서 곡이 바뀌면 크로스페이드. 곡은 레벨 이동에도 끊기지 않는다.
 * 지역 곡 묶음에 잔향이 있으면 그 지역에 있는 동안 켠다.
 */
UCLASS()
class PROJECTWH_API UWHMusicSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 지금 상태로 곡을 다시 고른다 */
	void Refresh();
	void FinishBossScore(UAudioComponent* Outro);
	void SetDuelMusicGain(float Gain, float FadeSeconds);

	/** 층 로딩화면이 떴다/걷히기 시작했다 (UWHUIManagerSubsystem) */
	void SetFloorLoadingShown(bool bShown);

private:
	void HandleWorldActorsInitialized(const FActorsInitializedParams& Params);
	void HandleLoadingStarted(FGameplayTag Channel, const FWHLoadingMessageStruct& Message);
	void HandleLoadingFinished(FGameplayTag Channel, const FWHLoadingMessageStruct& Message);

	bool IsLoadingScreenShown() const { return bLevelLoadingShown || bFloorLoadingShown; }
	void SetLoadingScreenShown(bool& bFlag, bool bShown);

	void PlayTrack(const TSoftObjectPtr<USoundBase>& Track);
	void HandleTrackLoaded();
	/** 요청한 곡이 올라와 있으면 튼다 (이미 그 곡이면 원래 크기로) */
	void StartRequestedTrack();
	void FadeOutCurrent(float FadeSeconds);

	/** 지역 잔향을 바꾼다 (없으면 끈다) */
	void ApplyRegionReverb(UReverbEffect* Reverb);

	FDelegateHandle WorldInitializedHandle;
	FGameplayMessageListenerHandle LoadingStartedListener;
	FGameplayMessageListenerHandle LoadingFinishedListener;
	FTimerHandle CombatEndTimerHandle;

	/** 마지막으로 요청한 곡 (로드 중일 수도, 빈 값이면 무음) */
	FSoftObjectPath RequestedTrack;
	TSharedPtr<FStreamableHandle> TrackLoadHandle;

	/** 전투·보스 곡을 고른 상태 — 평상시로 돌아갈 땐 잠시 기다린다 */
	bool bCombatMusic = false;
	bool bBossScoreFinished = false;
	TWeakObjectPtr<UAudioComponent> VictoryOutro;
	float DuelMusicGain = 1.f;

	bool bLevelLoadingShown = false;
	bool bFloorLoadingShown = false;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> CurrentComponent;

	UPROPERTY(Transient)
	TObjectPtr<UReverbEffect> CurrentReverb;
};
