//WHRelicEntryWidget.h

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WH/Item/Components/WHRelicComponent.h"
#include "WHRelicEntryWidget.generated.h"

class UGridInventoryComponent;
class UImage;
class UTextBlock;

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHRelicEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetRelicEntry(
		const FWHRelicEntry& InEntry,
		UGridInventoryComponent* InInventoryComponent);

	void SetEmpty();

protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> ItemIcon;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ItemNameText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> RemainingActivationsText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> EmptyText;
};