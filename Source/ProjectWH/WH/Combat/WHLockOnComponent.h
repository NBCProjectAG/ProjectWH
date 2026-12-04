#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHLockOnComponent.generated.h"

class APlayerController;
class UUserWidget;
class UWidgetComponent;

/**
 * UWHLockOnComponent — 플레이어 캐릭터의 락온 (휠 클릭으로 걸고 휠로 좌우 전환).
 * 대상 고르기·해제·카메라 추적은 본인 클라이언트가 하고, 고른 대상만 서버로 보낸다 (서버는 공격 조준에 쓴다).
 * 설계: ProjectWH-Docs/gameplay/LOCK_ON.md
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHLockOnComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHLockOnComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 본인 클라: 걸려 있으면 풀고, 아니면 정면에서 대상을 찾아 건다 */
	void ToggleLockOn();

	/** 본인 클라: 화면에서 지금 대상의 오른쪽(Direction > 0) / 왼쪽 대상으로 옮긴다 */
	void SwitchTarget(float Direction);

	/** 락온 대상 (서버는 본인 클라가 보낸 값). 죽었으면 null */
	AActor* GetLockTarget() const;
	static const FName TargetAnchorTag;
	static FVector GetTargetPoint(const AActor* Target);

	bool IsLockedOn() const { return GetLockTarget() != nullptr; }

	/** 애니메이션용 락온 여부. 본인 클라·서버는 실제 대상, 다른 플레이어 화면은 서버가 복제한 값 */
	bool IsLockedOnForAnimation() const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 살아 있는 몬스터·보스인지 */
	static bool IsLockableActor(const AActor* Actor);

protected:
	/** 걸 수 있는 최대 거리 (cm). 걸린 뒤 이 거리의 MaxDistanceBreakScale배를 넘으면 풀린다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn", meta = (ClampMin = "100.0"))
	float MaxLockDistance = 2500.f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn", meta = (ClampMin = "1.0"))
	float MaxDistanceBreakScale = 1.2f;

	/** 걸 때 먼저 보는 화면 정면 원뿔 (반각, 도). 이 안의 가장 가까운 적을 고르고, 없으면 화면 안에서 중앙에 가장 가까운 적 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn", meta = (ClampMin = "1.0", ClampMax = "90.0"))
	float AcquireConeAngle = 30.f;

	/** 대상이 화면 중앙에서 이 각도(도)를 넘어가면 카메라가 따라간다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float CameraDeadZoneAngle = 12.f;

	/** 따라가기 시작하면 대상이 중앙에서 이 각도 안으로 들어올 때까지 돈다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float CameraRecenterAngle = 3.f;

	/** 따라가는 회전 보간 속도 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn", meta = (ClampMin = "0.1"))
	float CameraTrackSpeed = 6.f;

	/** 대상을 볼 때 카메라를 더 내려다보는 각도 (도, 음수 = 아래). 캐릭터가 화면 아래쪽에 함께 담긴다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn")
	float CameraPitchOffset = -10.f;

	/** 락온 중 카메라 피치 범위 (도, 음수 = 아래). 가까운 적에게 수직으로 꺾이는 걸 막는다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn", meta = (ClampMin = "-89.0", ClampMax = "0.0"))
	float LockPitchMin = -35.f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn", meta = (ClampMin = "-89.0", ClampMax = "89.0"))
	float LockPitchMax = 5.f;

	/** 걸린 뒤 벽에 가려져도 이 시간(초) 동안은 유지 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn", meta = (ClampMin = "0.0"))
	float LostSightGraceTime = 2.f;

	/** 대상이 죽으면 그 자리에서 이 반경(cm) 안의 가장 가까운 적으로 옮긴다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn", meta = (ClampMin = "0.0"))
	float AutoSwitchRadius = 1200.f;

	/** 대상 위에 띄우는 표시 (화면 공간 위젯) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn")
	TSubclassOf<UUserWidget> MarkerWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn")
	FVector2D MarkerDrawSize = FVector2D(48.f, 48.f);

	/** 표시 위치: 대상 캡슐 중심에서 위로 (cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|LockOn")
	float MarkerHeightOffset = 0.f;

private:
	UFUNCTION(Server, Reliable)
	void Server_SetLockTarget(AActor* NewTarget, int32 SwitchDirection);

	void SetLockTarget(AActor* NewTarget, int32 SwitchDirection = 0);

	/** 서버: Message.Combat.LockOnChanged (튜토리얼 목표 감지) */
	void BroadcastLockOnChanged(int32 SwitchDirection = 0) const;

	/** 화면 정면에서 고르기 (8) */
	AActor* FindInitialTarget() const;

	/** 죽은 대상 자리 근처에서 고르기 (3) */
	AActor* FindNearestTo(const FVector& Location, const AActor* Exclude) const;

	/** 거리·생존·화면 안·가림 조건을 통과한 적들 */
	void GatherCandidates(TArray<AActor*>& OutCandidates) const;

	bool IsOnScreen(const AActor* Target) const;
	bool HasLineOfSight(const AActor* Target) const;
	

	void TrackCamera(float DeltaTime);

	APlayerController* GetLocalController() const;

	void ShowMarker(AActor* Target);
	void HideMarker();

	TWeakObjectPtr<AActor> LockTarget;

	/** 서버 → 다른 플레이어: 락온 중인지 (대상을 바라보며 걷는 애니메이션) */
	UPROPERTY(Replicated)
	bool bReplicatedLockedOn = false;

	/** 서버: 대상이 바뀐 뒤 복제 값 갱신, 락온이면 전투 상태로 (지팡이 든 이동) */
	void OnServerLockTargetChanged();

	/** 대상이 마지막으로 보인 위치·시간 (죽음 자동 전환, 가림 유지) */
	FVector LastTargetLocation = FVector::ZeroVector;
	float LastSeenTime = 0.f;
	bool bTrackingCamera = false;

	UPROPERTY(Transient)
	TObjectPtr<UWidgetComponent> MarkerComponent;
};
