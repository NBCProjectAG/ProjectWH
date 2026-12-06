#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "GameplayTagContainer.h"
#include "WHRoomCompletionTypes.h"
#include "WHRoomTypes.h"
#include "Rooms/DungeonRoomTypeProvider.h"
#include "WHRoomComponent.generated.h"

class APlayerState;
class UPrimitiveComponent;
class UWHRoomClearRule;
class UWHRoomComponent;
class AWHRoomSpawnerChoice;

UENUM(BlueprintType)
enum class EWHRoomStateType : uint8
{
	Unvisited,	// 아직 파티가 안 들어옴
	Active,		// 진행 중 (클리어 조건 감시 중)
	Cleared
};

/** Message.Room.Entered (서버 전용) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRoomEnteredMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Room")
	TObjectPtr<AActor> Room = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Room")
	EWHRoomType RoomType = EWHRoomType::Normal;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Room")
	TObjectPtr<APlayerState> Player = nullptr;

	/** 이 플레이어가 이 방에 처음 들어왔는가 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Room")
	bool bFirstVisitByPlayer = false;
};

/** Message.Room.Started / Message.Room.Cleared (서버 전용) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRoomMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Room")
	TObjectPtr<AActor> Room = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Room")
	EWHRoomType RoomType = EWHRoomType::Normal;

	/** 그 순간 방 안에 있던 살아 있는 플레이어 (돌파한 방 통계) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Room")
	TArray<TObjectPtr<APlayerState>> Players;

	/** Room.Cleared에서만 유효하다. Room.Started에서는 None. */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Room")
	EWHRoomCompletionResultType CompletionResult = EWHRoomCompletionResultType::None;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FWHOnRoomStateChanged, UWHRoomComponent* /*Room*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWHOnRoomInitialized, UWHRoomComponent* /*Room*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWHOnRoomCombatStarted, UWHRoomComponent* /*Room*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FWHOnRoomSpawnerGroupSelected, UWHRoomComponent* /*Room*/, int32 /*SpawnerNumber*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWHOnRoomTimedCombatStartRequested, UWHRoomComponent* /*Room*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWHOnRoomMonsterRegistered, AActor* /*Monster*/);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FWHOnRoomCompleted, UWHRoomComponent*, Room, EWHRoomCompletionResultType, Result);

