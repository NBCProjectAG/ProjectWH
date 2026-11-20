#include "WHFloorLoadingWidget.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Slate/WidgetTransform.h"
#include "WH/Core/Loading/WHLoadingSubsystem.h"
#include "WH/PCG/WHDungeonSettings.h"
#include "WH/UI/Core/WHUISettings.h"
#include "Misc/PackageName.h"

namespace
{
	/** 이동 목적지(레벨 이름·경로·접속 주소, ?옵션 포함 가능)의 맵 카드. 맵 단축 이름으로 찾는다 */
	const FWHLevelLoadingCardStruct* FindLevelLoadingCard(const FString& Destination)
	{
		FString MapPath;
		if (!Destination.Split(TEXT("?"), &MapPath, nullptr))
		{
			MapPath = Destination;
		}
		const FString MapName = FPackageName::GetShortName(MapPath);
		for (const TPair<TSoftObjectPtr<UWorld>, FWHLevelLoadingCardStruct>& Entry : GetDefault<UWHUISettings>()->LevelLoadingCards)
		{
			if (FPackageName::GetShortName(Entry.Key.ToSoftObjectPath().GetLongPackageName()) == MapName)
			{
				return &Entry.Value;
			}
		}
		return nullptr;
	}
}

DEFINE_LOG_CATEGORY_STATIC(LogWHFloorLoading, Log, All);

namespace
{
	// 시안(CSS) 기준 타이밍
	constexpr float IntroDuration = 2.8f;
	constexpr float OutroDuration = 0.6f;
	constexpr float BackgroundFadeDuration = 0.3f;

	constexpr float GemFullScale = 1.35f;
	constexpr float TitleStartSpacing = 220.f;
	constexpr float TitleEndSpacing = 40.f;
	constexpr float RegionStartSpacing = 850.f;
	constexpr float RegionEndSpacing = 450.f;
	constexpr float TitleStartOffsetY = 15.f;
	constexpr float LoreStartOffsetY = 6.f;
	constexpr float LoaderRingPeriod = 4.f;
	constexpr float LoaderDotPeriod = 2.f;
	constexpr float LoaderDotMinOpacity = 0.25f;

	/** 한 프레임에 연출이 진행되는 최대 시간 (이보다 긴 히치는 연출이 잠깐 멈췄다 이어진다) */
	constexpr float MaxAnimFrameDelta = 0.1f;

	/** CSS cubic-bezier(x1, y1, x2, y2): 진행도 x에 대한 y */
	float CubicBezier(float X, float X1, float Y1, float X2, float Y2)
	{
		X = FMath::Clamp(X, 0.f, 1.f);
		auto Sample = [](float T, float A, float B)
		{
			const float U = 1.f - T;
			return 3.f * U * U * T * A + 3.f * U * T * T * B + T * T * T;
		};

		// 곡선의 x가 X가 되는 t를 이분법으로 찾는다
		float Low = 0.f;
		float High = 1.f;
		float T = X;
		for (int32 Iteration = 0; Iteration < 24; ++Iteration)
		{
			T = (Low + High) * 0.5f;
			if (Sample(T, X1, X2) < X)
			{
				Low = T;
			}
			else
			{
				High = T;
			}
		}
		return Sample(T, Y1, Y2);
	}

	float Range(double Time, float Start, float End)
	{
		return FMath::Clamp(static_cast<float>((Time - Start) / (End - Start)), 0.f, 1.f);
	}

