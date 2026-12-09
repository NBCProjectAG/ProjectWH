


#include "WHMonsterCharacterBase.h"
#include "WH/Monster/Boss/Lich/Skills/WHLichOrb.h"
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WH/Combat/WHPersistentField.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "WH/Monster/Shield/WHGoblinShieldRushComponent.h"
#include "WHMonsterEquipmentDissolveComponent.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"

#include "WH/AbilitySystem/Component/WHAbilitySystemComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/AbilitySystem/Component/WHStatusEffectComponent.h"
#include "WH/Monster/Ability/WHMonsterMeleeAbility.h"
#include "WH/Monster/Ability/WHMonsterAbility_Stagger.h"
#include "WH/Combat/WHCombatMessageTypes.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Combat/WHCombatSettings.h"
#include "WH/Core/WHGameState.h"
#include "WH/Monster/WHMonsterStatRowStruct.h"
#include "WH/Monster/AI/WHMonsterAIController.h"
#include "WH/Interaction/WHLootComponent.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "GameplayAbilitySpec.h"
#include "GameplayEffect.h"
#include "GameplayEffectExtension.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISense_Hearing.h"
#include "PhysicsEngine/PhysicalAnimationComponent.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "Net/UnrealNetwork.h"

namespace WHMonsterTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Species, "Monster.Species", "Parent of monster species tags (bestiary, kill count, death cause)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Species_Boss, "Monster.Species.Boss", "Parent of boss species tags");
}

namespace
{
bool IsLichSpecies(const FGameplayTag& SpeciesTag)
{
    static const FGameplayTag LichTag = FGameplayTag::RequestGameplayTag(TEXT("Monster.Species.Boss.Lich"), false);
    return LichTag.IsValid() && SpeciesTag.MatchesTag(LichTag);
}
}

AWHMonsterCharacterBase::AWHMonsterCharacterBase()
{
    MonsterAudio=CreateDefaultSubobject<UWHMonsterAudioComponent>(TEXT("MonsterAudio"));
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	StaggerAbilityClass = UWHMonsterAbility_Stagger::StaticClass();

	// 몬스터가 카메라 암을 밀어내지 않게 한다 (Pawn 프리셋은 Camera를 Block)
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	// 컨트롤러 회전을 몸에 즉시 적용하지 않음
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// AI가 바라보는 방향으로 부드럽게 회전
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 360.f, 0.f);

	AbilitySystemComponent =
		CreateDefaultSubobject<UWHAbilitySystemComponent>(
			TEXT("AbilitySystemComponent"));

	// 일반 AI 몬스터용 복제 방식
	AbilitySystemComponent->SetReplicationMode(
		EGameplayEffectReplicationMode::Minimal);

	AttributeSet =
		CreateDefaultSubobject<UWHCharacterAttributeSet>(
			TEXT("AttributeSet"));

	StatusEffectComponent =
		CreateDefaultSubobject<UWHStatusEffectComponent>(
			TEXT("StatusEffectComponent"));
	
	// 피격 부위를 기존 자세로 복원하는 역할
	PhysicalAnimationComponent =
		CreateDefaultSubobject<UPhysicalAnimationComponent>(
			TEXT("PhysicalAnimationComponent"));
}

void AWHMonsterCharacterBase::BeginPlay()
{
	Super::BeginPlay();

	// 죽은 채로 복제되면 OnRep_IsDead가 BeginPlay보다 먼저 시체 충돌을 잡아 두므로 덮어쓰지 않는다
	if (!bIsDead)
	{
		InitializePhysicalHitReaction();
	}

	// 서버와 클라이언트 모두 GAS 초기화
	AbilitySystemComponent->InitAbilityActorInfo(this, this);

	// 스탯 값은 서버에서 결정
	if (HasAuthority())
	{
		InitializeMonsterStats();
		GiveMonsterAbilities(); // 공격 능력 부여
		
		// 서버에서 체력 변화를 감지
		HealthChangedDelegateHandle =
			AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
				UWHCharacterAttributeSet::GetHealthAttribute())
			.AddUObject(
				this,
				&AWHMonsterCharacterBase::HandleHealthChanged);
	}
	
}

UAbilitySystemComponent* AWHMonsterCharacterBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AWHMonsterCharacterBase::InitializeMonsterStats()
{
	// 초기값 범위 보정
	float MaxHealth = FMath::Max(1.f, InitialMaxHealth);
	float AttackPower = FMath::Max(0.f, InitialAttackPower);
	float Defense = FMath::Max(0.f, InitialDefense);
	float DamageReduction = 0.f;
	const float MoveSpeed = FMath::Max(0.f, InitialMoveSpeed);

	// 능력치 표 줄이 있으면: 그 층 같은 등급 표준값 × 배율, 체력은 인원 보정까지 (COMBAT_DAMAGE_BALANCE_DESIGN.md)
	UWHCombatSettings* Settings = GetMutableDefault<UWHCombatSettings>();
	const UDataTable* StatTable = Settings->GetMonsterStatTable();
	const UDataTable* GradeTable = Settings->GetMonsterGradeTable();
	const FWHMonsterStatRowStruct* StatRow = StatTable && !StatRowName.IsNone()
		? StatTable->FindRow<FWHMonsterStatRowStruct>(StatRowName, TEXT("InitializeMonsterStats"), false)
		: nullptr;
	const FWHMonsterGradeRowStruct* GradeRow = nullptr;
	if (StatRow && GradeTable)
	{
		for (const TPair<FName, uint8*>& Pair : GradeTable->GetRowMap())
		{
			const FWHMonsterGradeRowStruct* Candidate = reinterpret_cast<const FWHMonsterGradeRowStruct*>(Pair.Value);
			if (Candidate->GradeTag == StatRow->GradeTag)
			{
				GradeRow = Candidate;
				break;
			}
		}
	}
	if (StatRow && GradeRow)
	{
		const AWHGameState* GameState = GetWorld()->GetGameState<AWHGameState>();
		const int32 Floor = GameState ? FMath::Max(1, GameState->GetCurrentFloor()) : 1;
		const int32 PlayerCount = GameState ? FMath::Max(1, GameState->PlayerArray.Num()) : 1;

		MaxHealth = FMath::Max(1.f, FMath::RoundToFloat(
			Settings->GetFloorCurveValue(GradeRow->HealthCurveRow, Floor, InitialMaxHealth) * StatRow->HealthScale
			* (1.f + GradeRow->PartyHealthPerExtraPlayer * (PlayerCount - 1))));
		AttackPower = FMath::RoundToFloat(Settings->GetFloorCurveValue(GradeRow->AttackCurveRow, Floor, InitialAttackPower) * StatRow->AttackScale);
		Defense = 0.f;
		DamageReduction = StatRow->DamageReduction;
		AbilitySystemComponent->AddLooseGameplayTag(StatRow->GradeTag);

		UE_LOG(LogTemp, Log, TEXT("[Monster] %s stats from %s (floor %d, %d players): HP %.0f ATK %.0f DR %.2f"),
			*GetName(), *StatRowName.ToString(), Floor, PlayerCount, MaxHealth, AttackPower, DamageReduction);
	}
	else if (!StatRowName.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[Monster] %s: stat row %s or its grade not found, using Initial* values"), *GetName(), *StatRowName.ToString());
	}

	// 최대 체력을 먼저 설정
	AttributeSet->InitMaxHealth(MaxHealth);
	AttributeSet->InitHealth(MaxHealth);

	AttributeSet->InitAttackPower(AttackPower);
	AttributeSet->InitDefense(Defense);
	AttributeSet->InitDamageReduction(DamageReduction);
	AttributeSet->InitMoveSpeed(MoveSpeed);

	// 이동 속도 속성을 실제 이동 컴포넌트에 적용
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
}

