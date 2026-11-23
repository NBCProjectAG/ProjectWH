#include "WHCartHealthWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"

void UWHCartHealthWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!WidgetTree->RootWidget)
	{
		UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>();
		WidgetTree->RootWidget = Root;

		HealthText = WidgetTree->ConstructWidget<UTextBlock>();
		HealthText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		HealthText->SetJustification(ETextJustify::Center);
		Root->AddChildToVerticalBox(HealthText);

		UBorder* Frame = WidgetTree->ConstructWidget<UBorder>();
		Frame->SetBrushColor(FLinearColor(0.04f, 0.03f, 0.02f, 0.9f));
		Frame->SetPadding(FMargin(2.f));
		Root->AddChildToVerticalBox(Frame);

		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
		Size->SetWidthOverride(190.f);
		Size->SetHeightOverride(15.f);
		Frame->AddChild(Size);

		HealthBar = WidgetTree->ConstructWidget<UProgressBar>();
		HealthBar->SetFillColorAndOpacity(FLinearColor(0.8f, 0.16f, 0.08f));
		Size->AddChild(HealthBar);
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
	SetHealth(CachedHealth, CachedMaxHealth);
}

void UWHCartHealthWidget::SetHealth(float CurrentHealth, float MaxHealth)
{
	CachedMaxHealth = FMath::Max(1.f, MaxHealth);
	CachedHealth = FMath::Clamp(CurrentHealth, 0.f, CachedMaxHealth);
	if (HealthBar) HealthBar->SetPercent(CachedHealth / CachedMaxHealth);
	if (HealthText)
		HealthText->SetText(FText::Format(NSLOCTEXT("WHCart", "HealthLabel", "수레 {0} / {1}"),
			FText::AsNumber(FMath::CeilToInt(CachedHealth)), FText::AsNumber(FMath::CeilToInt(CachedMaxHealth))));
}
