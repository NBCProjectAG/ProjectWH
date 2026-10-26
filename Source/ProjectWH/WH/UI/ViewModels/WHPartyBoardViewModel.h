#pragma once

#include "CoreMinimal.h"
#include "WHScreenViewModelBase.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Components/SlateWrapperTypes.h"
#include "WH/Core/Session/WHSessionTypes.h"
#include "WHPartyBoardViewModel.generated.h"

class UWHPartyMemberViewModel;
class UWHSessionSubsystem;

DECLARE_DELEGATE_OneParam(FWHOnPartySessionEntryClicked, int32 /*Index*/);

/** 파티 보드 왼쪽 목록의 한 줄 (WBP_WHPartySessionEntry). 빈 줄은 "빈 세션" */
UCLASS()
class PROJECTWH_API UWHPartySessionEntryViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void SetSession(int32 InIndex, const FWHLobbySessionEntryStruct& Entry);
	void SetEmpty();
	void SetSelected(bool bSelected);

	/** 줄 클릭 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Click();

	FWHOnPartySessionEntryClicked OnClicked;

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Name;

	/** "2명 / 3명". 빈 줄은 빈 글 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText CountText;

	/** 방이 있는 줄만 누를 수 있다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bClickable = false;

	/** 고른 줄 강조 (겹테두리) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility SelectedVisibility = ESlateVisibility::Hidden;

private:
	int32 SessionIndex = INDEX_NONE;
};

/**
 * 허브 파티 보드. (전역 이름 "PartyBoard")
 *  - 왼쪽: 탑 공략조(방) 목록. 열 때와 새로고침 때 검색. 줄 수는 최소 PartyBoardMinSessionRows (WH UI 설정).
 *  - 오른쪽: 아무것도 안 골랐으면 "파티 만들기"(인원, 시드), 방을 고르면 "참가"(시드 여부, 참가자, 방장 왕관).
 *    고른 방을 다시 누르면 선택 해제.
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

	/** 시드 모드 체크 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SetUseCustomSeed(bool bInUseCustomSeed);

	/**
	 * 파티 만들기. 인원 드롭다운 번호(0 = 싱글플레이, 1 = 2인, 2 = 3인)와 시드 입력은 누를 때 화면에서 받는다
	 * (입력칸·드롭다운의 변경 이벤트는 참조 인자라 MVVM 뷰 이벤트로 받을 수 없다).
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Create(int32 InPlayerCountIndex, FText InSeedText);

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Join();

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

	/** 오른쪽 탭: 0 = 파티 만들기, 1 = 참가 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 DetailIndex = 0;

	// --- 파티 만들기 ---
	/** 시드 입력칸도 이 값으로 켜고 끈다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bUseCustomSeed = false;

	/** 만드는 중이면 false */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bCanCreate = true;

	// --- 참가 ---
	/** 고른 방이 시드 모드인지 (표시만) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bSelectedCustomSeed = false;

	/** 고른 방의 참가자 칸 (패널 Set Items) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHPartyMemberViewModel>> SelectedMembers;

	/** 자리가 있고 참가 중이 아니면 true */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bCanJoin = false;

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

	void HandleEntryClicked(int32 Index);
	void RebuildSessionEntries();
	void ShowSelected();
	void SetStatus(const FText& Text);
	void RefreshSuspendedRun();
	void BindSessionEvents(bool bBind);
	UWHSessionSubsystem* GetSessions() const;

	TArray<FWHLobbySessionEntryStruct> Sessions;
	int32 SelectedIndex = INDEX_NONE;
	bool bJoining = false;
	FGameplayMessageListenerHandle BoardOpenedListener;
};
