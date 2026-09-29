#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "WHRoomComponent.generated.h"

class APlayerState;
class UPrimitiveComponent;
class UWHRoomClearRule;
class UWHRoomComponent;

/** 방 종류. 함정/상인/상자 방도 전부 Normal (상인·상자는 방 안에 스폰되는 액터일 뿐) */
UENUM(BlueprintType)
enum class EWHRoomType : uint8
{
	Start,		// 층 첫 방 (1층은 원소 선택)
	Normal,
	Boss,
	Bonfire
};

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
};

DECLARE_MULTICAST_DELEGATE_OneParam(FWHOnRoomStateChanged, UWHRoomComponent* /*Room*/);

/**
 * UWHRoomComponent — PCG 방(ADungeonRoomBase) BP에 붙여 방 종류와 클리어 조건을 지정한다.
 * - 플레이어 입장 → GMR Message.Room.Entered (방 입장 = 이전 방을 나간 것이라 "나감" 이벤트는 없다)
 * - 방 진행(UWHRoomProgression)이 층 생성 후 InitRoom → 파티가 들어오면 StartRoom → 클리어 규칙 → ClearRoom
 * - 문 있는 층: 규칙대로. 뚫린 통로 층: 누가 처음 들어오면 바로 클리어.
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHRoomComponent();

	UFUNCTION(BlueprintPure, Category = "WH|Room")
	EWHRoomType GetRoomType() const { return RoomType; }

	/** 서버 값 */
	UFUNCTION(BlueprintPure, Category = "WH|Room")
	EWHRoomStateType GetRoomState() const { return RoomState; }

	/** 서버: 층 생성 직후 방 진행이 호출. bLockedRooms = 문 있는 층, Monsters = 이 방에 생성된 몬스터 */
	void InitRoom(bool bInLockedRooms, const TArray<AActor*>& InMonsters);

	/** 서버: 파티가 들어와 방 시작 → Message.Room.Started, 클리어 규칙 시작 (규칙이 없으면 바로 클리어) */
	void StartRoom();

	/** 서버: 방 클리어 → Message.Room.Cleared. 클리어 규칙이나 방 BP(Manual 규칙)가 호출 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room")
	void ClearRoom();

	/** 이 방에 생성된 몬스터 (죽거나 사라진 것 포함) */
	UFUNCTION(BlueprintPure, Category = "WH|Room")
	TArray<AActor*> GetRoomMonsters() const;

	/** 서버: 규칙/방 BP가 스폰한 액터(보스 등). 방이 사라질 때(다음 층) 같이 치운다 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Room")
	void AddRoomActor(AActor* Actor);

	/** 서버: 방 안의 살아 있는 플레이어 */
	TArray<APlayerState*> GetPlayersInRoom() const;

	/** 서버: 방 상태가 바뀔 때 (방 진행이 문을 연다) */
	FWHOnRoomStateChanged OnRoomStateChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room")
	EWHRoomType RoomType = EWHRoomType::Normal;

	/** 비우면 방이 시작되자마자 클리어 (시작 방, 통로, 화톳불 방). 일반 방은 보통 Kill All Monsters */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "WH|Room")
	TObjectPtr<UWHRoomClearRule> ClearRule;

private:
	UFUNCTION()
	void OnRoomBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void BroadcastRoomMessage(FGameplayTag Channel) const;

	/** 이 방에 한 번이라도 들어온 플레이어 */
	TSet<TWeakObjectPtr<APlayerState>> VisitedPlayers;

	bool bInitialized = false;
	bool bLockedRooms = true;
	EWHRoomStateType RoomState = EWHRoomStateType::Unvisited;
	TArray<TWeakObjectPtr<AActor>> Monsters;
	TArray<TWeakObjectPtr<AActor>> RoomActors;
};