	float GemEase(float X)		{ return CubicBezier(X, 0.2f, 0.7f, 0.2f, 1.f); }
	float LineEase(float X)		{ return CubicBezier(X, 0.7f, 0.f, 0.2f, 1.f); }
	float TitleEase(float X)	{ return CubicBezier(X, 0.2f, 0.6f, 0.2f, 1.f); }
	float RegionEase(float X)	{ return CubicBezier(X, 0.15f, 0.6f, 0.2f, 1.f); }
	float EaseOut(float X)		{ return CubicBezier(X, 0.f, 0.f, 0.58f, 1.f); }
	float EaseInOut(float X)	{ return CubicBezier(X, 0.42f, 0.f, 0.58f, 1.f); }
	float RingEase(float X)		{ return CubicBezier(X, 0.6f, 0.f, 0.4f, 1.f); }
	/** 퇴장은 모든 요소가 같은 이징을 쓴다 (따로 사라져 보이지 않게) */
	float OutroEase(float X)	{ return CubicBezier(X, 0.4f, 0.f, 1.f, 1.f); }

	void SetOpacity(UWidget* Widget, float Opacity)
	{
		if (Widget)
		{
			Widget->SetRenderOpacity(Opacity);
		}
	}

	/** 회전 45도는 스케일 중에도 유지한다 */
	void SetGemTransform(UWidget* Widget, float Scale)
	{
		if (Widget)
		{
			Widget->SetRenderTransform(FWidgetTransform(FVector2D::ZeroVector, FVector2D(Scale, Scale), FVector2D::ZeroVector, 45.f));
		}
	}
}

void UWHFloorLoadingWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// WBP에서 이름이 틀렸거나 빠진 위젯을 바로 알 수 있게
	const TPair<const TCHAR*, const UWidget*> Required[] = {
		{ TEXT("Background"), Background }, { TEXT("TitleText"), TitleText }, { TEXT("LineLeft"), LineLeft }, { TEXT("Gem"), Gem },
		{ TEXT("LineRight"), LineRight }, { TEXT("RegionText"), RegionText }, { TEXT("LoreText"), LoreText },
		{ TEXT("LoaderRing"), LoaderRing }, { TEXT("LoaderDot"), LoaderDot } };
	for (const TPair<const TCHAR*, const UWidget*>& Entry : Required)
	{
		if (!Entry.Value)
		{
			UE_LOG(LogWHFloorLoading, Warning, TEXT("[%s] BindWidget '%s' is missing in the widget blueprint."), *GetName(), Entry.Key);
		}
	}
}

void UWHFloorLoadingWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 선은 마름모에서 바깥으로 뻗는다
	if (LineLeft)
	{
		LineLeft->SetRenderTransformPivot(FVector2D(1.f, 0.5f));
	}
	if (LineRight)
	{
		LineRight->SetRenderTransformPivot(FVector2D(0.f, 0.5f));
	}

	// 재생 전에 잠깐이라도 요소가 보이지 않게 시작값으로 맞춰 둔다. 배경은 처음부터 불투명.
	SetOpacity(Background, 1.f);
	ApplyIntro(0.0);
	ApplyLoader(0.0, 1.f);
}

void UWHFloorLoadingWidget::PlayIntro(int32 FloorIndex, const FText& RegionName, const FText& Lore)
{
	UE_LOG(LogWHFloorLoading, Log, TEXT("[%s] PlayIntro: floor %d, region '%s'"), *GetName(), FloorIndex, *RegionName.ToString());
	PlayCardIntro(FText::Format(NSLOCTEXT("WHFloorLoading", "Floor", "{0}층"), FloorIndex), RegionName, Lore);
}

void UWHFloorLoadingWidget::PlayCardIntro(const FText& Title, const FText& Subtitle, const FText& Lore)
{
	if (TitleText)
	{
		TitleText->SetText(Title);
	}
	if (RegionText)
	{
		RegionText->SetText(Subtitle);
	}
	bHasLore = !Lore.IsEmpty();
	if (LoreText)
	{
		LoreText->SetText(Lore);
	}

	Phase = EPhase::Intro;
	bOutroRequested = false;
	bLoaderOnly = false;
	IntroStartTime = FPlatformTime::Seconds();
	AnimTime = 0.0;
	SetOpacity(Background, 1.f);
	ApplyIntro(0.0);
}

