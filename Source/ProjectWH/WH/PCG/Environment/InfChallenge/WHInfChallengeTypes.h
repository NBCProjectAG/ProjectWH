#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "WHInfChallengeTypes.generated.h"

UENUM(BlueprintType)
enum class EWHInfChallengeStateType : uint8 { WaitingChoice, Deciding, Combat, Lowering, RewardReady, Passed, Failed };
UENUM(BlueprintType)
enum class EWHInfChoiceType : uint8 { None, Risk, Pass };
UENUM(BlueprintType)
enum class EWHInfDecisionType : uint8 { Host, MajorityVote, AnyPlayer };
UENUM(BlueprintType)
enum class EWHInfWaveAdvanceType : uint8 { OnClear, OnTimer, ClearOrTimer };
UENUM(BlueprintType)
enum class EWHInfClearedCountType : uint8 { EachWave, Consecutive };
UENUM(BlueprintType)
enum class EWHInfLandingType : uint8 { OpenDoor, Broken };

USTRUCT(BlueprintType)
struct FWHInfWaveStruct
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> SpawnerComponentNames;
};

USTRUCT(BlueprintType)
struct FWHInfRewardStruct
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) int32 MinClearedWaves = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Grade;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(RowType="WHLootTableRowStruct")) FDataTableRowHandle LootProfile;
};

// 한 스냅샷으로 서버와 클라이언트의 공통 승강 기준점을 움직입니다.
USTRUCT()
struct FWHInfLiftMotionStruct
{
	GENERATED_BODY()
	UPROPERTY() int32 Revision = 0;
	UPROPERTY() FVector RestLocation = FVector::ZeroVector;
	UPROPERTY() float FromHeight = 0.f;
	UPROPERTY() float ToHeight = 0.f;
	UPROPERTY() float StartServerTime = 0.f;
	UPROPERTY() float Duration = 0.f;
};
