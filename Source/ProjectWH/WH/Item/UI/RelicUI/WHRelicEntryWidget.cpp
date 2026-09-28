//WHRelicEntryWidget.cpp

#include "WHRelicEntryWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"

#include "GridInventoryComponent.h"
#include "GridInventoryTypes.h"

void UWHRelicEntryWidget::SetRelicEntry(
	const FWHRelicEntry& InEntry,
	UGridInventoryComponent* InInventoryComponent)
{
	if (ItemIcon)
	{
		ItemIcon->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (ItemNameText)
	{
		ItemNameText->SetText(FText::FromName(InEntry.DefinitionId));
		ItemNameText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (RemainingActivationsText)
	{
		const FText ActivationText =
			InEntry.RemainingActivations == INDEX_NONE
			? FText::FromString(TEXT("지속"))
			: FText::AsNumber(InEntry.RemainingActivations);

		RemainingActivationsText->SetText(ActivationText);
		RemainingActivationsText->SetVisibility(
			ESlateVisibility::HitTestInvisible);
	}

	if (EmptyText)
	{
		EmptyText->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (!InInventoryComponent)
	{
		return;
	}

	FGridItemDefinition Definition;

	if (!InInventoryComponent->ResolveDefinition(
		InEntry.DefinitionId,
		Definition))
	{
		return;
	}

	if (ItemIcon)
	{
		ItemIcon->SetBrushFromTexture(
			Definition.Icon.LoadSynchronous());

		ItemIcon->SetVisibility(
			ESlateVisibility::HitTestInvisible);
	}

	if (ItemNameText)
	{
		ItemNameText->SetText(Definition.DisplayName);
	}
}

void UWHRelicEntryWidget::SetEmpty()
{
	if (ItemIcon)
	{
		ItemIcon->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (ItemNameText)
	{
		ItemNameText->SetText(FText::GetEmpty());
		ItemNameText->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (RemainingActivationsText)
	{
		RemainingActivationsText->SetText(FText::GetEmpty());
		RemainingActivationsText->SetVisibility(
			ESlateVisibility::Collapsed);
	}

	if (EmptyText)
	{
		EmptyText->SetText(FText::FromString(TEXT("Empty")));
		EmptyText->SetVisibility(
			ESlateVisibility::HitTestInvisible);
	}
}