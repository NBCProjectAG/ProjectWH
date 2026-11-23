#include "WHPortalRoomIconComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Connectors/DungeonPortal.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/PCG/WHFloorMapComponent.h"
#include "WH/UI/Core/WHUISettings.h"

void UWHPortalRoomIconWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		IconImage = WidgetTree->ConstructWidget<UImage>();
		WidgetTree->RootWidget = IconImage;
	}
}

void UWHPortalRoomIconWidget::SetIcon(UTexture2D* Icon, const FLinearColor& Color, const FVector2D& Size)
{
	if (!IconImage)
	{
		return;
	}
	IconImage->SetBrushFromTexture(Icon);
	FSlateBrush Brush = IconImage->GetBrush();
	Brush.ImageSize = Size;
	IconImage->SetBrush(Brush);
	IconImage->SetDesiredSizeOverride(Size);
	IconImage->SetColorAndOpacity(Color);
	IconImage->SetVisibility(Icon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

UWHPortalRoomIconComponent::UWHPortalRoomIconComponent()
{
	SetWidgetSpace(EWidgetSpace::Screen);
	SetWidgetClass(UWHPortalRoomIconWidget::StaticClass());
	SetDrawAtDesiredSize(true);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
}

void UWHPortalRoomIconComponent::BeginPlay()
{
	Super::BeginPlay();

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	MapUpdatedListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
		WHMessageTags::Map_Updated, this, &UWHPortalRoomIconComponent::HandleMapUpdated);
	Refresh();
}

void UWHPortalRoomIconComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (MapUpdatedListener.IsValid())
	{
		UGameplayMessageSubsystem::Get(this).UnregisterListener(MapUpdatedListener);
	}
	Super::EndPlay(EndPlayReason);
}

void UWHPortalRoomIconComponent::HandleMapUpdated(FGameplayTag Channel, const FWHFloorMapUpdatedMessageStruct& Message)
{
	Refresh();
}

void UWHPortalRoomIconComponent::Refresh()
{
	const ADungeonPortal* Portal = Cast<ADungeonPortal>(GetOwner());
	const AWHGameState* GS = GetWorld() ? GetWorld()->GetGameState<AWHGameState>() : nullptr;
	const UWHFloorMapComponent* FloorMap = GS ? GS->GetFloorMapComponent() : nullptr;
	UWHPortalRoomIconWidget* IconWidget = Cast<UWHPortalRoomIconWidget>(GetWidget());
	if (!Portal || !FloorMap || !IconWidget)
	{
		return;
	}

	const TArray<FWHFloorMapNodeStruct>& Nodes = FloorMap->GetNodes();
	if (!Nodes.IsValidIndex(Portal->TargetNodeId))
	{
		IconWidget->SetIcon(nullptr, FLinearColor::White, FVector2D::ZeroVector);
		return;
	}

	const FWHFloorMapSettingsStruct& Map = GetDefault<UWHUISettings>()->FloorMap;
	LoadedIcon = Map.GetRoomDisplay(&Nodes[Portal->TargetNodeId]).Icon.LoadSynchronous();
	IconWidget->SetIcon(LoadedIcon, Map.PortalIconColor, Map.PortalIconSize);
}
