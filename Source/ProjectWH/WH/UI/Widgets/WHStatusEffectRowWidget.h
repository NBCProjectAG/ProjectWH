#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WH/AbilitySystem/Component/WHStatusEffectComponent.h"
#include "WHStatusEffectRowWidget.generated.h"

class UBorder;
class UHorizontalBox;
class UImage;
class UMaterialInstanceDynamic;
class UTextBlock;

/**
 * 체력바 위 버프·디버프 아이콘 줄. 칸 = [버프/디버프 테두리][아이콘][남은 시간 게이지][스택 수].
 * Effects만 넣어 주면 된다 (MVVM: CharacterStatus.StatusEffects → Effects, 적 체력바는 직접 SetEffects).
 * 남은 시간은 게이지 머티리얼이 시작 시각·길이만 받아 혼자 줄어든다 (매 프레임 갱신 없음).
 * 모양은 프로젝트 설정 → WH UI → Status Icons. 위젯 트리는 C++에서 만든다.
 */
UCLASS()
class PROJECTWH_API UWHStatusEffectRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintSetter)
	void SetEffects(const TArray<FWHStatusEffectStruct>& InEffects);

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadWrite, BlueprintSetter = SetEffects, Category = "WH|UI")
	TArray<FWHStatusEffectStruct> Effects;

private:
	struct FWHStatusIconSlotStruct
	{
		UWidget* Root = nullptr;
		UBorder* Frame = nullptr;
		UImage* Icon = nullptr;
		UImage* Timer = nullptr;
		UMaterialInstanceDynamic* TimerMaterial = nullptr;
		UTextBlock* Count = nullptr;
	};

	FWHStatusIconSlotStruct MakeIconSlot();
	void Refresh();

	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> Box;

	/** 불러온 아이콘 (GC 방지) */
	UPROPERTY(Transient)
	TMap<TSoftObjectPtr<UTexture2D>, TObjectPtr<UTexture2D>> LoadedIcons;

	TArray<FWHStatusIconSlotStruct> IconSlots;
};