void AWHMonsterCharacterBase::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// 사망 상태를 클라이언트에 전달
	DOREPLIFETIME(AWHMonsterCharacterBase, bIsDead);
	DOREPLIFETIME(AWHMonsterCharacterBase, CorpseDissolveAt);
	DOREPLIFETIME(AWHMonsterCharacterBase, bIsBlocking);
}

void AWHMonsterCharacterBase::HandleHealthChanged(
    const FOnAttributeChangeData& Data)
{
    if (!HasAuthority() || bIsDead)
    {
        return;
    }

    // 사망 처리가 피격 연출보다 우선
    if (Data.NewValue <= 0.f)
    {
        HandleDeath();
        return;
    }

    if (Data.NewValue >= Data.OldValue)
    {
        return;
    }

    if (Data.GEModData && IsLichSpecies(SpeciesTag))
    {
        const auto* Field = Cast<AWHPersistentField>(Data.GEModData->EffectSpec.GetContext().GetEffectCauser());
        if (Field && Field->GetInstigator() && Field->GetInstigator()->IsPlayerControlled())
            if (auto* AI = FindComponentByClass<UWHLichCombatAI>()) AI->OnDamagedByField();
    }

    static const FName HurtEvent(TEXT("Hurt"));
    if (MonsterAudio && MonsterAudio->Sounds.Contains(HurtEvent))
    {
        MonsterAudio->PlayEvent(HurtEvent, GetActorLocation());
    }

    AActor* Attacker = nullptr;

    if (Data.GEModData)
    {
        const FGameplayEffectSpec& Spec =
            Data.GEModData->EffectSpec;

        const FGameplayEffectContextHandle& Context =
            Spec.GetContext();

        if (UAbilitySystemComponent* SourceASC =
            Context.GetOriginalInstigatorAbilitySystemComponent())
        {
            Attacker = SourceASC->GetAvatarActor();
        }

        if (!IsValid(Attacker))
        {
            Attacker = Context.GetOriginalInstigator();
        }

        if (IsValid(Attacker) && Attacker != this)
        {
            if (AWHMonsterAIController* MonsterAI =
                Cast<AWHMonsterAIController>(GetController()))
            {
                MonsterAI->NotifyAttackedBy(Attacker);
            }
        }
    }

    // 대경직이 발생하면 방어도 해제됨
    TryHealthStagger(Data.NewValue);

    if (CanPlaySmallHitReaction())
    {
        // 정면에서 받아낸 공격은 종류와 관계없이 방어 반응 유지
        // 체력 구간 대경직은 위에서 먼저 처리하므로 기존처럼 방어가 풀림
        const bool bHandledAsBlockHit = TryPlayBlockHitReaction(Attacker);

        if (!bHandledAsBlockHit)
        {
            // 방패로 받아낸 공격은 기존 방어 반응 유지
            if (!TryDamageStagger(Attacker))
            {
                Multicast_PlayPhysicalHitReaction(
                    BodyHitBoneName,
                    -GetActorForwardVector());
            }
        }
    }

    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    // 기존 피격 소음 처리 유지
    const double CurrentTime = World->GetTimeSeconds();

    if (CurrentTime < NextHurtNoiseTime)
    {
        return;
    }

    NextHurtNoiseTime =
        CurrentTime + FMath::Max(0.f, HurtNoiseInterval);

    ReportMonsterNoise(FName(TEXT("MonsterHurt")));
}

void AWHMonsterCharacterBase::HandleDeath()
{
	EnterDeadState(true);
}

void AWHMonsterCharacterBase::BecomeCorpse()
{
	if (!HasAuthority() || bIsDead) return;
	EnterDeadState(false);
}

