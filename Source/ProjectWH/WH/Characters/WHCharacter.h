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
class UWHLockOnComponent;
struct FGameplayEffectContextHandle;
struct FAbilityEndedData;
class UWHInteractionComponent;
class UWHStatusEffectComponent;
class AWHTargetActor_FieldGrid;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class UTexture;
class UAudioComponent;
class UWHWeaponVisualDataAsset;
class UWHHeroData;
class UWHMotionData;
struct FWHWeaponElementVisualStruct;

/** 원소를 고른 뒤의 겉모습 (오오라, 눈, 머리 색). 겉모습 전용이라 서버 제외 모든 머신에서 각자 적용한다 */
USTRUCT(BlueprintType)
struct FWHElementVisualStruct
{
	GENERATED_BODY()

	/** 항상 켜져 있는 오오라 */
	UPROPERTY(EditAnywhere, Category = "WH|Element")
	TObjectPtr<UNiagaraSystem> AuraSystem;

	/** 오오라 User 색 파라미터 (User. 없이 이름 → RGB, HDR 가능) */
	UPROPERTY(EditAnywhere, Category = "WH|Element")
	TMap<FName, FVector> AuraColors;

	/** 얼굴 머티리얼의 눈 텍스처를 이걸로 바꾼다 */
	UPROPERTY(EditAnywhere, Category = "WH|Element")
	TObjectPtr<UTexture> EyeTexture;

	/** 머리 머티리얼 색 파라미터에 곱한다 (흰색 = 원래 색) */
	UPROPERTY(EditAnywhere, Category = "WH|Element")
	FLinearColor HairColor = FLinearColor::White;

	/** 옆에 떠다니는 오브 머티리얼 (비우면 BP에 넣은 기본 오브) */
	UPROPERTY(EditAnywhere, Category = "WH|Element")
	TObjectPtr<UMaterialInterface> OrbMaterial;
};

/** 얼굴 표정 하나. 겉모습 전용이라 서버 제외 모든 머신에서 각자 적용한다 */
USTRUCT(BlueprintType)
struct FWHFaceExpressionStruct
{
	GENERATED_BODY()

