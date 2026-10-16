//WHRoomLightOrb.h

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AbilitySystemInterface.h"
#include "WHRoomLightOrb.generated.h"

class USceneComponent;
class USplineComponent;
class USphereComponent;
class UBoxComponent;
class UAbilitySystemComponent;
class UWHCharacterAttributeSet;
struct FOnAttributeChangeData;
struct FActiveGameplayEffectsContainer;
struct FGameplayEffectSpec;
class UWHRoomComponent;
class AWHRoomLightOrb;

USTRUCT(BlueprintType)
struct FWHOrbHealthViewStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	bool bReady = false;

	UPROPERTY(BlueprintReadOnly)
	bool bDamageable = false;

	UPROPERTY(BlueprintReadOnly)
	bool bBroken = false;

	UPROPERTY(BlueprintReadOnly)
	float Current = 0.f;

	UPROPERTY(BlueprintReadOnly)
	float Maximum = 0.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FWHOrbHealthViewChanged,
	AWHRoomLightOrb*, Orb,
	const FWHOrbHealthViewStruct&, View);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
	FWHOrbBroken,
	AWHRoomLightOrb*, Orb);

/** 구슬의 이동 방식. */
UENUM(BlueprintType)
enum class EWHLightOrbMovementMode : uint8
{
	SplinePatrol UMETA(DisplayName = "Spline Patrol"),	//부모 방의 스플라인을 따라 순회
	Stationary UMETA(DisplayName = "Stationary"),	// 배치한 위치에 고정
	FollowPlayer UMETA(DisplayName = "Follow Player"),
	FleePlayer UMETA(DisplayName = "Flee Player"),
	FollowMonster UMETA(DisplayName = "Follow Monster")
};

UENUM(BlueprintType)
enum class EWHLightOrbRailAxis : uint8
{
	None,
	X,
	Y
};


/**
 * 방 BP의 Child Actor로 배치하는 이동 광원.
 * 이동 경로는 부모 방의 태그된 Spline Component를 사용한다.
 */
UCLASS(Blueprintable)
class PROJECTWH_API AWHRoomLightOrb
	: public AActor, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AWHRoomLightOrb();
	
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	virtual void Tick(float DeltaSeconds) override;

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 실제 구슬 위치. 추후 효과 범위 판정에도 이 위치를 사용한다. */
	UFUNCTION(BlueprintPure, Category = "WH|Light Orb")
	FVector GetOrbWorldLocation() const;
	
	/** 조건부 구슬의 이동을 서버에서 시작한다. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Light Orb")
	void ActivateOrb();

	/**
	 * 구슬에 직접 피해를 준다. 서버에서만 유효하다.
	 * 현재 무기 시스템이 이 함수를 자동 호출하는 것은 아니다.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Light Orb")
	float ApplyOrbDamage(float DamageAmount);

	UFUNCTION(BlueprintPure, Category = "WH|Light Orb")
	float GetCurrentHealth() const { return CurrentHealth; }

	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent,	class AController* EventInstigator,	AActor* DamageCauser) override;
	
	UFUNCTION(BlueprintPure, Category = "WH|Light Orb|UI")
	FWHOrbHealthViewStruct GetOrbHealthView() const { return HealthView; }

	UFUNCTION(BlueprintPure, Category = "WH|Light Orb|UI")
	bool CanDisplayOrbHealth() const
	{
		return HealthView.bReady && HealthView.bDamageable && !HealthView.bBroken;
	}

	UPROPERTY(BlueprintAssignable, Category = "WH|Light Orb|UI")
	FWHOrbHealthViewChanged OnOrbHealthViewChanged;

	// 서버에서 실제 파괴가 확정됐을 때만 발생합니다.
	UPROPERTY(BlueprintAssignable, Category = "WH|Light Orb|Break")
	FWHOrbBroken OnOrbBroken;
	
	/** 서버에서 상호작용으로 파괴할 수 있는지 확인한다. */
	bool CanBreakByInteraction() const;

	/** 기존 파괴 처리를 상호작용으로 실행한다. */
	void BreakByInteraction();

