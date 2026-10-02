#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHBonfire.generated.h"

class UStaticMeshComponent;
class UWHBonfireComponent;
class ULevelSequence;

/** 컷신 종류 (각 클라 화면에서만 재생) */
UENUM(BlueprintType)
enum class EWHBonfireCutsceneType : uint8
{
	Revive,		// Bonfire 진입 시 사망자가 있을 때
	Collapse,	// 방 제한 시간 종료 → 붕괴
	PortalEnter,	// 층 전환: 화톳불 방 포탈로 들어감 (DA_WHDungeonConfig)
	PortalExit		// 층 시작: 시작 방에서 빠져나옴 (DA_WHDungeonConfig)
};

/**
 * AWHBonfire — 화톳불 상호작용 및 컷신 기준 액터. 레벨(PCG)이 배치/스폰한다.
 * Rest 화톳불 방 입장은 UWHRoomComponent가 감지한다.
 * ElementSelect 화톳불은 1층 시작 방에서 원소 선택에 사용한다.
 */
UCLASS()
class PROJECTWH_API AWHBonfire : public AActor
{
	GENERATED_BODY()

public:
	AWHBonfire();

	ULevelSequence* GetCutsceneSequence(EWHBonfireCutsceneType Type) const;

protected:
	/**
	 * 컷신 시퀀스. 화톳불 위치/회전을 원점으로 재생되므로(Transform Origin) 시퀀스는 화톳불 기준으로 만들면 방마다 재사용된다.
	 * 비어 있으면 컷신 없이 진행 (부활은 제자리 역 디졸브만).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Bonfire|Cutscene")
	TSoftObjectPtr<ULevelSequence> ReviveSequence;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Bonfire|Cutscene")
	TSoftObjectPtr<ULevelSequence> CollapseSequence;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Bonfire")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Bonfire")
	TObjectPtr<UWHBonfireComponent> BonfireComponent;
};
