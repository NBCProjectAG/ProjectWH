#include "WHBossMonsterBase.h"

#include "AbilitySystemComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"

AWHBossMonsterBase::AWHBossMonsterBase()
{
	PrimaryActorTick.bCanEverTick = false;
	
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UWHCharacterAttributeSet>(TEXT("AttributeSet"));
}

UAbilitySystemComponent* AWHBossMonsterBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AWHBossMonsterBase::BeginPlay()
{
	Super::BeginPlay();
	
	if (IsValid(AbilitySystemComponent) == false)
	{
		return;
	}
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	InitializeBossStats();
}

void AWHBossMonsterBase::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	
	if (IsValid(AbilitySystemComponent) == false)
	{
		return;
	}
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	InitializeBossStats();
}

void AWHBossMonsterBase::InitializeBossStats()
{
	if (HasAuthority() == false)
	{
		return;
	}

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
