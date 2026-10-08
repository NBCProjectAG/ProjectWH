#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "InputActionValue.h"
#include "GameplayTagContainer.h"
#include "WHCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UStaticMeshComponent;
class UInputMappingContext;
class UInputAction;
class UWHAbilitySystemComponent;
class UWHCharacterAttributeSet;
class UWHGameplayAbility;
class UGameplayAbility;
class UWHAugmentComponent;
class UWHInteractionComponent;
class AWHTargetActor_FieldGrid;
class UMaterialInstanceDynamic;

UCLASS()
class PROJECTWH_API AWHCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AWHCharacter(const FObjectInitializer& ObjectInitializer);

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_PlayerState() override;
	virtual void PawnClientRestart() override;
	virtual void PostInitializeComponents() override;

	/** 근접 콤보 중에만 켜진다 (SetMeleeFacing) */
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	USpringArmComponent* GetCameraBoom() const { return CameraBoom; }
	UCameraComponent* GetFollowCamera() const { return FollowCamera; }

	UFUNCTION(BlueprintCallable, Category = "WH|Team")
	FGameplayTag GetTeamTag() const { return TeamTag; }

	UFUNCTION(BlueprintCallable, Category = "WH|Team")
	void SetTeamTag(const FGameplayTag& InTag) { TeamTag = InTag; }

	UWHAugmentComponent* GetAugmentComponent() const { return AugmentComponent; }

	/** While set, WASD (Input_Move) drives this reticle's ground cursor instead of moving the character. */
	void SetActiveFieldTargetActor(AWHTargetActor_FieldGrid* InTargetActor) { ActiveFieldTargetActor = InTargetActor; }

	UFUNCTION(BlueprintPure, Category = "WH|Death")
	bool IsDead() const;

	/** Server-authoritative: cancels abilities, blocks movement/input, and applies the dead state tag. Safe to call multiple times. */
	UFUNCTION(BlueprintCallable, Category = "WH|Death")
	virtual void HandleDeath();

	/**
	 * Server-authoritative: undoes HandleDeath on the same pawn (full health, dead tag removed, movement restored)
	 * and moves it to Location. Pawn and ASC are kept on death (ADR-001), so augments carry over.
	 * Called by AWHGameMode::RejoinDeadPlayers when the party reaches a bonfire room (UWHRunState_Bonfire).
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Death")
	virtual void Revive(const FVector& Location);

	/** 서버: 체력을 최대치로 (부활, 화톳불 휴식) */
	void RestoreFullHealth();

	/** 서버: 공격·스킬·피격 시 State.Combat을 붙이고 해제 타이머를 처음부터 다시 센다 (애니메이션 전투 자세) */
	void EnterCombatState();

	/** 높은 착지 중(이동 불가). 애니메이션이 착지 모션을 끝까지 유지하는 데 사용 */
	bool IsHeavyLanding() const { return GetWorldTimerManager().IsTimerActive(HeavyLandTimerHandle); }

	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;

	/** 본인 클라이언트가 고른 비전투 멈춤 몽타주를 서버도 같은 위치부터 튼다. 각자 고르면 루트 모션이 어긋나 위치 보정이 튄다 */
	UFUNCTION(Server, Reliable)
	void ServerPlayNonCombatStop(bool bMirror, float PlayRate, float StartTime);

	/** 기본 공격을 누른 순간의 조준 방향(Yaw). 본인 클라이언트가 입력에서 정하고, 서버는 어빌리티가 받은 값으로 맞춘다 */
	float GetAttackFacingYaw() const { return AttackFacingYaw; }
	void SetAttackFacingYaw(float Yaw) { AttackFacingYaw = Yaw; }

	/** 대쉬 방향: 직전 이동 입력 방향, 입력이 없으면 몸 정면 (본인 클라이언트에서만 의미 있음) */
	float GetDashInputYaw() const;

	/** 근접 콤보 중엔 카메라를 계속 따라가지 않고 AttackFacingYaw 쪽으로 돈다 */
	void SetMeleeFacing(bool bEnable);

	/**
	 * PIE test helper for the Stage1 element selection flow — no real UI exists yet.
	 * Callable from the console (Debug_SelectElement Fire) or from a Blueprint debug button.
	 */
	UFUNCTION(Exec, BlueprintCallable, Category = "WH|Debug")
	void Debug_SelectElement(const FString& ElementName);

	/** 메시에 항상 켜 둘 모프 타깃(이름 → 값). 겉모습 전용이라 모든 머신에서 각자 적용한다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Mesh")
	TMap<FName, float> DefaultMorphTargets;

	/** 임시(스킬 작업 전까지): 빙의할 때 원소가 없으면 화염을 자동 선택한다. 원소 선택 흐름을 다시 쓸 때 끈다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Debug")
	bool bAutoSelectFireElement = false;

	/**
	 * PIE test helper: applies an arbitrary DataTable RowName directly.
	 * Callable from the console (Debug_ApplyAugmentNode Skill1_FireAmplify_T2) or a Blueprint debug button.
	 */
	UFUNCTION(Exec, BlueprintCallable, Category = "WH|Debug")
	void Debug_ApplyAugmentNode(const FString& NodeID);

	// --- Click-in-Details-panel debug buttons (select this actor in the viewport/outliner during
	// PIE to see them) — same underlying calls as the console commands above, no widget needed.

	/** Details-panel text field read by Debug_ApplyEnteredNode. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Debug")
	FString DebugNodeID;

	UFUNCTION(CallInEditor, Category = "WH|Debug")
	void Debug_ApplyEnteredNode();

	UFUNCTION(CallInEditor, Category = "WH|Debug")
	void Debug_SelectFire();

	UFUNCTION(CallInEditor, Category = "WH|Debug")
	void Debug_SelectIce();

	UFUNCTION(CallInEditor, Category = "WH|Debug")
	void Debug_SelectLightning();

	UFUNCTION(CallInEditor, Category = "WH|Debug|Skill1 Amplify")
	void Debug_Skill1Amplify_T1();

	UFUNCTION(CallInEditor, Category = "WH|Debug|Skill1 Amplify")
	void Debug_Skill1Amplify_T2();

	UFUNCTION(CallInEditor, Category = "WH|Debug|Skill1 Amplify")
	void Debug_Skill1Amplify_T3();

	UFUNCTION(CallInEditor, Category = "WH|Debug|Skill2 Persistent")
	void Debug_Skill2Persistent_T1();

	UFUNCTION(CallInEditor, Category = "WH|Debug|Skill2 Persistent")
	void Debug_Skill2Persistent_T2();

	UFUNCTION(CallInEditor, Category = "WH|Debug|Skill2 Persistent")
	void Debug_Skill2Persistent_T3();

	UFUNCTION(CallInEditor, Category = "WH|Debug|Shared ProjectileCount")
	void Debug_SharedCount_T1();

	UFUNCTION(CallInEditor, Category = "WH|Debug|Shared ProjectileCount")
	void Debug_SharedCount_T2();

	UFUNCTION(CallInEditor, Category = "WH|Debug|Shared ProjectileCount")
	void Debug_SharedCount_T3();

	UFUNCTION(CallInEditor, Category = "WH|Debug|Shared CooldownReduction")
	void Debug_SharedCD_T1();

	UFUNCTION(CallInEditor, Category = "WH|Debug|Shared CooldownReduction")
	void Debug_SharedCD_T2();

	UFUNCTION(CallInEditor, Category = "WH|Debug|Shared CooldownReduction")
	void Debug_SharedCD_T3();

protected:
	/** Team identification tag (e.g. Team.Player, Team.Monster) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Team")
	FGameplayTag TeamTag;

	/** Broadcasts the cosmetic death event to all non-dedicated-server machines */
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_OnDeath();

	/** Blueprint hook for death VFX/animation/ragdoll */
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Death")
	void OnDeath();

	/** Broadcasts the revive event to all machines (GMR + cosmetic hook) */
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_OnRevive();

	/** Blueprint hook to undo whatever OnDeath did (ragdoll, death anim, hidden weapon...). 몸 디졸브/어피어런스는 C++이 처리한다 */
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Death")
	void OnRevive();

	/** 사망 시 사라지는 / 부활 시 나타나는 시간(초). 캐릭터 머티리얼(M_WHCharacter)의 DissolveParameterName 값을 1(보임) ↔ 0(사라짐)으로 움직인다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Death", meta = (ClampMin = "0.1"))
	float DissolveDuration = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Death")
	FName DissolveParameterName = TEXT("Appearance");

	/** 부활 유물(State.Buff.Revive)로 죽지 않았을 때 회복되는 체력 비율 (최대 체력 기준) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Death", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float ReviveHealthRatio = 0.5f;

	/** 부활 유물 발동 연출을 서버 제외 모든 머신에 알린다 */
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_OnDeathPrevented();

	/** Blueprint hook: 부활 유물 발동 VFX (사망 연출은 재생되지 않는다) */
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Death")
	void OnDeathPrevented();

	/** 공격 중(State.Attacking) 몸이 카메라 방향으로 도는 속도 (도/초). 180도 회전 시간이 공격 준비 동작보다 짧아야 한다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Attack", meta = (ClampMin = "1.0"))
	float AttackRotationRate = 1200.0f;

	/** 근접 콤보 중 앞(60도 이내) 적이 이 거리(캡슐 중심 간, cm) 안이면 루트 모션 전진을 멈춘다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Attack", meta = (ClampMin = "0.0"))
	float MeleeStopDistance = 110.0f;

	/** 마지막 전투 행동 후 State.Combat이 풀리기까지 시간(초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Attack", meta = (ClampMin = "0.0"))
	float CombatStateDuration = 3.0f;

	/** 이 시간(초) 이상 떨어진 뒤 착지하면 높은 착지. ABP 착지 선택 기준(LastFallTime)과 같은 값 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Jump", meta = (ClampMin = "0.0"))
	float HeavyLandFallTime = 2.2f;

	/** 높은 착지 후 이동 불가 시간(초) = 높은 착지 모션 길이 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Jump", meta = (ClampMin = "0.0"))
	float HeavyLandLockDuration = 1.17f;

	/** 공격 중엔 점프 불가 */
	virtual bool CanJumpInternal_Implementation() const override;

	/** Camera boom positioning the camera behind the character */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	/** Follow camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	/** Weapon held in the right hand (e.g. BattleMage's staff), on the mesh's weapon_r bone. Mesh picked per character BP; empty = no weapon. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Weapon")
	TObjectPtr<UStaticMeshComponent> WeaponMeshComponent;

	/** 전투 자세(State.Combat)가 아닐 때 무기를 숨긴다. 겉모습 전용이라 모든 머신에서 각자 적용한다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	bool bHideWeaponOutOfCombat = false;

	/** Default Input Mapping Context for character control */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	int32 DefaultMappingPriority = 0;

	/** Input Actions */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Move;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Look;

	/** 마우스 휠 카메라 줌 (Axis1D, 휠 위 = +1) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Zoom;

	/** 휠 한 칸에 바뀌는 카메라 거리 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Camera", meta = (ClampMin = "1.0"))
	float ZoomStep = 30.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Camera", meta = (ClampMin = "0.0"))
	float MinZoomDistance = 60.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Camera", meta = (ClampMin = "0.0"))
	float MaxZoomDistance = 600.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Jump;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Dash;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Dodge;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_BasicAttack;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Skill1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Skill2;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Interact;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_Map;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_QuickSlot;

	/** Threshold in seconds to distinguish between Tap (use item) and Hold (open dropdown list) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float QuickSlotHoldThreshold = 0.5f;

	/** Ability System */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|AbilitySystem")
	TObjectPtr<UWHAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|AbilitySystem")
	TObjectPtr<UWHCharacterAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|AbilitySystem")
	TObjectPtr<UWHAugmentComponent> AugmentComponent;

	/** F 상호작용 (시체 루팅 등). 주변 대상 탐색 + 서버 요청 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Interaction")
	TObjectPtr<UWHInteractionComponent> InteractionComponent;

	/** Startup abilities granted to this character on spawn */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Abilities")
	TArray<TSubclassOf<UWHGameplayAbility>> StartupAbilities;

	/** Ability class assigned to Basic Attack (LMB) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Abilities")
	TSubclassOf<UWHGameplayAbility> BasicAttackAbilityClass;

	/** Ability class assigned to Dash (Shift) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Abilities")
	TSubclassOf<UWHGameplayAbility> DashAbilityClass;

	/** Ability class assigned to Dodge (RMB) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Abilities")
	TSubclassOf<UWHGameplayAbility> DodgeAbilityClass;

	/** Ability class assigned to Skill 1 (Key 1) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Abilities")
	TSubclassOf<UWHGameplayAbility> Skill1AbilityClass;

	/** Ability class assigned to Skill 2 (Key 2) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Abilities")
	TSubclassOf<UWHGameplayAbility> Skill2AbilityClass;

	/** Grants startup abilities to the AbilitySystemComponent on server */
	virtual void GiveStartupAbilities();

	/** Attempts local activation; falls back to server RPC if client abilities haven't replicated yet upon initial spawn */
	void ActivateOrRequestAbility(TSubclassOf<UWHGameplayAbility> InAbilityClass);


	UFUNCTION(Server, Reliable, WithValidation)
	void ServerTryActivateAbilityByClass(TSubclassOf<UWHGameplayAbility> InAbilityToActivate);

	/** Input Handlers */
	virtual void Input_Move(const FInputActionValue& Value);
	virtual void Input_Look(const FInputActionValue& Value);
	void Input_Zoom(const FInputActionValue& Value);
	virtual void Input_Dash();
	void Input_Jump();
	/** 대쉬 착지 구간이면 대쉬를 끊고 true */
	bool CancelDashRecovery();
	/** 기본 공격이 캔슬 구간(WindowTag: State.AttackRecovery / State.AttackCancel.Skill)이면 끊는다. 더는 공격 중이 아니면 true */
	bool CancelBasicAttackInWindow(const TCHAR* WindowTag);
	/** 기본 공격 중이면 스킬 캔슬 구간부터 끊고 발동한다. 그 전에 누른 스킬은 구간이 열릴 때 발동한다 */
	void ActivateSkillOrBuffer(TSubclassOf<UWHGameplayAbility> SkillClass);
	virtual void Input_Dodge();
	virtual void Input_BasicAttack();
	virtual void Input_Skill1();
	virtual void Input_Skill2();
	virtual void Input_Interact();
	virtual void Input_MapStarted();
	virtual void Input_MapCompleted();
	virtual void Input_QuickSlotStarted();
	virtual void Input_QuickSlotCompleted();
	virtual void Input_QuickSlotTap();
	virtual void Input_QuickSlotHold();

