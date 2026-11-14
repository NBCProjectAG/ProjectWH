#include "WHGameUserSettings.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "WH/UI/Core/WHUISettings.h"

UWHGameUserSettings* UWHGameUserSettings::Get()
{
	return GEngine ? Cast<UWHGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

void UWHGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	const UWHGameUserSettings* Defaults = GetDefault<UWHGameUserSettings>();
	MasterVolume = Defaults->MasterVolume;
	MusicVolume = Defaults->MusicVolume;
	SFXVolume = Defaults->SFXVolume;
	UIVolume = Defaults->UIVolume;
}

float UWHGameUserSettings::GetVolume(EWHVolumeChannelType Channel) const
{
	switch (Channel)
	{
	case EWHVolumeChannelType::Music:	return MusicVolume;
	case EWHVolumeChannelType::SFX:		return SFXVolume;
	case EWHVolumeChannelType::UI:		return UIVolume;
	default:							return MasterVolume;
	}
}

void UWHGameUserSettings::SetVolume(EWHVolumeChannelType Channel, float Volume)
{
	Volume = FMath::Clamp(Volume, 0.0f, 1.0f);
	switch (Channel)
	{
	case EWHVolumeChannelType::Music:	MusicVolume = Volume; break;
	case EWHVolumeChannelType::SFX:		SFXVolume = Volume; break;
	case EWHVolumeChannelType::UI:		UIVolume = Volume; break;
	default:							MasterVolume = Volume; break;
	}
}

void UWHGameUserSettings::ApplyAudioVolumes(const UObject* WorldContextObject)
{
	const FWHSettingsScreenSettingsStruct& Settings = GetDefault<UWHUISettings>()->SettingsScreen;
	if (!UserVolumeMix)
	{
		UserVolumeMix = Settings.UserVolumeSoundMix.LoadSynchronous();
		// EWHVolumeChannelType 순서
		ChannelClasses = { Settings.MasterSoundClass.LoadSynchronous(), Settings.MusicSoundClass.LoadSynchronous(),
			Settings.SFXSoundClass.LoadSynchronous(), Settings.UISoundClass.LoadSynchronous() };
	}
	if (!UserVolumeMix)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHGameUserSettings] UserVolumeSoundMix is not set in Project Settings > WH UI"));
		return;
	}

	for (int32 Index = 0; Index < ChannelClasses.Num(); ++Index)
	{
		if (USoundClass* SoundClass = ChannelClasses[Index])
		{
			// 전체 음량(부모)은 자식 클래스에 곱해진다
			UGameplayStatics::SetSoundMixClassOverride(WorldContextObject, UserVolumeMix, SoundClass,
				GetVolume(static_cast<EWHVolumeChannelType>(Index)), 1.0f, 0.0f, true);
		}
	}
	UGameplayStatics::PushSoundMixModifier(WorldContextObject, UserVolumeMix);
}
