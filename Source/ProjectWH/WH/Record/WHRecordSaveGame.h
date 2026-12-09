#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "WHRecordTypes.h"
#include "WHRecordSaveGame.generated.h"

/**
 * UWHRecordSaveGame — 각자 PC의 로컬 기록 (슬롯 WHRecords, RECORDS.md §6). 인트로/튜토리얼 세이브(WHLocalProgress)와 분리.
 * 통계 키는 EWHStatType 이름 (enum 순서가 바뀌어도 기록이 섞이지 않게). 읽고 쓰는 건 UWHRecordSubsystem만.
 */
UCLASS()
class PROJECTWH_API UWHRecordSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	static constexpr int32 CurrentVersion = 1;

	UPROPERTY()
	int32 SaveVersion = CurrentVersion;

	/** 누적 */
	UPROPERTY()
	TMap<FName, int64> Totals;

	/** 한 판 최대 / 최고 기록 */
	UPROPERTY()
	TMap<FName, int64> BestInRun;

	/** 클리어한 판 중 가장 짧은 탐험 시간(초). 0 = 아직 클리어 없음 */
	UPROPERTY()
	int64 FastestClearSeconds = 0;

	/** 증강 RowName → 고른 횟수 (시작 원소 제외) */
	UPROPERTY()
	TMap<FName, int32> AugmentPickCounts;

	/** 몬스터 종류 태그 이름 → 나를 죽인 횟수 */
	UPROPERTY()
	TMap<FName, int32> KilledByCounts;

	/** 나를 가장 많이 죽인 적. 횟수가 같으면 가장 최근에 나를 죽인 적 */
	UPROPERTY()
	FName MostKilledBy;

	UPROPERTY()
	TMap<FName, int32> ElementPlays;

	UPROPERTY()
	TMap<FName, int32> ElementClears;

	/** 키 = "<EWHCollectionType>.<Id>" (UWHRecordSubsystem::MakeCollectionKey) */
	UPROPERTY()
	TMap<FName, FWHCollectionEntryStruct> Collection;

	/** 최근 3판 (최신이 앞) */
	UPROPERTY()
	TArray<FWHRunRecordStruct> RecentRuns;

	/** 진행 중인 판 임시 저장 (층이 바뀔 때). 다음 실행 때 남아 있으면 "이탈" 판으로 마무리 (RECORDS.md §4.4) */
	UPROPERTY()
	bool bRunInProgress = false;

	UPROPERTY()
	FWHRunResultStruct InProgressRun;
};
