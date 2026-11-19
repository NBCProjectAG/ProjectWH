#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameState.h"
#include "Flow/WHRunPhaseTypes.h"
#include "WH/Audio/WHMusicTypes.h"
#include "WHGameState.generated.h"

class UWHRunStateManagerComponent;
class UWHRunRecordComponent;
class UWHFloorMapComponent;
class UWHFloorModeData;
class UWHRunSaveGame;

UCLASS()
class PROJECTWH_API AWHGameState : public AGameState
{
	GENERATED_BODY()

public:
	AWHGameState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "RunPhase")
	UWHRunStateManagerComponent* GetRunStateManagerComponent() const { return RunStateManagerComponent; }

	/** 서버: 한 판 기록 수집 (통계/미니맵/결과 패킷) */
	UWHRunRecordComponent* GetRunRecordComponent() const { return RunRecordComponent; }

	/** 이번 층 지도 (그래프·진행 상태, 복제) */
	UWHFloorMapComponent* GetFloorMapComponent() const { return FloorMapComponent; }

	/** 지금 층 (1부터). 런 시작 전엔 0. 레벨 담당은 Floor 페이즈 진입 시 이 값과 모드로 층을 구성한다. */
	UFUNCTION(BlueprintPure, Category = "RunPhase|Floor")
	int32 GetCurrentFloor() const { return CurrentFloor; }

	/** 지금 층 모드 (결투/생존/섬멸 ...). 던전 설정이 없는 테스트 맵에선 null */
	UFUNCTION(BlueprintPure, Category = "RunPhase|Floor")
	UWHFloorModeData* GetCurrentFloorMode() const { return CurrentFloorMode; }

	/** 이번 층 지역의 곡 묶음. 런 밖이거나 지역 곡이 없으면 null (맵 곡을 튼다) */
	UWHMusicSetData* GetMusicSet() const { return MusicSet; }

	/** 지역 곡 중 지금 틀 곡 (방 전투 상태) */
	EWHMusicStateType GetMusicState() const { return MusicState; }

	/** 서버: 층 시작 때 지역 곡 묶음 (전투 상태는 평상시로) */
	void SetMusicSet(UWHMusicSetData* InMusicSet);

	/** 서버: 방 전투 시작(전투/보스)·클리어(평상시) */
	void SetMusicState(EWHMusicStateType InMusicState);

	/** 서버: 다음 층으로. 모드는 후보 중 시드로 고른다. 반환값은 선택된 후보 인덱스(없으면 INDEX_NONE). */
	int32 AdvanceFloor(const TArray<TObjectPtr<UWHFloorModeData>>& ModeCandidates);

	/** 이번 판 시드 (결과 화면/시드 이력에 표시) */
	UFUNCTION(BlueprintPure, Category = "RunPhase|Seed")
	int32 GetRunSeed() const { return RunSeed; }

	/** 방장이 시드를 직접 입력한 판 — 업적/통계/도감 기록 제외 (RECORDS.md) */
	UFUNCTION(BlueprintPure, Category = "RunPhase|Seed")
	bool IsCustomSeed() const { return bCustomSeed; }

	/** 서버: 로비가 넘긴 시드 적용 (?Seed=N). 첫 층이 시작되기 전까지만 받는다. (BP 노출은 테스트용) */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "RunPhase|Seed")
	void ApplyCustomSeed(int32 Seed);

	/**
	 * 서버: 이 판의 시드에서 용도별로 떼어 낸 난수. 같은 시드 + 같은 키 = 같은 결과.
	 * Domain은 용도 이름(예: TEXT("Augment")), A/B는 층/플레이어 자리/순번 등 구분 키.
	 */
	FRandomStream MakeRunStream(const TCHAR* Domain, int32 A = 0, int32 B = 0) const;

	/** 층의 던전(PCG) 생성 시드. 레벨 담당: ADungeonGenerator::Seed에 넣고 생성 */
	UFUNCTION(BlueprintPure, Category = "RunPhase|Seed")
	int32 GetDungeonSeed(int32 Floor) const;

	/** 서버: 시드로 내용을 정하는 콘텐츠(상자/상인)가 스폰 순서대로 받아 가는 순번. 같은 시드면 같은 액터가 같은 순번. */
	int32 ClaimContentIndex(FName ContentType);

	/** 서버: 중단 저장에 시드/층/콘텐츠 순번을 담는다 (층 시작 체크포인트) */
	void SaveRunState(UWHRunSaveGame& SaveGame) const;

	/** 서버: 이어 하기. 저장된 층 직전으로 되돌려 두면 다음 Floor 진입이 같은 시드로 그 층을 다시 만든다 */
	void LoadRunState(const UWHRunSaveGame& SaveGame);

protected:
	virtual void PostInitializeComponents() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RunPhase")
	TObjectPtr<UWHRunStateManagerComponent> RunStateManagerComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RunPhase")
	TObjectPtr<UWHRunRecordComponent> RunRecordComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RunPhase")
	TObjectPtr<UWHFloorMapComponent> FloorMapComponent;

private:
	UPROPERTY(Replicated)
	int32 CurrentFloor = 0;

	UPROPERTY(Replicated)
	TObjectPtr<UWHFloorModeData> CurrentFloorMode;

	UPROPERTY(Replicated)
	int32 RunSeed = 0;

	UPROPERTY(Replicated)
	bool bCustomSeed = false;

	UPROPERTY(ReplicatedUsing = OnRep_Music)
	TObjectPtr<UWHMusicSetData> MusicSet;

	UPROPERTY(ReplicatedUsing = OnRep_Music)
	EWHMusicStateType MusicState = EWHMusicStateType::Explore;

	/** 이 머신의 BGM에 알린다 (서버는 값을 바꿀 때, 클라는 복제받을 때) */
	UFUNCTION()
	void OnRep_Music();

	TMap<FName, int32> ContentIndices;

	/** 지금 층을 생성하기 직전의 ContentIndices (저장용) */
	TMap<FName, int32> FloorStartContentIndices;
};
