#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "WHRecordTypes.h"
#include "WHRecordSubsystem.generated.h"

class AWHPlayerState;
class UWHRecordSaveGame;
class UWorld;

/**
 * UWHRecordSubsystem — 로컬 기록 (통계 누적/도감/업적/시드 이력, RECORDS.md §4.2). 클라에만 있다 (데디서버 제외).
 *  - 판 종료: 서버 결과 패킷(AWHPlayerController::Client_ReceiveRunResult) → 세이브 갱신 → 결과 화면 데이터 → Message.Record.ResultReady
 *  - 판 도중: 복제된 한 판 통계를 "진행 중인 판"으로 들고 있다가, 결과 없이 판을 떠나면(이탈/끊김) 그 값으로 "이탈" 판 저장.
 *    크래시 대비로 층이 바뀔 때마다 디스크에도 임시 저장 → 다음 실행 때 마무리.
 *  - 시드를 직접 입력한 판은 시드 이력에만 남긴다.
 * UI(결과 화면, 기록 보관소)는 아래 BlueprintPure 함수로 읽는다.
 */
UCLASS()
class PROJECTWH_API UWHRecordSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UWHRecordSubsystem* Get(const UObject* WorldContextObject);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 서버 결과 패킷 도착 */
	void HandleRunResult(const FWHRunResultStruct& Result);

	/** 본인 PlayerState의 한 판 통계가 복제됨 (AWHPlayerState::OnRep_RunStats) */
	void UpdateRunInProgress(const AWHPlayerState* PlayerState);

	/** 이어 하지 않고 버린 솔로 런 (중단 저장 포기, UWHRunSaveSubsystem) — "이탈" 판으로 남긴다 */
	void RecordAbandonedRun(const FWHRunResultStruct& Result);

	// --- 결과 화면 ---

	/** 가장 최근 판 결과 화면 데이터. 없으면 false */
	UFUNCTION(BlueprintCallable, Category = "WH|Record")
	bool GetLastResult(FWHRunResultViewStruct& OutView) const;

	/** 결과 패킷의 파티원 통계 값 */
	UFUNCTION(BlueprintPure, Category = "WH|Record")
	static int64 GetRunStat(const FWHPlayerRunResultStruct& Player, EWHStatType Type);

	// --- 기록 보관소: 통계 탭 ---

	/** 누적 (판 수/클리어 수 등 판 단위 통계 포함) */
	UFUNCTION(BlueprintPure, Category = "WH|Record")
	int64 GetTotalStat(EWHStatType Type) const;

	/** 한 판 최대 / 최고 기록 */
	UFUNCTION(BlueprintPure, Category = "WH|Record")
	int64 GetBestStat(EWHStatType Type) const;

	/** 한 판 저스트 회피 성공률 최고치 0~1 (회피 입력이 있던 판만) */
	UFUNCTION(BlueprintPure, Category = "WH|Record")
	float GetBestPerfectDodgeRate() const;

	/** 승률 0~1 (판이 없으면 0) */
	UFUNCTION(BlueprintPure, Category = "WH|Record")
	float GetWinRate() const;

	/** 최단 클리어 시간(초). 0 = 클리어 기록 없음 */
	UFUNCTION(BlueprintPure, Category = "WH|Record")
	int64 GetFastestClearSeconds() const;

	/** 원소별 플레이 / 클리어 수 (Fire/Ice/Cosmic) */
	UFUNCTION(BlueprintPure, Category = "WH|Record")
	void GetElementRecord(FName Element, int32& OutPlays, int32& OutClears) const;

	/** 가장 많이 고른 증강. 없으면 false */
	UFUNCTION(BlueprintCallable, Category = "WH|Record")
	bool GetMostPickedAugment(FName& OutNodeId, int32& OutCount) const;

	/** 나를 가장 많이 죽인 적 (몬스터 종류 태그 이름). 횟수가 같으면 가장 최근 것. 없으면 false */
	UFUNCTION(BlueprintCallable, Category = "WH|Record")
	bool GetMostKilledBy(FName& OutSpecies, int32& OutCount) const;

	/** 이 몬스터 종류(태그 이름)에게 쓰러진 횟수 */
	UFUNCTION(BlueprintPure, Category = "WH|Record")
	int32 GetKilledByCount(FName Species) const;

	// --- 기록 보관소: 도감 / 업적 탭 ---

	/** 업적 진행도: 숫자로 셀 수 있는 첫 조건(누적 / 한 판 최고 / 도감 수)의 지금 값과 목표. 없으면 false */
	bool GetAchievementProgress(const FWHAchievementRowStruct& Row, int64& OutCurrent, int64& OutTarget, EWHAchievementConditionType& OutType) const;

	/** 이 탭에 나올 칸 전체 (표 순서). 몬스터는 종류 태그 이름, 나머지는 행 이름 */
	UFUNCTION(BlueprintCallable, Category = "WH|Record")
	TArray<FName> GetCollectionIds(EWHCollectionType Type) const;

	UFUNCTION(BlueprintPure, Category = "WH|Record")
	FWHCollectionEntryStruct GetCollectionEntry(EWHCollectionType Type, FName Id) const;

	UFUNCTION(BlueprintCallable, Category = "WH|Record")
	void GetCollectionProgress(EWHCollectionType Type, int32& OutUnlocked, int32& OutTotal) const;

	/** 탭을 닫을 때: 이 탭의 해금된 칸을 전부 "확인함"으로 (다음부터 자물쇠 연출 없음) */
	UFUNCTION(BlueprintCallable, Category = "WH|Record")
	void MarkCollectionSeen(EWHCollectionType Type);

	// --- 기록 보관소: 시드 탭 ---

	/** 최근 판 (최신이 앞) */
	UFUNCTION(BlueprintPure, Category = "WH|Record")
	const TArray<FWHRunRecordStruct>& GetRecentRuns() const;

