


#include "WHMonsterCharacterBase.h"

#include "WH/AbilitySystem/Component/WHAbilitySystemComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

AWHMonsterCharacterBase::AWHMonsterCharacterBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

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
	if (HasAuthority() && !bIsDead && Data.NewValue <= 0.f)
	{
		HandleDeath();
	}
}

void AWHMonsterCharacterBase::HandleDeath()
{
	// 사망 중복 처리 방지
	if (!HasAuthority() || bIsDead)
	{
		return;
	}

	bIsDead = true;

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

	// 화면이 있는 환경에서만 연출 실행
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
