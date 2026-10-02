//WHInventoryScreenWidget.cpp

#include "WHInventoryScreenWidget.h"

#include "Components/Border.h"

bool UWHInventoryScreenWidget::ShouldDropAtLocation(
	const FVector2D& ScreenPosition) const
{
	const bool bInventoryWindowIsOpen = IsInventoryWindowOpen();
	const bool bEquipmentWindowIsOpen = IsEquipmentWindowOpen();

	// 창을 닫으면서 취소된 드래그로 아이템을 버리지 않는다.
	if (!bInventoryWindowIsOpen && !bEquipmentWindowIsOpen)
	{
		return false;
	}

	// 연결이 누락되면 버리기를 막고 로그로 알린다.
	if ((bInventoryWindowIsOpen && !InventoryDropBlockArea)
		|| (bEquipmentWindowIsOpen && !EquipmentDropBlockArea))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[WHItemDropUI] Drop block Border binding missing."));
		return false;
	}

	if (bInventoryWindowIsOpen)
	{
		const FGeometry& Bounds =
			InventoryDropBlockArea->GetCachedGeometry();

		const FVector2D Size = Bounds.GetLocalSize();

		if (Size.X <= 0.0f || Size.Y <= 0.0f)
		{
			return false;
		}

		if (Bounds.IsUnderLocation(ScreenPosition))
		{
			UE_LOG(LogTemp, Log,
				TEXT("[WHItemDropUI] Inside inventory area."));
			return false;
		}
	}

	if (bEquipmentWindowIsOpen)
	{
		const FGeometry& Bounds =
			EquipmentDropBlockArea->GetCachedGeometry();

		const FVector2D Size = Bounds.GetLocalSize();

		if (Size.X <= 0.0f || Size.Y <= 0.0f)
		{
			return false;
		}

		if (Bounds.IsUnderLocation(ScreenPosition))
		{
			UE_LOG(LogTemp, Log,
				TEXT("[WHItemDropUI] Inside equipment area."));
			return false;
		}
	}

	return true;
}

void UWHInventoryScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();

	OnWindowStateChanged.AddUniqueDynamic(
		this,
		&ThisClass::HandleWindowStateChanged);

	// 초기 상태에도 적용합니다.
	HandleWindowStateChanged(
		IsInventoryWindowOpen(),
		IsEquipmentWindowOpen());
}

void UWHInventoryScreenWidget::NativeDestruct()
{
	OnWindowStateChanged.RemoveDynamic(
		this,
		&ThisClass::HandleWindowStateChanged);

	Super::NativeDestruct();
}

void UWHInventoryScreenWidget::HandleWindowStateChanged(
	bool bInInventoryOpen,
	bool bInEquipmentOpen)
{
	if (InventoryDropBlockArea)
	{
		InventoryDropBlockArea->SetVisibility(
			bInInventoryOpen
			? ESlateVisibility::Visible
			: ESlateVisibility::Collapsed);
	}

	if (EquipmentDropBlockArea)
	{
		EquipmentDropBlockArea->SetVisibility(
			bInEquipmentOpen
			? ESlateVisibility::Visible
			: ESlateVisibility::Collapsed);
	}
}