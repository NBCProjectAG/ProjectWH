#include "WHMusicSubsystem.h"

#include "WHAudioSettings.h"
#include "WHMusicTypes.h"
#include "Components/AudioComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/ReverbEffect.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/Loading/WHLoadingSubsystem.h"
#include "WH/Core/Message/WHMessageTags.h"

bool UWHMusicSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UWHMusicSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	WorldInitializedHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(this, &UWHMusicSubsystem::HandleWorldActorsInitialized);

	UGameplayMessageSubsystem* Messages = Collection.InitializeDependency<UGameplayMessageSubsystem>();
	if (Messages)
	{
		LoadingStartedListener = Messages->RegisterListener(WHMessageTags::Loading_Started, this, &ThisClass::HandleLoadingStarted);
		LoadingFinishedListener = Messages->RegisterListener(WHMessageTags::Loading_Finished, this, &ThisClass::HandleLoadingFinished);
	}
}

void UWHMusicSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldInitializedActors.Remove(WorldInitializedHandle);
	LoadingStartedListener.Unregister();
	LoadingFinishedListener.Unregister();
	GetGameInstance()->GetTimerManager().ClearTimer(CombatEndTimerHandle);
	if (CurrentComponent)
	{
		CurrentComponent->Stop();
		CurrentComponent = nullptr;
	}
	Super::Deinitialize();
}

void UWHMusicSubsystem::HandleWorldActorsInitialized(const FActorsInitializedParams& Params)
{
	// 델리게이트는 전역이라 PIE 다른 인스턴스의 월드도 온다
	if (Params.World && Params.World->IsGameWorld() && Params.World->GetGameInstance() == GetGameInstance())
	{
        VictoryOutro.Reset();
        bBossScoreFinished = false;
        SetDuelMusicGain(1.f, .1f);
        Refresh();
    }
}

void UWHMusicSubsystem::HandleLoadingStarted(FGameplayTag Channel, const FWHLoadingMessageStruct& Message)
{
	SetLoadingScreenShown(bLevelLoadingShown, true);
}

void UWHMusicSubsystem::HandleLoadingFinished(FGameplayTag Channel, const FWHLoadingMessageStruct& Message)
{
	SetLoadingScreenShown(bLevelLoadingShown, false);
}

void UWHMusicSubsystem::SetFloorLoadingShown(bool bShown)
{
	SetLoadingScreenShown(bFloorLoadingShown, bShown);
}

void UWHMusicSubsystem::SetLoadingScreenShown(bool& bFlag, bool bShown)
{
	const bool bWasShown = IsLoadingScreenShown();
	bFlag = bShown;
	if (!bWasShown && IsLoadingScreenShown() && IsValid(CurrentComponent))
	{
		const UWHAudioSettings* Settings = GetDefault<UWHAudioSettings>();
		CurrentComponent->AdjustVolume(Settings->LoadingDuckFadeSeconds, DuelMusicGain * Settings->LoadingDuckVolume);
	}
	else if (bWasShown && !IsLoadingScreenShown())
	{
		StartRequestedTrack();
	}
}

void UWHMusicSubsystem::FinishBossScore(UAudioComponent* Outro)
{
    VictoryOutro = Outro;
    Outro->OnAudioFinishedNative.AddWeakLambda(this, [this](UAudioComponent* Finished)
    {
        if (VictoryOutro.Get() != Finished) return;
        VictoryOutro.Reset();
        bBossScoreFinished = true;
        Refresh();
        SetDuelMusicGain(1.f, .75f);
    });
}

void UWHMusicSubsystem::SetDuelMusicGain(float Gain, float FadeSeconds)
{
    if (FMath::IsNearlyEqual(DuelMusicGain, Gain)) return;
    DuelMusicGain = Gain;
    if (IsValid(CurrentComponent) && !IsLoadingScreenShown())
        CurrentComponent->AdjustVolume(FadeSeconds, Gain);
}

