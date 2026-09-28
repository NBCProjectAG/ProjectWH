#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHBonfire.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UWHBonfireComponent;

/**
 * AWHBonfire — 화톳불. 레벨(PCG)이 배치/스폰한다.
 * - Rest(각 층 마지막 방): RoomTrigger에 생존자가 들어오면 층 클리어 → Bonfire 페이즈 (AWHGameMode::NotifyBonfireRoomEntered)
 *   RoomTrigger 크기는 방에 맞게 BP/레벨에서 조절한다.
 * - ElementSelect(1층 첫 방): 원소 선택. RoomTrigger는 쓰지 않는다.
 */
UCLASS()
class PROJECTWH_API AWHBonfire : public AActor
{
	GENERATED_BODY()

public:
	AWHBonfire();

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Bonfire")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** 화톳불 방 영역 (Rest일 때만 사용) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Bonfire")
	TObjectPtr<UBoxComponent> RoomTrigger;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Bonfire")
	TObjectPtr<UWHBonfireComponent> BonfireComponent;

private:
	UFUNCTION()
	void OnRoomTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
};
