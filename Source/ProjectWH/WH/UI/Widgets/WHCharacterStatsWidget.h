#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHCharacterStatsWidget.generated.h"

class APawn;
class UAbilitySystemComponent;
class UTextBlock;
struct FOnAttributeChangeData;

/**
 * 장비창 아래 공격력 / 방어력 표시. 내 폰의 GAS 속성을 그대로 읽는다 (소유자에게만 복제됨).
 * 빙의가 바뀌면 새 폰으로 다시 붙는다.
 */
UCLASS(Abstract)
class PROJECTWH_API UWHCharacterStatsWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> AttackPowerText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DefenseText;

private:
	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	void BindToPawn(APawn* InPawn);
	void UnbindFromPawn();
	void HandleAttributeChanged(const FOnAttributeChangeData& Data);
	void RefreshTexts();

	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
	FDelegateHandle AttackPowerChangedHandle;
	FDelegateHandle DefenseChangedHandle;
};
