


#include "WHMonsterCharacterBase.h"

#include "WH/AbilitySystem/Component/WHAbilitySystemComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISense_Hearing.h"
#include "Engine/World.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "Net/UnrealNetwork.h"

AWHMonsterCharacterBase::AWHMonsterCharacterBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	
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
}

void AWHMonsterCharacterBase::BeginPlay()
{
	Super::BeginPlay();

	// 서버와 클라이언트 모두 GAS 초기화
	AbilitySystemComponent->InitAbilityActorInfo(this, this);

	// 스탯 값은 서버에서 결정
	if (HasAuthority())
	{
		InitializeMonsterStats();
		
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
	const float MaxHealth = FMath::Max(1.f, InitialMaxHealth);
	const float AttackPower = FMath::Max(0.f, InitialAttackPower);
	const float Defense = FMath::Max(0.f, InitialDefense);
	const float MoveSpeed = FMath::Max(0.f, InitialMoveSpeed);

	// 최대 체력을 먼저 설정
	AttributeSet->InitMaxHealth(MaxHealth);
	AttributeSet->InitHealth(MaxHealth);

	AttributeSet->InitAttackPower(AttackPower);
	AttributeSet->InitDefense(Defense);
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
}

void AWHMonsterCharacterBase::HandleHealthChanged(
	const FOnAttributeChangeData& Data)
{
	if (!HasAuthority() || bIsDead)
	{
		return;
	}

	// 치명타격에서는 사망 소음만 발생
	if (Data.NewValue <= 0.f)
	{
		HandleDeath();
		return;
	}

	// 체력이 줄었을 때만 피격으로 처리
	if (Data.NewValue >= Data.OldValue)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 장판 등 반복 피해의 소음 제한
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
	// 사망 중복 처리 방지
	if (!HasAuthority() || bIsDead)
	{
		return;
	}

	bIsDead = true;
	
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
	ReportMonsterNoise(FName(TEXT("MonsterDeath")));
	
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

	// 클라이언트에서도 이동 중단
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();

	// 살아 있을 때 사용하던 캡슐 충돌 해제
	GetCapsuleComponent()->SetCollisionEnabled(
		ECollisionEnabled::NoCollision);

	USkeletalMeshComponent* MonsterMesh = GetMesh();

	if (MonsterMesh && MonsterMesh->GetPhysicsAsset())
	{
		// 캡슐과 분리하고 현재 위치 유지
		MonsterMesh->DetachFromComponent(
			FDetachmentTransformRules::KeepWorldTransform);

		// 시체는 바닥과 충돌하되 캐릭터 이동은 막지 않음
		MonsterMesh->SetCollisionProfileName(TEXT("Ragdoll"));
		MonsterMesh->SetCollisionResponseToChannel(
			ECC_Pawn, ECR_Ignore);

		// 메시를 물리 시뮬레이션으로 전환
		MonsterMesh->SetSimulatePhysics(true);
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
	// 몬스터 종료 시 구독 정리
	if (AbilitySystemComponent && HealthChangedDelegateHandle.IsValid())
	{
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
			UWHCharacterAttributeSet::GetHealthAttribute())
			.Remove(HealthChangedDelegateHandle);

		HealthChangedDelegateHandle.Reset();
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
