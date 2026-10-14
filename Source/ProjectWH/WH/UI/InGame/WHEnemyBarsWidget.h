#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "WHEnemyBarsWidget.generated.h"

class AWHMonsterCharacterBase;
class UCanvasPanel;
class UHorizontalBox;
class UProgressBar;
class UTextBlock;
class UTexture2D;

/** 몬스터 한 마리의 체력바 (화면에 그려 둔 위젯 + 변화 추적) */
struct FWHEnemyBarStruct
{
	UWidget* Root = nullptr;
	UProgressBar* HealthBar = nullptr;
	UProgressBar* TrailBar = nullptr;
	UHorizontalBox* DebuffBox = nullptr;
	TArray<UWidget*> DebuffSlots;
	TArray<UTextBlock*> DebuffCounts;

	float LastHealth = -1.0f;
	int32 LastDebuffTotal = 0;
	float TrailPercent = 1.0f;
	double LastChangeTime = -1000.0;
};

/**
 * 적 머리 위 체력바 + 디버프 스택. 몬스터마다 WidgetComponent를 붙이지 않고,
 * 화면 한 장(이 위젯)이 맞은 몬스터 머리 위치에 바를 모아 그린다.
 * - 맞은 뒤 몇 초간, 또는 디버프가 남아 있는 동안만 보인다.
 * - 체력은 몬스터 AttributeSet(모두에게 복제), 디버프는 복제되는 태그 개수를 읽는다.
 * - 표시할 디버프와 아이콘은 프로젝트 설정 → WH UI → EnemyDebuffIcons.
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
	FWHEnemyBarStruct& FindOrAddBar(AWHMonsterCharacterBase* Monster);
	FWHEnemyBarStruct MakeBar();

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> Canvas;

	/** EnemyDebuffIcons 순서 그대로 */
	TArray<FGameplayTag> DebuffTags;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> DebuffIcons;

	TMap<TWeakObjectPtr<AWHMonsterCharacterBase>, FWHEnemyBarStruct> Bars;

	/** 죽거나 사라진 몬스터의 바 (재사용) */
	TArray<FWHEnemyBarStruct> FreeBars;
};
