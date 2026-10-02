#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHBossArena.generated.h"

class UBoxComponent;
class AWHCharacter;

DECLARE_MULTICAST_DELEGATE(FWHBossArenaPlayersChanged);

UCLASS()
class PROJECTWH_API AWHBossArena : public AActor
{
	GENERATED_BODY()

public:
	AWHBossArena();

	// 서버에서 플레이어 목록이 변경되었을 때 호출
	FWHBossArenaPlayersChanged OnPlayersChanged;

	// 특정 플레이어가 현재 영역에 오버랩되어 있는지 검증
	bool ContainsPlayer(const AWHCharacter* Player) const;
	// 생존해 있는 플레이어들 선별
	void GetAlivePlayers(TArray<AWHCharacter*>& OutPlayers) const;

	// 아레나가 생성되거나 초기화될 때, 이미 영역 안에 있는 플레이어를 목록에 반영
	// 이 함수에서는 OnPlayersChanged를 호출하지 않음
	void RefreshOverlappingPlayers();

protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(
		const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss|Arena")
	TObjectPtr<UBoxComponent> AreaBox;

private:
	TSet<TWeakObjectPtr<AWHCharacter>> PlayersInArea;

	UFUNCTION()
	void HandleBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void HandleEndOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);
};