void AWHMonsterCharacterBase::EnterDeadState(bool bReportNoise)
{
	// 사망 중복 처리 방지
	if (!HasAuthority() || bIsDead)
	{
		return;
	}

	bIsDead = true;
	DeathTimeSeconds = GetWorld()->GetTimeSeconds();

	// 루팅할 게 있는 시체(정예·보스·시작 방 보급)는 다 가져갈 때까지 남기고, 루팅이 끝나면 사라진다
	const UWHLootComponent* Loot = FindComponentByClass<UWHLootComponent>();
	if (Loot && !Loot->IsLootSuppressed())
	{
		AllLootedHandle =
			UGameplayMessageSubsystem::Get(this)
			.RegisterListener<FWHLootAllLootedMessageStruct>(
				WHMessageTags::Loot_AllLooted,
				[this](
					FGameplayTag Channel,
					const FWHLootAllLootedMessageStruct& Message)
				{
					HandleAllLooted(Channel, Message);
				});

		// 구독 전에 완료된 경우 현재 상태로 보완
		if (Loot->IsAllLooted())
		{
			FWHLootAllLootedMessageStruct Message;
			Message.LootOwner = this;

			HandleAllLooted(
				WHMessageTags::Loot_AllLooted, Message);
		}
	}
	else if (bReportNoise)
	{
		ScheduleCorpseDissolve(3.f);
	}
	FWHMonsterDiedMessageStruct DiedMessage;
	DiedMessage.Monster = this;
	WHMessageTags::Broadcast(this, WHMessageTags::Combat_MonsterDied, DiedMessage);
    UWHMonsterAudioComponent::Emit(this,TEXT("Death"),GetActorLocation());
	StopBlocking();
	
	// 사망 시 경직 정리 (경직 GA는 죽은 몬스터의 AI를 다시 켜지 않음)
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->RemoveActiveEffectsWithGrantedTags(
			FGameplayTagContainer(FGameplayTag::RequestGameplayTag(
				TEXT("State.Debuff.Staggered"))));
	}
	
	// 사망 시 AI 판단과 이동 요청 중단
	if (AAIController* AIController =
		Cast<AAIController>(GetController()))
	{
		if (UBrainComponent* Brain = AIController->GetBrainComponent())
		{
			Brain->StopLogic(TEXT("Monster died"));
		}

		AIController->StopMovement();
		AIController->ClearFocus(EAIFocusPriority::Gameplay);
	}
	
	// 죽은 몬스터의 감지 중단
	if (AController* MonsterController = GetController())
	{
		UAIPerceptionComponent* Perception =
			MonsterController->FindComponentByClass<UAIPerceptionComponent>();

		if (Perception)
		{
			Perception->SetSenseEnabled(
				UAISense_Sight::StaticClass(), false);

			Perception->SetSenseEnabled(
				UAISense_Hearing::StaticClass(), false);

			Perception->ForgetAll();
		}
	}
	
	// 피격 소음 간격과 관계없이 사망 소음 발생
	if (bReportNoise)
	{
		ReportMonsterNoise(FName(TEXT("MonsterDeath")));
	}
	
	// 진행 중인 능력 취소
	AbilitySystemComponent->CancelAllAbilities();

	// 기존 WH Ability의 재실행 차단
	const FGameplayTag DeadTag = FGameplayTag::RequestGameplayTag(
		TEXT("State.Debuff.Dead"), false);

	if (DeadTag.IsValid())
	{
		AbilitySystemComponent->AddLooseGameplayTag(
			DeadTag, 1,
			EGameplayTagReplicationState::TagAndCountToAll);
	}

	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();

	// 서버에서는 RepNotify가 자동 호출되지 않음
	OnRep_IsDead();
	ForceNetUpdate();
}

void AWHMonsterCharacterBase::OnRep_IsDead()
{
	if (!bIsDead)
	{
		return;
	}
	
	// 사망 시 대경직 연출 상태 정리
	bStaggerVisualActive = false;
	
	// 부분 피격 반응을 정리하고 사망 래그돌로 전환
	StopPhysicalHitReaction();

	// 클라이언트에서도 이동 중단
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();

	// 살아 있을 때 사용하던 캡슐 충돌 해제
	GetCapsuleComponent()->SetCollisionEnabled(
		ECollisionEnabled::NoCollision);

	// 머리와 몸통 피격용 모양은 살아 있을 때만 사용한다. 시체가 플레이어 발밑을 막지 않게 끈다.
	TInlineComponentArray<UShapeComponent*> Shapes(this);
	for (UShapeComponent* Shape : Shapes)
	{
		if (Shape->ComponentHasTag(TEXT("LivingHurtbox")))
		{
			Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}

	USkeletalMeshComponent* MonsterMesh = GetMesh();

	if (MonsterMesh && DeathPoseAnimation)
	{
		// 구울은 전용 사망 모션으로 쓰러진다. 공중에서 죽으면 캡슐이 바닥까지 내려간다.
		UCapsuleComponent* Capsule = GetCapsuleComponent();
		Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
		Capsule->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Capsule->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		MonsterMesh->SetAllBodiesSimulatePhysics(false);
		MonsterMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MonsterMesh->bPauseAnims = false;
		MonsterMesh->PlayAnimation(DeathPoseAnimation, false);
	}
	else if (MonsterMesh && MonsterMesh->GetPhysicsAsset())
	{
		// 캡슐과 분리하고 현재 위치 유지
		MonsterMesh->DetachFromComponent(
			FDetachmentTransformRules::KeepWorldTransform);

		// 시체는 바닥과 충돌하되 캐릭터 이동은 막지 않음
		MonsterMesh->SetCollisionProfileName(TEXT("Ragdoll"));
		MonsterMesh->SetCollisionResponseToChannel(
			ECC_Pawn, ECR_Ignore);

		// 사망 후 Idle 등 애니메이션 진행 중단
		MonsterMesh->bPauseAnims = true;

		// 고정 설정된 바디도 사망 시 물리로 전환
		MonsterMesh->SetAllBodiesSimulatePhysics(true);
		MonsterMesh->SetSimulatePhysics(true);

		// 전신에 물리 포즈 적용
		MonsterMesh->SetAllBodiesPhysicsBlendWeight(1.f);
		MonsterMesh->WakeAllRigidBodies();
	}

	// 추가 사망 연출은 블루프린트에서 처리
	if (GetNetMode() != NM_DedicatedServer)
	{
		OnDeath();
	}
}

void AWHMonsterCharacterBase::EndPlay(
	const EEndPlayReason::Type EndPlayReason)
{
	// 부분 피격 반응을 정리하고 사망 래그돌로 전환
	bStaggerVisualActive = false;
	
	StopPhysicalHitReaction();
	
	// 몬스터 종료 시 구독 정리
	if (AbilitySystemComponent && HealthChangedDelegateHandle.IsValid())
	{
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
			UWHCharacterAttributeSet::GetHealthAttribute())
			.Remove(HealthChangedDelegateHandle);

		HealthChangedDelegateHandle.Reset();
	}
	
	// 루팅 완료 구독 해제
	if (AllLootedHandle.IsValid())
	{
		if (UGameplayMessageSubsystem::HasInstance(this))
		{
			UGameplayMessageSubsystem::Get(this)
				.UnregisterListener(AllLootedHandle);
		}

		AllLootedHandle = FGameplayMessageListenerHandle();
	}

	Super::EndPlay(EndPlayReason);
}