protected:
	/** 자식 구슬이 이동 방식을 선택적으로 재정의한다. */
	virtual void UpdateOrbMovement(float DeltaSeconds);

	virtual void BeginPlay() override;
	
	virtual void EndPlay(
	const EEndPlayReason::Type EndPlayReason) override;
	
	AActor* FindMovementTarget() const;


	UPROPERTY(VisibleAnywhere, BlueprintReadOnly,
		Category = "WH|Light Orb|Health")
	TObjectPtr<UAbilitySystemComponent> OrbAbilitySystem;

	UPROPERTY()
	TObjectPtr<UWHCharacterAttributeSet> OrbAttributes;

	/** 접촉으로 이동을 시작할지 선택한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "WH|Light Orb|Activation")
	bool bEnableContactActivation = true;

	/** 이 구슬이 파괴되면 이동을 시작시킬 다른 구슬들. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly,
		Category = "WH|Light Orb|Activation")
	TArray<TObjectPtr<AWHRoomLightOrb>> ActivateOnBreak;
	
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
	
	/** 특정 액터와 접촉했을 때 이동을 시작하는 감지 영역. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Light Orb")
	TObjectPtr<USphereComponent> ActivationTrigger;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Light Orb|Movement",
		meta = (ClampMin = "0.0"))
	float MoveSpeed = 150.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Light Orb|Movement",
		meta = (ClampMin = "0.0"))
	float StopDistance = 120.f;

	/** 도망 모드에서 이 거리 안에 플레이어가 있을 때만 이동한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Light Orb|Movement",
		meta = (ClampMin = "0.0"))
	float FleeDetectionRadius = 900.f;

	/** 최초 배치점에서 구슬이 벗어날 수 있는 최대 수평 거리. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Light Orb|Movement",
		meta = (ClampMin = "0.0"))
	float MaxTravelRadius = 1000.f;

	/** 참이면 접촉 또는 ActivateOrb 호출 전까지 추적/도망 이동을 하지 않는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Light Orb|Activation")
	bool bStartInactive = false;

	/** 지정하면 이 클래스의 액터와 접촉했을 때만 활성화한다. 비우면 모든 액터가 대상이다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Light Orb|Activation")
	TSubclassOf<AActor> ActivationActorClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Light Orb|Health")
	bool bCanBeDestroyed = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Light Orb|Health",
		meta = (ClampMin = "1.0"))
	float MaxHealth = 100.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "WH|Light Orb|Health")
	float CurrentHealth = 100.f;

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
	
	/** FollowPlayer일 때만 적용할 레일 방향. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Light Orb|Laser")
	EWHLightOrbRailAxis RailAxis = EWHLightOrbRailAxis::None;

	/** 레이저 외형과 별개의 실제 접촉 영역. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Light Orb|Laser")
	TObjectPtr<UBoxComponent> LaserHitBox;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Light Orb|Laser")
	bool bLaserDealsDamage = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Light Orb|Laser",
		meta = (ClampMin = "0.0"))
	float LaserDamage = 30.f;

	/** 이 구체가 깨졌을 때 같은 방에서 제거할 Child Actor의 Actor Tag. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Light Orb|Break")
	FName DestroyRoomChildTagOnBreak = NAME_None;

	/** 이 구체가 깨지면 부모 방을 클리어할지. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Light Orb|Break")
	bool bClearRoomOnBreak = false;
	
	/** 방이 완료되면 이 구슬을 제거한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "WH|Light Orb|Cleanup")
	bool bDestroyOnRoomClear = false;
	
	/** 구슬 파괴로 방을 완료할 때 살아 있는 몬스터도 제거한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Light Orb|Break",
		meta = (EditCondition = "bClearRoomOnBreak"))
	bool bDespawnMonstersOnClear = false;

	UFUNCTION()
	void OnLaserBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);
	
	/** 현재 방의 살아 있는 몬스터가 남아 있으면 구슬 피해를 차단한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Light Orb|Break")
	bool bRequireRoomMonstersDefeatedBeforeBreak = false;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
	Category = "WH|Light Orb|Laser")
	bool bSpawnMonstersOnLaserContact = false;

	/** 호출할 몬스터 스포너 컴포넌트의 Component Tag. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Light Orb|Laser")
	FName LaserContactSpawnerTag = NAME_None;

private:
	/** 방 클리어용 구슬은 방 진행 중에만 피해를 허용한다. */
	bool IsRoomBreakAllowed() const;

	/** 무기가 GAS에 직접 적용하는 효과도 같은 조건으로 검사한다. */
	bool CanApplyOrbGameplayEffect(
		const FActiveGameplayEffectsContainer& Container,
		const FGameplayEffectSpec& Spec) const;

	/** 현재 레이저가 피해를 줄 수 있는 상태인지 검사한다. */
	bool CanLaserDealDamage() const;

	/** 한 번의 접촉에서 같은 플레이어에게 중복 피해를 주지 않는다. */
	void ApplyLaserDamageOnce(AActor* TargetActor);

	/** 이동 구간과 현재 위치의 접촉을 서버에서 검사한다. */
	void UpdateLaserDamage(const FVector& PreviousBoxLocation);

	/** 현재 접촉 중인 플레이어. 서버에서만 사용한다. */
	TSet<TWeakObjectPtr<AActor>> LaserContacts;
	
	bool FindPatrolSpline();

	TWeakObjectPtr<USplineComponent> PatrolSpline;

	UPROPERTY(Replicated)
	double OrbitStartServerTime = 0.0;

	UPROPERTY(Replicated)
	bool bOrbitReady = false;

	float MissingRouteSeconds = 0.f;
	bool bRouteErrorLogged = false;
	
	void HandleOrbHealthChanged(const FOnAttributeChangeData& Data);
	void BreakOrb();

	bool bBreakHandled = false;
	
	/** 피해 처리가 끝난 뒤 파괴를 실행하기 위한 예약 상태. */
	bool bBreakQueued = false;

	FTimerHandle OrbBreakTimerHandle;
	
	/** 종료가 시작된 구슬에 후속 효과가 적용되지 않도록 한다. */
	bool bOrbEndingPlay = false;
	
	void TickDynamicMovement(float DeltaSeconds);

	UFUNCTION()
	void OnActivationOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UPROPERTY(Replicated)
	bool bMovementActive = true;

	/** 서버가 계산한 실제 구슬 위치. 자식 컴포넌트 위치는 액터 이동 복제로 전달되지 않는다. */
	UPROPERTY(Replicated)
	FVector ReplicatedOrbLocation = FVector::ZeroVector;

	UPROPERTY(Replicated)
	bool bOrbLocationReady = false;
	
	void BindRoomClearCleanup();
	void HandleRoomStateChanged(UWHRoomComponent* Room);

	TWeakObjectPtr<UWHRoomComponent> CleanupRoom;
	
	UPROPERTY(ReplicatedUsing = OnRep_HealthView)
	FWHOrbHealthViewStruct HealthView;

	UFUNCTION()
	void OnRep_HealthView();

	void PublishHealthView();
	
	TSet<TWeakObjectPtr<AActor>> LaserSpawnContacts;

	void TrySpawnLaserContactMonsters();
};
