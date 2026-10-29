#pragma once

#include "CoreMinimal.h"
#include "Components/ArrowComponent.h"
#include "WHRoomSpotComponent.generated.h"

UENUM(BlueprintType)
enum class EWHRoomSpotType : uint8
{
	PlayerSpot,		// 층 시작 시 플레이어를 세우는 자리 (시작 방)
	StartFeature,	// 원소 선택 화톳불 / 시작 방 상인 (시작 방)
	PortalExit,		// 포탈에서 빠져나오는 컷신 기준 (시작 방)
	Boss,			// 보스 등장 자리 (보스 방, UWHRoomClearRule_KillBoss)
	StarterCorpse	// 1층 시작 보급 시체 (시작 방)
};

/**
 * 방 BP 안의 표시 지점. 화살표 방향 = 서는/바라보는 방향. 바닥(방 로컬 Z=0)에 둔다.
 * 게임에선 보이지 않는다.
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomSpotComponent : public UArrowComponent
{
	GENERATED_BODY()

public:
	UWHRoomSpotComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room")
	EWHRoomSpotType SpotType = EWHRoomSpotType::PlayerSpot;

	/** Room 안의 SpotType 지점들 (컴포넌트 이름 순 — 매번 같은 순서) */
	static TArray<UWHRoomSpotComponent*> FindSpots(const AActor* Room, EWHRoomSpotType Type);
};
