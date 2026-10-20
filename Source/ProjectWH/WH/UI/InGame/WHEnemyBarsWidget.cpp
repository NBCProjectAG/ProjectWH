#include "WHEnemyBarsWidget.h"
#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/AbilitySystem/Component/WHStatusEffectComponent.h"
#include "WH/UI/Core/WHUISettings.h"
#include "WH/UI/Widgets/WHStatusEffectRowWidget.h"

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
}

FWHEnemyBarStruct UWHEnemyBarsWidget::MakeBar()
{
	const FWHEnemyBarSettingsStruct& Style = BarSettings();
	FWHEnemyBarStruct Bar;

	UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>();

	// 버프·디버프 아이콘 줄
	Bar.StatusRow = WidgetTree->ConstructWidget<UWHStatusEffectRowWidget>(UWHStatusEffectRowWidget::StaticClass());
	Root->AddChildToVerticalBox(Bar.StatusRow)->SetHorizontalAlignment(HAlign_Center);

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
	Bar.LastStatusVersion = -1;
	Bar.DebuffTotal = 0;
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

		// 아이콘은 목록이 바뀐 몬스터만 다시 채운다
		bool bDebuffIncreased = false;
		const UWHStatusEffectComponent* Status = Monster->FindComponentByClass<UWHStatusEffectComponent>();
		if (Status && Status->GetChangeVersion() != Bar.LastStatusVersion)
		{
			int32 DebuffTotal = 0;
			for (const FWHStatusEffectStruct& Effect : Status->GetStatusEffects())
			{
				if (Effect.Type == EWHStatusEffectType::Debuff)
				{
					DebuffTotal += FMath::Max(Effect.StackCount, 1);
				}
			}
			bDebuffIncreased = Bar.LastStatusVersion >= 0 && DebuffTotal > Bar.DebuffTotal;
			Bar.DebuffTotal = DebuffTotal;
			Bar.LastStatusVersion = Status->GetChangeVersion();
			Bar.StatusRow->SetEffects(Status->GetStatusEffects());
		}

		// 처음 본 몬스터는 기준값만 잡는다 (스폰되자마자 바가 뜨지 않게)
		if (Bar.LastHealth >= 0.0f && (Health < Bar.LastHealth || bDebuffIncreased))
		{
			Bar.LastChangeTime = Now;
		}
		if (Bar.LastHealth < 0.0f || Health > Bar.LastHealth)
		{
			Bar.TrailPercent = HealthPercent;
		}
		Bar.LastHealth = Health;
		Bar.TrailPercent = FMath::FInterpTo(Bar.TrailPercent, HealthPercent, InDeltaTime, Style.TrailInterpSpeed);

		const bool bRecentlyChanged = Now - Bar.LastChangeTime < Style.ShowSecondsAfterHit;
		const float HalfHeight = Monster->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const FVector HeadLocation = Monster->GetActorLocation() + FVector(0.0f, 0.0f, HalfHeight + Style.HeadOffset);

		FVector2D ScreenPosition = FVector2D::ZeroVector;
		const bool bShow = !Monster->IsDead()
			&& (bRecentlyChanged || Bar.DebuffTotal > 0)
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
