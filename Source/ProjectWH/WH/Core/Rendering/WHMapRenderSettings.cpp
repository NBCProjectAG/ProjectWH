#include "WHMapRenderSettings.h"
#include "HAL/IConsoleManager.h"

AWHMapRenderSettings::AWHMapRenderSettings()
{
	PrimaryActorTick.bCanEverTick = false;
	SetHidden(true);
}

void AWHMapRenderSettings::BeginPlay()
{
	Super::BeginPlay();

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	for (const TPair<FString, FString>& Pair : ConsoleVariables)
	{
		IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Pair.Key);
		if (!Variable)
		{
			UE_LOG(LogTemp, Warning, TEXT("[WHMapRenderSettings] %s: console variable %s not found"), *GetName(), *Pair.Key);
			continue;
		}
		OriginalValues.Add(Pair.Key, Variable->GetString());
		Variable->Set(*Pair.Value, ECVF_SetByCode);
	}
}

void AWHMapRenderSettings::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (const TPair<FString, FString>& Pair : OriginalValues)
	{
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Pair.Key))
		{
			Variable->Set(*Pair.Value, ECVF_SetByCode);
		}
	}
	OriginalValues.Reset();

	Super::EndPlay(EndPlayReason);
}
