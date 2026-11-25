#include "WHUISound.h"

#include "Components/Button.h"
#include "Sound/SoundBase.h"
#include "WH/UI/Core/WHUISettings.h"

void WHUISound::ApplyClickSound(UButton* Button, USoundBase* Sound)
{
	if (!Button)
	{
		return;
	}
	if (!Sound)
	{
		Sound = GetDefault<UWHUISettings>()->ButtonClickSound.LoadSynchronous();
	}

	// 버튼 스타일(UPROPERTY)이 소리 에셋을 쥐고 있다
	FButtonStyle Style = Button->GetStyle();
	FSlateSound PressedSound;
	PressedSound.SetResourceObject(Sound);
	Style.SetPressedSound(PressedSound);
	Button->SetStyle(Style);
}
