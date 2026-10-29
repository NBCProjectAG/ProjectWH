#pragma once

#include "CoreMinimal.h"
#include "WHScreenViewModelBase.h"
#include "Components/SlateWrapperTypes.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WH/Record/WHRecordTypes.h"
#include "WHRunResultViewModel.generated.h"

class UWHResultEntryViewModel;
class UWHResultStatViewModel;

/**
 * 런 결과 화면. (전역 이름 "RunResult")
 * 런이 끝나 결과가 기록되면(Message.Record.ResultReady, 내 클라이언트에서만 발행) 열린다.
 * 허브로 돌아가기 전에는 닫을 수 없다 (ESC 안 됨).
 * 파티원이 둘 이상이면 이전/다음 버튼으로 파티원별 통계와 획득 아이템을 바꿔 본다.
 */
UCLASS()
class PROJECTWH_API UWHRunResultViewModel : public UWHScreenViewModelBase
{
	GENERATED_BODY()

public:
	virtual void Bind(APlayerController* InController) override;
	virtual void Unbind() override;
	virtual bool CanCloseWithBack() const override { return false; }

	/** "허브로" 버튼 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void ReturnToHub();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SelectPreviousMember();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SelectNextMember();

protected:
	/** 클리어 / 전멸 / 중단 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText OutcomeText;

	/** 0 = 클리어, 1 = 전멸, 2 = 중단 (제목 색·장식 전환용) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 OutcomeIndex = 0;

	/** "3층 도달 · Fire · 탐험 12:34" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText SummaryText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText SeedText;

	/** 시드를 직접 입력한 판 ("기록되지 않는 판" 안내) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility NotRecordedVisibility = ESlateVisibility::Collapsed;

	/** "사망 원인: 고블린". 죽지 않았으면 숨김 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText DeathCauseText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility DeathCauseVisibility = ESlateVisibility::Collapsed;

	/** 지금 보고 있는 파티원 이름 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText SelectedMemberText;

	/** 이전/다음 버튼 (파티원이 둘 이상일 때만) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility PartyNavVisibility = ESlateVisibility::Collapsed;

	/** 통계 목록 (패널 Set Items). 구역 제목 줄 포함 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHResultStatViewModel>> Stats;

	/** 획득한 아이템 (패널 Set Items) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHResultEntryViewModel>> Items;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility NoItemsVisibility = ESlateVisibility::Collapsed;

	/** 이번 판에 해금된 도감/업적 (패널 Set Items). 로컬 플레이어 것만 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHResultEntryViewModel>> Unlocks;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility UnlockVisibility = ESlateVisibility::Collapsed;

	/** 이번 판에 고른 증강 (패널 Set Items) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHResultEntryViewModel>> Augments;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility AugmentVisibility = ESlateVisibility::Collapsed;

	/** 눌러서 이동을 시작하면 false (두 번 못 누르게) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bReturnEnabled = true;

private:
	void HandleResultReady(FGameplayTag Channel, const FWHRecordResultReadyMessageStruct& Message);
	void SelectMember(int32 Index);
	void BuildMemberLists(const FWHPlayerRunResultStruct& Player, bool bIsLocal);
	void BuildUnlocks();

	FGameplayMessageListenerHandle ResultListener;

	FWHRunResultViewStruct View;
	int32 SelectedMember = 0;
};
