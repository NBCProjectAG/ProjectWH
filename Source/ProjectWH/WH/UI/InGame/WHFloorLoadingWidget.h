#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ITransitionScreenWidget.h"
#include "WHFloorLoadingWidget.generated.h"

class UImage;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHOnFloorLoadingOutroFinished);
DECLARE_MULTICAST_DELEGATE(FWHOnFloorLoadingOutroStarted);

/**
 * 층 이동 로딩화면. 같은 맵에서 던전만 다시 만드는 동안 월드 위를 덮는다.
 * 애니메이션은 WBP 트랙이 아니라 여기서 경과 시간으로 계산한다 (WBP는 배치와 이름만).
 *
 * 흐름: PlayIntro (등장 2.8초) → 유지 → RequestOutro (등장이 끝났어야 시작) → 퇴장 0.6초 + 배경 0.3초 → OnOutroFinished
 * 위젯 제거와 입력 복구는 부른 쪽(UI 매니저) 몫이다.
 *
 * 레벨 로딩화면(AsyncTransitionScreen 플러그인의 DefaultWidgetClass)으로도 쓸 수 있다. 플러그인이 띄우면
 * 스스로 재생을 시작하고(런 시작이면 1층 카드, 그 외 이동은 로딩 표시만), 걷는 시점은 UWHLoadingSubsystem이 맞춘다.
 */
UCLASS(Abstract)
class PROJECTWH_API UWHFloorLoadingWidget : public UUserWidget, public ITransitionScreenWidget
{
	GENERATED_BODY()

public:
	/** 텍스트를 넣고 t=0부터 재생. Lore가 비어 있으면 로어 문구는 안 보인다 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void PlayIntro(int32 FloorIndex, const FText& RegionName, const FText& Lore);

	/** PlayIntro와 같은 연출에 제목을 직접 넣는다 (맵 이동 카드: 튜토리얼, 허브 ...) */
	void PlayCardIntro(const FText& Title, const FText& Subtitle, const FText& Lore);

	/** 로딩 완료 신호. 등장이 끝나기 전이면 예약만 하고 끝나는 즉시 퇴장을 시작한다 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void RequestOutro();

	/** 재생 중(등장/유지)이라 RequestOutro를 받으면 언젠가 OnOutroStarted가 온다 */
	bool IsWaitingForOutro() const { return Phase == EPhase::Intro || Phase == EPhase::Hold; }

	/** 퇴장이 끝났다 (배경까지 사라진 뒤) */
	UPROPERTY(BlueprintAssignable, Category = "WH|UI")
	FWHOnFloorLoadingOutroFinished OnOutroFinished;

	/** 퇴장을 시작했다 (등장이 끝나고 RequestOutro까지 받은 시점) */
	FWHOnFloorLoadingOutroStarted OnOutroStarted;

	// ITransitionScreenWidget — 플러그인이 레벨 로딩화면으로 띄웠을 때 상태가 바뀔 때마다 부른다
	virtual void SetProgress_Implementation(float Progress) override {}
	virtual void SetLoadingText_Implementation(const FText& LoadingText) override;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Background;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> LineLeft;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Gem;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> LineRight;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RegionText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LoreText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> LoaderRing;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> LoaderDot;

private:
	enum class EPhase : uint8 { Idle, Intro, Hold, Outro, Done };

	void ApplyIntro(double Time);
	void ApplyOutro(double OutroTime);
	void ApplyLoader(double Time, float Fade);
	void SetLetterSpacing(UTextBlock* Text, float Spacing, float OffsetY, float Opacity);
	void StartOutro(double Now);

	/** 텍스트/마름모/선을 숨기고 배경과 로딩 표시만 (런이 아닌 레벨 이동) */
	void HideCardElements();

	EPhase Phase = EPhase::Idle;
	bool bOutroRequested = false;
	bool bHasLore = false;
	bool bLoaderOnly = false;
	double IntroStartTime = 0.0;
	double OutroRequestTime = 0.0;
	double OutroStartTime = 0.0;

	/** 연출 시간. 층 생성 히치로 프레임이 길어져도 연출을 건너뛰지 않게 프레임 델타를 잘라서 쌓는다 (위 *Time들은 로그용 실제 시각) */
	double AnimTime = 0.0;
	double OutroStartAnimTime = 0.0;
};