private:
	/** 판 하나를 세이브에 반영하고 결과 화면 데이터를 만든다 */
	FWHRunResultViewStruct CommitRun(const FWHRunResultStruct& Result);

	void ApplyStats(const FWHRunResultStruct& Result, const FWHPlayerRunResultStruct& Local, FWHRunResultViewStruct& View);
	void ApplyCollections(const FWHPlayerRunResultStruct& Local, FWHRunResultViewStruct& View);
	void ApplyAchievements(const FWHRunResultStruct& Result, const FWHPlayerRunResultStruct& Local, FWHRunResultViewStruct& View);
	bool IsConditionMet(const FWHAchievementConditionStruct& Condition, const FWHRunResultStruct& Result, const FWHPlayerRunResultStruct& Local) const;

	/** 처음이면 해금하고 true */
	bool Unlock(EWHCollectionType Type, FName Id, int32 Count, FWHRunResultViewStruct& View);

	static FName MakeCollectionKey(EWHCollectionType Type, FName Id);

	/** 아이템 표의 Category → 도감 탭. 종류가 없으면 false */
	bool FindItemCollectionType(FName ItemId, EWHCollectionType& OutType) const;

	/** 결과 없이 판을 떠났으면 "이탈"로 저장 */
	void CommitAbandonedRun();
	void HandlePostLoadMap(UWorld* LoadedWorld);

	void Save();
	FString GetSlotName() const;

	UPROPERTY(Transient)
	TObjectPtr<UWHRecordSaveGame> SaveGame;

	/** 판 도중 마지막으로 받은 값 */
	bool bRunInProgress = false;
	FWHRunResultStruct RunInProgress;
	int32 TempSavedFloor = 0;

	/** 이 맵(런 서버)에서 이미 결과를 받음. 다음 맵 로딩 때 풀린다 */
	bool bResultReceivedThisMap = false;

	bool bHasLastResult = false;
	FWHRunResultViewStruct LastResult;

	FDelegateHandle PostLoadMapHandle;
};
