#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Rooms/DungeonRoomPlacementListener.h"
#include "GameplayTagContainer.h"
#include "WHRoomMonsterSpawnerComponent.generated.h"

class UDungeonContentSet;
class UDungeonContentZoneComponent;
class UWHRoomComponent;
class AWHMonsterCharacterBase;
class UAbilitySystemComponent;
class UWHMonsterSpawnExitComponent;

UENUM(BlueprintType)
enum class EWHMonsterSpawnRotationMode : uint8
{
	RoomRelative UMETA(DisplayName = "Room Relative"),
	ZoneForward UMETA(DisplayName = "Zone Forward"),
	Random UMETA(DisplayName = "Random")
};

/** Server-side monster spawner for a dungeon room. Add several to a room BP for different gimmick choices. */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomMonsterSpawnerComponent : public UActorComponent, public IDungeonRoomPlacementListener
{
	GENERATED_BODY()

public:
	UWHRoomMonsterSpawnerComponent();
	virtual void OnDungeonRoomPlaced_Implementation(int32 DungeonSeed, int32 RoomId) override;

	/** Start with one wave when the room becomes active. Turn off for choice/trap-triggered spawners. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner")
	bool bSpawnOnRoomStart = true;

	/** Timed Combat rule starts this spawner after its preparation delay, overriding Spawn On Room Start. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner")
	bool bStartByTimedCombatRule = false;

	/** 0: no choice group. Positive numbers are started together by a matching room choice object. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner", meta = (ClampMin = "0"))
	int32 SpawnerNumber = 0;

	/** Weighted monster classes. Every entry must derive from AWHMonsterCharacterBase. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner")
	TObjectPtr<UDungeonContentSet> MonsterSet;

	/** Only Monster zones with this Component Tag are used. None uses every Monster zone in the room. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner")
	FName ZoneTag = NAME_None;
	
	/** 지정하면 해당 이름의 Zone만 사용한다. 비우면 기존 방식으로 동작한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner")
	FName ZoneComponentName = NAME_None;

	/** Optional doorway components. Empty preserves ordinary zone spawning. Wave counts are total, not per doorway. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Entrance")
	TArray<FName> SpawnExitComponentNames;

	/** Keep a blocked entrance wave and retry it before accepting another wave. Does not exceed the living cap. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Entrance")
	bool bRetryBlockedEntranceSpawns = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Entrance", meta = (ClampMin = "0.1", Units = "s"))
	float EntranceRetryInterval = .25f;

	UFUNCTION(BlueprintPure, Category = "WH|Spawner|Entrance")
	int32 GetPendingEntranceCount() const { return PendingEntranceSpawns.Num(); }

	/** Optional source spawned when this spawner starts. Destruction, or monster death, stops future waves. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Source")
	TSubclassOf<AActor> SourceActorClass;

	/** Spawn transform relative to the room actor. Set this for each source in the room BP. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Source",
		meta = (EditCondition = "SourceActorClass != nullptr"))
	FTransform SourceRelativeTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Wave", meta = (ClampMin = "0"))
	int32 MinSpawnCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Wave", meta = (ClampMin = "0"))
	int32 MaxSpawnCount = 1;

	/** 0: one wave. Positive: repeat after this many seconds until MaxWaveCount, StopSpawning, or room completion. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Wave", meta = (ClampMin = "0.0"))
	float RepeatInterval = 0.f;

	/** Total waves including the immediate first wave. 0 repeats without a count limit. Requires RepeatInterval > 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Wave", meta = (ClampMin = "0"))
	int32 MaxWaveCount = 0;

	/** Maximum living monsters created by this spawner. 0 means no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Wave", meta = (ClampMin = "0"))
	int32 MaxLivingMonsters = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Placement", meta = (ClampMin = "1.0"))
	float ClearanceRadius = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Placement", meta = (ClampMin = "1"))
	int32 MaxPlacementAttempts = 8;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Placement", meta = (ClampMin = "0.0"))
	float FloorSearchDepth = 200.f;

	/** Room Relative adds Spawn Yaw to the room's world yaw; Zone Forward uses the selected Monster zone's yaw. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Rotation")
	EWHMonsterSpawnRotationMode SpawnRotationMode = EWHMonsterSpawnRotationMode::RoomRelative;

	/** Yaw offset from the room's forward direction in Room Relative mode. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Rotation",
		meta = (EditCondition = "SpawnRotationMode == EWHMonsterSpawnRotationMode::RoomRelative", UIMin = "-180.0", UIMax = "180.0"))
	float SpawnYaw = 0.f;

	/** 첫 웨이브 몬스터의 AI를 이 시간만큼 멈춘다. 방 이동 암전(도착 대기 + 페이드인) 동안 먼저 움직이지 않게 한다. 0이면 끄기 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Spawner|Wave", meta = (ClampMin = "0.0", Units = "s"))
	float FirstWaveAIDelaySeconds = 0.6f;

	/** 서버: 몬스터의 AI 로직과 이동을 Seconds 동안 멈췄다가 다시 켠다. 스폰 직후(자동 빙의 후) 호출 */
	static void HoldMonsterAI(AWHMonsterCharacterBase* Monster, float Seconds);

	/** Server: spawn now, then repeat if RepeatInterval > 0. Can be called by a room gimmick. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Spawner")
	void StartSpawning();

	/** Server: spawn one wave, without changing the repeat timer. Returns the number actually spawned. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Spawner")
	int32 SpawnWave();

	/** Server: stop future waves. Already spawned monsters remain registered with their room. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Spawner")
	void StopSpawning();

	int32 GetSpawnerNumber() const { return SpawnerNumber; }
	bool CanStartSpawning() const;

	/** Keep Kill All pending until both spawning and the configured source have ended. */
	bool HasPendingWaves() const { return bSpawning || !PendingEntranceSpawns.IsEmpty() || bSourceSpawnFailed || (IsValid(SpawnedSourceActor) && !bSourceDefeated); }
	
	/** 이 스포너가 생성한 몬스터 기록을 읽기 전용으로 반환한다. */
	const TArray<TWeakObjectPtr<AWHMonsterCharacterBase>>& GetSpawnedMonsterRecords() const	{ return SpawnedMonsters; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleRoomStateChanged(UWHRoomComponent* Room);
	UFUNCTION()
	void HandleSourceActorDestroyed(AActor* DestroyedActor);
	void HandleSourceDeadTag(FGameplayTag Tag, int32 Count);
	void UnbindSourceDeath();
	void SpawnTimedWave();
	void SpawnSequenceWave();
	AWHMonsterCharacterBase* TrySpawnFromEntrances(TSubclassOf<AWHMonsterCharacterBase> MonsterClass);
	void RetryPendingEntranceSpawns();
	TArray<UDungeonContentZoneComponent*> GetEligibleZones() const;
	TArray<UWHMonsterSpawnExitComponent*> GetSpawnExits() const;
	int32 CountLivingSpawnedMonsters() const;
	bool CanSpawn() const;

	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
	UPROPERTY(Transient)
	TObjectPtr<AActor> SpawnedSourceActor;
	TWeakObjectPtr<UAbilitySystemComponent> SourceAbilitySystem;
	FGameplayTag SourceDeadTag;
	FDelegateHandle SourceDeadTagHandle;
	TArray<TWeakObjectPtr<AWHMonsterCharacterBase>> SpawnedMonsters;
	FRandomStream RandomStream;
	FTimerHandle RepeatTimerHandle;
	FTimerHandle EntranceRetryTimerHandle;
	UPROPERTY(Transient)
	TArray<TSubclassOf<AWHMonsterCharacterBase>> PendingEntranceSpawns;
	int32 CompletedWaveCount = 0;
	bool bHoldingFirstWaveAI = false;
	bool bHasStarted = false;
	bool bSpawning = false;
	bool bSourceSpawnFailed = false;
	bool bSourceDefeated = false;
};