void AWHMonsterCharacterBase::ReportMonsterNoise(FName NoiseTag)
{
	// AI 소음은 서버에서만 발생
	if (!HasAuthority() || !GetWorld() || NoiseTag.IsNone())
	{
		return;
	}

	UAISense_Hearing::ReportNoiseEvent(
		this,
		GetActorLocation(),
		1.f,
		this,
		0.f,
		NoiseTag);
}

void AWHMonsterCharacterBase::InitializePhysicalHitReaction()
{
	USkeletalMeshComponent* MonsterMesh = GetMesh();

	if (!MonsterMesh || !PhysicalAnimationComponent)
	{
		return;
	}

	// 리치 대경직은 전용 모션을 사용한다. 평상시 뼈 물리 갱신을 시작하지 않는다.
	if (!IsLichSpecies(SpeciesTag))
	{
		PhysicalAnimationComponent->SetSkeletalMeshComponent(MonsterMesh);
	}

	// 부분 물리를 위한 충돌 설정
	MonsterMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	MonsterMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	MonsterMesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);

	// 테스트 중 포즈와 물리 갱신 유지
	MonsterMesh->VisibilityBasedAnimTickOption =
		EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

void AWHMonsterCharacterBase::TestPhysicalHit()
{
    // 기존 왼팔 테스트 유지
    PlayPhysicalHitReaction(TestHitBoneName, -GetActorForwardVector());
}

void AWHMonsterCharacterBase::PlayPhysicalHitReaction(
	FName HitBoneName,
	const FVector& HitDirection,
	float ImpulseStrength,
	float ReactionDuration)
{
    if (IsLichSpecies(SpeciesTag))
    {
        return;
    }

    UWorld* World = GetWorld();

    // 에디터 편집 상태와 사망 상태에서는 실행하지 않음
    if (!World || !World->IsGameWorld() || bIsDead)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("[MonsterHit] Blocked: GameWorld=%d Dead=%d"),
            World && World->IsGameWorld(), bIsDead);
        return;
    }

    USkeletalMeshComponent* MonsterMesh = GetMesh();
    UPhysicsAsset* PhysicsAsset =
        MonsterMesh ? MonsterMesh->GetPhysicsAsset() : nullptr;

    if (!PhysicalAnimationComponent || !PhysicsAsset)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("[MonsterHit] Missing: Component=%s PhysicsAsset=%s"),
            *GetNameSafe(PhysicalAnimationComponent.Get()),
            *GetNameSafe(PhysicsAsset));
        return;
    }

    // 뼈뿐 아니라 해당 물리 바디도 있어야 함
    if (HitBoneName.IsNone()
        || MonsterMesh->GetBoneIndex(HitBoneName) == INDEX_NONE
        || PhysicsAsset->FindBodyIndex(HitBoneName) == INDEX_NONE)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("[MonsterHit] Physics body not found: %s"),
            *HitBoneName.ToString());
        return;
    }
	
	// 일반 피격이나 대경직으로 넘어가면 방패 피격 중단
	if (BlockHitMontage)
	{
		if (UAnimInstance* AnimInstance = MonsterMesh->GetAnimInstance())
		{
			AnimInstance->Montage_Stop(0.1f, BlockHitMontage);
		}
	}

    // 한 부위씩 반응 처리
    StopPhysicalHitReaction();

    ActiveHitBoneName = HitBoneName;
    HitReactionStartTime = World->GetTimeSeconds();
	
	// 이번 반응에 사용할 강도와 시간
	const float AppliedStrength = FMath::Max(
		0.f,
		FMath::IsFinite(ImpulseStrength) && ImpulseStrength >= 0.f
			? ImpulseStrength
			: TestHitImpulseStrength);

	ActiveHitReactionDuration = FMath::Max(
		0.05f,
		FMath::IsFinite(ReactionDuration) && ReactionDuration >= 0.f
			? ReactionDuration
			: HitReactionDuration);
	
	// 소경직은 즉시 복귀, 대경직만 잠시 유지
	const float RequestedHoldTime =
		bStaggerVisualActive && FMath::IsFinite(StaggerHoldTime)
			? StaggerHoldTime
			: 0.f;

	// 최소 0.05초는 복귀 구간으로 확보
	ActiveHitReactionHoldTime = FMath::Clamp(
		RequestedHoldTime,
		0.f,
		FMath::Max(0.f, ActiveHitReactionDuration - 0.05f));

    PhysicalAnimationComponent->SetSkeletalMeshComponent(MonsterMesh);
    PhysicalAnimationComponent->SetStrengthMultiplyer(1.f);

    // 원래 포즈를 유지하려는 힘
    FPhysicalAnimationData Settings;
    Settings.bIsLocalSimulation = true;
    Settings.OrientationStrength = 0.f;
    Settings.AngularVelocityStrength = 0.f;

    PhysicalAnimationComponent->ApplyPhysicalAnimationSettingsBelow(
        ActiveHitBoneName, Settings, true);

    // 지정한 부위와 하위 뼈만 물리 활성화
    MonsterMesh->SetAllBodiesBelowSimulatePhysics(
        ActiveHitBoneName, true, true);

    MonsterMesh->SetAllBodiesBelowPhysicsBlendWeight(
        ActiveHitBoneName, 1.f, false, true);

    // 전달받은 방향으로 충격 적용
	const FVector Impulse =
		HitDirection.GetSafeNormal() * AppliedStrength;

    MonsterMesh->AddImpulse(Impulse, ActiveHitBoneName, true);

	// 머신별 물리 반응 확인
	UE_LOG(LogTemp, Warning,
		TEXT("[MonsterHit] %s Side=%s Bone=%s Simulating=%d Strength=%.1f Duration=%.2f"),
		*GetNameSafe(this),
		HasAuthority() ? TEXT("Server") : TEXT("Client"),
		*ActiveHitBoneName.ToString(),
		MonsterMesh->IsSimulatingPhysics(ActiveHitBoneName),
		AppliedStrength,
		ActiveHitReactionDuration);

    // 짧은 간격으로 물리 반응 감소
    World->GetTimerManager().SetTimer(
        HitReactionTimerHandle,
        this,
        &AWHMonsterCharacterBase::UpdatePhysicalHitReaction,
        0.016f,
        true);
	
}

