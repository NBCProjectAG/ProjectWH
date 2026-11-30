#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHEnemyBarsWidget.generated.h"

class APlayerController;
class UCanvasPanel;
class UProgressBar;
class UWHStatusEffectComponent;
class UWHStatusEffectRowWidget;

/** 몬스터 한 마리의 체력바 (화면에 그려 둔 위젯 + 변화 추적) */
struct FWHEnemyBarStruct
{
	UWidget* Root = nullptr;
	UProgressBar* HealthBar = nullptr;
	UProgressBar* TrailBar = nullptr;
	UWHStatusEffectRowWidget* StatusRow = nullptr;

	float LastHealth = -1.0f;
	int32 LastStatusVersion = -1;
	int32 DebuffTotal = 0;
	float TrailPercent = 1.0f;
	double LastChangeTime = -1000.0;
};

/**
 * 적 머리 위 체력바 + 버프·디버프 아이콘. 몬스터마다 WidgetComponent를 붙이지 않고,
 * 화면 한 장(이 위젯)이 맞은 몬스터 머리 위치에 바를 모아 그린다.
 * - 맞은 뒤 몇 초간, 또는 디버프가 남아 있는 동안만 보인다.
 * - 체력은 몬스터 AttributeSet(모두에게 복제), 아이콘은 몬스터의 UWHStatusEffectComponent(모두에게 복제)를 읽는다.
 * - 파괴 가능한 오브젝트(AWHBreakableProp)도 복제된 CurrentHealth로 같은 바를 그린다 (메시 위쪽).
 * 위젯 트리는 C++에서 만든다 (WBP 없음). UI 매니저가 HUD와 같이 띄운다.
 */
UCLASS()
class PROJECTWH_API UWHEnemyBarsWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	FWHEnemyBarStruct& FindOrAddBar(AActor* Target);
	FWHEnemyBarStruct MakeBar();

	/** 대상 하나의 바 갱신. TopLocation은 바 아래쪽이 붙을 월드 위치(오프셋 포함). */
	void UpdateBar(AActor* Target, float Health, float MaxHealth, bool bDead, const FVector& TopLocation,
		const UWHStatusEffectComponent* Status, APlayerController* PC, const FVector& CameraLocation,
		double Now, float DeltaTime);

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> Canvas;

	TMap<TWeakObjectPtr<AActor>, FWHEnemyBarStruct> Bars;

	/** 죽거나 사라진 몬스터의 바 (재사용) */
	TArray<FWHEnemyBarStruct> FreeBars;
};
