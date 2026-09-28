//WHRelicWindowWidget.cpp

#include "WHRelicWindowWidget.h"

#include "Components/UniformGridPanel.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

#include "GridInventoryComponent.h"

#include "WH/Item/Components/WHRelicComponent.h"
#include "WH/Item/UI/RelicUI/WHRelicEntryWidget.h"

void UWHRelicWindowWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (APlayerController* PlayerController = GetOwningPlayer())
	{
		if (APlayerState* PlayerState =
			PlayerController->PlayerState)
		{
			RelicComponent =
				PlayerState->FindComponentByClass<
					UWHRelicComponent>();

			InventoryComponent =
				PlayerState->FindComponentByClass<
					UGridInventoryComponent>();
		}
	}

	if (RelicComponent)
	{
		RelicComponent->OnRelicsChanged.AddUniqueDynamic(
			this,
			&ThisClass::RefreshRelics);
	}

	RefreshRelics();
}

void UWHRelicWindowWidget::NativeDestruct()
{
	if (RelicComponent)
	{
		RelicComponent->OnRelicsChanged.RemoveDynamic(
			this,
			&ThisClass::RefreshRelics);
	}

	InventoryComponent = nullptr;
	RelicComponent = nullptr;

	Super::NativeDestruct();
}

void UWHRelicWindowWidget::RefreshRelics()
{
	if (!RelicComponent)
	{
		if (APlayerController* PlayerController = GetOwningPlayer())
		{
			if (APlayerState* PlayerState = PlayerController->PlayerState)
			{
				RelicComponent =
					PlayerState->FindComponentByClass<UWHRelicComponent>();

				InventoryComponent =
					PlayerState->FindComponentByClass<UGridInventoryComponent>();

				if (RelicComponent)
				{
					RelicComponent->OnRelicsChanged.AddUniqueDynamic(
						this,
						&ThisClass::RefreshRelics);
				}
			}
		}
	}
	
	if (!RelicGrid)
	{
		return;
	}

	RelicGrid->ClearChildren();

	if (!RelicComponent || !RelicEntryWidgetClass)
	{
		return;
	}

	const TArray<FWHRelicEntry> Relics =
		RelicComponent->GetRelics();

	const int32 SafeColumnCount =
		FMath::Max(1, ColumnCount);

	for (int32 Index = 0;
		Index < RelicComponent->MaxRelicSlots;
		++Index)
	{
		UWHRelicEntryWidget* EntryWidget =
			CreateWidget<UWHRelicEntryWidget>(
				GetOwningPlayer(),
				RelicEntryWidgetClass);

		if (!EntryWidget)
		{
			continue;
		}

		if (Relics.IsValidIndex(Index))
		{
			EntryWidget->SetRelicEntry(
				Relics[Index],
				InventoryComponent);
		}
		else
		{
			EntryWidget->SetEmpty();
		}

		const int32 Row = Index / SafeColumnCount;
		const int32 Column = Index % SafeColumnCount;

		RelicGrid->AddChildToUniformGrid(
			EntryWidget,
			Row,
			Column);
	}
}