void UWHMusicSubsystem::Refresh()
{
	const UWorld* World = GetGameInstance()->GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	FTimerManager& TimerManager = GetGameInstance()->GetTimerManager();
	const AWHGameState* GS = World->GetGameState<AWHGameState>();
	const UWHMusicSetData* MusicSet = GS ? GS->GetMusicSet() : nullptr;
	// Standalone boss rooms can enter the transformation before a floor music set exists.
	if (!MusicSet && GS && (GS->GetMusicState() == EWHMusicStateType::BossVesselChoir ||
		GS->GetMusicState() == EWHMusicStateType::BossVesselPrelude ||
		GS->GetMusicState() == EWHMusicStateType::BossTransformIntro ||
		GS->GetMusicState() == EWHMusicStateType::BossTransformed))
	{
		MusicSet = LoadObject<UWHMusicSetData>(nullptr, TEXT("/Game/WH/Audio/Music/DA_WHMusic_Village.DA_WHMusic_Village"));
	}
	ApplyRegionReverb(MusicSet ? MusicSet->Reverb.Get() : nullptr);
	if (MusicSet)
	{
		const EWHMusicStateType State = GS->GetMusicState();
		if (bBossScoreFinished && State == EWHMusicStateType::BossTransformed)
        {
            PlayTrack({});
            return;
        }
        bBossScoreFinished = false;
        const TSoftObjectPtr<USoundBase> Track = MusicSet->GetTrack(State);
		if (State == EWHMusicStateType::Explore && bCombatMusic)
		{
			// 전투가 잠깐 끊겼다 다시 붙는 경우가 많아 바로 돌아가지 않는다
			if (!TimerManager.IsTimerActive(CombatEndTimerHandle))
			{
				TimerManager.SetTimer(CombatEndTimerHandle, FTimerDelegate::CreateWeakLambda(this, [this, Track]()
				{
					bCombatMusic = false;
					PlayTrack(Track);
				}), FMath::Max(GetDefault<UWHAudioSettings>()->CombatEndDelaySeconds, KINDA_SMALL_NUMBER), false);
			}
			return;
		}

		TimerManager.ClearTimer(CombatEndTimerHandle);
		bCombatMusic = State != EWHMusicStateType::Explore;
		PlayTrack(Track);
		return;
	}

	TimerManager.ClearTimer(CombatEndTimerHandle);
	bCombatMusic = false;

	// 곡이 정해지지 않은 맵이면 무음 (곡을 넣으면 그대로 동작)
	TSoftObjectPtr<USoundBase> Track;
	const FString MapPackage = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	for (const TPair<TSoftObjectPtr<UWorld>, TSoftObjectPtr<USoundBase>>& Entry : GetDefault<UWHAudioSettings>()->LevelMusic)
	{
		if (Entry.Key.ToSoftObjectPath().GetLongPackageName() == MapPackage)
		{
			Track = Entry.Value;
			break;
		}
	}
	PlayTrack(Track);
}

void UWHMusicSubsystem::PlayTrack(const TSoftObjectPtr<USoundBase>& Track)
{
	// 같은 곡이면 처음부터 다시 틀지 않는다
	const FSoftObjectPath Path = Track.ToSoftObjectPath();
	UE_LOG(LogAudio, Verbose, TEXT("Region music requested %s"), *Path.ToString());
	if (Path == RequestedTrack)
	{
		return;
	}
	RequestedTrack = Path;
	TrackLoadHandle.Reset();

	// 로딩화면 뒤에서 곡이 바뀌면 이전 곡은 지금 사라지고, 새 곡은 로딩화면이 걷힐 때 시작한다
	const UWHAudioSettings* Settings = GetDefault<UWHAudioSettings>();
	if (IsLoadingScreenShown())
	{
		FadeOutCurrent(Settings->LoadingDuckFadeSeconds);
	}
	else if (Path.IsNull())
	{
		FadeOutCurrent(Settings->CrossfadeSeconds);
	}

	if (!Path.IsNull())
	{
		TrackLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
			FStreamableDelegate::CreateUObject(this, &UWHMusicSubsystem::HandleTrackLoaded));
	}
}

void UWHMusicSubsystem::HandleTrackLoaded()
{
	if (!IsLoadingScreenShown())
	{
		StartRequestedTrack();
	}
}

void UWHMusicSubsystem::StartRequestedTrack()
{
	// 로드 중에 다른 곡이 요청됐으면 그 곡의 로드가 끝날 때 튼다
	USoundBase* Sound = Cast<USoundBase>(RequestedTrack.ResolveObject());
	if (!Sound)
	{
		return;
	}

	const UWHAudioSettings* Settings = GetDefault<UWHAudioSettings>();
	if (IsValid(CurrentComponent) && CurrentComponent->Sound == Sound)
	{
		// 로딩 동안 줄여 둔 같은 곡
		CurrentComponent->AdjustVolume(Settings->LoadingDuckFadeSeconds, DuelMusicGain);
		return;
	}

	FadeOutCurrent(Settings->CrossfadeSeconds);

	// 레벨 이동에도 유지 (bPersistAcrossLevelTransition), 페이드아웃이 끝나면 스스로 사라진다
	CurrentComponent = UGameplayStatics::CreateSound2D(GetGameInstance()->GetWorld(), Sound, 1.f, 1.f, 0.f, nullptr, true, true);
	if (CurrentComponent)
	{
		CurrentComponent->FadeIn(Settings->CrossfadeSeconds, DuelMusicGain);
		UE_LOG(LogAudio, Verbose, TEXT("Region music started %s gain %.2f"), *Sound->GetName(), DuelMusicGain);
	}
}

void UWHMusicSubsystem::ApplyRegionReverb(UReverbEffect* Reverb)
{
	if (Reverb == CurrentReverb)
	{
		return;
	}
	CurrentReverb = Reverb;

	static const FName RegionReverbTag(TEXT("WHRegionReverb"));
	UWorld* World = GetGameInstance()->GetWorld();
	const float FadeSeconds = GetDefault<UWHAudioSettings>()->RegionReverbFadeSeconds;
	if (Reverb)
	{
		UGameplayStatics::ActivateReverbEffect(World, Reverb, RegionReverbTag, 0.0f, 1.0f, FadeSeconds);
	}
	else
	{
		UGameplayStatics::DeactivateReverbEffect(World, RegionReverbTag);
	}
}

void UWHMusicSubsystem::FadeOutCurrent(float FadeSeconds)
{
	if (IsValid(CurrentComponent))
	{
		CurrentComponent->FadeOut(FadeSeconds, 0.f);
	}
	CurrentComponent = nullptr;
}
