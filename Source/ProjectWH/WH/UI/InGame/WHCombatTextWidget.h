#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WH/Combat/WHDamageTypes.h"
#include "WHCombatTextWidget.generated.h"

class UCanvasPanel;
class UTextBlock;
struct FWHCombatTextMessageStruct;

/** 떠 있는 숫자 하나 */
struct FWHCombatTextEntryStruct
{
	UTextBlock* Text = nullptr;
	FVector WorldLocation = FVector::ZeroVector;
	FVector2D ScreenOffset = FVector2D::ZeroVector;
	double StartTime = 0.0;
	bool bCritical = false;
};

/**
 * 머리 위 전투 숫자 (입힌 피해 흰색 / 치명타 노란색 / 받은 피해 빨간색 / 회복 +초록색).
 * 서버가 Client RPC로 보낸 숫자를 Message.Combat.TextShown으로 받아, 맞은 자리 위에 띄우고 위로 흘려보낸다.
 * 위젯 트리는 C++에서 만든다 (WBP 없음). 모양·시간은 WH UI 설정 → Combat Text. UI 매니저가 HUD와 같이 띄운다.
 */
UCLASS()
class PROJECTWH_API UWHCombatTextWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void HandleCombatText(FGameplayTag Channel, const FWHCombatTextMessageStruct& Message);
	void Release(int32 Index);

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> Canvas;

	/** 오래된 것이 앞 */
	TArray<FWHCombatTextEntryStruct> Entries;

	/** 다 뜬 숫자 (재사용) */
	TArray<UTextBlock*> FreeTexts;

	FGameplayMessageListenerHandle Listener;
};