void AWHMonsterCharacterBase::UpdatePhysicalHitReaction()
{
	UWorld* World = GetWorld();
	USkeletalMeshComponent* MonsterMesh = GetMesh();

	if (!World || !MonsterMesh || bIsDead
		|| ActiveHitBoneName.IsNone())
	{
		StopPhysicalHitReaction();
		return;
	}

	const float Elapsed = static_cast<float>(
		World->GetTimeSeconds() - HitReactionStartTime);

	const float Duration =
		FMath::Max(0.05f, ActiveHitReactionDuration);

	const float HoldTime = FMath::Clamp(
		ActiveHitReactionHoldTime,
		0.f,
		FMath::Max(0.f, Duration - 0.05f));

	const float RecoveryDuration =
		FMath::Max(0.05f, Duration - HoldTime);

	// 유지 구간에서는 0, 이후 서서히 1로 증가
	const float Alpha = FMath::Clamp(
		(Elapsed - HoldTime) / RecoveryDuration,
		0.f,
		1.f);

	MonsterMesh->SetAllBodiesBelowPhysicsBlendWeight(
		ActiveHitBoneName, 1.f - Alpha, false, true);

	if (Elapsed >= Duration)
	{
		StopPhysicalHitReaction();
	}
}

void AWHMonsterCharacterBase::StopPhysicalHitReaction()
{
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(HitReactionTimerHandle);
    }

    // 살아 있을 때만 부분 물리를 종료
    if (!bIsDead && !ActiveHitBoneName.IsNone())
    {
        if (USkeletalMeshComponent* MonsterMesh = GetMesh())
        {
            MonsterMesh->SetAllBodiesBelowPhysicsBlendWeight(
                ActiveHitBoneName, 0.f, false, true);

            MonsterMesh->SetAllBodiesBelowSimulatePhysics(
                ActiveHitBoneName, false, true);
        }
    }

    // 사망 래그돌을 당기지 않도록 복원 힘 제거
    if (PhysicalAnimationComponent)
    {
        PhysicalAnimationComponent->SetStrengthMultiplyer(0.f);
        PhysicalAnimationComponent->SetSkeletalMeshComponent(nullptr);
    }

    ActiveHitBoneName = NAME_None;
	ActiveHitReactionHoldTime = 0.f;
}

void AWHMonsterCharacterBase::GiveMonsterAbilities()
{
	// 능력 부여는 서버에서만 처리
	if (!HasAuthority() || !AbilitySystemComponent)
	{
		return;
	}

	const TSubclassOf<UGameplayAbility> AbilityClasses[] =
		{ MeleeAbilityClass, StaggerAbilityClass };

	for (const TSubclassOf<UGameplayAbility>& AbilityClass : AbilityClasses)
	{
		// 같은 능력의 중복 부여 방지
		if (!AbilityClass
			|| AbilitySystemComponent->FindAbilitySpecFromClass(AbilityClass))
		{
			continue;
		}

		const FGameplayAbilitySpecHandle AbilityHandle =
			AbilitySystemComponent->GiveAbility(
				FGameplayAbilitySpec(
					AbilityClass,
					1,
					INDEX_NONE,
					this));

		UE_LOG(LogTemp, Log,
			TEXT("[MonsterAbility] %s granted %s: %s"),
			*GetName(),
			*GetNameSafe(AbilityClass.Get()),
			AbilityHandle.IsValid() ? TEXT("true") : TEXT("false"));
	}
}

void AWHMonsterCharacterBase::HandleAllLooted(
	FGameplayTag Channel,
	const FWHLootAllLootedMessageStruct& Message)
{
	// 내 시체만 한 번 처리
	if (Message.LootOwner.Get() != this
		|| bCorpseRemovalStarted)
	{
		return;
	}

    ScheduleCorpseDissolve(0.f);
}

void AWHMonsterCharacterBase::ScheduleCorpseDissolve(float Delay)
{
    if (!HasAuthority() || CorpseDissolveAt >= 0.) return;
    FlushNetDormancy();
    CorpseDissolveAt = GetWorld()->GetTimeSeconds() + Delay;
    OnRep_CorpseDissolveAt();
    ForceNetUpdate();
    SetLifeSpan(Delay + FMath::Max(.1f, CorpseDissolveDuration));
}

void AWHMonsterCharacterBase::OnRep_CorpseDissolveAt()
{
    if (CorpseDissolveAt < 0. || GetNetMode() == NM_DedicatedServer) return;
    const auto* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const float Delay = CorpseDissolveAt - Now;
    if (Delay > 0.f)
        GetWorldTimerManager().SetTimer(CorpseTimer, this, &ThisClass::StartCorpseDissolve, Delay);
    else
        StartCorpseDissolve();
}

