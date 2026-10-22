#pragma once

#include "CoreMinimal.h"
#include "WHScreenViewModelBase.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WHRunResultViewModel.generated.h"

struct FWHRecordResultReadyMessageStruct;

/**
 * 런 결과 화면. (전역 이름 "RunResult")
 * 런이 끝나 결과가 기록되면(Message.Record.ResultReady, 내 클라이언트에서만 발행) 열린다.
 * 허브로 돌아가기 전에는 닫을 수 없다 (ESC 안 됨).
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

protected:
	/** 클리어 / 전멸 / 중단 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText OutcomeText;

	/** 도달 층과 파티원별 통계 (여러 줄) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText StatsText;

	/** 눌러서 이동을 시작하면 false (두 번 못 누르게) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bReturnEnabled = true;

private:
	void HandleResultReady(FGameplayTag Channel, const FWHRecordResultReadyMessageStruct& Message);

	FGameplayMessageListenerHandle ResultListener;
};
