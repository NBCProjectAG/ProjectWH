#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Blueprint/UserWidget.h"
#include "WHInfChallengeTypes.h"
#include "WHInfChallengePlayerComponent.generated.h"

class UWHRoomInfChallengeComponent;
class UTextBlock;
class UButton;

/** 소유한 PlayerController를 통해서만 선택을 전송합니다. 공용 PlayerState 수정이 필요 없습니다. */
UCLASS()
class PROJECTWH_API UWHInfChallengePlayerComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UWHInfChallengePlayerComponent();
	virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Fn) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	static UWHInfChallengePlayerComponent* GetOrCreate(APlayerController* PC);
	void AssignDecision(UWHRoomInfChallengeComponent* Challenge);
	/** 선택 UI가 사용할 로컬 진입점. 입력 처리 다음 틱에 소유 연결로 전송합니다. */
	UFUNCTION(BlueprintCallable, Category="WH|Inf|Choice") void SubmitLocalChoice(EWHInfChoiceType Choice);
	UFUNCTION(Server, Reliable) void Server_SubmitChoice(UWHRoomInfChallengeComponent* Challenge, int32 Id, EWHInfChoiceType Choice);
	UPROPERTY(Replicated) TObjectPtr<UWHRoomInfChallengeComponent> Decision;
private:
	UPROPERTY(Transient) TObjectPtr<class UWHInfChallengeChoiceWidget> Widget;
	void CloseWidget();
};

UCLASS(Blueprintable)
class PROJECTWH_API UWHInfChallengeChoiceWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetDecision(UWHRoomInfChallengeComponent* Challenge, UWHInfChallengePlayerComponent* Transport);
protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;
private:
	UFUNCTION() void ChooseRisk();
	UFUNCTION() void ChoosePass();
	UButton* MakeChoiceButton(class UVerticalBox* Column, bool bRisk, TObjectPtr<UTextBlock>& OutLabel);
	/** 고른 버튼은 금테로 남기고 다른 버튼은 흐리게 */
	void MarkPicked(EWHInfChoiceType Choice);
	UPROPERTY(Transient) TObjectPtr<UWHRoomInfChallengeComponent> Decision;
	UPROPERTY(Transient) TObjectPtr<UWHInfChallengePlayerComponent> Transport;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Warning;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> RiskLabel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PassLabel;
	UPROPERTY(Transient) TObjectPtr<UButton> Risk;
	UPROPERTY(Transient) TObjectPtr<UButton> Pass;
	UPROPERTY(Transient) TObjectPtr<class UProgressBar> TimeBar;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TimeText;
	EWHInfChoiceType Picked = EWHInfChoiceType::None;
	int32 AssignedDecisionId = 0;
};

UCLASS(Blueprintable)
class PROJECTWH_API UWHInfChallengeHUDWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void ShowChallenge(UWHRoomInfChallengeComponent* Challenge, const FText& Result);
protected:
	virtual void NativeOnInitialized() override;
private:
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Label;
};
