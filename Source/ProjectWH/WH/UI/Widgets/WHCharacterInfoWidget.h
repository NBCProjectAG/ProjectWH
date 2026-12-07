#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
#include "WH/UI/Widgets/WHWindowWidget.h"
#include "WHCharacterInfoWidget.generated.h"

class UAbilitySystemComponent;
class UImage;
class UPanelWidget;
class UTextBlock;
class UVerticalBox;
class UWidget;
class UWrapBox;
struct FWHCharacterInfoSettingsStruct;

/**
 * U 캐릭터 정보 창. 왼쪽: 직업(아이콘·이름)과 능력치, 오른쪽: 이번 등반 (진행 시간·처치·입힌 피해, 고른 증강, 유물).
 * 런 밖(허브·튜토리얼)에선 이번 등반 열을 숨긴다. 유물 보관함처럼 Menu 레이어로 띄우고 게임은 멈추지 않는다.
 * 능력치는 ASC 값이 바뀔 때마다 다시 쓴다. 글꼴·색·크기·여닫는 입력은 WH UI 설정 Character Info.
 * 유물 보관함과 같은 창(UWHWindowWidget): 제목줄을 끌면 옮겨지고 그 자리는 로컬 설정에 남는다.
 */
UCLASS()
class PROJECTWH_API UWHCharacterInfoWidget : public UWHWindowWidget
{
	GENERATED_BODY()

public:
	/** 열려 있으면 닫고, 아니면 연다 */
	static void Toggle(APlayerController* PC);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual const UInputAction* GetToggleAction() const override;

private:
	void BuildLayout();
	UPanelWidget* AddSection(UVerticalBox* Column, const FText& Label, TObjectPtr<UTextBlock>* OutLabel = nullptr);
	UTextBlock* AddStatRow(UVerticalBox* List, const FText& Name);
	UTextBlock* MakeText(const FSlateFontInfo& Font, const FLinearColor& Color);

	void RefreshCharacter();
	void RefreshStats();
	void RefreshRun();
	void HandleAttributeChanged(const FOnAttributeChangeData& Data);

	const FWHCharacterInfoSettingsStruct& GetSettings() const;

	/** 값이 바뀌면 능력치를 다시 쓰려고 구독한 ASC와 속성들 */
	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
	TArray<TPair<FGameplayAttribute, FDelegateHandle>> AttributeHandles;

	UPROPERTY(Transient)
	TObjectPtr<UImage> JobIcon;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> JobText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> HealthText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> AttackPowerText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DefenseText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> AttackSpeedText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CriticalChanceText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CriticalDamageText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CooldownReductionText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DamageReductionText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> MoveSpeedText;

	/** 오른쪽 이번 등반 열 (런 밖에선 숨김) */
	UPROPERTY(Transient)
	TObjectPtr<UWidget> RunColumn;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PlayTimeText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> KillsText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DamageText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> AugmentLabel;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> AugmentList;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> RelicLabel;

	UPROPERTY(Transient)
	TObjectPtr<UWrapBox> RelicList;
};
