#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "WHStatTypes.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WHRecordTypes.generated.h"

class UTexture2D;

/** GMR payload: Message.Stat.Report (서버 전용). 다른 담당의 액터(함정, 미믹, 몬스터 텔레그래프)가 통계 코드를 직접 부르지 않고 알린다. */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHStatReportMessageStruct
{
	GENERATED_BODY()

	/** 통계를 받을 플레이어. 캐릭터(폰)나 PlayerState 아무거나 */
	UPROPERTY(BlueprintReadWrite, Category = "WH|Record")
	TObjectPtr<AActor> Player = nullptr;

	UPROPERTY(BlueprintReadWrite, Category = "WH|Record")
	EWHStatType Stat = EWHStatType::TrapsTriggered;

	UPROPERTY(BlueprintReadWrite, Category = "WH|Record")
	int64 Value = 1;
};

/** 판 결과. Abandoned = 판 도중 나감/끊김/크래시 (클라가 판정) */
UENUM(BlueprintType)
enum class EWHRecordOutcomeType : uint8
{
	Cleared,
	Wiped,
	Abandoned
};

/** 도감 탭 */
UENUM(BlueprintType)
enum class EWHCollectionType : uint8
{
	Augment,
	Relic,
	Equipment,
	Consumable,
	Monster,
	Achievement
};

USTRUCT(BlueprintType)
struct PROJECTWH_API FWHItemCountStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FName ItemId;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 Count = 0;
};

USTRUCT(BlueprintType)
struct PROJECTWH_API FWHTagCountStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FGameplayTag Tag;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 Count = 0;
};

/** 층 미니맵의 방 하나. 위치는 월드 XY (UI가 층마다 정규화해서 그린다) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHMapRoomStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FVector2D Location = FVector2D::ZeroVector;

	/** 방 회전(Yaw)과 크기 — 방 모양을 대충 그릴 때 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	float Yaw = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FVector2D Size = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	EWHRoomType RoomType = EWHRoomType::Normal;

	/** 파티가 들어간 적 있는 방 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	bool bVisited = false;
};

/** 두 방(Rooms 인덱스)을 잇는 통로 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHMapConnectionStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 FromRoom = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 ToRoom = INDEX_NONE;
};

/** 층 하나의 미니맵 (시드 탭 / 결과 화면) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHFloorMapStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 Floor = 0;

	/** 층 모드 에셋 이름 (DA_WHFloorMode_Duel 등) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FName FloorMode;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<FWHMapRoomStruct> Rooms;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<FWHMapConnectionStruct> Connections;
};

/** 파티원 한 명의 한 판 결과 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHPlayerRunResultStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FString PlayerName;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 PartySlot = 0;

	/** 1층 첫 방에서 고른 원소 (Fire/Ice/Lightning). 안 골랐으면 None */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FName Element;

	/** 한 판 통계. 인덱스 = EWHStatType (WHRecord::GetStat로 읽는다) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<int64> Stats;

	/** 획득한 아이템 (루팅/구매) — 결과 화면 아이콘 칸, 아이템 도감 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<FWHItemCountStruct> AcquiredItems;

	/** 직접/시간 초과로 고른 증강 (시작 원소 노드 제외) — "가장 많이 고른 증강" */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<FName> ChosenAugments;

	/** 적용된 모든 증강 노드 (시작 원소 포함) — 증강 도감 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<FName> AppliedAugments;

	/** 종류별 처치 수 — 몬스터 도감 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<FWHTagCountStruct> MonsterKills;

	/** 죽을 때마다 마지막으로 때린 몬스터 종류 (순서대로). 마지막 원소가 결과 화면 사망 원인 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<FGameplayTag> DeathCauses;
};

/** 판 결과 패킷 (서버 → 각 클라, RunResult 진입 시 1회) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRunResultStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	EWHRecordOutcomeType Outcome = EWHRecordOutcomeType::Abandoned;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 FloorReached = 0;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 Seed = 0;

	/** 방장이 시드를 직접 입력한 판 — 업적/통계/도감에 기록하지 않는다 (시드 이력에만) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	bool bCustomSeed = false;

	/** 판 시작 인원 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 PartySize = 1;

	/** Party 중 이 클라 본인의 인덱스 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 LocalPlayerIndex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<FWHPlayerRunResultStruct> Party;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<FWHFloorMapStruct> FloorMaps;
};

/** 도감 한 칸 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHCollectionEntryStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	bool bUnlocked = false;

	/** 기록 보관소에서 해금 연출을 봤는지. 자물쇠 연출 = bUnlocked && !bSeen */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	bool bSeen = false;

	/** 누적 획득/처치/선택 횟수 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 Count = 0;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FDateTime FirstUnlocked;
};

/** 도감 칸 키 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHCollectionKeyStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	EWHCollectionType Type = EWHCollectionType::Relic;

	/** 아이템 ID / 증강 RowName / 몬스터 종류 태그 이름 / 업적 RowName */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FName Id;
};