void UWHFloorLoadingWidget::RequestOutro()
{
	const double Now = FPlatformTime::Seconds();
	const double Elapsed = Now - IntroStartTime;
	if (Phase == EPhase::Idle || Phase == EPhase::Outro || Phase == EPhase::Done)
	{
		UE_LOG(LogWHFloorLoading, Warning, TEXT("[%s] RequestOutro ignored (phase %d, elapsed %.2fs)"), *GetName(), static_cast<int32>(Phase), Elapsed);
		return;
	}

	bOutroRequested = true;
	OutroRequestTime = Now;
	if (Phase == EPhase::Hold)
	{
		UE_LOG(LogWHFloorLoading, Log, TEXT("[%s] RequestOutro: elapsed %.2fs, intro finished -> starting outro now"), *GetName(), Elapsed);
		StartOutro(Now);
	}
	else
	{
		UE_LOG(LogWHFloorLoading, Log, TEXT("[%s] RequestOutro: elapsed %.2fs, intro still playing -> reserved"), *GetName(), Elapsed);
	}
}

void UWHFloorLoadingWidget::StartOutro(double Now)
{
	OutroStartTime = Now;
	OutroStartAnimTime = AnimTime;
	Phase = EPhase::Outro;
	UE_LOG(LogWHFloorLoading, Log, TEXT("[%s] Outro started: waited %.2fs after the loading-complete signal"), *GetName(), Now - OutroRequestTime);
	OnOutroStarted.Broadcast();
}

void UWHFloorLoadingWidget::SetLoadingText_Implementation(const FText& LoadingText)
{
	// 플러그인은 상태가 바뀔 때마다 부른다 — 처음 한 번에만 재생을 시작한다
	if (Phase != EPhase::Idle)
	{
		return;
	}

	UGameInstance* GameInstance = GetGameInstance();
	UWHLoadingSubsystem* Loading = GameInstance ? GameInstance->GetSubsystem<UWHLoadingSubsystem>() : nullptr;
	if (Loading)
	{
		Loading->SetLevelLoadingCard(this);
	}

	if (Loading && Loading->IsRunStartTransition())
	{
		FText RegionName;
		FText Lore;
		if (!GetDefault<UWHDungeonSettings>()->GetFirstRegionText(RegionName, Lore))
		{
			UE_LOG(LogWHFloorLoading, Warning, TEXT("[%s] First region text not found (Project Settings > WH Dungeon > DungeonConfig)"), *GetName());
		}
		UE_LOG(LogWHFloorLoading, Log, TEXT("[%s] Shown as the level loading screen for a run start -> floor 1 card"), *GetName());
		PlayIntro(1, RegionName, Lore);
	}
	else if (const FWHLevelLoadingCardStruct* Card = Loading ? FindLevelLoadingCard(Loading->GetCurrentDestination()) : nullptr)
	{
		UE_LOG(LogWHFloorLoading, Log, TEXT("[%s] Shown as the level loading screen for '%s' -> map card"), *GetName(), *Loading->GetCurrentDestination());
		PlayCardIntro(Card->Title, Card->Subtitle, Card->Lore);
	}
	else
	{
		UE_LOG(LogWHFloorLoading, Log, TEXT("[%s] Shown as the level loading screen -> loader only"), *GetName());
		PlayIntro(0, FText::GetEmpty(), FText::GetEmpty());
		bLoaderOnly = true;
		HideCardElements();
	}
}

void UWHFloorLoadingWidget::HideCardElements()
{
	for (UWidget* Widget : { static_cast<UWidget*>(TitleText.Get()), static_cast<UWidget*>(LineLeft.Get()), static_cast<UWidget*>(Gem.Get()),
		static_cast<UWidget*>(LineRight.Get()), static_cast<UWidget*>(RegionText.Get()), static_cast<UWidget*>(LoreText.Get()) })
	{
		SetOpacity(Widget, 0.f);
	}
}

void UWHFloorLoadingWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (Phase == EPhase::Idle || Phase == EPhase::Done)
	{
		return;
	}

	AnimTime += FMath::Min(InDeltaTime, MaxAnimFrameDelta);
	const double Now = FPlatformTime::Seconds();
	const double Time = AnimTime;

	if (Phase == EPhase::Intro)
	{
		ApplyIntro(Time);
		ApplyLoader(Time, 1.f);
		if (Time >= IntroDuration)
		{
			Phase = EPhase::Hold;
			UE_LOG(LogWHFloorLoading, Log, TEXT("[%s] Intro finished: actual elapsed %.3fs, anim %.3fs (design %.1fs)"), *GetName(), Now - IntroStartTime, Time, IntroDuration);
			// 시안과 크기가 맞는지 확인용 (위젯 로컬 크기, 단위 = UMG 유닛)
			auto LogSize = [this](const TCHAR* Name, const UWidget* Widget)
			{
				if (Widget)
				{
					const FVector2D Size = Widget->GetCachedGeometry().GetLocalSize();
					UE_LOG(LogWHFloorLoading, Log, TEXT("[%s] size %s = %.1f x %.1f, render opacity %.2f"), *GetName(), Name, Size.X, Size.Y, Widget->GetRenderOpacity());
				}
			};
			LogSize(TEXT("LineLeft"), LineLeft);
			LogSize(TEXT("Gem"), Gem);
			LogSize(TEXT("LineRight"), LineRight);
			LogSize(TEXT("LoaderRing"), LoaderRing);
			LogSize(TEXT("LoaderDot"), LoaderDot);
			if (bOutroRequested)
			{
				StartOutro(Now);
			}
		}
	}
	else if (Phase == EPhase::Hold)
	{
		ApplyLoader(Time, 1.f);
	}

	if (Phase == EPhase::Outro)
	{
		const double OutroTime = AnimTime - OutroStartAnimTime;
		ApplyIntro(IntroDuration);
		ApplyOutro(OutroTime);
		ApplyLoader(Time, 1.f - OutroEase(Range(OutroTime, 0.f, OutroDuration)));
		if (OutroTime >= OutroDuration + BackgroundFadeDuration)
		{
			Phase = EPhase::Done;
			UE_LOG(LogWHFloorLoading, Log, TEXT("[%s] Outro finished: broadcasting OnOutroFinished"), *GetName());
			OnOutroFinished.Broadcast();
		}
	}
}

void UWHFloorLoadingWidget::SetLetterSpacing(UTextBlock* Text, float Spacing, float OffsetY, float Opacity)
{
	if (!Text)
	{
		return;
	}

	// 폰트를 다시 넣으면 텍스트 레이아웃이 무효화되므로 자간이 바뀔 때만
	FSlateFontInfo Font = Text->GetFont();
	const int32 NewSpacing = FMath::RoundToInt(Spacing);
	if (Font.LetterSpacing != NewSpacing)
	{
		Font.LetterSpacing = NewSpacing;
		Text->SetFont(Font);
	}

	// 글자 사이 간격이 마지막 글자 뒤에도 붙어서 글자가 왼쪽으로 쏠린다 — 간격의 절반만큼 되돌려 중앙을 유지한다
	const float SpacingPixels = Spacing / 1000.f * Font.Size * (96.f / 72.f);
	Text->SetRenderTranslation(FVector2D(SpacingPixels * 0.5f, OffsetY));
	Text->SetRenderOpacity(Opacity);
}

