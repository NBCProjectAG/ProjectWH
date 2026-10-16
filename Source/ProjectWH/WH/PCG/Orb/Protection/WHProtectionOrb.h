#pragma once

#include "CoreMinimal.h"
#include "WH/PCG/Orb/WHRoomLightOrb.h"
#include "GameplayEffectTypes.h"
#include "WHProtectionOrb.generated.h"

class UAbilitySystemComponent;
class UPrimitiveComponent;
class USphereComponent;
class AWHProtectionOrb;
struct FCollisionQueryParams;

UENUM(BlueprintType)
enum class EWHOrbProtectionModeType : uint8
{
	Shield,
	Companion
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FWHProtectionBroken,
	AActor*, ProtectedActor,
	AWHProtectionOrb*, SourceOrb);

/** 지정한 한 대상에게 보호를 공급한다. 기존 방이나 BP에 자동 적용하지 않는다. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHProtectionOrb : public AWHRoomLightOrb
{
	GENERATED_BODY()

public:
	AWHProtectionOrb();
	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 서버에서 지정한다. nullptr는 보호 대상 연결만 해제한다. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Orb Protection")
	bool BindProtectedActor(AActor* NewTarget);

	/** 출처별 중단 요청. 여러 컴포넌트가 같은 액터에 있어도 독립적으로 해제한다. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Orb Protection")
	void SetSuppressionSource(UObject* Source, bool bSuppress);

	UFUNCTION(BlueprintPure, Category = "WH|Orb Protection")
	AActor* GetProtectedActor() const { return ProtectedActor.Get(); }

	UFUNCTION(BlueprintPure, Category = "WH|Orb Protection")
	bool IsProtectionActive() const { return bProtectionActive; }

	float GetProtectionBodyRadius() const;

	/** 공격 담당자가 자기 실드를 근접/직선 공격 쿼리에서 제외할 때 호출한다. */
	static void AddOwnProtectionToIgnoreList(
		const AActor* Attacker, FCollisionQueryParams& QueryParams);

	/** 공격 액터 초기화 이후 호출한다. 자체 Trace를 쓰는 공격에는 위 함수도 필요하다. */
	static void RegisterOutgoingAttack(AActor* AttackActor, const AActor* Attacker);

	/** 실제 구슬 파괴만 통지하는 서버 접점. 대상 사망/방 정리는 포함하지 않는다. */
	UPROPERTY(BlueprintAssignable, Category = "WH|Orb Protection")
	FWHProtectionBroken OnProtectionBroken;
	
	/** Suppressor 접촉에 의한 소모. 체력 파괴 이벤트는 발생시키지 않는다. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly,
		Category = "WH|Orb Protection")
	bool ConsumeBySuppressor();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void UpdateOrbMovement(float DeltaSeconds) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Orb Protection")
	EWHOrbProtectionModeType ProtectionMode = EWHOrbProtectionModeType::Companion;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Orb Protection")
	bool bFollowProtectedActor = true;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Orb Protection")
	FVector CompanionOffset = FVector(120.f, 0.f, 80.f);

	UPROPERTY(EditDefaultsOnly, Category = "WH|Orb Protection", meta = (ClampMin = "1.0"))
	float ShieldRadius = 150.f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Orb Protection", meta = (ClampMin = "1.0"))
	float CompanionRadius = 35.f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Orb Protection")
	bool bDestroyWithProtectedActor = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Orb Protection")
	TObjectPtr<USphereComponent> ProtectionBody;
	
	/** 구슬이 스스로 보호 대상을 찾는다. */
	UPROPERTY(EditAnywhere, Category = "WH|Orb Protection|Target")
	bool bAutoFindProtectedActor = true;

	/** 특정 대상을 지정할 때 사용한다. 비워 두면 자동 검색한다. */
	UPROPERTY(EditInstanceOnly, Category = "WH|Orb Protection|Target")
	TObjectPtr<AActor> PreferredProtectionTarget;

	/**
	 * 지정하면 이 클래스의 액터 중 보호 가능한 대상을 검색한다.
	 * 비워 두면 기존 Follow Monster / Follow Player 설정을 사용한다.
	 */
	UPROPERTY(EditAnywhere, Category = "WH|Orb Protection|Target")
	TSubclassOf<AActor> ProtectionTargetClass;

private:
	UPROPERTY(ReplicatedUsing = OnRep_ProtectedActor)
	TObjectPtr<AActor> ProtectedActor;

	UPROPERTY(ReplicatedUsing = OnRep_ProtectionActive)
	bool bProtectionActive = false;

	TWeakObjectPtr<UAbilitySystemComponent> AppliedASC;
	FActiveGameplayEffectHandle AppliedHandle;
	TSet<TWeakObjectPtr<UObject>> Suppressors;
	TWeakObjectPtr<UPrimitiveComponent> IgnoredTargetRoot;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> IgnoredProjectileRoots;
	FDelegateHandle ActorSpawnHandle;
	bool bAddedTargetMoveIgnore = false;
	bool bHasTargetBinding = false;
	bool bEnding = false;
	bool bRefreshing = false;
	bool IsFriendlyProtectionActor(const AActor* OtherActor) const;

	void RefreshProtection();
	void ClearProtection();
	void SetProtectionActive(bool bActive);
	void UpdateProtectionBody();
	void UpdateTargetMoveIgnore();
	void ClearMovementIgnores();
	void HandleActorSpawned(AActor* Actor);
	void IgnoreExistingProjectiles();
	void IgnoreOutgoingAttackActor(AActor* AttackActor);

	UFUNCTION()
	void OnRep_ProtectedActor();

	UFUNCTION()
	void OnRep_ProtectionActive();

	UFUNCTION()
	void HandleSourceBroken(AWHRoomLightOrb* BrokenOrb);
	
	AActor* FindAutomaticProtectionTarget() const;
	bool IsEligibleProtectionTarget(AActor* Candidate) const;

	float TargetSearchCountdown = 0.f;
};