void AWHMonsterCharacterBase::StartCorpseDissolve()
{
    if (bCorpseRemovalStarted) return;
    bCorpseRemovalStarted = true;
    const auto* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const float Duration = FMath::Max(.01, CorpseDissolveAt + FMath::Max(.1f, CorpseDissolveDuration) - Now);

	// 싱글·방장·클라이언트에서 연출
	if (GetNetMode() != NM_DedicatedServer)
	{
		// 장비도 몸체 타임라인의 디졸브 값을 따라가도록 준비한다.
		UWHMonsterEquipmentDissolveComponent::StartForMonster(this, Duration);
		OnCorpseDissolveStarted(Duration);
	}

	UE_LOG(LogTemp, Log,
		TEXT("[MonsterCorpse] %s dissolving. Duration=%.2f Authority=%d"),
		*GetNameSafe(this),
		Duration,
		HasAuthority() ? 1 : 0);
}

void AWHMonsterCharacterBase::Multicast_PlayPhysicalHitReaction_Implementation(
	FName HitBoneName,
	const FVector& HitDirection)
{
	// 어느 머신에서 수신했는지 확인
	UE_LOG(LogTemp, Warning,
		TEXT("[MonsterHitRPC] %s Side=%s Bone=%s Dead=%d"),
		*GetNameSafe(this),
		HasAuthority() ? TEXT("Server") : TEXT("Client"),
		*HitBoneName.ToString(),
		bIsDead);

	if (GetNetMode() == NM_DedicatedServer || !CanPlaySmallHitReaction())
	{
		return;
	}

	PlayPhysicalHitReaction(HitBoneName, HitDirection);
}

bool AWHMonsterCharacterBase::CanStartHealthStagger() const
{
	if (const auto* Boss = FindComponentByClass<UWHChampionCombatComponent>())
	{
		if (Boss->bIgnoreHealthStagger) return false;
	}
	// 서버에서 살아 있는 몬스터만 판정
	if (!HasAuthority() || bIsDead
		|| !bEnableHealthStagger
		|| !AbilitySystemComponent)
	{
		return false;
	}

	// 넉백·공중 상태 등에서는 대경직 생략
	if (AbilitySystemComponent->HasAnyMatchingGameplayTags(
		HealthStaggerBlockedTags))
	{
		return false;
	}

	return true;
}

bool AWHMonsterCharacterBase::TryHealthStagger(float NewHealth)
{
	if (!HasAuthority() || bIsDead || !AttributeSet
		|| !FMath::IsFinite(NewHealth) || NewHealth <= 0.f)
	{
		return false;
	}

	const float MaxHealth = AttributeSet->GetMaxHealth();

	if (!FMath::IsFinite(MaxHealth) || MaxHealth <= 0.f
		|| !FMath::IsFinite(HealthStaggerStep))
	{
		return false;
	}

	const float Step =
		FMath::Clamp(HealthStaggerStep, 0.01f, 1.f);

	const float LostRatio = 1.f - FMath::Clamp(
		NewHealth / MaxHealth, 0.f, 1.f);

	bool bCrossedThreshold = false;

	// 한 번에 넘은 구간은 모두 소모
	while (NextHealthStaggerStep * Step < 1.f)
	{
		const float Threshold =
			NextHealthStaggerStep * Step;

		if (LostRatio + KINDA_SMALL_NUMBER < Threshold)
		{
			break;
		}

		++NextHealthStaggerStep;
		bCrossedThreshold = true;
	}

	// 차단 중이어도 소모한 구간은 되돌리지 않음
	if (!bCrossedThreshold || !CanStartHealthStagger())
	{
		return false;
	}

	return FWHCombatStatics::ApplyStagger(
		this, AbilitySystemComponent, StaggerDuration);
}

bool AWHMonsterCharacterBase::TryDamageStagger(AActor* Attacker)
{
	const FGameplayTag GoblinTag = FGameplayTag::RequestGameplayTag(
		TEXT("Monster.Species.Goblin"), false);
	const auto* Boss = FindComponentByClass<UWHChampionCombatComponent>();
	if (!HasAuthority() || bIsDead || !AbilitySystemComponent
		|| !bEnableDamageStagger || !GoblinTag.IsValid()
		|| !SpeciesTag.MatchesTag(GoblinTag)
		|| (Boss && Boss->bIgnoreDamageStagger)
		|| AbilitySystemComponent->HasAnyMatchingGameplayTags(HealthStaggerBlockedTags))
	{
		return false;
	}
	// 체력 구간 대경직과 같은 GE/GA 경로를 사용한다. 전투 코드는 변경하지 않음
	return FWHCombatStatics::ApplyStagger(
		IsValid(Attacker) ? Attacker : this,
		AbilitySystemComponent, FMath::Max(0.1f, DamageStaggerDuration));
}

void AWHMonsterCharacterBase::InterruptAttackMontages()
{
	// 공격 모션 중단을 각 화면에 전달. 이미 생성된 투사체는 유지
    if (HasAuthority() && !bIsDead) Multicast_InterruptAttackMontages();
}

void AWHMonsterCharacterBase::Multicast_InterruptAttackMontages_Implementation()
{
	// BT Abort와 GA 취소 이후 남은 BP 몽타주 정리. 노티파이의 후속 발사를 막는다
	DistanceAimMontage.Reset();
	bDistanceAimEnded = true;
	if (UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		Anim->Montage_Stop(0.1f);
	}
}

void AWHMonsterCharacterBase::SetStaggerVisual(bool bActive, float Duration, float ImpulseStrength)
{
    if (auto* Lich = FindComponentByClass<UWHLichOrbCast>(); Lich && Lich->HeavyStaggerAnimation)
    {
        Lich->SetHeavyStagger(bActive, Duration);
        return;
    }

	if (!bActive)
	{
		Multicast_SetHealthStaggerVisual(
			false, NAME_None, FVector::ZeroVector, 0.f, 0.f);
		return;
	}

	// 각 화면에서 강한 상체 반응 재생
	Multicast_SetHealthStaggerVisual(
		true,
		BodyHitBoneName,
		-GetActorForwardVector(),
		ImpulseStrength >= 0.f ? ImpulseStrength : StaggerImpulseStrength,
		FMath::Max(0.1f, Duration));
}