/** 시드 탭 한 줄 (최근 3판) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRunRecordStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 Seed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FDateTime Date;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	EWHRecordOutcomeType Outcome = EWHRecordOutcomeType::Abandoned;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 PartySize = 1;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FName Element;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int32 FloorReached = 0;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	int64 PlaySeconds = 0;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	bool bCustomSeed = false;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<FWHFloorMapStruct> FloorMaps;
};

/** 결과 화면용 데이터 (클라가 결과 패킷 + 세이브 비교로 만든다) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRunResultViewStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FWHRunResultStruct Result;

	/** false = 시드 직접 입력 판이라 기록되지 않음 ("기록되지 않는 판" 안내) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	bool bRecorded = true;

	/** 한 판 최대/최고 기록을 갱신한 통계 (신기록 표시) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<EWHStatType> NewRecords;

	/** 이번에 처음 얻은 아이템 (NEW 표시) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<FName> NewItems;

	/** 이번 판에 해금된 도감/업적 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TArray<FWHCollectionKeyStruct> Unlocked;
};

/** 업적 조건 종류 */
UENUM(BlueprintType)
enum class EWHAchievementConditionType : uint8
{
	TotalStat,			// 누적 Stat >= Threshold
	RunStat,			// 이번 판 Stat >= Threshold
	RunStatRatio,		// 이번 판 Stat / DenominatorStat >= Threshold (DenominatorStat >= MinDenominator일 때만)
	RunCleared,			// 이번 판 클리어
	CollectionRatio		// CollectionType 도감 해금 비율 >= Threshold (0~1)
};

USTRUCT(BlueprintType)
struct PROJECTWH_API FWHAchievementConditionStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Achievement")
	EWHAchievementConditionType Type = EWHAchievementConditionType::TotalStat;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Achievement",
		meta = (EditCondition = "Type == EWHAchievementConditionType::TotalStat || Type == EWHAchievementConditionType::RunStat || Type == EWHAchievementConditionType::RunStatRatio", EditConditionHides))
	EWHStatType Stat = EWHStatType::MonstersKilled;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Achievement",
		meta = (EditCondition = "Type == EWHAchievementConditionType::RunStatRatio", EditConditionHides))
	EWHStatType DenominatorStat = EWHStatType::ParryOpportunities;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Achievement",
		meta = (EditCondition = "Type == EWHAchievementConditionType::RunStatRatio", EditConditionHides))
	int32 MinDenominator = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Achievement",
		meta = (EditCondition = "Type == EWHAchievementConditionType::CollectionRatio", EditConditionHides))
	EWHCollectionType CollectionType = EWHCollectionType::Relic;

	/** 기준값 (비율 조건은 0~1) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Achievement",
		meta = (EditCondition = "Type != EWHAchievementConditionType::RunCleared", EditConditionHides))
	double Threshold = 1.0;
};

/** 업적 한 줄 (/Game/WH/Core/Data/DT_WHAchievements, RowName = 업적 ID). 조건은 전부 만족해야 해금 (AND) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHAchievementRowStruct : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Achievement")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Achievement", meta = (MultiLine = "true"))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Achievement")
	TSoftObjectPtr<UTexture2D> Icon;

	/** 해금 전엔 이름/설명을 가린다 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Achievement")
	bool bHidden = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Achievement")
	TArray<FWHAchievementConditionStruct> Conditions;
};

/** GMR payload: Message.Record.ArchiveOpened (클라 로컬) — 허브 NPC와 상호작용, 기록 보관소 창을 열어라 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRecordArchiveOpenedMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	TObjectPtr<AActor> Keeper = nullptr;
};

/** GMR payload: Message.Record.ResultReady (클라 로컬) — 결과 화면 데이터가 준비됨 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRecordResultReadyMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Record")
	FWHRunResultViewStruct View;
};
