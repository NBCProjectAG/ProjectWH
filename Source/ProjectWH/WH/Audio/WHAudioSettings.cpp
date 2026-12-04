#include "WHAudioSettings.h"

#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "WH/Core/WHSettingsAssetUtils.h"

USoundBase* UWHAudioSettings::GetFootstepSound(EWHFootstepType Type) const
{
	const TSoftObjectPtr<USoundBase>* Sound = FootstepSounds.Find(Type);
	if (!Sound || Sound->IsNull())
	{
		return nullptr;
	}
	TObjectPtr<USoundBase>& Loaded = LoadedFootstepSounds.FindOrAdd(Type);
	if (!Loaded || Loaded != Sound->Get())
	{
		Loaded = WHKeepSettingsAsset(Sound->LoadSynchronous());
	}
	return Loaded;
}

USoundAttenuation* UWHAudioSettings::GetFootstepAttenuation() const
{
	if (FootstepAttenuation.IsNull())
	{
		return nullptr;
	}
	if (!LoadedFootstepAttenuation || LoadedFootstepAttenuation != FootstepAttenuation.Get())
	{
		LoadedFootstepAttenuation = WHKeepSettingsAsset(FootstepAttenuation.LoadSynchronous());
	}
	return LoadedFootstepAttenuation;
}
