#include "WHMenuPlayerController.h"
#include "Engine/LocalPlayer.h"
#include "WHGameUserSettings.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"

void AWHMenuPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		// 게임을 켜면 처음 오는 곳: 저장된 음량을 오디오 장치에 건다 (믹스는 레벨이 바뀌어도 남는다)
		if (UWHGameUserSettings* UserSettings = UWHGameUserSettings::Get())
		{
			UserSettings->ApplyAudioVolumes(this);
		}

		if (UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetLocalPlayer()))
		{
			UIManager->ShowBaseScreenAfterLoading(EWHUIBaseScreenType::Frontend);
		}
	}
}
