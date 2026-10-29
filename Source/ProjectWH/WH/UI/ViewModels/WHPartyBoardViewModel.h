#pragma once

#include "CoreMinimal.h"
#include "WHScreenViewModelBase.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Components/SlateWrapperTypes.h"
#include "WH/Core/Session/WHSessionTypes.h"
#include "WHPartyBoardViewModel.generated.h"

class UWHPartyMemberViewModel;
class UWHSessionSubsystem;

DECLARE_DELEGATE_OneParam(FWHOnPartySessionJoinClicked, int32 /*Index*/);
DECLARE_DELEGATE_OneParam(FWHOnPartySizePicked, int32 /*PlayerCount*/);

/** 파티 보드 왼쪽 목록의 한 줄 (WBP_WHPartySessionEntry). 빈 줄은 "빈 세션" */
UCLASS()
class PROJECTWH_API UWHPartySessionEntryViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void SetSession(int32 InIndex, const FWHLobbySessionEntryStruct& Entry, bool bInCanJoin);
	void SetEmpty();

	/** 줄의 참가 버튼 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Join();

	FWHOnPartySessionJoinClicked OnJoinClicked;

protected:
	/** "[방장]의 공략조" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Name;

	/** "시드 고정 · 12345" / "무작위 시드" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText SeedText;

	/** "2 / 3" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText CountText;

	/** 정원만큼의 인원 칸 (마름모, 패널 Set Items). 참가자가 있는 칸은 PortraitVisibility가 보인다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHPartyMemberViewModel>> Members;

	/** 0 = 방, 1 = 빈 세션 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 ContentIndex = 1;

	/** 자리가 있고 다른 방에 참가하는 중이 아니면 true */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bCanJoin = false;

private:
	int32 SessionIndex = INDEX_NONE;
};

/** 새 공략조 인원 버튼 하나 (WBP_WHPartySizeOption) */
UCLASS()
class PROJECTWH_API UWHPartySizeOptionViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void Init(int32 InPlayerCount);
	void SetSelected(bool bInSelected);
	int32 GetPlayerCount() const { return PlayerCount; }

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Pick();

	FWHOnPartySizePicked OnPicked;

protected:
	/** "3인" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Label;

	/** 버튼 눌린 모양 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bSelected = false;

private:
	int32 PlayerCount = 1;
};

/**
 * 허브 파티 보드 "탑 공략조". (전역 이름 "PartyBoard")
 *  - 왼쪽: 모집 중인 공략조(방) 목록, 줄마다 참가 버튼. 열 때와 새로고침 때 검색. 줄 수는 최소 PartyBoardMinSessionRows (WH UI 설정).
 *  - 오른쪽: 새 공략조 (인원 1 ~ PartyBoardMaxPlayers, 시드 모드).
 * 파티 보드를 상호작용하면 Message.Party.BoardOpened(내 클라이언트에서만 발행)로 열린다.
 * 만들기/참가에 성공하면 L_Lobby(대기실)로 이동한다 (UWHSessionSubsystem).
 */
UCLASS()
class PROJECTWH_API UWHPartyBoardViewModel : public UWHScreenViewModelBase
{
	GENERATED_BODY()

public:
	virtual void Bind(APlayerController* InController) override;
	virtual void Unbind() override;
	virtual void Close() override;

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Refresh();

	/** 시드 모드 스위치 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void ToggleCustomSeed();

	/**
	 * 파티 만들기. 시드 입력은 누를 때 화면에서 받는다
	 * (입력칸의 변경 이벤트는 참조 인자라 MVVM 뷰 이벤트로 받을 수 없다).
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Create(FText InSeedText);

	/** 멈춘 솔로 런 이어 하기 (보드를 닫고 저장된 런 맵으로) */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void ResumeRun();

	/** 멈춘 솔로 런 포기 ("이탈"로 기록하고 저장 삭제). 그 뒤엔 평소 보드 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void AbandonRun();

protected:
	/** 왼쪽 목록 줄 (패널 Set Items) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHPartySessionEntryViewModel>> SessionEntries;

	// --- 새 공략조 ---
	/** 인원 버튼 (패널 Set Items) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHPartySizeOptionViewModel>> SizeOptions;

	/** 시드 스위치 눌린 모양, 시드 입력칸도 이 값으로 켜고 끈다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bUseCustomSeed = false;

	/** 시드 스위치 손잡이 (0 = 꺼짐, 1 = 켜짐) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 SeedSwitchIndex = 0;

	/** 만드는 중이면 false */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bCanCreate = true;

	/** 검색 중 / 실패 사유 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText StatusText;

	// --- 멈춘 솔로 런 (중단 저장) ---
	/** 저장이 있으면 보드를 열 때 "이어 하기 / 포기" 창을 먼저 보인다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility SuspendedRunVisibility = ESlateVisibility::Collapsed;

	/** "2층 화톳불에서 멈춘 등반이 있습니다" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText SuspendedRunText;

private:
	void HandleBoardOpened(FGameplayTag Channel, const FWHPartyBoardOpenedMessageStruct& Message);

	UFUNCTION()
	void HandleFindSessionsComplete(bool bWasSuccessful, const TArray<FWHLobbySessionEntryStruct>& Results);

	UFUNCTION()
	void HandleCreateSessionComplete(bool bWasSuccessful);

	UFUNCTION()
	void HandleJoinFailed(const FText& FailureReason);

	void HandleJoinClicked(int32 Index);
	void RebuildSessionEntries();
	void RebuildSizeOptions();
	void SetPlayerCount(int32 InPlayerCount);
	void SetUseCustomSeed(bool bInUseCustomSeed);
	void SetStatus(const FText& Text);
	void RefreshSuspendedRun();
	void BindSessionEvents(bool bBind);
	UWHSessionSubsystem* GetSessions() const;

	TArray<FWHLobbySessionEntryStruct> Sessions;
	int32 PlayerCount = 1;
	bool bJoining = false;
	FGameplayMessageListenerHandle BoardOpenedListener;
};
