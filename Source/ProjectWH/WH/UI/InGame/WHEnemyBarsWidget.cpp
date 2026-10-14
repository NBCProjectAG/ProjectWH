#include "WHEnemyBarsWidget.h"
#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/UI/Core/WHUISettings.h"

namespace
{
	const FWHEnemyBarSettingsStruct& BarSettings()
	{
		return GetDefault<UWHUISettings>()->EnemyBars;
	}

	FProgressBarStyle MakeBarStyle(const FLinearColor& Background)
	{
		FProgressBarStyle Style;
		Style.BackgroundImage.TintColor = FSlateColor(Background);
		Style.FillImage.TintColor = FSlateColor(FLinearColor::White);
		Style.MarqueeImage.TintColor = FSlateColor(FLinearColor::Transparent);
		return Style;
	}
}

void UWHEnemyBarsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("EnemyBarsCanvas"));
	WidgetTree->RootWidget = Canvas;
	SetVisibility(ESlateVisibility::HitTestInvisible);

	for (const TPair<FGameplayTag, TSoftObjectPtr<UTexture2D>>& Pair : GetDefault<UWHUISettings>()->EnemyDebuffIcons)
	{
		DebuffTags.Add(Pair.Key);
		DebuffIcons.Add(Pair.Value.LoadSynchronous());
	}
}

FWHEnemyBarStruct UWHEnemyBarsWidget::MakeBar()
{
	const FWHEnemyBarSettingsStruct& Style = BarSettings();
	FWHEnemyBarStruct Bar;

	UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>();

	// 디버프 줄: [아이콘 개수] [아이콘 개수] ...
	Bar.DebuffBox = WidgetTree->ConstructWidget<UHorizontalBox>();
	for (int32 i = 0; i < DebuffTags.Num(); ++i)
	{
		UHorizontalBox* DebuffSlot = WidgetTree->ConstructWidget<UHorizontalBox>();

		UImage* Icon = WidgetTree->ConstructWidget<UImage>();
		Icon->SetBrushFromTexture(DebuffIcons[i]);
		Icon->SetDesiredSizeOverride(FVector2D(Style.DebuffIconSize, Style.DebuffIconSize));
		DebuffSlot->AddChildToHorizontalBox(Icon)->SetVerticalAlignment(VAlign_Center);

		UTextBlock* Count = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Count->GetFont();
		Font.Size = Style.DebuffCountFontSize;
		Font.TypefaceFontName = TEXT("Bold");
		Font.OutlineSettings.OutlineSize = Style.DebuffCountOutlineSize;
		Count->SetFont(Font);
		DebuffSlot->AddChildToHorizontalBox(Count)->SetVerticalAlignment(VAlign_Center);

		UHorizontalBoxSlot* BoxSlot = Bar.DebuffBox->AddChildToHorizontalBox(DebuffSlot);
		BoxSlot->SetPadding(FMargin(0.0f, 0.0f, Style.DebuffSpacing, 0.0f));
		Bar.DebuffSlots.Add(DebuffSlot);
		Bar.DebuffCounts.Add(Count);
	}
	Root->AddChildToVerticalBox(Bar.DebuffBox)->SetHorizontalAlignment(HAlign_Center);

	// 체력바: 금테 안에 [어두운 배경 + 흰 잔상] 위에 빨간 바
	UBorder* Frame = WidgetTree->ConstructWidget<UBorder>();
	Frame->SetBrushColor(Style.FrameColor);
	Frame->SetPadding(FMargin(Style.FrameThickness));

	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(Style.BarSize.X);
	Size->SetHeightOverride(Style.BarSize.Y);

	UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>();
	Bar.TrailBar = WidgetTree->ConstructWidget<UProgressBar>();
	Bar.TrailBar->SetWidgetStyle(MakeBarStyle(Style.BackgroundColor));
	Bar.TrailBar->SetFillColorAndOpacity(Style.TrailColor);
	Bar.HealthBar = WidgetTree->ConstructWidget<UProgressBar>();
	Bar.HealthBar->SetWidgetStyle(MakeBarStyle(FLinearColor::Transparent));
	Bar.HealthBar->SetFillColorAndOpacity(Style.HealthColor);
	for (UProgressBar* ProgressBar : { Bar.TrailBar, Bar.HealthBar })
	{
		UOverlaySlot* OverlaySlot = Overlay->AddChildToOverlay(ProgressBar);
		OverlaySlot->SetHorizontalAlignment(HAlign_Fill);
		OverlaySlot->SetVerticalAlignment(VAlign_Fill);
	}

	Size->AddChild(Overlay);
	Frame->AddChild(Size);
	Root->AddChildToVerticalBox(Frame)->SetHorizontalAlignment(HAlign_Center);

	UCanvasPanelSlot* CanvasSlot = Canvas->AddChildToCanvas(Root);
	CanvasSlot->SetAutoSize(true);
	CanvasSlot->SetAlignment(FVector2D(0.5f, 1.0f));

	Bar.Root = Root;
	return Bar;
}