void UWHFloorLoadingWidget::ApplyIntro(double Time)
{
	// 마름모: 0.2~0.6초에 나타나며 1.35배까지, 0.6~0.8초에 1.0으로
	const float GemAppear = GemEase(Range(Time, 0.2f, 0.6f));
	const float GemSettle = GemEase(Range(Time, 0.6f, 0.8f));
	SetOpacity(Gem, GemAppear);
	SetGemTransform(Gem, Time < 0.6 ? GemAppear * GemFullScale : FMath::Lerp(GemFullScale, 1.f, GemSettle));

	// 선: 0.5~1.3초에 가로로 뻗고, 투명도는 0.5~0.56초에 먼저 켠다
	const float LineScale = LineEase(Range(Time, 0.5f, 1.3f));
	const float LineOpacity = Range(Time, 0.5f, 0.56f);
	for (UImage* Line : { LineLeft.Get(), LineRight.Get() })
	{
		if (Line)
		{
			Line->SetRenderScale(FVector2D(LineScale, 1.f));
			Line->SetRenderOpacity(LineOpacity);
		}
	}

	// 1층: 0.8~1.8초
	const float TitleProgress = TitleEase(Range(Time, 0.8f, 1.8f));
	SetLetterSpacing(TitleText, FMath::Lerp(TitleStartSpacing, TitleEndSpacing, TitleProgress), (1.f - TitleProgress) * TitleStartOffsetY, TitleProgress);

	// 지역명: 1.1~2.3초
	const float RegionProgress = RegionEase(Range(Time, 1.1f, 2.3f));
	SetLetterSpacing(RegionText, FMath::Lerp(RegionStartSpacing, RegionEndSpacing, RegionProgress), 0.f, RegionProgress);

	// 로어: 1.8~2.8초. 문구가 없으면 계속 숨긴다
	if (LoreText)
	{
		const float LoreProgress = EaseOut(Range(Time, 1.8f, 2.8f));
		LoreText->SetRenderTranslation(FVector2D(0.f, (1.f - LoreProgress) * LoreStartOffsetY));
		LoreText->SetRenderOpacity(bHasLore ? LoreProgress : 0.f);
	}

	if (bLoaderOnly)
	{
		HideCardElements();
	}
}

void UWHFloorLoadingWidget::ApplyOutro(double OutroTime)
{
	// 모든 요소가 같은 시점에 시작해 같은 이징으로 끝난다
	const float Remaining = 1.f - OutroEase(Range(OutroTime, 0.f, OutroDuration));

	SetOpacity(Gem, Remaining);
	SetGemTransform(Gem, Remaining);
	for (UImage* Line : { LineLeft.Get(), LineRight.Get() })
	{
		if (Line)
		{
			Line->SetRenderScale(FVector2D(Remaining, 1.f));	// 피벗이 마름모 쪽이라 말려 들어간다
			Line->SetRenderOpacity(Remaining);
		}
	}
	SetOpacity(TitleText, Remaining);
	SetOpacity(RegionText, Remaining);
	SetOpacity(LoreText, bHasLore ? Remaining : 0.f);

	// 배경은 연출이 끝난 뒤 0.3초 동안 걷혀서 게임 화면이 드러난다
	SetOpacity(Background, 1.f - EaseOut(Range(OutroTime, OutroDuration, OutroDuration + BackgroundFadeDuration)));

	if (bLoaderOnly)
	{
		HideCardElements();
	}
}

void UWHFloorLoadingWidget::ApplyLoader(double Time, float Fade)
{
	if (LoaderRing)
	{
		const float Phase01 = FMath::Fmod(static_cast<float>(Time), LoaderRingPeriod) / LoaderRingPeriod;
		LoaderRing->SetRenderTransformAngle(45.f + 360.f * RingEase(Phase01));
		LoaderRing->SetRenderOpacity(Fade);
	}
	if (LoaderDot)
	{
		const float Phase01 = FMath::Fmod(static_cast<float>(Time), LoaderDotPeriod) / LoaderDotPeriod;
		const float Triangle = Phase01 < 0.5f ? Phase01 * 2.f : (1.f - Phase01) * 2.f;
		LoaderDot->SetRenderOpacity(FMath::Lerp(LoaderDotMinOpacity, 1.f, EaseInOut(Triangle)) * Fade);
	}
}
