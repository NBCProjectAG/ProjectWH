#pragma once

#include "CoreMinimal.h"
#include "WHViewModelBase.h"
#include "Components/SlateWrapperTypes.h"
#include "WHBossViewModel.generated.h"

/**
 * 보스 체력바. (전역 이름 "Boss")
 * TODO: 지금 게임에 보스가 없고, 클라이언트가 현재 보스를 알 방법도 없다 (복제되는 "현재 보스" 참조가 필요).
 *       보스가 생기면 그 참조를 받아 UWHCharacterStatusViewModel처럼 ASC Health를 구독한다.
 *       그때까지 BossVisibility는 항상 Collapsed.
 */
UCLASS()
class PROJECTWH_API UWHBossViewModel : public UWHViewModelBase
{
	GENERATED_BODY()

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility BossVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText BossName;

	/** 0~1 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float HealthPercent = 0.f;

	/** "84.56%" (소수 둘째 자리까지) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText HealthPercentText;
};
