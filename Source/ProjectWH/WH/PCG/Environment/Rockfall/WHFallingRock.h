#pragma once

#include "CoreMinimal.h"
#include "WH/PCG/RoomTraps/WHRoomTrapBase.h"
#include "WHAttackBreakable.h"
#include "WH/PCG/Environment/Breakables/WHBreakTypes.h"
#include "WHFallingRock.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class UWHBreakableComponent;
class UStaticMesh;

USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRockMeshVariantStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall")
	TObjectPtr<UStaticMesh> Mesh = nullptr;

	// 기존 공통 외형 배율에 추가로 곱한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall")
	FVector ScaleMultiplier = FVector::OneVector;

	// 기존 공통 위치 보정에 추가로 더한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall")
	FVector Offset = FVector::ZeroVector;
};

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
	
	UPROPERTY()
	int32 MeshVariantIndex = INDEX_NONE;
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
	
	// 실제 게임플레이에서 사용하는 파괴 요청 접점이다.
	UFUNCTION(
		BlueprintCallable,
		BlueprintAuthorityOnly,
		Category = "WH|Rockfall|Break")
	bool TryBreakByRequest(const FWHBreakRequestStruct& Request);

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
	
	UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category = "WH|Rockfall|Break")
	TObjectPtr<UWHBreakableComponent> Breakable;
	
	// 콜리전 크기를 기준으로 외형에만 적용하는 추가 배율이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Visual")
	FVector RockVisualScaleMultiplier = FVector::OneVector;

	// 외형만 이동한다. Z를 음수로 주면 바닥에 더 깊게 박힌다.
	UPROPERTY( EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Visual")
	FVector RockVisualOffset = FVector::ZeroVector;
	
	// 새로 낙하할 때 하나를 선택하고, 착지 후에도 그대로 사용한다.
	// 비워 두면 기존 RockMesh의 메시를 사용한다.
	UPROPERTY(EditAnywhere,	BlueprintReadOnly, Category = "WH|Rockfall|Visual",	meta = (DisplayName = "Rock Mesh Variants"))
	TArray<FWHRockMeshVariantStruct> RockMeshOptions;

	// 에디터 미리보기에만 사용한다. 플레이 중에는 서버가 선택한다.
	UPROPERTY(EditAnywhere,	BlueprintReadOnly, Category = "WH|Rockfall|Visual", meta = (ClampMin = "0"))
	int32 PreviewMeshVariantIndex = 0;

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
	const FWHRockMeshVariantStruct* GetSelectedRockMeshOption() const;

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
	
	// 조건 검사를 통과한 요청만 실제 파괴를 실행한다.
	bool ExecuteBreak(FVector Direction);
	
	int32 SelectRandomRockMeshIndex() const;
	void ApplySelectedRockMesh();
};
