#pragma once

#include "CoreMinimal.h"
#include "WHViewModelBase.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Components/SlateWrapperTypes.h"
#include "WHPartyViewModel.generated.h"

class APawn;
class APlayerState;
class UWHCharacterStatusViewModel;
struct FWHRunPhasePayloadStruct;
struct FWHRunPlayerMessageStruct;

/**
 * 나를 뺀 파티원 최대 2명. (전역 이름 "Party")
 * 런 서버는 파티 전원 로딩이 끝나야 로딩화면이 내려가므로, HUD가 뜰 때(Bind) PlayerArray가 이미 다 차 있다.
 * 혹시 늦게 들어온 경우를 위해 런 단계가 바뀔 때·사망/복귀 메시지 때 목록을 다시 맞춘다.
 */
UCLASS()
class PROJECTWH_API UWHPartyViewModel : public UWHViewModelBase
{
	GENERATED_BODY()

public:
	UWHPartyViewModel();

	virtual void Bind(APlayerController* InController) override;
	virtual void Unbind() override;

protected:
	/** 파티원이 없는 칸은 Member1Visibility = Collapsed */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TObjectPtr<UWHCharacterStatusViewModel> Member1;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TObjectPtr<UWHCharacterStatusViewModel> Member2;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility Member1Visibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility Member2Visibility = ESlateVisibility::Collapsed;

private:
	static constexpr int32 MaxMembers = 2;

	UFUNCTION()
	void HandlePawnSet(APlayerState* Player, APawn* NewPawn, APawn* OldPawn);

	void HandlePayloadUpdated(FGameplayTag Channel, const FWHRunPhasePayloadStruct& Payload);
	void HandlePlayerMessage(FGameplayTag Channel, const FWHRunPlayerMessageStruct& Message);
	void RefreshRoster();
	void ClearMembers();

	UWHCharacterStatusViewModel* GetMember(int32 Index) const;
	void SetHasMember(int32 Index, bool bHas);

	TWeakObjectPtr<APlayerState> MemberPlayerStates[MaxMembers];
	FGameplayMessageListenerHandle PayloadListener;
	FGameplayMessageListenerHandle PlayerDiedListener;
	FGameplayMessageListenerHandle PlayerRejoinedListener;
};