bool AWHMonsterCharacterBase::CanPlaySmallHitReaction() const
{
    if (IsLichSpecies(SpeciesTag))
    {
        return false;
    }

	// 대경직 중에는 소경직 생략
	if (bIsDead
		|| bStaggerVisualActive || !AbilitySystemComponent)
	{
		return false;
	}

	const FGameplayTag StaggerTag =
		FGameplayTag::RequestGameplayTag(
			TEXT("State.Debuff.Staggered"));

	if (AbilitySystemComponent->HasMatchingGameplayTag(StaggerTag))
	{
		return false;
	}

	// 넉백·공중 상태 등에서도 생략
	return !AbilitySystemComponent->HasAnyMatchingGameplayTags(
		HealthStaggerBlockedTags);
}

void AWHMonsterCharacterBase::Multicast_SetHealthStaggerVisual_Implementation(
	bool bActive,
	FName HitBoneName,
	const FVector& HitDirection,
	float ImpulseStrength,
	float ReactionDuration)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// 종료·취소 시 물리 반응 정리
	if (!bActive)
	{
		if (bStaggerVisualActive)
		{
			bStaggerVisualActive = false;
			StopPhysicalHitReaction();
		}

		return;
	}

	if (bIsDead)
	{
		return;
	}

	if (AbilitySystemComponent
		&& AbilitySystemComponent->HasAnyMatchingGameplayTags(
			HealthStaggerBlockedTags))
	{
		return;
	}

	bStaggerVisualActive = true;

	PlayPhysicalHitReaction(
		HitBoneName,
		HitDirection,
		ImpulseStrength,
		ReactionDuration);
}

bool AWHMonsterCharacterBase::CanStartBlocking() const
{
	if (!HasAuthority() || !bCanBlock
		|| bIsDead || !AbilitySystemComponent)
	{
		return false;
	}

	const FGameplayTag AttackingTag =
		FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"));

	const FGameplayTag StaggerTag =
		FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered"));

	// 공격·경직·추가 제한 상태에서는 방어 불가
	const auto* Rush = FindComponentByClass<UWHGoblinShieldRushComponent>();
	if ((AbilitySystemComponent->HasMatchingGameplayTag(AttackingTag) && !(Rush && Rush->bRushActive))
		|| AbilitySystemComponent->HasMatchingGameplayTag(StaggerTag)
		|| AbilitySystemComponent->HasAnyMatchingGameplayTags(
			HealthStaggerBlockedTags))
	{
		return false;
	}

	return true;
}

bool AWHMonsterCharacterBase::StartBlocking()
{
	if (!CanStartBlocking())
	{
		return false;
	}

	if (bIsBlocking)
	{
		return true;
	}

	bIsBlocking = true;
	LastGuardRefreshTime = GetWorld()->GetTimeSeconds();

	// 현재 이동 요청과 속도 정리
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		AI->StopMovement();
	}

	if (UCharacterMovementComponent* Movement =
		GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}

	// 방어 중 효과 (받는 피해 감소 등)
	if (GuardEffectClass)
	{
		FGameplayEffectContextHandle Context =
			AbilitySystemComponent->MakeEffectContext();
		Context.AddSourceObject(this);

		GuardEffectHandle =
			AbilitySystemComponent->ApplyGameplayEffectToSelf(
				GuardEffectClass.GetDefaultObject(), 1.f, Context);
	}

	ForceNetUpdate();

	UE_LOG(LogTemp, Log,
		TEXT("[MonsterGuard] %s started"),
		*GetNameSafe(this));

	return true;
}

void AWHMonsterCharacterBase::StopBlocking()
{
	if (!HasAuthority() || !bIsBlocking)
	{
		return;
	}

	bIsBlocking = false;
	LastGuardRefreshTime = 0.0;

	if (GuardEffectHandle.IsValid() && AbilitySystemComponent)
	{
		AbilitySystemComponent->RemoveActiveGameplayEffect(
			GuardEffectHandle);
	}
	GuardEffectHandle.Invalidate();

	ForceNetUpdate();

	UE_LOG(LogTemp, Log,
		TEXT("[MonsterGuard] %s stopped"),
		*GetNameSafe(this));
}

float AWHMonsterCharacterBase::GetRemainingGuardTime(float HoldDuration) const
{
	const UWorld* World = GetWorld();
	if (!bIsBlocking || !World || !FMath::IsFinite(HoldDuration))
	{
		return 0.f;
	}

	const double Elapsed = FMath::Max(0.0,
		static_cast<double>(World->GetTimeSeconds()) - LastGuardRefreshTime);
	return FMath::Max(0.f, HoldDuration - static_cast<float>(Elapsed));
}

bool AWHMonsterCharacterBase::TryPlayBlockHitReaction(
	AActor* Attacker)
{
	if (!HasAuthority() || !IsBlocking()
		|| !CanStartBlocking() || !CanPlaySmallHitReaction()
		|| !BlockHitMontage
		|| !IsValid(Attacker) || Attacker == this)
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!World || !FMath::IsFinite(BlockHitHalfAngle))
	{
		return false;
	}

	// 맞는 순간 공격자가 몬스터 정면에 있는지 확인
	const FVector ToAttacker =
		(Attacker->GetActorLocation() - GetActorLocation())
		.GetSafeNormal2D();

	if (ToAttacker.IsNearlyZero())
	{
		return false;
	}

	const FVector Forward =
		GetActorForwardVector().GetSafeNormal2D();

	const float MinFacingDot = FMath::Cos(
		FMath::DegreesToRadians(
			FMath::Clamp(BlockHitHalfAngle, 0.f, 90.f)));

	if (FVector::DotProduct(Forward, ToAttacker) < MinFacingDot)
	{
		return false;
	}

	const double Now = World->GetTimeSeconds();

	// 정면 방어 성공 시 유지시간 갱신. 연출 재생 제한 중인 연타도 갱신해야 함
	// 체력 구간 대경직으로 이미 방어가 풀린 경우에는 여기까지 오지 않음
	LastGuardRefreshTime = Now;

	// 재생 제한 중에도 일반 피격으로 바꾸지는 않음
	if (Now < NextBlockHitTime)
	{
		return true;
	}

	const float Interval = FMath::IsFinite(BlockHitMinInterval)
		? FMath::Max(0.f, BlockHitMinInterval)
		: 0.15f;

	NextBlockHitTime = Now + Interval;

	// 돌진 중에는 가드 피격 몽타주로 달리는 자세를 끊지 않는다. 방어와 대경직 판정은 유지.
	const auto* Rush = FindComponentByClass<UWHGoblinShieldRushComponent>();
	if (!(Rush && Rush->bRushActive)) Multicast_PlayBlockHitReaction();
	return true;
}