FWHEnemyBarStruct& UWHEnemyBarsWidget::FindOrAddBar(AWHMonsterCharacterBase* Monster)
{
	if (FWHEnemyBarStruct* Existing = Bars.Find(Monster))
	{
		return *Existing;
	}

	FWHEnemyBarStruct Bar = FreeBars.Num() > 0 ? FreeBars.Pop() : MakeBar();
	Bar.LastHealth = -1.0f;
	Bar.LastDebuffTotal = 0;
	Bar.TrailPercent = 1.0f;
	Bar.LastChangeTime = -1000.0;
	return Bars.Add(Monster, Bar);
}

void UWHEnemyBarsWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	APlayerController* PC = GetOwningPlayer();
	UWorld* World = GetWorld();
	if (!PC || !PC->PlayerCameraManager || !World)
	{
		return;
	}

	const FWHEnemyBarSettingsStruct& Style = BarSettings();
	const double Now = World->GetTimeSeconds();
	const FVector CameraLocation = PC->PlayerCameraManager->GetCameraLocation();

	// 사라진 몬스터의 바는 숨겨서 재사용
	for (auto It = Bars.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid())
		{
			It->Value.Root->SetVisibility(ESlateVisibility::Collapsed);
			FreeBars.Add(It->Value);
			It.RemoveCurrent();
		}
	}

	for (TActorIterator<AWHMonsterCharacterBase> It(World); It; ++It)
	{
		AWHMonsterCharacterBase* Monster = *It;
		UAbilitySystemComponent* ASC = Monster->GetAbilitySystemComponent();
		if (!ASC)
		{
			continue;
		}

		FWHEnemyBarStruct& Bar = FindOrAddBar(Monster);

		const float Health = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute());
		const float MaxHealth = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
		const float HealthPercent = MaxHealth > 0.0f ? FMath::Clamp(Health / MaxHealth, 0.0f, 1.0f) : 0.0f;

		int32 DebuffTotal = 0;
		for (int32 i = 0; i < DebuffTags.Num(); ++i)
		{
			const int32 Count = ASC->GetTagCount(DebuffTags[i]);
			DebuffTotal += Count;
			Bar.DebuffSlots[i]->SetVisibility(Count > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
			if (Count > 0)
			{
				Bar.DebuffCounts[i]->SetText(FText::AsNumber(Count));
			}
		}

		// 처음 본 몬스터는 기준값만 잡는다 (스폰되자마자 바가 뜨지 않게)
		if (Bar.LastHealth >= 0.0f && (Health < Bar.LastHealth || DebuffTotal > Bar.LastDebuffTotal))
		{
			Bar.LastChangeTime = Now;
		}
		if (Bar.LastHealth < 0.0f || Health > Bar.LastHealth)
		{
			Bar.TrailPercent = HealthPercent;
		}
		Bar.LastHealth = Health;
		Bar.LastDebuffTotal = DebuffTotal;
		Bar.TrailPercent = FMath::FInterpTo(Bar.TrailPercent, HealthPercent, InDeltaTime, Style.TrailInterpSpeed);

		const bool bRecentlyChanged = Now - Bar.LastChangeTime < Style.ShowSecondsAfterHit;
		const float HalfHeight = Monster->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const FVector HeadLocation = Monster->GetActorLocation() + FVector(0.0f, 0.0f, HalfHeight + Style.HeadOffset);

		FVector2D ScreenPosition = FVector2D::ZeroVector;
		const bool bShow = !Monster->IsDead()
			&& (bRecentlyChanged || DebuffTotal > 0)
			&& FVector::DistSquared(CameraLocation, HeadLocation) < FMath::Square(Style.MaxDrawDistance)
			&& UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, HeadLocation, ScreenPosition, false);

		Bar.Root->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (!bShow)
		{
			continue;
		}

		Bar.HealthBar->SetPercent(HealthPercent);
		Bar.TrailBar->SetPercent(Bar.TrailPercent);
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Bar.Root->Slot))
		{
			CanvasSlot->SetPosition(ScreenPosition);
		}
	}
}
