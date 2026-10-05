//WHSetSynergyInfoWidget.cpp

#include "WHSetSynergyInfoWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

#include "WH/Item/Components/SetSynergy/WHSetSynergyComponent.h"

void UWHSetSynergyInfoWidget::NativeConstruct()
{
	Super::NativeConstruct();

	TryBindComponent();
	RefreshSynergyText();
}

void UWHSetSynergyInfoWidget::NativeDestruct()
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(BindRetryTimer);
	}

	if (UWHSetSynergyComponent* Component = SynergyComponent.Get())
	{
		Component->OnSetSynergiesChanged.RemoveDynamic(
			this,
			&ThisClass::RefreshSynergyText);
	}

	SynergyComponent.Reset();

	Super::NativeDestruct();
}

void UWHSetSynergyInfoWidget::TryBindComponent()
{
	if (SynergyComponent.IsValid())
	{
		return;
	}

	const APlayerController* OwnerController = GetOwningPlayer();

	const APlayerState* OwnerPlayerState =
		OwnerController ? OwnerController->PlayerState : nullptr;

	UWHSetSynergyComponent* FoundComponent =
		OwnerPlayerState
		? OwnerPlayerState->FindComponentByClass<UWHSetSynergyComponent>()
		: nullptr;

	if (!FoundComponent)
	{
		// UI가 PlayerState보다 먼저 생성된 경우 연결을 재시도합니다.
		if (GetWorld())
		{
			FTimerManager& TimerManager =
				GetWorld()->GetTimerManager();

			if (!TimerManager.IsTimerActive(BindRetryTimer))
			{
				TimerManager.SetTimer(
					BindRetryTimer,
					this,
					&ThisClass::TryBindComponent,
					0.25f,
					true);
			}
		}

		return;
	}

	SynergyComponent = FoundComponent;

	FoundComponent->OnSetSynergiesChanged.AddUniqueDynamic(
		this,
		&ThisClass::RefreshSynergyText);

	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(BindRetryTimer);
	}

	RefreshSynergyText();
}

void UWHSetSynergyInfoWidget::RefreshSynergyText()
{
	UTextBlock* Text =
		WidgetTree
		? WidgetTree->FindWidget<UTextBlock>(
			FName(TEXT("SynergyText")))
		: nullptr;

	if (!Text)
	{
		return;
	}

	const UWHSetSynergyComponent* Component =
		SynergyComponent.Get();

	const FText DisplayText =
		Component
		? Component->GetSetSynergyDisplayText()
		: FText::GetEmpty();

	Text->SetText(DisplayText);

	// 표시할 활성 효과가 없으면 Text Block만 숨깁니다.
	Text->SetVisibility(
		DisplayText.IsEmpty()
		? ESlateVisibility::Collapsed
		: ESlateVisibility::Visible);
}