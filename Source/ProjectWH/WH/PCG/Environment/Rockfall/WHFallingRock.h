#pragma once

#include "CoreMinimal.h"
#include "WH/PCG/RoomTraps/WHRoomTrapBase.h"
#include "WHAttackBreakable.h"
#include "WHFallingRock.generated.h"

class UStaticMeshComponent;
class UBoxComponent;

UENUM(BlueprintType)
enum class EWHRockfallLandingModeType : uint8
{
	Terrain,
	DamageOnly
};

UENUM(BlueprintType)
enum class EWHRockfallStateType : uint8
{
	Inactive,
	Warning,
	Falling,
	Landed,
	Solid,
	Broken
};

USTRUCT()
struct PROJECTWH_API FWHRockfallStateStruct
{
	GENERATED_BODY()

	UPROPERTY()
	EWHRockfallStateType State = EWHRockfallStateType::Inactive;

	UPROPERTY()
	double StartedAt = 0.0;

	UPROPERTY()
	int32 Generation = 0;

	UPROPERTY()
	float VisualYaw = 0.f;

	UPROPERTY()
	bool bHasGroundMark = false;

	UPROPERTY()
	int32 BreakGeneration = 0;

	UPROPERTY()
	double BrokenAt = 0.0;

	UPROPERTY()
	FVector BreakDirection = FVector::UpVector;
};

// 착지 지점에 기준점을 고정하고, 낙하 중에만 메시를 움직인다.
UCLASS(Blueprintable)
class PROJECTWH_API AWHFallingRock : public AWHRoomTrapBase, public IWHAttackBreakable
{
	GENERATED_BODY()

public:
	AWHFallingRock();
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	FVector GetRockHalfExtent() const { return RockHalfExtent.GetAbs().ComponentMax(FVector(5.0)); }

	UFUNCTION(BlueprintPure, Category = "WH|Rockfall")
	EWHRockfallStateType GetRockState() const { return RockState.State; }

	bool IsReusableTerrain() const { return bReusableTerrain && LandingMode == EWHRockfallLandingModeType::Terrain; }

	// 서버의 기믹 제어에서도 사용할 수 있는 명시적인 파괴 요청이다.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Rockfall")
	bool BreakRock(FVector Direction);

	virtual bool NotifyAttackHit(AActor* Attacker, const FVector& HitLocation,
		const FVector& AttackDirection) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void StartBehavior() override;
	virtual void StopBehavior() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Rockfall")
	TObjectPtr<UStaticMeshComponent> RockMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Rockfall")
	TObjectPtr<UStaticMeshComponent> WarningMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Rockfall")
	TObjectPtr<UBoxComponent> TerrainBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Rockfall")
	TObjectPtr<UStaticMeshComponent> GroundMarkMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall")
	EWHRockfallLandingModeType LandingMode = EWHRockfallLandingModeType::Terrain;

	// 실제 크기는 이 값의 두 배다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall")
	FVector RockHalfExtent = FVector(120.0, 120.0, 100.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall", meta = (ClampMin = "0.1"))
	float WarningDuration = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall", meta = (ClampMin = "0.1"))
	float FallDuration = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall", meta = (ClampMin = "10.0"))
	float FallHeight = 1000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall", meta = (ClampMin = "0.1", EditCondition = "LandingMode == EWHRockfallLandingModeType::DamageOnly"))
	float DamageOnlyLifetime = 0.4f;

	// 지형형에서만 사용한다. 공격형과 기존 일회성 낙석의 기본 동작은 유지한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Reuse")
	bool bReusableTerrain = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Reuse", meta = (ClampMin = "0.1"))
	float RespawnDelay = 2.5f;

	// AI가 윗면에 올라갈 필요가 없는 발판은 경로 차단 영역으로만 반영한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Reuse")
	bool bNavigationObstacleOnly = false;

	// 비워 두면 공격 접점은 파괴를 거부한다. 보스 공격 연결은 별도 작업이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Break")
	TSubclassOf<AActor> AllowedBreakerClass;

	// 장식 파편은 클라이언트에서만 실행한다. 늦게 받은 과거 파괴는 재생하지 않는다.
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Rockfall|Visual")
	void ReceiveRockBroken(FVector Direction);

private:
	void BeginFalling();
	void LandRock();
	void ApplyImpactDamage();
	void TryEnableTerrainCollision();
	void RefreshGeometry();
	void ApplyState();
	void UpdateRockVisual();
	double GetServerTime() const;
	void ChangeRockState(EWHRockfallStateType NewState);
	void CommitRockState(FWHRockfallStateStruct NewState);
	void BeginCycle();
	void SleepIfStable();
	bool IsOwningRoomActive() const;
	void SpawnBreakDebris();
	void UpdateBreakDebris();
	void ClearBreakDebris();

	UFUNCTION()
	void OnRep_RockState();

	UPROPERTY(ReplicatedUsing = OnRep_RockState)
	FWHRockfallStateStruct RockState;

	FVector MeshOrigin = FVector::ZeroVector;
	FVector VisualScale = FVector::OneVector;
	FTimerHandle WarningTimerHandle;
	FTimerHandle TerrainTimerHandle;
	FTimerHandle RespawnTimerHandle;
	FTimerHandle DormancyTimerHandle;
	bool bAllowImpactDamage = false;
	bool bEndingPlay = false;
	bool bCyclesEnabled = false;
	bool bReceivedInitialState = false;
	int32 LastVisualizedBreakGeneration = 0;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BreakDebris;
	TArray<FVector> DebrisStartPositions;
	TArray<FVector> DebrisVelocities;
	double DebrisStartedAt = 0.0;
};
