//WHRoomLightOrb.h

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHRoomLightOrb.generated.h"

class USceneComponent;
class USplineComponent;

/** 구슬의 이동 방식. */
UENUM(BlueprintType)
enum class EWHLightOrbMovementMode : uint8
{
	SplinePatrol UMETA(DisplayName = "Spline Patrol"),	//부모 방의 스플라인을 따라 순회
	Stationary UMETA(DisplayName = "Stationary")	// 배치한 위치에 고정
};


/**
 * 방 BP의 Child Actor로 배치하는 이동 광원.
 * 이동 경로는 부모 방의 태그된 Spline Component를 사용한다.
 */
UCLASS(Blueprintable)
class PROJECTWH_API AWHRoomLightOrb : public AActor
{
	GENERATED_BODY()

public:
	AWHRoomLightOrb();

	virtual void Tick(float DeltaSeconds) override;

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 실제 구슬 위치. 추후 효과 범위 판정에도 이 위치를 사용한다. */
	UFUNCTION(BlueprintPure, Category = "WH|Light Orb")
	FVector GetOrbWorldLocation() const;

protected:
	virtual void BeginPlay() override;
	
	/** BP의 Class Defaults에서 이동 방식을 선택한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Replicated,
		Category = "WH|Light Orb")
	EWHLightOrbMovementMode MovementMode =
		EWHLightOrbMovementMode::SplinePatrol;

	/** 방에 고정되는 액터 기준점. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly,
		Category = "WH|Light Orb")
	TObjectPtr<USceneComponent> OrbAnchorRoot;

	/** 구슬 메시와 Point Light를 이 컴포넌트 아래에 배치한다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly,
		Category = "WH|Light Orb")
	TObjectPtr<USceneComponent> MovingOrbRoot;

	/** 부모 방의 Spline Component에 붙일 Component Tag. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "WH|Light Orb")
	FName RouteComponentTag = TEXT("LightRoute");

	/** 기본 단위 기준 cm/s. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Replicated,
		Category = "WH|Light Orb",
		meta = (ClampMin = "0.0", UIMin = "0.0"))
	float PatrolSpeed = 150.f;

	/** 경로 시작점에서 얼마나 진행한 위치로 시작할지 지정한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Replicated,
		Category = "WH|Light Orb",
		meta = (ClampMin = "0.0", UIMin = "0.0"))
	float InitialPatrolDistance = 0.f;

private:
	bool FindPatrolSpline();

	TWeakObjectPtr<USplineComponent> PatrolSpline;

	UPROPERTY(Replicated)
	double OrbitStartServerTime = 0.0;

	UPROPERTY(Replicated)
	bool bOrbitReady = false;

	float MissingRouteSeconds = 0.f;
	bool bRouteErrorLogged = false;
};