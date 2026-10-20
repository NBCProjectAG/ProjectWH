#pragma once

#include "CoreMinimal.h"
#include "WHViewModelBase.h"
#include "GameplayTagContainer.h"
#include "WH/AbilitySystem/Component/WHStatusEffectComponent.h"
#include "WHCharacterStatusViewModel.generated.h"

class APawn;
class UAbilitySystemComponent;
struct FOnAttributeChangeData;

/**
 * 캐릭터 하나의 이름·체력·사망 여부·버프/디버프 아이콘.
 * - 내 캐릭터: 매니저가 Bind(컨트롤러)로 연결 → 빙의한 폰을 따라간다. (전역 이름 "PlayerStatus")
 * - 파티원: UWHPartyViewModel이 SetPawn으로 직접 연결.
 * Health/MaxHealth와 State.Debuff.Dead 태그는 모든 클라이언트에 복제된다.
 */
UCLASS()
class PROJECTWH_API UWHCharacterStatusViewModel : public UWHViewModelBase
{
	GENERATED_BODY()

public:
	virtual void Bind(APlayerController* InController) override;
	virtual void Unbind() override;

	void SetPawn(APawn* InPawn);
	void SetPlayerName(const FText& InName) { UE_MVVM_SET_PROPERTY_VALUE(PlayerName, InName); }

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText PlayerName;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float Health = 0.f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float MaxHealth = 0.f;

	/** 0~1 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float HealthPercent = 0.f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bIsDead = false;

	/** "2,840 / 3,687" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText HealthText;

	/** 살아 있으면 1, 죽었으면 흐리게 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float DisplayOpacity = 1.f;

	/** 체력바 위 버프·디버프 아이콘 (WBP의 UWHStatusEffectRowWidget.Effects에 바인딩) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<FWHStatusEffectStruct> StatusEffects;

private:
	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	void HandleAttributeChanged(const FOnAttributeChangeData& Data);
	void HandleDeadTagChanged(const FGameplayTag Tag, int32 NewCount);
	void HandleStatusEffectsChanged();
	void UnbindAbilitySystem();
	void Refresh();

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	FDelegateHandle HealthChangedHandle;
	FDelegateHandle MaxHealthChangedHandle;
	FDelegateHandle DeadTagHandle;
	TWeakObjectPtr<UWHStatusEffectComponent> StatusEffectSource;
	FDelegateHandle StatusEffectsHandle;
	int32 LastHealthInt = -1;
	int32 LastMaxHealthInt = -1;
};