	/** 셰이프키(모프 타깃) 이름 → 세기 (0~1) */
	UPROPERTY(EditAnywhere, Category = "WH|Face")
	TMap<FName, float> MorphTargetWeights;
};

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
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/**
	 * 이 캐릭터의 영웅 정의. 클라에선 폰이 PlayerState보다 먼저 올 수 있어서 폰이 직접 들고,
	 * 첫 복제 때 같이 온다. 에디터에 직접 놓거나 테스트로 스폰한 캐릭터는 null.
	 */
	UFUNCTION(BlueprintPure, Category = "WH|Hero")
	const UWHHeroData* GetHeroData() const { return HeroData; }

	/** 서버 전용. AWHGameMode가 스폰을 마치기 전에 넣는다. */
	void SetHeroData(const UWHHeroData* InHeroData) { HeroData = InHeroData; }

	/** 회피·대쉬 동작과 연출 값 (HeroData의 Game 번들). 영웅 정의가 없거나 아직 로드 전이면 null */
	UFUNCTION(BlueprintPure, Category = "WH|Hero")
	const UWHMotionData* GetMotionData() const;

	/** 공격 중(State.Attacking)에만 켜진다: 몸을 AttackFacingYaw 쪽으로 돌린다 */
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	USpringArmComponent* GetCameraBoom() const { return CameraBoom; }
	UCameraComponent* GetFollowCamera() const { return FollowCamera; }

	UFUNCTION(BlueprintCallable, Category = "WH|Team")
	FGameplayTag GetTeamTag() const { return TeamTag; }

	UFUNCTION(BlueprintCallable, Category = "WH|Team")
	void SetTeamTag(const FGameplayTag& InTag) { TeamTag = InTag; }

	UWHAugmentComponent* GetAugmentComponent() const { return AugmentComponent; }

	UWHLockOnComponent* GetLockOnComponent() const { return LockOnComponent; }

	/** 공격이 나가는 방향 (From 기준). 락온 중이면 대상 쪽, 아니면 수평 AttackFacingYaw 쪽 */
	FVector GetAttackAimDirection(const FVector& From) const;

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

	/**
	 * 서버: 맞았을 때 피격 반응을 정해 Event.HitReact로 튼다. 대쉬·회피·끊기지 않는 공격(Locked) 중엔 무시하고,
	 * 공격 중엔 HitReactAttackInterruptChance 확률로만 끊는다. 반응이 끝난 뒤 HitReactImmunitySeconds 동안도 무시한다.
	 * DamageRatio = 이번 피해 / 최대 체력
	 */
	void ReactToHit(const FGameplayEffectContextHandle& Context, float DamageRatio);

	/** 본인 클라이언트: 대쉬 동안 시야각을 살짝 넓혔다가 끝나면 되돌린다 (속도감) */
	void PlayDashCameraKick(float Duration);

	/**
	 * 서버: 회피 중 들어온 피해를 막았을 때 (UWHCharacterAttributeSet::PreGameplayEffectExecute). 회피 한 번에 한 번만,
	 * 화면 전체(월드 시간)를 DodgeSlowDuration 동안 느리게 하고 잔상을 남긴다.
	 */
	void OnDamageDodged();

	/** 고른 원소(PlayerState)에 맞춰 오오라·눈·머리 색을 적용한다. 원소가 복제되거나 PlayerState가 붙을 때 불린다 */
	void RefreshElementVisuals();

	/** 든 무기의 겉모습을 바꾼다 (메시·손 위치·소환 연출·대가리 오라). 겉모습 전용이라 각 머신에서 부른다 */
	UFUNCTION(BlueprintCallable, Category = "WH|Weapon")
	void SetWeaponVisual(UWHWeaponVisualDataAsset* NewVisual);

	/** 서버: FaceExpressions의 표정 하나를 켜거나 끈다. 여러 개 켜면 같은 셰이프키는 큰 값을 쓴다 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Face")
	void SetFaceExpressionActive(FName Expression, bool bActive);

	/** 서버: 켜진 표정을 모두 끈다 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Face")
	void ClearFaceExpressions();

	UFUNCTION(BlueprintPure, Category = "WH|Face")
	bool IsFaceExpressionActive(FName Expression) const { return ActiveFaceExpressions.Contains(Expression); }

	UFUNCTION(BlueprintPure, Category = "WH|Face")
	const TArray<FName>& GetActiveFaceExpressions() const { return ActiveFaceExpressions; }

	/** 이 캐릭터가 가진 표정 이름들 (BP에 넣은 순서) */
	UFUNCTION(BlueprintPure, Category = "WH|Face")
	TArray<FName> GetFaceExpressionNames() const;

	/** 높은 착지 중(이동 불가). 애니메이션이 착지 모션을 끝까지 유지하는 데 사용 */
	bool IsHeavyLanding() const { return GetWorldTimerManager().IsTimerActive(HeavyLandTimerHandle); }

	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;

	/** 본인 클라이언트가 고른 비전투 멈춤 몽타주를 서버도 같은 위치부터 튼다. 각자 고르면 루트 모션이 어긋나 위치 보정이 튄다 */
	UFUNCTION(Server, Reliable)
	void ServerPlayNonCombatStop(bool bMirror, bool bSprint, float PlayRate, float StartTime);

	/** 질주 급회전도 멈춤과 같이 본인 클라이언트가 고른 몽타주·위치를 서버가 그대로 튼다 */
	UFUNCTION(Server, Reliable)
	void ServerPlaySprintTurn(bool bMirror, float PlayRate, float StartTime);

	/**
	 * 공격·스킬을 누른 순간의 방향(Yaw). 본인 클라이언트가 입력에서 정한다 (락온 대상 쪽, 아니면 이동 입력 방향, 입력이 없으면 몸 정면).
	 * 서버는 기본 공격은 어빌리티가 받은 값으로, 스킬은 Server_SetAttackFacingYaw로 맞춘다
	 */
	float GetAttackFacingYaw() const { return AttackFacingYaw; }
	void SetAttackFacingYaw(float Yaw) { AttackFacingYaw = Yaw; }

	/** 대쉬 방향: 직전 이동 입력 방향, 입력이 없으면 몸 정면 (본인 클라이언트에서만 의미 있음) */
	float GetDashInputYaw() const;

	/** 근접 콤보 중: 앞에 붙은 적 앞에서 전진을 멈추고, 루트 모션 위치 보정을 너그럽게 받는다 */
	void SetMeleeFacing(bool bEnable);

	/**
	 * PIE test helper for the Stage1 element selection flow — no real UI exists yet.
	 * Callable from the console (Debug_SelectElement Fire) or from a Blueprint debug button.
	 */
	UFUNCTION(Exec, BlueprintCallable, Category = "WH|Debug")
	void Debug_SelectElement(const FString& ElementName);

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
	void Debug_SelectCosmic();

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

	/** 공격 중(State.Attacking) 몸이 공격 방향으로 도는 속도 (도/초). 180도 회전 시간이 공격 준비 동작보다 짧아야 한다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Attack", meta = (ClampMin = "1.0"))
	float AttackRotationRate = 1200.0f;

	/** 근접 콤보 중 앞(60도 이내) 적이 이 거리(캡슐 중심 간, cm) 안이면 루트 모션 전진을 멈춘다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Attack", meta = (ClampMin = "0.0"))
	float MeleeStopDistance = 110.0f;

	/** 마지막 전투 행동 후 State.Combat이 풀리기까지 시간(초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Attack", meta = (ClampMin = "0.0"))
	float CombatStateDuration = 3.0f;

	/** 속성(Fire, Ice, Cosmic ...)별 겉모습 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Element")
	TMap<FName, FWHElementVisualStruct> ElementVisuals;

	/** 눈 텍스처가 있는 얼굴 머티리얼 슬롯과 바꿀 텍스처 파라미터들 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Element")
	FName FaceMaterialSlot;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Element")
	TArray<FName> EyeTextureParameters;

	/** 머리 머티리얼 슬롯과 HairColor를 곱할 색 파라미터들 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Element")
	FName HairMaterialSlot;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Element")
	TArray<FName> HairColorParameters;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Element")
	TObjectPtr<UNiagaraComponent> AuraComponent;

	/** 표정 이름 → 셰이프키 값. 셰이프키는 몸 메시(GetMesh)에 있어야 한다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Face")
	TMap<FName, FWHFaceExpressionStruct> FaceExpressions;

	/** 캐릭터 보조광. 캐릭터 위에서 캐릭터(조명 채널 2)만 비춰 어두운 곳에서도 형태가 보이게 한다. 세기·거리·색·위치는 BP에서 정한다 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Lighting")
	TObjectPtr<UPointLightComponent> CharacterFillLight;

	/** PIE 테스트: 이 화면에서만 잔상 속성을 바꾼다 (Debug_GhostElement Cosmic, 빈 값이면 해제) */
	UFUNCTION(Exec, BlueprintCallable, Category = "WH|Debug")
	void Debug_GhostElement(const FString& ElementName);

	/** 공격 중에 맞았을 때 공격을 끊고 피격 반응을 할 확률 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|HitReact", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HitReactAttackInterruptChance = 0.5f;

	/** 한 번에 최대 체력의 이 비율 이상 잃으면 강한 피격 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|HitReact", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeavyHitDamageRatio = 0.2f;

	/** 피격 반응이 끝난 뒤 이 시간 동안은 맞아도 다시 피격 반응을 하지 않는다 (연달아 맞아 계속 묶이는 것 방지). 피해는 그대로 들어온다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|HitReact", meta = (ClampMin = "0.0", Units = "s"))
	float HitReactImmunitySeconds = 0.5f;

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

	/** 처음 드는 무기. 장착 무기가 바뀌면 SetWeaponVisual로 바꾼다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	TObjectPtr<UWHWeaponVisualDataAsset> DefaultWeaponVisual;

	/** 무기 머티리얼 규약: 보이는 비율 (0 = 안 보임, 1 = 대가리부터 끝까지 다 보임) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	FName WeaponRevealParameter = TEXT("Reveal");

	/** 무기 머티리얼 규약: 경계선 빛 색 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	FName WeaponGlowColorParameter = TEXT("GlowColor");

	/** 무기 머티리얼 규약: 경계선 빛 두께 (보이는 범위 = Reveal × (1 + EdgeWidth)). 반짝이를 경계선에 맞추는 데 읽는다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	FName WeaponEdgeWidthParameter = TEXT("EdgeWidth");

	/** 무기 머티리얼 규약: 메시 기준 대가리 / 끝 위치 (무기 소켓에서 읽어 넘긴다) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	FName WeaponHeadPositionParameter = TEXT("HeadPosition");

	UPROPERTY(EditDefaultsOnly, Category = "WH|Weapon")
	FName WeaponTailPositionParameter = TEXT("TailPosition");

	/** 몸 오라 궤도 중심 (루트 기준) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Element")
	FVector AuraBodyOffset = FVector(0.f, 0.f, 32.f);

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

	/** 락온 걸기/풀기 (휠 클릭) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_LockOn;

	/** 마우스 휠 카메라 줌 (Axis1D, 휠 위 = +1). 락온 중엔 대상 좌우 전환 (휠 위 = 오른쪽) */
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

	/** 퀵슬롯 다음 칸 선택 (E) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Input")
	TObjectPtr<UInputAction> IA_QuickSlotNext;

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

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Combat")
	TObjectPtr<UWHLockOnComponent> LockOnComponent;

	/** F 상호작용 (시체 루팅 등). 주변 대상 탐색 + 서버 요청 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Interaction")
	TObjectPtr<UWHInteractionComponent> InteractionComponent;

	/** 체력바 위 버프·디버프 아이콘 목록 (모두에게 복제) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|AbilitySystem")
	TObjectPtr<UWHStatusEffectComponent> StatusEffectComponent;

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

	/** 피격 반응 (Event.HitReact로 서버가 발동) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Abilities")
	TSubclassOf<UWHGameplayAbility> HitReactAbilityClass;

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
	void Input_LockOn();

	/** 본인 클라: 누른 순간의 공격 방향을 정한다 (GetAttackFacingYaw 참고) */
	void UpdateAttackFacingFromInput();

	/** 스킬은 발동 이벤트 데이터가 없어 방향을 따로 보낸다. 같은 액터 채널의 Reliable이라 뒤따르는 발동 RPC보다 먼저 닿는다 */
	UFUNCTION(Server, Reliable)
	void Server_SetAttackFacingYaw(float Yaw);

	/** 방향을 정해 서버에 보내고 스킬을 발동한다 */
	void ActivateSkillWithFacing(TSubclassOf<UWHGameplayAbility> SkillClass);
	virtual void Input_Dash();
	void Input_Jump();
	/** 대쉬 착지 구간이면 대쉬를 끊고 true */
	bool CancelDashRecovery();
	/** 회피 뒤 급정지 구간이면 회피를 끊고 true */
	bool CancelDodgeRecovery();
	/** 기본 공격·스킬2가 캔슬 구간(WindowTag: State.AttackRecovery / State.AttackCancel.Skill)이면 끊는다. 더는 공격 중이 아니면 true */
	bool CancelAttackInWindow(const TCHAR* WindowTag);
	/** 기본 공격 중이면 스킬 캔슬 구간부터 끊고 발동한다. 그 전에 누른 스킬은 구간이 열릴 때 발동한다 */
	void ActivateSkillOrBuffer(TSubclassOf<UWHGameplayAbility> SkillClass);
	/** 지금 스킬1(SkillIndex 1) / 스킬2(2) 칸에 든 어빌리티. 조합 증강으로 바뀌었으면 그 클래스 */
	TSubclassOf<UWHGameplayAbility> GetSkillAbilityClass(int32 SkillIndex) const;
	virtual void Input_Dodge();
	virtual void Input_BasicAttack();
	virtual void Input_Skill1();
	virtual void Input_Skill2();
	virtual void Input_Interact();
	void Input_InteractReleased();
	/** 꾹 누르기 상호작용(수레 밀기 등) 중이라 이동 외 입력을 막아야 하는지 */
	bool IsInputBlockedByInteraction() const;
	virtual void Input_MapStarted();
	virtual void Input_QuickSlotStarted();
	virtual void Input_QuickSlotCompleted();
	virtual void Input_QuickSlotTap();
	virtual void Input_QuickSlotHold();
	virtual void Input_QuickSlotNext();