private:
	void InitAbilityActorInfo();

	/** 서버: 어빌리티 발동 → 사용 횟수 통계 */
	void HandleAbilityActivated(UGameplayAbility* Ability);

	bool IsAttacking() const;

	/** State.Attacking이 붙으면 몸을 카메라 방향으로 돌리는 모드로, 떨어지면 원래(이동 방향 바라보기)로 되돌린다 */
	void OnAttackingTagChanged(const FGameplayTag Tag, int32 NewCount);

	/** State.AttackCancel.Skill이 붙으면 선입력된 스킬을 발동한다 */
	void OnSkillCancelWindowTagChanged(const FGameplayTag Tag, int32 NewCount);
	void ActivateBufferedSkill();

	/** State.Combat이 붙으면 무기를 보이고, 떨어지면 숨긴다 (bHideWeaponOutOfCombat일 때만) */
	void OnCombatTagChanged(const FGameplayTag Tag, int32 NewCount);

	/** 기본 공격 중 스킬 캔슬 구간 전에 누른 스킬 (공격이 끝나면 버린다) */
	TSubclassOf<UWHGameplayAbility> BufferedSkillClass;

	/** 공격 모드 진입 전 RotationRate (되돌릴 때 사용) */
	FRotator SavedRotationRate;

	void ExitCombatState();
	FTimerHandle CombatStateTimerHandle;

	void EndHeavyLand();
	float FallStartTime = 0.f;
	FTimerHandle HeavyLandTimerHandle;

	void TickMeleeFacing(float DeltaSeconds);
	bool IsEnemyInMeleeStopRange() const;
	float AttackFacingYaw = 0.f;

	bool bAbilitiesGiven = false;
	FTimerHandle QuickSlotHoldTimerHandle;

	UPROPERTY()
	TObjectPtr<AWHTargetActor_FieldGrid> ActiveFieldTargetActor;
	bool bQuickSlotHoldTriggered = false;
	bool bIsDead = false;

	/** 서버: 부활 유물이 있으면 사망 대신 체력을 회복하고 true */
	bool TryPreventDeath();

	/** 사망 디졸브(bAppear=false, 사라짐) / 부활 어피어런스(true, 나타남). 서버 제외 모든 머신 */
	void PlayDissolve(bool bAppear);
	void TickDissolve();
	void SetDissolveValue(float Value);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> DissolveMaterials;

	FTimerHandle DissolveTimerHandle;
	float DissolveStartTime = 0.0f;
	bool bDissolveAppearing = false;
};