/**
 * UWHRoomComponent — PCG 방(ADungeonRoomBase) BP에 붙여 방 종류와 클리어 조건을 지정한다.
 * - 플레이어 입장 → GMR Message.Room.Entered (방 입장 = 이전 방을 나간 것이라 "나감" 이벤트는 없다)
 * - 방 진행(UWHRoomProgression)이 층 생성 후 InitRoom → 파티가 들어오면 StartRoom → 클리어 규칙 → ClearRoom
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomComponent : public UActorComponent, public IDungeonRoomTypeProvider
{
	GENERATED_BODY()

public:
	UWHRoomComponent();

	UFUNCTION(BlueprintPure, Category = "WH|Room")
	EWHRoomType GetRoomType() const { return RoomType; }

	/** 생성기에 알려 주는 방 종류 = EWHRoomType 이름 (포탈 스타일의 Destination Type 키) */
	virtual FName GetDungeonRoomType_Implementation() const override;

	/** 서버 값 */
	UFUNCTION(BlueprintPure, Category = "WH|Room")
	EWHRoomStateType GetRoomState() const { return RoomState; }

	/** 서버 값. 클리어되기 전에는 None. */
	UFUNCTION(BlueprintPure, Category = "WH|Room")
	EWHRoomCompletionResultType GetCompletionResult() const { return CompletionResult; }

	/** 서버: 층 생성 직후 방 진행이 호출. Monsters = 이 방에 생성된 몬스터 */
	void InitRoom(const TArray<AActor*>& InMonsters);

	/** 서버: 파티가 들어와 방 시작 → Message.Room.Started, 클리어 규칙 시작 (규칙이 없으면 바로 클리어) */
	void StartRoom();

	/** A room-owned gimmick can install a private manual rule before progression starts. */
	bool ConfigureManualClearRule();

	/** 서버: 방 클리어 → Message.Room.Cleared. 클리어 규칙이나 방 BP(Manual 규칙)가 호출 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room")
	void ClearRoom();

	/** 서버: 초기 배치/방 기믹/스포너가 만든 몬스터를 방에 등록한다. 방이 사라질 때도 정리한다. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room")
	void RegisterRoomMonster(AActor* Monster);

	/** Server: register a child choice actor so Kill All waits until a choice is made. */
	void RegisterSpawnerChoice(AWHRoomSpawnerChoice* Choice);

	/** Server: select once and start the matching spawners after the specified delay. */
	bool TrySelectSpawnerGroup(int32 SpawnerNumber, float StartDelay = 0.f);

	bool HasPendingSpawnerChoice() const;
	int32 GetSelectedSpawnerNumber() const { return SelectedSpawnerNumber; }
	bool HasCombatStarted() const { return bCombatStarted; }

	/** 서버: 이 방의 Child Actor 완료 버튼 중 지정한 결과의 버튼을 켜거나 끈다. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room")
	void SetCompletionButtonsEnabled(EWHRoomCompletionResultType Result, bool bEnabled);

	/** Server: start this room's interactive Timed Combat rule once. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room|Timed Combat")
	bool TryStartTimedCombat();
	bool CanStartTimedCombat() const;

	/** 서버: 기믹의 클리어 신호로 사용 가능. 살아 있는 방 소속 몬스터를 보상/처치 기록 없이 제거하고 클리어한다. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room")
	void ClearRoomAndDespawnMonsters();

	/** 서버: 성공/포기/시간 종료를 기록하고 살아 있는 몬스터를 보상 없이 제거한 뒤 클리어한다. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room")
	void CompleteRoom(EWHRoomCompletionResultType Result);

	/** 이 방에 등록된 유효한 몬스터 (사망한 시체 포함). 서버 값이다. */
	UFUNCTION(BlueprintPure, Category = "WH|Room")
	TArray<AActor*> GetRoomMonsters() const;

	/** 살아 있는 방 소속 몬스터. 스포너의 동시 생존 수 제한에도 사용한다. 서버 값이다. */
	UFUNCTION(BlueprintPure, Category = "WH|Room")
	TArray<AActor*> GetLivingRoomMonsters() const;

	/** 서버: 규칙/방 BP가 스폰한 액터(보스 등). 방이 사라질 때(다음 층) 같이 치운다 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room")
	void AddRoomActor(AActor* Actor);

	/** 서버: 방 안의 살아 있는 플레이어 */
	TArray<APlayerState*> GetPlayersInRoom() const;

	/** 현재 방의 횃대·가로등·촛대 불꽃과 조명을 전환한다. 촛대는 실제 방 시작 후에만 켠다. */
	static void SetCaveTorchEffectsActive(AActor* RoomActor, bool bActive, bool bCandelabraStarted = false);

	/** 서버: 방 상태가 바뀔 때 (방 진행이 문을 연다) */
	FWHOnRoomStateChanged OnRoomStateChanged;
	/** 서버: 생성기가 방 배치를 마친 뒤 InitRoom이 호출될 때. */
	FWHOnRoomInitialized OnRoomInitialized;
	FWHOnRoomCombatStarted OnRoomCombatStarted;
	FWHOnRoomSpawnerGroupSelected OnRoomSpawnerGroupSelected;
	FWHOnRoomTimedCombatStartRequested OnRoomTimedCombatStartRequested;
	/** A room-specific rule can install filters before newly registered monsters participate. */
	FWHOnRoomMonsterRegistered OnRoomMonsterRegistered;

	/** 서버 전용. 방 BP의 보상 기믹은 Result == Success일 때만 보상을 지급한다. */
	UPROPERTY(BlueprintAssignable, Category = "WH|Room")
	FWHOnRoomCompleted OnRoomCompleted;
	
	// 서버: 시작 구역의 조건을 충족했을 때 호출한다.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly,
		Category = "WH|Room|Start")
	bool TryStartRoomFromTrigger();

	// 이 방이 위치 트리거를 기다리도록 설정되어 있는지 확인한다.
	bool IsStartTriggerRequired() const
	{
		return bRequireStartTrigger;
	}

	// 서버: 입장 처리는 되었지만 전투 시작을 기다리는 상태다.
	bool IsAwaitingStartTrigger() const
	{
		return bRoomStartRequested
			&& RoomState == EWHRoomStateType::Unvisited;
	}

	bool AllowsClearRewardChest() const { return bAllowClearRewardChest; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room")
	EWHRoomType RoomType = EWHRoomType::Normal;

	/** 비우면 방이 시작되자마자 클리어 (시작 방, 통로, 화톳불 방). 일반 방은 보통 Kill All Monsters */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "WH|Room")
	TObjectPtr<UWHRoomClearRule> ClearRule;
	
	// 켜면 입장 직후 시작하지 않고 시작 구역의 조건을 기다린다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Room|Start")
	bool bRequireStartTrigger = false;

	/** 일반 방 클리어 보상 상자(DA_WHDungeonConfig RoomReward) 대상인지. 자기 보상이 있는 방(예: 보물 구역이 있는 오두막)은 끈다 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room|Reward")
	bool bAllowClearRewardChest = true;

private:
	UFUNCTION()
	void OnRoomBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void BroadcastRoomMessage(FGameplayTag Channel) const;
	void FinishRoom(EWHRoomCompletionResultType Result, bool bDespawnLivingMonsters);
	void NotifyCombatStarted();
	void StartSelectedSpawnerGroup(int32 SpawnerNumber);
	void CancelSpawnerGroupStart();

	/** 이 방에 한 번이라도 들어온 플레이어 */
	TSet<TWeakObjectPtr<APlayerState>> VisitedPlayers;

	bool bInitialized = false;
	EWHRoomStateType RoomState = EWHRoomStateType::Unvisited;
	EWHRoomCompletionResultType CompletionResult = EWHRoomCompletionResultType::None;
	TArray<TWeakObjectPtr<AActor>> Monsters;
	TArray<TWeakObjectPtr<AActor>> RoomActors;
	TArray<TWeakObjectPtr<AWHRoomSpawnerChoice>> SpawnerChoices;
	FTimerHandle SpawnerGroupStartTimer;
	int32 SelectedSpawnerNumber = 0;
	bool bCombatStarted = false;
	bool bRoomStartRequested = false;
	bool bStartTriggerActivated = false;
};
