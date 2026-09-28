#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHRoomComponent.generated.h"

class APlayerState;
class UPrimitiveComponent;

/** 방 종류. 함정/상인/상자 방도 전부 Normal (상인·상자는 방 안에 스폰되는 액터일 뿐) */
UENUM(BlueprintType)
enum class EWHRoomType : uint8
{
	Start,		// 층 첫 방 (1층은 원소 선택)
	Normal,
	Boss,
	Bonfire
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

/**
 * UWHRoomComponent — PCG 방(ADungeonRoomBase) BP에 붙여 방 종류를 지정하고, 플레이어 입장을 알린다.
 * 서버에서 방 영역(OverlapVolume)이 폰도 감지하게 켜고, 플레이어가 들어오면 GMR Message.Room.Entered.
 * 방 입장 = 이전 방을 나간 것이라 "나감" 이벤트는 없다.
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHRoomComponent();

	UFUNCTION(BlueprintPure, Category = "WH|Room")
	EWHRoomType GetRoomType() const { return RoomType; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room")
	EWHRoomType RoomType = EWHRoomType::Normal;

private:
	UFUNCTION()
	void OnRoomBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	/** 이 방에 한 번이라도 들어온 플레이어 */
	TSet<TWeakObjectPtr<APlayerState>> VisitedPlayers;
};