private:
	UPROPERTY(ReplicatedUsing = OnRep_HeroData)
	TObjectPtr<const UWHHeroData> HeroData;

	/** 로딩화면 프리로드 없이 들어온 클라(맵 바로 실행 등)도 Game 번들을 받게 요청. 이미 로드됐으면 아무 일 없음 */
	UFUNCTION()
	void OnRep_HeroData();

	/** 서버: HeroData의 StatRowName 줄(영웅 능력치 표, WH Combat 설정)을 능력치 기본값으로 넣는다 */
	void InitializeHeroStats();

	/** 무브먼트 MaxWalkSpeed를 MoveSpeed 능력치에 맞춘다 */
	void SyncMaxWalkSpeed();

	void InitAbilityActorInfo();

	/** 서버: 어빌리티 발동 → 사용 횟수 통계 */
	void HandleAbilityActivated(UGameplayAbility* Ability);

	/** 서버: 피격 반응이 끝나면 HitReactImmunitySeconds 동안 다시 반응하지 않게 한다 */
	void HandleAbilityEnded(const FAbilityEndedData& Data);

	double HitReactImmuneUntil = 0.0;

	bool IsAttacking() const;

	/** State.Attacking이 붙으면 몸을 카메라 방향으로 돌리는 모드로, 떨어지면 원래(이동 방향 바라보기)로 되돌린다 */
	void OnAttackingTagChanged(const FGameplayTag Tag, int32 NewCount);

	/** State.AttackCancel.Skill이 붙으면 선입력된 스킬을 발동한다 */
	void OnSkillCancelWindowTagChanged(const FGameplayTag Tag, int32 NewCount);
	void ActivateBufferedSkill();

	/** 전투 중 대쉬가 시작되면 전투 상태 시간을 다시 센다 (서버) */
	void OnDashingTagChanged(const FGameplayTag Tag, int32 NewCount);

	/** State.Combat이 붙으면 무기를 소환하고, 떨어지면 거둔다 (bHideWeaponOutOfCombat일 때만) */
	void OnCombatTagChanged(const FGameplayTag Tag, int32 NewCount);

	/** 소환/해제 진행. 매 프레임 다음 틱 타이머로 돈다 (서버 제외) */
	void TickWeaponSummon();
	void ApplyWeaponSummon();
	void SpawnWeaponEffect(UNiagaraSystem* System, bool bAttach);
	const FWHWeaponElementVisualStruct* GetWeaponElementVisual() const;
	void AttachWeaponToHand();

	/** 지금 무기가 보이다 마는 경계선의 월드 위치 */
	FVector GetWeaponDissolveEdge() const;

	UPROPERTY(Transient)
	TObjectPtr<UWHWeaponVisualDataAsset> WeaponVisual;

	FTimerHandle WeaponSummonTimerHandle;
	bool bWeaponSummoned = false;
	float WeaponSummonAlpha = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> WeaponMaterial;

	/** 거두는 동안 경계선을 따라가는 반짝이 */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> WeaponDissolveSparkle;

	/** 기본 공격 중 스킬 캔슬 구간 전에 누른 스킬 (공격이 끝나면 버린다) */
	TSubclassOf<UWHGameplayAbility> BufferedSkillClass;

	void ExitCombatState();
	FTimerHandle CombatStateTimerHandle;

	void EndHeavyLand();
	float FallStartTime = 0.f;
	FTimerHandle HeavyLandTimerHandle;

	void TickAttackFacing(float DeltaSeconds);
	bool IsEnemyInMeleeStopRange() const;
	float AttackFacingYaw = 0.f;
	bool bMeleeFacing = false;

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

	/** 회피가 새로 시작되면 "이번 회피로 씹었다" 연출을 다시 받을 수 있다 (서버) */
	void OnDodgingTagChanged(const FGameplayTag Tag, int32 NewCount);
	bool bDodgeRewarded = false;

	/** 서버: 회피 중(+여유 시간) 근처 적 공격 판정이 열려 있으면 맞지 않아도 퍼펙트 회피 (UWHCombatSettings::PerfectDodgeNearMissDistance) */
	void CheckNearMissDodge();
	FTimerHandle NearMissDodgeTimer;
	/** 근접 판정을 그만두는 시각. 회피 중엔 무한대, 회피가 끝나면 여유 시간 뒤 */
	double NearMissDodgeEndTime = 0.0;

	/** 회피로 씹은 순간의 잔상(서버 제외 모든 머신)과 본인 화면 줌인. Element = 회피한 플레이어의 속성 */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastDamageDodged(FName Element);

	/** 서버: 실제 시간 기준으로 매 프레임 월드 시간 배율을 정한다 (보통 타이머는 느려진 시간으로 흘러 못 쓴다) */
	void TickDodgeSlow();
	float DodgeSlowStartTime = 0.f;

	void SpawnDodgeGhost();
	FTimerHandle DodgeGhostTimerHandle;
	float DodgeGhostEndTime = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ActiveGhostMaterial;

	/** 잔상 소리. 마지막 잔상이 사라질 때(월드 시간 타이머라 슬로우와 같이 흐른다) 줄여 끝낸다 */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> DodgeGhostAudio;
	FTimerHandle DodgeGhostSoundTimerHandle;
	void StopDodgeGhostSound();

	FName DebugGhostElement;

	/** 지금 겉모습에 적용된 원소 (같은 원소로 다시 불리면 건너뛴다) */
	FName AppliedVisualElement;

	UPROPERTY(ReplicatedUsing = OnRep_ActiveFaceExpressions)
	TArray<FName> ActiveFaceExpressions;

	UFUNCTION()
	void OnRep_ActiveFaceExpressions();

	/** 켜진 표정대로 셰이프키를 맞춘다 (서버 제외) */
	void ApplyFaceExpressions();

	/**
	 * 본인 화면 대쉬·회피 연출(시야각·속도선). Tick은 근접 회전이 켜고 끄므로 따로 돈다.
	 * 회피 슬로우 중에도 매 프레임 돌도록 다음 틱 타이머를 이어 건다
	 */
	void StartCameraFX();
	void TickCameraFX();
	bool bCameraFXActive = false;
	float BaseFieldOfView = 90.f;
	float DashFOVOffset = 0.f;
	float DashKickEndTime = -1.f;
	float CameraFXLastTime = 0.f;
	float DodgeFXStartTime = -100.f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DashSpeedMID;
};