void AWHMonsterCharacterBase::Multicast_PlayBlockHitReaction_Implementation()
{
	if (GetNetMode() == NM_DedicatedServer
		|| !BlockHitMontage || !CanPlaySmallHitReaction())
	{
		return;
	}

	USkeletalMeshComponent* MonsterMesh = GetMesh();
	UAnimInstance* AnimInstance =
		MonsterMesh ? MonsterMesh->GetAnimInstance() : nullptr;

	if (!AnimInstance)
	{
		return;
	}

	// 물리 피격과 방패 피격 몽타주가 겹치지 않게 정리
	StopPhysicalHitReaction();

	AnimInstance->Montage_Play(BlockHitMontage, 1.f);
}


void AWHMonsterCharacterBase::BeginReplicatedDistanceAim(
    UAnimMontage* Montage, float Start, float End, float PlayRate)
{
    if (!HasAuthority() || !Montage || End <= Start || !FMath::IsFinite(PlayRate) || PlayRate <= 0.f) return;

    // 조준 시간이 짧아질수록 재생 속도는 빨라져야 하므로 배율로 나눈다.
    // 노티파이에서 설정한 속도를 서버에서 보정하고 같은 값을 클라이언트에 전달한다.
    const float TimeMultiplier = FMath::IsFinite(AimTimeMultiplier)
        ? FMath::Clamp(AimTimeMultiplier, 0.1f, 10.f) : 1.f;
    PlayRate /= TimeMultiplier;
    UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
    if (!Anim || !Anim->Montage_IsActive(Montage) || Anim->Montage_GetIsStopped(Montage)) return;
    Anim->Montage_SetPlayRate(Montage, PlayRate);

    // 조준 종료와 중단 시 속도 복원은 기존 노티파이가 담당한다.
    const AGameStateBase* GS = GetWorld()->GetGameState();
    const double ServerTime = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    Multicast_BeginDistanceAim(Montage, Start, End, PlayRate, ServerTime, ++DistanceAimSerial);
}

void AWHMonsterCharacterBase::Multicast_BeginDistanceAim_Implementation(
    UAnimMontage* Montage, float Start, float End, float PlayRate,
    double ServerStartTime, int32 Serial)
{
    DistanceAimMontage = Montage;
    DistanceAimStart = Start;
    DistanceAimEnd = End;
    DistanceAimRate = PlayRate;
    DistanceAimServerStartTime = ServerStartTime;
    DistanceAimSerial = Serial;
    bDistanceAimEnded = false;
    if (!HasAuthority()) ApplyReplicatedDistanceAim(Montage);
}

void AWHMonsterCharacterBase::ApplyReplicatedDistanceAim(UAnimMontage* Montage)
{
    if (HasAuthority() || !Montage || DistanceAimMontage.Get() != Montage) return;
    UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
    if (!Anim || !Anim->Montage_IsActive(Montage) || Anim->Montage_GetIsStopped(Montage)) return;
    const float Position = Anim->Montage_GetPosition(Montage);
    // 장전 중 조준 정보가 먼저 도착하면 조준 구간 시작 알림에서 적용
    if (Position < DistanceAimStart - KINDA_SMALL_NUMBER || Position >= DistanceAimEnd) return;

    const AGameStateBase* GS = GetWorld()->GetGameState();
    // 서버 시간과 맞출 수 없으면 재생 위치는 유지하고 속도만 적용
    const double Elapsed = GS ? FMath::Max(0.0,
        GS->GetServerWorldTimeSeconds() - DistanceAimServerStartTime) : 0.0;
    const float Expected = bDistanceAimEnded ? DistanceAimEnd :
        DistanceAimStart + static_cast<float>(Elapsed) * DistanceAimRate * Montage->RateScale;
    // 조준 구간 끝 직전에 맞춰 다음 갱신에서 발사 알림까지 정상 실행
    const float LastAimPosition = FMath::Max(DistanceAimStart, DistanceAimEnd - 0.001f);
    const float Corrected = FMath::Clamp(FMath::Max(Position, Expected), DistanceAimStart, LastAimPosition);
    Anim->Montage_SetPosition(Montage, Corrected);
    Anim->Montage_SetPlayRate(Montage, bDistanceAimEnded ? 1.f : DistanceAimRate);
}

void AWHMonsterCharacterBase::EndReplicatedDistanceAim(UAnimMontage* Montage)
{
    if (DistanceAimMontage.Get() != Montage) return;
    if (HasAuthority())
    {
        const UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
        const bool bInterrupted = !Anim || Anim->Montage_GetIsStopped(Montage)
            || Anim->Montage_GetPosition(Montage) < DistanceAimEnd - 0.01f;
        Multicast_EndDistanceAim(Montage, DistanceAimSerial, bInterrupted);
    }
    else
    {
        DistanceAimMontage.Reset();
    }
}

void AWHMonsterCharacterBase::Multicast_EndDistanceAim_Implementation(
    UAnimMontage* Montage, int32 Serial, bool bInterrupted)
{
    if (HasAuthority() || Serial != DistanceAimSerial || DistanceAimMontage.Get() != Montage) return;
    UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
    if (bInterrupted)
    {
        // 몽타주를 멈추면 종료 알림이 바로 다시 호출될 수 있어 상태부터 초기화
        DistanceAimMontage.Reset();
        if (Anim && Anim->Montage_IsActive(Montage)) Anim->Montage_Stop(0.1f, Montage);
        return;
    }
    bDistanceAimEnded = true;
    ApplyReplicatedDistanceAim(Montage);
}
